// gFM Core – Bilder zu einer PDF zusammenfügen (siehe image_pdf.h)
#include "pdf/image_pdf.h"

#include <cstdio>
#include <ctime>

#include "pdf/pdf.h"
#include "util/util.h"

namespace gfm::pdf {
namespace {

std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    return b;
}

struct Writer {
    std::string out = "%PDF-1.4\n%\xe2\xe3\xcf\xd3\n";
    std::vector<size_t> offsets;  // je Objektnummer (1-basiert) der Anfang
    int add(const std::string& body) {
        offsets.push_back(out.size());
        const int n = static_cast<int>(offsets.size());
        out += std::to_string(n) + " 0 obj\n" + body + "\nendobj\n";
        return n;
    }
    int reserve() {
        offsets.push_back(0);
        return static_cast<int>(offsets.size());
    }
    void put(int n, const std::string& body) {
        offsets[static_cast<size_t>(n - 1)] = out.size();
        out += std::to_string(n) + " 0 obj\n" + body + "\nendobj\n";
    }
    static std::string stream(const std::string& dict, const std::string& data) {
        return "<< " + dict + " /Length " + std::to_string(data.size()) + " >>\nstream\n" + data + "\nendstream";
    }
};

// Bildobjekt aus einer Bitmap: Farbe, Grau oder Schwarz-Weiß – je nachdem, was die Pixel brauchen
std::string bitmap_xobject(const ImagePage& p) {
    const size_t n = static_cast<size_t>(p.width) * static_cast<size_t>(p.height);
    if (p.width <= 0 || p.height <= 0 || p.rgba.size() != n * 4) throw Error(err::InvalidParameter, "Bild für die PDF ist leer oder unvollständig");
    std::vector<uint8_t> rgb(n * 3);
    bool gray = true, bw = true;
    for (size_t i = 0; i < n; ++i) {
        const unsigned a = p.rgba[i * 4 + 3];
        for (int k = 0; k < 3; ++k)  // auf Weiß legen
            rgb[i * 3 + k] = static_cast<uint8_t>((p.rgba[i * 4 + k] * a + 255 * (255 - a) + 127) / 255);
        const uint8_t r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2];
        if (r != g || g != b) gray = bw = false;
        else if (r != 0 && r != 255) bw = false;
    }
    std::string data, cs;
    int bpc = 8;
    if (bw) {
        const size_t row = (static_cast<size_t>(p.width) + 7) / 8;
        data.assign(row * static_cast<size_t>(p.height), '\0');
        for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < p.width; ++x)
                if (rgb[(static_cast<size_t>(y) * p.width + x) * 3])  // weiß = 1
                    data[static_cast<size_t>(y) * row + static_cast<size_t>(x) / 8] |= static_cast<char>(0x80 >> (x % 8));
        cs = "/DeviceGray";
        bpc = 1;
    } else if (gray) {
        data.resize(n);
        for (size_t i = 0; i < n; ++i) data[i] = static_cast<char>(rgb[i * 3]);
        cs = "/DeviceGray";
    } else {
        data.assign(reinterpret_cast<const char*>(rgb.data()), rgb.size());
        cs = "/DeviceRGB";
    }
    return Writer::stream("/Type /XObject /Subtype /Image /Width " + std::to_string(p.width) + " /Height " + std::to_string(p.height) +
                              " /ColorSpace " + cs + " /BitsPerComponent " + std::to_string(bpc) + " /Filter /FlateDecode",
                          deflate(data));
}

std::string jpeg_xobject(const ImagePage& p, int& w, int& h) {
    int comps = 0;
    if (!jpeg_info(p.jpeg, w, h, comps) || w <= 0 || h <= 0) throw Error(err::InvalidParameter, "JPEG für die PDF nicht lesbar");
    std::string cs = comps == 1 ? "/DeviceGray" : comps == 4 ? "/DeviceCMYK" : "/DeviceRGB";
    // Adobe-JPEGs speichern CMYK invertiert (APP14 „Adobe“)
    if (comps == 4 && p.jpeg.find("Adobe") != std::string::npos) cs += " /Decode [1 0 1 0 1 0 1 0]";
    return Writer::stream("/Type /XObject /Subtype /Image /Width " + std::to_string(w) + " /Height " + std::to_string(h) +
                              " /ColorSpace " + cs + " /BitsPerComponent 8 /Filter /DCTDecode",
                          p.jpeg);
}

}  // namespace

bool jpeg_info(const std::string& j, int& width, int& height, int& components) {
    const auto b = [&](size_t i) { return static_cast<unsigned char>(j[i]); };
    if (j.size() < 4 || b(0) != 0xFF || b(1) != 0xD8) return false;
    size_t p = 2;
    while (p + 4 <= j.size()) {
        if (b(p) != 0xFF) return false;
        const unsigned m = b(p + 1);
        if (m == 0xFF) {  // Füllbyte
            ++p;
            continue;
        }
        if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
            p += 2;
            continue;
        }
        const size_t len = (static_cast<size_t>(b(p + 2)) << 8) | b(p + 3);
        if (len < 2) return false;
        // SOF0 … SOF15 außer DHT (C4), JPG (C8), DAC (CC)
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            if (p + 10 > j.size()) return false;
            height = static_cast<int>((b(p + 5) << 8) | b(p + 6));
            width = static_cast<int>((b(p + 7) << 8) | b(p + 8));
            components = b(p + 9);
            return true;
        }
        if (m == 0xDA || m == 0xD9) return false;
        p += 2 + len;
    }
    return false;
}

std::string images_to_pdf(const std::vector<ImagePage>& pages, const std::string& producer) {
    if (pages.empty()) throw Error(err::InvalidParameter, "Keine Seiten für die PDF");
    Writer w;
    const int catalog = w.reserve();
    const int pagesObj = w.reserve();
    std::string kids;
    for (const ImagePage& p : pages) {
        int pw = p.width, ph = p.height;
        const int img = w.add(p.jpeg.empty() ? bitmap_xobject(p) : jpeg_xobject(p, pw, ph));
        const double dx = p.dpiX > 0 ? p.dpiX : 72, dy = p.dpiY > 0 ? p.dpiY : dx;
        const double wPt = pw / dx * 72.0, hPt = ph / dy * 72.0;
        const int content = w.add(Writer::stream("", "q " + num(wPt) + " 0 0 " + num(hPt) + " 0 0 cm /Im0 Do Q"));
        const int page = w.add("<< /Type /Page /Parent " + std::to_string(pagesObj) + " 0 R /MediaBox [0 0 " + num(wPt) + " " +
                               num(hPt) + "] /Resources << /XObject << /Im0 " + std::to_string(img) +
                               " 0 R >> /ProcSet [/PDF /ImageB /ImageC] >> /Contents " + std::to_string(content) + " 0 R >>");
        kids += (kids.empty() ? "" : " ") + std::to_string(page) + " 0 R";
    }
    w.put(pagesObj, "<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(pages.size()) + " >>");
    w.put(catalog, "<< /Type /Catalog /Pages " + std::to_string(pagesObj) + " 0 R >>");
    char date[32];
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    std::strftime(date, sizeof date, "D:%Y%m%d%H%M%SZ", &tm);
    const int info = w.add("<< /Producer " + serialize(Object::string(utf8_to_text(producer))) + " /CreationDate (" + date + ") >>");
    const size_t xref = w.out.size();
    std::string x = "xref\n0 " + std::to_string(w.offsets.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t off : w.offsets) {
        char line[24];
        std::snprintf(line, sizeof line, "%010zu 00000 n \n", off);
        x += line;
    }
    w.out += x + "trailer\n<< /Size " + std::to_string(w.offsets.size() + 1) + " /Root " + std::to_string(catalog) + " 0 R /Info " +
             std::to_string(info) + " 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return w.out;
}

}  // namespace gfm::pdf
