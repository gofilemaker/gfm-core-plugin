// gFM Core – Lizenzmodul: Protokoll zum Lizenzserver (siehe protocol.h)
#include "license/protocol.h"
#include "license/sales.h"

#include <algorithm>

#include "license/claims.h"

namespace gfm::license {

namespace {

using V = json::Value;
using T = json::Value::Type;

bool is_lower_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }
bool is_alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

std::string trim_slash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

[[noreturn]] void config_invalid(const std::string& field, const std::string& msg) {
    throw Error(err::LicenseConfigInvalid, msg, json::object({{"field", json::quote(field)}}));
}
[[noreturn]] void param_invalid(const std::string& field, const std::string& msg) {
    throw Error(err::InvalidParameter, msg, json::object({{"field", json::quote(field)}}));
}
[[noreturn]] void response_invalid(const std::string& reason, const std::string& extra = {}) {
    std::vector<std::pair<std::string, std::string>> d{{"reason", json::quote(reason)}};
    if (!extra.empty()) d.emplace_back("proof", json::quote(extra));
    throw Error(err::LicenseResponseInvalid, "Antwort des Lizenzservers passt nicht zur Anfrage (" + reason + ")", json::object(d));
}

// https://host[:port][/pfad] bzw. nur mit Testschlüsseln http://127.0.0.1[:port][/pfad]
bool issuer_ok(const std::string& s, bool test) {
    std::string rest;
    if (s.rfind("https://", 0) == 0) {
        rest = s.substr(8);
    } else if (test && s.rfind("http://127.0.0.1", 0) == 0) {
        rest = s.substr(7);
    } else {
        return false;
    }
    const size_t slash = rest.find('/');
    const std::string authority = rest.substr(0, slash);
    const std::string path = slash == std::string::npos ? std::string() : rest.substr(slash);
    const size_t colon = authority.find(':');
    const std::string host = authority.substr(0, colon);
    if (host.empty() || host.size() > 253 || host.front() == '.' || host.front() == '-') return false;
    for (char c : host)
        if (!is_alnum(c) && c != '.' && c != '-') return false;
    if (colon != std::string::npos) {
        const std::string port = authority.substr(colon + 1);
        if (port.empty() || port.size() > 5) return false;
        for (char c : port)
            if (c < '0' || c > '9') return false;
        if (std::stol(port) < 1 || std::stol(port) > 65535) return false;
    }
    for (char c : path)
        if (!is_alnum(c) && std::string("/._~-").find(c) == std::string::npos) return false;
    return path.find("//") == std::string::npos && path.find("/../") == std::string::npos;
}

// ^[0-9A-Za-z][…]*$ mit erlaubten weiteren Zeichen
bool text_ok(const std::string& s, size_t max, const std::string& more) {
    if (s.empty() || s.size() > max || !is_alnum(s[0])) return false;
    for (char c : s)
        if (!is_alnum(c) && more.find(c) == std::string::npos) return false;
    return true;
}

// ^[A-Za-z]{2,3}([_-][A-Za-z0-9]{2,8})*$
bool locale_ok(const std::string& s) {
    if (s.size() > 20) return false;
    size_t i = 0;
    while (i < s.size() && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z'))) ++i;
    if (i < 2 || i > 3) return false;
    while (i < s.size()) {
        if (s[i] != '_' && s[i] != '-') return false;
        size_t j = ++i;
        while (j < s.size() && is_alnum(s[j])) ++j;
        if (j - i < 2 || j - i > 8) return false;
        i = j;
    }
    return true;
}

size_t utf8_length(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

std::string installation_json(const Installation& in, bool activation) {
    std::vector<std::pair<std::string, std::string>> m{{"installation_id", json::quote(in.installationId)},
                                                       {"host_hash", json::quote(in.hostHash)}};
    if (activation) m.emplace_back("mode", json::quote(in.mode));
    if (!in.solutionVersion.empty()) m.emplace_back("solution_version", json::quote(in.solutionVersion));
    if (in.releaseSeq >= 0) m.emplace_back("release_seq", json::number(in.releaseSeq));
    if (!in.filemakerVersion.empty()) m.emplace_back("filemaker_version", json::quote(in.filemakerVersion));
    if (activation && !in.os.empty()) m.emplace_back("os", json::quote(in.os));
    if (!in.pluginVersion.empty()) m.emplace_back("plugin_version", json::quote(in.pluginVersion));
    if (activation && !in.locale.empty()) m.emplace_back("locale", json::quote(in.locale));
    if (activation && !in.hostLabel.empty()) m.emplace_back("host_label", json::quote(in.hostLabel));
    return json::object(m);
}

Request base_request(const Package& p, const std::string& op, const std::string& path, bool idempotent) {
    Request r;
    r.op = op;
    r.url = p.issuer + path;
    r.requestId = new_uuid_v4();
    r.nonce = new_nonce();
    if (idempotent) r.idempotencyKey = new_uuid_v4();
    r.headers = {{"Content-Type", "application/json"},
                 {"Accept", "application/json"},
                 {"X-Request-Id", r.requestId},
                 {"X-Request-Nonce", r.nonce}};
    if (idempotent) r.headers.emplace_back("Idempotency-Key", r.idempotencyKey);
    return r;
}

const V* data_field(const V& data, const char* key) {
    const V* v = claim(data, key);
    return v && !v->is(T::Null) ? v : nullptr;
}

std::string data_string(const V& data, const char* key) {
    const V* v = data_field(data, key);
    return v && v->is(T::String) ? v->s : std::string();
}

// Ein Nachweis der Antwort: echt, gebunden und zur Anfrage gehörig. Liefert die Ansprüche.
V checked_proof(const Package& p, const KeySet& keys, const std::string& jws, const char* kind, const char* slot,
                const Installation& in, const std::string& activationId, const std::string& nonce) {
    Expect e;
    e.issuer = p.issuer;
    e.product = p.product;
    e.kind = kind;
    e.installationId = in.installationId;
    e.hostHash = in.hostHash;
    ProofCheck r = verify_proof(keys, jws, e);
    if (!r.ok) response_invalid(r.reason, slot);
    if (!claim_is_string(r.claims, "request_nonce") || claim_string(r.claims, "request_nonce") != nonce) response_invalid("nonce", slot);
    if (!claim_is_string(r.claims, "activation_id") || claim_string(r.claims, "activation_id") != activationId)
        response_invalid("activation", slot);
    long long n;
    if (!claim_int(r.claims, "state_seq", n) || !claim_int(r.claims, "iat", n)) response_invalid("claims", slot);
    return r.claims;
}

std::string raw_or_null(const std::string& jws) { return jws.empty() ? "null" : json::quote(jws); }

V make_store(const Package& p, const std::string& installationId, const std::string& activationId, const std::string& mode,
             long long stateSeq, const std::string& serverTime, const std::string& lease, const std::string& grant,
             const std::string& revocation) {
    const std::string text = json::object({
        {"v", json::number(1)},
        {"issuer", json::quote(p.issuer)},
        {"product", json::quote(p.product)},
        {"installationId", json::quote(installationId)},
        {"activationId", json::quote(activationId)},
        {"mode", json::quote(mode)},
        {"stateSeq", json::number(stateSeq)},
        {"serverTime", serverTime.empty() ? "null" : json::quote(serverTime)},
        {"proofs", json::object({{"lease", raw_or_null(lease)}, {"grant", raw_or_null(grant)}, {"revocation", raw_or_null(revocation)}})},
    });
    return json::parse(text);
}

std::string proof_of(const V& store, const char* slot) {
    const V* proofs = claim(store, "proofs");
    return proofs ? claim_string(*proofs, slot) : std::string();
}

}  // namespace

// ---- Paket ------------------------------------------------------------------------------------------------------

Package parse_package(const V& pkg) {
    if (!pkg.is(T::Object)) config_invalid("package", "Integrationspaket ist kein JSON-Objekt");
    if (claim_string(pkg, "format") != "gfm-license-integration") config_invalid("format", "Kein Integrationspaket (format)");
    long long version = 0;
    if (!claim_int(pkg, "version", version) || version != 1)
        config_invalid("version", "Version des Integrationspakets nicht unterstützt (erwartet 1)");
    if (claim_string(pkg, "audience") != kAudience) config_invalid("audience", "Paket gehört nicht zu FileMaker (audience)");
    Package p;
    p.product = claim_string(pkg, "product");
    if (!text_ok(p.product, 100, "._-")) config_invalid("product", "Produktschlüssel fehlt oder ist ungültig");
    p.productName = claim_string(pkg, "productName");
    p.environment = claim_string(pkg, "environment");
    const V* keys = claim(pkg, "keys");
    if (!keys || !keys->is(T::Object) || keys->members.empty()) config_invalid("keys", "Paket enthält keine Schlüssel");
    p.testKeysOnly = true;
    for (const auto& m : keys->members) {
        if (!m.second.is(T::String)) config_invalid("keys." + m.first, "Schlüssel ist kein PEM-Text");
        p.keys.emplace_back(m.first, m.second.s);
        if (m.first.rfind("test-", 0) != 0) p.testKeysOnly = false;
    }
    p.issuer = trim_slash(claim_string(pkg, "issuer"));
    if (!issuer_ok(p.issuer, p.testKeysOnly))
        config_invalid("issuer", "Aussteller ungültig: nur https:// (http://127.0.0.1 nur mit Testschlüsseln)");
    return p;
}

KeySet keyset_of(const Package& p) {
    KeySet ks;
    for (const auto& k : p.keys) ks.add(k.first, k.second);
    return ks;
}

// ---- Installation und Anfragen -----------------------------------------------------------------------------------

void check_installation(const Installation& in, bool activation) {
    if (!is_uuid_v4(in.installationId)) param_invalid("installationId", "installationId ist keine UUID (Version 4, klein)");
    if (!is_host_hash(in.hostHash)) param_invalid("hostHash", "Host-Hash ungültig");
    if (activation && in.mode != "server" && in.mode != "single" && in.mode != "development")
        param_invalid("mode", "mode muss server, single oder development sein");
    if (in.releaseSeq > 4294967295LL) param_invalid("releaseSeq", "releaseSeq zu groß");
    if (activation && !in.os.empty() && in.os != "mac" && in.os != "win" && in.os != "linux" && in.os != "ios")
        param_invalid("os", "Betriebssystem unbekannt");
    if (!in.solutionVersion.empty() && !text_ok(in.solutionVersion, 64, ".+_-"))
        param_invalid("solution.version", "Version der Lösung ungültig (Ziffern, Buchstaben, . + _ -)");
    if (!in.filemakerVersion.empty() && !text_ok(in.filemakerVersion, 32, ". ()+_-"))
        param_invalid("filemakerVersion", "FileMaker-Version ungültig");
    if (!in.pluginVersion.empty() && !text_ok(in.pluginVersion, 64, ".+_-")) param_invalid("pluginVersion", "Plugin-Version ungültig");
    if (activation && !in.locale.empty() && !locale_ok(in.locale)) param_invalid("locale", "Sprache ungültig (z. B. de_DE)");
    if (activation && !in.hostLabel.empty()) {
        bool control = false;
        for (unsigned char c : in.hostLabel) control = control || c < 0x20 || c == 0x7F;
        if (control || utf8_length(in.hostLabel) > 120 || !utf::is_valid_utf8(in.hostLabel))
            param_invalid("hostLabel", "hostLabel: höchstens 120 Zeichen, ohne Steuerzeichen");
    }
}

std::string new_uuid_v4() {
    std::string b = random_bytes(16);
    b[6] = static_cast<char>((b[6] & 0x0F) | 0x40);
    b[8] = static_cast<char>((b[8] & 0x3F) | 0x80);
    static const char* d = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) out += '-';
        out += d[static_cast<unsigned char>(b[i]) >> 4];
        out += d[static_cast<unsigned char>(b[i]) & 15];
    }
    return out;
}

std::string new_nonce() { return base64url_encode(random_bytes(18)); }

bool is_uuid_v4(const std::string& s) {
    if (s.size() != 36) return false;
    for (size_t i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != '-') return false;
        } else if (!is_lower_hex(s[i])) {
            return false;
        }
    }
    return s[14] == '4' && (s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');
}

bool is_activation_id(const std::string& s) {
    if (s.size() != 30 || s.rfind("act_", 0) != 0) return false;
    for (size_t i = 4; i < s.size(); ++i) {
        const char c = s[i];
        const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z' && c != 'I' && c != 'L' && c != 'O' && c != 'U');
        if (!ok) return false;
    }
    return true;
}

bool is_host_hash(const std::string& s) {
    return s.size() == 64 && std::all_of(s.begin(), s.end(), is_lower_hex);
}

Request activate_request(const Package& p, const std::string& licenseKey, const Installation& in) {
    check_installation(in, true);
    if (licenseKey.empty() || licenseKey.size() > 200 ||
        !std::all_of(licenseKey.begin(), licenseKey.end(), [](char c) { return c > 0x20 && c < 0x7F; }))
        param_invalid("licenseKey", "Lizenzschlüssel fehlt oder enthält unzulässige Zeichen");
    Request r = base_request(p, "activate", "/v1/filemaker/activations", true);
    r.body = json::object({{"product_key", json::quote(p.product)},
                           {"license_key", json::quote(licenseKey)},
                           {"installation", installation_json(in, true)}});
    return r;
}

Request validate_request(const Package& p, const std::string& activationId, const Installation& in) {
    check_installation(in, false);
    if (!is_activation_id(activationId)) param_invalid("activationId", "activationId ungültig");
    Request r = base_request(p, "validate", "/v1/filemaker/activations/validate", false);
    r.body = json::object({{"product_key", json::quote(p.product)},
                           {"activation_id", json::quote(activationId)},
                           {"installation", installation_json(in, false)}});
    return r;
}

bool creates_activation(const std::string& op) { return op == "activate" || op == "purchase" || op == "trial"; }

Request purchase_status_request(const Package& p, const std::string& purchaseId, const std::string& purchaseSecret,
                                const Installation& in) {
    check_installation(in, true);
    if (purchaseId.size() != 30 || purchaseId.rfind("pur_", 0) != 0) param_invalid("purchaseId", "purchaseId ungültig");
    std::string raw;
    if (purchaseSecret.size() != 43 || !base64url_decode_strict(purchaseSecret, raw)) param_invalid("purchaseSecret", "Geheimnis ungültig");
    Request r = base_request(p, "purchase", "/v1/filemaker/purchases/status", true);
    r.body = json::object({{"product_key", json::quote(p.product)},
                           {"purchase_id", json::quote(purchaseId)},
                           {"purchase_secret", json::quote(purchaseSecret)},
                           {"installation", installation_json(in, true)}});
    return r;
}

Request trial_request(const Package& p, const std::string& planKey, const std::string& email, const Installation& in) {
    check_installation(in, true);
    if (!planKey.empty() && !is_plan_key(planKey)) param_invalid("plan", "Tarif ungültig");
    if (!email.empty() && (email.size() > 255 || email.find('@') == std::string::npos)) param_invalid("email", "E-Mail ungültig");
    Request r = base_request(p, "trial", "/v1/filemaker/trials", true);
    std::vector<std::pair<std::string, std::string>> m{{"product_key", json::quote(p.product)}};
    if (!planKey.empty()) m.emplace_back("plan_key", json::quote(planKey));
    if (!email.empty()) m.emplace_back("email", json::quote(email));
    m.emplace_back("installation", installation_json(in, true));
    r.body = json::object(m);
    return r;
}

Request offers_request(const Package& p, const std::string& activationId, const Installation& in) {
    check_installation(in, false);
    if (!is_activation_id(activationId)) param_invalid("activationId", "activationId ungültig");
    Request r = base_request(p, "offers", "/v1/filemaker/offers", false);
    r.body = json::object({{"product_key", json::quote(p.product)},
                           {"activation_id", json::quote(activationId)},
                           {"installation", json::object({{"installation_id", json::quote(in.installationId)},
                                                           {"host_hash", json::quote(in.hostHash)}})}});
    return r;
}

Request catalog_request(const Package& p, const std::string& locale) {
    if (!locale.empty() && !locale_ok(locale)) param_invalid("locale", "Sprache ungültig");
    // Die Lizenz-Engine lässt keine Abfrage zu (nur Pfade unter /v1/public/): Sprache als Kopfzeile
    Request r = base_request(p, "catalog", "/v1/public/catalog/" + p.product, false);
    r.method = "GET";
    r.headers = {{"Accept", "application/json"}, {"X-Request-Id", r.requestId}};
    if (!locale.empty()) r.headers.emplace_back("Accept-Language", locale.substr(0, 2));
    return r;
}

PurchaseStatus read_purchase_status(int status, const std::string& body) {
    V doc;
    bool parsed = false;
    try {
        doc = json::parse(body);
        parsed = doc.is(T::Object);
    } catch (const Error&) {
    }
    const V* error = parsed ? data_field(doc, "error") : nullptr;
    if (!parsed || error) return PurchaseStatus{};  // Fehler wertet read_response aus (gleiche Meldungen)
    const V* data = data_field(doc, "data");
    const V* purchase = data ? data_field(*data, "purchase") : nullptr;
    if (!purchase || !purchase->is(T::Object)) response_invalid("purchase");
    PurchaseStatus s;
    s.status = claim_string(*purchase, "status");
    s.expiresAt = claim_string(*purchase, "expires_at");
    s.planKey = claim_string(*purchase, "plan_key");
    s.claimed = s.status == "claimed";
    if (s.status.empty()) response_invalid("purchase");
    if (s.claimed && status != 200 && status != 201) response_invalid("status");
    return s;
}

Request deactivate_request(const Package& p, const std::string& activationId, const std::string& installationId) {
    if (!is_activation_id(activationId)) param_invalid("activationId", "activationId ungültig");
    if (!is_uuid_v4(installationId)) param_invalid("installationId", "installationId ungültig");
    Request r = base_request(p, "deactivate", "/v1/filemaker/activations/deactivate", true);
    r.body = json::object({{"product_key", json::quote(p.product)},
                           {"activation_id", json::quote(activationId)},
                           {"installation_id", json::quote(installationId)}});
    return r;
}

std::string pending_to_json(const Request& r, long long createdAt) {
    std::vector<std::string> headers;
    for (const auto& h : r.headers) headers.push_back(json::array({json::quote(h.first), json::quote(h.second)}));
    return json::object({{"v", json::number(1)},
                         {"op", json::quote(r.op)},
                         {"method", json::quote(r.method)},
                         {"url", json::quote(r.url)},
                         {"headers", json::array(headers)},
                         {"body", json::quote(r.body)},
                         {"requestId", json::quote(r.requestId)},
                         {"nonce", json::quote(r.nonce)},
                         {"idempotencyKey", json::quote(r.idempotencyKey)},
                         {"createdAt", json::number(createdAt)}});
}

bool pending_from_json(const std::string& text, Request& r, long long& createdAt) {
    V d;
    try {
        d = json::parse(text);
    } catch (const Error&) {
        return false;
    }
    long long v = 0;
    const V* headers = claim(d, "headers");
    if (!claim_int(d, "v", v) || v != 1 || !claim_int(d, "createdAt", createdAt) || !headers || !headers->is(T::Array)) return false;
    Request out;
    out.op = claim_string(d, "op");
    out.method = claim_string(d, "method");
    out.url = claim_string(d, "url");
    out.body = claim_string(d, "body");
    out.requestId = claim_string(d, "requestId");
    out.nonce = claim_string(d, "nonce");
    out.idempotencyKey = claim_string(d, "idempotencyKey");
    for (const auto& h : headers->items) {
        if (!h.is(T::Array) || h.items.size() != 2 || !h.items[0].is(T::String) || !h.items[1].is(T::String)) return false;
        out.headers.emplace_back(h.items[0].s, h.items[1].s);
    }
    if ((out.op != "activate" && out.op != "deactivate") || out.url.empty() || out.nonce.size() != 24 ||
        !is_uuid_v4(out.idempotencyKey))
        return false;
    r = out;
    return true;
}

std::vector<std::pair<std::string, std::string>> wire_headers(const Request& r, const std::string& token) {
    auto h = r.headers;
    if (!creates_activation(r.op) && r.op != "catalog") {
        if (token.rfind("sat_", 0) != 0) throw Error(err::LicenseNotActivated, "Kein Installationstoken auf diesem Rechner");
        h.emplace_back("Authorization", "Bearer " + token);
    }
    return h;
}

// ---- Antwort ----------------------------------------------------------------------------------------------------

Outcome read_response(const Package& p, const KeySet& keys, const Request& r, const Installation& in, int status,
                      const std::string& body, const V* previousStore) {
    V doc;
    bool parsed = false;
    try {
        doc = json::parse(body);
        parsed = doc.is(T::Object);
    } catch (const Error&) {
    }
    const V* error = parsed ? data_field(doc, "error") : nullptr;
    const V* data = parsed ? data_field(doc, "data") : nullptr;
    if (!parsed || (status >= 400 && !(error && error->is(T::Object)))) {
        if (status >= 500 || status == 429 || status == 408) {
            throw Error(err::LicenseServer, "Lizenzserver vorübergehend nicht erreichbar (HTTP " + std::to_string(status) + ")",
                        json::object({{"status", json::number(status)}, {"code", json::quote("http." + std::to_string(status))},
                                      {"messageKey", "null"}, {"retryable", json::boolean(true)}, {"details", "{}"}}));
        }
        response_invalid("format");
    }
    const std::string code = error ? claim_string(*error, "code") : std::string();
    const bool revokedAnswer = status == 403 && code == "activation.revoked" && data && data->is(T::Object) && !creates_activation(r.op);
    if (error && !revokedAnswer) {
        const V* details = claim(*error, "details");
        const V* retry = claim(*error, "retryable");
        const std::string messageKey = claim_string(*error, "message_key");
        throw Error(err::LicenseServer, "Lizenzserver lehnt ab: " + (code.empty() ? std::string("unbekannt") : code),
                    json::object({{"status", json::number(status)},
                                  {"code", json::quote(code)},
                                  {"messageKey", messageKey.empty() ? "null" : json::quote(messageKey)},
                                  {"retryable", json::boolean(retry && retry->is(T::Bool) && retry->b)},
                                  {"details", details && details->is(T::Object) ? json::serialize(*details) : "{}"}}));
    }
    if (!data || !data->is(T::Object)) response_invalid("format");
    if (!revokedAnswer && status != 200 && !(status == 201 && creates_activation(r.op))) response_invalid("status");

    Outcome out;
    out.status = status;
    const std::string serverTime = data_string(*data, "server_time");

    std::string activationId;
    std::string mode = in.mode;
    if (creates_activation(r.op)) {
        activationId = data_string(*data, "activation_id");
        if (!is_activation_id(activationId)) response_invalid("activation_id");
        out.token = data_string(*data, "installation_token");
        if (out.token.size() < 20 || out.token.rfind("sat_", 0) != 0) response_invalid("installation_token");
        out.urlKey = data_string(*data, "url_key");
        std::string raw;
        if (!base64url_decode_strict(out.urlKey, raw) || raw.size() != 32) response_invalid("url_key");
    } else {
        if (!previousStore) response_invalid("store");
        activationId = claim_string(*previousStore, "activationId");
        const std::string echoed = data_string(*data, "activation_id");
        if (!echoed.empty() && echoed != activationId) response_invalid("activation_id");
        mode = claim_string(*previousStore, "mode");
    }
    out.activationId = activationId;

    const std::string revocation = data_string(*data, "revocation_notice_jws");
    if (revokedAnswer || r.op == "deactivate") {
        if (revocation.empty()) response_invalid("revocation_notice_jws");
        const V c = checked_proof(p, keys, revocation, "revocation_notice", "revocation", in, activationId, r.nonce);
        long long seq = 0;
        claim_int(c, "state_seq", seq);
        out.revoked = true;
        out.store = make_store(p, in.installationId, activationId, mode, seq, serverTime, proof_of(*previousStore, "lease"),
                               proof_of(*previousStore, "grant"), revocation);
        return out;
    }
    if (!revocation.empty()) response_invalid("revocation_notice_jws");
    const std::string lease = data_string(*data, "service_lease_jws");
    if (lease.empty()) response_invalid("service_lease_jws");
    const V lc = checked_proof(p, keys, lease, "service_lease", "lease", in, activationId, r.nonce);
    long long seq = 0;
    claim_int(lc, "state_seq", seq);
    if (claim_is_string(lc, "mode")) mode = claim_string(lc, "mode");
    const std::string grant = data_string(*data, "version_grant_jws");
    if (!grant.empty()) {
        const V gc = checked_proof(p, keys, grant, "version_grant", "grant", in, activationId, r.nonce);
        long long g = 0;
        claim_int(gc, "state_seq", g);
        seq = std::max(seq, g);
    }
    out.store = make_store(p, in.installationId, activationId, mode, seq, serverTime, lease, grant, "");
    return out;
}

StoreInfo read_store(const Package& p, const V& store) {
    long long v = 0;
    if (!store.is(T::Object) || !claim_int(store, "v", v) || v != 1)
        throw Error(err::LicenseStoreInvalid, "store ist kein Lizenzspeicher (v = 1)");
    if (claim_string(store, "product") != p.product || trim_slash(claim_string(store, "issuer")) != p.issuer)
        throw Error(err::LicenseStoreInvalid, "store gehört zu einem anderen Produkt oder Aussteller",
                    json::object({{"product", json::quote(claim_string(store, "product"))}}));
    StoreInfo s;
    s.installationId = claim_string(store, "installationId");
    s.activationId = claim_string(store, "activationId");
    s.mode = claim_string(store, "mode");
    if (!is_uuid_v4(s.installationId)) throw Error(err::LicenseStoreInvalid, "store: installationId ungültig");
    if (!s.activationId.empty() && !is_activation_id(s.activationId)) throw Error(err::LicenseStoreInvalid, "store: activationId ungültig");
    return s;
}

}  // namespace gfm::license
