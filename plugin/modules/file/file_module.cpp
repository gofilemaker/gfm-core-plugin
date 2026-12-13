// gFM Core – Modul File: Ordner anlegen, auflisten, Existenz, Datei-Hash
//
// Ersetzt BE_FolderCreate, MBS Files.CreateDirectory / Files.List / Files.DirectoryExists
// und Hash.DigestFile; dazu Scan.ImportFolder (Scan-Ordner von Netzwerkscannern, Block 9).
// Block 11 (Etappe 3): File.Delete (auch Ordner, wie MBS Files.Delete/BE_FileDelete), File.Rename,
// File.Size, File.SetPermissions, File.Read/File.Write (Text, Base64, Hex, Container – für Stellen in
// Formeln, an denen kein Script-Schritt möglich ist) und Archive.Extract (ZIP, TAR, TAR.GZ).
// Wo ein Script-Schritt genügt, bleibt es nativ (Export Field Contents, Insert File, Delete File, Rename File).
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "core/fmx.h"
#include "util/archive.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace gfm {
namespace {

namespace fs = std::filesystem;


fs::path to_path(const std::string& utf8) {
#if defined(_WIN32)
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return fs::path(std::wstring(u.begin(), u.end()));
#else
    return fs::path(utf8);
#endif
}

std::string from_path(const fs::path& p) {
#if defined(_WIN32)
    const std::wstring w = p.wstring();
    return utf::utf16_to_utf8(std::u16string(w.begin(), w.end()));
#elif defined(__APPLE__)
    return utf::to_nfc(p.string());  // macOS: NFD-Namen (HFS+, Archive) → NFC
#else
    return p.string();
#endif
}

[[noreturn]] void throw_fs(const std::error_code& ec, const std::string& path) {
    const std::string detail = json::object({{"path", json::quote(path)},
                                             {"system", json::quote(ec.message())},
                                             {"errno", json::number(ec.value())}});
    if (ec == std::errc::no_such_file_or_directory) throw Error(err::FileNotFound, "Nicht gefunden", detail);
    if (ec == std::errc::permission_denied || ec == std::errc::operation_not_permitted)
        throw Error(err::AccessDenied, "Zugriff verweigert", detail);
    if (ec == std::errc::not_a_directory) throw Error(err::NotADirectory, "Kein Ordner", detail);
    if (ec == std::errc::file_exists) throw Error(err::FileExists, "Existiert bereits", detail);
    throw Error(err::IoError, "Dateisystemfehler: " + ec.message(), detail);
}

// GFM ( "File.Exists" ; pfad { ; art } )   art: "any" (Vorgabe), "file", "folder"
void file_exists(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const std::string kind = utf::to_lower_ascii(ctx.args.text(1, "any"));
    std::error_code ec;
    const fs::file_status st = fs::status(to_path(path), ec);
    bool ok = false;
    if (kind == "any" || kind.empty()) ok = fs::exists(st);
    else if (kind == "file") ok = fs::is_regular_file(st);
    else if (kind == "folder") ok = fs::is_directory(st);
    else throw Error(err::InvalidParameter, "art muss any, file oder folder sein");
    set_number(ctx.result, ok ? 1 : 0);
}

// GFM ( "File.CreateFolder" ; pfad { ; rekursiv } )   rekursiv: 1 (Vorgabe) oder 0
void file_create_folder(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const bool recursive = ctx.args.integer(1, 1) != 0;
    const fs::path p = to_path(path);
    std::error_code ec;
    if (fs::is_directory(p, ec)) { set_text(ctx.result, ""); return; }
    if (fs::exists(p, ec)) throw Error(err::NotADirectory, "Pfad ist eine Datei", json::object({{"path", json::quote(path)}}));
    if (recursive) fs::create_directories(p, ec);
    else fs::create_directory(p, ec);
    if (!recursive && ec == std::errc::no_such_file_or_directory)
        throw Error(err::FileNotFound, "Übergeordneter Ordner fehlt (rekursiv = 1 legt ihn mit an)",
                    json::object({{"path", json::quote(path)}}));
    if (ec) throw_fs(ec, path);
    set_text(ctx.result, "");
}

// GFM ( "File.List" ; ordner { ; format ; versteckte ; typ } )
//   format: "json" (Vorgabe) → [{"name","type","size"}], "lines" → Namen, ¶-getrennt
//   typ: "all" (Vorgabe), "file" (nur Dateien, wie MBS Filter 1), "folder" (nur Ordner, wie MBS Filter 2)
void file_list(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "ordner"));
    const std::string format = utf::to_lower_ascii(ctx.args.text(1, "json"));
    const bool hidden = ctx.args.integer(2, 0) != 0;
    std::string only = utf::to_lower_ascii(ctx.args.text(3, "all"));
    if (only.empty()) only = "all";
    if (format != "json" && format != "lines" && !format.empty())
        throw Error(err::InvalidParameter, "format muss json oder lines sein");
    if (only != "all" && only != "file" && only != "folder")
        throw Error(err::InvalidParameter, "typ muss all, file oder folder sein");
    std::error_code ec;
    fs::directory_iterator it(to_path(path), ec);
    if (ec) throw_fs(ec, path);
    struct Entry { std::string name; const char* type; long long size; };
    std::vector<Entry> entries;
    for (const fs::directory_entry& e : it) {
        const std::string name = from_path(e.path().filename());
        if (!hidden && !name.empty() && name[0] == '.') continue;
        std::error_code ec2;
        const bool dir = e.is_directory(ec2);
        const bool reg = !dir && e.is_regular_file(ec2);
        const long long size = reg ? static_cast<long long>(e.file_size(ec2)) : 0;
        if (only == "file" && !reg) continue;
        if (only == "folder" && !dir) continue;
        entries.push_back({name, dir ? "folder" : (reg ? "file" : "other"), ec2 ? 0 : size});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    if (format == "lines") {
        std::string out;
        for (size_t i = 0; i < entries.size(); ++i) {
            if (i) out += '\r';
            out += entries[i].name;
        }
        set_text(ctx.result, out);
        return;
    }
    std::vector<std::string> items;
    for (const Entry& e : entries)
        items.push_back(json::object({{"name", json::quote(e.name)}, {"type", json::quote(e.type)},
                                      {"size", json::number(e.size)}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Hash.File" ; pfad { ; algorithmus } )   algorithmus: "SHA256" (Vorgabe)
void hash_file(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const std::string algo = utf::to_lower_ascii(ctx.args.text(1, "sha256"));
    if (algo != "sha256" && algo != "sha-256")
        throw Error(err::HashUnsupported, "Nur SHA256 wird unterstützt", json::object({{"algorithm", json::quote(algo)}}));
    const fs::path p = to_path(path);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) {
        if (ec) throw_fs(ec, path);
        throw Error(err::FileNotFound, "Datei nicht gefunden", json::object({{"path", json::quote(path)}}));
    }
    std::ifstream in(p, std::ios::binary);
    if (!in) throw Error(err::AccessDenied, "Datei nicht lesbar", json::object({{"path", json::quote(path)}}));
    Sha256 h;
    std::vector<char> buf(1 << 20);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const std::streamsize n = in.gcount();
        if (n > 0) h.update(buf.data(), static_cast<size_t>(n));
    }
    if (in.bad()) throw Error(err::IoError, "Lesefehler", json::object({{"path", json::quote(path)}}));
    set_text(ctx.result, h.hex_digest());
}

// ================================================================== Löschen, Umbenennen, Größe, Rechte
std::string strip_separators(std::string p) {
    while (p.size() > 1 && (p.back() == '/' || p.back() == '\\')) {
#if defined(_WIN32)
        if (p.size() == 3 && p[1] == ':') break;  // "C:\"
#endif
        p.pop_back();
    }
    return p;
}

std::string env_text(const char* name) {
#if defined(_WIN32)
    const std::u16string n = utf::utf8_to_utf16(name);
    const std::wstring w(n.begin(), n.end());
    wchar_t buf[32768];
    const DWORD len = GetEnvironmentVariableW(w.c_str(), buf, 32768);
    if (len == 0 || len >= 32768) return "";
    return utf::utf16_to_utf8(std::u16string(buf, buf + len));
#else
    const char* v = std::getenv(name);
    return v ? v : "";
#endif
}

// Schutz vor folgenschweren Fehlpfaden beim rekursiven Löschen: Laufwerks-/Volumewurzel, Benutzerordner
// und Pfade mit weniger als zwei Ebenen ("/Users", "C:\Daten") werden abgelehnt.
void guard_recursive_delete(const fs::path& p, const std::string& path) {
    const fs::path n = p.lexically_normal();
    size_t depth = 0;
    for (const auto& part : n.relative_path()) {
        if (!part.empty() && part != ".") ++depth;
    }
    const std::string home = env_text(
#if defined(_WIN32)
        "USERPROFILE"
#else
        "HOME"
#endif
    );
    const bool isHome = !home.empty() && n == to_path(strip_separators(home)).lexically_normal();
    if (depth < 2 || isHome)
        throw Error(err::AccessDenied, "Rekursives Löschen dieses Ordners ist gesperrt",
                    json::object({{"path", json::quote(path)}}));
}

// GFM ( "File.Delete" ; pfad { ; rekursiv } )   rekursiv: 0 (Vorgabe) oder 1
//   Datei, Link oder leerer Ordner; mit rekursiv = 1 auch Ordner mit Inhalt (wie MBS Files.Delete und
//   BE_FileDelete). Fehlt der Pfad: FILE_NOT_FOUND. Links werden gelöscht, nicht verfolgt.
void file_delete(Context& ctx) {
    const std::string path = strip_separators(native_path(ctx, ctx.args.required(0, "pfad")));
    const bool recursive = ctx.args.integer(1, 0) != 0;
    const fs::path p = to_path(path);
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(p, ec);
    if (!fs::exists(st) && !fs::is_symlink(st))
        throw Error(err::FileNotFound, "Nicht gefunden", json::object({{"path", json::quote(path)}}));
    if (fs::is_directory(st) && recursive) {
        guard_recursive_delete(p, path);
        fs::remove_all(p, ec);
        if (ec) throw_fs(ec, path);
    } else {
        fs::remove(p, ec);
        if (ec == std::errc::directory_not_empty)
            throw Error(err::FolderNotEmpty, "Ordner ist nicht leer (rekursiv = 1 löscht mit Inhalt)",
                        json::object({{"path", json::quote(path)}}));
        if (ec) throw_fs(ec, path);
    }
    set_text(ctx.result, "");
}

// GFM ( "File.Rename" ; pfad ; neuerName )
//   Benennt Datei oder Ordner im selben Ordner um (wie MBS Files.RenameFile). neuerName ist ein Name; ein
//   vollständiger Pfad ist erlaubt, wenn er in denselben Ordner zeigt. Ein vorhandenes Ziel wird nicht ersetzt.
void file_rename(Context& ctx) {
    const std::string path = strip_separators(native_path(ctx, ctx.args.required(0, "pfad")));
    const std::string name = ctx.args.required(1, "neuerName");
    const fs::path from = to_path(path);
    fs::path to;
    if (name.find('/') == std::string::npos && name.find('\\') == std::string::npos) {
        if (name == "." || name == "..") throw Error(err::InvalidParameter, "Ungültiger Name");
        to = from.parent_path() / to_path(name);
    } else {
        to = to_path(strip_separators(native_path(ctx, name)));
        if (to.parent_path().lexically_normal() != from.parent_path().lexically_normal())
            throw Error(err::InvalidParameter, "neuerName muss im selben Ordner liegen (zum Verschieben nicht geeignet)",
                        json::object({{"path", json::quote(path)}, {"neuerName", json::quote(name)}}));
    }
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(from, ec);
    if (!fs::exists(st) && !fs::is_symlink(st))
        throw Error(err::FileNotFound, "Nicht gefunden", json::object({{"path", json::quote(path)}}));
    const fs::file_status tst = fs::symlink_status(to, ec);
    const bool sameEntry = fs::exists(tst) && fs::equivalent(from, to, ec);  // nur Groß-/Kleinschreibung
    if ((fs::exists(tst) || fs::is_symlink(tst)) && !sameEntry)
        throw Error(err::FileExists, "Ziel existiert bereits", json::object({{"path", json::quote(from_path(to))}}));
    fs::rename(from, to, ec);
    if (ec) throw_fs(ec, path);
    set_text(ctx.result, "");
}

// GFM ( "File.Size" ; pfad )   Größe einer Datei in Bytes
void file_size(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const fs::path p = to_path(path);
    std::error_code ec;
    const fs::file_status st = fs::status(p, ec);
    if (!fs::exists(st)) throw Error(err::FileNotFound, "Nicht gefunden", json::object({{"path", json::quote(path)}}));
    if (!fs::is_regular_file(st)) throw Error(err::InvalidParameter, "Keine Datei", json::object({{"path", json::quote(path)}}));
    const auto n = fs::file_size(p, ec);
    if (ec) throw_fs(ec, path);
    set_number(ctx.result, static_cast<long long>(n));
}

// GFM ( "File.SetPermissions" ; pfad ; modus )   modus oktal wie chmod: "700", "755", "0644" (macOS, Linux)
void file_set_permissions(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const std::string mode = ctx.args.required(1, "modus");
    unsigned value = 0;
    if (mode.size() > 4) throw Error(err::InvalidParameter, "modus muss oktal sein, z. B. 700 oder 0644");
    for (char c : mode) {
        if (c < '0' || c > '7') throw Error(err::InvalidParameter, "modus muss oktal sein, z. B. 700 oder 0644");
        value = value * 8 + static_cast<unsigned>(c - '0');
    }
#if defined(_WIN32)
    (void)value;
    throw Error(err::NotSupportedOnPlatform, "Unix-Rechte gibt es unter Windows nicht");
#else
    if (value > 0777) throw Error(err::InvalidParameter, "setuid/setgid/sticky werden nicht gesetzt");
    std::error_code ec;
    if (!fs::exists(to_path(path), ec)) throw Error(err::FileNotFound, "Nicht gefunden", json::object({{"path", json::quote(path)}}));
    if (::chmod(path.c_str(), static_cast<mode_t>(value)) != 0)
        throw_fs(std::error_code(errno, std::generic_category()), path);
    set_text(ctx.result, "");
#endif
}

// ================================================================== Lesen und Schreiben
std::string hex_encode(const std::string& bytes) {
    static const char* d = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (unsigned char c : bytes) {
        out += d[c >> 4];
        out += d[c & 15];
    }
    return out;
}

std::string hex_decode(const std::string& text) {
    std::string out;
    int hi = -1;
    for (char c : text) {
        int v;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        else throw Error(err::InvalidParameter, "Kein gültiger Hex-Text");
        if (hi < 0) hi = v;
        else {
            out += static_cast<char>(hi * 16 + v);
            hi = -1;
        }
    }
    if (hi >= 0) throw Error(err::InvalidParameter, "Hex-Text hat eine ungerade Länge");
    return out;
}

// Die Dateidaten eines Containers: FILE, sonst der Bildstrom, sonst PDF.
std::string container_bytes(const fmx::Data& data, const char* name, std::string* filename = nullptr) {
    const ContainerData c = read_container(data, name);
    const Stream* s = c.find("FILE");
    if (!s || s->bytes.empty()) s = c.best_image();
    if (!s || s->bytes.empty())
        throw Error(err::InvalidParameter, std::string("Container ohne Dateidaten: ") + name,
                    json::object({{"parameter", json::quote(name)}}));
    if (filename) *filename = c.filename;
    return std::string(s->bytes.begin(), s->bytes.end());
}

bool is_container(const fmx::Data& data) { return data.GetNativeType() == fmx::Data::kDTBinary; }

// GFM ( "File.Write" ; pfad ; daten { ; kodierung } )
//   daten: Container (Dateidaten) oder Text; kodierung für Text: "utf8" (Vorgabe), "base64", "hex".
//   Legt keine Ordner an; ersetzt eine vorhandene Datei. Leerer Container: Fehler (wie MBS ab 16.6).
void file_write(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    const fmx::Data& data = ctx.args.data(1);
    std::string bytes;
    if (is_container(data)) {
        if (data.IsEmpty()) throw Error(err::InvalidParameter, "Container ist leer");
        bytes = container_bytes(data, "daten");
    } else {
        const std::string enc = utf::to_lower_ascii(ctx.args.text(2, "utf8"));
        const std::string text = ctx.args.text(1);
        if (enc == "utf8" || enc == "utf-8" || enc.empty()) bytes = text;
        else if (enc == "base64") bytes = base64_decode(text);
        else if (enc == "hex") bytes = hex_decode(text);
        else throw Error(err::InvalidParameter, "kodierung muss utf8, base64 oder hex sein");
    }
    const fs::path p = to_path(path);
    std::error_code ec;
    if (fs::is_directory(p, ec)) throw Error(err::InvalidParameter, "Pfad ist ein Ordner", json::object({{"path", json::quote(path)}}));
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (!fs::exists(p.parent_path(), ec))
            throw Error(err::FileNotFound, "Ordner fehlt", json::object({{"path", json::quote(from_path(p.parent_path()))}}));
        throw Error(err::AccessDenied, "Datei nicht schreibbar", json::object({{"path", json::quote(path)}}));
    }
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) throw Error(err::IoError, "Schreibfehler", json::object({{"path", json::quote(path)}}));
    set_text(ctx.result, "");
}

constexpr uintmax_t kMaxReadBytes = 1024ull * 1024 * 1024;

std::string read_all(const std::string& path) {
    const fs::path p = to_path(path);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) {
        if (fs::exists(p, ec)) throw Error(err::InvalidParameter, "Keine Datei", json::object({{"path", json::quote(path)}}));
        throw Error(err::FileNotFound, "Datei nicht gefunden", json::object({{"path", json::quote(path)}}));
    }
    const uintmax_t size = fs::file_size(p, ec);
    if (ec) throw_fs(ec, path);
    if (size > kMaxReadBytes)
        throw Error(err::InvalidParameter, "Datei größer als 1 GB", json::object({{"path", json::quote(path)}}));
    std::ifstream in(p, std::ios::binary);
    if (!in) throw Error(err::AccessDenied, "Datei nicht lesbar", json::object({{"path", json::quote(path)}}));
    std::string bytes(static_cast<size_t>(size), '\0');
    if (size && !in.read(&bytes[0], static_cast<std::streamsize>(size)))
        throw Error(err::IoError, "Lesefehler", json::object({{"path", json::quote(path)}}));
    return bytes;
}

// GFM ( "File.Read" ; pfad { ; format ; dateiname } )
//   format: "text" (Vorgabe, UTF-8), "base64", "hex", "container" (Datei als Container, Name = dateiname
//   oder der Dateiname des Pfads). Höchstens 1 GB.
void file_read(Context& ctx) {
    const std::string path = native_path(ctx, ctx.args.required(0, "pfad"));
    std::string format = utf::to_lower_ascii(ctx.args.text(1, "text"));
    if (format.empty()) format = "text";
    const std::string bytes = read_all(path);
    if (format == "text" || format == "utf8" || format == "utf-8") {
        // ungültige UTF-8-Folgen werden zu U+FFFD (über UTF-16 hin und zurück)
        set_text(ctx.result, utf::is_valid_utf8(bytes) ? bytes : utf::utf16_to_utf8(utf::utf8_to_utf16(bytes)));
    } else if (format == "base64") {
        set_text(ctx.result, base64_encode(bytes));
    } else if (format == "hex") {
        set_text(ctx.result, hex_encode(bytes));
    } else if (format == "container") {
        std::string name = ctx.args.text(2);
        if (name.empty()) name = from_path(to_path(path).filename());
        set_file(ctx.result, "FILE", bytes, name);
    } else {
        throw Error(err::InvalidParameter, "format muss text, base64, hex oder container sein");
    }
}

// ================================================================== Archive
// GFM ( "Archive.Extract" ; archiv ; dateiliste ; zielordner )
//   archiv: Container oder Pfad; dateiliste: leer = alles, sonst Einträge (¶-getrennt, "/" als Trenner).
//   ZIP (gespeichert/Deflate, ZIP64), TAR, TAR.GZ; Rechte werden übernommen, Pfade außerhalb des Ziels abgelehnt.
void archive_extract(Context& ctx) {
    const fmx::Data& arg = ctx.args.data(0);
    std::string bytes;
    if (is_container(arg)) {
        if (arg.IsEmpty()) throw Error(err::MissingParameter, "Parameter fehlt: archiv");
        bytes = container_bytes(arg, "archiv");
    } else {
        bytes = read_all(native_path(ctx, ctx.args.required(0, "archiv")));
    }
    archive::Options o;
    std::string list = ctx.args.text(1);
    size_t start = 0;
    while (start < list.size()) {
        size_t end = list.find_first_of("\r\n", start);
        if (end == std::string::npos) end = list.size();
        if (end > start) o.only.push_back(list.substr(start, end - start));
        start = end + 1;
    }
    const std::string dest = native_path(ctx, ctx.args.required(2, "zielordner"));
    const archive::Result r =
        archive::extract(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size(), to_path(dest), o);
    write_log("info", "Archive.Extract " + r.format + " files=" + std::to_string(r.files) +
                          " folders=" + std::to_string(r.folders) + " links=" + std::to_string(r.links) + " → " + dest);
    set_text(ctx.result, "");
}

// ================================================================== Scan-Ordner
std::string local_time_text(fs::file_time_type t) {
    using namespace std::chrono;
    const auto sys = time_point_cast<system_clock::duration>(t - fs::file_time_type::clock::now() + system_clock::now());
    const std::time_t tt = system_clock::to_time_t(sys);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

// Freier Zielname: "name.pdf", "name (2).pdf", …
fs::path unique_target(const fs::path& dir, const fs::path& filename) {
    std::error_code ec;
    fs::path t = dir / filename;
    for (int i = 2; fs::exists(t, ec) && i < 100000; ++i) {
        fs::path n = filename.stem();
        n += " (" + std::to_string(i) + ")";
        n += filename.extension();
        t = dir / n;
    }
    return t;
}

void move_file(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::rename(from, to, ec);
    if (!ec) return;
    if (ec != std::errc::cross_device_link) throw_fs(ec, from_path(from));
    fs::copy_file(from, to, fs::copy_options::none, ec);  // anderes Volume: kopieren, dann löschen
    if (ec) throw_fs(ec, from_path(to));
    fs::remove(from, ec);
    if (ec) throw_fs(ec, from_path(from));
}

// GFM ( "Scan.ImportFolder" ; ordner { ; optionen } )
//   optionen: types (["pdf","jpg",…] oder "pdf,jpg"), minAgeSeconds (Vorgabe 3: jüngere Dateien werden
//             evtl. noch geschrieben), moveTo (Ordner; wird angelegt), limit, recursive
//   → [{"name","path","fileMakerPath","size","modified"}], älteste zuerst
void scan_import_folder(Context& ctx) {
    const std::string folder = native_path(ctx, ctx.args.required(0, "ordner"));
    json::Value opts;
    opts.type = json::Value::Type::Object;
    if (!ctx.args.text(1).empty()) {
        opts = json::parse(ctx.args.text(1));
        if (!opts.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
    }
    auto opt = [&](const char* key) -> const json::Value* {
        const json::Value* v = opts.get(key);
        return v && !v->is(json::Value::Type::Null) ? v : nullptr;
    };
    std::vector<std::string> types = {"pdf", "jpg", "jpeg", "png", "tif", "tiff", "heic"};
    if (const json::Value* t = opt("types")) {
        types.clear();
        std::vector<std::string> raw;
        if (t->is(json::Value::Type::Array)) {
            for (const json::Value& x : t->items) raw.push_back(x.text());
        } else {
            std::string cur;
            for (char c : t->text() + ",") {
                if (c == ',' || c == ';' || c == ' ' || c == '\r') {
                    if (!cur.empty()) raw.push_back(cur);
                    cur.clear();
                } else {
                    cur += c;
                }
            }
        }
        for (std::string x : raw) {
            x = utf::to_lower_ascii(x);
            if (!x.empty() && x[0] == '.') x.erase(0, 1);
            if (!x.empty()) types.push_back(x);
        }
        if (types.empty()) throw Error(err::InvalidParameter, "types ist leer");
    }
    const long long minAge = opt("minAgeSeconds") ? std::max(0LL, opt("minAgeSeconds")->integer(3)) : 3;
    const long long limit = opt("limit") ? std::max(0LL, opt("limit")->integer(0)) : 0;
    const json::Value* rec = opt("recursive");
    const bool recursive = rec && (rec->is(json::Value::Type::Bool) ? rec->b : rec->integer(0) != 0);
    std::string moveTo;
    if (const json::Value* m = opt("moveTo")) moveTo = m->text().empty() ? std::string() : native_path(ctx, m->text());

    struct Found {
        fs::path path;
        std::string name;
        long long size;
        fs::file_time_type mtime;
    };
    std::vector<Found> found;
    const auto now = fs::file_time_type::clock::now();
    auto consider = [&](const fs::directory_entry& e) {
        std::error_code ec;
        if (!e.is_regular_file(ec) || ec) return;
        const std::string name = from_path(e.path().filename());
        if (name.empty() || name[0] == '.') return;
        std::string ext = utf::to_lower_ascii(from_path(e.path().extension()));
        if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
        if (std::find(types.begin(), types.end(), ext) == types.end()) return;
        const long long size = static_cast<long long>(e.file_size(ec));
        if (ec || size <= 0) return;  // leer: wird vermutlich noch geschrieben
        const fs::file_time_type mtime = e.last_write_time(ec);
        if (ec) return;
        if (now - mtime < std::chrono::seconds(minAge)) return;
        found.push_back({e.path(), name, size, mtime});
    };
    std::error_code ec;
    const fs::path root = to_path(folder);
    if (!fs::is_directory(root, ec)) {
        if (ec) throw_fs(ec, folder);
        throw Error(err::NotADirectory, "Kein Ordner", json::object({{"path", json::quote(folder)}}));
    }
    if (recursive) {
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        if (ec) throw_fs(ec, folder);
        for (const fs::directory_entry& e : it) consider(e);
    } else {
        fs::directory_iterator it(root, ec);
        if (ec) throw_fs(ec, folder);
        for (const fs::directory_entry& e : it) consider(e);
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) {
        return a.mtime != b.mtime ? a.mtime < b.mtime : a.name < b.name;
    });
    if (limit > 0 && found.size() > static_cast<size_t>(limit)) found.resize(static_cast<size_t>(limit));
    if (!moveTo.empty() && !found.empty()) {
        fs::create_directories(to_path(moveTo), ec);
        if (ec) throw_fs(ec, moveTo);
        for (Found& f : found) {
            const fs::path target = unique_target(to_path(moveTo), f.path.filename());
            move_file(f.path, target);
            f.path = target;
            f.name = from_path(target.filename());
        }
    }
    std::vector<std::string> items;
    for (const Found& f : found) {
        const std::string path = from_path(f.path);
        items.push_back(json::object({{"name", json::quote(f.name)},
                                      {"path", json::quote(path)},
                                      {"fileMakerPath", json::quote(filemaker_path(ctx, path))},
                                      {"size", json::number(f.size)},
                                      {"modified", json::quote(local_time_text(f.mtime))}}));
    }
    set_text(ctx.result, json::array(items));
}

}  // namespace

void register_file_module() {
    const std::string all = "mac,win,linux";
    register_function({"File.Exists", "File.Exists ( pfad { ; art } )", "1, wenn Datei/Ordner existiert (art: any, file, folder)", 1, 2, all, true, file_exists});
    register_function({"File.CreateFolder", "File.CreateFolder ( pfad { ; rekursiv } )", "Ordner anlegen, auf Wunsch mit Zwischenordnern", 1, 2, all, true, file_create_folder});
    register_function({"File.List", "File.List ( ordner { ; format ; versteckte ; typ } )", "Ordnerinhalt als JSON oder Zeilenliste; typ all, file oder folder", 1, 4, all, true, file_list});
    register_function({"Scan.ImportFolder", "Scan.ImportFolder ( ordner { ; optionen } )",
                       "Scan-Dateien eines Ordners (älteste zuerst) als JSON; optionen: types, minAgeSeconds, moveTo, limit, recursive",
                       1, 2, all, true, scan_import_folder});
    register_function({"Hash.File", "Hash.File ( pfad { ; algorithmus } )", "SHA-256 einer Datei (hex, Kleinbuchstaben)", 1, 2, all, true, hash_file});
    register_function({"File.Delete", "File.Delete ( pfad { ; rekursiv } )",
                       "Datei, Link oder leeren Ordner löschen; rekursiv = 1 löscht Ordner mit Inhalt", 1, 2, all, true, file_delete});
    register_function({"File.Rename", "File.Rename ( pfad ; neuerName )", "Datei oder Ordner im selben Ordner umbenennen",
                       2, 2, all, true, file_rename});
    register_function({"File.Size", "File.Size ( pfad )", "Größe einer Datei in Bytes", 1, 1, all, true, file_size});
    register_function({"File.SetPermissions", "File.SetPermissions ( pfad ; modus )", "Unix-Rechte setzen (oktal, z. B. 700)",
                       2, 2, "mac,linux", true, file_set_permissions});
    register_function({"File.Read", "File.Read ( pfad { ; format ; dateiname } )",
                       "Datei lesen: text (UTF-8), base64, hex oder container", 1, 3, all, true, file_read});
    register_function({"File.Write", "File.Write ( pfad ; daten { ; kodierung } )",
                       "Container oder Text (utf8, base64, hex) in eine Datei schreiben", 2, 3, all, true, file_write});
    register_function({"Archive.Extract", "Archive.Extract ( archiv ; dateiliste ; zielordner )",
                       "ZIP, TAR oder TAR.GZ (Container oder Pfad) entpacken; dateiliste leer = alles", 3, 3, all, true,
                       archive_extract});
}

}  // namespace gfm
