// gFM Core – PDF-Kern (siehe pdf.h)
#include "pdf/pdf.h"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <functional>

#include "gfm/errors.h"
#include "util/util.h"

namespace gfm::pdf {

// ===================================================================================== Objekte
Object Object::boolean(bool v) { Object o; o.type = Type::Bool; o.b = v; return o; }
Object Object::integer(long long v) { Object o; o.type = Type::Int; o.i = v; return o; }
Object Object::real(double v) { Object o; o.type = Type::Real; o.r = v; return o; }
Object Object::string(std::string bytes, bool hexForm) {
    Object o; o.type = Type::String; o.s = std::move(bytes); o.hex = hexForm; return o;
}
Object Object::name(std::string n) { Object o; o.type = Type::Name; o.s = std::move(n); return o; }
Object Object::array(Array a) { Object o; o.type = Type::Array; o.arr = std::make_shared<Array>(std::move(a)); return o; }
Object Object::dictionary(Dict d) {
    Object o; o.type = Type::Dict; o.dict = std::make_shared<Dict>(std::move(d)); return o;
}
Object Object::reference(Ref r) { Object o; o.type = Type::Ref; o.ref = r; return o; }
Object Object::stream(Dict d, std::string raw) {
    Object o; o.type = Type::Stream; o.dict = std::make_shared<Dict>(std::move(d));
    o.data = std::make_shared<std::string>(std::move(raw)); return o;
}

const Object* Object::get(const std::string& key) const {
    if ((type != Type::Dict && type != Type::Stream) || !dict) return nullptr;
    for (const auto& kv : *dict)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

void Object::set(const std::string& key, Object value) {
    if (!dict) dict = std::make_shared<Dict>();
    else if (dict.use_count() > 1) dict = std::make_shared<Dict>(*dict);  // Kopie beim Schreiben
    for (auto& kv : *dict)
        if (kv.first == key) { kv.second = std::move(value); return; }
    dict->emplace_back(key, std::move(value));
}

void Object::erase(const std::string& key) {
    if (!dict) return;
    if (dict.use_count() > 1) dict = std::make_shared<Dict>(*dict);
    dict->erase(std::remove_if(dict->begin(), dict->end(), [&](const auto& kv) { return kv.first == key; }),
                dict->end());
}

namespace {

[[noreturn]] void fail(const std::string& msg, long long pos = -1) {
    throw Error(err::PdfParseError, msg, pos >= 0 ? json::object({{"offset", json::number(pos)}}) : std::string{});
}

bool is_ws(unsigned char c) { return c == 0 || c == 9 || c == 10 || c == 12 || c == 13 || c == 32; }
bool is_delim(unsigned char c) {
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' ||
           c == '/' || c == '%';
}
bool is_regular(unsigned char c) { return !is_ws(c) && !is_delim(c); }
int hexval(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// ===================================================================================== Lexer/Parser
class Parser {
public:
    Parser(const std::string& d, size_t pos) : d_(d), pos_(pos) {}
    size_t pos() const { return pos_; }
    void seek(size_t p) { pos_ = p; }
    bool eof() const { return pos_ >= d_.size(); }

    void skip_ws() {
        while (pos_ < d_.size()) {
            const unsigned char c = d_[pos_];
            if (is_ws(c)) { ++pos_; continue; }
            if (c == '%') {
                while (pos_ < d_.size() && d_[pos_] != '\r' && d_[pos_] != '\n') ++pos_;
                continue;
            }
            break;
        }
    }

    // Schlüsselwort/Zahl ohne Verbrauch prüfen
    bool peek_keyword(const char* kw) {
        skip_ws();
        const size_t n = std::strlen(kw);
        if (d_.compare(pos_, n, kw) != 0) return false;
        return pos_ + n >= d_.size() || !is_regular(static_cast<unsigned char>(d_[pos_ + n]));
    }
    bool take_keyword(const char* kw) {
        if (!peek_keyword(kw)) return false;
        pos_ += std::strlen(kw);
        return true;
    }

    std::string token() {  // reguläres Wort (Zahl/Schlüsselwort)
        skip_ws();
        const size_t s = pos_;
        while (pos_ < d_.size() && is_regular(static_cast<unsigned char>(d_[pos_]))) ++pos_;
        return d_.substr(s, pos_ - s);
    }

    bool read_int(long long& v) {  // ganze Zahl ohne Vorzeichen-Unsinn
        skip_ws();
        size_t p = pos_;
        bool neg = false;
        if (p < d_.size() && (d_[p] == '+' || d_[p] == '-')) neg = d_[p++] == '-';
        if (p >= d_.size() || d_[p] < '0' || d_[p] > '9') return false;
        long long x = 0;
        while (p < d_.size() && d_[p] >= '0' && d_[p] <= '9') {
            if (x > 1000000000000000LL) return false;
            x = x * 10 + (d_[p++] - '0');
        }
        if (p < d_.size() && is_regular(static_cast<unsigned char>(d_[p]))) return false;  // 1.5, 12a …
        v = neg ? -x : x;
        pos_ = p;
        return true;
    }

    Object parse(int depth = 0) {
        if (depth > kMaxDepth) fail("PDF zu tief verschachtelt", static_cast<long long>(pos_));
        skip_ws();
        if (pos_ >= d_.size()) fail("Unerwartetes Dateiende", static_cast<long long>(pos_));
        const unsigned char c = d_[pos_];
        if (c == '/') return Object::name(parse_name());
        if (c == '(') return Object::string(parse_literal(), false);
        if (c == '<') {
            if (pos_ + 1 < d_.size() && d_[pos_ + 1] == '<') return parse_dict(depth);
            return Object::string(parse_hex(), true);
        }
        if (c == '[') {
            ++pos_;
            Array a;
            for (;;) {
                skip_ws();
                if (pos_ >= d_.size()) fail("Array ohne Ende", static_cast<long long>(pos_));
                if (d_[pos_] == ']') { ++pos_; break; }
                a.push_back(parse(depth + 1));
            }
            return Object::array(std::move(a));
        }
        if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.') return parse_number_or_ref();
        const std::string t = token();
        if (t == "true") return Object::boolean(true);
        if (t == "false") return Object::boolean(false);
        if (t == "null") return Object::null();
        if (t.empty()) {
            // einzelnes Begrenzungszeichen (z. B. ">" oder "}"): überspringen, damit defekte Dateien lesbar bleiben
            ++pos_;
            return Object::null();
        }
        fail("Unbekanntes Schlüsselwort: " + t.substr(0, 32), static_cast<long long>(pos_));
    }

    Object parse_dict(int depth) {
        pos_ += 2;  // <<
        Dict d;
        for (;;) {
            skip_ws();
            if (pos_ >= d_.size()) fail("Dictionary ohne Ende", static_cast<long long>(pos_));
            if (d_[pos_] == '>' && pos_ + 1 < d_.size() && d_[pos_ + 1] == '>') { pos_ += 2; break; }
            if (d_[pos_] != '/') {
                // Fremdes Token als Schlüssel: überspringen (robust gegen defekte Erzeuger)
                parse(depth + 1);
                continue;
            }
            std::string key = parse_name();
            skip_ws();
            if (pos_ < d_.size() && d_[pos_] == '>' && pos_ + 1 < d_.size() && d_[pos_ + 1] == '>') {
                d.emplace_back(std::move(key), Object::null());
                continue;
            }
            Object v = parse(depth + 1);
            bool dup = false;
            for (auto& kv : d)
                if (kv.first == key) { kv.second = v; dup = true; break; }
            if (!dup) d.emplace_back(std::move(key), std::move(v));
        }
        return Object::dictionary(std::move(d));
    }

private:
    const std::string& d_;
    size_t pos_;

    std::string parse_name() {
        ++pos_;  // '/'
        std::string n;
        while (pos_ < d_.size()) {
            const unsigned char c = d_[pos_];
            if (!is_regular(c)) break;
            if (c == '#' && pos_ + 2 < d_.size() && hexval(d_[pos_ + 1]) >= 0 && hexval(d_[pos_ + 2]) >= 0) {
                n += static_cast<char>(hexval(d_[pos_ + 1]) * 16 + hexval(d_[pos_ + 2]));
                pos_ += 3;
                continue;
            }
            n += static_cast<char>(c);
            ++pos_;
        }
        return n;
    }

    std::string parse_literal() {
        ++pos_;  // '('
        std::string s;
        int level = 1;
        while (pos_ < d_.size()) {
            const unsigned char c = d_[pos_++];
            if (c == '\\') {
                if (pos_ >= d_.size()) break;
                const unsigned char e = d_[pos_++];
                switch (e) {
                    case 'n': s += '\n'; break;
                    case 'r': s += '\r'; break;
                    case 't': s += '\t'; break;
                    case 'b': s += '\b'; break;
                    case 'f': s += '\f'; break;
                    case '\r':
                        if (pos_ < d_.size() && d_[pos_] == '\n') ++pos_;
                        break;
                    case '\n': break;
                    default:
                        if (e >= '0' && e <= '7') {
                            int v = e - '0';
                            for (int k = 0; k < 2 && pos_ < d_.size() && d_[pos_] >= '0' && d_[pos_] <= '7'; ++k)
                                v = v * 8 + (d_[pos_++] - '0');
                            s += static_cast<char>(v & 0xFF);
                        } else {
                            s += static_cast<char>(e);
                        }
                }
                continue;
            }
            if (c == '(') ++level;
            if (c == ')' && --level == 0) return s;
            if (c == '\r') {  // EOL im String = \n
                if (pos_ < d_.size() && d_[pos_] == '\n') ++pos_;
                s += '\n';
                continue;
            }
            s += static_cast<char>(c);
        }
        fail("String ohne Ende", static_cast<long long>(pos_));
    }

    std::string parse_hex() {
        ++pos_;  // '<'
        std::string s;
        int hi = -1;
        while (pos_ < d_.size()) {
            const unsigned char c = d_[pos_++];
            if (c == '>') {
                if (hi >= 0) s += static_cast<char>(hi << 4);
                return s;
            }
            const int v = hexval(c);
            if (v < 0) continue;  // Leerraum und Fremdzeichen ignorieren
            if (hi < 0) hi = v;
            else { s += static_cast<char>(hi * 16 + v); hi = -1; }
        }
        fail("Hex-String ohne Ende", static_cast<long long>(pos_));
    }

    Object parse_number_or_ref() {
        const size_t start = pos_;
        long long a = 0;
        if (read_int(a)) {
            // "n g R"?
            const size_t after = pos_;
            long long g = 0;
            if (a >= 0 && read_int(g) && g >= 0 && g <= 65535 && take_keyword("R"))
                return Object::reference({static_cast<int>(std::min<long long>(a, 0x7FFFFFFF)), static_cast<int>(g)});
            pos_ = after;
            return Object::integer(a);
        }
        pos_ = start;
        std::string t = token();
        // Fehlerhafte Zahlen wie "--5" oder "1.2.3" tolerant lesen
        std::string clean;
        bool neg = false, dot = false;
        for (char ch : t) {
            if (ch == '-') { if (clean.empty()) neg = !neg; continue; }
            if (ch == '+') continue;
            if (ch == '.') { if (dot) break; dot = true; clean += ch; continue; }
            if (ch >= '0' && ch <= '9') clean += ch;
            else break;
        }
        double v = 0;
        if (!clean.empty() && clean != ".") v = std::strtod(clean.c_str(), nullptr);
        return Object::real(neg ? -v : v);
    }
};

// ===================================================================================== Filter
void check_size(size_t n) {
    if (n > kMaxDecoded) throw Error(err::PdfTooLarge, "Entpackte Daten größer als 256 MB");
}

std::string inflate_impl(const std::string& in, size_t limit, int windowBits, bool& ok) {
    z_stream z{};
    ok = false;
    if (inflateInit2(&z, windowBits) != Z_OK) return {};
    std::string out;
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(in.data()));
    z.avail_in = static_cast<uInt>(in.size());
    char buf[65536];
    int rc = Z_OK;
    while (rc == Z_OK) {
        z.next_out = reinterpret_cast<Bytef*>(buf);
        z.avail_out = sizeof buf;
        rc = ::inflate(&z, Z_NO_FLUSH);
        out.append(buf, sizeof buf - z.avail_out);
        if (out.size() > limit) {
            inflateEnd(&z);
            throw Error(err::PdfTooLarge, "Entpackte Daten größer als die Grenze");
        }
        if (rc == Z_BUF_ERROR && z.avail_in == 0) break;  // Daten zu Ende ohne Stream-Ende
    }
    ok = rc == Z_STREAM_END || (rc == Z_BUF_ERROR && !out.empty()) || (rc == Z_DATA_ERROR && !out.empty());
    inflateEnd(&z);
    return out;
}

std::string predict(const std::string& in, const Object* parms) {
    if (!parms || !parms->is(Object::Type::Dict)) return in;
    auto num = [&](const char* k, long long def) {
        const Object* o = parms->get(k);
        return o && o->is_number() ? static_cast<long long>(o->number()) : def;
    };
    const long long pred = num("Predictor", 1);
    if (pred <= 1) return in;
    const long long colors = std::clamp(num("Colors", 1), 1LL, 32LL);
    const long long bpc = num("BitsPerComponent", 8);
    const long long columns = std::clamp(num("Columns", 1), 1LL, 1LL << 24);
    if (bpc != 1 && bpc != 2 && bpc != 4 && bpc != 8 && bpc != 16)
        throw Error(err::PdfUnsupported, "Prädiktor mit BitsPerComponent " + std::to_string(bpc));
    const size_t bpp = static_cast<size_t>(std::max<long long>(1, colors * bpc / 8));
    const size_t rowLen = static_cast<size_t>((columns * colors * bpc + 7) / 8);
    if (pred == 2) {
        if (bpc != 8) throw Error(err::PdfUnsupported, "TIFF-Prädiktor nur mit 8 Bit");
        std::string out = in;
        for (size_t row = 0; row + rowLen <= out.size(); row += rowLen)
            for (size_t k = bpp; k < rowLen; ++k)
                out[row + k] = static_cast<char>(static_cast<unsigned char>(out[row + k]) +
                                                 static_cast<unsigned char>(out[row + k - bpp]));
        return out;
    }
    if (pred < 10) throw Error(err::PdfUnsupported, "Prädiktor " + std::to_string(pred));
    std::string out;
    out.reserve(in.size());
    std::vector<unsigned char> prev(rowLen, 0), cur(rowLen);
    size_t p = 0;
    while (p < in.size()) {
        const int ft = static_cast<unsigned char>(in[p++]);
        const size_t n = std::min(rowLen, in.size() - p);
        std::fill(cur.begin(), cur.end(), 0);
        std::memcpy(cur.data(), in.data() + p, n);
        p += n;
        for (size_t k = 0; k < rowLen; ++k) {
            const unsigned a = k >= bpp ? cur[k - bpp] : 0, b = prev[k], c = k >= bpp ? prev[k - bpp] : 0;
            unsigned v = cur[k];
            switch (ft) {
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int pa = std::abs(static_cast<int>(b) - static_cast<int>(c));
                    const int pb = std::abs(static_cast<int>(a) - static_cast<int>(c));
                    const int pc = std::abs(static_cast<int>(a) + static_cast<int>(b) - 2 * static_cast<int>(c));
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    break;
                }
                default: break;
            }
            cur[k] = static_cast<unsigned char>(v);
        }
        out.append(reinterpret_cast<const char*>(cur.data()), n);
        std::swap(prev, cur);
        check_size(out.size());
    }
    return out;
}

std::string ascii_hex(const std::string& in) {
    std::string out;
    int hi = -1;
    for (unsigned char c : in) {
        if (c == '>') break;
        const int v = hexval(c);
        if (v < 0) continue;
        if (hi < 0) hi = v;
        else { out += static_cast<char>(hi * 16 + v); hi = -1; }
    }
    if (hi >= 0) out += static_cast<char>(hi << 4);
    return out;
}

std::string ascii85(const std::string& in) {
    std::string out;
    uint32_t tuple = 0;
    int count = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        const unsigned char c = in[i];
        if (c == '~') break;
        if (is_ws(c)) continue;
        if (c == 'z' && count == 0) { out.append(4, '\0'); continue; }
        if (c < '!' || c > 'u') throw Error(err::PdfParseError, "ASCII85: ungültiges Zeichen");
        tuple = tuple * 85 + (c - '!');
        if (++count == 5) {
            for (int k = 3; k >= 0; --k) out += static_cast<char>((tuple >> (8 * k)) & 0xFF);
            tuple = 0;
            count = 0;
        }
        check_size(out.size());
    }
    if (count > 1) {
        for (int k = count; k < 5; ++k) tuple = tuple * 85 + 84;
        for (int k = 0; k < count - 1; ++k) out += static_cast<char>((tuple >> (8 * (3 - k))) & 0xFF);
    }
    return out;
}

std::string lzw(const std::string& in, bool earlyChange) {
    std::vector<std::string> table;
    auto reset = [&] {
        table.clear();
        for (int k = 0; k < 256; ++k) table.emplace_back(1, static_cast<char>(k));
        table.emplace_back();  // 256 Clear
        table.emplace_back();  // 257 EOD
    };
    reset();
    std::string out, prev;
    int bits = 9;
    uint32_t buf = 0;
    int have = 0;
    size_t p = 0;
    for (;;) {
        while (have < bits && p < in.size()) { buf = (buf << 8) | static_cast<unsigned char>(in[p++]); have += 8; }
        if (have < bits) break;
        const int code = static_cast<int>((buf >> (have - bits)) & ((1u << bits) - 1));
        have -= bits;
        if (code == 256) { reset(); bits = 9; prev.clear(); continue; }
        if (code == 257) break;
        std::string entry;
        if (code < static_cast<int>(table.size()) && !(code >= 258 && table[code].empty())) entry = table[code];
        else if (code == static_cast<int>(table.size()) && !prev.empty()) entry = prev + prev[0];
        else throw Error(err::PdfParseError, "LZW: ungültiger Code");
        out += entry;
        check_size(out.size());
        if (!prev.empty() && table.size() < 4096) table.push_back(prev + entry[0]);
        prev = entry;
        const size_t limit = static_cast<size_t>(1u << bits) - (earlyChange ? 1 : 0);
        if (table.size() >= limit && bits < 12) ++bits;
    }
    return out;
}

std::string run_length(const std::string& in) {
    std::string out;
    size_t p = 0;
    while (p < in.size()) {
        const int len = static_cast<unsigned char>(in[p++]);
        if (len == 128) break;
        if (len < 128) {
            const size_t n = std::min<size_t>(len + 1, in.size() - p);
            out.append(in, p, n);
            p += n;
        } else if (p < in.size()) {
            out.append(static_cast<size_t>(257 - len), in[p++]);
        }
        check_size(out.size());
    }
    return out;
}

// ===================================================================================== Text
const char16_t kPdfDoc[] = {  // 0x18–0x1F und 0x80–0xA0 (PDF 32000, Anhang D)
    0x02D8, 0x02C7, 0x02C6, 0x02D9, 0x02DD, 0x02DB, 0x02DA, 0x02DC};
const char16_t kPdfDocHigh[] = {
    0x2022, 0x2020, 0x2021, 0x2026, 0x2014, 0x2013, 0x0192, 0x2044, 0x2039, 0x203A, 0x2212, 0x2030, 0x201E,
    0x201C, 0x201D, 0x2018, 0x2019, 0x201A, 0x2122, 0xFB01, 0xFB02, 0x0141, 0x0152, 0x0160, 0x0178, 0x017D,
    0x0131, 0x0142, 0x0153, 0x0161, 0x017E, 0xFFFD, 0x20AC};

char16_t pdfdoc_char(unsigned char c) {
    if (c >= 0x18 && c <= 0x1F) return kPdfDoc[c - 0x18];
    if (c >= 0x80 && c <= 0xA0) return kPdfDocHigh[c - 0x80];
    if (c == 0xAD) return 0xFFFD;
    return c;
}

std::string two(int v) { char b[8]; std::snprintf(b, sizeof b, "%02d", v); return b; }

}  // namespace

std::string text_to_utf8(const std::string& b) {
    if (b.size() >= 2 && static_cast<unsigned char>(b[0]) == 0xFE && static_cast<unsigned char>(b[1]) == 0xFF) {
        std::u16string u;
        for (size_t k = 2; k + 1 < b.size(); k += 2)
            u += static_cast<char16_t>((static_cast<unsigned char>(b[k]) << 8) | static_cast<unsigned char>(b[k + 1]));
        return utf::utf16_to_utf8(u);
    }
    if (b.size() >= 3 && static_cast<unsigned char>(b[0]) == 0xEF && static_cast<unsigned char>(b[1]) == 0xBB &&
        static_cast<unsigned char>(b[2]) == 0xBF)
        return b.substr(3);
    std::u16string u;
    for (unsigned char c : b) u += pdfdoc_char(c);
    return utf::utf16_to_utf8(u);
}

std::string utf8_to_text(const std::string& utf8) {
    const std::u16string u = utf::utf8_to_utf16(utf8);
    std::string doc;
    bool ok = true;
    for (char16_t ch : u) {
        if ((ch >= 0x20 && ch < 0x7F) || ch == '\n' || ch == '\r' || ch == '\t' ||
            (ch >= 0xA1 && ch <= 0xFF && ch != 0xAD)) {
            doc += static_cast<char>(ch);
            continue;
        }
        int found = -1;
        for (int k = 0; k < 8 && found < 0; ++k) if (kPdfDoc[k] == ch) found = 0x18 + k;
        for (int k = 0; k < 33 && found < 0; ++k) if (kPdfDocHigh[k] == ch && ch != 0xFFFD) found = 0x80 + k;
        if (found < 0) { ok = false; break; }
        doc += static_cast<char>(found);
    }
    if (ok) return doc;
    std::string out = "\xFE\xFF";
    for (char16_t ch : u) { out += static_cast<char>(ch >> 8); out += static_cast<char>(ch & 0xFF); }
    return out;
}

std::string date_to_iso(const std::string& in) {
    std::string d = in;
    if (d.compare(0, 2, "D:") == 0) d = d.substr(2);
    auto digits = [&](size_t pos, size_t n, int& v) {
        if (pos + n > d.size()) return false;
        v = 0;
        for (size_t k = 0; k < n; ++k) {
            if (d[pos + k] < '0' || d[pos + k] > '9') return false;
            v = v * 10 + (d[pos + k] - '0');
        }
        return true;
    };
    int y = 0, mo = 1, da = 1, h = 0, mi = 0, se = 0;
    if (!digits(0, 4, y)) return {};
    size_t p = 4;
    if (digits(p, 2, mo)) { p += 2; if (digits(p, 2, da)) { p += 2; if (digits(p, 2, h)) { p += 2;
        if (digits(p, 2, mi)) { p += 2; if (digits(p, 2, se)) p += 2; } } } }
    std::string out = std::to_string(y) + "-" + two(mo) + "-" + two(da) + "T" + two(h) + ":" + two(mi) + ":" + two(se);
    if (p < d.size()) {
        const char z = d[p];
        if (z == 'Z') return out + "Z";
        if (z == '+' || z == '-') {
            int th = 0, tm = 0;
            if (digits(p + 1, 2, th)) {
                size_t q = p + 3;
                if (q < d.size() && d[q] == '\'') ++q;
                digits(q, 2, tm);
                return out + z + two(th) + ":" + two(tm);
            }
        }
    }
    return out;
}

std::string inflate(const std::string& in, size_t limit) {
    bool ok = false;
    std::string out = inflate_impl(in, limit, 15, ok);
    if (ok) return out;
    std::string raw = inflate_impl(in, limit, -15, ok);  // ohne zlib-Kopf
    if (ok) return raw;
    if (!out.empty()) return out;
    throw Error(err::PdfParseError, "Flate-Daten nicht lesbar");
}

std::string deflate(const std::string& in) {
    uLongf n = compressBound(static_cast<uLong>(in.size()));
    std::string out(n, '\0');
    if (compress2(reinterpret_cast<Bytef*>(out.data()), &n, reinterpret_cast<const Bytef*>(in.data()),
                  static_cast<uLong>(in.size()), 6) != Z_OK)
        throw Error(err::Internal, "zlib: compress2 fehlgeschlagen");
    out.resize(n);
    return out;
}

// ===================================================================================== Document
Document Document::parse(std::string bytes) {
    Document doc;
    const size_t head = bytes.find("%PDF-");
    if (head == std::string::npos || head > 1024) throw Error(err::PdfNotAPdf, "Keine PDF-Datei (Kopf %PDF- fehlt)");
    if (head > 0) bytes.erase(0, head);
    doc.bytes_ = std::move(bytes);
    size_t v = 5;
    while (v < doc.bytes_.size() && v < 12 && (std::isdigit(static_cast<unsigned char>(doc.bytes_[v])) || doc.bytes_[v] == '.'))
        doc.version_ += doc.bytes_[v++];
    try {
        doc.read_xref();
        if (!doc.trailer_.get("Root")) throw Error(err::PdfParseError, "Trailer ohne /Root");
        if (!doc.catalog().is(Object::Type::Dict)) throw Error(err::PdfParseError, "Katalog nicht lesbar");
    } catch (const Error& e) {
        if (e.num == err::PdfTooLarge.num) throw;
        doc.xref_.clear();
        doc.cache_.clear();
        doc.objstm_.clear();
        doc.trailer_ = Object{};
        doc.repair();
    }
    if (doc.trailer_.get("Encrypt") && !doc.trailer_.get("Encrypt")->is_null())
        throw Error(err::PdfEncrypted, "PDF ist verschlüsselt");
    return doc;
}

void Document::read_xref() {
    const size_t tail = bytes_.size() > 4096 ? bytes_.size() - 4096 : 0;
    const size_t sx = bytes_.rfind("startxref");
    if (sx == std::string::npos || sx < tail) fail("startxref fehlt");
    Parser p(bytes_, sx + 9);
    long long off = 0;
    if (!p.read_int(off) || off < 0 || static_cast<size_t>(off) >= bytes_.size()) fail("startxref ungültig");
    std::set<uint64_t> seen;
    read_xref_at(static_cast<uint64_t>(off), seen, 0);
    if (trailer_.is_null()) fail("Trailer fehlt");
}

void Document::read_xref_at(uint64_t offset, std::set<uint64_t>& seen, int depth) {
    if (depth > 64 || !seen.insert(offset).second || offset >= bytes_.size()) return;
    Parser p(bytes_, static_cast<size_t>(offset));
    std::map<int, XrefEntry> local;
    Object dict;
    if (p.take_keyword("xref")) {
        for (;;) {
            if (p.peek_keyword("trailer")) break;
            long long start = 0, count = 0;
            if (!p.read_int(start) || !p.read_int(count) || start < 0 || count < 0 || count > 10000000 ||
                start > 100000000)
                fail("Querverweistabelle fehlerhaft", static_cast<long long>(p.pos()));
            for (long long k = 0; k < count; ++k) {
                long long o = 0, g = 0;
                if (!p.read_int(o) || !p.read_int(g)) fail("Querverweis-Eintrag fehlerhaft", static_cast<long long>(p.pos()));
                const std::string t = p.token();
                const int num = static_cast<int>(start + k);
                XrefEntry e;
                e.type = (t == "n") ? 1 : 0;
                e.offset = static_cast<uint64_t>(std::max<long long>(0, o));
                e.gen = static_cast<int>(g);
                if (e.type == 1 && e.offset == 0) e.type = 0;
                local.emplace(num, e);
            }
        }
        p.take_keyword("trailer");
        dict = p.parse();
        if (!dict.is(Object::Type::Dict)) fail("Trailer ist kein Dictionary");
        if (const Object* xs = dict.get("XRefStm"); xs && xs->is(Object::Type::Int) && xs->i > 0) {
            // Hybrid-Datei: Einträge des Querverweis-Streams ergänzen die Tabelle
            Document* self = this;
            std::map<int, XrefEntry> saved;
            std::swap(saved, self->xref_);
            Object savedTrailer = trailer_;
            read_xref_at(static_cast<uint64_t>(xs->i), seen, depth + 1);
            std::map<int, XrefEntry> fromStream;
            std::swap(fromStream, self->xref_);
            std::swap(saved, self->xref_);
            trailer_ = savedTrailer;
            for (const auto& [num, e] : fromStream) {
                auto it = local.find(num);
                if (it == local.end() || it->second.type == 0) local[num] = e;
            }
        }
    } else {
        // Querverweis-Stream: "n g obj << /Type /XRef … >> stream"
        long long n = 0, g = 0;
        if (!p.read_int(n) || !p.read_int(g) || !p.take_keyword("obj")) fail("Querverweis nicht gefunden", static_cast<long long>(offset));
        Object d = p.parse();
        if (!d.is(Object::Type::Dict) || !p.take_keyword("stream")) fail("Querverweis-Stream fehlerhaft", static_cast<long long>(offset));
        size_t s = p.pos();
        if (s < bytes_.size() && bytes_[s] == '\r') ++s;
        if (s < bytes_.size() && bytes_[s] == '\n') ++s;
        const Object* len = d.get("Length");
        if (!len || !len->is(Object::Type::Int) || len->i < 0 || s + static_cast<size_t>(len->i) > bytes_.size())
            fail("Querverweis-Stream ohne gültige Länge", static_cast<long long>(offset));
        const Object stm = Object::stream(*d.dict, bytes_.substr(s, static_cast<size_t>(len->i)));
        const std::string data = decode(stm);
        const Object* w = d.get("W");
        if (!w || !w->is(Object::Type::Array) || w->arr->size() < 3) fail("Querverweis-Stream ohne /W");
        int widths[3];
        for (int k = 0; k < 3; ++k) {
            const Object& x = (*w->arr)[k];
            widths[k] = x.is(Object::Type::Int) ? static_cast<int>(x.i) : -1;
            if (widths[k] < 0 || widths[k] > 8) fail("Querverweis-Stream: /W ungültig");
        }
        const size_t rec = static_cast<size_t>(widths[0] + widths[1] + widths[2]);
        if (rec == 0) fail("Querverweis-Stream: /W leer");
        std::vector<std::pair<long long, long long>> index;
        if (const Object* ix = d.get("Index"); ix && ix->is(Object::Type::Array)) {
            for (size_t k = 0; k + 1 < ix->arr->size(); k += 2)
                index.emplace_back(static_cast<long long>((*ix->arr)[k].number()),
                                   static_cast<long long>((*ix->arr)[k + 1].number()));
        } else {
            const Object* sz = d.get("Size");
            index.emplace_back(0, sz && sz->is_number() ? static_cast<long long>(sz->number()) : 0);
        }
        size_t pos = 0;
        auto field = [&](int width, uint64_t def) {
            if (width == 0) return def;
            uint64_t v = 0;
            for (int k = 0; k < width; ++k) v = (v << 8) | static_cast<unsigned char>(data[pos++]);
            return v;
        };
        for (const auto& [start, count] : index) {
            for (long long k = 0; k < count; ++k) {
                if (pos + rec > data.size()) break;
                XrefEntry e;
                e.type = static_cast<int>(field(widths[0], 1));
                e.offset = field(widths[1], 0);
                e.gen = static_cast<int>(field(widths[2], 0));
                if (e.type > 2) continue;  // unbekannte Typen zählen als frei/ignoriert
                if (start + k >= 0 && start + k < 0x7FFFFFFF) local.emplace(static_cast<int>(start + k), e);
            }
        }
        dict = d;
    }
    for (const auto& kv : local) xref_.emplace(kv.first, kv.second);  // neuere Abschnitte gewinnen
    if (trailer_.is_null()) {
        trailer_ = Object::dictionary();
        for (const auto& kv : *dict.dict)
            if (kv.first != "Prev" && kv.first != "XRefStm" && kv.first != "W" && kv.first != "Index" &&
                kv.first != "Filter" && kv.first != "DecodeParms" && kv.first != "Length" && kv.first != "Type")
                trailer_.set(kv.first, kv.second);
    } else {
        for (const char* k : {"Root", "Info", "ID", "Encrypt"})
            if (!trailer_.get(k) && dict.get(k)) trailer_.set(k, *dict.get(k));
    }
    if (const Object* prev = dict.get("Prev"); prev && prev->is_number() && prev->number() >= 0)
        read_xref_at(static_cast<uint64_t>(prev->number()), seen, depth + 1);
}

void Document::repair() {
    repaired_ = true;
    // Alle "n g obj" suchen; spätere Definitionen gewinnen
    const std::string& d = bytes_;
    for (size_t p = d.find("obj"); p != std::string::npos; p = d.find("obj", p + 3)) {
        if (p + 3 < d.size() && is_regular(static_cast<unsigned char>(d[p + 3]))) continue;  // "objekt"
        size_t q = p;
        while (q > 0 && is_ws(static_cast<unsigned char>(d[q - 1]))) --q;
        size_t gEnd = q;
        while (q > 0 && std::isdigit(static_cast<unsigned char>(d[q - 1]))) --q;
        if (q == gEnd) continue;
        const size_t gStart = q;
        while (q > 0 && is_ws(static_cast<unsigned char>(d[q - 1]))) --q;
        size_t nEnd = q;
        while (q > 0 && std::isdigit(static_cast<unsigned char>(d[q - 1]))) --q;
        if (q == nEnd || nEnd - q > 9 || gEnd - gStart > 5) continue;
        if (q > 0 && is_regular(static_cast<unsigned char>(d[q - 1]))) continue;
        XrefEntry e;
        e.type = 1;
        e.offset = q;
        e.gen = std::atoi(d.substr(gStart, gEnd - gStart).c_str());
        xref_[std::atoi(d.substr(q, nEnd - q).c_str())] = e;
    }
    // Objekt-Streams: enthaltene Objekte nachtragen
    std::vector<int> streams;
    for (const auto& [num, e] : xref_) streams.push_back(num);
    for (int num : streams) {
        Object o;
        try { o = object({num, xref_[num].gen}); } catch (const Error&) { continue; }
        if (!o.is(Object::Type::Stream)) continue;
        const Object* t = o.get("Type");
        if (!t || !t->is_name("ObjStm")) continue;
        try {
            const std::string data = decode(o);
            Parser p(data, 0);
            const Object* n = o.get("N");
            const long long count = n && n->is_number() ? static_cast<long long>(n->number()) : 0;
            for (long long k = 0; k < count && k < 1000000; ++k) {
                long long objNum = 0, off = 0;
                if (!p.read_int(objNum) || !p.read_int(off)) break;
                if (!xref_.count(static_cast<int>(objNum))) {
                    XrefEntry e;
                    e.type = 2;
                    e.offset = static_cast<uint64_t>(num);
                    e.gen = static_cast<int>(k);
                    xref_[static_cast<int>(objNum)] = e;
                }
            }
        } catch (const Error&) {}
    }
    // Trailer: letzter mit /Root, sonst Katalog suchen
    for (size_t p = d.rfind("trailer"); p != std::string::npos; p = p ? d.rfind("trailer", p - 1) : std::string::npos) {
        try {
            Parser ps(d, p + 7);
            Object t = ps.parse();
            if (t.is(Object::Type::Dict) && t.get("Root")) { trailer_ = t; break; }
        } catch (const Error&) {}
        if (p == 0) break;
    }
    if (trailer_.is_null()) {
        for (const auto& [num, e] : xref_) {
            Object o;
            try { o = object({num, e.type == 1 ? e.gen : 0}); } catch (const Error&) { continue; }
            if (o.is(Object::Type::Dict) && o.get("Type") && o.get("Type")->is_name("Catalog")) {
                trailer_ = Object::dictionary({{"Root", Object::reference({num, e.type == 1 ? e.gen : 0})}});
            }
            if ((o.is(Object::Type::Stream) || o.is(Object::Type::Dict)) && o.get("Type") &&
                o.get("Type")->is_name("XRef") && o.get("Root")) {
                trailer_ = Object::dictionary({{"Root", *o.get("Root")}});
                if (o.get("Info")) trailer_.set("Info", *o.get("Info"));
                if (o.get("ID")) trailer_.set("ID", *o.get("ID"));
                if (o.get("Encrypt")) trailer_.set("Encrypt", *o.get("Encrypt"));
            }
        }
    }
    if (trailer_.is_null() || !catalog().is(Object::Type::Dict)) throw Error(err::PdfParseError, "PDF nicht lesbar (kein Katalog)");
}

Object Document::object(Ref r) const {
    auto c = cache_.find(r.num);
    if (c != cache_.end()) return c->second;
    Object o = load(r.num);
    cache_[r.num] = o;
    return o;
}

Object Document::load(int num) const {
    auto it = xref_.find(num);
    if (it == xref_.end() || it->second.type == 0) return Object::null();
    const XrefEntry& e = it->second;
    if (e.type == 2) return load_from_objstm(static_cast<int>(e.offset), e.gen, num);
    if (e.offset >= bytes_.size()) return Object::null();
    // Schutz gegen Zyklen (Länge eines Streams verweist auf sich selbst)
    cache_[num] = Object::null();
    Parser p(bytes_, static_cast<size_t>(e.offset));
    long long n = 0, g = 0;
    if (!p.read_int(n) || !p.read_int(g) || n != num || !p.take_keyword("obj")) {
        // Querverweis zeigt daneben (häufig bei nachbearbeiteten Dateien): Objekt in der Datei suchen
        const std::string pat = std::to_string(num) + " " + std::to_string(e.gen) + " obj";
        size_t found = std::string::npos;
        for (size_t q = bytes_.find(pat); q != std::string::npos; q = bytes_.find(pat, q + 1))
            if (q == 0 || !is_regular(static_cast<unsigned char>(bytes_[q - 1]))) found = q;
        if (found == std::string::npos) {
            cache_.erase(num);
            throw Error(err::PdfParseError, "Objekt " + std::to_string(num) + " nicht an der angegebenen Stelle",
                        json::object({{"offset", json::number(static_cast<long long>(e.offset))}}));
        }
        p.seek(found);
        p.read_int(n);
        p.read_int(g);
        p.take_keyword("obj");
    }
    Object o = p.parse();
    if (o.is(Object::Type::Dict) && p.take_keyword("stream")) {
        size_t s = p.pos();
        if (s < bytes_.size() && bytes_[s] == '\r') ++s;
        if (s < bytes_.size() && bytes_[s] == '\n') ++s;
        long long len = -1;
        if (const Object* l = o.get("Length")) {
            if (l->is(Object::Type::Int)) len = l->i;
            else if (l->is(Object::Type::Ref) && l->ref.num != num) {
                const Object lv = object(l->ref);
                if (lv.is(Object::Type::Int)) len = lv.i;
            }
        }
        bool ok = len >= 0 && s + static_cast<size_t>(len) <= bytes_.size();
        if (ok) {
            Parser after(bytes_, s + static_cast<size_t>(len));
            ok = after.peek_keyword("endstream");
        }
        if (!ok) {  // Länge falsch: bis "endstream" lesen
            const size_t end = bytes_.find("endstream", s);
            if (end == std::string::npos) {
                cache_.erase(num);
                throw Error(err::PdfParseError, "Stream ohne endstream (Objekt " + std::to_string(num) + ")");
            }
            size_t stop = end;
            if (stop > s && bytes_[stop - 1] == '\n') --stop;
            if (stop > s && bytes_[stop - 1] == '\r') --stop;
            len = static_cast<long long>(stop - s);
        }
        o = Object::stream(*o.dict, bytes_.substr(s, static_cast<size_t>(len)));
    }
    cache_.erase(num);
    return o;
}

Object Document::load_from_objstm(int stmNum, int index, int num) const {
    auto it = objstm_.find(stmNum);
    if (it == objstm_.end()) {
        auto xe = xref_.find(stmNum);
        if (xe == xref_.end() || xe->second.type != 1) return Object::null();
        const Object stm = object({stmNum, xe->second.gen});
        if (!stm.is(Object::Type::Stream)) return Object::null();
        std::string data = decode(stm);
        const Object* n = stm.get("N");
        const Object* first = stm.get("First");
        const long long count = n && n->is_number() ? static_cast<long long>(n->number()) : 0;
        const long long firstOff = first && first->is_number() ? static_cast<long long>(first->number()) : 0;
        std::vector<std::pair<int, size_t>> entries;
        Parser p(data, 0);
        for (long long k = 0; k < count && k < 1000000; ++k) {
            long long objNum = 0, off = 0;
            if (!p.read_int(objNum) || !p.read_int(off) || off < 0) break;
            entries.emplace_back(static_cast<int>(objNum), static_cast<size_t>(firstOff + off));
        }
        it = objstm_.emplace(stmNum, std::make_pair(std::move(data), std::move(entries))).first;
    }
    const auto& [data, entries] = it->second;
    size_t off = std::string::npos;
    if (index >= 0 && static_cast<size_t>(index) < entries.size() && entries[index].first == num) off = entries[index].second;
    else
        for (const auto& e : entries)
            if (e.first == num) { off = e.second; break; }
    if (off == std::string::npos || off >= data.size()) return Object::null();
    Parser p(data, off);
    return p.parse();
}

Object Document::resolve(const Object& o) const {
    Object cur = o;
    for (int k = 0; k < 32 && cur.is(Object::Type::Ref); ++k) cur = object(cur.ref);
    if (cur.is(Object::Type::Ref)) return Object::null();
    return cur;
}

Object Document::catalog() const {
    const Object* r = trailer_.get("Root");
    return r ? resolve(*r) : Object::null();
}

Object Document::info() const {
    const Object* r = trailer_.get("Info");
    if (!r) return Object::null();
    Object i = resolve(*r);
    return i.is(Object::Type::Dict) ? i : Object::null();
}

std::string Document::decode(const Object& stream) const {
    if (!stream.is(Object::Type::Stream)) throw Error(err::PdfParseError, "Kein Stream");
    std::string data = *stream.data;
    const Object filter = resolve(stream.get("Filter") ? *stream.get("Filter") : Object::null());
    const Object parms = resolve(stream.get("DecodeParms") ? *stream.get("DecodeParms") : Object::null());
    std::vector<std::string> filters;
    std::vector<Object> parmList;
    if (filter.is(Object::Type::Name)) {
        filters.push_back(filter.s);
        parmList.push_back(parms);
    } else if (filter.is(Object::Type::Array)) {
        for (size_t k = 0; k < filter.arr->size(); ++k) {
            const Object f = resolve((*filter.arr)[k]);
            if (!f.is(Object::Type::Name)) continue;
            filters.push_back(f.s);
            parmList.push_back(parms.is(Object::Type::Array) && k < parms.arr->size() ? resolve((*parms.arr)[k])
                                                                                       : Object::null());
        }
    }
    for (size_t k = 0; k < filters.size(); ++k) {
        const std::string& f = filters[k];
        const Object* p = parmList[k].is(Object::Type::Dict) ? &parmList[k] : nullptr;
        if (f == "FlateDecode" || f == "Fl") data = predict(inflate(data), p);
        else if (f == "LZWDecode" || f == "LZW") {
            const Object* ec = p ? p->get("EarlyChange") : nullptr;
            data = predict(lzw(data, !(ec && ec->is_number() && ec->number() == 0)), p);
        } else if (f == "ASCIIHexDecode" || f == "AHx") data = ascii_hex(data);
        else if (f == "ASCII85Decode" || f == "A85") data = ascii85(data);
        else if (f == "RunLengthDecode" || f == "RL") data = run_length(data);
        else if (f == "Crypt") continue;
        else throw Error(err::PdfUnsupported, "Filter wird nicht entpackt: " + f);
        check_size(data.size());
    }
    return data;
}

int Document::page_count() const {
    const Object cat = catalog();
    const Object pages = resolve(cat.get("Pages") ? *cat.get("Pages") : Object::null());
    const Object* c = pages.get("Count");
    return c && c->is_number() ? static_cast<int>(c->number()) : 0;
}

std::set<int> Document::object_numbers() const {
    std::set<int> s;
    for (const auto& [num, e] : xref_)
        if (e.type != 0) s.insert(num);
    return s;
}

int Document::max_object_number() const {
    int m = 0;
    for (const auto& [num, e] : xref_) m = std::max(m, num);
    return m;
}

// ===================================================================================== Schreiben
namespace {

std::string fmt_real(double v) {
    if (!std::isfinite(v)) return "0";
    char b[64];
    std::snprintf(b, sizeof b, "%.6f", v);
    std::string s = b;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0" || s.empty()) s = "0";
    return s;
}

void serialize_to(const Object& o, std::string& out) {
    switch (o.type) {
        case Object::Type::Null: out += "null"; break;
        case Object::Type::Bool: out += o.b ? "true" : "false"; break;
        case Object::Type::Int: out += std::to_string(o.i); break;
        case Object::Type::Real: out += fmt_real(o.r); break;
        case Object::Type::String: {
            bool printable = !o.hex;
            for (unsigned char c : o.s)
                if (c < 0x20 || c > 0x7E) { printable = false; break; }
            if (printable) {
                out += '(';
                for (char c : o.s) {
                    if (c == '(' || c == ')' || c == '\\') out += '\\';
                    out += c;
                }
                out += ')';
            } else {
                static const char* hx = "0123456789ABCDEF";
                out += '<';
                for (unsigned char c : o.s) { out += hx[c >> 4]; out += hx[c & 15]; }
                out += '>';
            }
            break;
        }
        case Object::Type::Name: {
            out += '/';
            static const char* hx = "0123456789ABCDEF";
            for (unsigned char c : o.s) {
                if (c <= 0x20 || c >= 0x7F || c == '#' || is_delim(c)) {
                    out += '#'; out += hx[c >> 4]; out += hx[c & 15];
                } else {
                    out += static_cast<char>(c);
                }
            }
            break;
        }
        case Object::Type::Array: {
            out += '[';
            bool first = true;
            for (const Object& x : *o.arr) {
                if (!first) out += ' ';
                first = false;
                serialize_to(x, out);
            }
            out += ']';
            break;
        }
        case Object::Type::Dict:
        case Object::Type::Stream: {
            out += "<<";
            for (const auto& [k, v] : *o.dict) {
                if (o.type == Object::Type::Stream && k == "Length") continue;
                serialize_to(Object::name(k), out);
                out += ' ';
                serialize_to(v, out);
            }
            if (o.type == Object::Type::Stream) out += "/Length " + std::to_string(o.data ? o.data->size() : 0);
            out += ">>";
            if (o.type == Object::Type::Stream) {
                out += "\nstream\n";
                if (o.data) out += *o.data;
                out += "\nendstream";
            }
            break;
        }
        case Object::Type::Ref: out += std::to_string(o.ref.num) + " " + std::to_string(o.ref.gen) + " R"; break;
    }
}

void collect_refs(const Object& o, std::vector<Ref>& refs, int depth) {
    if (depth > 200) return;
    switch (o.type) {
        case Object::Type::Ref: refs.push_back(o.ref); break;
        case Object::Type::Array:
            for (const Object& x : *o.arr) collect_refs(x, refs, depth + 1);
            break;
        case Object::Type::Dict:
        case Object::Type::Stream:
            for (const auto& [k, v] : *o.dict)
                if (!(o.type == Object::Type::Stream && k == "Length")) collect_refs(v, refs, depth + 1);
            break;
        default: break;
    }
}

}  // namespace

std::string serialize(const Object& o) {
    std::string s;
    serialize_to(o, s);
    return s;
}

std::map<int, Object> Document::reachable(const std::map<int, Object>& changes, const Object& trailer) const {
    std::map<int, Object> out;
    std::vector<Ref> todo;
    for (const char* k : {"Root", "Info"})
        if (const Object* r = trailer.get(k)) collect_refs(*r, todo, 0);
    std::set<int> seen;
    while (!todo.empty()) {
        const Ref r = todo.back();
        todo.pop_back();
        if (!seen.insert(r.num).second) continue;
        Object o;
        auto ch = changes.find(r.num);
        if (ch != changes.end()) o = ch->second;
        else {
            auto xe = xref_.find(r.num);
            if (xe == xref_.end() || xe->second.type == 0) continue;
            o = object({r.num, 0});
        }
        if (o.is_null()) continue;
        if (o.is(Object::Type::Stream)) {
            const Object* t = o.get("Type");
            if (t && (t->is_name("XRef") || t->is_name("ObjStm"))) continue;
        }
        collect_refs(o, todo, 0);
        out.emplace(r.num, std::move(o));
    }
    return out;
}

std::string Document::write(const std::map<int, Object>& changes, const Object& newTrailer,
                            const std::string& version) const {
    // Erreichbare Objekte sammeln
    std::map<int, std::pair<int, Object>> objs;  // num → (gen, Objekt)
    std::vector<Ref> todo;
    for (const char* k : {"Root", "Info"})
        if (const Object* r = newTrailer.get(k)) collect_refs(*r, todo, 0);
    while (!todo.empty()) {
        const Ref r = todo.back();
        todo.pop_back();
        if (objs.count(r.num)) continue;
        Object o;
        int gen = 0;
        auto ch = changes.find(r.num);
        if (ch != changes.end()) {
            o = ch->second;
            auto xe = xref_.find(r.num);
            if (xe != xref_.end() && xe->second.type == 1) gen = xe->second.gen;
        } else {
            auto xe = xref_.find(r.num);
            if (xe == xref_.end() || xe->second.type == 0) continue;
            o = object({r.num, 0});
            if (xe->second.type == 1) gen = xe->second.gen;
        }
        if (o.is_null()) continue;
        if (o.is(Object::Type::Stream)) {
            const Object* t = o.get("Type");
            if (t && (t->is_name("XRef") || t->is_name("ObjStm"))) continue;
        }
        collect_refs(o, todo, 0);
        objs.emplace(r.num, std::make_pair(gen, std::move(o)));
    }
    std::string out = "%PDF-" + version + "\n%\xE2\xE3\xCF\xD3\n";
    std::map<int, std::pair<size_t, int>> offsets;
    int maxNum = 0;
    for (const auto& [num, go] : objs) {
        offsets[num] = {out.size(), go.first};
        out += std::to_string(num) + " " + std::to_string(go.first) + " obj\n";
        serialize_to(go.second, out);
        out += "\nendobj\n";
        maxNum = std::max(maxNum, num);
    }
    const size_t xrefPos = out.size();
    const int size = maxNum + 1;
    out += "xref\n0 " + std::to_string(size) + "\n";
    // Freie Einträge als verkettete Liste
    std::vector<int> freeNums;
    for (int n = 1; n < size; ++n)
        if (!offsets.count(n)) freeNums.push_back(n);
    char line[32];
    std::snprintf(line, sizeof line, "%010d 65535 f\r\n", freeNums.empty() ? 0 : freeNums.front());
    out += line;
    size_t fi = 0;
    for (int n = 1; n < size; ++n) {
        auto it = offsets.find(n);
        if (it != offsets.end()) {
            std::snprintf(line, sizeof line, "%010llu %05d n\r\n", static_cast<unsigned long long>(it->second.first),
                          it->second.second);
        } else {
            const int next = fi + 1 < freeNums.size() ? freeNums[fi + 1] : 0;
            ++fi;
            std::snprintf(line, sizeof line, "%010d 00001 f\r\n", next);
        }
        out += line;
    }
    Object t = Object::dictionary({{"Size", Object::integer(size)}});
    for (const char* k : {"Root", "Info", "ID"})
        if (const Object* v = newTrailer.get(k)) t.set(k, *v);
    out += "trailer\n" + serialize(t) + "\nstartxref\n" + std::to_string(xrefPos) + "\n%%EOF\n";
    return out;
}

// ===================================================================================== Anhänge
namespace {

void fill_from_filespec(const Document& doc, const Object& fsObj, Attachment& a) {
    const Object fs = doc.resolve(fsObj);
    if (fs.is(Object::Type::String)) {  // Dateiname ohne eingebettete Daten
        a.filename = text_to_utf8(fs.s);
        return;
    }
    if (!fs.is(Object::Type::Dict)) return;
    auto str = [&](const char* k) {
        const Object* v = fs.get(k);
        if (!v) return std::string{};
        const Object r = doc.resolve(*v);
        return r.is(Object::Type::String) ? text_to_utf8(r.s) : std::string{};
    };
    a.filename = str("UF");
    if (a.filename.empty()) a.filename = str("F");
    if (a.filename.empty()) a.filename = str("Unix");
    if (a.filename.empty()) a.filename = str("DOS");
    a.description = str("Desc");
    if (const Object* rel = fs.get("AFRelationship")) {
        const Object r = doc.resolve(*rel);
        if (r.is(Object::Type::Name)) a.relationship = r.s;
    }
    const Object ef = doc.resolve(fs.get("EF") ? *fs.get("EF") : Object::null());
    if (ef.is(Object::Type::Dict)) {
        for (const char* k : {"UF", "F", "Unix", "DOS", "Mac"}) {
            if (const Object* s = ef.get(k)) {
                const Object stm = doc.resolve(*s);
                if (stm.is(Object::Type::Stream)) { a.stream = stm; break; }
            }
        }
    }
    if (a.stream.is(Object::Type::Stream)) {
        if (const Object* st = a.stream.get("Subtype")) {
            const Object r = doc.resolve(*st);
            if (r.is(Object::Type::Name)) a.mimeType = r.s;
        }
        const Object params = doc.resolve(a.stream.get("Params") ? *a.stream.get("Params") : Object::null());
        if (params.is(Object::Type::Dict)) {
            if (const Object* sz = params.get("Size")) {
                const Object r = doc.resolve(*sz);
                if (r.is_number()) a.size = static_cast<long long>(r.number());
            }
            if (const Object* md = params.get("ModDate")) {
                const Object r = doc.resolve(*md);
                if (r.is(Object::Type::String)) a.modDate = date_to_iso(r.s);
            }
        }
    }
}

void walk_names(const Document& doc, const Object& nodeObj, int depth, std::set<int>& seen,
                std::vector<std::pair<std::string, Object>>& out) {
    if (depth > 32) return;
    if (nodeObj.is(Object::Type::Ref) && !seen.insert(nodeObj.ref.num).second) return;
    const Object node = doc.resolve(nodeObj);
    if (!node.is(Object::Type::Dict)) return;
    const Object names = doc.resolve(node.get("Names") ? *node.get("Names") : Object::null());
    if (names.is(Object::Type::Array)) {
        for (size_t k = 0; k + 1 < names.arr->size(); k += 2) {
            const Object key = doc.resolve((*names.arr)[k]);
            out.emplace_back(key.is(Object::Type::String) ? text_to_utf8(key.s) : std::string{}, (*names.arr)[k + 1]);
        }
    }
    const Object kids = doc.resolve(node.get("Kids") ? *node.get("Kids") : Object::null());
    if (kids.is(Object::Type::Array))
        for (const Object& kid : *kids.arr) walk_names(doc, kid, depth + 1, seen, out);
}

void walk_pages(const Document& doc, const Object& nodeObj, int depth, std::set<int>& seen,
                const std::function<void(const Object&)>& page) {
    if (depth > 64) return;
    if (nodeObj.is(Object::Type::Ref) && !seen.insert(nodeObj.ref.num).second) return;
    const Object node = doc.resolve(nodeObj);
    if (!node.is(Object::Type::Dict)) return;
    const Object kids = doc.resolve(node.get("Kids") ? *node.get("Kids") : Object::null());
    if (kids.is(Object::Type::Array)) {
        for (const Object& kid : *kids.arr) walk_pages(doc, kid, depth + 1, seen, page);
    } else {
        page(node);
    }
}

}  // namespace

std::vector<Attachment> attachments(const Document& doc) {
    std::vector<Attachment> out;
    std::set<int> fsRefs;
    const Object cat = doc.catalog();
    const Object names = doc.resolve(cat.get("Names") ? *cat.get("Names") : Object::null());
    if (names.is(Object::Type::Dict) && names.get("EmbeddedFiles")) {
        std::vector<std::pair<std::string, Object>> entries;
        std::set<int> seen;
        walk_names(doc, *names.get("EmbeddedFiles"), 0, seen, entries);
        for (const auto& [key, fs] : entries) {
            Attachment a;
            a.name = key;
            a.inNameTree = true;
            fill_from_filespec(doc, fs, a);
            if (a.name.empty()) a.name = a.filename;
            if (fs.is(Object::Type::Ref)) fsRefs.insert(fs.ref.num);
            out.push_back(std::move(a));
        }
    }
    const Object af = doc.resolve(cat.get("AF") ? *cat.get("AF") : Object::null());
    if (af.is(Object::Type::Array)) {
        for (const Object& fs : *af.arr) {
            if (fs.is(Object::Type::Ref) && fsRefs.count(fs.ref.num)) {
                // im Namensbaum schon enthalten: nur markieren
                // (gleiche Filespec-Referenz)
                continue;
            }
            Attachment a;
            a.inAF = true;
            fill_from_filespec(doc, fs, a);
            a.name = a.filename;
            if (fs.is(Object::Type::Ref)) fsRefs.insert(fs.ref.num);
            out.push_back(std::move(a));
        }
        // Markierung für Einträge im Namensbaum
        std::set<int> afRefs;
        for (const Object& fs : *af.arr)
            if (fs.is(Object::Type::Ref)) afRefs.insert(fs.ref.num);
        if (names.is(Object::Type::Dict) && names.get("EmbeddedFiles")) {
            std::vector<std::pair<std::string, Object>> entries;
            std::set<int> seen;
            walk_names(doc, *names.get("EmbeddedFiles"), 0, seen, entries);
            for (size_t k = 0; k < entries.size() && k < out.size(); ++k)
                if (entries[k].second.is(Object::Type::Ref) && afRefs.count(entries[k].second.ref.num)) out[k].inAF = true;
        }
    }
    std::set<int> seenPages;
    walk_pages(doc, cat.get("Pages") ? *cat.get("Pages") : Object::null(), 0, seenPages, [&](const Object& page) {
        const Object annots = doc.resolve(page.get("Annots") ? *page.get("Annots") : Object::null());
        if (!annots.is(Object::Type::Array)) return;
        for (const Object& an : *annots.arr) {
            const Object a = doc.resolve(an);
            if (!a.is(Object::Type::Dict) || !a.get("Subtype") || !a.get("Subtype")->is_name("FileAttachment")) continue;
            const Object* fs = a.get("FS");
            if (!fs || (fs->is(Object::Type::Ref) && fsRefs.count(fs->ref.num))) continue;
            Attachment at;
            fill_from_filespec(doc, *fs, at);
            at.name = at.filename;
            if (fs->is(Object::Type::Ref)) fsRefs.insert(fs->ref.num);
            out.push_back(std::move(at));
        }
    });
    return out;
}

// ===================================================================================== Inhaltsströme
void scan_content(const std::string& d,
                  const std::function<void(const std::string&, const std::vector<Object>&)>& fn) {
    Parser p(d, 0);
    std::vector<Object> operands;
    for (;;) {
        p.skip_ws();
        if (p.eof()) break;
        const unsigned char c = static_cast<unsigned char>(d[p.pos()]);
        if (operands.size() >= 4096) fail("Inhaltsstrom: zu viele Operanden", static_cast<long long>(p.pos()));
        if (c == '/' || c == '(' || c == '<' || c == '[') {
            operands.push_back(p.parse());
            continue;
        }
        if (!is_regular(c)) {  // einzelnes ")", ">", "]", "{", "}" (defekter Erzeuger): überspringen
            p.seek(p.pos() + 1);
            continue;
        }
        const std::string t = p.token();
        // Zahl nach ISO 32000-1, 7.3.3 (Inhaltsströme enthalten keine Referenzen); alles andere ist ein Operator
        {
            size_t k = (t[0] == '+' || t[0] == '-') ? 1 : 0, digits = 0, dots = 0;
            for (; k < t.size(); ++k) {
                if (t[k] >= '0' && t[k] <= '9') ++digits;
                else if (t[k] == '.') ++dots;
                else break;
            }
            if (k == t.size() && digits > 0 && dots <= 1) {
                if (dots == 0 && t.size() < 18) operands.push_back(Object::integer(std::strtoll(t.c_str(), nullptr, 10)));
                else operands.push_back(Object::real(std::strtod(t.c_str(), nullptr)));
                continue;
            }
        }
        if (t == "true" || t == "false") { operands.push_back(Object::boolean(t == "true")); continue; }
        if (t == "null") { operands.push_back(Object::null()); continue; }
        if (t == "BI") {
            Dict dict;
            for (;;) {
                p.skip_ws();
                if (p.eof()) fail("Inline-Bild ohne ID", static_cast<long long>(p.pos()));
                if (d[p.pos()] == '/') {
                    Object k = p.parse();
                    Object v = p.parse();
                    dict.emplace_back(k.s, std::move(v));
                    continue;
                }
                const std::string t2 = p.token();
                if (t2 == "ID") break;
                if (t2.empty()) p.seek(p.pos() + 1);
                else fail("Inline-Bild: unerwartetes " + t2.substr(0, 16), static_cast<long long>(p.pos()));
            }
            // Nach ID ein Leerzeichen, dann die Bilddaten bis "EI" (mit Leerraum davor und Klartext dahinter)
            size_t q = p.pos();
            if (q < d.size() && is_ws(static_cast<unsigned char>(d[q]))) ++q;
            size_t e = q;
            for (;;) {
                e = d.find("EI", e);
                if (e == std::string::npos) fail("Inline-Bild ohne EI", static_cast<long long>(q));
                const bool before = e > q && is_ws(static_cast<unsigned char>(d[e - 1]));
                const bool after = e + 2 >= d.size() || !is_regular(static_cast<unsigned char>(d[e + 2]));
                bool text = true;  // dahinter folgen Operatoren, keine Binärdaten
                for (size_t k = e + 2; k < d.size() && k < e + 34; ++k) {
                    const unsigned char b = static_cast<unsigned char>(d[k]);
                    if (b > 126 || (b < 32 && !is_ws(b))) { text = false; break; }
                }
                if (before && after && text) break;
                e += 2;
            }
            p.seek(e + 2);
            fn("BI", {Object::dictionary(std::move(dict))});
            operands.clear();
            continue;
        }
        fn(t, operands);
        operands.clear();
    }
}

}  // namespace gfm::pdf
