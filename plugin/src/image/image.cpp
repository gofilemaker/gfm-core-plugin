// gFM Core – Bilder im Speicher: Geometrie, Skalieren, Drehen, Überlagern (plattformunabhängig)
#include "image/image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "util/util.h"

namespace gfm::image {

Bitmap::Bitmap(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) : width(w), height(h) {
    if (w <= 0 || h <= 0) {
        width = height = 0;
        return;
    }
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = r;
        rgba[i + 1] = g;
        rgba[i + 2] = b;
        rgba[i + 3] = a;
    }
}

bool Bitmap::opaque() const {
    for (size_t i = 3; i < rgba.size(); i += 4)
        if (rgba[i] != 255) return false;
    return true;
}

// ============================================================================ Geometrie
namespace {

[[noreturn]] void bad_geometry(const std::string& g, const std::string& why) {
    throw Error(err::InvalidParameter, "Geometrie nicht lesbar: " + why,
                json::object({{"geometry", json::quote(g)}}));
}

long round_half_up(double v) { return static_cast<long>(std::floor(v + 0.5)); }

}  // namespace

std::pair<int, int> geometry_size(int width, int height, const std::string& geometry) {
    if (width <= 0 || height <= 0) throw Error(err::InvalidParameter, "Bild hat keine Größe");
    bool percent = false, exact = false, shrinkOnly = false, enlargeOnly = false, fill = false;
    std::string core;
    for (char c : geometry) {
        switch (c) {
            case '%': percent = true; break;
            case '!': exact = true; break;
            case '>': shrinkOnly = true; break;
            case '<': enlargeOnly = true; break;
            case '^': fill = true; break;
            case ' ': case '\t': break;
            case '@': bad_geometry(geometry, "Flächenangabe (@) wird nicht unterstützt");
            default: core += c;
        }
    }
    if (core.empty()) bad_geometry(geometry, "leer");
    const size_t xpos = core.find_first_of("xX");
    const std::string ws = xpos == std::string::npos ? core : core.substr(0, xpos);
    const std::string hs = xpos == std::string::npos ? std::string() : core.substr(xpos + 1);
    auto parse = [&](const std::string& s, double& out) -> bool {
        if (s.empty()) return false;
        std::string t = s;
        std::replace(t.begin(), t.end(), ',', '.');  // deutsche Schreibweise "33,3%"
        char* end = nullptr;
        out = std::strtod(t.c_str(), &end);
        if (!end || *end != '\0' || !(out >= 0) || !std::isfinite(out)) bad_geometry(geometry, "keine Zahl: " + s);
        return true;
    };
    double gw = 0, gh = 0;
    const bool hasW = parse(ws, gw);
    const bool hasH = parse(hs, gh);
    if (!hasW && !hasH) bad_geometry(geometry, "weder Breite noch Höhe");

    long nw = width, nh = height;
    if (percent) {
        const double px = hasW ? gw : gh;
        const double py = hasH ? gh : gw;
        nw = round_half_up(width * px / 100.0);
        nh = round_half_up(height * py / 100.0);
    } else if (exact && hasW && hasH) {
        nw = round_half_up(gw);
        nh = round_half_up(gh);
    } else {
        double f;
        if (hasW && hasH) {
            const double fx = gw / width, fy = gh / height;
            f = fill ? std::max(fx, fy) : std::min(fx, fy);
        } else if (hasW) {
            f = gw / width;
        } else {
            f = gh / height;
        }
        nw = round_half_up(width * f);
        nh = round_half_up(height * f);
        if (hasW && !hasH) nw = round_half_up(gw);
        if (hasH && !hasW) nh = round_half_up(gh);
        if (shrinkOnly) {
            const bool larger = (hasW && width > gw) || (hasH && height > gh);
            if (!larger) { nw = width; nh = height; }
        }
        if (enlargeOnly) {
            const bool smaller = (!hasW || width < gw) && (!hasH || height < gh);
            if (!smaller) { nw = width; nh = height; }
        }
    }
    nw = std::max(1L, nw);
    nh = std::max(1L, nh);
    if (nw > 32767 || nh > 32767)
        throw Error(err::ImageTooLarge, "Zielgröße über 32767 Pixel",
                    json::object({{"width", json::number(nw)}, {"height", json::number(nh)}}));
    return {static_cast<int>(nw), static_cast<int>(nh)};
}

// ============================================================================ Skalieren
namespace {

struct Contribution {
    int index;
    double weight;
};

// Für jede Zielzelle die überdeckten Quellpixel mit ihrem Flächenanteil (Summe der Gewichte = 1).
std::vector<std::vector<Contribution>> area_weights(int src, int dst) {
    std::vector<std::vector<Contribution>> out(dst);
    const double ratio = static_cast<double>(src) / dst;
    for (int i = 0; i < dst; ++i) {
        const double a = i * ratio, b = (i + 1) * ratio;
        int first = static_cast<int>(std::floor(a));
        int last = static_cast<int>(std::ceil(b)) - 1;
        first = std::clamp(first, 0, src - 1);
        last = std::clamp(last, 0, src - 1);
        double sum = 0;
        for (int s = first; s <= last; ++s) {
            const double w = std::min<double>(b, s + 1) - std::max<double>(a, s);
            if (w > 1e-12) {
                out[i].push_back({s, w});
                sum += w;
            }
        }
        if (out[i].empty()) {
            out[i].push_back({first, 1.0});
            sum = 1;
        }
        for (auto& c : out[i]) c.weight /= sum;
    }
    return out;
}

// Wie GraphicsMagick ScaleImage (MBS GMImage.Scale): Ergebnis abgeschnitten, nicht gerundet. Das
// kleine Epsilon fängt Gleitkommafehler ab, damit ein exakter Mittelwert n nicht zu n−1 wird.
uint8_t truncate_channel(double v) {
    return static_cast<uint8_t>(std::clamp(std::floor(v + 1e-4), 0.0, 255.0));
}

}  // namespace

Bitmap scale(const Bitmap& src, int width, int height) {
    if (src.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
    if (width <= 0 || height <= 0) throw Error(err::InvalidParameter, "Zielgröße muss positiv sein");
    if (width == src.width && height == src.height) return src;
    const auto wx = area_weights(src.width, width);
    const auto wy = area_weights(src.height, height);

    // Quelle vormultipliziert (Alpha 0…1); bei deckenden Bildern ändert das nichts.
    std::vector<double> pre(static_cast<size_t>(src.width) * src.height * 4);
    for (size_t i = 0; i < pre.size(); i += 4) {
        const double a = src.rgba[i + 3] / 255.0;
        pre[i] = src.rgba[i] * a;
        pre[i + 1] = src.rgba[i + 1] * a;
        pre[i + 2] = src.rgba[i + 2] * a;
        pre[i + 3] = a;
    }
    // waagerecht
    std::vector<double> tmp(static_cast<size_t>(width) * src.height * 4, 0.0);
    for (int y = 0; y < src.height; ++y) {
        const double* row = &pre[static_cast<size_t>(y) * src.width * 4];
        double* out = &tmp[static_cast<size_t>(y) * width * 4];
        for (int x = 0; x < width; ++x) {
            double acc[4] = {0, 0, 0, 0};
            for (const auto& c : wx[x]) {
                const double* p = row + static_cast<size_t>(c.index) * 4;
                for (int k = 0; k < 4; ++k) acc[k] += p[k] * c.weight;
            }
            for (int k = 0; k < 4; ++k) out[x * 4 + k] = acc[k];
        }
    }
    // senkrecht
    Bitmap dst(width, height, 0, 0, 0, 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            double acc[4] = {0, 0, 0, 0};
            for (const auto& c : wy[y]) {
                const double* p = &tmp[(static_cast<size_t>(c.index) * width + x) * 4];
                for (int k = 0; k < 4; ++k) acc[k] += p[k] * c.weight;
            }
            uint8_t* o = dst.px(x, y);
            const double a = acc[3];
            if (a <= 1e-9) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            for (int k = 0; k < 3; ++k) o[k] = truncate_channel(acc[k] / a);
            o[3] = truncate_channel(a * 255.0);
        }
    }
    return dst;
}

// ============================================================================ Drehen
Bitmap rotate(const Bitmap& src, int degrees) {
    if (src.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
    int d = degrees % 360;
    if (d < 0) d += 360;
    if (d % 90 != 0)
        throw Error(err::InvalidParameter, "Nur Vielfache von 90 Grad werden unterstützt",
                    json::object({{"degrees", json::number(degrees)}}));
    if (d == 0) return src;
    const int w = src.width, h = src.height;
    Bitmap dst(d == 180 ? w : h, d == 180 ? h : w, 0, 0, 0, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* s = src.px(x, y);
            uint8_t* o = nullptr;
            if (d == 90) o = dst.px(h - 1 - y, x);
            else if (d == 180) o = dst.px(w - 1 - x, h - 1 - y);
            else o = dst.px(y, w - 1 - x);
            o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = s[3];
        }
    }
    return dst;
}

// ============================================================================ Überlagern
int gravity_from(const std::string& text) {
    std::string t;
    for (char c : text)
        if (!std::isspace(static_cast<unsigned char>(c))) t += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (t.empty()) return 1;
    if (std::all_of(t.begin(), t.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        const int n = std::atoi(t.c_str());
        if (n < 0 || n > 10) throw Error(err::InvalidParameter, "Gravity muss 0 bis 10 sein");
        return n;
    }
    const std::string suffix = "gravity";
    if (t.size() > suffix.size() && t.compare(t.size() - suffix.size(), suffix.size(), suffix) == 0)
        t.erase(t.size() - suffix.size());
    static const char* names[] = {"forget", "northwest", "north", "northeast", "west", "center",
                                  "east", "southwest", "south", "southeast", "static"};
    for (int i = 0; i <= 10; ++i)
        if (t == names[i]) return i;
    throw Error(err::InvalidParameter, "Unbekannte Gravity: " + text);
}

std::pair<int, int> gravity_offset(int gravity, int baseW, int baseH, int overW, int overH) {
    const int dx = baseW - overW, dy = baseH - overH;
    int col = 0, row = 0;  // 0 links/oben, 1 Mitte, 2 rechts/unten
    switch (gravity) {
        case 2: col = 1; break;
        case 3: col = 2; break;
        case 4: row = 1; break;
        case 5: col = 1; row = 1; break;
        case 6: col = 2; row = 1; break;
        case 7: row = 2; break;
        case 8: col = 1; row = 2; break;
        case 9: col = 2; row = 2; break;
        default: break;  // 0, 1, 10: links oben
    }
    const int x = col == 0 ? 0 : (col == 1 ? dx / 2 : dx);
    const int y = row == 0 ? 0 : (row == 1 ? dy / 2 : dy);
    return {x, y};
}

void composite_over(Bitmap& base, const Bitmap& overlay, int ox, int oy) {
    for (int y = 0; y < overlay.height; ++y) {
        const int by = oy + y;
        if (by < 0 || by >= base.height) continue;
        for (int x = 0; x < overlay.width; ++x) {
            const int bx = ox + x;
            if (bx < 0 || bx >= base.width) continue;
            const uint8_t* s = overlay.px(x, y);
            uint8_t* d = base.px(bx, by);
            const float sa = s[3] / 255.0f, da = d[3] / 255.0f;
            const float oa = sa + da * (1.0f - sa);
            if (oa <= 1e-6f) {
                d[0] = d[1] = d[2] = d[3] = 0;
                continue;
            }
            for (int k = 0; k < 3; ++k) {
                const float c = (s[k] * sa + d[k] * da * (1.0f - sa)) / oa;
                d[k] = static_cast<uint8_t>(std::clamp(std::lround(c), 0L, 255L));
            }
            d[3] = static_cast<uint8_t>(std::clamp(std::lround(oa * 255.0f), 0L, 255L));
        }
    }
}

// ============================================================================ OCR-Sprachen
std::vector<std::string> ocr_languages(const std::string& languages) {
    static const std::pair<const char*, const char*> map[] = {
        {"deu", "de-DE"}, {"ger", "de-DE"}, {"de", "de-DE"}, {"eng", "en-US"}, {"en", "en-US"},
        {"fra", "fr-FR"}, {"fre", "fr-FR"}, {"fr", "fr-FR"}, {"ita", "it-IT"}, {"it", "it-IT"},
        {"spa", "es-ES"}, {"es", "es-ES"}, {"por", "pt-BR"}, {"pt", "pt-BR"}, {"nld", "nl-NL"},
        {"dut", "nl-NL"}, {"pol", "pl-PL"}, {"rus", "ru-RU"}, {"ukr", "uk-UA"}, {"jpn", "ja-JP"},
        {"kor", "ko-KR"}, {"chi_sim", "zh-Hans"}, {"chi_tra", "zh-Hant"}};
    std::vector<std::string> out;
    std::string cur;
    auto flush = [&]() {
        std::string t;
        for (char c : cur)
            if (!std::isspace(static_cast<unsigned char>(c))) t += c;
        cur.clear();
        if (t.empty()) return;
        const std::string low = utf::to_lower_ascii(t);
        for (const auto& m : map)
            if (low == m.first) {
                t = m.second;
                break;
            }
        if (std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
    };
    for (char c : languages) {
        if (c == '+' || c == ',' || c == ';' || c == '\r' || c == '\n') flush();
        else cur += c;
    }
    flush();
    if (out.empty()) out.push_back("de-DE");
    return out;
}

// ---- Auflösung aus dem Dateikopf ----------------------------------------------------------------
namespace {

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

// EXIF (TIFF-Struktur ab t, Länge n): IFD0 XResolution/YResolution/ResolutionUnit
bool exif_dpi(const uint8_t* t, size_t n, double& dx, double& dy) {
    if (n < 8) return false;
    const bool le = t[0] == 'I' && t[1] == 'I';
    if (!le && !(t[0] == 'M' && t[1] == 'M')) return false;
    auto u16 = [&](size_t o) -> uint32_t { return le ? (t[o] | (t[o + 1] << 8)) : ((t[o] << 8) | t[o + 1]); };
    auto u32 = [&](size_t o) -> uint32_t { return le ? (u16(o) | (u16(o + 2) << 16)) : ((u16(o) << 16) | u16(o + 2)); };
    if (u16(2) != 42) return false;
    const size_t ifd = u32(4);
    if (ifd + 2 > n) return false;
    const size_t count = u16(ifd);
    double rx = 0, ry = 0;
    uint32_t unit = 2;  // TIFF-Vorgabe: Zoll
    for (size_t i = 0; i < count && ifd + 2 + (i + 1) * 12 <= n; ++i) {
        const size_t e = ifd + 2 + i * 12;
        const uint32_t tag = u16(e), type = u16(e + 2);
        if ((tag == 0x011A || tag == 0x011B) && type == 5) {  // RATIONAL: Zähler/Nenner an Versatz
            const size_t o = u32(e + 8);
            if (o + 8 > n) continue;
            const uint32_t num = u32(o), den = u32(o + 4);
            (tag == 0x011A ? rx : ry) = den ? double(num) / den : 0;
        } else if (tag == 0x0128 && type == 3) {
            unit = u16(e + 8);
        }
    }
    if (rx <= 0 || unit < 2 || unit > 3) return false;
    if (ry <= 0) ry = rx;
    dx = unit == 3 ? rx * 2.54 : rx;
    dy = unit == 3 ? ry * 2.54 : ry;
    return true;
}

}  // namespace

HeaderDpi header_dpi(const uint8_t* d, size_t n, double& dx, double& dy) {
    static const uint8_t png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (n >= 8 && std::memcmp(d, png, 8) == 0) {
        for (size_t p = 8; p + 12 <= n;) {
            const uint32_t len = be32(d + p);
            if (std::memcmp(d + p + 4, "pHYs", 4) == 0 && len >= 9 && p + 8 + 9 <= n) {
                if (d[p + 16] != 1) return HeaderDpi::None;  // Einheit unbekannt: nur Seitenverhältnis
                dx = be32(d + p + 8) * 0.0254;
                dy = be32(d + p + 12) * 0.0254;
                return dx > 0 && dy > 0 ? HeaderDpi::Found : HeaderDpi::None;
            }
            if (std::memcmp(d + p + 4, "IDAT", 4) == 0 || len > n) break;
            p += 12 + static_cast<size_t>(len);
        }
        return HeaderDpi::None;
    }
    if (n >= 4 && d[0] == 0xFF && d[1] == 0xD8) {
        bool exif = false;
        double ex = 0, ey = 0;
        for (size_t p = 2; p + 4 <= n && d[p] == 0xFF;) {
            const uint8_t marker = d[p + 1];
            const size_t len = (size_t(d[p + 2]) << 8) | d[p + 3];
            if (len < 2 || p + 2 + len > n) break;
            if (marker == 0xE0 && len >= 16 && std::memcmp(d + p + 4, "JFIF", 5) == 0) {
                const uint8_t units = d[p + 11];
                const double x = (d[p + 12] << 8) | d[p + 13], y = (d[p + 14] << 8) | d[p + 15];
                if ((units == 1 || units == 2) && x > 0 && y > 0) {
                    dx = units == 2 ? x * 2.54 : x;
                    dy = units == 2 ? y * 2.54 : y;
                    return HeaderDpi::Found;
                }
            } else if (marker == 0xE1 && !exif && len >= 16 && std::memcmp(d + p + 4, "Exif\0\0", 6) == 0) {
                exif = exif_dpi(d + p + 10, len - 8, ex, ey);
            }
            if (marker == 0xDA) break;
            p += 2 + len;
        }
        if (!exif) return HeaderDpi::None;
        dx = ex;
        dy = ey;
        return HeaderDpi::Found;
    }
    if (n >= 46 && d[0] == 'B' && d[1] == 'M') {  // BMP: Pixel je Meter im Infokopf
        auto le32 = [&](size_t o) { return uint32_t(d[o]) | (uint32_t(d[o + 1]) << 8) | (uint32_t(d[o + 2]) << 16) | (uint32_t(d[o + 3]) << 24); };
        const uint32_t hdr = le32(14), px = le32(38), py = le32(42);
        if (hdr < 40 || px == 0 || py == 0 || px > 1000000 || py > 1000000) return HeaderDpi::None;
        dx = px * 0.0254;
        dy = py * 0.0254;
        return HeaderDpi::Found;
    }
    if (n >= 8 && ((d[0] == 'I' && d[1] == 'I' && d[2] == 42) || (d[0] == 'M' && d[1] == 'M' && d[3] == 42)))
        return exif_dpi(d, n, dx, dy) ? HeaderDpi::Found : HeaderDpi::None;  // TIFF: gleiche Struktur wie EXIF
    return HeaderDpi::NotApplicable;
}

}  // namespace gfm::image
