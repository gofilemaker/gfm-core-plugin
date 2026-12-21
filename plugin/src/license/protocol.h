// gFM Core – Lizenzmodul: Protokoll zum Lizenzserver (API-CONTRACT-FILEMAKER-v1), SDK-frei und ohne Netz.
//
// Baut die Anfragen (Header, Nonce, Idempotenz), prüft die Antworten (Nachweise, Bindung, Nonce) und erzeugt den
// `store`, den die Lösung speichert. Transport macht die Lizenz-Engine (engine/license), Geheimnisse der sichere
// Speicher (secret_store.h). Damit ist alles hier ohne Netz testbar (PT6).
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "license/jws.h"
#include "util/util.h"

namespace gfm::license {

// Integrationspaket aus `license:filemaker-integration` (format gfm-license-integration, version 1)
struct Package {
    std::string issuer;       // ohne abschließenden Schrägstrich
    std::string product;
    std::string productName;
    std::string environment;
    std::vector<std::pair<std::string, std::string>> keys;  // kid → PEM
    bool testKeysOnly = false;  // alle kid beginnen mit "test-" (Testuhr, Testrechner, HTTP auf 127.0.0.1)
};
// Wirft Error(LicenseConfigInvalid) mit detail.field. Prüft die Schlüssel noch nicht (dafür keyset_of).
Package parse_package(const json::Value& pkg);
KeySet keyset_of(const Package& p);

struct Installation {
    std::string installationId;  // UUIDv4, klein
    std::string mode;            // server | single | development
    std::string hostHash;        // 64 hex
    std::string solutionVersion;
    long long releaseSeq = -1;   // < 0 = nicht senden
    std::string filemakerVersion;
    std::string os;              // mac | win | linux | ios
    std::string pluginVersion;
    std::string locale;
    std::string hostLabel;
};
// Wirft Error(InvalidParameter) mit detail.field, wenn ein Feld die Regeln des Servers verletzt.
void check_installation(const Installation& in, bool activation);

struct Request {
    std::string method = "POST";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;  // ohne Authorization (setzt die Engine-Anfrage)
    std::string body;
    std::string requestId;
    std::string nonce;
    std::string idempotencyKey;  // leer bei Prüfen
    std::string op;              // activate | validate | deactivate | purchase | trial | offers | catalog
};

// Ops, deren Antwort eine neue Aktivierung bringt (Token, Adressschlüssel, Nachweise) wie `activate`
bool creates_activation(const std::string& op);

std::string new_uuid_v4();
std::string new_nonce();  // 18 Zufallsbytes, base64url, 24 Zeichen
bool is_uuid_v4(const std::string& s);
bool is_activation_id(const std::string& s);
bool is_host_hash(const std::string& s);

Request activate_request(const Package& p, const std::string& licenseKey, const Installation& in);
Request validate_request(const Package& p, const std::string& activationId, const Installation& in);
Request deactivate_request(const Package& p, const std::string& activationId, const std::string& installationId);
// Verkauf (M2, API-CONTRACT-FILEMAKER-v1 „Verkauf“)
Request purchase_status_request(const Package& p, const std::string& purchaseId, const std::string& purchaseSecret,
                                const Installation& in);
Request trial_request(const Package& p, const std::string& planKey, const std::string& email, const Installation& in);
Request offers_request(const Package& p, const std::string& activationId, const Installation& in);
Request catalog_request(const Package& p, const std::string& locale);

// Antwort auf den Kaufstatus vor der Aktivierung: offen, abgelaufen usw. bzw. claimed (dann read_response)
struct PurchaseStatus {
    std::string status;     // open | paid | claimed | expired | failed
    std::string expiresAt;
    std::string planKey;    // bei claimed
    bool claimed = false;
};
// Wirft wie read_response bei Fehlern des Servers bzw. falscher Form.
PurchaseStatus read_purchase_status(int status, const std::string& body);
// Offener Vorgang (Aktivieren, Lösen) für die Wiederholung nach einem Netzfehler: dieselbe Anfrage mit derselben
// Request-Id, Nonce, Idempotency-Key und demselben Body. Der Server liefert dann die gespeicherte Antwort.
// Gilt kPendingSeconds; liegt im sicheren Speicher, weil der Body den Lizenzschlüssel enthält.
inline constexpr long long kPendingSeconds = 24 * 3600;
std::string pending_to_json(const Request& r, long long createdAt);
bool pending_from_json(const std::string& text, Request& r, long long& createdAt);

// Header für die Übertragung; Authorization nur für Prüfen und Lösen.
std::vector<std::pair<std::string, std::string>> wire_headers(const Request& r, const std::string& token);

// Ergebnis einer Antwort, nachdem Nachweise, Bindung und Nonce geprüft sind
struct Outcome {
    json::Value store;          // neuer store (bei Widerruf: alter store mit neuem Widerruf)
    std::string token;          // nur beim Aktivieren
    std::string urlKey;         // nur beim Aktivieren
    std::string activationId;
    bool revoked = false;       // 403 activation.revoked bzw. Lösen
    int status = 0;
};

// Zerlegt die Antwort und prüft sie. Wirft:
//   Error(LicenseServer)          Server lehnt ab: detail {status, code, messageKey, retryable, details}
//   Error(LicenseResponseInvalid) Antwort kein JSON der vereinbarten Form, Nachweis ungültig, falsche Nonce/Bindung
// previousStore: der bisherige store (Prüfen, Lösen); leer bei Aktivieren.
Outcome read_response(const Package& p, const KeySet& keys, const Request& r, const Installation& in, int status,
                      const std::string& body, const json::Value* previousStore);

// store der Lösung lesen und gegen Paket prüfen; wirft Error(LicenseStoreInvalid)
struct StoreInfo {
    std::string installationId;
    std::string activationId;
    std::string mode;
};
StoreInfo read_store(const Package& p, const json::Value& store);

}  // namespace gfm::license
