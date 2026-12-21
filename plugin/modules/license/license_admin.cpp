// gFM Core – Modul LicenseAdmin: Verwaltung des Schall-Lizenzservers aus FileMaker (Block 12, M3)
//
// Planung: docs/LIZENZSERVER-M3.md 4.2, Vertrag API-CONTRACT-MANAGE-v1 (Lizenzserver 2).
//   Kopplung     LicenseAdmin.Pair erzeugt einen nicht exportierbaren P-256-Schlüssel im Schlüsselspeicher
//                (device_key.h) und koppelt ihn mit den Zugangsdaten der Konsole bzw. einem Kopplungscode
//   Anfragen     LicenseAdmin.Call signiert jede Anfrage (GFM-MANAGE-1, manage.h) und sendet sie über die
//                Lizenz-Engine; Idempotenzschlüssel automatisch; Antworten (auch Ablehnungen) als Ergebnis
//   Verbindungen <config_dir>/license-admin/connections.json – Server, Geräte-ID, Schlüsselkennung, keine Geheimnisse
// Nur am Arbeitsplatz (FileMaker Pro unter macOS und Windows); FileMaker Server, Linux: LICENSEADMIN_UNSUPPORTED.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include "core/fmx.h"
#include "core/settings.h"
#include "engine/engine_client.h"
#include "gfm/errors.h"
#include "license/claims.h"
#include "license/device_key.h"
#include "license/jws.h"
#include "license/manage.h"
#include "license_internal.h"
#include "util/util.h"

namespace gfm {
namespace {

namespace lic = license;
using json::Value;
using T = json::Value::Type;

constexpr long long kTimeoutMs = 30000;
std::mutex g_connections;  // Verbindungsdatei: lesen, ändern, schreiben

long long now_s() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string connections_file() {
    const std::string dir = settings::config_dir();
    if (dir.empty()) throw Error(err::LicenseAdminStore, "Einstellungsordner von gFM Core nicht bestimmbar");
    return dir + "/license-admin/connections.json";
}

void require_workstation() {
    if (!has_user_interface() || !lic::device_keys_supported())
        throw Error(err::LicenseAdminUnsupported,
                    "Die Verwaltung des Lizenzservers läuft nur am Arbeitsplatz (FileMaker Pro unter macOS oder Windows)");
}

Value parse_object(const std::string& text, const char* name) {
    if (text.empty()) return Value{};
    try {
        Value v = json::parse(text);
        if (v.is(T::Object)) return v;
    } catch (const Error&) {
    }
    throw Error(err::LicenseAdminInvalid, std::string(name) + " ist kein JSON-Objekt", json::object({{"field", json::quote(name)}}));
}

std::string text_of(const Value& o, const char* key) {
    const Value* v = o.get(key);
    return v && v->is(T::String) ? v->s : std::string();
}

lic::ManageConnection find_connection(const std::string& name) {
    std::lock_guard<std::mutex> l(g_connections);
    for (const auto& c : lic::read_connections(connections_file()))
        if (c.name == name) return c;
    throw Error(err::LicenseAdminNotPaired, "Keine Verbindung „" + name + "“ auf diesem Rechner: zuerst LicenseAdmin.Pair",
                json::object({{"connection", json::quote(name)}}));
}

void update_connection(const std::string& name, long long clockOffset, bool touch) {
    std::lock_guard<std::mutex> l(g_connections);
    const std::string file = connections_file();
    auto list = lic::read_connections(file);
    for (auto& c : list) {
        if (c.name != name) continue;
        c.clockOffset = clockOffset;
        if (touch) c.lastUsedAt = lic::format_utc(now_s());
    }
    lic::write_connections(file, list);
}

// ---- Netz über die Lizenz-Engine --------------------------------------------------------------------------------------

struct Reply {
    int status = 0;
    std::string body;
    bool replayed = false;
};

Reply http(const std::string& server, const std::string& method, const std::string& path, const std::string& query,
           const std::vector<std::pair<std::string, std::string>>& headers, const std::string& body) {
    try {
        Value allow = engine::object();
        engine::put(allow, "issuer", engine::string_value(server));
        Value test;
        test.type = T::Bool;
        test.b = server.rfind("http://127.0.0.1", 0) == 0;  // Klartext nur zum lokalen Testserver
        engine::put(allow, "test", test);
        license_engine().run("allow", allow, 10000);
        Value req = engine::object();
        engine::put(req, "url", engine::string_value(server + path + (query.empty() ? "" : "?" + query)));
        engine::put(req, "method", engine::string_value(method));
        Value list;
        list.type = T::Array;
        for (const auto& h : headers) {
            Value pair;
            pair.type = T::Array;
            pair.items = {engine::string_value(h.first), engine::string_value(h.second)};
            list.items.push_back(pair);
        }
        engine::put(req, "headers", list);
        engine::put(req, "body", engine::string_value(body));
        engine::put(req, "timeoutMs", engine::number_value(kTimeoutMs));
        const Value res = json::parse(license_engine().run("http", req, kTimeoutMs + 15000));
        Reply r;
        if (const Value* st = res.get("status")) r.status = static_cast<int>(st->integer(0));
        if (const Value* b = res.get("body")) r.body = b->text();
        if (const Value* hs = res.get("headers"); hs && hs->is(T::Array))
            for (const Value& h : hs->items)
                if (h.items.size() == 2 && utf::to_lower_ascii(h.items[0].s) == "idempotent-replayed") r.replayed = h.items[1].s == "true";
        return r;
    } catch (const Error& e) {
        if (e.num >= 12000 && e.num < 13000) throw;
        throw Error(err::LicenseAdminNetwork, std::string("Lizenzserver nicht erreichbar: ") + e.what(),
                    e.detail.empty() ? std::string() : e.detail);
    }
}

std::vector<std::pair<std::string, std::string>> base_headers() {
    return {{"Accept", "application/json"}, {"Content-Type", "application/json"}, {"X-Request-Id", lic::new_uuid_v4()}};
}

// Signierte Anfrage; bei Uhrabweichung einmal mit der Serverzeit wiederholen
Reply signed_request(lic::ManageConnection& c, const std::string& method, const lic::ManageTarget& target, const std::string& body,
                     const std::string& totp, const std::string& idempotencyKey) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        const long long ts = now_s() + c.clockOffset;
        const std::string nonce = lic::new_manage_nonce();
        const std::string canonical = lic::manage_canonical(method, target.path, target.query, body, ts, nonce, c.deviceId);
        const std::string sig = lic::base64url_encode(lic::device_sign(c.keyId, canonical));
        auto headers = base_headers();
        headers.emplace_back("X-Device", c.deviceId);
        headers.emplace_back("X-Timestamp", std::to_string(ts));
        headers.emplace_back("X-Nonce", nonce);
        headers.emplace_back("X-Signature", sig);
        if (!totp.empty()) headers.emplace_back("X-TOTP", totp);
        if (!idempotencyKey.empty()) headers.emplace_back("Idempotency-Key", idempotencyKey);
        Reply r = http(c.server, method, target.path, target.query, headers, body);
        if (r.status == 401 && attempt == 0) {
            try {
                const Value doc = json::parse(r.body);
                const Value* e = doc.get("error");
                const Value* code = e ? e->get("code") : nullptr;
                const Value* details = e ? e->get("details") : nullptr;
                long long serverTime = 0;
                if (code && code->s == "manage.clock_skew" && details && lic::parse_utc(details->get("server_time"), serverTime)) {
                    c.clockOffset = serverTime - now_s();
                    update_connection(c.name, c.clockOffset, false);
                    continue;
                }
            } catch (const Error&) {
            }
        }
        if (r.status >= 200 && r.status < 300) update_connection(c.name, c.clockOffset, true);
        return r;
    }
    throw Error(err::LicenseAdminNetwork, "Uhrzeit weicht vom Server ab und ließ sich nicht abgleichen");
}

// {status, ok, data|error, requestId, replayed} aus der Antwort des Servers
std::string result_json(const Reply& r) {
    Value doc;
    try {
        doc = json::parse(r.body);
    } catch (const Error&) {
        throw Error(err::LicenseAdminResponse, "Antwort des Lizenzservers ist kein JSON",
                    json::object({{"status", json::number(r.status)}}));
    }
    const bool ok = r.status >= 200 && r.status < 300;
    const Value* data = doc.get("data");
    const Value* error = doc.get("error");
    const Value* rid = doc.get("request_id");
    std::vector<std::pair<std::string, std::string>> m{{"status", json::number(r.status)}, {"ok", json::boolean(ok)}};
    if (ok) m.emplace_back("data", data ? json::serialize(*data) : "null");
    else m.emplace_back("error", error ? json::serialize(*error) : json::object({{"code", json::quote("http." + std::to_string(r.status))}}));
    m.emplace_back("requestId", rid && rid->is(T::String) ? json::quote(rid->s) : "null");
    m.emplace_back("replayed", json::boolean(r.replayed));
    return json::object(m);
}

std::string error_code_of(const Reply& r) {
    try {
        const Value doc = json::parse(r.body);
        const Value* e = doc.get("error");
        const Value* c = e ? e->get("code") : nullptr;
        if (c && c->is(T::String)) return c->s;
    } catch (const Error&) {
    }
    return "http." + std::to_string(r.status);
}

// ---- Befehle ----------------------------------------------------------------------------------------------------------

void admin_pair(Context& ctx) {
    require_workstation();
    const std::string name = ctx.args.required(0, "verbindung");
    if (!lic::is_connection_name(name))
        throw Error(err::LicenseAdminInvalid, "verbindung: 1–64 Zeichen, Buchstaben, Ziffern, . _ - und Leerzeichen",
                    json::object({{"field", json::quote("verbindung")}}));
    const std::string server = lic::manage_server_base(ctx.args.required(1, "serverURL"));
    const Value access = parse_object(ctx.args.required(2, "zugang"), "zugang");
    const Value opts = parse_object(ctx.args.text(3), "optionen");
    std::string deviceName = text_of(opts, "name");
    if (deviceName.empty()) deviceName = std::string("gFM Core (") + platform_id() + ")";
    const Value* replace = opts.get("replace");
    const bool replaceExisting = replace && replace->is(T::Bool) && replace->b;

    std::vector<std::pair<std::string, std::string>> body;
    if (!text_of(access, "code").empty()) {
        body.emplace_back("code", json::quote(text_of(access, "code")));
    } else if (!text_of(access, "username").empty() && !text_of(access, "password").empty() && !text_of(access, "totp").empty()) {
        body.emplace_back("username", json::quote(text_of(access, "username")));
        body.emplace_back("password", json::quote(text_of(access, "password")));
        body.emplace_back("totp", json::quote(text_of(access, "totp")));
    } else {
        throw Error(err::LicenseAdminInvalid, "zugang: {username, password, totp} oder {code}", json::object({{"field", json::quote("zugang")}}));
    }
    {
        std::lock_guard<std::mutex> l(g_connections);
        for (const auto& c : lic::read_connections(connections_file()))
            if (c.name == name && !replaceExisting)
                throw Error(err::LicenseAdminExists, "Verbindung „" + name + "“ gibt es schon (Option replace: true ersetzt sie)",
                            json::object({{"connection", json::quote(name)}}));
    }

    const std::string keyId = lic::new_key_id();
    const std::string point = lic::create_device_key(keyId, "gFM Core Lizenzverwaltung – " + name);
    try {
        body.emplace_back("name", json::quote(deviceName));
        body.emplace_back("platform", json::quote(platform_id()));
        body.emplace_back("public_key", json::quote(lic::base64url_encode(point)));
        const Reply r = http(server, "POST", std::string(lic::kManagePrefix) + "/pair", "", base_headers(), json::object(body));
        if (r.status != 201) {
            const std::string code = error_code_of(r);
            throw Error(err::LicenseAdminRefused, "Kopplung abgelehnt (" + code + ")",
                        json::object({{"status", json::number(r.status)}, {"code", json::quote(code)}}));
        }
        const Value doc = json::parse(r.body);
        const Value* data = doc.get("data");
        if (!data || !data->get("device_id") || !data->get("signature") || data->get("signature")->s != lic::kManageSignature)
            throw Error(err::LicenseAdminResponse, "Antwort der Kopplung unvollständig oder unbekanntes Signaturverfahren");
        lic::ManageConnection c;
        c.name = name;
        c.server = server;
        c.deviceId = data->get("device_id")->s;
        c.keyId = keyId;
        c.deviceName = data->get("name") ? data->get("name")->s : deviceName;
        c.environment = data->get("environment") ? data->get("environment")->s : std::string();
        c.pairedAt = lic::format_utc(now_s());
        c.lastUsedAt = c.pairedAt;
        long long serverTime = 0;
        if (lic::parse_utc(data->get("server_time"), serverTime)) c.clockOffset = serverTime - now_s();
        if (std::llabs(c.clockOffset) < 5) c.clockOffset = 0;
        std::string oldKey;
        {
            std::lock_guard<std::mutex> l(g_connections);
            const std::string file = connections_file();
            auto list = lic::read_connections(file);
            for (const auto& o : list)
                if (o.name == name) oldKey = o.keyId;
            list.erase(std::remove_if(list.begin(), list.end(), [&](const lic::ManageConnection& o) { return o.name == name; }), list.end());
            list.push_back(c);
            lic::write_connections(file, list);
        }
        if (!oldKey.empty()) {
            try {
                lic::delete_device_key(oldKey);
            } catch (const Error&) {
            }
        }
        set_text(ctx.result, lic::connection_json(c));
    } catch (...) {
        try {
            lic::delete_device_key(keyId);
        } catch (const Error&) {
        }
        throw;
    }
}

void admin_call(Context& ctx) {
    require_workstation();
    lic::ManageConnection c = find_connection(ctx.args.required(0, "verbindung"));
    std::string method = ctx.args.required(1, "methode");
    std::transform(method.begin(), method.end(), method.begin(), [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    if (method != "GET" && method != "POST")
        throw Error(err::LicenseAdminInvalid, "methode: GET oder POST", json::object({{"field", json::quote("methode")}}));
    const Value opts = parse_object(ctx.args.text(4), "optionen");
    const lic::ManageTarget target = lic::manage_target(ctx.args.required(2, "pfad"), opts.get("query"));
    std::string body;
    if (method == "POST") {
        const std::string text = ctx.args.text(3);
        body = text.empty() ? "{}" : json::serialize(parse_object(text, "json"));
    } else if (!ctx.args.text(3).empty()) {
        throw Error(err::LicenseAdminInvalid, "json nur bei POST; Parameter für GET im Pfad oder in optionen.query",
                    json::object({{"field", json::quote("json")}}));
    }
    const std::string totp = text_of(opts, "totp");
    std::string key = text_of(opts, "idempotencyKey");
    if (method == "POST" && key.empty()) key = lic::new_uuid_v4();
    const Reply r = signed_request(c, method, target, body, totp, method == "POST" ? key : std::string());
    std::string out = result_json(r);
    if (method == "POST") {
        // Schlüssel zurückgeben, damit ein Script nach einem Netzfehler genau diese Anfrage wiederholen kann
        out.pop_back();
        out += ",\"idempotencyKey\":" + json::quote(key) + "}";
    }
    set_text(ctx.result, out);
}

void admin_status(Context& ctx) {
    const bool supported = has_user_interface() && lic::device_keys_supported();
    const std::string name = ctx.args.text(0);
    if (!name.empty()) {
        const lic::ManageConnection c = find_connection(name);
        std::string out = lic::connection_json(c);
        out.pop_back();
        out += ",\"keyPresent\":" + json::boolean(supported && lic::device_key_exists(c.keyId)) + "}";
        set_text(ctx.result, out);
        return;
    }
    std::vector<std::string> items;
    {
        std::lock_guard<std::mutex> l(g_connections);
        for (const auto& c : lic::read_connections(connections_file())) items.push_back(lic::connection_json(c));
    }
    set_text(ctx.result, json::object({{"supported", json::boolean(supported)}, {"connections", json::array(items)}}));
}

void admin_unpair(Context& ctx) {
    require_workstation();
    lic::ManageConnection c = find_connection(ctx.args.required(0, "verbindung"));
    std::string server = "revoked";
    try {
        const Reply r = signed_request(c, "POST", lic::manage_target("/devices/self/revoke", nullptr), "{}", "", lic::new_uuid_v4());
        if (r.status == 401) server = "already_inactive";
        else if (r.status < 200 || r.status >= 300) server = "refused:" + error_code_of(r);
    } catch (const Error& e) {
        if (e.num != err::LicenseAdminNetwork.num && e.num != err::LicenseAdminKey.num) throw;
        server = e.num == err::LicenseAdminKey.num ? "key_missing" : "unreachable";
    }
    {
        std::lock_guard<std::mutex> l(g_connections);
        const std::string file = connections_file();
        auto list = lic::read_connections(file);
        list.erase(std::remove_if(list.begin(), list.end(), [&](const lic::ManageConnection& o) { return o.name == c.name; }), list.end());
        lic::write_connections(file, list);
    }
    lic::delete_device_key(c.keyId);
    set_text(ctx.result, json::object({{"connection", json::quote(c.name)}, {"server", json::quote(server)}, {"removed", "true"}}));
}

void admin_console_url(Context& ctx) {
    require_workstation();
    lic::ManageConnection c = find_connection(ctx.args.required(0, "verbindung"));
    const std::string totp = ctx.args.required(1, "totp");
    const Reply r = signed_request(c, "POST", lic::manage_target("/console-link", nullptr), "{}", totp, std::string());
    if (r.status == 401 && error_code_of(r) == "manage.device_inactive")
        throw Error(err::LicenseAdminInactive, "Gerät ist widerrufen oder abgelaufen: Verbindung neu koppeln",
                    json::object({{"connection", json::quote(c.name)}}));
    if (r.status != 200) {
        const std::string code = error_code_of(r);
        throw Error(err::LicenseAdminRefused, "Konsolenlink abgelehnt (" + code + ")",
                    json::object({{"status", json::number(r.status)}, {"code", json::quote(code)}}));
    }
    const Value doc = json::parse(r.body);
    const Value* data = doc.get("data");
    const Value* url = data ? data->get("url") : nullptr;
    if (!url || !url->is(T::String)) throw Error(err::LicenseAdminResponse, "Antwort ohne Adresse");
    set_text(ctx.result, url->s);
}

}  // namespace

void register_license_admin_module() {
    const std::string pl = "mac,win,linux";
    auto reg = [&](const char* name, const char* sig, const char* desc, int mn, int mx, Handler h) {
        register_function({name, sig, desc, mn, mx, pl, true, h});
    };
    reg("LicenseAdmin.Pair", "LicenseAdmin.Pair ( verbindung ; serverURL ; zugang { ; optionen } )",
        "Koppelt diesen Arbeitsplatz mit einem Lizenzserver; zugang: {username, password, totp} oder {code}; optionen: name, replace",
        3, 4, admin_pair);
    reg("LicenseAdmin.Call", "LicenseAdmin.Call ( verbindung ; methode ; pfad { ; json { ; optionen } } )",
        "Signierte Anfrage an /v1/manage; JSON {status, ok, data|error, requestId, replayed}; optionen: query, totp, idempotencyKey",
        3, 5, admin_call);
    reg("LicenseAdmin.Status", "LicenseAdmin.Status ( { verbindung } )",
        "Verbindungen auf diesem Rechner (ohne Netz): Server, Umgebung, Gerät, gekoppelt, zuletzt benutzt", 0, 1, admin_status);
    reg("LicenseAdmin.Unpair", "LicenseAdmin.Unpair ( verbindung )",
        "Meldet das Gerät am Server ab (wenn erreichbar) und löscht Schlüssel und Verbindung", 1, 1, admin_unpair);
    reg("LicenseAdmin.ConsoleURL", "LicenseAdmin.ConsoleURL ( verbindung ; totp )",
        "Einmal-Link in die Konsole des Lizenzservers (120 Sekunden)", 2, 2, admin_console_url);
}

}  // namespace gfm
