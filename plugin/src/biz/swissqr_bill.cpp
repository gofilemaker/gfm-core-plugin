// gFM Core – Zahlteil mit Empfangsschein der QR-Rechnung als PDF, SVG oder Texte (siehe swissqr.h)
//
// Gestaltung nach IG QR-bill 2.4, Kap. 3: Empfangsschein 62 × 105 mm links, Zahlteil 148 × 105 mm, Ränder 5 mm,
// Swiss QR Code 46 × 46 mm mit Schweizerkreuz 7 × 7 mm, Überschriften fett 2 pt kleiner als die Werte (Zahlteil
// 8/10 pt, Empfangsschein 6/8 pt, Titel 11 pt fett), leere Felder mit Eckmarken 0,75 pt (Betrag 40 × 15 bzw.
// 30 × 10 mm, Zahlbar durch 65 × 25 bzw. 52 × 20 mm). Schrift: Helvetica als PDF-Standardschrift (nicht eingebettet,
// daher nicht PDF/A), SVG mit Helvetica/Arial/Liberation Sans. Was nicht passt, wird kleiner gesetzt (bis 6 pt),
// auf dem Empfangsschein entfällt dann die Strasse (erlaubt), zuletzt wird mit "..." gekürzt (IG 3.5.4).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>

#include "biz/json_access.h"
#include "biz/swissqr.h"
#include "pdf/pdf.h"

namespace gfm::biz::swissqr {
namespace {

constexpr double kPt = 25.4 / 72.0;  // mm je Punkt

// Laufweiten von Helvetica und Helvetica-Bold in 1/1000 em (Werte der PDF-Standardschrift; aus der Systemschrift
// ermittelt und mit der Adobe-Core-14-Metrik abgeglichen). Nur zum Umbrechen, Kürzen und Rechtsbündigsetzen.
struct Width {
    char32_t cp;
    short regular, bold;
};
const Width kWidths[] = {
    {0x20, 278, 278}, {0x21, 278, 333}, {0x22, 355, 474}, {0x23, 556, 556}, {0x24, 556, 556}, {0x25, 889, 889},
    {0x26, 667, 722}, {0x27, 191, 238}, {0x28, 333, 333}, {0x29, 333, 333}, {0x2A, 389, 389}, {0x2B, 584, 584},
    {0x2C, 278, 278}, {0x2D, 333, 333}, {0x2E, 278, 278}, {0x2F, 278, 278}, {0x30, 556, 556}, {0x31, 556, 556},
    {0x32, 556, 556}, {0x33, 556, 556}, {0x34, 556, 556}, {0x35, 556, 556}, {0x36, 556, 556}, {0x37, 556, 556},
    {0x38, 556, 556}, {0x39, 556, 556}, {0x3A, 278, 333}, {0x3B, 278, 333}, {0x3C, 584, 584}, {0x3D, 584, 584},
    {0x3E, 584, 584}, {0x3F, 556, 611}, {0x40, 1015, 975}, {0x41, 667, 722}, {0x42, 667, 722}, {0x43, 722, 722},
    {0x44, 722, 722}, {0x45, 667, 667}, {0x46, 611, 611}, {0x47, 778, 778}, {0x48, 722, 722}, {0x49, 278, 278},
    {0x4A, 500, 556}, {0x4B, 667, 722}, {0x4C, 556, 611}, {0x4D, 833, 833}, {0x4E, 722, 722}, {0x4F, 778, 778},
    {0x50, 667, 667}, {0x51, 778, 778}, {0x52, 722, 722}, {0x53, 667, 667}, {0x54, 611, 611}, {0x55, 722, 722},
    {0x56, 667, 667}, {0x57, 944, 944}, {0x58, 667, 667}, {0x59, 667, 667}, {0x5A, 611, 611}, {0x5B, 278, 333},
    {0x5C, 278, 278}, {0x5D, 278, 333}, {0x5E, 469, 584}, {0x5F, 556, 556}, {0x60, 333, 333}, {0x61, 556, 556},
    {0x62, 556, 611}, {0x63, 500, 556}, {0x64, 556, 611}, {0x65, 556, 556}, {0x66, 278, 333}, {0x67, 556, 611},
    {0x68, 556, 611}, {0x69, 222, 278}, {0x6A, 222, 278}, {0x6B, 500, 556}, {0x6C, 222, 278}, {0x6D, 833, 889},
    {0x6E, 556, 611}, {0x6F, 556, 611}, {0x70, 556, 611}, {0x71, 556, 611}, {0x72, 333, 389}, {0x73, 500, 556},
    {0x74, 278, 333}, {0x75, 556, 611}, {0x76, 500, 556}, {0x77, 722, 778}, {0x78, 500, 556}, {0x79, 500, 556},
    {0x7A, 500, 500}, {0x7B, 334, 389}, {0x7C, 260, 280}, {0x7D, 334, 389}, {0x7E, 584, 584}, {0xA0, 278, 278},
    {0xA1, 333, 333}, {0xA2, 556, 556}, {0xA3, 556, 556}, {0xA4, 556, 556}, {0xA5, 556, 556}, {0xA6, 260, 280},
    {0xA7, 556, 556}, {0xA8, 333, 333}, {0xA9, 737, 737}, {0xAA, 370, 370}, {0xAB, 556, 556}, {0xAC, 584, 584},
    {0xAD, 333, 333}, {0xAE, 737, 737}, {0xAF, 333, 333}, {0xB0, 400, 400}, {0xB1, 549, 549}, {0xB2, 333, 333},
    {0xB3, 333, 333}, {0xB4, 333, 333}, {0xB5, 576, 576}, {0xB6, 537, 556}, {0xB7, 278, 278}, {0xB8, 333, 333},
    {0xB9, 333, 333}, {0xBA, 365, 365}, {0xBB, 556, 556}, {0xBC, 834, 834}, {0xBD, 834, 834}, {0xBE, 834, 834},
    {0xBF, 611, 611}, {0xC0, 667, 722}, {0xC1, 667, 722}, {0xC2, 667, 722}, {0xC3, 667, 722}, {0xC4, 667, 722},
    {0xC5, 667, 722}, {0xC6, 1000, 1000}, {0xC7, 722, 722}, {0xC8, 667, 667}, {0xC9, 667, 667}, {0xCA, 667, 667},
    {0xCB, 667, 667}, {0xCC, 278, 278}, {0xCD, 278, 278}, {0xCE, 278, 278}, {0xCF, 278, 278}, {0xD0, 722, 722},
    {0xD1, 722, 722}, {0xD2, 778, 778}, {0xD3, 778, 778}, {0xD4, 778, 778}, {0xD5, 778, 778}, {0xD6, 778, 778},
    {0xD7, 584, 584}, {0xD8, 778, 778}, {0xD9, 722, 722}, {0xDA, 722, 722}, {0xDB, 722, 722}, {0xDC, 722, 722},
    {0xDD, 667, 667}, {0xDE, 667, 667}, {0xDF, 611, 611}, {0xE0, 556, 556}, {0xE1, 556, 556}, {0xE2, 556, 556},
    {0xE3, 556, 556}, {0xE4, 556, 556}, {0xE5, 556, 556}, {0xE6, 889, 889}, {0xE7, 500, 556}, {0xE8, 556, 556},
    {0xE9, 556, 556}, {0xEA, 556, 556}, {0xEB, 556, 556}, {0xEC, 278, 278}, {0xED, 278, 278}, {0xEE, 278, 278},
    {0xEF, 278, 278}, {0xF0, 556, 611}, {0xF1, 556, 611}, {0xF2, 556, 611}, {0xF3, 556, 611}, {0xF4, 556, 611},
    {0xF5, 556, 611}, {0xF6, 556, 611}, {0xF7, 549, 549}, {0xF8, 611, 611}, {0xF9, 556, 611}, {0xFA, 556, 611},
    {0xFB, 556, 611}, {0xFC, 556, 611}, {0xFD, 500, 556}, {0xFE, 556, 611}, {0xFF, 500, 556}, {0x100, 667, 722},
    {0x101, 556, 556}, {0x102, 667, 722}, {0x103, 556, 556}, {0x104, 667, 722}, {0x105, 556, 556}, {0x106, 722, 722},
    {0x107, 500, 556}, {0x108, 722, 722}, {0x109, 500, 556}, {0x10A, 722, 722}, {0x10B, 500, 556}, {0x10C, 722, 722},
    {0x10D, 500, 556}, {0x10E, 722, 722}, {0x10F, 660, 750}, {0x110, 722, 722}, {0x111, 556, 611}, {0x112, 667, 667},
    {0x113, 556, 556}, {0x114, 667, 667}, {0x115, 556, 556}, {0x116, 667, 667}, {0x117, 556, 556}, {0x118, 667, 667},
    {0x119, 556, 556}, {0x11A, 667, 667}, {0x11B, 556, 556}, {0x11C, 778, 778}, {0x11D, 556, 611}, {0x11E, 778, 778},
    {0x11F, 556, 611}, {0x120, 778, 778}, {0x121, 556, 611}, {0x122, 778, 778}, {0x123, 556, 611}, {0x124, 722, 722},
    {0x125, 556, 611}, {0x126, 722, 722}, {0x127, 556, 611}, {0x128, 445, 420}, {0x129, 430, 430}, {0x12A, 400, 425},
    {0x12B, 390, 420}, {0x12C, 278, 278}, {0x12D, 278, 278}, {0x12E, 278, 278}, {0x12F, 222, 278}, {0x130, 278, 278},
    {0x131, 278, 278}, {0x132, 778, 834}, {0x133, 444, 556}, {0x134, 500, 556}, {0x135, 222, 310}, {0x136, 667, 722},
    {0x137, 500, 556}, {0x138, 500, 556}, {0x139, 556, 611}, {0x13A, 265, 305}, {0x13B, 556, 611}, {0x13C, 222, 278},
    {0x13D, 556, 611}, {0x13E, 263, 417}, {0x13F, 556, 611}, {0x140, 310, 395}, {0x141, 556, 611}, {0x142, 222, 278},
    {0x143, 722, 722}, {0x144, 556, 611}, {0x145, 722, 722}, {0x146, 556, 611}, {0x147, 722, 722}, {0x148, 556, 611},
    {0x149, 556, 611}, {0x14A, 722, 722}, {0x14B, 556, 611}, {0x14C, 778, 778}, {0x14D, 556, 611}, {0x14E, 778, 778},
    {0x14F, 556, 611}, {0x150, 778, 778}, {0x151, 556, 611}, {0x152, 1000, 1000}, {0x153, 944, 944},
    {0x154, 722, 722}, {0x155, 333, 389}, {0x156, 722, 722}, {0x157, 333, 389}, {0x158, 722, 722}, {0x159, 333, 389},
    {0x15A, 667, 667}, {0x15B, 500, 556}, {0x15C, 667, 667}, {0x15D, 500, 556}, {0x15E, 667, 667}, {0x15F, 500, 556},
    {0x160, 667, 667}, {0x161, 500, 556}, {0x162, 611, 611}, {0x163, 278, 333}, {0x164, 611, 611}, {0x165, 360, 465},
    {0x166, 611, 611}, {0x167, 320, 333}, {0x168, 722, 722}, {0x169, 556, 611}, {0x16A, 722, 722}, {0x16B, 556, 611},
    {0x16C, 722, 722}, {0x16D, 556, 611}, {0x16E, 722, 722}, {0x16F, 556, 611}, {0x170, 722, 722}, {0x171, 556, 611},
    {0x172, 722, 722}, {0x173, 556, 611}, {0x174, 944, 944}, {0x175, 722, 778}, {0x176, 667, 667}, {0x177, 500, 556},
    {0x178, 667, 667}, {0x179, 611, 611}, {0x17A, 500, 500}, {0x17B, 611, 611}, {0x17C, 500, 500}, {0x17D, 611, 611},
    {0x17E, 500, 500}, {0x17F, 278, 333}, {0x192, 556, 556}, {0x218, 667, 667}, {0x219, 500, 556}, {0x21A, 611, 611},
    {0x21B, 278, 333}, {0x2C6, 333, 333}, {0x2DC, 333, 333}, {0x2013, 556, 556}, {0x2014, 1000, 1000},
    {0x2018, 222, 278}, {0x2019, 222, 278}, {0x201A, 222, 278}, {0x201C, 333, 500}, {0x201D, 333, 500},
    {0x201E, 333, 500}, {0x2020, 556, 556}, {0x2021, 556, 556}, {0x2022, 350, 350}, {0x2026, 1000, 1000},
    {0x2030, 1000, 1000}, {0x2039, 333, 333}, {0x203A, 333, 333}, {0x20AC, 744, 744}, {0x2122, 1000, 1000},
};

// ---- UTF-8 ----
std::vector<char32_t> code_points(const std::string& s) {
    std::vector<char32_t> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        char32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        if (i + n > s.size()) n = 1;
        for (int k = 1; k < n; ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}

std::string utf8(const std::vector<char32_t>& v, size_t from = 0, size_t to = std::string::npos) {
    std::string o;
    for (size_t i = from; i < v.size() && i < to; ++i) {
        const char32_t c = v[i];
        if (c < 0x80) o += static_cast<char>(c);
        else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | (c >> 12));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | (c >> 18));
            o += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return o;
}

double glyph_width(char32_t cp, bool bold) {
    const Width* b = std::begin(kWidths);
    const Width* e = std::end(kWidths);
    const Width* it = std::lower_bound(b, e, cp, [](const Width& w, char32_t c) { return w.cp < c; });
    if (it != e && it->cp == cp) return bold ? it->bold : it->regular;
    return 556;
}

double text_mm(const std::string& s, double size, bool bold) {
    double w = 0;
    for (char32_t c : code_points(s)) w += glyph_width(c, bold);
    return w / 1000.0 * size * kPt;
}

// auf Breite kürzen, gekürzt mit "..." (IG 3.5.4)
std::string fit(const std::string& s, double maxMm, double size, bool bold) {
    if (text_mm(s, size, bold) <= maxMm) return s;
    std::vector<char32_t> v = code_points(s);
    while (!v.empty()) {
        v.pop_back();
        while (!v.empty() && v.back() == ' ') v.pop_back();
        const std::string t = utf8(v) + "...";
        if (text_mm(t, size, bold) <= maxMm) return t;
    }
    return "...";
}

std::vector<std::string> wrap(const std::string& s, double maxMm, double size, bool bold) {
    std::vector<std::string> lines;
    if (s.empty()) return lines;
    const std::vector<char32_t> v = code_points(s);
    std::string line;
    size_t i = 0;
    while (i < v.size()) {
        size_t j = i;
        while (j < v.size() && v[j] != ' ') ++j;
        std::string word = utf8(v, i, j);
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (text_mm(candidate, size, bold) <= maxMm) {
            line = candidate;
        } else {
            if (!line.empty()) lines.push_back(line);
            // zu langes Wort umbrechen, bevorzugt nach "/" oder ";" (Rechnungsinformationen S1), sonst zeichenweise
            std::vector<char32_t> w = code_points(word);
            line.clear();
            size_t start = 0;
            while (start < w.size() && text_mm(utf8(w, start), size, bold) > maxMm) {
                size_t k = start + 1;
                while (k < w.size() && text_mm(utf8(w, start, k + 1), size, bold) <= maxMm) ++k;
                size_t cut = k;
                for (size_t b = k; b > start + 1; --b)
                    if (w[b - 1] == '/' || w[b - 1] == ';') {
                        if (b - start >= (k - start) / 2) cut = b;
                        break;
                    }
                lines.push_back(utf8(w, start, cut));
                start = cut;
            }
            line = utf8(w, start);
        }
        i = j + 1;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// ---- Beschriftungen (IG Anhang C) ----
struct Labels {
    const char *paymentPart, *receipt, *account, *reference, *additional, *payableBy, *payableByBlank, *currency,
        *amount, *acceptancePoint, *separate, *title;
};

const Labels& labels(const std::string& lang) {
    static const Labels de = {"Zahlteil", "Empfangsschein", "Konto / Zahlbar an", "Referenz", "Zusätzliche Informationen",
                              "Zahlbar durch", "Zahlbar durch (Name/Adresse)", "Währung", "Betrag", "Annahmestelle",
                              "Vor der Einzahlung abzutrennen", "QR-Rechnung"};
    static const Labels fr = {"Section paiement", "Récépissé", "Compte / Payable à", "Référence",
                              "Informations supplémentaires", "Payable par", "Payable par (nom/adresse)", "Monnaie",
                              "Montant", "Point de dépôt", "A détacher avant le versement", "QR-facture"};
    static const Labels it = {"Sezione pagamento", "Ricevuta", "Conto / Pagabile a", "Riferimento",
                              "Informazioni supplementari", "Pagabile da", "Pagabile da (nome/indirizzo)", "Valuta",
                              "Importo", "Punto di accettazione", "Da staccare prima del versamento", "QR-fattura"};
    static const Labels rm = {"Part da pajament", "Quittanza", "Conto / Da pajar a", "Referenza",
                              "Infurmaziuns supplementaras", "Da pajar da", "Da pajar da (num/adressa)", "Valuta", "Import",
                              "Post da recepziun", "Da distatgar avant che pajar", "Quint QR"};
    static const Labels en = {"Payment part", "Receipt", "Account / Payable to", "Reference", "Additional information",
                              "Payable by", "Payable by (name/address)", "Currency", "Amount", "Acceptance point",
                              "Separate before paying in", "QR-bill"};
    if (lang == "fr") return fr;
    if (lang == "it") return it;
    if (lang == "rm") return rm;
    if (lang == "en") return en;
    return de;
}

// ---- Zeichnung (mm, y von oben) ----
struct Item {
    enum Kind { Text, Line, Rect, Scissors } kind = Text;
    double x = 0, y = 0, w = 0, h = 0;  // Text: y = Grundlinie; Linie: (x,y) → (w,h)
    double size = 0;                    // Text/Schere: pt; Linie: Strichstärke pt
    bool bold = false, right = false, white = false, vertical = false;
    std::string text;
};

struct Page {
    double width = 210, height = 297;
    std::vector<Item> items;
    void text(double x, double y, double size, bool bold, const std::string& s, bool right = false) {
        if (s.empty()) return;
        Item i;
        i.kind = Item::Text;
        i.x = x; i.y = y; i.size = size; i.bold = bold; i.right = right; i.text = s;
        items.push_back(i);
    }
    void line(double x1, double y1, double x2, double y2, double widthPt) {
        Item i;
        i.kind = Item::Line;
        i.x = x1; i.y = y1; i.w = x2; i.h = y2; i.size = widthPt;
        items.push_back(i);
    }
    void rect(double x, double y, double w, double h, bool white = false) {
        Item i;
        i.kind = Item::Rect;
        i.x = x; i.y = y; i.w = w; i.h = h; i.white = white;
        items.push_back(i);
    }
    void scissors(double x, double y, double size, bool vertical) {
        Item i;
        i.kind = Item::Scissors;
        i.x = x; i.y = y; i.size = size; i.vertical = vertical;
        items.push_back(i);
    }
    // Eckmarken eines leeren Feldes (IG 3.5.3/3.5.4: Linienstärke 0,75 pt)
    void corners(double x, double y, double w, double h) {
        const double a = 3.0, s = 0.75;
        line(x, y + a, x, y, s); line(x, y, x + a, y, s);
        line(x + w - a, y, x + w, y, s); line(x + w, y, x + w, y + a, s);
        line(x, y + h - a, x, y + h, s); line(x, y + h, x + a, y + h, s);
        line(x + w - a, y + h, x + w, y + h, s); line(x + w, y + h, x + w, y + h - a, s);
    }
};

double cap(double size) { return 0.718 * size * kPt; }       // Versalhöhe Helvetica
double advance(double size) { return (size + 1.0) * kPt; }  // Zeilenabstand

struct Block {
    std::string heading;
    std::vector<std::string> lines;
    double boxW = 0, boxH = 0;
};

// Blöcke setzen (page == nullptr: nur messen); gibt die Unterkante zurück
double place(Page* page, double x, double top, const std::vector<Block>& blocks, double hs, double vs, double gapMm) {
    double y = top;
    bool first = true;
    double lastSize = hs;
    for (const Block& b : blocks) {
        y += first ? cap(hs) : advance(hs) + gapMm;
        first = false;
        if (page) page->text(x, y, hs, true, b.heading);
        lastSize = hs;
        for (const std::string& l : b.lines) {
            y += advance(vs);
            if (page) page->text(x, y, vs, false, l);
            lastSize = vs;
        }
        if (b.boxW > 0) {
            const double t = y + 1.0;
            if (page) page->corners(x, t, b.boxW, b.boxH);
            y = t + b.boxH;
            lastSize = 0;
        }
    }
    return y + 0.21 * lastSize * kPt;
}

std::string street_line(const Address& a) {
    std::string s = a.street;
    if (!a.buildingNumber.empty()) s += (s.empty() ? "" : " ") + a.buildingNumber;
    return s;
}

std::string town_line(const Address& a) {
    // ausserhalb der Schweiz (auch LI) mit Landeskennzeichen (IG 3.5.4)
    std::string s = a.postcode + (a.postcode.empty() ? "" : " ") + a.city;
    if (!a.country.empty() && a.country != "CH") s = a.country + "-" + s;
    return s;
}

std::vector<std::string> address_lines(const Address& a, double width, double size, bool withStreet) {
    std::vector<std::string> l = wrap(a.name, width, size, false);
    if (l.size() > 2) {  // höchstens zwei Zeilen für den Namen
        l[1] = fit(l[1] + " " + l[2], width, size, false);
        l.resize(2);
    }
    if (withStreet && !street_line(a).empty()) l.push_back(fit(street_line(a), width, size, false));
    l.push_back(fit(town_line(a), width, size, false));
    return l;
}

struct Fitted {
    double hs = 8, vs = 10, gap = 0;
    std::vector<Block> blocks;
};

// Grösse wählen: grösste Schrift, bei der alles mit etwas Abstand passt
Fitted fit_blocks(const std::vector<std::pair<double, double>>& sizes, double avail, double width,
                  const std::function<std::vector<Block>(double, double, int)>& make, int variants, double maxGap) {
    Fitted last;
    for (const auto& [hs, vs] : sizes)
        for (int v = 0; v < variants; ++v) {
            Fitted f;
            f.hs = hs;
            f.vs = vs;
            f.blocks = make(hs, vs, v);
            const double h = place(nullptr, 0, 0, f.blocks, hs, vs, 0);
            const double n = static_cast<double>(f.blocks.size() > 1 ? f.blocks.size() - 1 : 1);
            f.gap = std::min(maxGap, (avail - h) / n);
            last = f;
            if (f.gap >= 1.0) return f;
        }
    // passt nicht: kleinste Schrift, Zeilen der längsten Blöcke kürzen
    Fitted f = last;
    f.gap = 0.5;
    for (int guard = 0; guard < 40 && place(nullptr, 0, 0, f.blocks, f.hs, f.vs, f.gap) > avail; ++guard) {
        Block* longest = nullptr;
        for (Block& b : f.blocks)
            if (b.lines.size() > 1 && (!longest || b.lines.size() > longest->lines.size())) longest = &b;
        if (!longest) break;
        longest->lines.pop_back();
        std::string& l = longest->lines.back();
        l = fit(l + " ...", width, f.vs, false);
    }
    return f;
}

void qr_code(Page& p, const Matrix& qr, double x, double y, double size) {
    if (qr.size <= 0) return;
    const double m = size / qr.size;
    for (int r = 0; r < qr.size; ++r) {
        int c = 0;
        while (c < qr.size) {
            if (!qr.dark[static_cast<size_t>(r) * qr.size + c]) { ++c; continue; }
            int e = c;
            while (e < qr.size && qr.dark[static_cast<size_t>(r) * qr.size + e]) ++e;
            p.rect(x + c * m, y + r * m, (e - c) * m, m);
            c = e;
        }
    }
    // Schweizerkreuz 7 × 7 mm (Style Guide: Einheiten von 19,8; weiss 19,8, schwarz 17, Balken 3,3 × 11)
    const double s = 7.0, u = s / 19.8, cx = x + (size - s) / 2, cy = y + (size - s) / 2;
    p.rect(cx, cy, s, s, true);
    p.rect(cx + 1.4 * u, cy + 1.4 * u, 17.0 * u, 17.0 * u);
    p.rect(cx + 8.25 * u, cy + 4.4 * u, 3.3 * u, 11.0 * u, true);
    p.rect(cx + 4.4 * u, cy + 8.25 * u, 11.0 * u, 3.3 * u, true);
}

Page layout(const Data& d, const Matrix& qr, const BillOptions& o, double pageHeight) {
    const Labels& L = labels(o.language);
    Page p;
    p.width = 210;
    p.height = pageHeight;
    const double top = pageHeight - 105;  // Oberkante des Abschnitts
    const bool hasAmount = !d.amount.empty();
    const bool hasDebtor = !d.debtor.empty();
    const bool hasRef = d.referenceType != "NON" && !d.reference.empty();

    // Trennlinien
    if (o.separator != "none") {
        const double ly = top > 0 ? top : 0.1;
        p.line(0, ly, 210, ly, 0.5);
        p.line(62, top, 62, pageHeight, 0.5);
        if (o.separator == "scissors") {
            if (top > 0) p.scissors(8, ly, 10, false);
            p.scissors(62, top + 8, 10, true);
        } else if (o.separator == "text") {
            if (top > 0) p.text(105 - text_mm(L.separate, 7, false) / 2, top - 1.2, 7, false, L.separate);
            else p.scissors(62, top + 8, 10, true);
        }
    }

    // ---- Empfangsschein ----
    p.text(5, top + 5 + cap(11), 11, true, L.receipt);
    {
        const double width = 52;
        auto make = [&](double hs, double vs, int variant) {
            (void)hs;
            std::vector<Block> b;
            Block acc{L.account, {format_iban(d.iban)}};
            for (const std::string& l : address_lines(d.creditor, width, vs, variant == 0)) acc.lines.push_back(l);
            b.push_back(acc);
            if (hasRef) b.push_back({L.reference, {fit(format_reference(d.referenceType, d.reference), width, vs, false)}});
            if (hasDebtor) b.push_back({L.payableBy, address_lines(d.debtor, width, vs, variant == 0)});
            else b.push_back({L.payableByBlank, {}, 52, 20});
            return b;
        };
        const Fitted f = fit_blocks({{6, 8}, {6, 7}}, 65 - 12, width, make, 2, advance(8));
        place(&p, 5, top + 12, f.blocks, f.hs, f.vs, f.gap);
    }
    {
        const double y = top + 68 + cap(6);
        p.text(5, y, 6, true, L.currency);
        p.text(17, y, 6, true, L.amount);
        p.text(5, y + advance(8), 8, false, d.currency);
        if (hasAmount) p.text(17, y + advance(8), 8, false, format_amount(d.amount));
        else p.corners(27, y + 1.0, 30, 10);
        p.text(57, top + 82 + cap(6), 6, true, L.acceptancePoint, true);
    }

    // ---- Zahlteil ----
    p.text(67, top + 5 + cap(11), 11, true, L.paymentPart);
    qr_code(p, qr, 67, top + 17, 46);
    {
        const double y = top + 68 + cap(8);
        p.text(67, y, 8, true, L.currency);
        p.text(81.1, y, 8, true, L.amount);
        p.text(67, y + advance(10), 10, false, d.currency);
        if (hasAmount) p.text(81.1, y + advance(10), 10, false, format_amount(d.amount));
        else p.corners(78, y + 1.0, 40, 15);
    }
    // weitere Informationen: alternative Verfahren (7 pt, Name fett)
    double infoBottom = top + 100;
    if (!d.alternativeSchemes.empty()) {
        double y = top + 100 - 0.21 * 7 * kPt - (d.alternativeSchemes.size() - 1) * advance(7);
        infoBottom = y - cap(7) - 3;
        for (const std::string& a : d.alternativeSchemes) {
            size_t n = 0;
            while (n < a.size() && std::isalnum(static_cast<unsigned char>(a[n]))) ++n;
            const std::string name = a.substr(0, n), rest = fit(a.substr(n), 138 - text_mm(name, 7, true), 7, false);
            p.text(67, y, 7, true, name);
            p.text(67 + text_mm(name, 7, true), y, 7, false, rest);
            y += advance(7);
        }
    }
    {
        const double width = 87;
        auto make = [&](double hs, double vs, int) {
            (void)hs;
            std::vector<Block> b;
            Block acc{L.account, {format_iban(d.iban)}};
            for (const std::string& l : address_lines(d.creditor, width, vs, true)) acc.lines.push_back(l);
            b.push_back(acc);
            if (hasRef) b.push_back({L.reference, {fit(format_reference(d.referenceType, d.reference), width, vs, false)}});
            if (!d.message.empty() || !d.billInformation.empty()) {
                Block add{L.additional, wrap(d.message, width, vs, false)};
                for (const std::string& l : wrap(d.billInformation, width, vs, false)) add.lines.push_back(l);
                b.push_back(add);
            }
            if (hasDebtor) b.push_back({L.payableBy, address_lines(d.debtor, width, vs, true)});
            else b.push_back({L.payableByBlank, {}, 65, 25});
            return b;
        };
        const Fitted f = fit_blocks({{8, 10}, {7, 9}, {6, 8}}, infoBottom - (top + 5), width, make, 1, advance(10));
        place(&p, 118, top + 5, f.blocks, f.hs, f.vs, f.gap);
    }
    return p;
}

double page_height(const BillOptions& o) { return o.format == "bill" ? 105 : 297; }

// ---- PDF ----
// WinAnsi (Kodierung der Standardschriften) plus freie Codes für Latin Extended-A über /Differences
const std::map<char32_t, unsigned char>& winansi_extra() {
    static const std::map<char32_t, unsigned char> m = {
        {0x20AC, 0x80}, {0x201A, 0x82}, {0x192, 0x83},  {0x201E, 0x84}, {0x2026, 0x85}, {0x2020, 0x86}, {0x2021, 0x87},
        {0x2C6, 0x88},  {0x2030, 0x89}, {0x160, 0x8A},  {0x2039, 0x8B}, {0x152, 0x8C},  {0x17D, 0x8E},  {0x2018, 0x91},
        {0x2019, 0x92}, {0x201C, 0x93}, {0x201D, 0x94}, {0x2022, 0x95}, {0x2013, 0x96}, {0x2014, 0x97}, {0x2DC, 0x98},
        {0x2122, 0x99}, {0x161, 0x9A},  {0x203A, 0x9B}, {0x153, 0x9C},  {0x17E, 0x9E},  {0x178, 0x9F}};
    return m;
}

// Glyphennamen der Standardschrift für Latin Extended-A (soweit im Core-14-Satz), sonst Ersatzbuchstabe
const char* ext_glyph(char32_t c) {
    static const std::map<char32_t, const char*> m = {
        {0x100, "Amacron"},      {0x101, "amacron"},      {0x102, "Abreve"},       {0x103, "abreve"},
        {0x104, "Aogonek"},      {0x105, "aogonek"},      {0x106, "Cacute"},       {0x107, "cacute"},
        {0x10C, "Ccaron"},       {0x10D, "ccaron"},       {0x10E, "Dcaron"},       {0x10F, "dcaron"},
        {0x110, "Dcroat"},       {0x111, "dcroat"},       {0x112, "Emacron"},      {0x113, "emacron"},
        {0x116, "Edotaccent"},   {0x117, "edotaccent"},   {0x118, "Eogonek"},      {0x119, "eogonek"},
        {0x11A, "Ecaron"},       {0x11B, "ecaron"},       {0x11E, "Gbreve"},       {0x11F, "gbreve"},
        {0x122, "Gcommaaccent"}, {0x123, "gcommaaccent"}, {0x12A, "Imacron"},      {0x12B, "imacron"},
        {0x12E, "Iogonek"},      {0x12F, "iogonek"},      {0x130, "Idotaccent"},   {0x131, "dotlessi"},
        {0x136, "Kcommaaccent"}, {0x137, "kcommaaccent"}, {0x139, "Lacute"},       {0x13A, "lacute"},
        {0x13B, "Lcommaaccent"}, {0x13C, "lcommaaccent"}, {0x13D, "Lcaron"},       {0x13E, "lcaron"},
        {0x141, "Lslash"},       {0x142, "lslash"},       {0x143, "Nacute"},       {0x144, "nacute"},
        {0x145, "Ncommaaccent"}, {0x146, "ncommaaccent"}, {0x147, "Ncaron"},       {0x148, "ncaron"},
        {0x14C, "Omacron"},      {0x14D, "omacron"},      {0x150, "Ohungarumlaut"}, {0x151, "ohungarumlaut"},
        {0x154, "Racute"},       {0x155, "racute"},       {0x156, "Rcommaaccent"}, {0x157, "rcommaaccent"},
        {0x158, "Rcaron"},       {0x159, "rcaron"},       {0x15A, "Sacute"},       {0x15B, "sacute"},
        {0x15E, "Scedilla"},     {0x15F, "scedilla"},     {0x162, "Tcommaaccent"}, {0x163, "tcommaaccent"},
        {0x164, "Tcaron"},       {0x165, "tcaron"},       {0x16A, "Umacron"},      {0x16B, "umacron"},
        {0x16E, "Uring"},        {0x16F, "uring"},        {0x170, "Uhungarumlaut"}, {0x171, "uhungarumlaut"},
        {0x172, "Uogonek"},      {0x173, "uogonek"},      {0x179, "Zacute"},       {0x17A, "zacute"},
        {0x17B, "Zdotaccent"},   {0x17C, "zdotaccent"},   {0x218, "Scommaaccent"}, {0x219, "scommaaccent"},
        {0x21A, "Tcommaaccent"}, {0x21B, "tcommaaccent"}};
    auto it = m.find(c);
    return it == m.end() ? nullptr : it->second;
}

char fallback_letter(char32_t c) {
    static const char kBase[] =
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTt"
        "UuUuUuUuUuUuWwYyYZzZzZzs";
    static_assert(sizeof(kBase) == 129, "128 Zeichen für U+0100–U+017F");
    if (c >= 0x100 && c <= 0x17F) return kBase[c - 0x100];
    if (c == 0x218) return 'S';
    if (c == 0x219) return 's';
    if (c == 0x21A) return 'T';
    if (c == 0x21B) return 't';
    return '?';
}

class Encoder {
public:
    std::string encode(const std::string& s) {
        std::string out;
        for (char32_t c : code_points(s)) {
            if ((c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0xFF)) { out += static_cast<char>(c); continue; }
            auto w = winansi_extra().find(c);
            if (w != winansi_extra().end()) { out += static_cast<char>(w->second); continue; }
            auto e = assigned_.find(c);
            if (e != assigned_.end()) { out += static_cast<char>(e->second); continue; }
            const char* glyph = ext_glyph(c);
            if (glyph && next_ < sizeof kFree) {
                const unsigned char code = kFree[next_++];
                assigned_[c] = code;
                differences_.emplace_back(code, glyph);
                out += static_cast<char>(code);
                continue;
            }
            out += fallback_letter(c);
        }
        return out;
    }
    const std::vector<std::pair<int, std::string>>& differences() const { return differences_; }
    // /Encoding-Eintrag der Textschriften
    std::string encoding() const {
        if (differences_.empty()) return "/WinAnsiEncoding";
        std::string d = "<< /Type /Encoding /BaseEncoding /WinAnsiEncoding /Differences [";
        for (const auto& [code, glyph] : differences_) d += " " + std::to_string(code) + " /" + glyph;
        return d + " ] >>";
    }

private:
    static constexpr unsigned char kFree[] = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                              19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 0x81, 0x8D, 0x8F, 0x90, 0x9D};
    size_t next_ = 0;
    std::map<char32_t, unsigned char> assigned_;
    std::vector<std::pair<int, std::string>> differences_;
};

std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.3f", std::fabs(v) < 0.0005 ? 0.0 : v);
    std::string s = b;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

std::string pdf_string(const std::string& bytes) {
    std::string o = "(";
    for (unsigned char c : bytes) {
        if (c == '(' || c == ')' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\%03o", c); o += b; }
        else o += static_cast<char>(c);
    }
    return o + ")";
}

struct FontNames {
    std::string regular = "F1", bold = "F2", symbol = "F3";
};

// Inhalt der Seite; dx/dy verschieben (MediaBox einer vorhandenen Seite)
std::string content(const Page& p, Encoder& enc, const FontNames& fn, double dx = 0, double dy = 0) {
    auto X = [&](double mm) { return num(mm / kPt + dx); };
    auto Y = [&](double mm) { return num((p.height - mm) / kPt + dy); };
    std::string c = "0 g 0 G\n";
    bool black = true;
    bool inPath = false;  // aufeinanderfolgende Flächen einer Farbe als ein Pfad füllen (keine Haarlinien im QR-Code)
    for (const Item& it : p.items) {
        if (inPath && (it.kind != Item::Rect || it.white == black)) {
            c += "f\n";
            inPath = false;
        }
        switch (it.kind) {
            case Item::Line:
                c += num(it.size) + " w " + X(it.x) + " " + Y(it.y) + " m " + X(it.w) + " " + Y(it.h) + " l S\n";
                break;
            case Item::Rect:
                if (it.white == black) { c += it.white ? "1 g\n" : "0 g\n"; black = !it.white; }
                c += X(it.x) + " " + Y(it.y + it.h) + " " + num(it.w / kPt) + " " + num(it.h / kPt) + " re\n";
                inPath = true;
                break;
            case Item::Text: {
                if (!black) { c += "0 g\n"; black = true; }
                const double x = it.right ? it.x - text_mm(it.text, it.size, it.bold) : it.x;
                c += "BT /" + (it.bold ? fn.bold : fn.regular) + " " + num(it.size) + " Tf " + X(x) + " " + Y(it.y) +
                     " Td " + pdf_string(enc.encode(it.text)) + " Tj ET\n";
                break;
            }
            case Item::Scissors: {
                // ✂ (ZapfDingbats a2, Code 0x22) auf weissem Grund, Linie unterbrochen
                const double s = it.size * kPt, half = 0.55 * s, h = 0.4 * s;
                const double bx = it.vertical ? it.x - h : it.x - half, by = it.vertical ? it.y - half : it.y - h;
                c += "1 g " + X(bx) + " " + Y(by + (it.vertical ? 2 * half : 2 * h)) + " " +
                     num((it.vertical ? 2 * h : 2 * half) / kPt) + " " + num((it.vertical ? 2 * half : 2 * h) / kPt) +
                     " re f 0 g\n";
                black = true;
                const double gx = it.x / kPt + dx, gy = (p.height - it.y) / kPt + dy, sz = it.size;
                // Glyphe 961 breit, Höhe 39 … 705 (Mitte 372)
                if (!it.vertical)
                    c += "BT /" + fn.symbol + " " + num(sz) + " Tf 1 0 0 1 " + num(gx - 0.48 * sz) + " " +
                         num(gy - 0.372 * sz) + " Tm (\\\") Tj ET\n";
                else
                    c += "BT /" + fn.symbol + " " + num(sz) + " Tf 0 -1 1 0 " + num(gx - 0.372 * sz) + " " +
                         num(gy + 0.48 * sz) + " Tm (\\\") Tj ET\n";
                break;
            }
        }
    }
    if (inPath) c += "f\n";
    return c;
}

// ---- SVG ----
std::string xml_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

}  // namespace

// ------------------------------------------------------------------------------------------------- Optionen
BillOptions bill_options(const json::Value* opt) {
    BillOptions o;
    auto pick = [&](const char* key, std::string& target, std::initializer_list<const char*> allowed) {
        const std::string v = utf::to_lower_ascii(jstr(opt, key));
        if (v.empty()) return;
        for (const char* a : allowed)
            if (v == a) { target = v; return; }
        std::string list;
        for (const char* a : allowed) list += (list.empty() ? "" : ", ") + std::string(a);
        throw Error(err::InvalidParameter, std::string(key) + ": " + list);
    };
    pick("language", o.language, {"de", "fr", "it", "rm", "en"});
    pick("format", o.format, {"a4", "bill"});
    pick("separator", o.separator, {"scissors", "text", "line", "none"});
    o.title = jstr(opt, "title");
    return o;
}

// ------------------------------------------------------------------------------------------------- Texte
std::string bill_texts_json(const std::string& payload, const BillOptions& o) {
    const Data d = parse(payload, nullptr);
    const Labels& L = labels(o.language);
    auto lines = [](const Address& a) {
        std::string s = a.name;
        if (!street_line(a).empty()) s += "\r" + street_line(a);
        return s + "\r" + town_line(a);
    };
    auto block = [](const char* heading, const std::string& text) {
        return json::object({{"heading", json::quote(heading)}, {"text", json::quote(text)}});
    };
    const std::string account = format_iban(d.iban) + "\r" + lines(d.creditor);
    const std::string ref = d.referenceType == "NON" ? "" : format_reference(d.referenceType, d.reference);
    auto payable = [&]() {
        return json::object({{"heading", json::quote(d.debtor.empty() ? L.payableByBlank : L.payableBy)},
                             {"text", json::quote(d.debtor.empty() ? "" : lines(d.debtor))},
                             {"blankField", json::boolean(d.debtor.empty())}});
    };
    auto amount = [&]() {
        return json::object({{"heading", json::quote(L.amount)},
                             {"text", json::quote(format_amount(d.amount))},
                             {"blankField", json::boolean(d.amount.empty())}});
    };
    std::vector<std::pair<std::string, std::string>> rc = {
        {"title", json::quote(L.receipt)}, {"account", block(L.account, account)}};
    std::vector<std::pair<std::string, std::string>> pp = {
        {"title", json::quote(L.paymentPart)}, {"account", block(L.account, account)}};
    if (!ref.empty()) {
        rc.emplace_back("reference", block(L.reference, ref));
        pp.emplace_back("reference", block(L.reference, ref));
    }
    std::string add = d.message;
    if (!d.billInformation.empty()) add += (add.empty() ? "" : "\r") + d.billInformation;
    if (!add.empty()) pp.emplace_back("additionalInformation", block(L.additional, add));
    rc.emplace_back("payableBy", payable());
    pp.emplace_back("payableBy", payable());
    rc.emplace_back("currency", block(L.currency, d.currency));
    pp.emplace_back("currency", block(L.currency, d.currency));
    rc.emplace_back("amount", amount());
    pp.emplace_back("amount", amount());
    rc.emplace_back("acceptancePoint", json::quote(L.acceptancePoint));
    std::vector<std::string> alt;
    for (const std::string& a : d.alternativeSchemes) {
        size_t n = 0;
        while (n < a.size() && std::isalnum(static_cast<unsigned char>(a[n]))) ++n;
        alt.push_back(json::object({{"name", json::quote(a.substr(0, n))}, {"text", json::quote(a)}}));
    }
    pp.emplace_back("alternativeSchemes", json::array(alt));
    return json::object({{"language", json::quote(o.language)},
                         {"payload", json::quote(payload)},
                         {"separate", json::quote(L.separate)},
                         {"receipt", json::object(rc)},
                         {"paymentPart", json::object(pp)}});
}

// ------------------------------------------------------------------------------------------------- SVG
std::string bill_svg(const std::string& payload, const Matrix& qr, const BillOptions& o) {
    const Data d = parse(payload, nullptr);
    const Page p = layout(d, qr, o, page_height(o));
    std::string s = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"210mm\" height=\"" + num(p.height) +
                    "mm\" viewBox=\"0 0 210 " + num(p.height) + "\">\n<title>" +
                    xml_escape(o.title.empty() ? labels(o.language).title : o.title) + "</title>\n" +
                    "<rect width=\"210\" height=\"" + num(p.height) + "\" fill=\"#fff\"/>\n" +
                    "<g font-family=\"Helvetica, Arial, 'Liberation Sans', sans-serif\" fill=\"#000\">\n";
    std::string black, white;
    for (const Item& it : p.items) {
        switch (it.kind) {
            case Item::Rect:
                (it.white ? white : black) += "M" + num(it.x) + " " + num(it.y) + "h" + num(it.w) + "v" + num(it.h) + "h" +
                                              num(-it.w) + "z";
                break;
            case Item::Line:
                s += "<line x1=\"" + num(it.x) + "\" y1=\"" + num(it.y) + "\" x2=\"" + num(it.w) + "\" y2=\"" + num(it.h) +
                     "\" stroke=\"#000\" stroke-width=\"" + num(it.size * kPt) + "\"/>\n";
                break;
            case Item::Text:
                s += "<text x=\"" + num(it.x) + "\" y=\"" + num(it.y) + "\" font-size=\"" + num(it.size * kPt) + "\"" +
                     (it.bold ? " font-weight=\"bold\"" : "") + (it.right ? " text-anchor=\"end\"" : "") + ">" +
                     xml_escape(it.text) + "</text>\n";
                break;
            case Item::Scissors: {
                const double sz = it.size * kPt;
                s += "<rect x=\"" + num(it.x - (it.vertical ? 0.4 : 0.55) * sz) + "\" y=\"" +
                     num(it.y - (it.vertical ? 0.55 : 0.4) * sz) + "\" width=\"" + num((it.vertical ? 0.8 : 1.1) * sz) +
                     "\" height=\"" + num((it.vertical ? 1.1 : 0.8) * sz) + "\" fill=\"#fff\"/>\n";
                s += "<text x=\"" + num(it.x) + "\" y=\"" + num(it.y) + "\" font-size=\"" + num(sz) +
                     "\" text-anchor=\"middle\" dominant-baseline=\"central\"" +
                     (it.vertical ? " transform=\"rotate(90 " + num(it.x) + " " + num(it.y) + ")\"" : std::string()) +
                     ">\xE2\x9C\x82</text>\n";
                break;
            }
        }
    }
    if (!black.empty()) s += "<path d=\"" + black + "\"/>\n";
    if (!white.empty()) s += "<path fill=\"#fff\" d=\"" + white + "\"/>\n";
    return s + "</g>\n</svg>\n";
}

// ------------------------------------------------------------------------------------------------- PDF
std::string bill_pdf(const std::string& payload, const Matrix& qr, const BillOptions& o) {
    const Data d = parse(payload, nullptr);
    const Page p = layout(d, qr, o, page_height(o));
    Encoder enc;
    const std::string stream = pdf::deflate(content(p, enc, FontNames{}));
    const std::string title = o.title.empty() ? labels(o.language).title : o.title;
    std::vector<std::string> objs = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + num(p.width / kPt) + " " + num(p.height / kPt) +
            "] /Resources << /Font << /F1 5 0 R /F2 6 0 R /F3 7 0 R >> /ProcSet [/PDF /Text] >> /Contents 4 0 R >>",
        "<< /Length " + std::to_string(stream.size()) + " /Filter /FlateDecode >>\nstream\n" + stream + "\nendstream",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding " + enc.encoding() + " >>",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding " + enc.encoding() + " >>",
        "<< /Type /Font /Subtype /Type1 /BaseFont /ZapfDingbats >>",
        "<< /Title " + pdf::serialize(pdf::Object::string(pdf::utf8_to_text(title))) + " /Producer (gFM Core) >>"};
    std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    std::vector<size_t> offsets;
    for (size_t i = 0; i < objs.size(); ++i) {
        offsets.push_back(out.size());
        out += std::to_string(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n";
    }
    const size_t xref = out.size();
    out += "xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t off : offsets) {
        char b[24];
        std::snprintf(b, sizeof b, "%010zu 00000 n \n", off);
        out += b;
    }
    out += "trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root 1 0 R /Info 8 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return out;
}

std::string add_bill_to_pdf(const std::string& pdfBytes, const std::string& payload, const Matrix& qr,
                            const BillOptions& oIn, const std::string& placementIn) {
    using pdf::Object;
    const std::string placement = placementIn.empty() ? "append" : utf::to_lower_ascii(placementIn);
    if (placement != "append" && placement != "overlay")
        throw Error(err::InvalidParameter, "placement: append oder overlay");
    BillOptions o = oIn;
    o.format = "a4";
    const pdf::Document doc = pdf::Document::parse(pdfBytes);
    const Data d = parse(payload, nullptr);
    const Page p = layout(d, qr, o, 297);
    const Object cat = doc.catalog();
    const Object* pagesRef = cat.get("Pages");
    if (!pagesRef || !pagesRef->is(Object::Type::Ref)) throw Error(err::PdfParseError, "Seitenbaum fehlt");
    // flache Kopie (Objekte teilen ihre Dict-/Array-Inhalte)
    auto clone = [](Object o2) {
        if (o2.dict) o2.dict = std::make_shared<pdf::Dict>(*o2.dict);
        if (o2.arr) o2.arr = std::make_shared<pdf::Array>(*o2.arr);
        return o2;
    };
    std::map<int, Object> changes;
    int next = doc.max_object_number() + 1;
    Encoder enc;
    const bool overlay = placement == "overlay";
    const FontNames fn = overlay ? FontNames{"GfmQrF1", "GfmQrF2", "GfmQrF3"} : FontNames{};

    // letzte Seite suchen, geerbte Attribute mitnehmen
    Object lastPage;
    pdf::Ref lastRef{};
    Object mediaBox, resources;
    long long rotate = 0;
    if (overlay) {
        Object node = doc.resolve(*pagesRef);
        pdf::Ref nodeRef = pagesRef->ref;
        for (int depth = 0; depth < 64; ++depth) {
            if (const Object* mb = node.get("MediaBox")) mediaBox = doc.resolve(*mb);
            if (const Object* rs = node.get("Resources")) resources = doc.resolve(*rs);
            if (const Object* rt = node.get("Rotate")) { const Object r = doc.resolve(*rt); if (r.is_number()) rotate = static_cast<long long>(r.number()); }
            const Object* t = node.get("Type");
            const Object* kids = node.get("Kids");
            if ((t && t->is_name("Page")) || !kids) break;
            const Object k = doc.resolve(*kids);
            if (!k.arr || k.arr->empty() || !k.arr->back().is(Object::Type::Ref)) throw Error(err::PdfParseError, "Seitenbaum unlesbar");
            nodeRef = k.arr->back().ref;
            node = doc.object(nodeRef);
        }
        lastPage = clone(node);
        lastRef = nodeRef;
        if (!lastPage.dict) throw Error(err::PdfParseError, "letzte Seite unlesbar");
        rotate = ((rotate % 360) + 360) % 360;
        double w = 0, h = 0, llx = 0, lly = 0;
        if (mediaBox.arr && mediaBox.arr->size() == 4) {
            llx = (*mediaBox.arr)[0].number();
            lly = (*mediaBox.arr)[1].number();
            w = (*mediaBox.arr)[2].number() - llx;
            h = (*mediaBox.arr)[3].number() - lly;
        }
        if (rotate != 0 || std::fabs(w - 595.28) > 4 || std::fabs(h - 841.89) > 4)
            throw Error(err::PdfUnsupported, "Zahlteil einfügen (overlay) nur auf eine A4-Seite im Hochformat; sonst placement append");
        const std::string body = "q\n" + content(p, enc, fn, llx, lly) + "Q\n";
        const pdf::Ref open{next++, 0}, mine{next++, 0};
        changes[open.num] = Object::stream({}, "q\n");
        changes[mine.num] = Object::stream({{"Filter", Object::name("FlateDecode")}}, pdf::deflate("Q\n" + body));
        pdf::Array contents{Object::reference(open)};
        if (const Object* c = lastPage.get("Contents")) {
            const Object r = c->is(Object::Type::Ref) ? doc.resolve(*c) : *c;
            if (c->is(Object::Type::Ref) && r.is(Object::Type::Stream)) contents.push_back(*c);
            else if (r.arr) for (const Object& x : *r.arr) contents.push_back(x);
        }
        contents.push_back(Object::reference(mine));
        lastPage.set("Contents", Object::array(contents));
        Object res = clone(resources.is(Object::Type::Dict) ? resources : Object::dictionary());
        Object fonts = Object::dictionary();
        if (const Object* f = res.get("Font")) { const Object rf = doc.resolve(*f); if (rf.is(Object::Type::Dict)) fonts = clone(rf); }
        res.set("Font", fonts);
        lastPage.set("Resources", res);
    }
    // Schriften
    auto font = [&](const char* base, bool text) {
        const pdf::Ref r{next++, 0};
        pdf::Dict dd = {{"Type", Object::name("Font")}, {"Subtype", Object::name("Type1")}, {"BaseFont", Object::name(base)}};
        if (text) dd.emplace_back("Encoding", Object::name("WinAnsiEncoding"));  // wird unten ggf. ersetzt
        changes[r.num] = Object::dictionary(dd);
        return r;
    };
    std::string pageContent;
    if (!overlay) pageContent = content(p, enc, fn);
    const pdf::Ref f1 = font("Helvetica", true), f2 = font("Helvetica-Bold", true), f3 = font("ZapfDingbats", false);
    // /Differences aus dem Encoder übernehmen (nach dem Erzeugen des Inhalts bekannt)
    if (!enc.differences().empty()) {
        const pdf::Ref er{next++, 0};
        pdf::Array diff;
        for (const auto& [code, glyph] : enc.differences()) {
            diff.push_back(Object::integer(code));
            diff.push_back(Object::name(glyph));
        }
        changes[er.num] = Object::dictionary({{"Type", Object::name("Encoding")},
                                              {"BaseEncoding", Object::name("WinAnsiEncoding")},
                                              {"Differences", Object::array(diff)}});
        changes[f1.num].set("Encoding", Object::reference(er));
        changes[f2.num].set("Encoding", Object::reference(er));
    }
    if (overlay) {
        Object fonts = clone(*lastPage.get("Resources")->get("Font"));
        fonts.set(fn.regular, Object::reference(f1));
        fonts.set(fn.bold, Object::reference(f2));
        fonts.set(fn.symbol, Object::reference(f3));
        Object res = clone(*lastPage.get("Resources"));
        res.set("Font", fonts);
        lastPage.set("Resources", res);
        changes[lastRef.num] = lastPage;
    } else {
        const pdf::Ref cs{next++, 0}, pg{next++, 0};
        changes[cs.num] = Object::stream({{"Filter", Object::name("FlateDecode")}}, pdf::deflate(pageContent));
        changes[pg.num] = Object::dictionary(
            {{"Type", Object::name("Page")},
             {"Parent", *pagesRef},
             {"MediaBox", Object::array({Object::integer(0), Object::integer(0), Object::real(210 / kPt), Object::real(297 / kPt)})},
             {"Rotate", Object::integer(0)},
             {"Resources", Object::dictionary({{"Font", Object::dictionary({{"F1", Object::reference(f1)},
                                                                            {"F2", Object::reference(f2)},
                                                                            {"F3", Object::reference(f3)}})}})},
             {"Contents", Object::reference(cs)}});
        Object pages = clone(doc.resolve(*pagesRef));
        pdf::Array kids;
        if (const Object* k = pages.get("Kids")) { const Object rk = doc.resolve(*k); if (rk.arr) kids = *rk.arr; }
        kids.push_back(Object::reference(pg));
        pages.set("Kids", Object::array(kids));
        const Object* cnt = pages.get("Count");
        const long long count = cnt ? static_cast<long long>(doc.resolve(*cnt).number()) : 0;
        pages.set("Count", Object::integer(count + 1));
        changes[pagesRef->ref.num] = pages;
    }
    const std::string version = doc.header_version() < "1.4" ? "1.4" : doc.header_version();
    return doc.write(changes, doc.trailer(), version);
}

}  // namespace gfm::biz::swissqr
