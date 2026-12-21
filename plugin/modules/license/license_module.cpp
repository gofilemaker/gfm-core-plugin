// gFM Core – Modul License: Lizenzierung eigener FileMaker-Lösungen über den Schall-Lizenzserver (Block 12, M1)
//
// Planung: docs/LIZENZSERVER-M0-M1.md 4.4–4.5, Vertrag API-CONTRACT-FILEMAKER-v1 (Lizenzserver 2).
//   Prüfen offline   License.Verify: Nachweise im store der Lösung, Zeit und Rechner; kein Netz
//   Netz             License.Activate/Validate/Deactivate über die Lizenz-Engine (engine/license, ADR-0015)
//   Geheimnisse      Installationstoken, Adressschlüssel, Zeituntergrenze, offener Vorgang im sicheren Speicher
//                    (secret_store.h), nie in FileMaker
//   Verkauf (M2)     License.AvailablePlans/CheckoutURL/CheckoutStatus/UpgradeURL/PortalURL/StartTrial
//                    (docs/LIZENZSERVER-M2.md 4); offene Käufe mit Geheimnis im sicheren Speicher
// Ein fehlender oder abgelaufener Lizenzzustand ist kein Fehler: Verify liefert access = none mit Grund.
#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>

#include "core/fmx.h"
#include "engine/engine_client.h"
#include "license/claims.h"
#include "license/evaluate.h"
#include "license/hostid.h"
#include "license/jws.h"
#include "license/protocol.h"
#include "license/routing.h"
#include "license/sales.h"
#include "license_internal.h"
#include "license/secret_store.h"

#ifndef GFM_VERSION
#define GFM_VERSION "0.0.0"
#endif

namespace gfm {
namespace {

namespace lic = license;
using json::Value;
using T = json::Value::Type;

constexpr long long kHttpTimeoutMs = 30000;

engine::Client& client() {
    static engine::Client c(engine::Spec{"Lizenz-Engine", "gfm-license-engine", "license-policy.json", &err::LicenseEngine,
                                         &err::LicenseNetwork, &err::LicenseEngine, {&err::LicenseNetwork, &err::LicenseEngine}});
    return c;
}

// ---- Sitzungszustand (je FileMaker-Sitzung, gelöscht in kFMXT_SessionShutdown) -----------------------------------------

struct Session {
    lic::Package pkg;
    std::shared_ptr<lic::KeySet> keys;
    std::string solutionName, solutionVersion;
    long long releaseSeq = 0;
    std::string mode;
    std::string storeWanted;
    std::shared_ptr<lic::SecretStore> store;
    bool testClock = false;
    long long clock = 0;
    std::string testHostId;
    std::string hostHash;
    std::string lastState;     // JSON
    std::string lastStateAt;   // RFC 3339
    std::string lastNetwork;   // Zeitpunkt der letzten Antwort des Servers
    std::string lastServerTime;
    std::string lastProblem;   // Code des letzten Fehlers (ohne Geheimnisse)
};

// Je FileMaker-Sitzung mehrere Lösungen (M3): Konfiguration je Herausgeber + Produkt, Zuordnung über den Dateinamen
struct Solutions {
    lic::Routing routing;
    std::map<std::string, std::shared_ptr<Session>> byKey;
};

std::mutex g_m;
std::map<fmx::ptrtype, Solutions> g_sessions;

std::string solution_key(const lic::Package& p) { return p.issuer + "|" + p.product; }

std::shared_ptr<Session> session_of(Context& ctx, bool required = true) {
    const std::string file = current_file_name(ctx.env);
    std::lock_guard<std::mutex> l(g_m);
    auto it = g_sessions.find(ctx.env.SessionID());
    std::string key;
    const lic::Routing::Result r = it == g_sessions.end() ? lic::Routing::Result::None : it->second.routing.resolve(file, key);
    if (r == lic::Routing::Result::None) {
        if (required) throw Error(err::LicenseNotConfigured, "Zuerst License.Configure aufrufen (je FileMaker-Sitzung einmal)");
        return nullptr;
    }
    if (r == lic::Routing::Result::Ambiguous) {
        std::vector<std::string> products;
        for (const auto& [k, s] : it->second.byKey) products.push_back(json::quote(s->pkg.product));
        throw Error(err::LicenseAmbiguous,
                    "Mehrere Lösungen sind konfiguriert und diese Datei gehört zu keiner: in License.Configure die Option files "
                    "um diese Datei ergänzen",
                    json::object({{"file", json::quote(file)}, {"products", json::array(products)}}));
    }
    return it->second.byKey.at(key);
}

long long real_now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
long long now_of(const Session& s) { return s.testClock ? s.clock : real_now(); }

Value parse_json(const std::string& text, const char* name, const err::Code& code) {
    try {
        Value v = json::parse(text);
        if (v.is(T::Object)) return v;
    } catch (const Error&) {
    }
    throw Error(code, std::string(name) + " ist kein JSON-Objekt", json::object({{"field", json::quote(name)}}));
}

// Zeitpunkt als Unix-Sekunden oder RFC 3339 (UTC, Z)
bool time_of(const Value* v, long long& out) {
    if (!v) return false;
    if (lic::value_int(v, out)) return true;
    return lic::parse_utc(v, out);
}

// ---- Eintrag im sicheren Speicher ----------------------------------------------------------------------------------

struct Secret {
    std::string token, urlKey, activationId, pending;
    long long clockFloor = 0;
    bool present = false;
};

std::string account_of(const Session& s, const std::string& installationId) {
    return lic::secret_account(s.pkg.issuer, s.pkg.product, installationId);
}

Secret read_secret(Session& s, const std::string& installationId) {
    Secret out;
    std::string raw;
    if (!s.store->read(account_of(s, installationId), raw)) return out;
    Value v;
    try {
        v = json::parse(raw);
    } catch (const Error&) {
        return out;  // beschädigter Eintrag gilt als nicht vorhanden
    }
    out.present = true;
    out.token = lic::claim_string(v, "token");
    out.urlKey = lic::claim_string(v, "urlKey");
    out.activationId = lic::claim_string(v, "activationId");
    lic::claim_int(v, "clockFloor", out.clockFloor);
    const Value* p = lic::claim(v, "pending");
    if (p && p->is(T::String)) out.pending = p->s;
    return out;
}

void write_secret(Session& s, const std::string& installationId, const Secret& x) {
    s.store->write(account_of(s, installationId),
                   json::object({{"v", json::number(1)},
                                 {"token", json::quote(x.token)},
                                 {"urlKey", json::quote(x.urlKey)},
                                 {"activationId", json::quote(x.activationId)},
                                 {"clockFloor", json::number(x.clockFloor)},
                                 {"pending", x.pending.empty() ? "null" : json::quote(x.pending)},
                                 {"updatedAt", json::quote(lic::format_utc(real_now()))}}));
}

// höchstes iat der Nachweise im store
long long max_iat(const Value& store) {
    long long best = 0;
    const Value* proofs = lic::claim(store, "proofs");
    if (!proofs) return 0;
    for (const char* slot : {"lease", "grant", "revocation"}) {
        Value c;
        long long iat = 0;
        if (lic::claim_is_string(*proofs, slot) && lic::peek_claims(lic::claim_string(*proofs, slot), c) && lic::claim_int(c, "iat", iat))
            best = std::max(best, iat);
    }
    return best;
}

// ---- Auswertung --------------------------------------------------------------------------------------------------------

std::string verify_store(Session& s, const Value& store, long long clockFloor) {
    lic::VerifyInput in;
    in.issuer = s.pkg.issuer;
    in.product = s.pkg.product;
    in.now = now_of(s);
    in.releaseSeq = s.releaseSeq;
    in.hostHash = s.hostHash;
    in.clockFloor = clockFloor;
    const std::string state = json::serialize(lic::evaluate(store, *s.keys, in));
    std::lock_guard<std::mutex> l(g_m);
    s.lastState = state;
    s.lastStateAt = lic::format_utc(real_now());
    return state;
}

lic::Installation installation_of(const Session& s, const std::string& installationId, const Value* opts) {
    lic::Installation in;
    in.installationId = installationId;
    in.mode = s.mode;
    in.hostHash = s.hostHash;
    in.solutionVersion = s.solutionVersion;
    in.releaseSeq = s.releaseSeq;
    std::string fm = runtime().appVersion;
    if (fm.size() > 32) fm.resize(32);
    in.filemakerVersion = fm;
    in.os = platform_id();
    in.pluginVersion = GFM_VERSION;
    if (opts) {
        in.locale = lic::claim_string(*opts, "locale");
        in.hostLabel = lic::claim_string(*opts, "hostLabel");
    }
    return in;
}

// ---- Netz über die Engine -----------------------------------------------------------------------------------------------

struct Wire {
    int status = 0;
    std::string body;
};

Wire send(Session& s, const lic::Request& r, const std::string& token) {
    Value allow = engine::object();
    engine::put(allow, "issuer", engine::string_value(s.pkg.issuer));
    Value test;
    test.type = T::Bool;
    test.b = s.pkg.testKeysOnly;
    engine::put(allow, "test", test);
    client().run("allow", allow, 10000);
    Value req = engine::object();
    engine::put(req, "url", engine::string_value(r.url));
    engine::put(req, "method", engine::string_value(r.method));
    Value headers;
    headers.type = T::Array;
    for (const auto& h : lic::wire_headers(r, token)) {
        Value pair;
        pair.type = T::Array;
        pair.items = {engine::string_value(h.first), engine::string_value(h.second)};
        headers.items.push_back(pair);
    }
    engine::put(req, "headers", headers);
    engine::put(req, "body", engine::string_value(r.body));
    engine::put(req, "timeoutMs", engine::number_value(kHttpTimeoutMs));
    const Value res = json::parse(client().run("http", req, kHttpTimeoutMs + 15000));
    Wire w;
    const Value* st = res.get("status");
    w.status = st ? static_cast<int>(st->integer(0)) : 0;
    const Value* body = res.get("body");
    w.body = body ? body->text() : std::string();
    std::lock_guard<std::mutex> l(g_m);
    s.lastNetwork = lic::format_utc(real_now());
    return w;
}

void note_problem(Session& s, const Error& e) {
    std::lock_guard<std::mutex> l(g_m);
    s.lastProblem = e.code;
}

std::string result_json(const std::string& state, const Value* store) {
    std::vector<std::pair<std::string, std::string>> m{{"state", state}};
    if (store) m.emplace_back("store", json::serialize(*store));
    return json::object(m);
}

// ---- Befehle ----------------------------------------------------------------------------------------------------------

void license_configure(Context& ctx) {
    const Value cfg = parse_json(ctx.args.required(0, "json"), "json", err::LicenseConfigInvalid);
    const Value* pkgValue = lic::claim(cfg, "package");
    auto s = std::make_shared<Session>();
    s->pkg = lic::parse_package(pkgValue && pkgValue->is(T::Object) ? *pkgValue : cfg);
    s->keys = std::make_shared<lic::KeySet>(lic::keyset_of(s->pkg));
    if (const Value* sol = lic::claim(cfg, "solution"); sol && sol->is(T::Object)) {
        s->solutionName = lic::claim_string(*sol, "name");
        s->solutionVersion = lic::claim_string(*sol, "version");
        long long seq = 0;
        const Value* rs = lic::claim(*sol, "releaseSeq");
        if (rs && !rs->is(T::Null)) {
            seq = rs->integer(-1);
            if (seq < 0 || seq > 4294967295LL)
                throw Error(err::LicenseConfigInvalid, "solution.releaseSeq muss eine ganze Zahl ≥ 0 sein",
                            json::object({{"field", json::quote("solution.releaseSeq")}}));
        }
        s->releaseSeq = seq;
    }
    const bool server = !has_user_interface();
    s->mode = lic::claim_string(cfg, "mode");
    if (s->mode.empty()) s->mode = server ? "server" : "single";
    if (s->mode != "server" && s->mode != "single" && s->mode != "development")
        throw Error(err::LicenseConfigInvalid, "mode muss server, single oder development sein", json::object({{"field", json::quote("mode")}}));
    s->storeWanted = lic::claim_string(cfg, "store");
    if (s->storeWanted.empty()) s->storeWanted = "auto";
    if (const Value* test = lic::claim(cfg, "test"); test && test->is(T::Object) && !test->members.empty()) {
        if (!s->pkg.testKeysOnly)
            throw Error(err::LicenseConfigInvalid, "test (Uhr, Rechner) wirkt nur mit Testschlüsseln (kid test-…)",
                        json::object({{"field", json::quote("test")}}));
        if (const Value* c = lic::claim(*test, "clock"); c && !c->is(T::Null)) {
            if (!time_of(c, s->clock)) throw Error(err::LicenseConfigInvalid, "test.clock: Unix-Sekunden oder RFC 3339", json::object({{"field", json::quote("test.clock")}}));
            s->testClock = true;
        }
        s->testHostId = lic::claim_string(*test, "hostId");
        if (const Value* dir = lic::claim(*test, "storeDir"); dir && dir->is(T::String) && !dir->s.empty()) {
            s->store = lic::open_file_store(native_path(ctx, dir->s));
            s->storeWanted = "file";
        }
    }
    // Weitere Dateien derselben Lösung (Dateinamen ohne Pfad; .fmp12 wird ignoriert)
    std::vector<std::string> files;
    if (const Value* f = lic::claim(cfg, "files"); f && !f->is(T::Null)) {
        if (!f->is(T::Array) || f->items.size() > 100)
            throw Error(err::LicenseConfigInvalid, "files muss eine Liste von Dateinamen sein (höchstens 100)",
                        json::object({{"field", json::quote("files")}}));
        for (const Value& name : f->items) {
            if (!name.is(T::String) || lic::routing_file_name(name.s).empty() || name.s.size() > 255)
                throw Error(err::LicenseConfigInvalid, "files: jeder Eintrag ist ein Dateiname", json::object({{"field", json::quote("files")}}));
            files.push_back(name.s);
        }
    }
    if (!s->store) s->store = lic::open_secret_store(s->storeWanted, server, std::string());
    s->hostHash = lic::host_hash(s->pkg.issuer, s->pkg.product, s->testHostId.empty() ? lic::machine_id() : "test:" + s->testHostId);
    const std::string file = current_file_name(ctx.env);
    std::vector<std::string> assigned;
    size_t solutions = 0;
    {
        // Jeder Aufruf setzt die Konfiguration dieser Lösung neu; andere Lösungen der Sitzung bleiben unberührt
        std::lock_guard<std::mutex> l(g_m);
        Solutions& all = g_sessions[ctx.env.SessionID()];
        const std::string key = solution_key(s->pkg);
        all.byKey[key] = s;
        all.routing.assign(key, file, files);
        assigned = all.routing.files_of(key);
        solutions = all.byKey.size();
    }
    std::vector<std::string> quoted;
    for (const std::string& f : assigned) quoted.push_back(json::quote(f));
    set_text(ctx.result, json::object({{"product", json::quote(s->pkg.product)},
                                       {"productName", json::quote(s->pkg.productName)},
                                       {"issuer", json::quote(s->pkg.issuer)},
                                       {"environment", json::quote(s->pkg.environment)},
                                       {"mode", json::quote(s->mode)},
                                       {"store", json::quote(s->store->kind())},
                                       {"hostHash", json::quote(s->hostHash)},
                                       {"keys", json::number(static_cast<long long>(s->keys->size()))},
                                       {"files", json::array(quoted)},
                                       {"solutions", json::number(static_cast<long long>(solutions))},
                                       {"test", json::boolean(s->testClock || !s->testHostId.empty())}}));
}

void license_activate(Context& ctx) {
    auto s = session_of(ctx);
    std::string key = ctx.args.required(0, "schlüssel");
    // Leerraum aus kopierten Schlüsseln (Zeilenumbruch, Leerzeichen am Rand) entfernen
    key.erase(std::remove_if(key.begin(), key.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }), key.end());
    const Value opts = ctx.args.has(1) && !ctx.args.text(1).empty() ? parse_json(ctx.args.text(1), "optionen", err::InvalidParameter) : engine::object();
    std::string installationId = lic::claim_string(opts, "installationId");
    const Value* fresh = lic::claim(opts, "newInstallation");
    if (installationId.empty() || (fresh && fresh->text() == "1")) installationId = lic::new_uuid_v4();
    const lic::Installation in = installation_of(*s, installationId, &opts);

    // Offener Vorgang mit demselben Schlüssel: unverändert wiederholen (gleiche Nonce und Idempotency-Key)
    Secret secret = read_secret(*s, installationId);
    lic::Request r;
    long long created = 0;
    bool reuse = false;
    if (!secret.pending.empty() && lic::pending_from_json(secret.pending, r, created) && r.op == "activate" &&
        real_now() - created < lic::kPendingSeconds) {
        try {
            reuse = lic::claim_string(json::parse(r.body), "license_key") == key;
        } catch (const Error&) {
        }
    }
    if (!reuse) {
        r = lic::activate_request(s->pkg, key, in);
        created = real_now();
    }
    secret.pending = lic::pending_to_json(r, created);
    write_secret(*s, installationId, secret);

    Wire w;
    try {
        w = send(*s, r, std::string());
    } catch (const Error& e) {
        note_problem(*s, e);
        throw;  // Vorgang bleibt offen; der nächste Aufruf wiederholt ihn
    }
    try {
        const lic::Outcome o = lic::read_response(s->pkg, *s->keys, r, in, w.status, w.body, nullptr);
        secret.token = o.token;
        secret.urlKey = o.urlKey;
        secret.activationId = o.activationId;
        secret.pending.clear();
        secret.clockFloor = std::max(secret.clockFloor, max_iat(o.store));
        write_secret(*s, installationId, secret);
        {
            std::lock_guard<std::mutex> l(g_m);
            s->lastServerTime = lic::claim_string(o.store, "serverTime");
        }
        set_text(ctx.result, result_json(verify_store(*s, o.store, secret.clockFloor), &o.store));
    } catch (const Error& e) {
        note_problem(*s, e);
        bool retryable = false;
        if (!e.detail.empty()) {
            try {
                const Value d = json::parse(e.detail);
                const Value* rt = d.get("retryable");
                retryable = rt && rt->is(T::Bool) && rt->b;
            } catch (const Error&) {
            }
        }
        if (!retryable) {
            secret.pending.clear();
            if (secret.present || !secret.token.empty()) write_secret(*s, installationId, secret);
            else s->store->erase(account_of(*s, installationId));
        }
        throw;
    }
}

void license_validate(Context& ctx) {
    auto s = session_of(ctx);
    const Value store = parse_json(ctx.args.required(0, "store"), "store", err::LicenseStoreInvalid);
    const lic::StoreInfo info = lic::read_store(s->pkg, store);
    Secret secret = read_secret(*s, info.installationId);
    if (secret.token.empty())
        throw Error(err::LicenseNotActivated, "Diese Installation ist auf diesem Rechner nicht aktiviert (kein Token im sicheren Speicher)",
                    json::object({{"installationId", json::quote(info.installationId)}}));
    const lic::Installation in = installation_of(*s, info.installationId, nullptr);
    const lic::Request r = lic::validate_request(s->pkg, secret.activationId.empty() ? info.activationId : secret.activationId, in);
    Wire w;
    try {
        w = send(*s, r, secret.token);
        const lic::Outcome o = lic::read_response(s->pkg, *s->keys, r, in, w.status, w.body, &store);
        secret.clockFloor = std::max(secret.clockFloor, max_iat(o.store));
        write_secret(*s, info.installationId, secret);
        {
            std::lock_guard<std::mutex> l(g_m);
            s->lastServerTime = lic::claim_string(o.store, "serverTime");
        }
        set_text(ctx.result, result_json(verify_store(*s, o.store, secret.clockFloor), &o.store));
    } catch (const Error& e) {
        note_problem(*s, e);
        throw;
    }
}

void license_deactivate(Context& ctx) {
    auto s = session_of(ctx);
    const Value store = parse_json(ctx.args.required(0, "store"), "store", err::LicenseStoreInvalid);
    const lic::StoreInfo info = lic::read_store(s->pkg, store);
    Secret secret = read_secret(*s, info.installationId);
    if (secret.token.empty())
        throw Error(err::LicenseNotActivated, "Diese Installation ist auf diesem Rechner nicht aktiviert (kein Token im sicheren Speicher)",
                    json::object({{"installationId", json::quote(info.installationId)}}));
    const std::string activationId = secret.activationId.empty() ? info.activationId : secret.activationId;
    lic::Installation in = installation_of(*s, info.installationId, nullptr);
    lic::Request r;
    long long created = 0;
    if (!(lic::pending_from_json(secret.pending, r, created) && r.op == "deactivate" && real_now() - created < lic::kPendingSeconds)) {
        r = lic::deactivate_request(s->pkg, activationId, info.installationId);
        created = real_now();
    }
    secret.pending = lic::pending_to_json(r, created);
    write_secret(*s, info.installationId, secret);
    try {
        const Wire w = send(*s, r, secret.token);
        const lic::Outcome o = lic::read_response(s->pkg, *s->keys, r, in, w.status, w.body, &store);
        s->store->erase(account_of(*s, info.installationId));  // Token und Adressschlüssel weg
        set_text(ctx.result, result_json(verify_store(*s, o.store, 0), &o.store));
    } catch (const Error& e) {
        note_problem(*s, e);
        throw;
    }
}

void license_verify(Context& ctx) {
    auto s = session_of(ctx);
    const Value store = parse_json(ctx.args.required(0, "store"), "store", err::LicenseStoreInvalid);
    long long floor = 0;
    const std::string installationId = lic::claim_string(store, "installationId");
    if (lic::is_uuid_v4(installationId)) {
        try {
            floor = read_secret(*s, installationId).clockFloor;
        } catch (const Error&) {
            floor = 0;  // ohne sicheren Speicher prüft Verify trotzdem (Zeituntergrenze nur aus den Nachweisen)
        }
    }
    set_text(ctx.result, verify_store(*s, store, floor));
}

void license_state(Context& ctx) {
    auto s = session_of(ctx, false);
    if (!s) return set_text(ctx.result, "");
    std::lock_guard<std::mutex> l(g_m);
    set_text(ctx.result, s->lastState);
}

Value last_state(Context& ctx) {
    auto s = session_of(ctx, false);
    if (!s) return Value();
    std::string text;
    {
        std::lock_guard<std::mutex> l(g_m);
        text = s->lastState;
    }
    if (text.empty()) return Value();
    return json::parse(text);
}

void license_allowed(Context& ctx) {
    const std::string right = ctx.args.required(0, "recht");
    const Value st = last_state(ctx);
    if (!st.is(T::Object)) return set_number(ctx.result, 0);
    if (right == "run" || right == "write" || right == "updates" || right == "support") {
        const Value* v = lic::claim(st, right);
        return set_number(ctx.result, v && v->is(T::Bool) && v->b ? 1 : 0);
    }
    const Value* run = lic::claim(st, "run");
    bool found = false;
    if (const Value* addons = lic::claim(st, "addons"); addons && addons->is(T::Array))
        for (const auto& a : addons->items) found = found || (a.is(T::String) && a.s == right);
    set_number(ctx.result, found && run && run->is(T::Bool) && run->b ? 1 : 0);
}

void license_feature(Context& ctx) {
    const std::string name = ctx.args.required(0, "name");
    const Value st = last_state(ctx);
    if (!st.is(T::Object)) return set_text(ctx.result, "");
    const Value* v = nullptr;
    for (const char* top : {"seats", "edition", "model", "plan", "licensee", "accessUntil", "updatesUntil", "leaseUntil", "maxReleaseSeq",
                            "offlineDays", "access", "reason"})
        if (name == top) v = lic::claim(st, name);
    if (!v)
        if (const Value* f = lic::claim(st, "features"); f && f->is(T::Object)) v = lic::claim(*f, name);
    if (!v || v->is(T::Null)) return set_text(ctx.result, "");
    if (v->is(T::String)) return set_text(ctx.result, v->s);
    if (v->is(T::Bool)) return set_number(ctx.result, v->b ? 1 : 0);
    long long n = 0;
    if (lic::value_int(v, n)) return set_number(ctx.result, n);
    set_text(ctx.result, v->is(T::Number) ? v->s : json::serialize(*v));
}

void license_host_hash(Context& ctx) { set_text(ctx.result, session_of(ctx)->hostHash); }

void license_forget(Context& ctx) {
    auto s = session_of(ctx);
    const std::string installationId = ctx.args.required(0, "installationId");
    if (!lic::is_uuid_v4(installationId))
        throw Error(err::InvalidParameter, "installationId ist keine UUID", json::object({{"field", json::quote("installationId")}}));
    s->store->erase(account_of(*s, installationId));
    set_number(ctx.result, 1);
}

// ---- Verkauf (M2) -------------------------------------------------------------------------------------------------------

// Offene Käufe dieses Produkts auf diesem Rechner (höchstens kMaxOpenPurchases, älteste zuerst verdrängt)
using lic::OpenPurchase;

std::string purchases_account(const Session& s) { return lic::secret_account(s.pkg.issuer, s.pkg.product, "purchases"); }

std::vector<OpenPurchase> read_purchases(Session& s) {
    std::string raw;
    return s.store->read(purchases_account(s), raw) ? lic::purchases_from_json(raw) : std::vector<OpenPurchase>{};
}

void write_purchases(Session& s, const std::vector<OpenPurchase>& list) {
    if (list.empty()) return s.store->erase(purchases_account(s));
    s.store->write(purchases_account(s), lic::purchases_to_json(list));
}

void forget_purchase(Session& s, const std::string& id) {
    auto list = read_purchases(s);
    if (lic::remove_purchase(list, id)) write_purchases(s, list);
}

Value options_of(Context& ctx, int index, const char* name) {
    return ctx.args.has(index) && !ctx.args.text(index).empty() ? parse_json(ctx.args.text(index), name, err::InvalidParameter)
                                                               : engine::object();
}

std::string text_option(const Value& opts, const char* key) {
    const Value* v = lic::claim(opts, key);
    if (!v || v->is(T::Null)) return std::string();
    if (v->is(T::Bool)) return v->b ? "1" : "0";
    return v->is(T::String) ? v->s : v->text();
}

bool error_code_is(const Error& e, const char* code) {
    if (e.code != err::LicenseServer.code || e.detail.empty()) return false;
    try {
        return lic::claim_string(json::parse(e.detail), "code") == code;
    } catch (const Error&) {
        return false;
    }
}

// Antwort mit neuer Aktivierung (Kaufabholung, Testlizenz): Token, Adressschlüssel, Zeituntergrenze speichern
Value finish_activation(Session& s, const std::string& installationId, const lic::Request& r, const lic::Installation& in,
                        const Wire& w, std::string& state) {
    const lic::Outcome o = lic::read_response(s.pkg, *s.keys, r, in, w.status, w.body, nullptr);
    Secret secret = read_secret(s, installationId);
    secret.token = o.token;
    secret.urlKey = o.urlKey;
    secret.activationId = o.activationId;
    secret.pending.clear();
    secret.clockFloor = std::max(secret.clockFloor, max_iat(o.store));
    write_secret(s, installationId, secret);
    {
        std::lock_guard<std::mutex> l(g_m);
        s.lastServerTime = lic::claim_string(o.store, "serverTime");
    }
    state = verify_store(s, o.store, secret.clockFloor);
    return o.store;
}

// Gespeicherte Aktivierung einer Installation (für signierte Adressen und Angebote)
Secret active_secret(Session& s, const Value& store, lic::StoreInfo& info) {
    info = lic::read_store(s.pkg, store);
    Secret secret = read_secret(s, info.installationId);
    if (secret.token.empty() || secret.urlKey.empty())
        throw Error(err::LicenseNotActivated, "Diese Installation ist auf diesem Rechner nicht aktiviert (kein Token im sicheren Speicher)",
                    json::object({{"installationId", json::quote(info.installationId)}}));
    if (secret.activationId.empty()) secret.activationId = info.activationId;
    return secret;
}

void license_available_plans(Context& ctx) {
    auto s = session_of(ctx);
    const Value opts = options_of(ctx, 0, "optionen");
    const std::string locale = text_option(opts, "locale");
    const std::string cached = text_option(opts, "catalog");
    const bool refresh = text_option(opts, "refresh") == "1";
    std::string jws;
    Value claims;
    bool fromCache = false;
    if (!cached.empty() && !refresh) {
        try {
            claims = lic::verify_catalog(s->pkg, *s->keys, cached, now_of(*s));
            jws = cached;
            fromCache = true;
        } catch (const Error&) {
        }
    }
    if (jws.empty()) {
        try {
            const lic::Request r = lic::catalog_request(s->pkg, locale);
            const Wire w = send(*s, r, std::string());
            Value doc;
            try {
                doc = json::parse(w.body);
            } catch (const Error&) {
            }
            const Value* data = doc.is(T::Object) ? lic::claim(doc, "data") : nullptr;
            if (w.status != 200 || !data) throw Error(err::LicenseCatalogInvalid, "Katalog nicht abrufbar (HTTP " + std::to_string(w.status) + ")",
                                                      json::object({{"reason", json::quote("http")}, {"status", json::number(w.status)}}));
            jws = lic::claim_string(*data, "catalog_jws");
            claims = lic::verify_catalog(s->pkg, *s->keys, jws, now_of(*s));
        } catch (const Error& e) {
            note_problem(*s, e);
            if (cached.empty()) throw;
            claims = lic::verify_catalog(s->pkg, *s->keys, cached, now_of(*s));  // ohne Netz: zwischengespeicherter Katalog
            jws = cached;
            fromCache = true;
        }
    }
    // Angebote nur mit aktiver Installation (Upgrade, Verlängerung, Module, Nutzer)
    std::string offers = "[]";
    std::string offersProblem;
    const std::string storeText = text_option(opts, "store");
    if (!storeText.empty()) {
        try {
            const Value store = parse_json(storeText, "store", err::LicenseStoreInvalid);
            lic::StoreInfo info;
            const Secret secret = active_secret(*s, store, info);
            const lic::Installation in = installation_of(*s, info.installationId, nullptr);
            const lic::Request r = lic::offers_request(s->pkg, secret.activationId, in);
            const Wire w = send(*s, r, secret.token);
            const Value doc = json::parse(w.body);
            const Value* data = lic::claim(doc, "data");
            const Value* list = data ? lic::claim(*data, "offers") : nullptr;
            if (w.status == 200 && list && list->is(T::Array)) offers = json::serialize(*list);
            else offersProblem = "http." + std::to_string(w.status);
        } catch (const Error& e) {
            offersProblem = e.code;
        }
    }
    auto field = [&](const char* k) { const Value* v = lic::claim(claims, k); return v ? json::serialize(*v) : std::string("null"); };
    long long seq = 0;
    lic::claim_int(claims, "catalog_seq", seq);
    set_text(ctx.result, json::object({{"product", json::object({{"key", json::quote(s->pkg.product)}, {"name", field("name")},
                                                                {"summary", field("summary")}})},
                                       {"plans", field("plans")},
                                       {"addons", field("addons")},
                                       {"offers", offers},
                                       {"offersProblem", offersProblem.empty() ? "null" : json::quote(offersProblem)},
                                       {"locale", field("locale")},
                                       {"catalogSeq", json::number(seq)},
                                       {"fromCache", json::boolean(fromCache)},
                                       {"catalog", json::quote(jws)}}));
}

void license_checkout_url(Context& ctx) {
    auto s = session_of(ctx);
    const std::string plan = ctx.args.required(0, "tarif");
    if (!lic::is_plan_key(plan)) throw Error(err::InvalidParameter, "Tarif ungültig", json::object({{"field", json::quote("tarif")}}));
    const Value opts = options_of(ctx, 1, "optionen");
    std::string installationId = text_option(opts, "installationId");
    const std::string storeText = text_option(opts, "store");
    if (!storeText.empty()) installationId = lic::read_store(s->pkg, parse_json(storeText, "store", err::LicenseStoreInvalid)).installationId;
    if (installationId.empty()) installationId = lic::new_uuid_v4();
    if (!lic::is_uuid_v4(installationId))
        throw Error(err::InvalidParameter, "installationId ist keine UUID", json::object({{"field", json::quote("installationId")}}));
    OpenPurchase p;
    p.id = lic::new_purchase_key();
    p.secret = lic::new_purchase_secret();
    p.installationId = installationId;
    p.plan = plan;
    p.createdAt = real_now();
    lic::Query q{{"kauf", p.id}, {"inst", installationId}, {"h", lic::sha256_hex(p.secret)}};
    const std::string seats = text_option(opts, "seats");
    if (!seats.empty()) q.emplace_back("menge", seats);
    if (const Value* addons = lic::claim(opts, "addons"); addons && addons->is(T::Array) && !addons->items.empty()) {
        std::string joined;
        for (const auto& a : addons->items) joined += (joined.empty() ? "" : ",") + a.text();
        q.emplace_back("module", joined);
    }
    for (const auto& [opt, param] : std::vector<std::pair<const char*, const char*>>{
             {"coupon", "gutschein"}, {"language", "sprache"}, {"email", "email"}, {"provider", "anbieter"}}) {
        const std::string v = text_option(opts, opt);
        if (!v.empty()) q.emplace_back(param, v);
    }
    const std::string url = lic::checkout_url(s->pkg, plan, q);
    auto list = read_purchases(*s);
    lic::add_purchase(list, p);
    write_purchases(*s, list);
    set_text(ctx.result, json::object({{"url", json::quote(url)}, {"purchaseId", json::quote(p.id)},
                                       {"installationId", json::quote(installationId)}}));
}

void license_checkout_status(Context& ctx) {
    auto s = session_of(ctx);
    const std::string id = ctx.args.required(0, "purchaseId");
    const Value opts = options_of(ctx, 1, "optionen");
    const auto list = read_purchases(*s);
    auto it = std::find_if(list.begin(), list.end(), [&](const OpenPurchase& p) { return p.id == id; });
    if (it == list.end())
        throw Error(err::LicensePurchaseUnknown, "Diese Kaufabsicht ist auf diesem Rechner nicht (mehr) offen",
                    json::object({{"purchaseId", json::quote(id)}}));
    const OpenPurchase p = *it;
    const lic::Installation in = installation_of(*s, p.installationId, &opts);
    const lic::Request r = lic::purchase_status_request(s->pkg, p.id, p.secret, in);
    Wire w;
    try {
        w = send(*s, r, std::string());
        const lic::PurchaseStatus st = lic::read_purchase_status(w.status, w.body);
        if (st.status.empty()) (void)lic::read_response(s->pkg, *s->keys, r, in, w.status, w.body, nullptr);  // Fehler des Servers
        if (!st.claimed) {
            if (st.status == "expired" || st.status == "failed") forget_purchase(*s, p.id);
            return set_text(ctx.result, json::object({{"status", json::quote(st.status)}, {"purchaseId", json::quote(p.id)},
                                                      {"expiresAt", st.expiresAt.empty() ? "null" : json::quote(st.expiresAt)}}));
        }
        std::string state;
        const Value store = finish_activation(*s, p.installationId, r, in, w, state);
        forget_purchase(*s, p.id);
        set_text(ctx.result, json::object({{"status", json::quote("claimed")}, {"purchaseId", json::quote(p.id)},
                                           {"planKey", json::quote(st.planKey)}, {"state", state}, {"store", json::serialize(store)}}));
    } catch (const Error& e) {
        note_problem(*s, e);
        // Noch nicht geöffnet (404) bzw. Zahlung in Arbeit (409): kein Fehler für die Prüfschleife der Lösung
        if (error_code_is(e, "purchase.unknown"))
            return set_text(ctx.result, json::object({{"status", json::quote("not_started")}, {"purchaseId", json::quote(p.id)}}));
        if (error_code_is(e, "purchase.not_ready"))
            return set_text(ctx.result, json::object({{"status", json::quote("processing")}, {"purchaseId", json::quote(p.id)}}));
        throw;
    }
}

void license_upgrade_url(Context& ctx) {
    auto s = session_of(ctx);
    const Value store = parse_json(ctx.args.required(0, "store"), "store", err::LicenseStoreInvalid);
    const std::string plan = ctx.args.required(1, "zieltarif");
    if (!lic::is_plan_key(plan)) throw Error(err::InvalidParameter, "Zieltarif ungültig", json::object({{"field", json::quote("zieltarif")}}));
    const Value opts = options_of(ctx, 2, "optionen");
    std::string kind = text_option(opts, "kind");
    if (kind.empty()) kind = "upgrade";
    if (kind != "upgrade" && kind != "change" && kind != "renew" && kind != "addon" && kind != "seats")
        throw Error(err::InvalidParameter, "kind: upgrade, change, renew, addon oder seats", json::object({{"field", json::quote("kind")}}));
    lic::StoreInfo info;
    const Secret secret = active_secret(*s, store, info);
    lic::Query q{{"art", kind}};
    const std::string seats = text_option(opts, "seats");
    if (!seats.empty()) q.emplace_back("menge", seats);
    const std::string language = text_option(opts, "language");
    if (!language.empty()) q.emplace_back("sprache", language);
    const long long now = real_now();  // Server prüft mit seiner Uhr; die Testuhr gilt nur für Nachweise
    const std::string url = lic::signed_url(s->pkg, "/upgrade/" + s->pkg.product + "/" + plan, q, secret.activationId, secret.urlKey, now);
    set_text(ctx.result, json::object({{"url", json::quote(url)}, {"kind", json::quote(kind)},
                                       {"expiresAt", json::quote(lic::format_utc(now + lic::kSignedUrlSeconds))}}));
}

void license_portal_url(Context& ctx) {
    auto s = session_of(ctx);
    const Value store = parse_json(ctx.args.required(0, "store"), "store", err::LicenseStoreInvalid);
    std::string area = ctx.args.has(1) ? ctx.args.text(1) : std::string();
    if (area.empty()) area = "status";
    if (area != "status" && area != "upgrade" && area != "downloads" && area != "installation")
        throw Error(err::InvalidParameter, "bereich: status, upgrade, downloads oder installation", json::object({{"field", json::quote("bereich")}}));
    lic::StoreInfo info;
    const Secret secret = active_secret(*s, store, info);
    const long long now = real_now();
    const std::string url = lic::signed_url(s->pkg, "/portal/lizenz", {{"bereich", area}}, secret.activationId, secret.urlKey, now);
    set_text(ctx.result, json::object({{"url", json::quote(url)}, {"expiresAt", json::quote(lic::format_utc(now + lic::kSignedUrlSeconds))}}));
}

void license_start_trial(Context& ctx) {
    auto s = session_of(ctx);
    const Value opts = options_of(ctx, 0, "optionen");
    std::string installationId = text_option(opts, "installationId");
    if (installationId.empty() || text_option(opts, "newInstallation") == "1") installationId = lic::new_uuid_v4();
    const lic::Installation in = installation_of(*s, installationId, &opts);
    const lic::Request r = lic::trial_request(s->pkg, text_option(opts, "plan"), text_option(opts, "email"), in);
    try {
        const Wire w = send(*s, r, std::string());
        std::string state;
        const Value store = finish_activation(*s, installationId, r, in, w, state);
        std::string trial = "null";
        try {
            const Value doc = json::parse(w.body);
            const Value* data = lic::claim(doc, "data");
            if (const Value* t = data ? lic::claim(*data, "trial") : nullptr; t && t->is(T::Object)) trial = json::serialize(*t);
        } catch (const Error&) {
        }
        set_text(ctx.result, json::object({{"state", state}, {"store", json::serialize(store)}, {"trial", trial}}));
    } catch (const Error& e) {
        note_problem(*s, e);
        throw;
    }
}

void license_diagnose(Context& ctx) {
    auto s = session_of(ctx, false);
    std::vector<std::pair<std::string, std::string>> m{{"plugin", json::quote(GFM_VERSION)},
                                                       {"platform", json::quote(platform_id())},
                                                       {"configured", json::boolean(s != nullptr)},
                                                       {"engine", client().status_json()}};
    if (s) {
        std::lock_guard<std::mutex> l(g_m);
        m.insert(m.end(), {{"product", json::quote(s->pkg.product)},
                           {"issuer", json::quote(s->pkg.issuer)},
                           {"environment", json::quote(s->pkg.environment)},
                           {"solution", json::object({{"name", json::quote(s->solutionName)},
                                                      {"version", json::quote(s->solutionVersion)},
                                                      {"releaseSeq", json::number(s->releaseSeq)}})},
                           {"mode", json::quote(s->mode)},
                           {"store", json::quote(s->store->kind())},
                           {"keys", json::array([&] {
                                std::vector<std::string> k;
                                for (const auto& kid : s->keys->kids()) k.push_back(json::quote(kid));
                                return k;
                            }())},
                           {"test", json::object({{"clock", s->testClock ? json::quote(lic::format_utc(s->clock)) : "null"},
                                                  {"hostId", json::boolean(!s->testHostId.empty())}})},
                           {"now", json::quote(lic::format_utc(now_of(*s)))},
                           {"lastStateAt", s->lastStateAt.empty() ? "null" : json::quote(s->lastStateAt)},
                           {"lastNetworkAt", s->lastNetwork.empty() ? "null" : json::quote(s->lastNetwork)},
                           {"lastServerTime", s->lastServerTime.empty() ? "null" : json::quote(s->lastServerTime)},
                           {"lastProblem", s->lastProblem.empty() ? "null" : json::quote(s->lastProblem)}});
    }
    set_text(ctx.result, json::object(m));
}

}  // namespace

engine::Client& license_engine() { return client(); }

void license_release_session(fmx::ptrtype session) {
    std::lock_guard<std::mutex> l(g_m);
    g_sessions.erase(session);
}

void license_shutdown() {
    // Sitzungen vor dem Entladen freigeben, solange alle statischen Objekte noch leben
    std::map<fmx::ptrtype, Solutions> weg;
    {
        std::lock_guard<std::mutex> l(g_m);
        weg.swap(g_sessions);
    }
    weg.clear();
    client().shutdown();
}

void register_license_module() {
    const std::string pl = "mac,win,linux";
    auto reg = [&](const char* name, const char* sig, const char* desc, int mn, int mx, Handler h) {
        register_function({name, sig, desc, mn, mx, pl, true, h});
    };
    reg("License.Configure", "License.Configure ( json )",
        "Integrationspaket und Lösung für diese Sitzung: package, solution {name, version, releaseSeq}, mode, store, test",
        1, 1, license_configure);
    reg("License.Activate", "License.Activate ( schlüssel { ; optionen } )",
        "Aktiviert diese Installation beim Lizenzserver; JSON {state, store}. optionen: installationId, newInstallation, hostLabel, locale",
        1, 2, license_activate);
    reg("License.Validate", "License.Validate ( store )", "Erneuert die Nachweise beim Lizenzserver; JSON {state, store}", 1, 1,
        license_validate);
    reg("License.Deactivate", "License.Deactivate ( store )", "Löst diese Installation beim Lizenzserver; JSON {state, store}", 1, 1,
        license_deactivate);
    reg("License.Verify", "License.Verify ( store )",
        "Prüft offline: access (full, read_only, none), run, write, updates, support, reason, Fristen, Merkmale", 1, 1, license_verify);
    reg("License.State", "License.State", "Letzter Zustand dieser Sitzung (JSON) oder leer", 0, 0, license_state);
    reg("License.Allowed", "License.Allowed ( recht )", "1, wenn das Recht gilt: run, write, updates, support oder ein Zusatzmodul",
        1, 1, license_allowed);
    reg("License.Feature", "License.Feature ( name )", "Merkmal des Tarifs bzw. seats, edition, model, plan, licensee, accessUntil",
        1, 1, license_feature);
    reg("License.HostHash", "License.HostHash", "Kennung dieses Rechners für dieses Produkt (Hash, nie die Maschinenkennung)", 0, 0,
        license_host_hash);
    reg("License.Forget", "License.Forget ( installationId )", "Löscht Token und Schlüssel dieser Installation nur auf diesem Rechner",
        1, 1, license_forget);
    reg("License.Diagnose", "License.Diagnose", "Versionen, Modus, Speicherart, Zeitpunkte, letzter Fehler – ohne Geheimnisse", 0, 0,
        license_diagnose);
    // Verkauf (M2)
    reg("License.AvailablePlans", "License.AvailablePlans ( { optionen } )",
        "Tarife und Module aus dem signierten Katalog, mit store auch Angebote; optionen: locale, catalog, refresh, store", 0, 1,
        license_available_plans);
    reg("License.CheckoutURL", "License.CheckoutURL ( tarif { ; optionen } )",
        "Kaufadresse mit Kaufabsicht; JSON {url, purchaseId, installationId}. optionen: seats, addons, coupon, language, email, provider, store",
        1, 2, license_checkout_url);
    reg("License.CheckoutStatus", "License.CheckoutStatus ( purchaseId { ; optionen } )",
        "Stand eines Kaufs; bei claimed aktiviert: JSON {status, state, store}. Sonst not_started, open, processing, expired", 1, 2,
        license_checkout_status);
    reg("License.UpgradeURL", "License.UpgradeURL ( store ; zieltarif { ; optionen } )",
        "Signierte Adresse für Upgrade, Tarifwechsel, Verlängerung, Modul oder Nutzer (15 Minuten); optionen: kind, seats, language", 2, 3,
        license_upgrade_url);
    reg("License.PortalURL", "License.PortalURL ( store { ; bereich } )",
        "Signierte Adresse des Lizenzportals für diese Lizenz (15 Minuten); bereich: status, upgrade, downloads, installation", 1, 2,
        license_portal_url);
    reg("License.StartTrial", "License.StartTrial ( { optionen } )",
        "Test- bzw. Gratislizenz zum Selbstabruf; JSON {state, store, trial}. optionen: plan, email, installationId, locale, hostLabel", 0, 1,
        license_start_trial);
    register_license_admin_module();
}

}  // namespace gfm
