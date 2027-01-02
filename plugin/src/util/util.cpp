// gFM Core – SDK-unabhängige Hilfsfunktionen
#include "util/util.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace gfm {

// ======================================================================= Fehler
std::string error_json(const Error& e, const std::string& function) {
    std::vector<std::pair<std::string, std::string>> m = {
        {"code", json::quote(e.code)},
        {"num", json::number(e.num)},
        {"message", json::quote(e.what())},
        {"function", json::quote(function)},
    };
    if (!e.detail.empty()) m.emplace_back("detail", e.detail);
    return json::object({{"gfmError", json::object(m)}});
}

// ======================================================================= UTF
namespace utf {

static void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

std::string utf16_to_utf8(const std::u16string& s, bool* valid) {
    std::string out;
    out.reserve(s.size() * 3 / 2 + 1);
    bool ok = true;
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF) {
            if (i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
                c = 0x10000 + ((c - 0xD800) << 10) + (s[i + 1] - 0xDC00);
                ++i;
            } else {
                c = 0xFFFD;
                ok = false;
            }
        } else if (c >= 0xDC00 && c <= 0xDFFF) {
            c = 0xFFFD;
            ok = false;
        }
        append_utf8(out, c);
    }
    if (valid) *valid = ok;
    return out;
}

// Dekodiert ein Zeichen; liefert false bei ungültiger Folge (i rückt dann um 1 vor).
static bool decode_utf8(const std::string& s, size_t& i, uint32_t& cp) {
    const auto b = [&](size_t k) { return static_cast<uint8_t>(s[k]); };
    const uint8_t c0 = b(i);
    if (c0 < 0x80) { cp = c0; i += 1; return true; }
    int len = 0;
    uint32_t min = 0;
    if ((c0 & 0xE0) == 0xC0) { len = 2; cp = c0 & 0x1F; min = 0x80; }
    else if ((c0 & 0xF0) == 0xE0) { len = 3; cp = c0 & 0x0F; min = 0x800; }
    else if ((c0 & 0xF8) == 0xF0) { len = 4; cp = c0 & 0x07; min = 0x10000; }
    else { i += 1; return false; }
    if (i + len > s.size()) { i += 1; return false; }
    for (int k = 1; k < len; ++k) {
        const uint8_t ck = b(i + k);
        if ((ck & 0xC0) != 0x80) { i += 1; return false; }
        cp = (cp << 6) | (ck & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { i += 1; return false; }
    i += len;
    return true;
}

std::u16string utf8_to_utf16(const std::string& s, bool* valid) {
    std::u16string out;
    out.reserve(s.size());
    bool ok = true;
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = 0;
        if (!decode_utf8(s, i, cp)) { cp = 0xFFFD; ok = false; }
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out += static_cast<char16_t>(0xD800 + (cp >> 10));
            out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
        } else {
            out += static_cast<char16_t>(cp);
        }
    }
    if (valid) *valid = ok;
    return out;
}

bool is_valid_utf8(const std::string& s) {
    size_t i = 0;
    uint32_t cp = 0;
    while (i < s.size())
        if (!decode_utf8(s, i, cp)) return false;
    return true;
}

std::string to_lower_ascii(std::string s) {
    for (auto& ch : s)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return s;
}

std::string to_nfc(const std::string& utf8) {
#if defined(__APPLE__)
    bool ascii = true;
    for (unsigned char c : utf8) if (c >= 0x80) { ascii = false; break; }
    if (ascii) return utf8;
    CFStringRef src = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(utf8.data()),
                                              static_cast<CFIndex>(utf8.size()), kCFStringEncodingUTF8, false);
    if (!src) return utf8;  // kein gültiges UTF-8: unverändert weiterreichen
    CFMutableStringRef m = CFStringCreateMutableCopy(nullptr, 0, src);
    CFRelease(src);
    if (!m) return utf8;
    CFStringNormalize(m, kCFStringNormalizationFormC);
    const CFIndex len = CFStringGetLength(m);
    CFIndex bytes = 0;
    CFStringGetBytes(m, CFRangeMake(0, len), kCFStringEncodingUTF8, 0, false, nullptr, 0, &bytes);
    std::string out(static_cast<size_t>(bytes), '\0');
    CFStringGetBytes(m, CFRangeMake(0, len), kCFStringEncodingUTF8, 0, false,
                     reinterpret_cast<UInt8*>(out.data()), bytes, nullptr);
    CFRelease(m);
    return out;
#else
    return utf8;
#endif
}

}  // namespace utf

// ======================================================================= Base64
std::string base64_encode(const std::string& in) {
    static const char* abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 3 <= in.size(); i += 3) {
        const uint32_t v = (uint32_t(uint8_t(in[i])) << 16) | (uint32_t(uint8_t(in[i + 1])) << 8) | uint8_t(in[i + 2]);
        out += abc[(v >> 18) & 63]; out += abc[(v >> 12) & 63]; out += abc[(v >> 6) & 63]; out += abc[v & 63];
    }
    if (i + 1 == in.size()) {
        const uint32_t v = uint32_t(uint8_t(in[i])) << 16;
        out += abc[(v >> 18) & 63]; out += abc[(v >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        const uint32_t v = (uint32_t(uint8_t(in[i])) << 16) | (uint32_t(uint8_t(in[i + 1])) << 8);
        out += abc[(v >> 18) & 63]; out += abc[(v >> 12) & 63]; out += abc[(v >> 6) & 63]; out += '=';
    }
    return out;
}

std::string base64_decode(const std::string& in) {
    std::string out;
    out.reserve(in.size() / 4 * 3);
    uint32_t val = 0;
    int bits = -8;
    bool pad = false;
    for (unsigned char c : in) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '=') { pad = true; continue; }
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+' || c == '-') d = 62;
        else if (c == '/' || c == '_') d = 63;
        else throw Error(err::InvalidParameter, "Base64-Text ungültig");
        if (pad) throw Error(err::InvalidParameter, "Base64-Text ungültig (Zeichen nach '=')");
        val = (val << 6) | static_cast<uint32_t>(d);
        bits += 6;
        if (bits >= 0) {
            out += static_cast<char>((val >> bits) & 0xFF);
            bits -= 8;
        }
    }
    return out;
}

// ======================================================================= JSON
namespace json {

std::string quote(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 2);
    out += '"';
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);  // UTF-8 bleibt unverändert
                }
        }
    }
    out += '"';
    return out;
}

std::string number(long long n) { return std::to_string(n); }
std::string boolean(bool b) { return b ? "true" : "false"; }

std::string object(const std::vector<std::pair<std::string, std::string>>& members) {
    std::string out = "{";
    bool first = true;
    for (const auto& [k, v] : members) {
        if (!first) out += ',';
        first = false;
        out += quote(k);
        out += ':';
        out += v;
    }
    out += '}';
    return out;
}

std::string array(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) out += ',';
        out += items[i];
    }
    out += ']';
    return out;
}

const Value* Value::get(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& m : members)
        if (m.first == key) return &m.second;
    return nullptr;
}

std::string Value::text(const std::string& fallback) const {
    if (type == Type::String || type == Type::Number) return s;
    if (type == Type::Bool) return b ? "1" : "0";
    return fallback;
}

long long Value::integer(long long fallback) const {
    if (type == Type::Number) return static_cast<long long>(n);
    if (type == Type::Bool) return b ? 1 : 0;
    if (type == Type::String && !s.empty()) {
        char* end = nullptr;
        const long long v = std::strtoll(s.c_str(), &end, 10);
        if (end && *end == 0) return v;
    }
    return fallback;
}

namespace {
class Reader {
public:
    explicit Reader(const std::string& t) : t_(t) {}
    Value document() {
        Value v = value(0);
        ws();
        if (p_ != t_.size()) fail("Zusätzliche Zeichen nach dem JSON-Wert");
        return v;
    }
private:
    [[noreturn]] void fail(const std::string& what) const {
        throw Error(err::InvalidParameter, "Ungültiges JSON: " + what,
                    object({{"position", number(static_cast<long long>(p_))}}));
    }
    void ws() {
        while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\t' || t_[p_] == '\n' || t_[p_] == '\r')) ++p_;
    }
    bool lit(const char* w) {
        const size_t n = std::strlen(w);
        if (t_.compare(p_, n, w) == 0) { p_ += n; return true; }
        return false;
    }
    Value value(int depth) {
        if (depth > 128) fail("zu tief verschachtelt");
        ws();
        if (p_ >= t_.size()) fail("Wert fehlt");
        Value v;
        const char c = t_[p_];
        if (c == '{') {
            v.type = Value::Type::Object;
            ++p_; ws();
            if (p_ < t_.size() && t_[p_] == '}') { ++p_; return v; }
            for (;;) {
                ws();
                if (p_ >= t_.size() || t_[p_] != '"') fail("Schlüssel erwartet");
                std::string k = string();
                ws();
                if (p_ >= t_.size() || t_[p_] != ':') fail("':' erwartet");
                ++p_;
                v.members.emplace_back(std::move(k), value(depth + 1));
                ws();
                if (p_ < t_.size() && t_[p_] == ',') { ++p_; continue; }
                if (p_ < t_.size() && t_[p_] == '}') { ++p_; return v; }
                fail("',' oder '}' erwartet");
            }
        }
        if (c == '[') {
            v.type = Value::Type::Array;
            ++p_; ws();
            if (p_ < t_.size() && t_[p_] == ']') { ++p_; return v; }
            for (;;) {
                v.items.push_back(value(depth + 1));
                ws();
                if (p_ < t_.size() && t_[p_] == ',') { ++p_; continue; }
                if (p_ < t_.size() && t_[p_] == ']') { ++p_; return v; }
                fail("',' oder ']' erwartet");
            }
        }
        if (c == '"') { v.type = Value::Type::String; v.s = string(); return v; }
        if (lit("true")) { v.type = Value::Type::Bool; v.b = true; return v; }
        if (lit("false")) { v.type = Value::Type::Bool; v.b = false; return v; }
        if (lit("null")) return v;
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = p_;
            if (t_[p_] == '-') ++p_;
            if (p_ >= t_.size() || !std::isdigit(static_cast<unsigned char>(t_[p_]))) fail("Zahl erwartet");
            if (t_[p_] == '0') ++p_;
            else while (p_ < t_.size() && std::isdigit(static_cast<unsigned char>(t_[p_]))) ++p_;
            if (p_ < t_.size() && t_[p_] == '.') {
                ++p_;
                if (p_ >= t_.size() || !std::isdigit(static_cast<unsigned char>(t_[p_]))) fail("Ziffer erwartet");
                while (p_ < t_.size() && std::isdigit(static_cast<unsigned char>(t_[p_]))) ++p_;
            }
            if (p_ < t_.size() && (t_[p_] == 'e' || t_[p_] == 'E')) {
                ++p_;
                if (p_ < t_.size() && (t_[p_] == '+' || t_[p_] == '-')) ++p_;
                if (p_ >= t_.size() || !std::isdigit(static_cast<unsigned char>(t_[p_]))) fail("Exponent erwartet");
                while (p_ < t_.size() && std::isdigit(static_cast<unsigned char>(t_[p_]))) ++p_;
            }
            v.type = Value::Type::Number;
            v.s = t_.substr(start, p_ - start);
            v.n = std::strtod(v.s.c_str(), nullptr);
            return v;
        }
        fail("unerwartetes Zeichen");
    }
    unsigned hex4() {
        if (p_ + 4 > t_.size()) fail("\\u unvollständig");
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = t_[p_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else fail("\\u mit ungültiger Ziffer");
        }
        return v;
    }
    static void put(std::string& out, unsigned cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    std::string string() {
        ++p_;  // "
        std::string out;
        for (;;) {
            if (p_ >= t_.size()) fail("String nicht beendet");
            const unsigned char c = static_cast<unsigned char>(t_[p_++]);
            if (c == '"') return out;
            if (c < 0x20) fail("Steuerzeichen im String");
            if (c != '\\') { out += static_cast<char>(c); continue; }
            if (p_ >= t_.size()) fail("Escape unvollständig");
            const char e = t_[p_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF && p_ + 6 <= t_.size() && t_[p_] == '\\' && t_[p_ + 1] == 'u') {
                        const size_t save = p_;
                        p_ += 2;
                        const unsigned lo = hex4();
                        if (lo >= 0xDC00 && lo <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else { p_ = save; cp = 0xFFFD; }
                    } else if (cp >= 0xD800 && cp <= 0xDFFF) {
                        cp = 0xFFFD;
                    }
                    put(out, cp);
                    break;
                }
                default: fail("unbekanntes Escape");
            }
        }
    }
    const std::string& t_;
    size_t p_ = 0;
};
}  // namespace

Value parse(const std::string& text) { return Reader(text).document(); }

std::string serialize(const Value& v) {
    switch (v.type) {
        case Value::Type::Null: return "null";
        case Value::Type::Bool: return v.b ? "true" : "false";
        case Value::Type::Number: return v.s.empty() ? std::to_string(v.n) : v.s;
        case Value::Type::String: return quote(v.s);
        case Value::Type::Array: {
            std::vector<std::string> items;
            for (const auto& i : v.items) items.push_back(serialize(i));
            return array(items);
        }
        case Value::Type::Object: {
            std::vector<std::pair<std::string, std::string>> m;
            for (const auto& [k, x] : v.members) m.emplace_back(k, serialize(x));
            return object(m);
        }
    }
    return "null";
}

}  // namespace json

// ======================================================================= SHA-256
namespace {
constexpr uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
}  // namespace

Sha256::Sha256() : state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19},
                   bitlen_(0), buffer_{}, buflen_(0), finished_(false) {}

void Sha256::transform(const uint8_t* p) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = (uint32_t(p[4 * i]) << 24) | (uint32_t(p[4 * i + 1]) << 16) |
               (uint32_t(p[4 * i + 2]) << 8) | uint32_t(p[4 * i + 3]);
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const uint32_t ch = (e & f) ^ (~e & g);
        const uint32_t t1 = h + S1 + ch + K[i] + w[i];
        const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
    state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
}

void Sha256::update(const void* data, size_t len) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        buffer_[buflen_++] = p[i];
        if (buflen_ == 64) {
            transform(buffer_);
            bitlen_ += 512;
            buflen_ = 0;
        }
    }
}

std::string Sha256::hex_digest() {
    if (!finished_) {
        bitlen_ += uint64_t(buflen_) * 8;
        buffer_[buflen_++] = 0x80;
        if (buflen_ > 56) {
            while (buflen_ < 64) buffer_[buflen_++] = 0;
            transform(buffer_);
            buflen_ = 0;
        }
        while (buflen_ < 56) buffer_[buflen_++] = 0;
        for (int i = 7; i >= 0; --i) buffer_[buflen_++] = static_cast<uint8_t>(bitlen_ >> (8 * i));
        transform(buffer_);
        finished_ = true;
    }
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (uint32_t v : state_)
        for (int s = 28; s >= 0; s -= 4) out += hex[(v >> s) & 0xF];
    return out;
}

std::string sha256_hex(const std::string& data) {
    Sha256 h;
    h.update(data.data(), data.size());
    return h.hex_digest();
}

// ======================================================================= SQL
namespace sql {

std::string quote_identifier(const std::string& name) {
    if (name.empty()) throw Error(err::SqlInvalidIdentifier, "Leerer Tabellen- oder Feldname");
    for (unsigned char c : name)
        if (c < 0x20 || c == '"')
            throw Error(err::SqlInvalidIdentifier,
                        "Unzulässiges Zeichen im Tabellen- oder Feldnamen",
                        json::object({{"name", json::quote(name)}}));
    return "\"" + name + "\"";
}

std::string build_insert(const std::string& table, const std::vector<std::string>& fields) {
    if (fields.empty()) throw Error(err::SqlParameterCount, "Kein Feld angegeben");
    std::string cols, marks;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) { cols += ','; marks += ','; }
        cols += quote_identifier(fields[i]);
        marks += '?';
    }
    return "INSERT INTO " + quote_identifier(table) + " (" + cols + ") VALUES (" + marks + ")";
}

std::string build_update(const std::string& table, const std::vector<std::string>& fields,
                         const std::string& keyField) {
    if (fields.empty()) throw Error(err::SqlParameterCount, "Kein Feld angegeben");
    std::string set;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) set += ',';
        set += quote_identifier(fields[i]) + "=?";
    }
    return "UPDATE " + quote_identifier(table) + " SET " + set + " WHERE " +
           quote_identifier(keyField) + "=?";
}

std::string build_delete(const std::string& table, const std::string& keyField) {
    return "DELETE FROM " + quote_identifier(table) + " WHERE " + quote_identifier(keyField) + "=?";
}

std::string build_count(const std::string& table, const std::string& keyField) {
    return "SELECT COUNT(*) FROM " + quote_identifier(table) + " WHERE " + quote_identifier(keyField) + "=?";
}

size_t pair_argument_count(size_t total, size_t firstPair, bool lastIsEmpty) {
    if (total > firstPair && (total - firstPair) % 2 == 1 && lastIsEmpty) return total - 1;
    return total;
}

uint64_t parse_count(const std::string& text) {
    size_t b = 0, e = text.size();
    while (b < e && std::isspace(static_cast<unsigned char>(text[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(text[e - 1]))) --e;
    if (b == e || e - b > 18) throw Error(err::SqlError, "Unerwartetes Ergebnis von COUNT(*)", json::object({{"result", json::quote(text)}}));
    uint64_t n = 0;
    for (size_t i = b; i < e; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < '0' || c > '9') throw Error(err::SqlError, "Unerwartetes Ergebnis von COUNT(*)", json::object({{"result", json::quote(text)}}));
        n = n * 10 + (c - '0');
    }
    return n;
}

uint16_t separator(const std::string& utf8, uint16_t fallback) {
    if (utf8.empty()) return fallback;
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return u.empty() ? fallback : static_cast<uint16_t>(u[0]);
}

WideLiterals bind_wide_literals(const std::string& sql) {
    WideLiterals r;
    size_t marks = 0;
    for (size_t i = 0; i < sql.size();) {
        const char c = sql[i];
        if (c != '\'' && c != '"') {
            marks += c == '?';
            r.sql += c;
            ++i;
            continue;
        }
        std::string value;
        size_t e = i + 1;
        for (;; ++e) {
            if (e >= sql.size()) return {sql, {}};  // Anführungszeichen bleibt offen: nichts ändern
            if (sql[e] == c && (e + 1 >= sql.size() || sql[e + 1] != c)) break;
            if (sql[e] == c) ++e;
            value += sql[e];
        }
        if (c == '\'' && std::any_of(value.begin(), value.end(), [](char x) { return static_cast<unsigned char>(x) >= 0xF0; })) {
            r.values.emplace_back(marks++, value);
            r.sql += '?';
        } else {
            r.sql.append(sql, i, e + 1 - i);
        }
        i = e + 1;
    }
    return r;
}

}  // namespace sql

// ======================================================================= FileMaker
// ======================================================================= FileMaker-Zahlen
std::string fm_number_to_json(const std::string& text) {
    std::string n;
    for (char c : text) {
        if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        n += c == ',' ? '.' : c;
    }
    const size_t p = !n.empty() && n[0] == '-' ? 1 : 0;
    if (p < n.size() && n[p] == '.') n.insert(p, "0");  // FileMaker schreibt ",44" ohne führende Null
    if (n.size() > p + 1 && n.back() == '.') n.pop_back();
    try {
        if (json::parse(n).is(json::Value::Type::Number)) return n;
    } catch (const Error&) {
    }
    return {};
}

bool decimal_parts(double value, long long& mantissa, int& scale) {
    if (!(value == value) || value > 1e300 || value < -1e300) return false;  // NaN, (fast) unendlich
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.14e", value);  // d.dddddddddddddde±XX: 15 gültige Ziffern, gerundet
    const char* e = std::strchr(buf, 'e');
    if (!e) e = std::strchr(buf, 'E');
    if (!e) return false;
    std::string digits;  // Ziffern vor dem Exponenten; Dezimaltrenner (je nach C-Gebietsschema) überspringen
    for (const char* c = buf; c < e; ++c)
        if (*c >= '0' && *c <= '9') digits += *c;
    if (digits.empty()) return false;
    const bool negative = buf[0] == '-';
    const int exponent = std::atoi(e + 1);
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    long long m = 0;
    for (char c : digits) m = m * 10 + (c - '0');  // höchstens 15 Ziffern, passt sicher
    int s = static_cast<int>(digits.size()) - 1 - exponent;
    if (m == 0) s = 0;
    for (; s < 0; ++s) {  // ganze Zahl mit Nullen am Ende: 1e6 → 1000000
        if (m > 922337203685477580LL) return false;
        m *= 10;
    }
    if (s > 18) return false;
    mantissa = negative ? -m : m;
    scale = s;
    return true;
}

// ======================================================================= Datum/Zeit
namespace datetime {
namespace {
bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int days_in(int y, int m) {
    static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap(y) ? 29 : d[m - 1];
}
// Liest eine Ziffernfolge ab i; liefert die Anzahl Ziffern (0 = keine).
int digits(const std::string& t, size_t& i, int& value) {
    int n = 0;
    value = 0;
    while (i < t.size() && t[i] >= '0' && t[i] <= '9' && n < 9) {
        value = value * 10 + (t[i] - '0');
        ++i;
        ++n;
    }
    return n;
}
}  // namespace

bool parse(const std::string& text, Parts& out) {
    Parts p;
    std::string t = text;
    while (!t.empty() && (t.back() == ' ' || t.back() == '\r' || t.back() == '\n' || t.back() == '\t')) t.pop_back();
    size_t i = 0;
    while (i < t.size() && t[i] == ' ') ++i;
    int a = 0, b = 0, c = 0;
    const int na = digits(t, i, a);
    if (na == 0 || i >= t.size()) return false;
    const char sep = t[i];
    if (sep != '-' && sep != '.' && sep != '/') return false;
    ++i;
    if (digits(t, i, b) == 0 || i >= t.size() || t[i] != sep) return false;
    ++i;
    const int nc = digits(t, i, c);
    if (nc == 0) return false;
    if (na == 4 && sep == '-') {
        p.year = a, p.month = b, p.day = c;
    } else if (sep == '.' && nc == 4) {
        p.day = a, p.month = b, p.year = c;
    } else if (sep == '/' && nc == 4) {
        p.month = a, p.day = b, p.year = c;
    } else {
        return false;
    }
    if (i < t.size()) {
        if (t[i] != ' ' && t[i] != 'T' && t[i] != 't') return false;
        while (i < t.size() && (t[i] == ' ' || t[i] == 'T' || t[i] == 't')) ++i;
        if (i < t.size()) {
            p.hasTime = true;
            if (digits(t, i, p.hour) == 0 || i >= t.size() || t[i] != ':') return false;
            ++i;
            if (digits(t, i, p.minute) != 2) return false;
            if (i < t.size() && t[i] == ':') {
                ++i;
                if (digits(t, i, p.second) != 2) return false;
                if (i < t.size() && (t[i] == '.' || t[i] == ',')) {  // Sekundenbruchteile ignorieren
                    ++i;
                    int frac = 0;
                    if (digits(t, i, frac) == 0) return false;
                }
            }
            if (i < t.size() && (t[i] == 'Z' || t[i] == 'z')) {
                p.hasOffset = true;
                ++i;
            } else if (i < t.size() && (t[i] == '+' || t[i] == '-')) {
                const int sign = t[i] == '-' ? -1 : 1;
                ++i;
                int oh = 0, om = 0;
                if (digits(t, i, oh) != 2) return false;
                if (i < t.size() && t[i] == ':') ++i;
                if (i < t.size() && digits(t, i, om) != 2) return false;
                p.hasOffset = true;
                p.offsetMinutes = sign * (oh * 60 + om);
            }
            while (i < t.size() && t[i] == ' ') ++i;
            if (i != t.size()) return false;
        }
    }
    if (p.year < 1 || p.year > 9999 || p.month < 1 || p.month > 12 || p.day < 1 || p.day > days_in(p.year, p.month))
        return false;
    if (p.hour > 23 || p.minute > 59 || p.second > 59) return false;
    out = p;
    return true;
}

std::string format(const Parts& p) {
    char buf[32];
    if (p.hasTime)
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d", p.year, p.month, p.day, p.hour, p.minute, p.second);
    else
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", p.year, p.month, p.day);
    return buf;
}
}  // namespace datetime

std::string fm_string_literal(const std::string& in) {
    std::string out = "\"";
    for (char c : in) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    out += '"';
    return out;
}

bool is_filemaker_path(const std::string& path) {
    static const char* prefixes[] = {"file:", "filemac:", "filewin:", "filelinux:", "image:",
                                     "imagemac:", "imagewin:", "imagelinux:", "movie:",
                                     "moviemac:", "moviewin:"};
    const std::string lower = utf::to_lower_ascii(path.substr(0, 12));
    for (const char* p : prefixes)
        if (lower.rfind(p, 0) == 0) return true;
    return false;
}

bool looks_like_path(const std::string& t) {
    if (t.empty() || t.size() > 4096 || t.find('\n') != std::string::npos || t.find('\r') != std::string::npos) return false;
    if (is_filemaker_path(t)) return true;
    if (t[0] == '/' || t[0] == '\\') return true;
    const unsigned char d = static_cast<unsigned char>(t[0]);
    const bool letter = (d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z');
    return letter && t.size() > 2 && t[1] == ':' && (t[2] == '\\' || t[2] == '/');
}

std::string unprefixed_filemaker_path_prefix(const std::string& path,
                                             const std::function<bool(const std::string&)>& is_mac_volume) {
    if (path.size() < 2 || path[0] != '/' || path[1] == '/') return "";
    const unsigned char d = static_cast<unsigned char>(path[1]);
    const bool letter = (d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z');
    if (letter && path.size() >= 3 && path[2] == ':' && (path.size() == 3 || path[3] == '/'))
        return "filewin:";
    const size_t end = path.find('/', 1);
    const std::string first = path.substr(1, end == std::string::npos ? std::string::npos : end - 1);
    if (first.empty() || first == "." || first == "..") return "";
    return is_mac_volume && is_mac_volume(first) ? "filemac:" : "";
}

}  // namespace gfm
