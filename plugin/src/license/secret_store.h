// gFM Core – Lizenzmodul: sicherer Speicher für Installationstoken, Adressschlüssel, Zeituntergrenze und offenen
// Vorgang (Planung 4.5). Nie in FileMaker, nie im store der Lösung.
//
//   macOS     Schlüsselbund (generisches Kennwort, Dienst de.gofilemaker.gfmcore.license)
//   Windows   Anmeldeinformationsverwaltung (generisch, Ziel "gFM Core License/<konto>", nur dieser Rechner); Einträge über
//             2560 Bytes (offener Vorgang) in Teilen unter abgeleiteten Konten (parted_store)
//   Server, Linux   Datei <config_dir>/license/<konto>.json, Ordner 0700, Datei 0600, atomar geschrieben
#pragma once

#include <cstddef>
#include <memory>
#include <string>

namespace gfm::license {

class SecretStore {
public:
    virtual ~SecretStore() = default;
    virtual std::string kind() const = 0;  // keychain | credential | file
    // false, wenn kein Eintrag da ist; wirft Error(LicenseSecretStore) bei Störung (detail.reason)
    virtual bool read(const std::string& account, std::string& value) = 0;
    virtual void write(const std::string& account, const std::string& value) = 0;
    virtual void erase(const std::string& account) = 0;  // fehlender Eintrag ist kein Fehler
};

// wanted: auto | keychain | credential | file (keychain und credential: Speicher des Systems). auto: Datei auf FileMaker Server
// und Linux, sonst das System. fileDir: Ordner für den Dateispeicher (leer = <config_dir>/license).
std::unique_ptr<SecretStore> open_secret_store(const std::string& wanted, bool serverProcess, const std::string& fileDir);
std::unique_ptr<SecretStore> open_file_store(const std::string& dir);
std::unique_ptr<SecretStore> open_system_store();  // Schlüsselbund bzw. Anmeldeinformationsverwaltung; Linux: wirft
// Teilt Einträge über maxPart Bytes auf höchstens maxParts Einträge auf (Windows-Systemspeicher; Unit-Tests)
std::unique_ptr<SecretStore> parted_store(std::unique_ptr<SecretStore> inner, std::size_t maxPart, int maxParts);

// Konto eines Eintrags: SHA-256 (hex) aus Aussteller, Produkt und Installation
std::string secret_account(const std::string& issuer, const std::string& product, const std::string& installationId);

}  // namespace gfm::license
