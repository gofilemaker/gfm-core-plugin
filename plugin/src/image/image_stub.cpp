// gFM Core – Bildkodierung und Texterkennung auf Linux (ohne Umsetzung; macOS: image_mac.mm, Windows: image_win.cpp)
//
// Linux käme mit libpng/libjpeg bzw. Tesseract; FileMaker Server braucht es in gFM bisher nicht.
// PNG schreiben geht überall (png.cpp). Sonst melden die Funktionen bis dahin NOT_SUPPORTED_ON_PLATFORM; Geometrie, Skalieren, Drehen und
// Überlagern (image.cpp) sowie das Erzeugen der Barcode-Bitmap laufen überall.
#include "image/image.h"

#include "util/util.h"

namespace gfm::image {

bool codecs_available() { return false; }

Decoded decode(const uint8_t*, size_t) {
    throw Error(err::NotSupportedOnPlatform, "Bilder lesen ist auf dieser Plattform noch nicht umgesetzt");
}

std::vector<uint8_t> encode(const Bitmap& bmp, const std::string& format, int, double dpi) {
    if (utf::to_lower_ascii(format) == "png") return encode_png(bmp, dpi);  // png.cpp (zlib)
    throw Error(err::NotSupportedOnPlatform, "JPEG schreiben ist auf dieser Plattform noch nicht umgesetzt");
}

std::string ocr_text(const Bitmap&, const std::string&, bool) {
    throw Error(err::NotSupportedOnPlatform, "Texterkennung ist auf dieser Plattform noch nicht umgesetzt");
}

}  // namespace gfm::image
