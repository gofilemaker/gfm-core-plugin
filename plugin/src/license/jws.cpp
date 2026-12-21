// gFM Core – Lizenzmodul: RS256-Nachweise prüfen (siehe jws.h)
#include "license/jws.h"

#include <algorithm>
#include <map>
#include <mutex>

#include <mbedtls/pk.h>
#include <psa/crypto.h>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <sys/random.h>
#endif

#include "license/claims.h"

// Zufall für PSA (MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG): nur das System, kein eigener Generator.
extern "C" psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t*, uint8_t* out,
                                                        size_t len, size_t* olen) {
#if defined(_WIN32)
    if (BCryptGenRandom(nullptr, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
#elif defined(__APPLE__)
    arc4random_buf(out, len);
#else
    size_t n = 0;
    while (n < len) {
        const ssize_t r = getrandom(out + n, len - n, 0);
        if (r < 0) return PSA_ERROR_INSUFFICIENT_ENTROPY;
        n += static_cast<size_t>(r);
    }
#endif
    *olen = len;
    return PSA_SUCCESS;
}

namespace gfm::license {

namespace {

// Mbed TLS ist ohne Threading gebaut; FileMaker Server ruft Plugins parallel auf.
// Absichtlich nie zerstört: Beim Entladen des Plugins (dlclose) laufen die statischen Destruktoren in beliebiger
// Reihenfolge; ein KeySet, das danach freigegeben wird, darf keinen schon zerstörten Mutex sperren (Absturz in
// FileMaker beim Austausch des Plugins, M2).
std::mutex& crypto_mutex() {
    static std::mutex* m = new std::mutex;
    return *m;
}

void ensure_psa() {
    static std::once_flag once;
    static psa_status_t status = PSA_ERROR_GENERIC_ERROR;
    std::call_once(once, [] { status = psa_crypto_init(); });
    if (status != PSA_SUCCESS) throw Error(err::Internal, "Kryptografie nicht initialisierbar (psa_crypto_init)");
}

int b64url_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

ProofCheck fail(const char* reason) {
    ProofCheck r;
    r.reason = reason;
    return r;
}

ProofCheck fail(const char* reason, json::Value claims) {
    ProofCheck r;
    r.reason = reason;
    r.claims = std::move(claims);
    r.hasClaims = true;
    return r;
}

// JSON-Objekt aus einem base64url-Teil; leeres Objekt zählt wie bei der Referenz (PHP) als Formfehler.
bool decode_object(const std::string& part, json::Value& out) {
    std::string raw;
    if (!base64url_decode_strict(part, raw)) return false;
    try {
        out = json::parse(raw);
    } catch (const Error&) {
        return false;
    }
    return out.is(json::Value::Type::Object) && !out.members.empty();
}

std::string trim_slash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

}  // namespace

bool base64url_decode_strict(const std::string& in, std::string& out) {
    out.clear();
    if (in.empty() || in.size() % 4 == 1) return false;
    out.reserve(in.size() * 3 / 4);
    unsigned v = 0;
    int bits = 0;
    for (char c : in) {
        const int d = b64url_value(c);
        if (d < 0) return false;
        v = ((v << 6) | static_cast<unsigned>(d)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((v >> bits) & 0xFF));
        }
    }
    return true;
}

std::string base64url_encode(const std::string& bytes) {
    std::string b = base64_encode(bytes);
    while (!b.empty() && b.back() == '=') b.pop_back();
    for (char& c : b) {
        if (c == '+') c = '-';
        else if (c == '/') c = '_';
    }
    return b;
}

// ---- KeySet ---------------------------------------------------------------------------------------------------

struct KeySet::Impl {
    std::map<std::string, mbedtls_pk_context> keys;
    ~Impl() {
        try {
            std::lock_guard<std::mutex> lock(crypto_mutex());
            for (auto& k : keys) mbedtls_pk_free(&k.second);
        } catch (...) {
            // Ein Destruktor wirft nie (sonst std::terminate im Gastprogramm)
        }
    }
};

KeySet::KeySet() : impl_(new Impl) {}
KeySet::~KeySet() = default;
KeySet::KeySet(KeySet&&) noexcept = default;
KeySet& KeySet::operator=(KeySet&&) noexcept = default;

void KeySet::add(const std::string& kid, const std::string& pem) {
    const bool kidOk = !kid.empty() && kid.size() <= 120 &&
                       std::all_of(kid.begin(), kid.end(), [](char c) {
                           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                                  c == '_' || c == '.';
                       });
    if (!kidOk) throw Error(err::LicenseConfigInvalid, "Schlüsselkennung (kid) ungültig", json::object({{"kid", json::quote(kid)}}));
    if (impl_->keys.count(kid)) throw Error(err::LicenseConfigInvalid, "Schlüsselkennung doppelt: " + kid);
    if (pem.find("PRIVATE KEY") != std::string::npos)
        throw Error(err::LicenseConfigInvalid, "Im Paket steht ein privater Schlüssel – nur öffentliche Schlüssel verwenden");
    // FileMaker liefert Zeilenenden als CR: für Mbed TLS in LF umsetzen.
    std::string text = pem;
    std::replace(text.begin(), text.end(), '\r', '\n');
    ensure_psa();
    std::lock_guard<std::mutex> lock(crypto_mutex());
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    const int rc = mbedtls_pk_parse_public_key(&pk, reinterpret_cast<const unsigned char*>(text.c_str()), text.size() + 1);
    if (rc != 0) {
        mbedtls_pk_free(&pk);
        throw Error(err::LicenseConfigInvalid, "Öffentlicher Schlüssel nicht lesbar: " + kid,
                    json::object({{"kid", json::quote(kid)}, {"mbedtls", json::number(rc)}}));
    }
    const size_t bits = mbedtls_pk_get_bitlen(&pk);
    const bool rsa = mbedtls_pk_can_do_psa(&pk, PSA_ALG_RSA_PKCS1V15_SIGN(PSA_ALG_SHA_256), PSA_KEY_USAGE_VERIFY_HASH);
    if (!rsa || bits < kMinKeyBits) {
        mbedtls_pk_free(&pk);
        throw Error(err::LicenseConfigInvalid, "Schlüssel " + kid + " ist kein RSA-Schlüssel mit mindestens 3072 Bit",
                    json::object({{"kid", json::quote(kid)}, {"bits", json::number(static_cast<long long>(bits))}}));
    }
    impl_->keys.emplace(kid, pk);
}

bool KeySet::has(const std::string& kid) const { return impl_->keys.count(kid) > 0; }
size_t KeySet::size() const { return impl_->keys.size(); }

std::vector<std::string> KeySet::kids() const {
    std::vector<std::string> out;
    for (const auto& k : impl_->keys) out.push_back(k.first);
    return out;
}

bool KeySet::verify_rs256(const std::string& kid, const std::string& data, const std::string& signature) const {
    auto it = impl_->keys.find(kid);
    if (it == impl_->keys.end() || signature.empty()) return false;
    ensure_psa();
    std::lock_guard<std::mutex> lock(crypto_mutex());
    unsigned char hash[32];
    size_t hashLen = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, reinterpret_cast<const uint8_t*>(data.data()), data.size(), hash, sizeof hash,
                         &hashLen) != PSA_SUCCESS)
        return false;
    return mbedtls_pk_verify(&it->second, MBEDTLS_MD_SHA256, hash, hashLen,
                             reinterpret_cast<const unsigned char*>(signature.data()), signature.size()) == 0;
}

// ---- Nachweis prüfen (Reihenfolge wie FileMakerProofVerifier) ------------------------------------------------

ProofCheck verify_proof(const KeySet& keys, const std::string& jws, const Expect& expect) {
    if (jws.size() > kMaxJwsBytes) return fail("format");
    const size_t a = jws.find('.');
    const size_t b = a == std::string::npos ? a : jws.find('.', a + 1);
    if (a == std::string::npos || b == std::string::npos || jws.find('.', b + 1) != std::string::npos) return fail("format");
    const std::string headPart = jws.substr(0, a), bodyPart = jws.substr(a + 1, b - a - 1), sigPart = jws.substr(b + 1);
    json::Value head, claims;
    std::string signature;
    if (!decode_object(headPart, head) || !decode_object(bodyPart, claims) || !base64url_decode_strict(sigPart, signature))
        return fail("format");
    if (claim_string(head, "alg") != "RS256") return fail("alg");
    if (claim_string(head, "typ") != kJwsType) return fail("typ");
    if (claim(head, "crit")) return fail("crit");  // RFC 7515 §4.1.11: keine kritischen Erweiterungen bekannt
    const json::Value* kid = claim(head, "kid");
    if (!kid || !kid->is(json::Value::Type::String) || !keys.has(kid->s)) return fail("kid");
    // „key“ (Schlüssel unter 3072 Bit) entsteht hier nie: KeySet::add weist solche Schlüssel schon ab.
    if (!keys.verify_rs256(kid->s, jws.substr(0, b), signature)) return fail("signature");
    if (!claim_is_string(claims, "iss") || claim_string(claims, "iss") != trim_slash(expect.issuer)) return fail("iss", claims);
    if (!claim_is_string(claims, "aud") || claim_string(claims, "aud") != kAudience) return fail("aud", claims);
    if (!claim_is_string(claims, "platform") || claim_string(claims, "platform") != "filemaker") return fail("platform", claims);
    if (!claim_is_string(claims, "product_key") || claim_string(claims, "product_key") != expect.product)
        return fail("product", claims);
    const std::string kind = claim_string(claims, "kind");
    // Der Katalog (M2) gilt nur, wenn ausdrücklich erwartet; ohne Art nie anstelle eines Nachweises.
    const bool known = claim_is_string(claims, "kind") &&
                       (kind == "service_lease" || kind == "version_grant" || kind == "revocation_notice" ||
                        (kind == "catalog" && expect.kind == "catalog"));
    if (!known || (!expect.kind.empty() && kind != expect.kind)) return fail("kind", claims);
    if (!expect.installationId.empty() &&
        (!claim_is_string(claims, "installation_id") || claim_string(claims, "installation_id") != expect.installationId))
        return fail("installation", claims);
    if (!expect.hostHash.empty() && (!claim_is_string(claims, "host_hash") || claim_string(claims, "host_hash") != expect.hostHash))
        return fail("host", claims);
    ProofCheck ok;
    ok.ok = true;
    ok.claims = std::move(claims);
    ok.hasClaims = true;
    return ok;
}

bool peek_claims(const std::string& jws, json::Value& claims) {
    const size_t a = jws.find('.');
    const size_t b = a == std::string::npos ? a : jws.find('.', a + 1);
    if (a == std::string::npos || b == std::string::npos) return false;
    return decode_object(jws.substr(a + 1, b - a - 1), claims);
}

std::string sha256(const std::string& data) {
    ensure_psa();
    std::lock_guard<std::mutex> lock(crypto_mutex());
    unsigned char hash[32];
    size_t len = 0;
    if (psa_hash_compute(PSA_ALG_SHA_256, reinterpret_cast<const uint8_t*>(data.data()), data.size(), hash, sizeof hash, &len) !=
        PSA_SUCCESS)
        throw Error(err::Internal, "SHA-256 fehlgeschlagen");
    return std::string(reinterpret_cast<const char*>(hash), len);
}

std::string hmac_sha256_hex(const std::string& key, const std::string& data) {
    if (key.empty()) throw Error(err::Internal, "HMAC ohne Schlüssel");
    ensure_psa();
    std::lock_guard<std::mutex> lock(crypto_mutex());
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attributes, PSA_BYTES_TO_BITS(key.size()));
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_set_key_algorithm(&attributes, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    if (psa_import_key(&attributes, reinterpret_cast<const uint8_t*>(key.data()), key.size(), &id) != PSA_SUCCESS)
        throw Error(err::Internal, "HMAC-Schlüssel nicht importierbar");
    unsigned char mac[32];
    size_t len = 0;
    const psa_status_t st = psa_mac_compute(id, PSA_ALG_HMAC(PSA_ALG_SHA_256), reinterpret_cast<const uint8_t*>(data.data()),
                                            data.size(), mac, sizeof mac, &len);
    psa_destroy_key(id);
    if (st != PSA_SUCCESS || len != sizeof mac) throw Error(err::Internal, "HMAC-SHA256 fehlgeschlagen");
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (unsigned char c : mac) {
        out += hex[c >> 4];
        out += hex[c & 15];
    }
    return out;
}

std::string random_bytes(size_t n) {
    std::string out(n, '\0');
    size_t got = 0;
    if (mbedtls_psa_external_get_random(nullptr, reinterpret_cast<uint8_t*>(&out[0]), n, &got) != PSA_SUCCESS || got != n)
        throw Error(err::Internal, "Zufall des Systems nicht verfügbar");
    return out;
}

}  // namespace gfm::license
