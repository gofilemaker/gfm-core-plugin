// gFM Core – Schweizer QR-Rechnung: Lesen, Prüfen, QR-Referenz, Rechnungsinformationen (S1), Zahlteil mit
// Empfangsschein (PDF/SVG/Texte) und Brücke vom E-Rechnungsmodell. Grundlage: Swiss Implementation Guidelines
// QR-bill 2.4 (gültig ab 14.11.2026; 2.3 bleibt bis November 2027 gültig, der Inhalt hat weiter Version 0200).
// Den Inhalt des Codes erzeugt biz::swissqr_payload (payment.h); alles Gedruckte wird aus diesem Inhalt gesetzt,
// damit sichtbare Angaben und Code übereinstimmen (IG 3.5.4).
#pragma once

#include <string>
#include <vector>

#include "util/util.h"

namespace gfm::biz::swissqr {

struct Address {
    std::string name, street, buildingNumber, postcode, city, country;
    bool empty() const { return name.empty(); }
};

// Inhalt eines Swiss QR Codes in Feldern (Reihenfolge wie Tabelle 8 der IG)
struct Data {
    std::string qrType, version, coding, iban;
    Address creditor, ultimateCreditor, debtor;
    std::string amount;  // leer = ohne Betrag, sonst "1949.75"
    std::string currency, referenceType, reference, message, trailer, billInformation;
    std::vector<std::string> alternativeSchemes;
};

// Zerlegen (Zeilen mit CR LF oder LF). problems sammelt Aufbaufehler (Kopf, Zeilenzahl, Trailer, Adresstyp).
Data parse(const std::string& payload, std::vector<std::pair<std::string, std::string>>* problems);
// SwissQR.Read: Inhalt → JSON in der Form, die SwissQR.Bill/Barcode.SwissQR annehmen, dazu valid, problems,
// billInformationDetails (S1 entschlüsselt). Wirft nicht für fehlerhafte Inhalte.
std::string read_json(const std::string& payload);
// SwissQR.Check: {"valid","errors":[{"field","message","hint"}],"payload"} – wirft nicht für ungültige Daten.
std::string check_json(const json::Value& bill);

// QR-Referenz (27 Ziffern, Prüfziffer Modulo 10 rekursiv) aus bis zu 26 Ziffern; Leerzeichen werden ignoriert.
std::string qr_reference(const std::string& base);
// Schreibweisen für den Druck: IBAN in 4er-Gruppen, QR-Referenz 2 + 5×5, RF-Referenz in 4er-Gruppen,
// Betrag mit Leerzeichen als Tausendertrenner ("1 949.75").
std::string format_iban(const std::string& iban);
std::string format_reference(const std::string& type, const std::string& reference);
std::string format_amount(const std::string& amount);

// Rechnungsinformationen nach der Syntax S1 (früher Swico, seit IG 2.4 bei SIX): JSON ↔ "//S1/10/…".
// Schlüssel: invoiceNumber (10), invoiceDate (11), customerReference (20), vatNumber (30), vatDate bzw.
// vatPeriod {start,end} (31), vatRates [{rate, amount}] (32), importTax [{rate, amount}] (33),
// conditions [{discount, days}] (40). Datumsangaben ISO (JJJJ-MM-TT).
std::string bill_information(const json::Value& info);
std::string bill_information_json(const std::string& text);  // wirft INVALID_PARAMETER, wenn nicht S1

// ---- Zahlteil mit Empfangsschein -----------------------------------------------------------------
struct Matrix {  // Module des QR-Codes ohne Ruhezone, Zeile für Zeile (1 = dunkel)
    int size = 0;
    std::vector<unsigned char> dark;
};

struct BillOptions {
    std::string language = "de";        // de, fr, it, rm, en
    std::string format = "a4";          // a4 (Zahlteil unten auf A4 hoch) oder bill (210 × 105 mm)
    std::string separator = "scissors"; // scissors, text, line, none (none: perforiertes Papier)
    std::string title;                  // Dokumenttitel (PDF)
};
BillOptions bill_options(const json::Value* options);  // wirft INVALID_PARAMETER bei unbekannten Werten

// Texte für ein eigenes FileMaker-Layout (Überschriften in der Sprache, Werte druckfertig, Absätze mit CR)
std::string bill_texts_json(const std::string& payload, const BillOptions& o);
std::string bill_svg(const std::string& payload, const Matrix& qr, const BillOptions& o);
std::string bill_pdf(const std::string& payload, const Matrix& qr, const BillOptions& o);
// In eine vorhandene PDF: placement "append" (neue A4-Seite am Ende) oder "overlay" (unten auf die letzte Seite,
// die A4 hoch sein muss und unten 105 mm frei haben sollte). Die Datei wird vollständig neu geschrieben.
std::string add_bill_to_pdf(const std::string& pdf, const std::string& payload, const Matrix& qr,
                            const BillOptions& o, const std::string& placement);

}  // namespace gfm::biz::swissqr
