// gFM Core – Bilder im Speicher (SDK-unabhängig, ohne FileMaker testbar)
//
// Ersetzt die in gFM benutzten MBS-GMImage-Funktionen zustandslos: Statt einer Bildnummer, die
// mit GMImage.Destroy freigegeben werden muss, gehen Container hinein und heraus. Die
// Geometrie-Angaben folgen GraphicsMagick ("20%", "120x80", "120x80!", "120x80>", …).
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gfm::image {

// 8 Bit je Kanal, RGBA, nicht vormultipliziert, Zeilen von oben nach unten.
struct Bitmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;

    Bitmap() = default;
    Bitmap(int w, int h, uint8_t r = 255, uint8_t g = 255, uint8_t b = 255, uint8_t a = 255);
    bool empty() const { return width <= 0 || height <= 0; }
    uint8_t* px(int x, int y) { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
    const uint8_t* px(int x, int y) const { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
    bool opaque() const;  // alle Alphawerte 255
};

// Zielgröße für eine Geometrie wie bei GraphicsMagick (GMImage.Scale):
//   "N%" / "N%xM%"  Prozent je Achse          "W" / "Wx"  Breite W, Höhe im Verhältnis
//   "xH"            Höhe H, Breite im Verhältnis
//   "WxH"           größte Größe, die in W×H passt (Seitenverhältnis bleibt)
//   "WxH!"          genau W×H                  ">" nur verkleinern, "<" nur vergrößern
// Ergebnis mindestens 1×1. Wirft gfm::Error (INVALID_PARAMETER) bei unlesbarer Angabe.
std::pair<int, int> geometry_size(int width, int height, const std::string& geometry);

// Skaliert per Flächenmittel (jede Zielzelle mittelt die überdeckten Quellpixel, gewichtet nach
// Fläche; Alpha vormultipliziert) – entspricht GraphicsMagick ScaleImage bis auf Rundung.
Bitmap scale(const Bitmap& src, int width, int height);

// Dreht um ein Vielfaches von 90 Grad, positiv = im Uhrzeigersinn (wie GMImage.Rotate).
// Andere Winkel: gfm::Error (INVALID_PARAMETER).
Bitmap rotate(const Bitmap& src, int degrees);

// Lage wie GraphicsMagick GravityType: 1 NorthWest … 5 Center … 9 SouthEast (0/10 = NorthWest).
// Akzeptiert die Zahl oder den Namen ("CenterGravity", "Center", "center").
int gravity_from(const std::string& text);
std::pair<int, int> gravity_offset(int gravity, int baseW, int baseH, int overW, int overH);

// Legt overlay mit dem Operator "Over" auf base (GMImage.Composite …; 1).
void composite_over(Bitmap& base, const Bitmap& overlay, int x, int y);

// Auflösung aus dem Dateikopf so, wie ImageIO sie liest: PNG pHYs (Einheit Meter), JPEG JFIF mit Einheit
// (1 = Zoll, 2 = cm), sonst JPEG-EXIF (IFD0 XResolution/YResolution, ResolutionUnit 2 = Zoll, 3 = cm),
// BMP Pixel je Meter, TIFF wie EXIF. ImageIO schreibt JFIF „ohne Einheit“ und die dpi ins EXIF; Windows (WIC)
// liest nur JFIF und meldet ohne Angabe 96 – deshalb hier. None: Format ohne Angabe (dann 72 dpi wie ImageIO);
// NotApplicable: anderes Format (GIF …).
enum class HeaderDpi { None, Found, NotApplicable };
HeaderDpi header_dpi(const uint8_t* data, size_t size, double& dpiX, double& dpiY);

// ---- Kodierung (plattformabhängig: macOS ImageIO, Windows WIC; sonst NOT_SUPPORTED_ON_PLATFORM) ----
struct Decoded {
    Bitmap bitmap;
    double dpiX = 72, dpiY = 72;
};
Decoded decode(const uint8_t* data, size_t size);
// format "png" oder "jpeg"; quality 0..100 (nur JPEG); dpi für pHYs/JFIF.
std::vector<uint8_t> encode(const Bitmap& bmp, const std::string& format, int quality = 90, double dpi = 72);
bool codecs_available();
// PNG ohne Systembibliothek (zlib, png.cpp): auf allen Plattformen, für Barcodes und QR-Codes.
std::vector<uint8_t> encode_png(const Bitmap& bmp, double dpi = 72);

#if defined(_WIN32)
// Nur Windows (WIC), für den Scanner: alle Seiten einer Bilddatei (mehrseitiges TIFF; sonst eine Seite) und
// TIFF schreiben (24 Bit auf Weiß, eine Seite je Bitmap). Seiten ab der zweiten nehmen die Auflösung von WIC,
// ohne Angabe die der ersten Seite.
std::vector<Decoded> decode_pages(const uint8_t* data, size_t size);
std::vector<uint8_t> encode_tiff(const std::vector<Bitmap>& pages, double dpi);
#endif

// ---- Texterkennung (macOS: Vision, wie GetLiveText; sonst NOT_SUPPORTED_ON_PLATFORM) ---------
// languages: ISO 639-3 wie bei Tesseract/MBS ("deu", "eng+deu") oder BCP 47 ("de-DE"); leer = Deutsch.
// Ergebnis: Zeilen in Lesereihenfolge, getrennt durch CR (FileMaker-Absatz).
std::string ocr_text(const Bitmap& bmp, const std::string& languages, bool fast = false);
// "deu+eng" → {"de-DE","en-US"}; unbekannte Codes bleiben wie angegeben.
std::vector<std::string> ocr_languages(const std::string& languages);

}  // namespace gfm::image
