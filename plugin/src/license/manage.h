// gFM Core – Lizenzmodul: Verwaltung des Lizenzservers ohne Netz und ohne Schlüsselspeicher (Block 12, M3)
//
// Signierte Anfragen an /v1/manage (Vertrag: Lizenzserver 2, API-CONTRACT-MANAGE-v1.md), Zieladresse und Abfrage,
// Verbindungsdatei. Gegenstück auf dem Server: App\Domain\Manage\ManageSignature. Testvektoren in
// tests/license/vectors.json (Abschnitt manage).
#pragma once

#include <string>
#include <vector>

#include "license/protocol.h"  // new_uuid_v4
#include "util/util.h"

namespace gfm::license {

inline constexpr const char* kManageSignature = "GFM-MANAGE-1";
inline constexpr const char* kManagePrefix = "/v1/manage";

// Abfrage wie der Server sie signiert: Paare an & getrennt, + als Leerzeichen, %XX dekodiert, dann RFC 3986 kodiert,
// nach Name und Wert (Bytes) sortiert. Leere Teile entfallen.
std::string manage_query(const std::string& raw);

// Zu signierende Zeichenkette (Zeilen mit \n, ohne abschließenden Zeilenumbruch)
std::string manage_canonical(const std::string& method, const std::string& path, const std::string& rawQuery,
                             const std::string& body, long long timestamp, const std::string& nonce, const std::string& deviceId);

// Ziel aus dem Pfad von LicenseAdmin.Call: "licenses", "/licenses/01…", "/v1/manage/changes?since=0". Weitere
// Parameter aus `query` (JSON-Objekt, Werte Text, Zahl oder Wahrheitswert). Ergebnis: Pfad ab /v1/manage und die
// Abfrage in der signierten Form. Wirft Error(LicenseAdminInvalid).
struct ManageTarget {
    std::string path;
    std::string query;
};
ManageTarget manage_target(const std::string& pathWithQuery, const json::Value* query);

// Adresse des Servers: https://host[:port][/pfad], Klartext nur zu http://127.0.0.1 (lokaler Testserver); ohne
// abschließenden Schrägstrich. Wirft Error(LicenseAdminInvalid).
std::string manage_server_base(const std::string& url);

bool is_connection_name(const std::string& name);  // 1–64 Zeichen, Buchstabe oder Ziffer am Anfang, dann auch . _ - Leerzeichen
std::string new_manage_nonce();  // 16 Zufallsbytes, base64url
std::string new_key_id();        // 16 Zufallsbytes, hex

// Gekoppelte Verbindung (Verbindungsdatei <config_dir>/license-admin/connections.json, nur Angaben ohne Geheimnis;
// der private Schlüssel liegt im Schlüsselspeicher und verlässt ihn nie)
struct ManageConnection {
    std::string name;
    std::string server;       // Basisadresse
    std::string deviceId;     // ULID vom Server
    std::string keyId;        // Kennung des Schlüssels im Schlüsselspeicher
    std::string deviceName;
    std::string environment;  // production | sandbox
    std::string pairedAt, lastUsedAt;
    long long clockOffset = 0;  // Serverzeit − eigene Uhr in Sekunden (nach manage.clock_skew)
};

std::vector<ManageConnection> read_connections(const std::string& file);  // fehlt: leer; unlesbar: Error(LicenseAdminStore)
void write_connections(const std::string& file, const std::vector<ManageConnection>& list);  // atomar, 0600
std::string connection_json(const ManageConnection& c);  // für LicenseAdmin.Status (ohne keyId)

}  // namespace gfm::license
