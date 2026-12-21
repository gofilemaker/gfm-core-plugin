// gFM Core – Einstellungen je Benutzer (settings.json), Sprache der Plugin-Fenster, Texte in 10 Sprachen
//
// Seit 0.15.0. Die Einstellungen ändern keine Rechenergebnisse: nur Sprache der Plugin-Fenster, Protokoll,
// Diagnose und die Verzögerung des Fortschrittsfensters. Gesetzt werden sie im Dialog unter FileMaker-
// Einstellungen > Plugins > „Konfigurieren …“ (macOS, Windows) oder mit Core.SetSetting (auch auf dem Server).
// Ohne FileMaker-SDK, damit die Unit-Tests es prüfen können.
#pragma once

#include <string>
#include <vector>

namespace gfm::settings {

struct Values {
    std::string language = "auto";   // auto oder eine Sprache aus languages()
    std::string logLevel = "debug";  // off, error, warn, info, debug (debug = alles, wie vor 0.15.0)
    int logMaxMB = 10;               // Protokoll wird ab dieser Größe nach gfm-core.1.log verschoben
    int progressDelayMs = 500;       // Standard für Progress.Start (delayMs)
};

// Ordner: macOS ~/Library/Application Support/gFM Core, Windows %LOCALAPPDATA%\gFM Core,
// Linux $XDG_CONFIG_HOME/gfm-core bzw. ~/.config/gfm-core. Ohne HOME gilt der Heimatordner aus der Benutzerdatenbank;
// ist der nicht nutzbar (FileMaker Server unter Linux: /home/fmserver fehlt) oder gibt es den Ersatzordner schon, der
// Ersatzordner neben dem Plugin (fallback_config_dir). Leer, wenn er sich nicht bestimmen lässt.
std::string config_dir();
// Protokollordner: macOS ~/Library/Logs/gFM Core, Windows %LOCALAPPDATA%\gFM Core\Logs, Linux ~/.local/state/gfm-core;
// mit Ersatzordner <Ersatzordner>/Logs (macOS) bzw. /logs (Linux)
std::string log_dir();
// Ersatzordner neben dem Plugin, den config_dir() ohne nutzbaren Heimatordner nimmt (Linux, macOS; Windows: leer)
std::string fallback_config_dir();
std::string settings_path();  // <config_dir>/settings.json

Values get();  // aktuelle Werte (beim ersten Aufruf aus settings.json gelesen)
// Setzt einen Wert und speichert. Namen: language, logLevel, logMaxMB, progressDelayMs, trace (ohne Groß-/
// Kleinschreibung). Wirft Error(InvalidParameter) bei unbekanntem Namen oder ungültigem Wert,
// Error(IoError), wenn settings.json nicht geschrieben werden kann.
void set(const std::string& name, const std::string& value);
std::string to_json(const Values& v);
Values from_json(const std::string& text);  // unbekannte Schlüssel und ungültige Werte → Vorgabe
void reload();                                // settings.json neu lesen (Tests)

// Diagnose (Ablaufverfolgung): nur bis zum Neustart von FileMaker, wird nicht gespeichert.
void set_trace(bool on);
bool trace();

// ---- Sprache ----
const std::vector<std::string>& languages();          // de en fr es it nl pt pl cs tr
bool is_language(const std::string& code);
std::string language_from_langid(unsigned langid);    // Windows-LANGID (FileMaker übergibt sie) → Code oder ""
void set_filemaker_langid(unsigned langid);           // aus kFMXT_GetString (parm2)
std::string filemaker_language();                     // "" solange unbekannt
std::string os_language();                            // bevorzugte Sprache des Betriebssystems oder ""
// Wahl ohne Seiteneffekte (für Tests): feste Einstellung; sonst FileMakers Sprache; ist FileMaker englisch und
// das System polnisch, tschechisch oder türkisch (FileMaker gibt es in diesen Sprachen nicht), die Systemsprache;
// ohne FileMaker-Sprache die Systemsprache; sonst Englisch.
std::string resolve_language(const std::string& setting, const std::string& fm, const std::string& os);
std::string ui_language();  // resolve_language mit den aktuellen Werten

// ---- Protokoll ----
int log_rank(const std::string& level);  // off 0, error 1, warn 2, info 3, debug 4; unbekannt -1
bool log_allows(const std::string& level, const std::string& setting);  // trace immer erlaubt

// ---- Engines (Windows/Linux packen sie nach <config>/engines/<Version> aus) ----
struct EngineFolder {
    std::string version;
    long long bytes = 0;
    bool current = false;
};
std::vector<EngineFolder> engine_folders(const std::string& currentVersion);
int delete_old_engine_folders(const std::string& currentVersion);  // Anzahl gelöschter Ordner

// ---- Freigegebene Programme für Process.* (<config>/process-allow.json, nur lesen) ----
std::string allowlist_path();
std::vector<std::string> allowed_programs();

}  // namespace gfm::settings

namespace gfm::i18n {
// Text in der Sprache (Rückfall Englisch, dann Deutsch, dann der Schlüssel selbst).
std::string text(const std::string& lang, const std::string& key);
std::string text(const std::string& key);  // in ui_language()
std::string language_name(const std::string& code);  // Eigenname: Deutsch, English, Français …
// https://gofilemaker.de[/<lang>]/plugins/gfm-core/<pfad> – Deutsch ohne Sprachkürzel
std::string site_url(const std::string& lang, const std::string& path);
// Alle Schlüssel, die die Tabelle kennt, und ob jeder in jeder Sprache übersetzt ist (Tests).
std::vector<std::string> keys();
bool complete(const std::string& lang, const std::string& key);
}  // namespace gfm::i18n
