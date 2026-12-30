// gFM Core – Fehlercodes (ADR-0003)
//
// Jeder Fehler wird als JSON zurückgegeben:
//   {"gfmError":{"code":"FILE_NOT_FOUND","num":2001,"message":"…","function":"File.Move","detail":{…}}}
// Nummernbereiche je Modul: Core 1xxx, File 2xxx, SQL 3xxx (MySQL 31xx), XML 4xxx, Process 5xxx,
// Image 6xxx, PDF/E-Rechnung 7xxx, Mail 8xxx, Kalender/Kontakte/Scanner 9xxx, Zahlungsverkehr 10xxx, Lizenz 11xxx/12xxx, KI 14xxx, Workflow 15xxx.
#pragma once

namespace gfm::err {

struct Code {
    const char* code;
    int num;
};

// Core
inline constexpr Code UnknownFunction       {"UNKNOWN_FUNCTION", 1001};
inline constexpr Code MissingParameter      {"MISSING_PARAMETER", 1002};
inline constexpr Code InvalidParameter      {"INVALID_PARAMETER", 1003};
inline constexpr Code TooManyParameters     {"TOO_MANY_PARAMETERS", 1004};
inline constexpr Code NotSupportedOnPlatform{"NOT_SUPPORTED_ON_PLATFORM", 1005};
inline constexpr Code NotSupportedOnServer  {"NOT_SUPPORTED_ON_SERVER", 1006};
inline constexpr Code NumberOverflow        {"NUMBER_OVERFLOW", 1010};   // Betrag/Menge zu groß für exakte Rechnung
inline constexpr Code TemplateError         {"TEMPLATE_ERROR", 1020};    // Text.Template: Vorlage fehlerhaft
inline constexpr Code OutOfMemory           {"OUT_OF_MEMORY", 1090};
inline constexpr Code Internal              {"INTERNAL_ERROR", 1099};

// File
inline constexpr Code FileNotFound          {"FILE_NOT_FOUND", 2001};
inline constexpr Code FileExists            {"FILE_EXISTS", 2002};
inline constexpr Code NotADirectory         {"NOT_A_DIRECTORY", 2003};
inline constexpr Code AccessDenied          {"ACCESS_DENIED", 2004};
inline constexpr Code IoError               {"IO_ERROR", 2005};
inline constexpr Code PathInvalid           {"PATH_INVALID", 2006};
inline constexpr Code HashUnsupported       {"HASH_UNSUPPORTED", 2010};
inline constexpr Code FolderNotEmpty        {"FOLDER_NOT_EMPTY", 2007};   // Ordner nicht leer (rekursiv = 1 löscht mit Inhalt)
inline constexpr Code ArchiveUnsupported    {"ARCHIVE_UNSUPPORTED", 2020}; // Format, Methode oder Verschlüsselung
inline constexpr Code ArchiveCorrupt        {"ARCHIVE_CORRUPT", 2021};     // Aufbau, Prüfsumme oder Größe stimmt nicht
inline constexpr Code ArchiveUnsafePath     {"ARCHIVE_UNSAFE_PATH", 2022}; // Eintrag verlässt den Zielordner
inline constexpr Code ClipboardNoImage      {"CLIPBOARD_NO_IMAGE", 6040};  // kein Bild in der Zwischenablage

// SQL
inline constexpr Code SqlError              {"SQL_ERROR", 3001};
inline constexpr Code SqlInvalidIdentifier  {"SQL_INVALID_IDENTIFIER", 3002};
inline constexpr Code SqlParameterCount     {"SQL_PARAMETER_COUNT", 3003};
inline constexpr Code SqlNoRecord           {"SQL_NO_RECORD", 3004};    // kein Datensatz mit dem Schlüsselwert
inline constexpr Code SqlNotUnique          {"SQL_NOT_UNIQUE", 3005};   // mehrere Datensätze, erwartet war genau einer

// MySQL (Codes der SQL Engine, engine/sql/src/proto.rs)
inline constexpr Code MysqlInvalidRequest   {"MYSQL_INVALID_REQUEST", 3101};  // Anfrage/Parameter fehlerhaft
inline constexpr Code MysqlConnect          {"MYSQL_CONNECT", 3102};          // Server nicht erreichbar/Host abgelehnt
inline constexpr Code MysqlTls              {"MYSQL_TLS", 3103};              // TLS-Aushandlung/Zertifikat
inline constexpr Code MysqlAuth             {"MYSQL_AUTH", 3104};             // Anmeldung abgelehnt
inline constexpr Code MysqlServer           {"MYSQL_SERVER", 3105};           // SQL-Fehler (detail: errno, sqlstate)
inline constexpr Code MysqlPolicy           {"MYSQL_POLICY", 3106};           // durch sql-policy.json gesperrt
inline constexpr Code MysqlUnknownHandle    {"MYSQL_UNKNOWN_HANDLE", 3107};   // Verbindungsnummer unbekannt/geschlossen
inline constexpr Code MysqlTimeout          {"MYSQL_TIMEOUT", 3108};
inline constexpr Code MysqlConnectionLost   {"MYSQL_CONNECTION_LOST", 3109};  // Verbindung abgerissen, Nummer ungültig
inline constexpr Code MysqlIo               {"MYSQL_IO", 3111};
inline constexpr Code MysqlEngine           {"MYSQL_ENGINE", 3120};           // SQL Engine fehlt, startet nicht, abgestürzt
inline constexpr Code MysqlInternal         {"MYSQL_INTERNAL", 3199};

// XML
inline constexpr Code XmlParseError         {"XML_PARSE_ERROR", 4001};  // XML nicht wohlgeformt
inline constexpr Code XmlXPathError         {"XML_XPATH_ERROR", 4002};  // Ausdruck fehlerhaft, Präfix unbekannt
inline constexpr Code XmlSchemaError        {"XML_SCHEMA_ERROR", 4003}; // Schema nicht lesbar/fehlerhaft, Verweis ins Netz

// Process
inline constexpr Code ProcessNotAllowed     {"PROCESS_NOT_ALLOWED", 5001};    // Programm nicht in der Allowlist
inline constexpr Code ProcessStartFailed    {"PROCESS_START_FAILED", 5002};   // Start vom System abgelehnt
inline constexpr Code ProcessUnknownHandle  {"PROCESS_UNKNOWN_HANDLE", 5003}; // Nummer unbekannt oder freigegeben
inline constexpr Code ProcessHashMismatch   {"PROCESS_HASH_MISMATCH", 5004};  // SHA-256 des Programms stimmt nicht
inline constexpr Code ProcessInputClosed    {"PROCESS_INPUT_CLOSED", 5005};   // Eingabe geschlossen bzw. Prozess beendet
inline constexpr Code ProcessBufferFull     {"PROCESS_BUFFER_FULL", 5006};    // Schreibpuffer über der Grenze
inline constexpr Code ScheduleUnknown       {"SCHEDULE_UNKNOWN", 1010};       // geplanter Script-Aufruf unbekannt

// Image (Bild, Barcode, OCR, Drucker)
inline constexpr Code ImageNotAnImage       {"IMAGE_NOT_AN_IMAGE", 6001};   // Parameter ist kein Bild-Container
inline constexpr Code ImageDecodeError      {"IMAGE_DECODE_ERROR", 6002};   // Bilddaten nicht lesbar
inline constexpr Code ImageEncodeError      {"IMAGE_ENCODE_ERROR", 6003};   // PNG/JPEG nicht erzeugbar
inline constexpr Code ImageTooLarge         {"IMAGE_TOO_LARGE", 6004};      // Kantenlänge über 32767 (FileMaker-Grenze)
inline constexpr Code BarcodeUnknownType    {"BARCODE_UNKNOWN_TYPE", 6010};
inline constexpr Code BarcodeError          {"BARCODE_ERROR", 6011};        // Zint lehnt Daten/Optionen ab
inline constexpr Code OcrError              {"OCR_ERROR", 6020};
inline constexpr Code PrinterNotFound       {"PRINTER_NOT_FOUND", 6030};
inline constexpr Code PrinterError          {"PRINTER_ERROR", 6031};

// PDF
inline constexpr Code PdfNotAPdf            {"PDF_NOT_A_PDF", 7001};        // kein PDF (Kopf fehlt) oder leer
inline constexpr Code PdfParseError         {"PDF_PARSE_ERROR", 7002};      // Aufbau nicht lesbar
inline constexpr Code PdfEncrypted          {"PDF_ENCRYPTED", 7003};        // verschlüsselt (PDF/A verbietet das)
inline constexpr Code PdfUnsupported        {"PDF_UNSUPPORTED", 7004};      // Filter o. Ä. nicht unterstützt
inline constexpr Code PdfAttachmentNotFound {"PDF_ATTACHMENT_NOT_FOUND", 7005};
inline constexpr Code PdfTooLarge           {"PDF_TOO_LARGE", 7006};        // Grenze für entpackte Daten
inline constexpr Code PdfFontsNotEmbedded   {"PDF_FONTS_NOT_EMBEDDED", 7007};  // PDF/A unmöglich: Schriften fehlen in der Datei
inline constexpr Code PdfaNotPossible       {"PDF_PDFA_NOT_POSSIBLE", 7008};   // PDF/A unmöglich ohne Neuzeichnen (Detail: problems)
inline constexpr Code EInvoiceProfile       {"EINVOICE_UNKNOWN_PROFILE", 7010};  // XML-Profil nicht erkannt
inline constexpr Code EInvoiceInvalid       {"EINVOICE_INVALID", 7011};          // Rechnungsdaten unvollständig/widersprüchlich (detail.problems)
inline constexpr Code EInvoiceFormat        {"EINVOICE_UNSUPPORTED_FORMAT", 7012};  // gewünschtes Format unbekannt
inline constexpr Code EInvoiceParse         {"EINVOICE_PARSE_ERROR", 7013};     // XML ist keine lesbare E-Rechnung
inline constexpr Code EInvoiceAttachmentNotFound {"EINVOICE_ATTACHMENT_NOT_FOUND", 7014};  // Anlage (Nummer/Dateiname) fehlt
inline constexpr Code EInvoiceMapping       {"EINVOICE_MAPPING", 7015};         // Zuordnung: Ausdruck/SQL fehlerhaft (detail.problems)

// Mail (Codes der Mail Engine, engine/mail/src/proto.rs)
inline constexpr Code MailInvalidRequest    {"MAIL_INVALID_REQUEST", 8001};
inline constexpr Code MailConnect           {"MAIL_CONNECT", 8002};
inline constexpr Code MailTls               {"MAIL_TLS", 8003};
inline constexpr Code MailAuth              {"MAIL_AUTH", 8004};
inline constexpr Code MailProtocol          {"MAIL_PROTOCOL", 8005};
inline constexpr Code MailPolicy            {"MAIL_POLICY", 8006};     // durch mail-policy.json gesperrt
inline constexpr Code MailNotFound          {"MAIL_NOT_FOUND", 8007};
inline constexpr Code MailTimeout           {"MAIL_TIMEOUT", 8008};
inline constexpr Code MailParse             {"MAIL_PARSE", 8009};
inline constexpr Code MailRejected          {"MAIL_REJECTED", 8010};
inline constexpr Code MailIo                {"MAIL_IO", 8011};
inline constexpr Code MailEngine            {"MAIL_ENGINE", 8020};     // Engine fehlt, startet nicht oder ist abgestürzt
inline constexpr Code MailInternal          {"MAIL_INTERNAL", 8099};

// Kalender, Kontakte (EventKit/Contacts, nur macOS) und Scanner
inline constexpr Code PimAccessDenied       {"PIM_ACCESS_DENIED", 9001};  // kein Zugriff (Datenschutz-Einstellungen)
inline constexpr Code PimNotFound           {"PIM_NOT_FOUND", 9002};      // Termin/Kalender/Kontakt unbekannt
inline constexpr Code PimSaveFailed         {"PIM_SAVE_FAILED", 9003};    // Speichern/Löschen abgelehnt
inline constexpr Code PimFetchFailed        {"PIM_FETCH_FAILED", 9004};   // Lesen fehlgeschlagen
inline constexpr Code ScanNoDevice          {"SCAN_NO_DEVICE", 9101};     // kein bzw. unbekannter Scanner
inline constexpr Code ScanFailed            {"SCAN_FAILED", 9102};        // Scan oder Gerätesitzung fehlgeschlagen
inline constexpr Code ScanBusy              {"SCAN_BUSY", 9103};          // es läuft schon ein Scan/Panel
// Zahlungsverkehr 10xxx
inline constexpr Code SepaInvalid           {"SEPA_INVALID", 10010};              // Zahlungsdaten unvollständig/ungültig (detail.problems)
inline constexpr Code BankStatementFormat   {"BANK_STATEMENT_UNKNOWN_FORMAT", 10020};  // weder camt noch MT940/942
inline constexpr Code BankStatementParse    {"BANK_STATEMENT_PARSE_ERROR", 10021};
// Lizenz 11xxx (Block 12, M1; Detailplanung LIZENZSERVER-M0-M1.md 4.4). Ein fehlender oder abgelaufener
// Lizenzzustand ist kein Fehler: License.Verify liefert dann access = none mit Grund.
inline constexpr Code LicenseNotConfigured  {"LICENSE_NOT_CONFIGURED", 11001};   // kein License.Configure in dieser Sitzung
inline constexpr Code LicenseConfigInvalid  {"LICENSE_CONFIG_INVALID", 11002};   // Paket unvollständig, Schlüssel unlesbar oder < 3072 Bit
inline constexpr Code LicenseStoreInvalid   {"LICENSE_STORE_INVALID", 11003};    // store kein gültiges JSON bzw. falsches Produkt
inline constexpr Code LicenseNotActivated   {"LICENSE_NOT_ACTIVATED", 11004};    // kein Token auf dieser Maschine (z. B. Dateikopie)
inline constexpr Code LicenseSecretStore    {"LICENSE_SECRET_STORE", 11005};     // Schlüsselbund/Credential Manager nicht verfügbar
inline constexpr Code LicenseHostId         {"LICENSE_HOST_ID", 11006};          // Maschinenkennung nicht lesbar
inline constexpr Code LicenseEngine         {"LICENSE_ENGINE", 11007};           // Lizenz-Engine fehlt oder antwortet nicht
inline constexpr Code LicenseNetwork        {"LICENSE_NETWORK", 11008};          // keine Verbindung, TLS, Zeitüberschreitung
inline constexpr Code LicenseServer         {"LICENSE_SERVER", 11009};           // Server lehnt ab (detail.status, code, messageKey)
inline constexpr Code LicenseResponseInvalid {"LICENSE_RESPONSE_INVALID", 11010}; // Antwort/Nachweis passt nicht (Signatur, Bindung, Nonce)
inline constexpr Code LicensePurchaseUnknown {"LICENSE_PURCHASE_UNKNOWN", 11011};  // Kaufabsicht nicht auf diesem Rechner bzw. abgelaufen (M2)
inline constexpr Code LicenseCatalogInvalid  {"LICENSE_CATALOG_INVALID", 11012};   // Katalog fehlt, Signatur oder Ablauf ungültig (M2)
inline constexpr Code LicenseAmbiguous      {"LICENSE_AMBIGUOUS", 11013};         // mehrere Lösungen konfiguriert, Datei keiner zugeordnet (M3)
// ---- Verwaltung des Lizenzservers (LicenseAdmin.*, Block 12, M3) -------------------------------------------------------
// Antworten des Servers (auch Ablehnungen) liefert LicenseAdmin.Call als Ergebnis mit status, kein Fehler.
inline constexpr Code LicenseAdminNotPaired   {"LICENSEADMIN_NOT_PAIRED", 12001};    // keine Verbindung dieses Namens auf diesem Rechner
inline constexpr Code LicenseAdminExists      {"LICENSEADMIN_EXISTS", 12002};        // Verbindungsname schon vergeben
inline constexpr Code LicenseAdminInvalid     {"LICENSEADMIN_INVALID", 12003};       // Name, Adresse, Zugang, Pfad oder Optionen ungültig
inline constexpr Code LicenseAdminKey         {"LICENSEADMIN_KEY", 12004};           // Geräteschlüssel: anlegen, signieren, löschen
inline constexpr Code LicenseAdminUnsupported {"LICENSEADMIN_UNSUPPORTED", 12005};   // FileMaker Server, Linux, Go: nur am Arbeitsplatz
inline constexpr Code LicenseAdminNetwork     {"LICENSEADMIN_NETWORK", 12006};       // keine Verbindung, TLS, Zeitüberschreitung, Engine
inline constexpr Code LicenseAdminRefused     {"LICENSEADMIN_REFUSED", 12007};       // Kopplung abgelehnt (detail.code: Zugang, Code, Schlüssel)
inline constexpr Code LicenseAdminInactive    {"LICENSEADMIN_INACTIVE", 12008};      // Gerät widerrufen oder abgelaufen: neu koppeln
inline constexpr Code LicenseAdminResponse    {"LICENSEADMIN_RESPONSE", 12009};      // Antwort des Servers unlesbar
inline constexpr Code LicenseAdminStore       {"LICENSEADMIN_STORE", 12010};         // Verbindungsdatei nicht les- oder schreibbar
// ---- KI 14xxx (AI.*, Block 13; Codes der AI Engine, engine/ai/src/proto.rs) -------------------------------------------
// 13xxx belegt der License Manager in seinen Scripts (13000 + HTTP-Status). AI.Status meldet Unerreichbarkeit im Ergebnis.
inline constexpr Code AiInvalidRequest      {"AI_INVALID_REQUEST", 14001};     // Anfrage/Parameter der Engine fehlerhaft
inline constexpr Code AiNotConfigured       {"AI_NOT_CONFIGURED", 14002};      // Verbindung unbekannt, kein Modell angegeben
inline constexpr Code AiPolicy              {"AI_POLICY", 14003};              // durch ai-policy.json gesperrt, Cloud-Modell ohne Freigabe
inline constexpr Code AiConnect             {"AI_CONNECT", 14004};             // Name nicht auflösbar, Verbindung abgelehnt
inline constexpr Code AiTls                 {"AI_TLS", 14005};                 // TLS-Aushandlung, Zertifikat, Fingerabdruck
inline constexpr Code AiAuth                {"AI_AUTH", 14006};                // API-Schlüssel fehlt oder falsch (401/403)
inline constexpr Code AiTimeout             {"AI_TIMEOUT", 14007};
inline constexpr Code AiModelNotFound       {"AI_MODEL_NOT_FOUND", 14008};
inline constexpr Code AiModelCapability     {"AI_MODEL_CAPABILITY", 14009};    // Modell kann keine Bilder, Werkzeuge, Embeddings
inline constexpr Code AiBusy                {"AI_BUSY", 14010};                // Server/Engine ausgelastet (429/503, maxParallel)
inline constexpr Code AiServer              {"AI_SERVER", 14011};              // andere Ablehnung des Servers (detail.status)
inline constexpr Code AiResponse            {"AI_RESPONSE", 14012};            // Antwort unlesbar, unvollständig, JSON passt nicht zum Schema
inline constexpr Code AiCancelled           {"AI_CANCELLED", 14013};
inline constexpr Code AiJobUnknown          {"AI_JOB_UNKNOWN", 14014};         // Auftrag unbekannt, freigegeben oder einer anderen Sitzung
inline constexpr Code AiJobRunning          {"AI_JOB_RUNNING", 14015};         // AI.Result vor dem Ende
inline constexpr Code AiTool                {"AI_TOOL", 14016};                // Werkzeugergebnis fehlt/ungültig, zu viele Runden
inline constexpr Code AiLimit               {"AI_LIMIT", 14017};               // zu groß, zu viele Aufträge oder Werkzeuge
inline constexpr Code AiScriptNotAllowed    {"AI_SCRIPT_NOT_ALLOWED", 14018};  // Script-Werkzeug ohne AI.AllowScripts
inline constexpr Code AiEngine              {"AI_ENGINE", 14020};              // AI Engine fehlt, startet nicht, abgestürzt
inline constexpr Code AiInternal            {"AI_INTERNAL", 14099};
// ---- Workflow Engine 15xxx (Workflow.* und benutzerdefinierte Funktionen, seit 0.20.0, ADR-0018) ------------------------
inline constexpr Code WorkflowInvalid       {"WORKFLOW_INVALID", 15001};         // Definition fehlerhaft (detail.problems)
inline constexpr Code WorkflowNotFound      {"WORKFLOW_NOT_FOUND", 15002};
inline constexpr Code WorkflowExists        {"WORKFLOW_EXISTS", 15003};          // Name oder ID in dieser Ablage schon vergeben
inline constexpr Code WorkflowConflict      {"WORKFLOW_CONFLICT", 15004};        // inzwischen geändert bzw. Version nicht höher
inline constexpr Code WorkflowNotReleased   {"WORKFLOW_NOT_RELEASED", 15005};    // nicht freigegeben, Bestätigung fehlt oder Stand verändert
inline constexpr Code WorkflowPermission    {"WORKFLOW_PERMISSION", 15006};      // Wirkung nicht freigegeben bzw. durch Richtlinie gesperrt
inline constexpr Code WorkflowParameter     {"WORKFLOW_PARAMETER", 15007};       // Parameter fehlt, unbekannt oder falscher Typ
inline constexpr Code WorkflowStep          {"WORKFLOW_STEP", 15008};            // Schritt fehlgeschlagen (detail.step, detail.cause)
inline constexpr Code WorkflowPluginMissing {"WORKFLOW_PLUGIN_MISSING", 15009};  // Fremdplugin fehlt, ist abgeschaltet oder zu alt
inline constexpr Code WorkflowRecursion     {"WORKFLOW_RECURSION", 15010};       // ruft sich selbst auf bzw. zu tief verschachtelt
inline constexpr Code WorkflowLimit         {"WORKFLOW_LIMIT", 15011};           // Schritte, Wiederholungen oder Dauer überschritten
inline constexpr Code WorkflowAborted       {"WORKFLOW_ABORTED", 15012};         // Schritt „fail“ (detail.reason)
inline constexpr Code WorkflowDraftUnknown  {"WORKFLOW_DRAFT_UNKNOWN", 15013};   // Entwurf dieser Sitzung unbekannt
inline constexpr Code WorkflowStorage       {"WORKFLOW_STORAGE", 15014};         // Ablage oder Richtlinie nicht les- bzw. schreibbar
inline constexpr Code WorkflowSchema        {"WORKFLOW_SCHEMA", 15015};          // Format unbekannt oder neuer als dieses Plugin
inline constexpr Code WorkflowValue         {"WORKFLOW_VALUE", 15016};           // Wert passt nicht zum Typ

}  // namespace gfm::err
