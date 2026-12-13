// gFM Core – Modul Process: Hilfsprogramme starten und über Pipes ansprechen; Script-Rückrufe
//
// Ersetzt MBS Shell.* und ist die Grundlage der Mail Engine
// (Block 8). Schutz: Ein Programm startet nur, wenn
//   1. optionen.sha256 angegeben ist und zum Programm passt, oder
//   2. es im Bundle von gFM Core liegt (mitgelieferte Engines), oder
//   3. es in der Allowlist process-allow.json im Einstellungsordner von gFM Core steht
//      (Pfad, optional mit sha256, das dann ebenfalls passen muss).
// Gestartet wird ohne Shell, mit Argumentliste und eigener Prozessgruppe.
//
// Rückrufe (Process.OnData, Core.ScheduleScript) laufen über den Idle-Aufruf von FileMaker:
// Das Script startet erst, wenn FileMaker kein Script ausführt, und je Idle-Aufruf höchstens eins.
#include "core/fmx.h"
#include "process/process.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace gfm {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// ---- Register der Prozesse -------------------------------------------------------------
struct Entry {
    std::shared_ptr<proc::Process> p;
    fmx::ptrtype session = 0;
    // Rückruf bei neuen Daten/Prozessende
    std::string cbFile, cbScript, cbParameter;
    bool cbHasParameter = false;
    uint64_t cbGeneration = 0;
    Clock::time_point cbLast{};
};

struct Scheduled {
    long long id;
    std::string file, script, parameter;
    Clock::time_point due;
    fmx::ptrtype session;
};

std::mutex g_mutex;
std::map<long long, Entry> g_procs;
std::map<long long, Scheduled> g_scheduled;
long long g_nextHandle = 1;
long long g_nextSchedule = 1;

constexpr int kMaxWaitMs = 600000;          // Process.Wait / Process.Run: höchstens 10 Minuten
constexpr int kCallbackMinIntervalMs = 100;  // OnData: höchstens 10 Aufrufe je Sekunde

std::shared_ptr<proc::Process> get(Context& ctx, fmx::uint32 i) {
    const long long h = ctx.args.integer(i, 0);
    std::lock_guard<std::mutex> l(g_mutex);
    auto it = g_procs.find(h);
    if (it == g_procs.end())
        throw Error(err::ProcessUnknownHandle, "Prozessnummer unbekannt oder freigegeben",
                    json::object({{"handle", json::number(h)}}));
    return it->second.p;
}

// ---- Pfade --------------------------------------------------------------------------------
fs::path config_dir() {
#if defined(__APPLE__)
    const char* home = std::getenv("HOME");
    return home ? fs::u8path(home) / "Library" / "Application Support" / "gFM Core" : fs::path();
#elif defined(_WIN32)
    const wchar_t* base = _wgetenv(L"LOCALAPPDATA");
    return base ? fs::path(base) / L"gFM Core" : fs::path();
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return fs::u8path(xdg) / "gfm-core";
    const char* home = std::getenv("HOME");
    return home ? fs::u8path(home) / ".config" / "gfm-core" : fs::path();
#endif
}

// Ordner des Plugins: macOS ".../gFM Core.fmplugin", sonst der Ordner der Bibliothek
// (im SDK-Universalbundle ".../Contents/Resources/Windows" bzw. "…/Linux", sonst Extensions).
fs::path bundle_dir() {
#if defined(_WIN32)
    HMODULE m = nullptr;
    if (::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR>(&bundle_dir), &m)) {
        std::wstring buf(32768, L'\0');
        const DWORD n = ::GetModuleFileNameW(m, buf.data(), static_cast<DWORD>(buf.size()));
        if (n > 0 && n < buf.size()) {
            buf.resize(n);
            return fs::path(buf).parent_path();
        }
    }
#else
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&bundle_dir), &info) && info.dli_fname) {
        fs::path p = fs::u8path(info.dli_fname);
        std::error_code ec;
        fs::path c = fs::weakly_canonical(p, ec);
        if (!ec) p = c;
#if defined(__APPLE__)
        // .../gFM Core.fmplugin/Contents/MacOS/gFM Core
        if (p.parent_path().filename() == "MacOS" && p.parent_path().parent_path().filename() == "Contents")
            return p.parent_path().parent_path().parent_path();
#endif
        return p.parent_path();
    }
#endif
    return {};
}

#if !defined(__APPLE__) && defined(GFM_EMBED_ENGINES)
fs::path unpacked_engine_dir();
#endif

// Ordner der Engines. macOS: ".../Contents/Helpers" im Bundle. Windows/Linux: Install Plug-In File
// installiert dort nur eine Datei (.fmx64 bzw. .fmx), deshalb stecken die Engines in der Plugin-Datei
// und werden beim ersten Gebrauch ausgepackt (unpacked_engine_dir). Ohne eingebettete Engines
// (Entwicklungsbuild): "gFM Core Engines" neben der Bibliothek.
// Nur dieser Ordner gilt für Process.Start als Bundle – nicht der ganze Extensions-Ordner.
fs::path engine_dir() {
#if defined(__APPLE__)
    const fs::path b = bundle_dir();
    return b.empty() ? fs::path() : b / "Contents" / "Helpers";
#elif defined(GFM_EMBED_ENGINES)
    return unpacked_engine_dir();
#else
    const fs::path b = bundle_dir();
    return b.empty() ? fs::path() : b / "gFM Core Engines";
#endif
}

fs::path trusted_dir() {
#if defined(__APPLE__)
    return bundle_dir();
#else
    return engine_dir();
#endif
}

bool inside(const fs::path& dir, const fs::path& file) {
    if (dir.empty()) return false;
    const std::string d = dir.generic_u8string() + "/";
    const std::string f = file.generic_u8string();
    return f.size() > d.size() && f.compare(0, d.size(), d) == 0;
}

std::string file_sha256(const std::string& path) {
    struct Cached { long long size; long long mtime; std::string hash; };
    static std::mutex m;
    static std::map<std::string, Cached> cache;
    long long size = -1, mtime = -1;
#if !defined(_WIN32)
    struct stat st{};
    if (::stat(path.c_str(), &st) == 0) {
        size = static_cast<long long>(st.st_size);
#if defined(__APPLE__)
        mtime = static_cast<long long>(st.st_mtimespec.tv_sec) * 1000000000LL + st.st_mtimespec.tv_nsec;
#else
        mtime = static_cast<long long>(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec;
#endif
    }
#else
    {
        std::error_code ec;
        const fs::path fp = fs::u8path(path);
        const auto sz = fs::file_size(fp, ec);
        if (!ec) {
            const auto t = fs::last_write_time(fp, ec);
            if (!ec) {
                size = static_cast<long long>(sz);
                mtime = static_cast<long long>(t.time_since_epoch().count());
            }
        }
    }
#endif
    {
        std::lock_guard<std::mutex> l(m);
        auto it = cache.find(path);
        if (it != cache.end() && it->second.size == size && it->second.mtime == mtime && size >= 0)
            return it->second.hash;
    }
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) throw Error(err::AccessDenied, "Programm nicht lesbar", json::object({{"program", json::quote(path)}}));
    Sha256 h;
    std::vector<char> buf(1 << 20);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        if (n > 0) h.update(buf.data(), static_cast<size_t>(n));
    }
    const std::string hash = h.hex_digest();
    std::lock_guard<std::mutex> l(m);
    cache[path] = {size, mtime, hash};
    return hash;
}

#if !defined(__APPLE__) && defined(GFM_EMBED_ENGINES)
}  // namespace
// Von tools/build-cross.sh erzeugt (engines_embedded.cpp): die Engine-Dateien als Bytes in der Bibliothek.
struct EmbeddedEngine {
    const char* name;
    const unsigned char* begin;
    const unsigned char* end;
};
extern const EmbeddedEngine kEmbeddedEngines[];
extern const size_t kEmbeddedEngineCount;
namespace {

// Packt die eingebetteten Engines nach <config>/engines/<version>/ aus (proc::unpack_files prüft
// vorhandene Dateien über SHA-256 und ersetzt abweichende). Leer, wenn das nicht gelingt
// (Core.Info meldet die Engines dann als fehlend, der Grund steht im Protokoll).
fs::path unpacked_engine_dir() {
    const fs::path cfg = config_dir();
    if (cfg.empty() || kEmbeddedEngineCount == 0) return {};
    const fs::path dir = cfg / "engines" / kVersion;
#if defined(_WIN32)
    const std::string exe = ".exe";
#else
    const std::string exe;
#endif
    std::vector<proc::EmbeddedFile> files;
    for (size_t i = 0; i < kEmbeddedEngineCount; ++i)
        files.push_back({kEmbeddedEngines[i].name + exe, kEmbeddedEngines[i].begin, kEmbeddedEngines[i].end});
    try {
        if (const size_t n = proc::unpack_files(dir.u8string(), files))
            write_log("info", "Engines ausgepackt: " + std::to_string(n) + " nach " + dir.u8string());
    } catch (const Error& e) {
        write_log("warn", std::string("Engines nicht auspackbar: ") + e.what());
        return {};
    }
    return dir;
}
#endif

// Prüft die Startberechtigung; gibt die Quelle zurück ("sha256", "bundle", "allowlist").
std::string check_allowed(const std::string& program, const std::string& sha256) {
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(fs::u8path(program), ec);
    if (ec) canon = fs::u8path(program);
    if (!sha256.empty()) {
        const std::string want = utf::to_lower_ascii(sha256);
        const std::string have = file_sha256(canon.u8string());
        if (want != have)
            throw Error(err::ProcessHashMismatch, "SHA-256 des Programms stimmt nicht",
                        json::object({{"program", json::quote(program)}, {"expected", json::quote(want)},
                                      {"actual", json::quote(have)}}));
        return "sha256";
    }
    if (inside(trusted_dir(), canon)) return "bundle";
    const fs::path allowFile = config_dir() / "process-allow.json";
    if (fs::is_regular_file(allowFile, ec)) {
        std::ifstream in(allowFile, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        json::Value v;
        try {
            v = json::parse(ss.str());
        } catch (const Error& e) {
            write_log("warn", "process-allow.json ungültig: " + std::string(e.what()));
        }
        if (const json::Value* list = v.get("programs"); list && list->is(json::Value::Type::Array)) {
            for (const auto& item : list->items) {
                const json::Value* p = item.get("path");
                if (!p || !p->is(json::Value::Type::String)) continue;
                std::error_code ec2;
                fs::path ap = fs::weakly_canonical(fs::u8path(p->s), ec2);
                if (ec2) ap = fs::u8path(p->s);
                if (ap != canon) continue;
                if (const json::Value* h = item.get("sha256"); h && h->is(json::Value::Type::String) && !h->s.empty()) {
                    const std::string have = file_sha256(canon.u8string());
                    if (utf::to_lower_ascii(h->s) != have)
                        throw Error(err::ProcessHashMismatch, "SHA-256 des Programms stimmt nicht mit der Allowlist überein",
                                    json::object({{"program", json::quote(program)}, {"actual", json::quote(have)}}));
                }
                return "allowlist";
            }
        }
    }
    throw Error(err::ProcessNotAllowed, "Programm ist nicht freigegeben",
                json::object({{"program", json::quote(program)},
                              {"hint", json::quote("optionen.sha256 angeben oder das Programm in process-allow.json eintragen")},
                              {"allowlist", json::quote(allowFile.u8string())}}));
}

// ---- Parameter ------------------------------------------------------------------------------
proc::StartOptions parse_start(Context& ctx, std::string& sha256) {
    proc::StartOptions o;
    o.program = native_path(ctx, ctx.args.required(0, "programm"));
    const std::string argsJson = ctx.args.text(1);
    if (!argsJson.empty()) {
        const json::Value a = json::parse(argsJson);
        if (!a.is(json::Value::Type::Array))
            throw Error(err::InvalidParameter, "argumente muss ein JSON-Array sein");
        for (const auto& item : a.items) {
            if (item.is(json::Value::Type::String) || item.is(json::Value::Type::Number)) o.args.push_back(item.s);
            else if (item.is(json::Value::Type::Bool)) o.args.push_back(item.b ? "true" : "false");
            else throw Error(err::InvalidParameter, "argumente darf nur Texte und Zahlen enthalten");
        }
    }
    const std::string optJson = ctx.args.text(2);
    if (!optJson.empty()) {
        const json::Value v = json::parse(optJson);
        if (!v.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
        for (const auto& [k, x] : v.members) {
            if (k == "cwd") o.cwd = x.text().empty() ? "" : native_path(ctx, x.text());
            else if (k == "sha256") sha256 = x.text();
            else if (k == "clearEnv") o.clearEnv = x.integer(0) != 0;
            else if (k == "env") {
                if (!x.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "optionen.env muss ein Objekt sein");
                for (const auto& [ek, ev] : x.members) o.env.emplace_back(ek, ev.text());
            } else {
                throw Error(err::InvalidParameter, "Unbekannte Option: " + k,
                            json::object({{"supported", json::quote("cwd, env, clearEnv, sha256")}}));
            }
        }
    }
    return o;
}

// Kodierung für Process.Write/Read/ReadError: utf8 (Vorgabe), base64 oder hex (wie MBS Shell.*Text "Hex")
enum class Encoding { Utf8, Base64, Hex };
Encoding encoding(Context& ctx, fmx::uint32 i) {
    const std::string e = utf::to_lower_ascii(ctx.args.text(i, "utf8"));
    if (e == "utf8" || e == "utf-8" || e.empty()) return Encoding::Utf8;
    if (e == "base64") return Encoding::Base64;
    if (e == "hex") return Encoding::Hex;
    throw Error(err::InvalidParameter, "Kodierung muss utf8, base64 oder hex sein", json::object({{"encoding", json::quote(e)}}));
}

std::string to_hex(const std::string& bytes) {
    static const char* d = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char c : bytes) {
        out += d[c >> 4];
        out += d[c & 15];
    }
    return out;
}

std::string from_hex(const std::string& text) {
    std::string out;
    int hi = -1;
    for (char c : text) {
        int v;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else throw Error(err::InvalidParameter, "Kein gültiger Hex-Text");
        if (hi < 0) hi = v;
        else out += static_cast<char>(hi * 16 + v), hi = -1;
    }
    if (hi >= 0) throw Error(err::InvalidParameter, "Hex-Text hat eine ungerade Länge");
    return out;
}

std::string decode_input(const std::string& text, Encoding e) {
    if (e == Encoding::Base64) return base64_decode(text);
    if (e == Encoding::Hex) return from_hex(text);
    return text;
}

std::string encode_output(const std::string& bytes, Encoding e) {
    if (e == Encoding::Base64) return base64_encode(bytes);
    if (e == Encoding::Hex) return to_hex(bytes);
    return bytes;
}

size_t max_bytes(Context& ctx, fmx::uint32 i) {
    const long long n = ctx.args.integer(i, 0);
    if (n < 0) throw Error(err::InvalidParameter, "maxBytes darf nicht negativ sein");
    return static_cast<size_t>(n);
}

std::string status_json(long long handle, const proc::Process& p) {
    const int code = p.exit_code();
    return json::object({{"handle", json::number(handle)},
                         {"pid", json::number(p.pid())},
                         {"program", json::quote(p.program())},
                         {"running", json::boolean(p.running())},
                         {"exitCode", code < 0 ? "null" : json::number(code)},
                         {"available", json::number(static_cast<long long>(p.available()))},
                         {"availableError", json::number(static_cast<long long>(p.available_error()))},
                         {"written", json::number(static_cast<long long>(p.bytes_written()))}});
}

// ---- Funktionen -----------------------------------------------------------------------------
void process_start(Context& ctx) {
    std::string sha;
    proc::StartOptions o = parse_start(ctx, sha);
    const std::string via = check_allowed(o.program, sha);
    auto p = proc::Process::start(o);
    long long h;
    {
        std::lock_guard<std::mutex> l(g_mutex);
        h = g_nextHandle++;
        Entry e;
        e.p = p;
        e.session = ctx.env.SessionID();
        g_procs.emplace(h, std::move(e));
    }
    write_log("info", "Process.Start " + std::to_string(h) + " pid=" + std::to_string(p->pid()) + " via=" + via + " " +
                          o.program);
    set_number(ctx.result, h);
}

void process_write(Context& ctx) {
    auto p = get(ctx, 0);
    const std::string bytes = decode_input(ctx.args.text(1), encoding(ctx, 2));
    set_number(ctx.result, static_cast<long long>(p->write(bytes)));
}

void process_write_line(Context& ctx) {
    auto p = get(ctx, 0);
    set_number(ctx.result, static_cast<long long>(p->write(ctx.args.text(1) + "\n")));
}

void process_read(Context& ctx) {
    auto p = get(ctx, 0);
    const size_t max = max_bytes(ctx, 1);
    const Encoding e = encoding(ctx, 2);
    const std::string bytes = p->read(max, e == Encoding::Utf8);
    set_text(ctx.result, encode_output(bytes, e));
}

void process_read_error(Context& ctx) {
    auto p = get(ctx, 0);
    const size_t max = max_bytes(ctx, 1);
    const Encoding e = encoding(ctx, 2);
    const std::string bytes = p->read_error(max, e == Encoding::Utf8);
    set_text(ctx.result, encode_output(bytes, e));
}

void process_read_line(Context& ctx) {
    auto p = get(ctx, 0);
    std::string line;
    p->read_line(line);
    set_text(ctx.result, line);
}

void process_available(Context& ctx) {
    set_number(ctx.result, static_cast<long long>(get(ctx, 0)->available()));
}

void process_is_running(Context& ctx) { set_number(ctx.result, get(ctx, 0)->running() ? 1 : 0); }

void process_wait(Context& ctx) {
    auto p = get(ctx, 0);
    long long ms = ctx.args.integer(1, 0);
    if (ms < 0 || ms > kMaxWaitMs) ms = kMaxWaitMs;
    set_number(ctx.result, p->wait(static_cast<int>(ms)) ? 1 : 0);
}

void process_exit_code(Context& ctx) {
    const int c = get(ctx, 0)->exit_code();
    if (c < 0) set_text(ctx.result, "");
    else set_number(ctx.result, c);
}

void process_close_input(Context& ctx) {
    get(ctx, 0)->close_input();
    set_text(ctx.result, "");
}

void process_terminate(Context& ctx) {
    auto p = get(ctx, 0);
    p->terminate(ctx.args.integer(1, 0) != 0, 2000);
    const int c = p->exit_code();
    if (c < 0) set_text(ctx.result, "");
    else set_number(ctx.result, c);
}

void process_release(Context& ctx) {
    const long long h = ctx.args.integer(0, 0);
    std::shared_ptr<proc::Process> p;
    {
        std::lock_guard<std::mutex> l(g_mutex);
        auto it = g_procs.find(h);
        if (it == g_procs.end())
            throw Error(err::ProcessUnknownHandle, "Prozessnummer unbekannt oder freigegeben",
                        json::object({{"handle", json::number(h)}}));
        p = std::move(it->second.p);
        g_procs.erase(it);
    }
    p.reset();  // beendet den Prozess, falls er noch läuft
    set_text(ctx.result, "");
}

void process_status(Context& ctx) {
    const long long h = ctx.args.integer(0, 0);
    set_text(ctx.result, status_json(h, *get(ctx, 0)));
}

void process_list(Context& ctx) {
    std::vector<std::string> items;
    std::lock_guard<std::mutex> l(g_mutex);
    for (const auto& [h, e] : g_procs) items.push_back(status_json(h, *e.p));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Process.Run" ; programm ; argumente { ; optionen ; eingabe ; timeoutMs } )
// → {"exitCode":n,"stdout":"…","stderr":"…","timedOut":false}
void process_run(Context& ctx) {
    std::string sha;
    proc::StartOptions o = parse_start(ctx, sha);
    check_allowed(o.program, sha);
    const std::string input = ctx.args.text(3);
    long long timeout = ctx.args.integer(4, 30000);
    if (timeout <= 0 || timeout > kMaxWaitMs) timeout = kMaxWaitMs;
    auto p = proc::Process::start(o);
    if (!input.empty()) p->write(input);
    p->close_input();
    const bool ended = p->wait(static_cast<int>(timeout));
    if (!ended) p->terminate(false, 1000);
    // Nach dem Ende folgt EOF sofort, außer ein Enkelprozess hält die Pipes offen.
    p->wait_eof(1000);
    const std::string out = p->read(0, false);
    const std::string err = p->read_error(0, false);
    const int code = p->exit_code();
    set_text(ctx.result, json::object({{"exitCode", code < 0 ? "null" : json::number(code)},
                                       {"stdout", json::quote(utf::utf16_to_utf8(utf::utf8_to_utf16(out)))},
                                       {"stderr", json::quote(utf::utf16_to_utf8(utf::utf8_to_utf16(err)))},
                                       {"timedOut", json::boolean(!ended)}}));
}

// GFM ( "Process.OnData" ; handle ; datei ; script { ; parameter } ) – leeres Script entfernt den Rückruf
void process_on_data(Context& ctx) {
    const long long h = ctx.args.integer(0, 0);
    std::string file = ctx.args.text(1);
    const std::string script = ctx.args.text(2);
    if (file.empty() && !script.empty()) file = current_file_name(ctx.env);
    std::lock_guard<std::mutex> l(g_mutex);
    auto it = g_procs.find(h);
    if (it == g_procs.end())
        throw Error(err::ProcessUnknownHandle, "Prozessnummer unbekannt oder freigegeben",
                    json::object({{"handle", json::number(h)}}));
    it->second.cbFile = script.empty() ? "" : file;
    it->second.cbScript = script;
    it->second.cbHasParameter = ctx.args.has(3);
    it->second.cbParameter = ctx.args.text(3);
    it->second.cbGeneration = 0;
    set_text(ctx.result, "");
}

// GFM ( "Core.ScheduleScript" ; datei ; script { ; parameter ; verzögerungMs } ) → Nummer
void core_schedule_script(Context& ctx) {
    std::string file = ctx.args.text(0);
    const std::string script = ctx.args.required(1, "script");
    if (file.empty()) file = current_file_name(ctx.env);
    long long delay = ctx.args.integer(3, 0);
    if (delay < 0) throw Error(err::InvalidParameter, "verzögerungMs darf nicht negativ sein");
    std::lock_guard<std::mutex> l(g_mutex);
    const long long id = g_nextSchedule++;
    g_scheduled.emplace(id, Scheduled{id, file, script, ctx.args.text(2), Clock::now() + std::chrono::milliseconds(delay),
                                      ctx.env.SessionID()});
    set_number(ctx.result, id);
}

void core_cancel_schedule(Context& ctx) {
    const long long id = ctx.args.integer(0, 0);
    std::lock_guard<std::mutex> l(g_mutex);
    set_number(ctx.result, g_scheduled.erase(id) ? 1 : 0);
}

void start_script(const std::string& file, const std::string& script, const std::string& parameter) {
    if (!gFMX_ExternCallPtr || !gFMX_ExternCallPtr->cStartScript) return;
    fmx::TextUniquePtr f, s;
    assign_utf8(*f, file);
    assign_utf8(*s, script);
    fmx::DataUniquePtr p;
    set_text(*p, parameter);
    const fmx::errcode e = FMX_StartScript(&(*f), &(*s), kFMXT_Pause, &(*p));
    if (e != 0)
        write_log("warn", "Script-Rückruf \"" + script + "\" in \"" + file + "\" nicht gestartet: Fehler " +
                              std::to_string(static_cast<long long>(e)) +
                              (e == 825 ? " (die Zieldatei verlangt für das Konto die erweiterte Berechtigung fmplugin bzw. "
                                         "fmpluginGFMC)"
                                       : ""));
}

}  // namespace

std::string plugin_bundle_dir() { return bundle_dir().u8string(); }
std::string plugin_engine_dir() { return engine_dir().u8string(); }
std::string config_dir_path() { return config_dir().u8string(); }

void schedule_script(const std::string& file, const std::string& script, const std::string& parameter, long long delayMs,
                     fmx::ptrtype session) {
    std::lock_guard<std::mutex> l(g_mutex);
    const long long id = g_nextSchedule++;
    g_scheduled.emplace(id, Scheduled{id, file, script, parameter,
                                      Clock::now() + std::chrono::milliseconds(delayMs < 0 ? 0 : delayMs), session});
}

// Wird von FMExternCallProc bei kFMXT_Idle aufgerufen (Hauptthread).
void process_on_idle(int level) {
    if (level != kFMXT_UserIdle && level != kFMXT_UserNotIdle) return;  // nicht während Scripts
    std::string file, script, parameter;
    {
        std::lock_guard<std::mutex> l(g_mutex);
        if (g_scheduled.empty() && g_procs.empty()) return;
        const auto now = Clock::now();
        for (auto it = g_scheduled.begin(); it != g_scheduled.end(); ++it) {
            if (it->second.due <= now) {
                file = it->second.file;
                script = it->second.script;
                parameter = it->second.parameter;
                g_scheduled.erase(it);
                break;
            }
        }
        if (script.empty()) {
            for (auto& [h, e] : g_procs) {
                if (e.cbScript.empty()) continue;
                const uint64_t g = e.p->generation();
                if (g == e.cbGeneration) continue;
                if (now - e.cbLast < std::chrono::milliseconds(kCallbackMinIntervalMs)) continue;
                e.cbGeneration = g;
                e.cbLast = now;
                file = e.cbFile;
                script = e.cbScript;
                parameter = e.cbHasParameter ? e.cbParameter
                                             : json::object({{"handle", json::number(h)},
                                                             {"running", json::boolean(e.p->running())},
                                                             {"available", json::number(static_cast<long long>(e.p->available()))}});
                if (!e.p->running()) e.cbScript.clear();  // nach dem Ende nur noch einmal
                break;
            }
        }
    }
    if (!script.empty()) start_script(file, script, parameter);
}

// Beendet Prozesse einer Sitzung (session != 0) bzw. alle (session == 0, Plugin-Ende).
void process_release_session(fmx::ptrtype session) {
    std::vector<std::shared_ptr<proc::Process>> victims;
    {
        std::lock_guard<std::mutex> l(g_mutex);
        for (auto it = g_procs.begin(); it != g_procs.end();) {
            if (session == 0 || it->second.session == session) {
                victims.push_back(std::move(it->second.p));
                it = g_procs.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = g_scheduled.begin(); it != g_scheduled.end();) {
            if (session == 0 || it->second.session == session) it = g_scheduled.erase(it);
            else ++it;
        }
    }
    victims.clear();  // Destruktoren beenden die Prozesse außerhalb der Sperre
}

void register_process_module() {
    const std::string all = "mac,win,linux";
    register_function({"Process.Start", "Process.Start ( programm ; argumente { ; optionen } )",
                       "Startet ein freigegebenes Programm ohne Shell; Nummer für die anderen Process-Funktionen. "
                       "optionen: cwd, env, clearEnv, sha256",
                       1, 3, all, true, process_start});
    register_function({"Process.Run", "Process.Run ( programm ; argumente { ; optionen ; eingabe ; timeoutMs } )",
                       "Startet, schreibt eingabe, wartet; JSON mit exitCode, stdout, stderr, timedOut",
                       1, 5, all, true, process_run});
    register_function({"Process.Write", "Process.Write ( nummer ; text { ; kodierung } )",
                       "Schreibt Text (UTF-8) oder Base64-/Hex-Bytes in die Eingabe; Anzahl Bytes", 2, 3, all, true, process_write});
    register_function({"Process.WriteLine", "Process.WriteLine ( nummer ; text )",
                       "Schreibt Text und ein Zeilenende (LF), z. B. für NDJSON", 2, 2, all, true, process_write_line});
    register_function({"Process.Read", "Process.Read ( nummer { ; maxBytes ; kodierung } )",
                       "Liest vorhandene Ausgabe ohne zu warten (utf8: nur ganze Zeichen; base64/hex: byte-exakt)", 1, 3, all,
                       true, process_read});
    register_function({"Process.ReadError", "Process.ReadError ( nummer { ; maxBytes ; kodierung } )",
                       "Liest die Fehlerausgabe ohne zu warten", 1, 3, all, true, process_read_error});
    register_function({"Process.ReadLine", "Process.ReadLine ( nummer )",
                       "Nächste vollständige Zeile der Ausgabe ohne Zeilenende, sonst leer", 1, 1, all, true, process_read_line});
    register_function({"Process.Available", "Process.Available ( nummer )", "Anzahl gelesener, noch nicht abgeholter Bytes",
                       1, 1, all, true, process_available});
    register_function({"Process.IsRunning", "Process.IsRunning ( nummer )", "1, solange der Prozess läuft", 1, 1, all, true,
                       process_is_running});
    register_function({"Process.Wait", "Process.Wait ( nummer ; ms )", "Wartet höchstens ms; 1, wenn der Prozess beendet ist",
                       2, 2, all, true, process_wait});
    register_function({"Process.ExitCode", "Process.ExitCode ( nummer )", "Exit-Code; leer, solange er läuft (Signal n: 128+n)",
                       1, 1, all, true, process_exit_code});
    register_function({"Process.CloseInput", "Process.CloseInput ( nummer )", "Schließt die Eingabe, sobald alles geschrieben ist",
                       1, 1, all, true, process_close_input});
    register_function({"Process.Terminate", "Process.Terminate ( nummer { ; sofort } )",
                       "Beendet den Prozess samt Kindprozessen (macOS/Linux: SIGTERM, nach 2 s SIGKILL; Windows: Eingabe "
                       "schließen, nach 2 s Job beenden)", 1, 2, all, true, process_terminate});
    register_function({"Process.Release", "Process.Release ( nummer )", "Gibt die Nummer frei und beendet den Prozess", 1, 1, all,
                       true, process_release});
    register_function({"Process.Status", "Process.Status ( nummer )", "Zustand als JSON", 1, 1, all, true, process_status});
    register_function({"Process.List", "Process.List", "Alle Prozesse dieses Plugins als JSON", 0, 0, all, true, process_list});
    register_function({"Process.OnData", "Process.OnData ( nummer ; datei ; script { ; parameter } )",
                       "Startet das Script bei neuer Ausgabe und beim Ende; leeres Script entfernt den Rückruf", 3, 4, all,
                       false, process_on_data});
    register_function({"Core.ScheduleScript", "Core.ScheduleScript ( datei ; script { ; parameter ; verzögerungMs } )",
                       "Startet ein Script, sobald FileMaker frei ist (nach der Verzögerung); Nummer", 2, 4, all, false,
                       core_schedule_script});
    register_function({"Core.CancelScheduledScript", "Core.CancelScheduledScript ( nummer )",
                       "Entfernt einen geplanten Script-Aufruf; 1, wenn er noch ausstand", 1, 1, all, false, core_cancel_schedule});
}

}  // namespace gfm
