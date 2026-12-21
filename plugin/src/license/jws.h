// gFM Core – Lizenzmodul: Nachweise des Lizenzservers prüfen (RS256-JWS, SDK-frei, Mbed TLS 4.1 LTS)
//
// Schritt 1 von License.Verify (Konzept 10.4). Bildet die Referenzprüfung des Servers genau nach
// (Lizenzserver 2: service/app/Domain/FileMaker/FileMakerProofVerifier.php) und liefert dieselben Gründe:
//   format alg typ crit kid key signature iss aud platform product kind installation host
// Zeitprüfung und Auswertung macht evaluate.h.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "util/util.h"

namespace gfm::license {

inline constexpr const char* kAudience = "schall-filemaker-license-client";
inline constexpr const char* kJwsType = "schall-license+jws";
inline constexpr size_t kMinKeyBits = 3072;
inline constexpr size_t kMaxJwsBytes = 16384;

// Strenges base64url (RFC 7515 §2): nur A–Z a–z 0–9 - _, ohne Padding und Leerraum, nicht leer.
bool base64url_decode_strict(const std::string& in, std::string& out);
std::string base64url_encode(const std::string& bytes);

// Öffentliche Dienstschlüssel aus dem Integrationspaket (kid → PEM, SPKI oder PKCS#1).
class KeySet {
public:
    KeySet();
    ~KeySet();
    KeySet(KeySet&&) noexcept;
    KeySet& operator=(KeySet&&) noexcept;
    KeySet(const KeySet&) = delete;
    KeySet& operator=(const KeySet&) = delete;

    // Wirft Error(LicenseConfigInvalid), wenn der kid ungültig oder doppelt ist, das PEM nicht lesbar ist,
    // kein RSA-Schlüssel ist oder unter 3072 Bit liegt.
    void add(const std::string& kid, const std::string& pem);
    bool has(const std::string& kid) const;
    size_t size() const;
    std::vector<std::string> kids() const;
    // RS256 (PKCS#1 v1.5, SHA-256) über data. false bei unbekanntem kid oder ungültiger Signatur.
    bool verify_rs256(const std::string& kid, const std::string& data, const std::string& signature) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct Expect {
    std::string issuer;          // Aussteller aus dem Paket (ein abschließender / zählt nicht)
    std::string product;         // product_key
    std::string kind;            // service_lease | version_grant | revocation_notice | catalog; leer = einer der drei Nachweise
    std::string installationId;  // leer = nicht prüfen
    std::string hostHash;        // leer = nicht prüfen
};

struct ProofCheck {
    bool ok = false;
    std::string reason;   // leer bei ok
    json::Value claims;   // ab dem Grund iss gefüllt
    bool hasClaims = false;
};

ProofCheck verify_proof(const KeySet& keys, const std::string& jws, const Expect& expect);

// Ansprüche eines kompakten JWS ohne Prüfung lesen (nur für Diagnose); false bei Formfehler.
bool peek_claims(const std::string& jws, json::Value& claims);

// SHA-256 über Mbed TLS (für Host-Hash u. a.); Ergebnis roh, 32 Bytes.
std::string sha256(const std::string& data);
// HMAC-SHA256 über Mbed TLS (signierte Adressen, M2); Ergebnis klein-hex, 64 Zeichen. key: Rohbytes.
std::string hmac_sha256_hex(const std::string& key, const std::string& data);
// Zufall aus dem System (arc4random_buf, BCryptGenRandom, getrandom). Wirft Error(Internal) bei Fehler.
std::string random_bytes(size_t n);

}  // namespace gfm::license
