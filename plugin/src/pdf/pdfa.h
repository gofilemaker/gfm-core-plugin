// gFM Core – PDF/A-3b und E-Rechnung (ZUGFeRD 1.0, ZUGFeRD 2.x/Factur-X, XRechnung als CII)
//
// Ersetzt die DynaPDF-Kette aus gFM (New, SetImportFlags PrepareForPDFA, OpenPDFFromFile, ImportPDFFile,
// SetLanguage, CreateStructureTree, SetReplaceICCProfileData, AttachFileText, AssociateEmbFile,
// CheckConformance "ZUGFeRD …", AddOutputIntentEx, Save) durch einen Aufruf. Das FileMaker-PDF wird
// nicht neu gerendert: Inhalt, Schriften und Bilder bleiben, wie FileMaker sie geschrieben hat.
// Ergänzt werden XMP-Metadaten (pdfaid 3/B, Dublin Core, Erweiterungsschema fx bzw. zf),
// OutputIntent mit ICC-Profil (eingebautes sRGB oder übergebenes Profil), Info passend zu XMP,
// Dokument-ID, die XML-Datei als EmbeddedFile mit AFRelationship im /AF-Array und im Namensbaum.
//
// Seit 0.15.1 prüft make_pdfa3 die Vorlage vorher auf die Regeln der ISO 19005-2/-3, die sich ohne
// Neuzeichnen prüfen lassen (Farbräume gegen das Ausgabeprofil, Formulare, Aktionen, Anmerkungen,
// Signaturen, Filter, Grafikzustand, optionale Inhalte, Anhänge). Was sich ohne Änderung des Aussehens
// beheben lässt, wird behoben und in PdfaResult::fixes gemeldet; alles andere führt zu
// PDF_PDFA_NOT_POSSIBLE mit der Liste der Befunde. Nicht geprüft werden die Schriftprogramme selbst
// (Breiten, Glyphen, cmap) und JPEG-2000-Daten.
#pragma once

#include <string>
#include <vector>

namespace gfm::pdf {

class Document;

struct Profile {
    std::string family;        // "factur-x" (ZUGFeRD 2.1+/Factur-X), "zugferd2" (ZUGFeRD 2.0), "zugferd1"
    std::string level;         // MINIMUM, BASIC WL, BASIC, EN 16931, EXTENDED, XRECHNUNG; ZUGFeRD 1: BASIC/COMFORT/EXTENDED
    std::string filename;      // factur-x.xml, xrechnung.xml, zugferd-invoice.xml (2.0), ZUGFeRD-invoice.xml (1.0)
    std::string relationship;  // Alternative bzw. Data (MINIMUM, BASIC WL)
    std::string guideline;     // gelesene Kennung aus dem XML
    std::string syntax;        // CII, CII-D14 (ZUGFeRD 1), UBL
};

// Profil aus dem Rechnungs-XML (GuidelineSpecifiedDocumentContextParameter/ID).
// Wirft EINVOICE_UNKNOWN_PROFILE (unbekannt, UBL) bzw. XML_PARSE_ERROR.
Profile detect_profile(const std::string& xml);

struct PdfaOptions {
    std::string level;          // Profil überschreiben ("" = aus dem XML)
    std::string filename;       // Dateiname des Anhangs überschreiben
    std::string relationship;   // AFRelationship überschreiben
    std::string description;    // /Desc des Anhangs ("" = "Rechnungsdaten <Profil>")
    std::string title, author, subject, keywords, lang;  // Metadaten (leer = aus dem PDF übernehmen)
    std::string icc;            // eigenes ICC-Profil (Bytes); leer = eingebautes sRGB
    std::string producer = "gFM Core";
    std::string now;            // Zeitpunkt ISO 8601 mit Zone (Tests); leer = jetzt
};

// Befund der PDF/A-Prüfung
struct PdfaIssue {
    std::string code;           // z. B. "DEVICE_CMYK", "WIDGET_ACTION"
    std::string rule;           // Abschnitt der ISO 19005-2/-3, z. B. "6.2.4.3"
    std::string message;        // Beschreibung
    int count = 0;              // Vorkommen
    std::vector<int> pages;     // betroffene Seiten ab 1 (höchstens 20), leer = dokumentweit
};

struct PdfaReport {
    std::vector<std::string> fontsNotEmbedded;
    std::vector<PdfaIssue> problems;    // verhindern PDF/A
    std::vector<PdfaIssue> fixes;       // behebt make_pdfa3 beim Umwandeln
    std::string outputIntent;           // Kennung des Ausgabeprofils
    std::string outputIntentSource;     // "builtin" (sRGB), "parameter" (icc) oder "pdf" (aus der Vorlage)
    int outputComponents = 0;           // 1 (Grau), 3 (RGB), 4 (CMYK)
    int pages = 0;
    bool possible() const { return fontsNotEmbedded.empty() && problems.empty(); }
};

struct PdfaResult {
    std::string pdf;
    Profile profile;            // leer, wenn ohne XML
    int pages = 0;
    int annotationsFixed = 0;   // Anmerkungen, deren Druck-Flag gesetzt wurde
    int fontSetsRemoved = 0;    // /CIDSet bzw. /CharSet entfernt (optional, aber oft unvollständig)
    std::vector<PdfaIssue> fixes;  // Änderungen an der Vorlage (siehe PdfaReport::fixes)
};

// Schriften, deren Programm nicht in der Datei steckt (BaseFont-Namen, ohne Typ-3-Schriften).
// Prüft die von Root erreichbaren Schriften; PDF/A verlangt eingebettete Schriften.
std::vector<std::string> fonts_not_embedded(const Document& doc);

// xml leer → nur PDF/A-3b ohne Rechnungsdaten. Wirft PDF_* bzw. EINVOICE_UNKNOWN_PROFILE,
// PDF_FONTS_NOT_EMBEDDED (Detail: fonts, problems) und PDF_PDFA_NOT_POSSIBLE (Detail: problems).
PdfaResult make_pdfa3(const std::string& pdf, const std::string& xml, const PdfaOptions& options);

// Dieselbe Prüfung ohne Umwandlung (options: nur icc wird ausgewertet). Wirft nur, wenn die PDF nicht
// lesbar oder verschlüsselt ist bzw. das ICC-Profil ungültig.
PdfaReport check_pdfa3(const std::string& pdf, const PdfaOptions& options);

// Befunde als JSON-Array [{code, rule, message, count, pages}]
std::string issues_json(const std::vector<PdfaIssue>& issues);

// PDF/A- und E-Rechnungs-Kennung aus den XMP-Metadaten des Katalogs (leer, wenn nicht vorhanden)
struct XmpIds {
    std::string pdfaPart, pdfaConformance;               // "3", "B"
    std::string invoiceFile, invoiceLevel, invoiceVersion;  // fx:/zf:DocumentFileName, ConformanceLevel, Version
};
XmpIds read_xmp_ids(const Document& doc);
// Rechnungs-XML einer PDF (ZUGFeRD 1/2, Factur-X, XRechnung; Name aus den XMP-Daten, sonst übliche Namen,
// sonst die erste eingebettete XML-Datei, die eine Rechnung ist); "" wenn keine.
std::string invoice_xml(const Document& doc);
// Bytes als Text: UTF-8 (BOM entfernt), UTF-16 mit BOM, sonst ISO-8859-1
std::string bytes_to_text(const std::string& bytes);

// Eingebautes sRGB-Profil (ICC v2, Matrix/TRC, Primärfarben IEC 61966-2.1, an D50 angepasst)
std::string srgb_icc();

// "2026-12-09T15:30:00+01:00" → "D:20261209153000+01'00'"
std::string iso_to_pdf_date(const std::string& iso);
// Jetzt als ISO 8601 mit lokaler Zeitzone
std::string now_iso();

}  // namespace gfm::pdf
