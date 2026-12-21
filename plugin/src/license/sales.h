// gFM Core – Lizenzmodul: Verkauf (Block 12, M2) ohne Netz
//
// Kauf- und Upgrade-Adressen, Kaufabsicht mit Geheimnis, Prüfung des signierten Katalogs. Gegenstück auf dem Server:
// Lizenzserver 2, FileMakerPurchaseService (Kauflink), FileMakerUpgradeService::canonicalPath (signierte Adressen),
// FileMakerCatalog::signed (Katalog). Testvektoren in tests/license/vectors.json (Abschnitte urls und catalog).
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "license/jws.h"
#include "license/protocol.h"
#include "util/util.h"

namespace gfm::license {

using Query = std::vector<std::pair<std::string, std::string>>;

inline constexpr long long kSignedUrlSeconds = 900;  // Gültigkeit einer signierten Adresse (Server: höchstens 15 Minuten)
inline constexpr size_t kMaxOpenPurchases = 10;      // offene Käufe je Produkt im sicheren Speicher

std::string new_purchase_key();     // pur_ + 26 Zeichen Crockford-Base32
std::string new_purchase_secret();  // 32 Zufallsbytes, base64url (43 Zeichen)
bool is_purchase_key(const std::string& s);
bool is_plan_key(const std::string& s);  // ^[a-z0-9][a-z0-9-]{0,63}$
std::string sha256_hex(const std::string& data);

// RFC 3986 wie PHP rawurlencode: alles außer A–Z a–z 0–9 - _ . ~ als %XX (groß)
std::string rfc3986(const std::string& s);
// Sortiert nach Schlüssel (Byte-Reihenfolge wie PHP ksort SORT_STRING), ohne `sig`, k=v&k=v
std::string canonical_query(Query q);
// "GET\n" + Pfad + "\n" + kanonische Abfrage – Grundlage der HMAC-Signatur
std::string canonical_request(const std::string& path, const Query& q);

// Signierte Adresse (Upgrade, Lizenzportal): ergänzt akt, exp = now + 900, nonce; sig = HMAC-SHA256(url_key, kanonisch).
// urlKey base64url (32 Bytes). nonce leer = neue Nonce.
std::string signed_url(const Package& p, const std::string& path, Query q, const std::string& activationId,
                       const std::string& urlKey, long long now, const std::string& nonce = std::string());

// Kauflink /kaufen/{produkt}/{tarif}?… (ohne Signatur; Preis und Rechte bestimmt der Server)
std::string checkout_url(const Package& p, const std::string& plan, const Query& q);

// Offene Käufe dieses Produkts auf diesem Rechner (im sicheren Speicher, ein Eintrag je Produkt)
struct OpenPurchase {
    std::string id, secret, installationId, plan;
    long long createdAt = 0;
};
// Ungültige oder unbekannte Einträge werden übergangen; kaputter Text ergibt eine leere Liste.
std::vector<OpenPurchase> purchases_from_json(const std::string& text);
std::string purchases_to_json(const std::vector<OpenPurchase>& list);
// Hängt an und verdrängt die ältesten über kMaxOpenPurchases
void add_purchase(std::vector<OpenPurchase>& list, const OpenPurchase& p);
bool remove_purchase(std::vector<OpenPurchase>& list, const std::string& id);

// Katalog (kind catalog) prüfen: Signatur, iss, aud, platform, product, nbf/exp mit Toleranz.
// Wirft Error(LicenseCatalogInvalid) mit detail.reason; liefert die Ansprüche.
json::Value verify_catalog(const Package& p, const KeySet& keys, const std::string& jws, long long now);

}  // namespace gfm::license
