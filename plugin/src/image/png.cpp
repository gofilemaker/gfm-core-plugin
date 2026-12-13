// gFM Core – PNG schreiben mit zlib (plattformneutral)
//
// Für Barcodes und QR-Codes auf allen Plattformen (Windows/Linux ohne Bildbibliothek des Systems).
// Graustufen, wenn alle Pixel grau und deckend sind (Barcodes), sonst RGB bzw. RGBA. pHYs mit der Auflösung.
#include <zlib.h>

#include <cmath>

#include "image/image.h"
#include "util/util.h"

namespace gfm::image {
namespace {

void put32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(static_cast<uint8_t>(x >> 24));
    v.push_back(static_cast<uint8_t>(x >> 16));
    v.push_back(static_cast<uint8_t>(x >> 8));
    v.push_back(static_cast<uint8_t>(x));
}

void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put32(out, static_cast<uint32_t>(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, out.data() + start, static_cast<uInt>(out.size() - start));
    put32(out, static_cast<uint32_t>(crc));
}

}  // namespace

std::vector<uint8_t> encode_png(const Bitmap& bmp, double dpi) {
    if (bmp.empty()) throw Error(err::InvalidParameter, "Leeres Bild");
    bool gray = true, opaque = true;
    for (size_t i = 0; i < bmp.rgba.size(); i += 4) {
        if (bmp.rgba[i + 3] != 255) opaque = false;
        if (bmp.rgba[i] != bmp.rgba[i + 1] || bmp.rgba[i] != bmp.rgba[i + 2]) gray = false;
    }
    const int channels = gray && opaque ? 1 : (opaque ? 3 : 4);
    const uint8_t colorType = channels == 1 ? 0 : (channels == 3 ? 2 : 6);
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(bmp.height) * (static_cast<size_t>(bmp.width) * channels + 1));
    for (int y = 0; y < bmp.height; ++y) {
        raw.push_back(0);  // Filter: keiner
        for (int x = 0; x < bmp.width; ++x) {
            const uint8_t* p = bmp.px(x, y);
            for (int c = 0; c < channels; ++c) raw.push_back(p[c]);
        }
    }
    uLongf len = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> z(len);
    if (compress2(z.data(), &len, raw.data(), static_cast<uLong>(raw.size()), 9) != Z_OK)
        throw Error(err::Internal, "PNG: Komprimieren fehlgeschlagen");
    z.resize(len);

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    put32(ihdr, static_cast<uint32_t>(bmp.width));
    put32(ihdr, static_cast<uint32_t>(bmp.height));
    ihdr.insert(ihdr.end(), {8, colorType, 0, 0, 0});
    chunk(out, "IHDR", ihdr);
    if (dpi > 0) {
        std::vector<uint8_t> phys;
        const uint32_t ppm = static_cast<uint32_t>(std::lround(dpi / 0.0254));
        put32(phys, ppm);
        put32(phys, ppm);
        phys.push_back(1);  // Meter
        chunk(out, "pHYs", phys);
    }
    chunk(out, "IDAT", z);
    chunk(out, "IEND", {});
    return out;
}

}  // namespace gfm::image
