// gFM Core – Einstellungen je Benutzer (settings.json) und Sprache der Plugin-Fenster (seit 0.15.0)
#include "core/settings.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

#include "util/util.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#elif defined(_WIN32)
#include "util/win.h"
#endif
#if !defined(_WIN32)
#include <dlfcn.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#endif

namespace gfm::settings {
namespace {

namespace fs = std::filesystem;

std::mutex g_mutex;
Values g_values;
bool g_loaded = false;
std::atomic<bool> g_trace{false};
std::atomic<unsigned> g_fmLangid{0};

std::string lower(std::string s) { return utf::to_lower_ascii(std::move(s)); }

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// Ganze Zahl ohne Rest; FileMaker liefert Zahlen auch als "500,0" oder "500.0".
bool parse_int(const std::string& text, long long& out) {
    std::string t = trim(text);
    if (const size_t p = t.find_first_of(".,"); p != std::string::npos) {
        if (t.find_first_not_of('0', p + 1) != std::string::npos) return false;
        t.resize(p);
    }
    if (t.empty() || t.size() > 12) return false;
    size_t i = 0;
    bool neg = false;
    if (t[0] == '-' || t[0] == '+') {
        neg = t[0] == '-';
        i = 1;
    }
    if (i == t.size()) return false;
    long long v = 0;
    for (; i < t.size(); ++i) {
        if (t[i] < '0' || t[i] > '9') return false;
        v = v * 10 + (t[i] - '0');
    }
    out = neg ? -v : v;
    return true;
}

bool valid_level(const std::string& l) { return l != "trace" && log_rank(l) >= 0; }

std::string read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void load_locked() {
    if (g_loaded) return;
    g_loaded = true;
    const std::string path = settings_path();
    if (path.empty()) return;
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(path), ec)) return;
    g_values = from_json(read_file(fs::u8path(path)));
}

void save_locked() {
    const std::string dir = config_dir();
    if (dir.empty()) throw Error(err::IoError, "Konfigurationsordner unbekannt");
    std::error_code ec;
    fs::create_directories(fs::u8path(dir), ec);
    const fs::path target = fs::u8path(settings_path());
    const fs::path tmp = fs::u8path(settings_path() + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << to_json(g_values) << '\n';
        if (!out) throw Error(err::IoError, "settings.json nicht beschreibbar", json::object({{"path", json::quote(target.u8string())}}));
    }
    fs::rename(tmp, target, ec);
    if (ec) {  // Windows ersetzt mit rename nicht in jedem Fall eine vorhandene Datei
        std::error_code ec2;
        fs::remove(target, ec2);
        fs::rename(tmp, target, ec);
    }
    if (ec) {
        fs::remove(tmp, ec);
        throw Error(err::IoError, "settings.json nicht beschreibbar", json::object({{"path", json::quote(target.u8string())}}));
    }
}

long long folder_bytes(const fs::path& dir) {
    long long n = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ec2;
        if (it->is_regular_file(ec2)) n += static_cast<long long>(it->file_size(ec2));
    }
    return n;
}

}  // namespace

#if !defined(_WIN32)
namespace {
// Heimatordner: $HOME, sonst der des Kontos aus der Benutzerdatenbank. FileMaker Server unter Linux startet seine
// Dienste über systemd ohne HOME (Umgebung nur LANG/LC_MESSAGES); ohne diesen Rückgriff gäbe es dort keinen
// Einstellungsordner, also weder settings.json noch ai-policy.json noch ausgepackte Engines.
std::string home_dir() {
    const char* home = std::getenv("HOME");
    if (home && *home) return home;
    long n = sysconf(_SC_GETPW_R_SIZE_MAX);
    std::vector<char> buf(n > 0 ? static_cast<size_t>(n) : 16384);
    struct passwd pw{};
    struct passwd* res = nullptr;
    if (getpwuid_r(getuid(), &pw, buf.data(), buf.size(), &res) == 0 && res && res->pw_dir && *res->pw_dir)
        return res->pw_dir;
    return std::string();
}

#if defined(__APPLE__)
constexpr const char* kFallbackName = "gFM Core";
constexpr const char* kFallbackLogs = "Logs";
#else
constexpr const char* kFallbackName = "gfm-core";
constexpr const char* kFallbackLogs = "logs";
#endif

// Ersatzordner neben dem Plugin, wenn es keinen nutzbaren Heimatordner gibt: Das Installationsprogramm von FileMaker
// Server unter Linux legt das Konto fmserver mit /home/fmserver an, aber nicht den Ordner. Linux:
// „<Ordner von gFM Core.fmx>/gfm-core“ (auf dem Server …/Database Server/Extensions/gfm-core), macOS:
// „<Ordner von gFM Core.fmplugin>/gFM Core“ – nie im signierten Paket.
std::string fallback_dir() {
    static const std::string dir = [] {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<const void*>(&fallback_dir), &info) || !info.dli_fname) return std::string();
        fs::path p = fs::u8path(info.dli_fname);
        std::error_code ec;
        const fs::path c = fs::weakly_canonical(p, ec);
        if (!ec) p = c;
        fs::path folder = p.parent_path();
#if defined(__APPLE__)
        // …/gFM Core.fmplugin/Contents/MacOS/gFM Core → Ordner, in dem das Paket liegt
        if (folder.filename() == "MacOS" && folder.parent_path().filename() == "Contents")
            folder = folder.parent_path().parent_path().parent_path();
#endif
        return folder.empty() ? std::string() : (folder / kFallbackName).u8string();
    }();
    return dir;
}

bool is_dir(const std::string& p) {
    std::error_code ec;
    return !p.empty() && fs::is_directory(fs::u8path(p), ec);
}

// Gibt den Einstellungsordner im Heimatordner zurück, wenn er nutzbar ist (vorhanden oder anlegbar), sonst leer.
std::string home_config(const std::string& home) {
    if (home.empty()) return std::string();
#if defined(__APPLE__)
    const std::string dir = (fs::u8path(home) / "Library" / "Application Support" / "gFM Core").u8string();
#else
    const std::string dir = (fs::u8path(home) / ".config" / "gfm-core").u8string();
#endif
    if (is_dir(dir)) return dir;
    return is_dir(home) && ::access(home.c_str(), W_OK) == 0 ? dir : std::string();
}

// Reihenfolge: ein schon vorhandener Ersatzordner bleibt (sonst wanderten Einstellungen, Richtlinien und Lizenzdaten,
// sobald jemand den Heimatordner nachträglich anlegt), dann der Heimatordner, dann der Ersatzordner.
std::string resolved_config(bool* fallback) {
    if (fallback) *fallback = false;
    const std::string fb = fallback_dir();
    if (is_dir(fb)) {
        if (fallback) *fallback = true;
        return fb;
    }
    const std::string home = home_dir();
    const std::string primary = home_config(home);
    if (!primary.empty()) return primary;
    if (!fb.empty()) {
        // Gleich anlegen, nur für das Konto des Dienstes (0700): Der Ordner von FileMaker Server ist für die Gruppe
        // fmsadmin beschreibbar, der Ersatzordner enthält aber Richtlinien und Lizenzdaten. Angelegt bleibt die Wahl stabil.
        ::mkdir(fb.c_str(), 0700);
        if (fallback) *fallback = true;
        return fb;
    }
#if defined(__APPLE__)
    return home.empty() ? std::string() : (fs::u8path(home) / "Library" / "Application Support" / "gFM Core").u8string();
#else
    return home.empty() ? std::string() : (fs::u8path(home) / ".config" / "gfm-core").u8string();
#endif
}
}  // namespace
#endif

std::string config_dir() {
#if defined(_WIN32)
    const wchar_t* base = _wgetenv(L"LOCALAPPDATA");
    return base && *base ? (fs::path(base) / L"gFM Core").u8string() : std::string();
#else
#if !defined(__APPLE__)
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return (fs::u8path(xdg) / "gfm-core").u8string();
#endif
    return resolved_config(nullptr);
#endif
}

std::string log_dir() {
#if defined(_WIN32)
    const wchar_t* base = _wgetenv(L"LOCALAPPDATA");
    return base && *base ? (fs::path(base) / L"gFM Core" / L"Logs").u8string() : std::string();
#else
#if !defined(__APPLE__)
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const bool explicitConfig = xdg && *xdg;
#else
    const bool explicitConfig = false;
#endif
    bool fallback = false;
    const std::string cfg = explicitConfig ? std::string() : resolved_config(&fallback);
    if (fallback) return (fs::u8path(cfg) / kFallbackLogs).u8string();
    const std::string home = home_dir();
    if (home.empty()) return std::string();
#if defined(__APPLE__)
    return (fs::u8path(home) / "Library" / "Logs" / "gFM Core").u8string();
#else
    return (fs::u8path(home) / ".local" / "state" / "gfm-core").u8string();
#endif
#endif
}

#if !defined(_WIN32)
std::string fallback_config_dir() { return fallback_dir(); }
#else
std::string fallback_config_dir() { return std::string(); }
#endif

std::string settings_path() {
    const std::string d = config_dir();
    return d.empty() ? std::string() : (fs::u8path(d) / "settings.json").u8string();
}

Values get() {
    std::lock_guard<std::mutex> lock(g_mutex);
    load_locked();
    return g_values;
}

void reload() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_loaded = false;
    g_values = Values{};
    load_locked();
}

void set(const std::string& nameIn, const std::string& valueIn) {
    const std::string name = lower(trim(nameIn));
    const std::string value = trim(valueIn);
    if (name == "trace") {
        const std::string v = lower(value);
        if (v == "1" || v == "true" || v == "on") set_trace(true);
        else if (v == "0" || v == "false" || v == "off") set_trace(false);
        else throw Error(err::InvalidParameter, "trace muss 1 oder 0 sein");
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    load_locked();
    Values v = g_values;
    long long n = 0;
    if (name == "language") {
        const std::string l = lower(value);
        if (l != "auto" && !is_language(l))
            throw Error(err::InvalidParameter, "language muss auto oder de, en, fr, es, it, nl, pt, pl, cs, tr sein");
        v.language = l;
    } else if (name == "loglevel") {
        const std::string l = lower(value);
        if (!valid_level(l)) throw Error(err::InvalidParameter, "logLevel muss off, error, warn, info oder debug sein");
        v.logLevel = l;
    } else if (name == "logmaxmb") {
        if (!parse_int(value, n) || n < 1 || n > 1000) throw Error(err::InvalidParameter, "logMaxMB muss zwischen 1 und 1000 liegen");
        v.logMaxMB = static_cast<int>(n);
    } else if (name == "progressdelayms") {
        if (!parse_int(value, n) || n < 0 || n > 60000)
            throw Error(err::InvalidParameter, "progressDelayMs muss zwischen 0 und 60000 liegen");
        v.progressDelayMs = static_cast<int>(n);
    } else {
        throw Error(err::InvalidParameter, "Unbekannte Einstellung: " + nameIn,
                    json::object({{"names", json::quote("language, logLevel, logMaxMB, progressDelayMs, trace")}}));
    }
    const Values old = g_values;
    g_values = v;
    try {
        save_locked();
    } catch (...) {
        g_values = old;
        throw;
    }
}

std::string to_json(const Values& v) {
    return json::object({{"language", json::quote(v.language)},
                         {"logLevel", json::quote(v.logLevel)},
                         {"logMaxMB", json::number(v.logMaxMB)},
                         {"progressDelayMs", json::number(v.progressDelayMs)}});
}

Values from_json(const std::string& text) {
    Values v;
    json::Value j;
    try {
        j = json::parse(text);
    } catch (...) {
        return v;
    }
    if (!j.is(json::Value::Type::Object)) return v;
    if (const json::Value* x = j.get("language"); x && x->is(json::Value::Type::String)) {
        const std::string l = lower(x->s);
        if (l == "auto" || is_language(l)) v.language = l;
    }
    if (const json::Value* x = j.get("logLevel"); x && x->is(json::Value::Type::String)) {
        const std::string l = lower(x->s);
        if (valid_level(l)) v.logLevel = l;
    }
    if (const json::Value* x = j.get("logMaxMB")) {
        const long long n = x->integer(-1);
        if (n >= 1 && n <= 1000) v.logMaxMB = static_cast<int>(n);
    }
    if (const json::Value* x = j.get("progressDelayMs")) {
        const long long n = x->integer(-1);
        if (n >= 0 && n <= 60000) v.progressDelayMs = static_cast<int>(n);
    }
    return v;
}

void set_trace(bool on) { g_trace.store(on); }
bool trace() { return g_trace.load(); }

// ---- Sprache --------------------------------------------------------------------------------
const std::vector<std::string>& languages() {
    static const std::vector<std::string> l = {"de", "en", "fr", "es", "it", "nl", "pt", "pl", "cs", "tr"};
    return l;
}

bool is_language(const std::string& code) {
    const auto& l = languages();
    return std::find(l.begin(), l.end(), code) != l.end();
}

std::string language_from_langid(unsigned langid) {
    switch (langid & 0x3FFu) {  // primäre Sprache (PRIMARYLANGID)
        case 0x07: return "de";
        case 0x09: return "en";
        case 0x0C: return "fr";
        case 0x0A: return "es";
        case 0x10: return "it";
        case 0x13: return "nl";
        case 0x16: return "pt";
        case 0x15: return "pl";
        case 0x05: return "cs";
        case 0x1F: return "tr";
        default: return {};
    }
}

void set_filemaker_langid(unsigned langid) {
    if (langid) g_fmLangid.store(langid);
}

#if defined(__APPLE__)
// macOS: FileMaker Pro 26 liefert bei kFMXT_GetString keine verwertbare LANGID. Das Plugin läuft im FileMaker-Prozess;
// dessen Oberflächensprache ist die bevorzugte Lokalisierung des Programmpakets (auch bei eigener Sprache je App).
static std::string app_bundle_language() {
    static const std::string lang = [] {
        std::string code;
        CFBundleRef app = CFBundleGetMainBundle();
        if (!app) return code;
        char id[128] = {0};
        CFStringRef bid = CFBundleGetIdentifier(app);
        if (!bid || !CFStringGetCString(bid, id, sizeof id, kCFStringEncodingUTF8) ||
            std::string(id).rfind("com.filemaker.", 0) != 0)
            return code;  // nur im FileMaker-Prozess, nicht in Tests
        if (CFArrayRef locs = CFBundleCopyBundleLocalizations(app)) {
            if (CFArrayRef pref = CFBundleCopyPreferredLocalizationsFromArray(locs)) {
                if (CFArrayGetCount(pref) > 0) {
                    auto s = static_cast<CFStringRef>(CFArrayGetValueAtIndex(pref, 0));
                    char buf[64] = {0};
                    if (s && CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) code = buf;
                }
                CFRelease(pref);
            }
            CFRelease(locs);
        }
        static const std::pair<const char*, const char*> names[] = {
            {"German", "de"}, {"English", "en"}, {"French", "fr"}, {"Spanish", "es"}, {"Italian", "it"},
            {"Dutch", "nl"}, {"Portuguese", "pt"}, {"Polish", "pl"}, {"Czech", "cs"}, {"Turkish", "tr"}};
        for (const auto& n : names)
            if (code == n.first) return std::string(n.second);
        code = lower(code.substr(0, 2));
        return is_language(code) ? code : std::string();
    }();
    return lang;
}
#endif

std::string filemaker_language() {
    std::string l = language_from_langid(g_fmLangid.load());
#if defined(__APPLE__)
    if (l.empty()) l = app_bundle_language();
#endif
    return l;
}

std::string os_language() {
    static const std::string lang = [] {
        std::string code;
#if defined(__APPLE__)
        if (CFArrayRef list = CFLocaleCopyPreferredLanguages()) {
            if (CFArrayGetCount(list) > 0) {
                auto s = static_cast<CFStringRef>(CFArrayGetValueAtIndex(list, 0));
                char buf[64] = {0};
                if (s && CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) code = buf;
            }
            CFRelease(list);
        }
#elif defined(_WIN32)
        return language_from_langid(GetUserDefaultUILanguage());
#else
        for (const char* var : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
            const char* v = std::getenv(var);
            if (v && *v && std::string(v) != "C" && std::string(v) != "POSIX") {
                code = v;
                break;
            }
        }
#endif
        code = lower(code.substr(0, 2));
        return is_language(code) ? code : std::string();
    }();
    return lang;
}

std::string resolve_language(const std::string& setting, const std::string& fm, const std::string& os) {
    if (is_language(setting)) return setting;
    if (is_language(fm)) {
        if (fm == "en" && (os == "pl" || os == "cs" || os == "tr")) return os;
        return fm;
    }
    if (is_language(os)) return os;
    return "en";
}

std::string ui_language() { return resolve_language(get().language, filemaker_language(), os_language()); }

// ---- Protokoll ------------------------------------------------------------------------------
int log_rank(const std::string& level) {
    if (level == "off") return 0;
    if (level == "error") return 1;
    if (level == "warn") return 2;
    if (level == "info") return 3;
    if (level == "debug") return 4;
    return -1;
}

bool log_allows(const std::string& level, const std::string& setting) {
    if (level == "trace") return true;
    int r = log_rank(level);
    if (r < 0) r = 3;
    int s = log_rank(setting);
    if (s < 0) s = 4;
    return r > 0 && r <= s;
}

// ---- Engines --------------------------------------------------------------------------------
std::vector<EngineFolder> engine_folders(const std::string& currentVersion) {
    std::vector<EngineFolder> out;
    const std::string cfg = config_dir();
    if (cfg.empty()) return out;
    const fs::path root = fs::u8path(cfg) / "engines";
    std::error_code ec;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ec2;
        if (!it->is_directory(ec2)) continue;
        EngineFolder f;
        f.version = it->path().filename().u8string();
        f.bytes = folder_bytes(it->path());
        f.current = f.version == currentVersion;
        out.push_back(f);
    }
    std::sort(out.begin(), out.end(), [](const EngineFolder& a, const EngineFolder& b) { return a.version < b.version; });
    return out;
}

int delete_old_engine_folders(const std::string& currentVersion) {
    int n = 0;
    const std::string cfg = config_dir();
    if (cfg.empty()) return 0;
    for (const EngineFolder& f : engine_folders(currentVersion)) {
        if (f.current || f.version.empty() || f.version == "." || f.version == "..") continue;
        std::error_code ec;
        fs::remove_all(fs::u8path(cfg) / "engines" / fs::u8path(f.version), ec);
        if (!ec) ++n;
    }
    return n;
}

// ---- Freigegebene Programme -----------------------------------------------------------------
std::string allowlist_path() {
    const std::string d = config_dir();
    return d.empty() ? std::string() : (fs::u8path(d) / "process-allow.json").u8string();
}

std::vector<std::string> allowed_programs() {
    std::vector<std::string> out;
    const std::string p = allowlist_path();
    if (p.empty()) return out;
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(p), ec)) return out;
    json::Value v;
    try {
        v = json::parse(read_file(fs::u8path(p)));
    } catch (...) {
        return out;
    }
    if (const json::Value* list = v.get("programs"); list && list->is(json::Value::Type::Array))
        for (const auto& item : list->items)
            if (const json::Value* path = item.get("path"); path && path->is(json::Value::Type::String)) out.push_back(path->s);
    return out;
}

}  // namespace gfm::settings
