// gFM Core – Windows-Selbsttest (Block 10c): Bilder (WIC, auch mehrseitiges TIFF), Texterkennung
// (Windows.Media.Ocr), PDF aus Bildern und die Systemdienste für Drucker, Scanner und Dateidialoge – ohne
// FileMaker, in etwa 10 Sekunden. Scanner werden mit denselben WIA-Deklarationen gelesen wie im Plugin
// (util/wia_win.h); Fortschrittsfenster und Dialoge prüft der Handtest (docs/tests/plattformtest.md W8/W9).
//
// Gebaut von tools/build-cross.sh win-x64 tests, ausgeliefert in gFM-Core-<version>-selbsttest.zip.
// Aufruf auf dem Testrechner:  gfm_windows_selftest.exe   (Ausgabe in der Konsole, Exit-Code 0 = alles gut)
// Er verändert nichts am System: Drucker, Scanner und Dialoge werden nur aufgezählt bzw. erzeugt, nicht benutzt.
// Die erzeugte Beispiel-PDF liegt danach in %TEMP%\gfm-windows-selbsttest.pdf zum Ansehen.
#include "util/win.h"
#include "util/wia_win.h"

#include <shobjidl.h>
#include <winspool.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "image/image.h"
#include "pdf/image_pdf.h"
#include "pdf/pdf.h"
#include "util/util.h"

namespace {

using gfm::image::Bitmap;
using gfm::win::Com;

int g_failed = 0, g_passed = 0, g_skipped = 0;

void check(bool ok, const char* expr, const char* file, int line) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FEHLER %s:%d: %s\n", file, line, expr);
    }
}
#define CHECK(x) check((x), #x, __FILE__, __LINE__)

template <typename F>
bool throws_code(F f, const char* code) {
    try {
        f();
    } catch (const gfm::Error& e) {
        return e.code == code;
    }
    return false;
}

Bitmap pattern(int w, int h) {
    Bitmap b(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = b.px(x, y);
            p[0] = static_cast<uint8_t>(x * 255 / (w - 1));
            p[1] = static_cast<uint8_t>(y * 255 / (h - 1));
            p[2] = static_cast<uint8_t>((x + y) * 255 / (w + h - 2));  // glatte Verläufe: JPEG vergleichbar
            p[3] = static_cast<uint8_t>(x < w / 2 ? 255 : 128);
        }
    return b;
}

double mean_diff(const Bitmap& a, const Bitmap& b) {
    if (a.width != b.width || a.height != b.height) return 1e9;
    double s = 0;
    for (size_t i = 0; i < a.rgba.size(); i += 4)
        for (int k = 0; k < 3; ++k) s += std::fabs(double(a.rgba[i + k]) - double(b.rgba[i + k]));
    return s / (a.rgba.size() / 4 * 3);
}

// PNG ohne pHYs-Block (Auflösung nicht angegeben)
std::vector<uint8_t> strip_phys(std::vector<uint8_t> png) {
    for (size_t p = 8; p + 12 <= png.size();) {
        const uint32_t len = (uint32_t(png[p]) << 24) | (uint32_t(png[p + 1]) << 16) | (uint32_t(png[p + 2]) << 8) | png[p + 3];
        if (std::memcmp(&png[p + 4], "pHYs", 4) == 0) {
            png.erase(png.begin() + static_cast<long>(p), png.begin() + static_cast<long>(p + 12 + len));
            return png;
        }
        p += 12 + len;
    }
    return png;
}

void test_images() {
    std::printf("Bilder (WIC)\n");
    namespace img = gfm::image;
    const Bitmap src = pattern(64, 32);
    // PNG: verlustfrei hin und zurück, mit Auflösung
    const auto png = img::encode(src, "png", 90, 150);
    const img::Decoded d = img::decode(png.data(), png.size());
    CHECK(d.bitmap.width == 64 && d.bitmap.height == 32 && d.bitmap.rgba == src.rgba);
    CHECK(std::fabs(d.dpiX - 150) < 0.5 && std::fabs(d.dpiY - 150) < 0.5);
    const auto bare = strip_phys(png);
    CHECK(bare.size() < png.size());
    const img::Decoded d2 = img::decode(bare.data(), bare.size());
    CHECK(d2.dpiX == 72 && d2.dpiY == 72);  // wie macOS ImageIO
    // JPEG: Größe, Auflösung, Farben nahe am Original (auf Weiß gelegt)
    Bitmap opaque(64, 32);
    img::composite_over(opaque, src, 0, 0);
    const auto jpg = img::encode(src, "jpeg", 92, 200);
    CHECK(jpg.size() > 100 && jpg[0] == 0xFF && jpg[1] == 0xD8);
    const img::Decoded dj = img::decode(jpg.data(), jpg.size());
    CHECK(dj.bitmap.width == 64 && dj.bitmap.height == 32);
    CHECK(std::fabs(dj.dpiX - 200) < 0.5);
    const double diff = mean_diff(dj.bitmap, opaque);
    std::printf("   JPEG Qualität 92: mittlere Abweichung %.2f\n", diff);
    CHECK(diff < 10);
    // JPEG wie von macOS (ImageIO): JFIF ohne Einheit, 300 dpi im EXIF → wie unter macOS 300; ohne EXIF 72
    {
        static const uint8_t exif[] = {0xFF, 0xE1, 0x00, 0x4A, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 3,
                                       0x01, 0x1A, 0, 5, 0, 0, 0, 1, 0, 0, 0, 50, 0x01, 0x1B, 0, 5, 0, 0, 0, 1, 0, 0, 0, 58,
                                       0x01, 0x28, 0, 3, 0, 0, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0,
                                       0, 0, 1, 0x2C, 0, 0, 0, 1, 0, 0, 1, 0x2C, 0, 0, 0, 1};
        static const uint8_t app0[] = {0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};
        std::vector<uint8_t> mac(jpg.begin(), jpg.begin() + 2);  // SOI
        mac.insert(mac.end(), app0, app0 + sizeof app0);
        size_t p = 2;  // eigene JFIF/EXIF-Segmente von WIC weglassen, Rest unverändert
        while (p + 4 <= jpg.size() && jpg[p] == 0xFF && (jpg[p + 1] == 0xE0 || jpg[p + 1] == 0xE1))
            p += 2 + ((jpg[p + 2] << 8) | jpg[p + 3]);
        std::vector<uint8_t> ohne = mac;
        ohne.insert(ohne.end(), jpg.begin() + static_cast<long>(p), jpg.end());
        const img::Decoded d0 = img::decode(ohne.data(), ohne.size());
        CHECK(d0.dpiX == 72 && d0.dpiY == 72);
        mac.insert(mac.end(), exif, exif + sizeof exif);
        mac.insert(mac.end(), jpg.begin() + static_cast<long>(p), jpg.end());
        const img::Decoded d3 = img::decode(mac.data(), mac.size());
        std::printf("   JPEG mit EXIF-Auflösung: %.1f dpi (macOS: 300)\n", d3.dpiX);
        CHECK(std::fabs(d3.dpiX - 300) < 0.5 && std::fabs(d3.dpiY - 300) < 0.5);
        CHECK(mean_diff(d3.bitmap, dj.bitmap) == 0);
    }
    // BMP (kein PNG/JPEG): 2×2, unten links rot, unten rechts grün, oben links blau, oben rechts weiß
    const uint8_t bmp[] = {'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 24, 0,
                           0, 0, 0, 0, 16, 0, 0, 0, 0x13, 0x0B, 0, 0, 0x13, 0x0B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                           0, 0, 255, 0, 255, 0, 0, 0,          // unterste Zeile: rot, grün (+ 2 Füllbytes)
                           255, 0, 0, 255, 255, 255, 0, 0};     // oberste Zeile: blau, weiß
    const img::Decoded db = img::decode(bmp, sizeof bmp);
    CHECK(db.bitmap.width == 2 && db.bitmap.height == 2);
    CHECK(db.bitmap.px(0, 1)[0] == 255 && db.bitmap.px(0, 1)[1] == 0 && db.bitmap.px(1, 1)[1] == 255);
    CHECK(db.bitmap.px(0, 0)[2] == 255 && db.bitmap.px(1, 0)[0] == 255 && db.bitmap.px(1, 0)[2] == 255);
    // TIFF (Scanner): zwei Seiten schreiben, beide wieder lesen; 24 Bit auf Weiß, verlustfrei
    {
        Bitmap second(40, 20, 200, 30, 30, 255);
        const auto tif = img::encode_tiff({opaque, second}, 200);
        CHECK(tif.size() > 8 && ((tif[0] == 'I' && tif[1] == 'I') || (tif[0] == 'M' && tif[1] == 'M')));
        const std::vector<img::Decoded> pages = img::decode_pages(tif.data(), tif.size());
        std::printf("   TIFF: %zu Seiten, %.0f dpi\n", pages.size(), pages.empty() ? 0.0 : pages[0].dpiX);
        CHECK(pages.size() == 2);
        if (pages.size() == 2) {
            CHECK(pages[0].bitmap.width == 64 && pages[0].bitmap.height == 32 && mean_diff(pages[0].bitmap, opaque) == 0);
            CHECK(pages[1].bitmap.width == 40 && pages[1].bitmap.height == 20 && mean_diff(pages[1].bitmap, second) == 0);
            CHECK(std::fabs(pages[0].dpiX - 200) < 0.5 && std::fabs(pages[1].dpiX - 200) < 0.5);
        }
        const img::Decoded first = img::decode(tif.data(), tif.size());  // erste Seite, Auflösung aus dem Kopf
        CHECK(first.bitmap.width == 64 && std::fabs(first.dpiX - 200) < 0.5);
        CHECK(img::decode_pages(png.data(), png.size()).size() == 1);
    }
    // Fehlerfälle
    const uint8_t junk[] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(throws_code([&] { img::decode(junk, sizeof junk); }, "IMAGE_DECODE_ERROR"));
    CHECK(throws_code([&] { img::encode(src, "gif"); }, "INVALID_PARAMETER"));
}

// Text mit GDI in eine Bitmap zeichnen (Arial, schwarz auf weiß)
Bitmap render_text(const std::vector<std::wstring>& lines, int w, int h, int px) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;  // von oben
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP hb = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldB = SelectObject(dc, hb);
    RECT r{0, 0, w, h};
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Arial");
    HGDIOBJ oldF = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    int y = px / 2;
    for (const auto& l : lines) {
        TextOutW(dc, px / 2, y, l.c_str(), static_cast<int>(l.size()));
        y += px * 3 / 2;
    }
    GdiFlush();
    Bitmap out(w, h);
    const uint8_t* s = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < out.rgba.size(); i += 4) {
        out.rgba[i] = s[i + 2];
        out.rgba[i + 1] = s[i + 1];
        out.rgba[i + 2] = s[i];
        out.rgba[i + 3] = 255;
    }
    SelectObject(dc, oldF);
    SelectObject(dc, oldB);
    DeleteObject(f);
    DeleteObject(hb);
    DeleteDC(dc);
    return out;
}

// Erste von Windows erkennbare Sprache aus den Angaben einer OCR_ERROR-Meldung ("supported": [...])
std::string first_supported(const gfm::Error& e) {
    try {
        const gfm::json::Value v = gfm::json::parse(e.detail);
        const gfm::json::Value* list = v.get("supported");
        if (list && list->is(gfm::json::Value::Type::Array) && !list->items.empty()) return list->items.front().text();
    } catch (...) {
    }
    return {};
}

void test_ocr() {
    std::printf("Texterkennung (Windows.Media.Ocr)\n");
    const Bitmap page = render_text({L"Rechnung Nr. 2026-0042", L"Gesamtbetrag 1.234,56 EUR"}, 900, 200, 32);
    std::string lang = "deu";
    for (int attempt = 0; attempt < 2; ++attempt) {
        try {
            const std::string text = gfm::image::ocr_text(page, lang);
            std::printf("   erkannt (%s): %s\n", lang.c_str(), text.c_str());
            CHECK(text.find("2026-0042") != std::string::npos);
            if (lang == "deu") CHECK(text.find("1.234,56") != std::string::npos);
            CHECK(text.find('\r') != std::string::npos);  // zwei Zeilen, getrennt wie in FileMaker
            break;
        } catch (const gfm::Error& e) {
            const std::string fallback = attempt == 0 ? first_supported(e) : std::string();
            if (e.code == "OCR_ERROR" && !fallback.empty()) {  // kein deutsches Sprachpaket: mit installierter Sprache prüfen
                std::printf("   Deutsch nicht installiert, prüfe mit %s (für gFM: Sprachpaket Deutsch mit Texterkennung)\n",
                            fallback.c_str());
                lang = fallback;
                continue;
            }
            if (e.code == "OCR_ERROR" && std::string(e.what()).find("Sprache") != std::string::npos) {
                ++g_skipped;
                std::printf("   AUSGELASSEN: %s %s\n", e.what(), e.detail.c_str());
            } else {
                ++g_failed;
                std::printf("FEHLER Texterkennung: %s %s %s\n", e.code.c_str(), e.what(), e.detail.c_str());
            }
            break;
        }
    }
    CHECK(throws_code([&] { gfm::image::ocr_text(page, "xx-YY"); }, "OCR_ERROR"));
}

void test_pdf() {
    std::printf("PDF aus Bildern (Scan)\n");
    std::vector<gfm::pdf::ImagePage> pages;
    const Bitmap text = render_text({L"gFM Core Windows-Selbsttest", L"Seite 1: Bitmap (Flate)"}, 1240, 400, 40);
    gfm::pdf::ImagePage p1;
    p1.width = text.width;
    p1.height = text.height;
    p1.rgba = text.rgba;
    p1.dpiX = p1.dpiY = 150;
    pages.push_back(p1);
    const auto jpg = gfm::image::encode(render_text({L"Seite 2: JPEG (DCT)"}, 1240, 400, 40), "jpeg", 85, 150);
    gfm::pdf::ImagePage p2;
    p2.jpeg.assign(reinterpret_cast<const char*>(jpg.data()), jpg.size());
    p2.dpiX = p2.dpiY = 150;
    pages.push_back(p2);
    const std::string pdf = gfm::pdf::images_to_pdf(pages, "gFM Core Windows-Selbsttest");
    CHECK(gfm::pdf::Document::parse(pdf).page_count() == 2);
    std::error_code ec;
    const auto target = std::filesystem::temp_directory_path(ec) / L"gfm-windows-selbsttest.pdf";
    std::ofstream(target, std::ios::binary).write(pdf.data(), static_cast<std::streamsize>(pdf.size()));
    std::printf("   Beispiel zum Ansehen: %s\n", gfm::win::narrow(target.wstring().c_str()).c_str());
}

void test_services() {
    std::printf("Systemdienste (nur aufzählen, nichts ändern)\n");
    gfm::win::ComInit com;
    // Drucker (wie im Plugin: Stufe 4, ohne Druckserver zu fragen)
    DWORD need = 0, count = 0;
    EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4, nullptr, 0, &need, &count);
    std::vector<BYTE> buf(need ? need : 1);
    const BOOL ok = EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4, buf.data(), need, &need, &count);
    CHECK(ok || need == 0);
    wchar_t def[512];
    DWORD n = 512;
    const bool hasDefault = GetDefaultPrinterW(def, &n);
    std::printf("   Drucker: %lu, Standard: %s\n", static_cast<unsigned long>(count), hasDefault ? gfm::win::narrow(def).c_str() : "(keiner)");
    // Dateidialoge
    Com<IFileOpenDialog> fod;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, fod.put_void())));
    Com<IFileSaveDialog> fsd;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileSaveDialog, fsd.put_void())));
    // Scanner (WIA 2.0) – Gerätedaten über dieselbe Schnittstellendeklaration wie Scan.* (wia::Props)
    Com<IWiaDevMgr2> mgr;
    const HRESULT hr = CoCreateInstance(CLSID_WiaDevMgr2, nullptr, CLSCTX_LOCAL_SERVER, IID_IWiaDevMgr2, mgr.put_void());
    if (FAILED(hr)) {  // Dienst „Windows-Bilderfassung“ (stisvc) aus – auf Servern und VMs üblich
        ++g_skipped;
        std::printf("   AUSGELASSEN: WIA nicht verfügbar: %s (Dienst „Windows-Bilderfassung“ starten, wenn hier gescannt wird)\n",
                    gfm::win::hresult_text(hr).c_str());
        return;
    }
    Com<IEnumWIA_DEV_INFO> en;
    CHECK(SUCCEEDED(mgr->EnumDeviceInfo(WIA_DEVINFO_ENUM_LOCAL, en.put())) && en);
    int devices = 0;
    for (int guard = 0; en && guard < 64; ++guard) {
        Com<gfm::wia::Props> ps;
        if (gfm::wia::next_device(en.get(), ps) != S_OK) break;
        ++devices;
        LONG type = 0;
        const bool typed = gfm::wia::read_long(ps.get(), WIA_DIP_DEV_TYPE, type);
        const std::string name = gfm::wia::read_text(ps.get(), WIA_DIP_DEV_NAME);
        const std::string id = gfm::wia::read_text(ps.get(), WIA_DIP_DEV_ID);
        ULONG props = 0;
        const HRESULT hc = ps->GetCount(&props);  // WIA-eigene Methode hinter den IPropertyStorage-Methoden
        std::printf("   WIA-Gerät: %s (%s, %lu Eigenschaften)\n", name.c_str(),
                    typed && GET_STIDEVICE_TYPE(type) == StiDeviceTypeScanner ? "Scanner" : "andere Art", static_cast<unsigned long>(props));
        CHECK(typed && !name.empty() && !id.empty());
        CHECK(SUCCEEDED(hc) && props > 0);
    }
    if (devices == 0) std::printf("   keine WIA-Geräte – Scanner-Schnittstelle erst mit angeschlossenem Scanner prüfbar (Handtest W13)\n");
}

}  // namespace

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::printf("gFM Core Windows-Selbsttest %s\n", GFM_VERSION);
    struct Step {
        const char* name;
        void (*fn)();
    };
    for (const Step& s : {Step{"Bilder", test_images}, Step{"Texterkennung", test_ocr}, Step{"PDF", test_pdf},
                          Step{"Systemdienste", test_services}}) {
        try {
            s.fn();
        } catch (const gfm::Error& e) {
            ++g_failed;
            std::printf("FEHLER %s: %s %s %s\n", s.name, e.code.c_str(), e.what(), e.detail.c_str());
        } catch (const std::exception& e) {
            ++g_failed;
            std::printf("FEHLER %s: %s\n", s.name, e.what());
        }
    }
    std::printf("%d Prüfungen bestanden, %d fehlgeschlagen, %d ausgelassen\n", g_passed, g_failed, g_skipped);
    return g_failed == 0 ? 0 : 1;
}
