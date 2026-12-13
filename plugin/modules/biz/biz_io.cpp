// gFM Core – Ein- und Ausgabe der Komfortbefehle (siehe biz_io.h)
#include "biz_io.h"

#include <filesystem>
#include <fstream>

namespace gfm::bizio {
namespace {

namespace fs = std::filesystem;
constexpr std::uintmax_t kMaxFile = 512u * 1024 * 1024;

fs::path to_path(const std::string& utf8) {
#if defined(_WIN32)
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return fs::path(std::wstring(u.begin(), u.end()));
#else
    return fs::path(utf8);
#endif
}

}  // namespace

std::string read_file(const std::string& path) {
    const fs::path p = to_path(path);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec))
        throw Error(err::FileNotFound, "Datei nicht gefunden", json::object({{"path", json::quote(path)}}));
    const std::uintmax_t size = fs::file_size(p, ec);
    if (ec) throw Error(err::IoError, "Dateigröße nicht lesbar", json::object({{"path", json::quote(path)}}));
    if (size > kMaxFile) throw Error(err::InvalidParameter, "Datei größer als 512 MB", json::object({{"path", json::quote(path)}}));
    std::ifstream in(p, std::ios::binary);
    if (!in) throw Error(err::AccessDenied, "Datei nicht lesbar", json::object({{"path", json::quote(path)}}));
    std::string data(static_cast<size_t>(size), '\0');
    in.read(data.data(), static_cast<std::streamsize>(size));
    if (static_cast<std::uintmax_t>(in.gcount()) != size)
        throw Error(err::IoError, "Lesefehler", json::object({{"path", json::quote(path)}}));
    return data;
}

void write_file(const std::string& path, const std::string& bytes) {
    const fs::path p = to_path(path);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) throw Error(err::AccessDenied, "Datei nicht schreibbar", json::object({{"path", json::quote(path)}}));
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) throw Error(err::IoError, "Schreibfehler", json::object({{"path", json::quote(path)}}));
}

Input load(Context& ctx, fmx::uint32 i, const char* name, std::initializer_list<const char*> streamTypes) {
    Input in;
    if (!ctx.args.has(i)) throw Error(err::MissingParameter, std::string("Parameter fehlt: ") + name);
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() == fmx::Data::kDTBinary) {
        if (d.IsEmpty()) throw Error(err::MissingParameter, std::string("Container ist leer: ") + name);
        const ContainerData c = read_container(d, name);
        in.filename = c.filename;
        for (const char* t : streamTypes)
            if (const Stream* s = c.find(t); s && !s->bytes.empty()) {
                in.bytes.assign(reinterpret_cast<const char*>(s->bytes.data()), s->bytes.size());
                return in;
            }
        for (const Stream& s : c.streams)  // sonst der erste Strom mit Inhalt, der keine Metadaten ist
            if (s.type != "FNAM" && s.type != "SIZE" && s.type != "FORK" && !s.bytes.empty()) {
                in.bytes.assign(reinterpret_cast<const char*>(s.bytes.data()), s.bytes.size());
                return in;
            }
        throw Error(err::InvalidParameter, std::string("Container enthält keine Datei: ") + name);
    }
    const std::string t = ctx.args.required(i, name);
    if (looks_like_path(t)) {
        const std::string path = native_path(ctx, t);
        std::error_code ec;
        if (fs::is_regular_file(to_path(path), ec)) {
            in.bytes = read_file(path);
            in.filename = to_path(path).filename().u8string();
            in.nativePath = path;
            return in;
        }
        if (is_filemaker_path(t))
            throw Error(err::FileNotFound, "Datei nicht gefunden", json::object({{"path", json::quote(t)}}));
    }
    in.bytes = t;
    in.fromText = true;
    return in;
}

void output(Context& ctx, const std::string& bytes, const std::string& text, const std::string& target, const char* type) {
    if (target.empty()) return set_text(ctx.result, text);
    if (target.find('/') != std::string::npos || target.find('\\') != std::string::npos || is_filemaker_path(target)) {
        const std::string path = native_path(ctx, target);
        write_file(path, bytes);
        return set_text(ctx.result, target);
    }
    set_file(ctx.result, type, bytes, target);
}

json::Value json_arg(Context& ctx, fmx::uint32 i, const char* name, bool required) {
    const std::string t = required ? ctx.args.required(i, name) : ctx.args.text(i);
    if (t.empty()) return json::Value{};
    try {
        return json::parse(t);
    } catch (const Error& e) {
        throw Error(err::InvalidParameter, std::string(name) + ": " + e.what(), e.detail);
    }
}

bool number_arg(Context& ctx, fmx::uint32 i, biz::Decimal& out) {
    if (!ctx.args.has(i)) return false;
    const std::string t = ctx.args.text(i);
    if (t.empty()) return false;
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() == fmx::Data::kDTNumber || d.GetNativeType() == fmx::Data::kDTBoolean) {
        const std::string j = fm_number_to_json(t);  // Gebietsschema der Datei
        if (!j.empty() && biz::Decimal::parse(j, out)) return true;
    }
    if (biz::Decimal::parse(t, out)) return true;
    const std::string j = fm_number_to_json(t);
    return !j.empty() && biz::Decimal::parse(j, out);
}

datetime::Parts date_arg(Context& ctx, fmx::uint32 i, const char* name) {
    if (!ctx.args.has(i)) throw Error(err::MissingParameter, std::string("Parameter fehlt: ") + name);
    datetime::Parts p;
    const std::string t = ctx.args.text(i);
    if (!date_parts(ctx.args.data(i), t, p))
        throw Error(err::InvalidParameter, std::string(name) + ": Datum nicht lesbar (z. B. 2026-12-10 oder 10.12.2026)",
                    json::object({{"wert", json::quote(t)}}));
    return p;
}

}  // namespace gfm::bizio
