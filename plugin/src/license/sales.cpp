// gFM Core – Lizenzmodul: Verkauf (Block 12, M2), siehe sales.h
#include "license/sales.h"

#include <algorithm>

#include "gfm/errors.h"
#include "license/claims.h"
#include "license/evaluate.h"

namespace gfm::license {

namespace {

constexpr const char* kCrockford = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

bool unreserved(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
}

[[noreturn]] void catalog_invalid(const std::string& reason) {
    throw Error(err::LicenseCatalogInvalid, "Katalog ungültig: " + reason, json::object({{"reason", json::quote(reason)}}));
}

}  // namespace

std::string new_purchase_key() {
    const std::string r = random_bytes(26);
    std::string key = "pur_";
    for (unsigned char c : r) key += kCrockford[c & 31];
    return key;
}

std::string new_purchase_secret() { return base64url_encode(random_bytes(32)); }

bool is_purchase_key(const std::string& s) {
    if (s.size() != 30 || s.rfind("pur_", 0) != 0) return false;
    return std::all_of(s.begin() + 4, s.end(), [](char c) { return std::string(kCrockford).find(c) != std::string::npos; });
}

bool is_plan_key(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    auto ok = [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); };
    if (!ok(s[0])) return false;
    return std::all_of(s.begin(), s.end(), [&](char c) { return ok(c) || c == '-'; });
}

std::string sha256_hex(const std::string& data) {
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (unsigned char c : sha256(data)) {
        out += hex[c >> 4];
        out += hex[c & 15];
    }
    return out;
}

std::string rfc3986(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (unreserved(c)) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

std::string canonical_query(Query q) {
    q.erase(std::remove_if(q.begin(), q.end(), [](const auto& kv) { return kv.first == "sig"; }), q.end());
    // ksort: bei doppelten Schlüsseln gilt in PHP der letzte Wert
    std::vector<std::pair<std::string, std::string>> unique;
    for (const auto& kv : q) {
        auto it = std::find_if(unique.begin(), unique.end(), [&](const auto& u) { return u.first == kv.first; });
        if (it == unique.end()) unique.push_back(kv);
        else it->second = kv.second;
    }
    std::sort(unique.begin(), unique.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string out;
    for (const auto& kv : unique) {
        if (!out.empty()) out += '&';
        out += rfc3986(kv.first) + '=' + rfc3986(kv.second);
    }
    return out;
}

std::string canonical_request(const std::string& path, const Query& q) { return "GET\n" + path + "\n" + canonical_query(q); }

std::string signed_url(const Package& p, const std::string& path, Query q, const std::string& activationId,
                       const std::string& urlKey, long long now, const std::string& nonce) {
    if (!is_activation_id(activationId)) throw Error(err::LicenseNotActivated, "Keine Aktivierung auf diesem Rechner");
    std::string key;
    if (!base64url_decode_strict(urlKey, key) || key.size() != 32)
        throw Error(err::LicenseNotActivated, "Kein Adressschlüssel auf diesem Rechner");
    q.emplace_back("akt", activationId);
    q.emplace_back("exp", std::to_string(now + kSignedUrlSeconds));
    q.emplace_back("nonce", nonce.empty() ? base64url_encode(random_bytes(16)) : nonce);
    const std::string canon = canonical_query(q);
    const std::string sig = hmac_sha256_hex(key, "GET\n" + path + "\n" + canon);
    return p.issuer + path + "?" + canon + "&sig=" + sig;
}

std::string checkout_url(const Package& p, const std::string& plan, const Query& q) {
    if (!is_plan_key(plan)) throw Error(err::InvalidParameter, "Tarif ungültig", json::object({{"field", json::quote("tarif")}}));
    const std::string canon = canonical_query(q);
    return p.issuer + "/kaufen/" + p.product + "/" + plan + (canon.empty() ? "" : "?" + canon);
}

std::vector<OpenPurchase> purchases_from_json(const std::string& text) {
    std::vector<OpenPurchase> out;
    try {
        const json::Value v = json::parse(text);
        const json::Value* list = claim(v, "open");
        if (!list || !list->is(json::Value::Type::Array)) return out;
        for (const auto& i : list->items) {
            OpenPurchase p;
            p.id = claim_string(i, "id");
            p.secret = claim_string(i, "secret");
            p.installationId = claim_string(i, "installationId");
            p.plan = claim_string(i, "plan");
            claim_int(i, "createdAt", p.createdAt);
            std::string raw;
            if (is_purchase_key(p.id) && is_uuid_v4(p.installationId) && p.secret.size() == 43 && base64url_decode_strict(p.secret, raw))
                out.push_back(p);
        }
    } catch (const Error&) {
    }
    while (out.size() > kMaxOpenPurchases) out.erase(out.begin());
    return out;
}

std::string purchases_to_json(const std::vector<OpenPurchase>& list) {
    std::vector<std::string> items;
    for (const auto& p : list)
        items.push_back(json::object({{"id", json::quote(p.id)}, {"secret", json::quote(p.secret)},
                                      {"installationId", json::quote(p.installationId)}, {"plan", json::quote(p.plan)},
                                      {"createdAt", json::number(p.createdAt)}}));
    return json::object({{"v", json::number(1)}, {"open", json::array(items)}});
}

void add_purchase(std::vector<OpenPurchase>& list, const OpenPurchase& p) {
    remove_purchase(list, p.id);
    list.push_back(p);
    while (list.size() > kMaxOpenPurchases) list.erase(list.begin());
}

bool remove_purchase(std::vector<OpenPurchase>& list, const std::string& id) {
    const size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const OpenPurchase& p) { return p.id == id; }), list.end());
    return list.size() != before;
}

json::Value verify_catalog(const Package& p, const KeySet& keys, const std::string& jws, long long now) {
    if (jws.empty()) catalog_invalid("missing");
    Expect e;
    e.issuer = p.issuer;
    e.product = p.product;
    e.kind = "catalog";
    ProofCheck r = verify_proof(keys, jws, e);
    if (!r.ok) catalog_invalid(r.reason);
    long long nbf = 0, exp = 0, seq = 0;
    if (!claim_int(r.claims, "nbf", nbf) || !claim_int(r.claims, "exp", exp) || !claim_int(r.claims, "catalog_seq", seq))
        catalog_invalid("claims");
    if (now + kClockTolerance < nbf) catalog_invalid("not_yet_valid");
    if (now - kClockTolerance >= exp) catalog_invalid("expired");
    const json::Value* plans = claim(r.claims, "plans");
    if (!plans || !plans->is(json::Value::Type::Array)) catalog_invalid("plans");
    return r.claims;
}

}  // namespace gfm::license
