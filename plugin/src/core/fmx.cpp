// gFM Core – SDK-Anbindung, Register, Sitzungsfehler
#include "core/fmx.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <random>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace gfm {

// ======================================================================= Text
std::string to_utf8(const fmx::Text& text) {
    const fmx::uint32 n = text.GetSize();
    if (n == 0) return {};
    std::u16string buf(n, u'\0');
    text.GetUnicode(reinterpret_cast<fmx::uint16*>(&buf[0]), 0, n);
    return utf::utf16_to_utf8(buf);
}

void assign_utf8(fmx::Text& text, const std::string& utf8) {
    const std::u16string u = utf::utf8_to_utf16(utf8);
    text.AssignUnicodeWithLength(reinterpret_cast<const fmx::uint16*>(u.data()),
                                 static_cast<fmx::uint32>(u.size()));
}

void set_text(fmx::Data& result, const std::string& utf8) {
    fmx::TextUniquePtr t;
    assign_utf8(*t, utf8);
    fmx::LocaleUniquePtr locale;
    result.SetAsText(*t, *locale);
}

void set_number(fmx::Data& result, long long value) {
    fmx::FixPtUniquePtr n;
    n->AssignInt64(static_cast<fmx::int64>(value));
    result.SetAsNumber(*n);
}

// Zahl mit Nachkommastellen. Seit 0.14.7 dezimal (mantissa / 10^scale mit FixPt), weil AssignDouble die binären
// Nachkommastellen mitnimmt: 320.3 wurde zu 320,30000000000001137. Rückfall auf AssignDouble nur, wenn die Zahl
// nicht in 15 Ziffern mit höchstens 16 Nachkommastellen passt (FileMakers Vorgabegenauigkeit).
void set_real(fmx::Data& result, double value) {
    fmx::FixPtUniquePtr n;
    long long mantissa = 0;
    int scale = 0;
    if (decimal_parts(value, mantissa, scale) && scale <= 16) {
        n->AssignInt64(static_cast<fmx::int64>(mantissa));
        if (scale > 0) {
            long long p = 1;
            for (int i = 0; i < scale; ++i) p *= 10;
            fmx::FixPtUniquePtr divisor, quotient;
            divisor->AssignInt64(static_cast<fmx::int64>(p));
            if (n->Divide(*divisor, *quotient) == 0) {
                result.SetAsNumber(*quotient);
                return;
            }
            n->AssignDouble(value);
        }
    } else {
        n->AssignDouble(value);
    }
    result.SetAsNumber(*n);
}

void set_date(fmx::Data& result, int year, int month, int day) {
    fmx::DateTimeUniquePtr dt;
    dt->SetNormalizedDate(static_cast<fmx::int16>(month), static_cast<fmx::int16>(day), static_cast<fmx::int16>(year));
    result.SetAsDate(*dt);
}

bool date_parts(const fmx::Data& data, const std::string& text, datetime::Parts& out) {
    const auto t = data.GetNativeType();
    if ((t == fmx::Data::kDTDate || t == fmx::Data::kDTTimeStamp) && !data.IsEmpty()) {
        const fmx::DateTime& dt = t == fmx::Data::kDTDate ? data.GetAsDate() : data.GetAsTimeStamp();
        out = datetime::Parts{};
        out.year = dt.GetYear(), out.month = dt.GetMonth(), out.day = dt.GetDay();
        out.hasTime = t == fmx::Data::kDTTimeStamp;
        if (out.hasTime) out.hour = static_cast<int>(dt.GetHour()), out.minute = dt.GetMinute(), out.second = dt.GetSec();
        return out.year > 0;
    }
    return !text.empty() && datetime::parse(text, out);
}

// ======================================================================= Container
const Stream* ContainerData::find(const char* type) const {
    for (const auto& s : streams)
        if (s.type == type) return &s;
    return nullptr;
}

const Stream* ContainerData::best_image() const {
    if (const Stream* m = find("MAIN"); m && m->bytes.size() >= 4) {
        const std::string t(reinterpret_cast<const char*>(m->bytes.data()), 4);
        if (const Stream* s = find(t.c_str())) return s;
    }
    for (const char* t : {"PNGf", "TIFF", "HEIC", "BMPf", "GIFf", "JPEG", "FILE", "PDF "})
        if (const Stream* s = find(t); s && !s->bytes.empty()) return s;
    return nullptr;
}

ContainerData read_container(const fmx::Data& data, const char* parameterName) {
    if (data.GetNativeType() != fmx::Data::kDTBinary || data.IsEmpty())
        throw Error(err::ImageNotAnImage, std::string("Kein Container: ") + parameterName,
                    json::object({{"parameter", json::quote(parameterName)}}));
    const fmx::BinaryData& bd = data.GetBinaryData();
    ContainerData out;
    const fmx::int32 n = bd.GetCount();
    for (fmx::int32 i = 0; i < n; ++i) {
        fmx::QuadCharUniquePtr q;
        bd.GetType(i, *q);
        Stream s;
        for (int k = 0; k < 4; ++k) s.type += static_cast<char>((*q)[k]);
        const fmx::uint32 size = bd.GetSize(i);
        s.bytes.resize(size);
        if (size && bd.GetData(i, 0, size, s.bytes.data()) != 0) s.bytes.clear();
        out.streams.push_back(std::move(s));
    }
    if (out.find("FNAM")) {
        fmx::TextUniquePtr name;
        if (bd.GetFNAMData(*name) == 0) {
            std::string f = to_utf8(*name);
            // FNAM kann "image:…/name.png" o. ä. enthalten: nur den Dateinamen behalten
            const size_t p = f.find_last_of("/:\\");
            out.filename = p == std::string::npos ? f : f.substr(p + 1);
        }
    }
    if (out.find("SIZE")) {
        short w = 0, h = 0;
        if (bd.GetSIZEData(w, h) == 0) {
            out.width = w;
            out.height = h;
        }
    }
    return out;
}

void set_image(fmx::Data& result, const char* type, const std::vector<uint8_t>& bytes, int width, int height,
               const std::string& filename) {
    if (width > 32767 || height > 32767) throw Error(err::ImageTooLarge, "Bild größer als 32767 Pixel");
    fmx::BinaryDataUniquePtr bd;
    fmx::TextUniquePtr name;
    assign_utf8(*name, filename.empty() ? std::string("image.png") : filename);
    bd->AddFNAMData(*name);
    fmx::QuadCharUniquePtr q(type[0], type[1], type[2], type[3]);
    if (bd->Add(*q, static_cast<fmx::uint32>(bytes.size()), const_cast<uint8_t*>(bytes.data())) != 0)
        throw Error(err::ImageEncodeError, "Container konnte nicht gefüllt werden");
    bd->AddSIZEData(static_cast<short>(width), static_cast<short>(height));
    result.SetBinaryData(*bd, true);
}

void set_file(fmx::Data& result, const char* type, const std::string& bytes, const std::string& filename) {
    fmx::BinaryDataUniquePtr bd;
    fmx::TextUniquePtr name;
    assign_utf8(*name, filename.empty() ? std::string("datei") : filename);
    bd->AddFNAMData(*name);
    fmx::QuadCharUniquePtr q(type[0], type[1], type[2], type[3]);
    if (bd->Add(*q, static_cast<fmx::uint32>(bytes.size()), const_cast<char*>(bytes.data())) != 0)
        throw Error(err::OutOfMemory, "Container konnte nicht gefüllt werden");
    result.SetBinaryData(*bd, true);
}

// ======================================================================= Args
std::string Args::text(fmx::uint32 i, const std::string& fallback) const {
    if (!has(i)) return fallback;
    return to_utf8(parms_.AtAsText(offset_ + i));
}

std::string Args::required(fmx::uint32 i, const char* name) const {
    std::string v = text(i);
    if (v.empty())
        throw Error(err::MissingParameter, std::string("Parameter fehlt: ") + name,
                    json::object({{"parameter", json::quote(name)}, {"index", json::number(i + 1)}}));
    return v;
}

double Args::real(fmx::uint32 i, double fallback) const {
    if (!has(i)) return fallback;
    if (text(i).empty()) return fallback;
    return parms_.AtAsNumber(offset_ + i).AsFloat();
}

long long Args::integer(fmx::uint32 i, long long fallback) const {
    if (!has(i)) return fallback;
    const std::string t = text(i);
    if (t.empty()) return fallback;
    return static_cast<long long>(parms_.AtAsNumber(offset_ + i).AsLong64());
}

// ======================================================================= Pfade
std::string current_file_name(const fmx::ExprEnv& env) {
    fmx::DataUniquePtr d;
    if (env.EvaluateGetFunction(fmx::ExprEnv::kGet_FileName, *d) != 0) return {};
    return to_utf8(d->GetAsText());
}

namespace {
constexpr fmx::errcode kStaleEnv = 825;
constexpr fmx::errcode kStaleEnvServer = 5;  // FileMaker Server meldet dieselbe Lage so (gemessen 02.01.2027 in Data API und Script-Engine)
using EnvCall = std::function<fmx::errcode(const fmx::ExprEnv&)>;
struct Nested {
    const EnvCall* run;
    fmx::errcode result;
};
std::mutex g_nestedMutex;
std::map<std::string, Nested*> g_nested;

fmx::errcode with_live_env(const fmx::ExprEnv& env, const EnvCall& run) {
    const fmx::errcode e = run(env);
    if (e != kStaleEnv && (e != kStaleEnvServer || has_user_interface())) return e;
    static std::atomic<unsigned long long> counter{0};
    static const unsigned long long seed = (static_cast<unsigned long long>(std::random_device{}()) << 32) | std::random_device{}();
    const std::string token = std::to_string(seed) + "-" + std::to_string(++counter);
    Nested n{&run, e};
    {
        const std::lock_guard<std::mutex> l(g_nestedMutex);
        g_nested[token] = &n;
    }
    fmx::TextUniquePtr formula;
    fmx::DataUniquePtr ignored;
    assign_utf8(*formula, "GFM ( \"~env\" ; \"" + token + "\" )");
    (void)env.Evaluate(*formula, *ignored);
    const std::lock_guard<std::mutex> l(g_nestedMutex);
    g_nested.erase(token);
    return n.result;
}
}  // namespace

// Innerer Aufruf von with_live_env; die Kennung gilt nur, solange der äußere wartet.
void nested_env_call(const fmx::ExprEnv& env, const fmx::DataVect& parms) {
    Nested* n = nullptr;
    if (parms.Size() == 2) {
        const std::lock_guard<std::mutex> l(g_nestedMutex);
        if (const auto it = g_nested.find(to_utf8(parms.AtAsText(1))); it != g_nested.end()) n = it->second;
    }
    if (!n) throw Error(err::UnknownFunction, "Interner Aufruf außerhalb einer laufenden Anweisung");
    n->result = (*n->run)(env);
}

fmx::errcode file_sql(const fmx::ExprEnv& env, const fmx::Text& sql, const fmx::Text& file, const fmx::DataVect& params, fmx::RowVect& rows) {
    return with_live_env(env, [&](const fmx::ExprEnv& e) { return e.ExecuteFileSQL(sql, file, params, rows); });
}
fmx::errcode file_sql_text(const fmx::ExprEnv& env, const fmx::Text& sql, const fmx::Text& file, const fmx::DataVect& params, fmx::Data& out, uint16_t colSep, uint16_t rowSep) {
    return with_live_env(env, [&](const fmx::ExprEnv& e) { return e.ExecuteFileSQLTextResult(sql, file, params, out, colSep, rowSep); });
}

namespace {
#if defined(__APPLE__)
// "/Name" fehlt im Wurzelverzeichnis, aber "/Volumes/Name" existiert (das Startvolume liegt dort
// als Verweis auf "/"): dann ist "/Name/…" ein FileMaker-Pfad ohne Präfix.
bool is_mac_volume(const std::string& name) {
    struct stat st;
    if (lstat(("/" + name).c_str(), &st) == 0) return false;
    return lstat(("/Volumes/" + name).c_str(), &st) == 0;
}
#endif
}  // namespace

std::string native_path(const Context& ctx, const std::string& path) {
    if (path.empty()) throw Error(err::PathInvalid, "Leerer Pfad");
    std::string fmPath = path;
    if (!is_filemaker_path(path)) {
#if defined(_WIN32)
        if (unprefixed_filemaker_path_prefix(path, nullptr) != "filewin:") return path;
        fmPath = "filewin:" + path;
#elif defined(__APPLE__)
        if (unprefixed_filemaker_path_prefix(path, is_mac_volume) != "filemac:") return path;
        fmPath = "filemac:" + path;
#else
        return path;
#endif
    }
#if defined(_WIN32)
    const char* format = "WinPath";
#else
    const char* format = "PosixPath";
#endif
    const std::string calc = "ConvertFromFileMakerPath ( " + fm_string_literal(fmPath) + " ; " + format + " )";
    fmx::TextUniquePtr expr;
    assign_utf8(*expr, calc);
    fmx::DataUniquePtr out;
    const fmx::errcode e = ctx.env.Evaluate(*expr, *out);
    const std::string native = e == 0 ? to_utf8(out->GetAsText()) : std::string();
    if (native.empty())
        throw Error(err::PathInvalid, "FileMaker-Pfad lässt sich nicht umwandeln",
                    json::object({{"path", json::quote(path)}, {"fmError", json::number(e)}}));
    return native;
}

std::string filemaker_path(const Context& ctx, const std::string& nativePath) {
    if (nativePath.empty()) throw Error(err::PathInvalid, "Leerer Pfad");
#if defined(_WIN32)
    const char* format = "WinPath";
#else
    const char* format = "PosixPath";
#endif
    const std::string calc = "ConvertToFileMakerPath ( " + fm_string_literal(nativePath) + " ; " + format + " )";
    fmx::TextUniquePtr expr;
    assign_utf8(*expr, calc);
    fmx::DataUniquePtr out;
    const fmx::errcode e = ctx.env.Evaluate(*expr, *out);
    const std::string fm = e == 0 ? to_utf8(out->GetAsText()) : std::string();
    if (fm.empty())
        throw Error(err::PathInvalid, "Pfad lässt sich nicht in einen FileMaker-Pfad umwandeln",
                    json::object({{"path", json::quote(nativePath)}, {"fmError", json::number(e)}}));
    return fm;
}

bool has_user_interface() {
    const int app = runtime().application;
    return app == kFMXT_Pro || app == kFMXT_Developer || app == kFMXT_Runtime;
}

const char* platform_id() {
#if defined(_WIN32)
    return "win";
#elif defined(__APPLE__)
    return "mac";
#else
    return "linux";
#endif
}

// ======================================================================= Register
namespace {
// Wird nur in kFMXT_Init beschrieben und danach nur gelesen.
std::map<std::string, FunctionInfo>& registry() {
    static std::map<std::string, FunctionInfo> r;
    return r;
}
std::mutex g_errorMutex;
std::unordered_map<fmx::ptrtype, std::string> g_lastError;
}  // namespace

void register_function(FunctionInfo info) {
    const std::string key = utf::to_lower_ascii(info.name);
    registry()[key] = std::move(info);
}

const FunctionInfo* find_function(const std::string& name) {
    const auto it = registry().find(utf::to_lower_ascii(name));
    return it == registry().end() ? nullptr : &it->second;
}

std::vector<const FunctionInfo*> all_functions() {
    std::vector<const FunctionInfo*> v;
    for (const auto& kv : registry()) v.push_back(&kv.second);
    return v;
}

void set_last_error(fmx::ptrtype session, const std::string& json) {
    std::lock_guard<std::mutex> lock(g_errorMutex);
    if (json.empty())
        g_lastError.erase(session);
    else
        g_lastError[session] = json;
}

std::string last_error(fmx::ptrtype session) {
    std::lock_guard<std::mutex> lock(g_errorMutex);
    const auto it = g_lastError.find(session);
    return it == g_lastError.end() ? std::string() : it->second;
}

void clear_session(fmx::ptrtype session) { set_last_error(session, {}); }

Runtime& runtime() {
    static Runtime r;
    return r;
}

}  // namespace gfm
