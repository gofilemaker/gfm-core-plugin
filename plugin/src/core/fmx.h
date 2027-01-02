// gFM Core – Anbindung an das FileMaker Plugin SDK
//
// Kapselt die SDK-Typen, damit Module nur mit std::string (UTF-8) arbeiten.
// Die SDK-Header werden NICHT mit dem Repository verteilt (Claris-Lizenz);
// der Build erwartet sie unter FMX_SDK_DIR (siehe plugin/README.md).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

// Windows-Querbau (llvm-mingw, Clang im GCC-Modus): Das SDK leitet fmx::int64, fmx::uint64, fmx::ptrtype und
// fmx::unusedid aus _MSC_VER ab. Ohne MSVC wären die ersten drei „long“ (unter Windows nur 32 Bit) und unusedid
// 32 statt 16 Bit breit; FMX_ExternCallStruct hätte dann ein anderes Layout als in FileMaker (MSVC), und
// FileMaker meldete beim Laden „Invalid plug-in options“ (Block 11, Etappe 7). Für die SDK-Header wird _MSC_VER
// deshalb vorübergehend gesetzt; alle Standard-Header, die sie einbinden, sind oben schon geladen.
#if defined(_WIN32) && !defined(_MSC_VER)
#define _MSC_VER 1900
#define GFM_SDK_MSC_VER_GESETZT 1
#endif

#include "FMWrapper/FMXBinaryData.h"
#include "FMWrapper/FMXCalcEngine.h"
#include "FMWrapper/FMXData.h"
#include "FMWrapper/FMXDateTime.h"
#include "FMWrapper/FMXExtern.h"
#include "FMWrapper/FMXFixPt.h"
#include "FMWrapper/FMXText.h"
#include "FMWrapper/FMXTypes.h"

#if defined(GFM_SDK_MSC_VER_GESETZT)
#undef _MSC_VER
#undef GFM_SDK_MSC_VER_GESETZT
#endif

static_assert(sizeof(fmx::int64) == 8 && sizeof(fmx::uint64) == 8 && sizeof(fmx::ptrtype) == 8,
              "FMX: 64-Bit-Typen des SDK müssen 8 Byte groß sein");
#if defined(_WIN32)
// Layout wie FileMaker für Windows (MSVC, pack 1): unusedID 16 Bit, whichCall an Byte 13, result an Byte 40.
static_assert(sizeof(fmx::unusedid) == 2, "FMX: unusedid muss unter Windows 16 Bit breit sein");
static_assert(offsetof(FMX_ExternCallStruct, whichCall) == 13 && offsetof(FMX_ExternCallStruct, parm2) == 16 &&
                  offsetof(FMX_ExternCallStruct, result) == 40 && sizeof(FMX_ExternCallStruct) == 72,
              "FMX: FMX_ExternCallStruct weicht vom Windows-Layout von FileMaker ab");
#endif

#include "util/util.h"

namespace gfm {

std::string to_utf8(const fmx::Text& text);
void assign_utf8(fmx::Text& text, const std::string& utf8);

// Parameter eines GFM-Aufrufs ohne den Funktionsnamen (Index 0 = erster Parameter nach dem Namen).
class Args {
public:
    Args(const fmx::DataVect& parms, fmx::uint32 offset) : parms_(parms), offset_(offset) {}
    fmx::uint32 size() const { return parms_.Size() > offset_ ? parms_.Size() - offset_ : 0; }
    bool has(fmx::uint32 i) const { return i < size(); }
    // Text des Parameters; fehlt er, gilt der Vorgabewert.
    std::string text(fmx::uint32 i, const std::string& fallback = {}) const;
    // Pflichtparameter: wirft MissingParameter, wenn er fehlt oder leer ist.
    std::string required(fmx::uint32 i, const char* name) const;
    long long integer(fmx::uint32 i, long long fallback) const;
    double real(fmx::uint32 i, double fallback) const;  // Zahl mit Nachkommastellen (FileMaker-Zahl)
    const fmx::Data& data(fmx::uint32 i) const { return parms_.At(offset_ + i); }
private:
    const fmx::DataVect& parms_;
    fmx::uint32 offset_;
};

struct Context {
    const fmx::ExprEnv& env;
    const Args& args;
    fmx::Data& result;
    std::string function;
};

void set_text(fmx::Data& result, const std::string& utf8);
void set_number(fmx::Data& result, long long value);
// FileMaker-Datum als Ergebnis (Jahr, Monat 1–12, Tag)
void set_date(fmx::Data& result, int year, int month, int day);
// Zahl mit Nachkommastellen als Ergebnis
void set_real(fmx::Data& result, double value);
// Datum/Zeitstempel eines Parameters: FileMaker-Datum bzw. -Zeitstempel direkt, sonst Text (ISO, deutsch, US).
// false, wenn leer oder nicht lesbar.
bool date_parts(const fmx::Data& data, const std::string& text, datetime::Parts& out);

// ---- Container -----------------------------------------------------------------------
// Ein Datenstrom eines Containers ("PNGf", "JPEG", "FILE", "FNAM", "SIZE", …) mit seinen Bytes.
struct Stream {
    std::string type;  // genau 4 Zeichen
    std::vector<uint8_t> bytes;
};
struct ContainerData {
    std::vector<Stream> streams;
    std::string filename;  // aus FNAM (ohne Pfadpräfix), sonst leer
    int width = 0, height = 0;  // aus SIZE, sonst 0
    const Stream* find(const char* type) const;
    // Der Bildstrom, der ein Bild am getreuesten enthält: MAIN, sonst PNGf, TIFF, HEIC, BMPf,
    // GIFf, JPEG, FILE, "PDF ". nullptr, wenn keiner da ist.
    const Stream* best_image() const;
};
// Liest alle Ströme; wirft IMAGE_NOT_AN_IMAGE, wenn der Wert kein Container ist oder leer.
ContainerData read_container(const fmx::Data& data, const char* parameterName);
// Setzt ein Bild als Ergebnis: Bildstrom (type, z. B. "PNGf"/"JPEG"), SIZE und Dateiname.
void set_image(fmx::Data& result, const char* type, const std::vector<uint8_t>& bytes, int width, int height,
               const std::string& filename);

// Setzt eine Datei als Ergebnis: ein Strom (z. B. "PDF " oder "FILE") und Dateiname, ohne SIZE.
void set_file(fmx::Data& result, const char* type, const std::string& bytes, const std::string& filename);

// Wandelt FileMaker-Pfade (filemac:/…, file:…) über ConvertFromFileMakerPath in native Pfade um;
// native Pfade bleiben unverändert.
std::string native_path(const Context& ctx, const std::string& path);

// Native Pfade über ConvertToFileMakerPath in FileMaker-Pfade (FileMaker Pro 26 auf macOS liefert "file:/Volume/…", gemessen 09.12.).
std::string filemaker_path(const Context& ctx, const std::string& nativePath);

// Hat der Host eine Benutzeroberfläche (FileMaker Pro)? Server, Data API, Web und Kommandozeile nicht.
bool has_user_interface();
// Plattformkennung dieses Builds: "mac", "win" oder "linux".
const char* platform_id();

// Name der aktuellen Datei (Get(FileName)).
std::string current_file_name(const fmx::ExprEnv& env);

// SQL in einer geöffneten Datei, als Zeilen oder als Text. Ruft eine mit ExprEnv::Evaluate ausgewertete Formel ihrerseits
// das Plugin auf, lehnt FileMaker danach jedes SQL über die Umgebung des äußeren Aufrufs mit 825 ab (gemessen 02.01.2027 in
// FileMaker 26, auf FileMaker Server mit 5). Die Workflow Engine holt so jedes Zwischenergebnis. Ausgeführt ist dann nichts. Eine eigene Umgebung mit
// FMX_SetToCurrentEnv erbt den Fehler, innerhalb einer Formel gelingt dieselbe Anweisung: dort wird sie wiederholt.
fmx::errcode file_sql(const fmx::ExprEnv& env, const fmx::Text& sql, const fmx::Text& file, const fmx::DataVect& params, fmx::RowVect& rows);
fmx::errcode file_sql_text(const fmx::ExprEnv& env, const fmx::Text& sql, const fmx::Text& file, const fmx::DataVect& params, fmx::Data& out, uint16_t colSep, uint16_t rowSep);
void nested_env_call(const fmx::ExprEnv& env, const fmx::DataVect& parms);  // GFM ( "~env" ; kennung ), nur für file_sql

// ---- Funktionsregister ------------------------------------------------------------
using Handler = void (*)(Context&);

struct FunctionInfo {
    std::string name;         // "Modul.Funktion"
    std::string signature;    // "File.List ( pfad { ; format ; versteckte } )"
    std::string description;  // kurz, deutsch
    int minArgs;              // ohne Funktionsnamen
    int maxArgs;              // -1 = beliebig
    std::string platforms;    // "mac,win,linux"
    bool server;              // auf FileMaker Server nutzbar
    Handler handler;
};

void register_function(FunctionInfo info);
const FunctionInfo* find_function(const std::string& name);
std::vector<const FunctionInfo*> all_functions();

// Letzter Fehler je FileMaker-Sitzung.
void set_last_error(fmx::ptrtype session, const std::string& json);
std::string last_error(fmx::ptrtype session);
void clear_session(fmx::ptrtype session);

// Laufzeitinformationen aus kFMXT_Init.
struct Runtime {
    int extnVersion = 0;
    int application = -1;  // FMX_Application
    std::string appVersion;
};
Runtime& runtime();

// Modulregistrierung
// Hängt eine Zeile an gfm-core.log an (Ordner siehe Core.Log); wirft nie.
bool write_log(const std::string& level, std::string text) noexcept;
// Ablaufverfolgung an? (Umgebungsvariable GFM_CORE_TRACE=1 oder Diagnose im Einstellungsdialog, siehe plugin.cpp)
bool trace_enabled() noexcept;
// Inhalt von Core.Info (JSON); auch für den Info-Dialog
std::string core_info_json();
// Info- und Einstellungsdialog (FileMaker-Einstellungen > Plugins > „Konfigurieren …“; macOS prefs_mac.mm,
// Windows prefs_win.cpp, sonst ohne Wirkung). Nur auf dem Hauptthread von FileMaker Pro.
void show_preferences();

void register_core_module();
void register_sql_module();
void sql_release_session(fmx::ptrtype session);  // SQL.LastIdleError einer Sitzung auf FileMaker Server vergessen
void sql_on_idle(int level);  // Schemaänderungen aus SQL.ExecuteOnIdle
void register_file_module();
void register_xml_module();
void register_system_module();
void register_ui_module();       // Dialog.* und Progress.* (macOS: ui_mac.mm)
void register_image_module();    // Barcode.*, Image.*, OCR.* (image_module.cpp)
void register_printer_module();  // Printer.* (macOS: printer_mac.mm)
void register_pdf_module();      // PDF.* (pdf_module.cpp)
void register_payment_module();  // IBAN.*, SEPA.*, Bank.*, Payment.* (modules/biz/payment_module.cpp)
void register_text_module();     // Text.Format, Text.Template, CSV.Write, Date.* (modules/biz/text_module.cpp)
void register_einvoice_module(); // EInvoice.* (modules/biz/einvoice_module.cpp)
void register_swissqr_module();  // SwissQR.* (modules/biz/swissqr_module.cpp)
void register_process_module();  // Process.*, Core.ScheduleScript (process_module.cpp)
// Idle-Aufruf von FileMaker (Hauptthread): startet fällige Script-Rückrufe.
void process_on_idle(int idleLevel);
// Beendet die Prozesse einer Sitzung (0 = alle, beim Plugin-Ende).
void process_release_session(fmx::ptrtype session);
// Ordner des Plugin-Bundles (macOS: ".../gFM Core.fmplugin") und Einstellungsordner von gFM Core
// (macOS: ~/Library/Application Support/gFM Core). Leer, wenn unbekannt.
std::string plugin_bundle_dir();
std::string plugin_engine_dir();  // macOS Contents/Helpers, sonst "gFM Core Engines" neben der Bibliothek
std::string config_dir_path();
// Plant einen Script-Aufruf (läuft im nächsten freien Idle-Aufruf nach delayMs).
void schedule_script(const std::string& file, const std::string& script, const std::string& parameter,
                     long long delayMs, fmx::ptrtype session);
void register_mail_module();      // Mail.* (mail_module.cpp, spricht die Mail Engine an)
void mail_on_idle();              // liefert Antworten asynchroner Mail-Anfragen aus
void mail_shutdown();             // beendet die Mail Engine
void register_mysql_module();     // MySQL.* (mysql_module.cpp, spricht die SQL Engine an)
void mysql_on_idle();             // liefert Antworten asynchroner MySQL-Anfragen aus
void mysql_shutdown();            // beendet die SQL Engine (schließt alle Verbindungen)
void register_license_module();   // License.* (modules/license/license_module.cpp, spricht die Lizenz-Engine an)
void license_release_session(fmx::ptrtype session);  // Sitzungszustand von License.Configure freigeben
void license_shutdown();          // beendet die Lizenz-Engine
// Prüft Parameterzahl, Plattform und Server und führt eine angemeldete Funktion aus; wirft Error. offset: Index des ersten
// Parameters in parms. Liefert den Namen in der angemeldeten Schreibweise.
std::string invoke_function(const fmx::ExprEnv& env, const std::string& name, const fmx::DataVect& parms, fmx::uint32 offset,
                            fmx::Data& result);
void register_workflow_module();  // Workflow.* (modules/workflow/workflow_module.cpp, Kern plugin/src/workflow)
bool workflow_direct(Context& ctx, const std::string& name);  // GFM ( "Custom.…" ); false = kein Workflow dieses Namens
void workflow_value(const fmx::DataVect& parms, fmx::Data& result);  // interner Abruf typisierter Werte während eines Laufs
void workflow_release_session(fmx::ptrtype session);  // Entwürfe und Sitzungsablage freigeben
void workflow_shutdown();
void register_ai_module();        // AI.* (modules/ai/ai_module.cpp, spricht die AI Engine an)
void ai_on_idle();                // Werkzeugaufrufe und onDone-Rückrufe von KI-Aufträgen ausliefern
void ai_release_session(fmx::ptrtype session);  // Aufträge und Script-Freigaben einer Sitzung freigeben
void ai_shutdown();               // beendet die AI Engine
void register_pim_module();       // Calendar.*, Contacts.* (macOS: pim_mac.mm, EventKit/Contacts)
void register_scan_module();      // Scan.* (macOS: scan_mac.mm, ImageCaptureCore/ImageKit; Windows: scan_win.cpp, WIA 2.0)
void scan_shutdown();             // beendet die Scannersuche
void ui_shutdown();               // baut die Fenster des Plugins ab (vor dem Entladen beim Plugin-Austausch)
void ui_startup();                // nach dem Laden: verwaiste Fenster einer zuvor entladenen Version festhalten (macOS)

// Versionsnummer kommt aus plugin/VERSION (Build-Skript bzw. CMake setzen GFM_VERSION).
#ifndef GFM_VERSION
#error "GFM_VERSION fehlt – mit tools/build-mac.sh bzw. CMake bauen (Quelle: plugin/VERSION)"
#endif
inline constexpr const char* kVersion = GFM_VERSION;
// Bauzeitpunkt (UTC, ISO 8601) vom Build-Skript; ohne Angabe leer – reproduzierbare Builds
// (zig verbietet __DATE__/__TIME__).
#ifndef GFM_BUILD
#define GFM_BUILD ""
#endif
inline constexpr const char* kBuild = GFM_BUILD;

// Signatur des eigenen Bundles als JSON (macOS: Security.framework; sonst status "unknown").
std::string signature_info_json(const std::string& bundlePath);

}  // namespace gfm
