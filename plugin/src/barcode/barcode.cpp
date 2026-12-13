// gFM Core – Barcodes mit Zint
#include "barcode/barcode.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <memory>

#include "util/util.h"

extern "C" {
#include "zint.h"
}

namespace gfm::barcode {
namespace {

struct NameEntry {
    const char* name;
    int id;
    bool legacy;
};
const NameEntry kNames[] = {
#include "barcode/barcode_names.inc"
};

// Namen, die MBS (Zint 2.12) anders auflöst als Zint 2.16: "EAN13"/"EAN8" waren bei MBS die
// Längen-Automatik EANX (1–2 Ziffern EAN-2, 3–5 EAN-5, 6–8 EAN-8, sonst EAN-13). Zint 2.16 hat dafür
// eigene, strenge Typen (15/10) – die sind über ihre Nummer erreichbar. Ohne diese Zuordnung ergäbe
// z. B. eine 6-stellige Belegnummer mit "EAN13" einen anderen gescannten Wert als bisher.
const NameEntry kMbsCompat[] = {{"EAN13", 13, false}, {"EAN8", 13, false}};

std::string normalize(const std::string& s) {
    std::string t;
    for (char c : s) {
        if (c == '_' || c == '-' || c == ' ') continue;
        t += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (t.rfind("BARCODE", 0) == 0) t.erase(0, 7);
    return t;
}

struct ZintFree {
    void operator()(zint_symbol* s) const {
        if (s) ZBarcode_Delete(s);
    }
};

int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Windows-1252 für 0x80–0x9F; sonst wie ISO-8859-1.
const char16_t kCp1252High[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                  0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                  0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                  0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

}  // namespace

int symbology_id(const std::string& name) {
    std::string t;
    for (char c : name)
        if (!std::isspace(static_cast<unsigned char>(c))) t += c;
    if (!t.empty() && std::all_of(t.begin(), t.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        const int id = std::atoi(t.c_str());
        if (ZBarcode_ValidID(id)) return id;
    } else {
        const std::string n = normalize(t);
        for (const auto& e : kMbsCompat)
            if (normalize(e.name) == n) return e.id;
        for (const auto& e : kNames)
            if (normalize(e.name) == n && ZBarcode_ValidID(e.id)) return e.id;
    }
    throw Error(err::BarcodeUnknownType, "Unbekannter Barcode-Typ: " + name,
                json::object({{"hint", json::quote("GFM ( \"Barcode.Types\" ) listet alle Typen")}}));
}

std::vector<std::string> type_names(bool includeLegacy) {
    std::vector<std::string> out;
    for (const auto& e : kNames)
        if (!e.legacy) out.push_back(e.name);
    if (includeLegacy)
        for (const auto& e : kNames)
            if (e.legacy) out.push_back(std::string(e.name) + " (alt)");
    return out;
}

std::string zint_version() {
    const int v = ZBarcode_Version();  // z. B. 21600 = 2.16.0
    return std::to_string(v / 10000) + "." + std::to_string((v / 100) % 100) + "." + std::to_string(v % 100);
}

std::string encode_text(const std::string& utf8, const std::string& encoding) {
    std::string e = normalize(encoding);
    if (e.empty() || e == "UTF8") return utf8;
    if (e == "HEX") {
        std::string out, digits;
        for (char c : utf8)
            if (!std::isspace(static_cast<unsigned char>(c))) digits += c;
        if (digits.size() % 2) throw Error(err::InvalidParameter, "Hex-Text hat ungerade Länge");
        for (size_t i = 0; i < digits.size(); i += 2) {
            const int a = hexval(digits[i]), b = hexval(digits[i + 1]);
            if (a < 0 || b < 0) throw Error(err::InvalidParameter, "Hex-Text enthält andere Zeichen als 0–9/A–F");
            out += static_cast<char>(a * 16 + b);
        }
        return out;
    }
    if (e == "BASE64") {
        static const std::string abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        int val = 0, bits = -8;
        for (char c : utf8) {
            if (c == '=' || std::isspace(static_cast<unsigned char>(c))) continue;
            const size_t p = abc.find(c == '-' ? '+' : c == '_' ? '/' : c);
            if (p == std::string::npos) throw Error(err::InvalidParameter, "Base64-Text ungültig");
            val = (val << 6) + static_cast<int>(p);
            bits += 6;
            if (bits >= 0) {
                out += static_cast<char>((val >> bits) & 0xFF);
                bits -= 8;
            }
        }
        return out;
    }
    const bool latin1 = e == "ISO88591" || e == "LATIN1";
    const bool cp1252 = e == "WINDOWS" || e == "ANSI" || e == "WINDOWS1252" || e == "CP1252";
    if (!latin1 && !cp1252)
        throw Error(err::InvalidParameter, "Kodierung nicht unterstützt: " + encoding,
                    json::object({{"supported", json::quote("UTF-8, ISO-8859-1, Windows-1252, Hex, Base64")}}));
    const std::u16string u = utf::utf8_to_utf16(utf8);
    std::string out;
    for (char16_t c : u) {
        if (c < 0x80 || (c >= 0xA0 && c <= 0xFF) || (latin1 && c < 0x100)) {
            out += static_cast<char>(c);
            continue;
        }
        char mapped = '?';
        if (cp1252)
            for (int i = 0; i < 32; ++i)
                if (kCp1252High[i] && kCp1252High[i] == c) mapped = static_cast<char>(0x80 + i);
        out += mapped;
    }
    return out;
}

image::Bitmap generate(const Options& o) {
    const int id = symbology_id(o.type);
    if (o.text.empty()) throw Error(err::MissingParameter, "Parameter fehlt: text");
    const int rot = ((o.rotation % 360) + 360) % 360;
    if (rot % 90) throw Error(err::InvalidParameter, "Drehung muss 0, 90, 180 oder 270 sein");
    if (o.transparent < 0 || o.transparent > 3) throw Error(err::InvalidParameter, "Transparenz muss 0 bis 3 sein");

    std::unique_ptr<zint_symbol, ZintFree> s(ZBarcode_Create());
    if (!s) throw Error(err::OutOfMemory, "Zint: kein Speicher");
    s->symbology = id;
    // Breite/Höhe wie MBS direkt an Zint: Breite = Mindestbreite des Symbols in Modulen (1D-Codes werden
    // rechts mit Ruhezone aufgefüllt; 2D-Codes legen ihre Größe selbst fest), Höhe = Balkenhöhe in
    // X-Einheiten. Das Bild hat je Modul 2 × Skalierung Pixel.
    if (o.width < 0 || o.height < 0 || o.width > 10000 || o.height > 10000)
        throw Error(err::InvalidParameter, "Breite/Höhe müssen 0 bis 10000 sein");
    if (o.width > 0) s->width = o.width;
    // MBS setzt ohne Höhe 50 X (Zints frühere Vorgabe): gleich für lineare Codes, bei PDF417 & Co.
    // werden die Zeilen auf 50 X gestreckt; 2D-Matrixcodes (QR, DataMatrix) ignorieren die Höhe.
    s->height = static_cast<float>(o.height > 0 ? o.height : 50);
    s->input_mode = DATA_MODE;  // Bytes wie übergeben (UTF-8 ohne ECI, wie MBS)
    if (o.scale > 0) s->scale = static_cast<float>(o.scale);
    if (o.showText >= 0) s->show_hrt = o.showText ? 1 : 0;
    s->option_1 = o.option1;  // wie MBS: 0 wird weitergegeben (nicht Zints Automatik -1); PDF417: Fehlerkorrektur 0
    s->option_2 = o.option2;
    s->option_3 = o.option3;
    switch (o.transparent) {
        case 1: std::strcpy(s->bgcolour, "FFFFFF00"); break;
        case 2: std::strcpy(s->fgcolour, "FFFFFF"); std::strcpy(s->bgcolour, "000000"); break;
        case 3: std::strcpy(s->fgcolour, "FFFFFF"); std::strcpy(s->bgcolour, "00000000"); break;
        default: break;
    }
    const std::string data = encode_text(o.text, o.encoding);
    const int rc = ZBarcode_Encode_and_Buffer(s.get(), reinterpret_cast<const unsigned char*>(data.data()),
                                              static_cast<int>(data.size()), rot);
    if (rc >= ZINT_ERROR)
        throw Error(err::BarcodeError, std::string("Zint: ") + s->errtxt,
                    json::object({{"type", json::quote(o.type)}, {"zint", json::number(rc)}}));
    const int w = s->bitmap_width, h = s->bitmap_height;
    if (w <= 0 || h <= 0 || !s->bitmap) throw Error(err::BarcodeError, "Zint lieferte kein Bild");
    image::Bitmap bmp(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            uint8_t* p = bmp.px(x, y);
            p[0] = s->bitmap[i * 3];
            p[1] = s->bitmap[i * 3 + 1];
            p[2] = s->bitmap[i * 3 + 2];
            p[3] = s->alphamap ? s->alphamap[i] : 255;
        }
    return bmp;
}

Modules modules(Options o) {
    // Zint zeichnet je Modul 2 × scale Pixel: scale 0,5 ergibt genau ein Pixel je Modul
    o.scale = 0.5;
    o.rotation = 0;
    o.transparent = 0;
    o.showText = 0;
    const image::Bitmap b = generate(o);
    Modules m;
    m.width = b.width;
    m.height = b.height;
    m.dark.resize(static_cast<size_t>(b.width) * b.height);
    for (int y = 0; y < b.height; ++y)
        for (int x = 0; x < b.width; ++x) m.dark[static_cast<size_t>(y) * b.width + x] = b.px(x, y)[0] < 128 ? 1 : 0;
    return m;
}

}  // namespace gfm::barcode
