// gFM Core – Modul Core: Version, Info, Funktionsliste, Fehler, Protokoll
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "core/fmx.h"
#include "core/settings.h"

namespace gfm {
namespace {

const char* platform_name() {
#if defined(__APPLE__)
    return "macOS";
#elif defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#else
    return "unknown";
#endif
}

const char* arch_name() {
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#else
    return "unknown";
#endif
}

void core_version(Context& ctx) { set_text(ctx.result, kVersion); }

// Funktionsgruppen (Teil vor dem Punkt) in der Reihenfolge der Registrierung.
std::vector<std::string> module_names() {
    std::vector<std::string> out;
    for (const FunctionInfo* f : all_functions()) {
        const std::string m = f->name.substr(0, f->name.find('.'));
        if (std::find(out.begin(), out.end(), m) == out.end()) out.push_back(m);
    }
    return out;
}

// Engines im Bundle: vorhanden ja/nein und Größe (ohne sie zu starten).
std::string engines_json(const std::string& dir) {
    namespace fs = std::filesystem;
    std::vector<std::string> items;
#if defined(GFM_NO_LICENSE)
    for (const char* name : {"gfm-mail-engine", "gfm-sql-engine"}) {
#else
    for (const char* name : {"gfm-mail-engine", "gfm-sql-engine", "gfm-license-engine"}) {
#endif
#if defined(_WIN32)
        const fs::path p = fs::u8path(dir) / (std::string(name) + ".exe");
#else
        const fs::path p = fs::u8path(dir) / name;
#endif
        std::error_code ec;
        const bool present = !dir.empty() && fs::is_regular_file(p, ec);
        std::vector<std::pair<std::string, std::string>> m = {{"name", json::quote(name)},
                                                              {"present", json::boolean(present)}};
        if (present) m.emplace_back("size", json::number(static_cast<long long>(fs::file_size(p, ec))));
        items.push_back(json::object(m));
    }
    return json::array(items);
}

void core_info(Context& ctx) { set_text(ctx.result, core_info_json()); }

}  // namespace

std::string core_info_json() {
    std::vector<std::string> modules;
    for (const std::string& m : module_names()) modules.push_back(json::quote(m));
    const Runtime& rt = runtime();
    const std::string bundle = plugin_bundle_dir();
    return json::object({{"name", json::quote("gFM Core")},
                           {"version", json::quote(kVersion)},
                           {"build", json::quote(kBuild)},
                           {"platform", json::quote(platform_name())},
                           {"arch", json::quote(arch_name())},
                           {"extnVersion", json::number(rt.extnVersion)},
                           {"application", json::number(rt.application)},
                           {"appVersion", json::quote(rt.appVersion)},
                           {"functions", json::number(static_cast<long long>(all_functions().size()))},
                           {"modules", json::array(modules)},
                           {"bundle", json::quote(bundle)},
                           {"engines", engines_json(plugin_engine_dir())},
                           {"signature", signature_info_json(bundle)}});
}

namespace {

void core_functions(Context& ctx) {
    std::vector<std::string> items;
    for (const FunctionInfo* f : all_functions()) {
        items.push_back(json::object({{"name", json::quote(f->name)},
                                      {"signature", json::quote(f->signature)},
                                      {"description", json::quote(f->description)},
                                      {"minArgs", json::number(f->minArgs)},
                                      {"maxArgs", json::number(f->maxArgs)},
                                      {"platforms", json::quote(f->platforms)},
                                      {"server", json::boolean(f->server)}}));
    }
    set_text(ctx.result, json::array(items));
}

void core_has(Context& ctx) {
    set_number(ctx.result, find_function(ctx.args.required(0, "funktion")) ? 1 : 0);
}

void core_last_error(Context& ctx) { set_text(ctx.result, last_error(ctx.env.SessionID())); }

// ---- Protokoll --------------------------------------------------------------------------
std::mutex g_logMutex;

std::filesystem::path log_dir() {
    const std::string d = settings::log_dir();
    return d.empty() ? std::filesystem::path() : std::filesystem::u8path(d);
}

std::string utc_timestamp() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

void core_log(Context& ctx) {
    const std::string level = utf::to_lower_ascii(ctx.args.text(0, "info"));
    if (level != "debug" && level != "info" && level != "warn" && level != "error")
        throw Error(err::InvalidParameter, "Stufe muss debug, info, warn oder error sein");
    if (!write_log(level, ctx.args.text(1))) throw Error(err::IoError, "Protokolldatei nicht beschreibbar");
    set_text(ctx.result, "");
}

// GFM ( "Core.Settings" ) → {"language":"auto","logLevel":"debug","logMaxMB":10,"progressDelayMs":500,"trace":false,
//                            "uiLanguage":"de","file":"…/settings.json","logFolder":"…","configFolder":"…"}
void core_settings(Context& ctx) {
    const settings::Values v = settings::get();
    set_text(ctx.result, json::object({{"language", json::quote(v.language)},
                                       {"logLevel", json::quote(v.logLevel)},
                                       {"logMaxMB", json::number(v.logMaxMB)},
                                       {"progressDelayMs", json::number(v.progressDelayMs)},
                                       {"trace", json::boolean(settings::trace() || trace_enabled())},
                                       {"uiLanguage", json::quote(settings::ui_language())},
                                       {"filemakerLanguage", json::quote(settings::filemaker_language())},
                                       {"systemLanguage", json::quote(settings::os_language())},
                                       {"file", json::quote(settings::settings_path())},
                                       {"logFolder", json::quote(settings::log_dir())},
                                       {"configFolder", json::quote(settings::config_dir())}}));
}

// GFM ( "Core.SetSetting" ; name ; wert ) → "" (Fehler bei unbekanntem Namen oder ungültigem Wert)
void core_set_setting(Context& ctx) {
    const std::string name = ctx.args.required(0, "name");
    const std::string value = ctx.args.text(1);
    settings::set(name, value);
    write_log("info", "Einstellung " + name + " = " + value);
    set_text(ctx.result, "");
}

}  // namespace

bool write_log(const std::string& level, std::string text) noexcept {
    try {
        const settings::Values v = settings::get();
        if (!settings::log_allows(level, v.logLevel)) return true;  // Stufe ausgeblendet (seit 0.15.0)
        for (auto& c : text)
            if (c == '\r' || c == '\n') c = ' ';
        namespace fs = std::filesystem;
        const fs::path dir = log_dir();
        if (dir.empty()) return false;
        std::lock_guard<std::mutex> lock(g_logMutex);
        std::error_code ec;
        fs::create_directories(dir, ec);
        // Größengrenze (seit 0.15.0): die volle Datei wird zu gfm-core.1.log (eine ältere fällt weg).
        const fs::path file = dir / "gfm-core.log";
        const auto size = fs::file_size(file, ec);
        if (!ec && size >= static_cast<std::uintmax_t>(v.logMaxMB) * 1024u * 1024u) {
            const fs::path old = dir / "gfm-core.1.log";
            fs::remove(old, ec);
            fs::rename(file, old, ec);
        }
        std::ofstream out(file, std::ios::app | std::ios::binary);
        if (!out) return false;
        out << utc_timestamp() << ' ' << level << ' ' << text << '\n';
        return static_cast<bool>(out);
    } catch (...) {
        return false;
    }
}

void register_core_module() {
    const std::string all = "mac,win,linux";
    register_function({"Core.Version", "Core.Version", "Versionsnummer von gFM Core", 0, 0, all, true, core_version});
    register_function({"Core.Info", "Core.Info", "Version, Plattform, Architektur, SDK, Module, Engines und Signatur als JSON", 0, 0, all, true, core_info});
    register_function({"Core.Functions", "Core.Functions", "Alle Funktionen mit Signatur als JSON-Array", 0, 0, all, true, core_functions});
    register_function({"Core.Has", "Core.Has ( funktion )", "1, wenn die Funktion vorhanden ist", 1, 1, all, true, core_has});
    register_function({"Core.LastError", "Core.LastError", "Letzter Fehler dieser Sitzung als JSON oder leer", 0, 0, all, true, core_last_error});
    register_function({"Core.Log", "Core.Log ( stufe ; text )", "Schreibt eine Zeile ins gFM-Core-Protokoll", 2, 2, all, true, core_log});
    register_function({"Core.Settings", "Core.Settings", "Einstellungen dieses Benutzers (Sprache, Protokoll, Diagnose, Fortschritt) als JSON",
                       0, 0, all, true, core_settings});
    register_function({"Core.SetSetting", "Core.SetSetting ( name ; wert )",
                       "Einstellung setzen: language, logLevel, logMaxMB, progressDelayMs, trace", 2, 2, all, true, core_set_setting});
}

}  // namespace gfm
