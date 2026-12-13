// gFM Core – Prüfung gegen XML-Schema (XSD 1.0, libxml2), ohne FileMaker-SDK.
//
// Eingebaut (unverändert, komprimiert; tools/xsd-einbetten.py):
//   cii             UN/CEFACT Cross Industry Invoice D16B – ZUGFeRD 2.x/Factur-X, XRechnung CII
//   ubl-invoice     OASIS UBL 2.1 Invoice – XRechnung UBL, Peppol BIS Billing
//   ubl-creditnote  OASIS UBL 2.1 CreditNote
//   ebinterface     ebInterface 6.1 (Österreich)
// Daneben ein eigenes Schema als Text oder Datei; include/import/redefine werden relativ zur Schemadatei
// aufgelöst und nur von dort gelesen.
//
// Sicherheit: Schemata und Instanz laden nie etwas aus dem Netz. Jede schemaLocation wird vor dem Übersetzen
// selbst aufgelöst und durch eine interne Adresse (gfmxsd:/…) ersetzt, die nur der eigene Lader kennt; Verweise
// auf http(s) & Co. sind ein Fehler. Schemata mit externen Entitäten werden abgelehnt, die DTD wird vor dem
// Übersetzen entfernt (interne Entitäten sind dann bereits eingesetzt). Die Instanz wird wie in xml.h gelesen
// (keine Entitäts-Ersetzung, keine DTD, NONET).
// libxml2 ab 2.14 (Windows/Linux): Lader je Übersetzung (xmlSchemaSetResourceLoader), nichts Globales.
// libxml2 2.9 (macOS): ein einmal registrierter Eingabe-Rückruf, der ausschließlich gfmxsd:/-Adressen bedient;
// alle anderen Adressen und andere Nutzer von libxml2 im Prozess bleiben unberührt.
// Übersetzte Schemata werden zwischengespeichert (eingebaute dauerhaft, eigene die letzten acht).
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace gfm::xml {

struct SchemaSource {
    std::string builtin;  // Name oder Alias (builtin_schema_name), "auto" = nach dem Wurzelelement
    std::string text;     // XSD als Text; relative Verweise darin gegen baseDir
    std::string baseDir;  // nur mit text: Ordner (nativer Pfad) für include/import; leer = keine Verweise möglich
    std::string path;     // XSD-Datei (nativer Pfad, UTF-8)
};

struct SchemaIssue {
    std::string level;      // "error" | "warning"
    int line = 0;
    std::string path;       // Knotenpfad in der Instanz, z. B. /rsm:CrossIndustryInvoice/rsm:ExchangedDocument/ram:ID
    std::string element;    // präfix:name
    std::string attribute;  // bei Attributfehlern
    std::string message;    // Deutsch
    std::string detail;     // Originalmeldung von libxml2
};

struct ValidationResult {
    bool valid = false;
    bool wellFormed = true;
    std::string schema;       // eingebauter Name oder "custom"
    std::string schemaLabel;  // lesbare Bezeichnung
    std::vector<SchemaIssue> errors;
    std::vector<SchemaIssue> warnings;
    size_t errorCount = 0;  // alle Fehler, auch über maxErrors hinaus
    // Hinweise zur Prüfung, z. B. welche ZUGFeRD-2.6-Angaben vor der D16B-Prüfung angeglichen wurden
    std::vector<std::string> notes;
};

// Eingebauter Name zu einer Angabe: cii (Aliase zugferd, factur-x, facturx, xrechnung-cii, d16b),
// ubl (xrechnung-ubl, peppol; Invoice oder CreditNote nach dem Wurzelelement), ubl-invoice, ubl-creditnote,
// ebinterface; "" und "auto" → "auto". Unbekannt → "".
std::string builtin_schema_name(const std::string& name);

// Passendes eingebautes Schema zum Wurzelelement (cii, ubl-invoice, ubl-creditnote, ebinterface) oder "".
std::string detect_schema(const std::string& xml);

// Prüft die Instanz. Nicht wohlgeformtes XML ist ein Prüfergebnis (wellFormed false), kein Ausnahmefall.
// Wirft MISSING_PARAMETER (leer), INVALID_PARAMETER (Schema unbekannt / nicht erkennbar),
// XML_SCHEMA_ERROR (Schema nicht lesbar oder fehlerhaft, Verweis ins Netz, externe Entitäten),
// FILE_NOT_FOUND (Schemadatei bzw. Verweis fehlt).
ValidationResult validate(const std::string& xml, const SchemaSource& schema, size_t maxErrors = 100);

// {"valid","wellFormed","schema","schemaLabel","errorCount","truncated","errors":[…],"warnings":[…],"notes":[…]}
//
// ZUGFeRD 2.6/Factur-X 1.10 (CII D25A-1) mit dem eingebauten D16B-Schema (cii, auto): Angaben, die 2.6 erlaubt und
// D16B nicht kennt, werden vor der Prüfung angeglichen (fehlende ApplicableHeaderTradeDelivery bzw.
// SpecifiedLineTradeSettlement leer ergänzt; EffectiveNetProductTradePrice, weitere Preise mit Preisart, weitere
// Rechnungsbezüge der Position und GrandTotalAmount in Steuerangaben ausgeblendet). Jede Angleichung steht in notes.
// Nur für Rechnungen mit Factur-X-/ZUGFeRD-/EN-16931-Kennung (BT-24), nicht für XRechnung und nicht mit schema
// "d16b" (streng).
std::string validation_json(const ValidationResult& r);

}  // namespace gfm::xml
