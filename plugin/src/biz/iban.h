// gFM Core – IBAN, BIC, Gläubiger-ID und Bankleitzahlen (ohne FileMaker-SDK, ohne Netz)
//
// IBAN: Länge und Aufbau je Land nach dem SWIFT IBAN Registry, Prüfziffer nach ISO 13616 (Modulo 97).
// Bankleitzahlen (nur Deutschland): aus der Bankleitzahlendatei der Deutschen Bundesbank im festen
// Satzformat (TXT), die der Anwender in den Einstellungsordner legt; ohne Datei bleiben BIC und Bankname leer.
#pragma once

#include <string>
#include <vector>

namespace gfm::biz {

struct IbanInfo {
    bool valid = false;
    std::string error;       // "", "EMPTY", "CHARACTERS", "COUNTRY_UNKNOWN", "LENGTH", "FORMAT", "CHECKSUM"
    std::string iban;        // elektronische Schreibweise (ohne Leerzeichen, Großbuchstaben)
    std::string formatted;   // Papierformat in Vierergruppen
    std::string country;     // "DE"
    std::string checkDigits; // "89"
    std::string bban;
    std::string bankCode;    // Bankleitzahl bzw. Bankkennung, wenn für das Land bekannt
    std::string branchCode;
    std::string account;
    int expectedLength = 0;  // laut Registry, 0 = Land unbekannt
    bool sepa = false;       // Land gehört zum SEPA-Raum
};

// Leerzeichen, Bindestriche und "IBAN " am Anfang werden ignoriert, Kleinbuchstaben angenommen.
IbanInfo check_iban(const std::string& text);

// Prüfziffern (zwei Stellen) für Land + BBAN, z. B. für die IBAN-Bildung aus Bankleitzahl und Konto.
std::string iban_check_digits(const std::string& country, const std::string& bban);

// BIC: 8 oder 11 Zeichen, 4!a2!a2!c[3!c]; Land muss ein ISO-Ländercode sein (nur formal geprüft).
bool check_bic(const std::string& bic);

// Gläubiger-Identifikationsnummer (SEPA Creditor Identifier): Land, Prüfziffern, Geschäftsbereich (3 Zeichen,
// nicht in der Prüfung), nationale Kennung. DE: 18 Stellen. Modulo 97 wie IBAN.
bool check_creditor_id(const std::string& id);

// Leitweg-ID (XRechnung, Käuferreferenz BT-10): Grobadresse–Feinadresse–Prüfziffer, Prüfziffer Modulo 97-10
// über alle Zeichen ohne Bindestriche (Spezifikation der KoSIT 2.0.2).
bool check_leitweg_id(const std::string& id);

// ---- Bankleitzahlendatei der Bundesbank ----
struct BankInfo {
    std::string blz, name, shortName, postcode, city, bic;
    bool deleted = false;
    std::string successor;  // Nachfolge-Bankleitzahl, wenn gelöscht
};
// Lädt die Datei (ISO-8859-1, 168 Zeichen je Satz); gibt die Anzahl der Bankleitzahlen zurück, 0 bei Fehler.
// Ersetzt eine früher geladene Datei. Thread-sicher.
size_t load_bank_directory(const std::string& path);
// Sucht die Bankleitzahl (Hauptstelle, Merkmal 1); false, wenn unbekannt oder keine Datei geladen.
bool find_bank(const std::string& blz, BankInfo& out);
// Gültig-ab-Angabe aus dem Dateinamen bzw. Anzahl Einträge: für Core.Info/IBAN.Check.
size_t bank_directory_size();
std::string bank_directory_source();

}  // namespace gfm::biz
