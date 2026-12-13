// gFM Core – E-Rechnung: ein JSON-Modell nach EN 16931 für alle Formate (ohne FileMaker-SDK, ohne Netz)
//
// Lesen:   XRechnung (CII, UBL), ZUGFeRD 2.x/Factur-X (alle Profile), ZUGFeRD 1.0, Peppol BIS 3, UBL Invoice/
//          CreditNote, ebInterface 4–6 → Modell
// Erzeugen: Modell → XRechnung CII/UBL, Peppol BIS 3, ZUGFeRD/Factur-X (MINIMUM … EXTENDED), ebInterface 6.1
// Prüfen:  Pflichtangaben und Rechenregeln (BR-…, BR-CO-…, BR-DE-…) im Plugin; die amtliche Prüfung bleibt
//          beim KoSIT-Validator (Testkette).
// Schlüssel und Business Terms: docs/EINVOICE.md.
#pragma once

#include <string>
#include <vector>

#include "biz/json_access.h"
#include "util/util.h"

namespace gfm::biz::einv {

// XML → Modell. Wirft EINVOICE_PARSE_ERROR (kein XML) bzw. EINVOICE_UNKNOWN_PROFILE.
json::Value read(const std::string& xml);

// Ergänzt fehlende Werte nach den Rechenregeln der Norm: Positionsbeträge (Menge × Preis / Basismenge,
// abzüglich Nachlässe, zuzüglich Zuschläge), Steueraufschlüsselung je Kategorie und Satz, Summen BT-106 bis
// BT-115. Übergebene Werte bleiben; Abweichungen von mehr als 0,01 werden als Problem gemeldet.
json::Value complete(const json::Value& invoice, Problems& problems);

struct Finding {
    std::string rule;      // "BR-CO-15", "BR-DE-15", "GFM-…"
    std::string severity;  // "error", "warning", "info" (Eingabe übersetzt, z. B. „Stk.“ → H87)
    std::string path;      // Schlüssel im Modell, z. B. "lines[2].price"
    std::string message;
};
// Prüft das Modell (Pflichtangaben je Format, Rechenregeln, Codelisten, IBAN, Leitweg-ID).
// format: wie bei create ("" = allgemeine EN-16931-Regeln; unbekannte Namen → EINVOICE_FORMAT).
// normalize: Eingaben vorher übersetzen (einvoice_normalize.cpp); false für empfangene Rechnungen, deren
// Inhalt so geprüft werden soll, wie er im XML steht.
std::vector<Finding> check(const json::Value& invoice, const std::string& format, bool normalize = true);
// Schemaprüfung der Rechnungs-XML (src/xml/xsd.h) als Befunde: Regel "XSD", Pfad = Knotenpfad in der XML,
// Meldung mit Element und Zeile. schema: eingebauter Name oder "auto" (nach dem Wurzelelement). schemaName erhält
// das verwendete Schema. Nicht wohlgeformt → ein Befund. Hinweise der Prüfung (ZUGFeRD 2.6 gegen D16B angeglichen)
// kommen als Befunde mit severity "info". Wirft wie xml::validate (unbekanntes Wurzelelement …).
std::vector<Finding> schema_findings(const std::string& xml, const std::string& schema = "auto", std::string* schemaName = nullptr,
                                     size_t maxFindings = 50);
// Befunde als JSON-Array; jeder Befund mit hint (was zu tun ist), bt und label (Business Term) und – wenn das
// Modell _sources aus EInvoice.Map trägt – field (FileMaker-Feld bzw. Formel, aus dem der Wert kam).
std::string findings_json(const std::vector<Finding>& f, const json::Value* invoice = nullptr);

// Erklärung zu einer Regel ("BR-DE-15"), einem Schlüssel ("lines[0].unit") oder einer BT-Nummer ("BT-84", Liste);
// "" → {"rules":[…], "keys":[…]}. Unbekannt → INVALID_PARAMETER.
std::string explain_json(const std::string& what);

// Vorlage des Modells für ein Format: Beispielwerte, die Check für dieses Format bestehen.
// options: {"optional": true (auch freiwillige Angaben), "values": "empty" (Werte leer, Codes bleiben),
//           "help": true (_help: Schlüssel → BT-Nummer und Bezeichnung)}
json::Value template_model(const std::string& format, const json::Value* options);

// Modell → XML. format: "xrechnung-cii", "xrechnung-ubl", "peppol", "ubl", "zugferd-minimum",
// "zugferd-basic-wl", "zugferd-basic", "zugferd-en16931", "zugferd-extended", "zugferd-xrechnung", "ebinterface".
// Rechnet vorher mit complete() und prüft mit check(); bei Fehlern EINVOICE_INVALID mit detail.problems.
// options: {"checks": false} schaltet die Prüfung ab (nur Rechnen und Schreiben).
std::string create(const json::Value& invoice, const std::string& format, const json::Value* options);

// Bekannte Formatnamen (für Fehlermeldungen und Core.Info)
std::string formats_list();
// Kanonischer Formatname ("XRechnung" → "xrechnung-cii", "factur-x-basic" → "zugferd-basic"); "" bleibt "".
// Wirft EINVOICE_FORMAT bei unbekannten Namen.
std::string canonical_format(const std::string& format);

// Schweizer QR-Rechnung aus dem Modell (EInvoice.SwissQR): Empfänger = Verkäufer bzw. Kontoinhaber (erstes Konto
// aus CH/LI), Zahlungspflichtiger = Käufer, Betrag = Zahlbetrag, Referenz aus dem Verwendungszweck oder bei QR-IBAN
// aus der Rechnungsnummer, Rechnungsinformationen S1 (Nummer, Datum, UID, MWST-Sätze, Bedingungen). Ergebnis: Daten
// für SwissQR.Bill/Barcode.SwissQR, Hinweise in _notes. options: iban, reference, referenceBase, rf, message,
// language, debtor (false), amount (false), billInformation (false), alternativeSchemes, normalize (false).
json::Value swissqr_bill(const json::Value& invoice, const json::Value* options);

namespace detail {
// Übersetzt Eingaben aus FileMaker-Lösungen in Codes und Zahlen der Norm; Übersetzungen als Befund "info"
void normalize_into(json::Value& invoice, const std::string& format, std::vector<Finding>& findings);
// Rechnet nach der Norm (Positionsbeträge, Steueraufschlüsselung, Summen) und meldet Abweichungen
std::vector<Finding> complete_into(json::Value& invoice);
}  // namespace detail

// Lesbare HTML-Ansicht (eigenständige Seite mit eingebettetem CSS, ohne Skripte und ohne externe Inhalte).
// options: {"language": "de"|"en", "title": …, "check": true (Prüfbefunde oben anzeigen), "format": … (für die
//           Prüfung; Vorgabe das Format des Modells), "normalize": false (Eingaben nicht übersetzen, für empfangene
//           Rechnungen), "images": false (Bildanlagen nicht als Vorschau zeigen)}
// Unterpositionen (lines[].subLines) erscheinen eingerückt unter ihrer Hauptposition.
std::string view_html(const json::Value& invoice, const json::Value* options);

// ---- Zuordnung (EInvoice.Map) ----
// Ein Wert aus FileMaker, typisiert: Zahl als JSON-Zahl (Dezimalpunkt), Datum als JJJJ-MM-TT, Container als Base64.
struct MapValue {
    enum class Kind { Empty, Text, Number, Date, Binary };
    Kind kind = Kind::Empty;
    std::string text;
    std::string filename;  // Container
    std::string mimeType;  // Container (leer: aus der Dateiendung)
};
// Auswertung im Kontext des aufrufenden Datensatzes (Plugin: ExprEnv; Tests: Attrappe).
class MapContext {
public:
    virtual ~MapContext() = default;
    // FileMaker-Ausdruck (Feld oder Formel); false mit Meldung bei Fehler (z. B. Feld fehlt)
    virtual bool evaluate(const std::string& expression, MapValue& out, std::string& error) = 0;
    // SELECT über ExecuteSQL; params sind Ausdrücke (wie evaluate) für die ?-Platzhalter; file leer = aktuelle Datei
    virtual bool query(const std::string& file, const std::string& sql, const std::vector<std::string>& params,
                       std::vector<std::vector<MapValue>>& rows, std::string& error) = 0;
};
// Baut das Modell aus einer Zuordnung:
//   {"format": "xrechnung-cii",
//    "fixed":  {"currency": "EUR", "payment.meansCode": "58"},                     beliebiges JSON je Modellpfad
//    "fields": {"number": "Rechnungen::Nummer", "dueDate": "Rechnungen::Datum + 14"},   Feld oder Formel
//    "lists":  {"lines": {"sql": "SELECT Text, Menge, Preis FROM Positionen WHERE RechnungID = ?",
//                         "params": ["Rechnungen::ID"], "columns": ["name", "quantity", "price"],
//                         "fixed": {"unit": "H87"}, "file": "…"}}}
// Reihenfolge: fixed, lists, fields (Felder können also einzelne Listeneinträge ergänzen). Leere Werte entfallen.
// Modellpfade: "buyer.address.city", "payment.accounts[0].iban"; Spalte "." = der Eintrag selbst, "" = übergehen.
// Container unter "….content" setzen filename und mimeType daneben. _sources: Modellpfad → Ausdruck bzw. SQL-Spalte.
// options: {"sources": false, "keepEmpty": true}. Fehler in Ausdrücken/SQL: alle gesammelt → EINVOICE_MAPPING.
json::Value map_model(const json::Value& mapping, MapContext& ctx, const json::Value* options);
// Gerüst einer Zuordnung für ein Format (EInvoice.Template mit {"mapping": true}): fields mit den Beispielwerten
// der Vorlage als FileMaker-Textkonstanten, lists.lines mit SQL-Platzhaltern – zum Ersetzen durch eigene Felder.
json::Value mapping_template(const std::string& format, const json::Value* options);

// ---- Empfangen (Posteingang) ----
struct IncomingFile {
    std::string id, filename, mimeType, description;
    std::string source;  // "invoice" (Anlage in der Rechnung, BG-24) oder "pdf" (weiterer Anhang der PDF)
    std::string data;
};
struct Incoming {
    std::string container;        // "pdf" oder "xml"
    std::string xml;              // die Rechnungs-XML
    std::string invoiceFilename;  // Name der XML in der PDF (factur-x.xml …)
    std::string sha256;           // der Eingangsdatei (zum Ablegen und für die GoBD)
    json::Value invoice;          // Modell (wie read)
    std::vector<IncomingFile> files;
};
// Liest eine eingegangene Rechnung (XML oder PDF mit eingebetteter XML). Wirft wie read();
// PDF ohne Rechnung → EINVOICE_UNSUPPORTED_FORMAT.
Incoming open_incoming(const std::string& bytes);
// Anlage nach Nummer (ab 1) oder Dateiname bzw. Kennung; sonst EINVOICE_ATTACHMENT_NOT_FOUND
const IncomingFile& find_incoming_file(const Incoming& in, const std::string& key);
// [{"index","id","filename","mimeType","description","source","size","sha256"}]
std::string incoming_files_json(const Incoming& in);
// Erkennen ohne Fehler: {"isInvoice":true,"container","format","profile","syntax","specificationId","number",
// "issueDate","seller","currency","payable","attachments"} bzw. {"isInvoice":false,"container","reason","code"}
std::string detect_json(const std::string& bytes);
// Alles in einem: format, profile, container, sha256, xmlSha256, duplicateKey, summary, check, attachments, invoice,
// html. options: {"view": false, "content": true (Anlageninhalt im Modell lassen), "xml": true, "language": "en",
// "schema": false (ohne XSD-Prüfung; Vorgabe: die XML wird gegen das Schema ihrer Syntax geprüft, Befunde "XSD")}
std::string receive_json(const Incoming& in, const json::Value* options);

}  // namespace gfm::biz::einv
