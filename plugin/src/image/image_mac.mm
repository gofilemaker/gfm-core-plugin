// gFM Core – Bildkodierung (ImageIO) und Texterkennung (Vision) auf macOS
#include "image/image.h"

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <Vision/Vision.h>

#include <algorithm>
#include <cmath>

#include "util/util.h"

namespace gfm::image {
namespace {

struct CFRelease_ {
    void operator()(CFTypeRef r) const {
        if (r) CFRelease(r);
    }
};
template <typename T>
using CFPtr = std::unique_ptr<std::remove_pointer_t<T>, CFRelease_>;

double dict_number(CFDictionaryRef d, CFStringRef key, double fallback) {
    if (!d) return fallback;
    CFNumberRef n = static_cast<CFNumberRef>(CFDictionaryGetValue(d, key));
    double v = fallback;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v > 0 ? v : fallback;
}

// CGImage aus der Bitmap (sRGB). Ohne Transparenz als RGB, sonst RGBA nicht vormultipliziert.
CFPtr<CGImageRef> make_cgimage(const Bitmap& bmp) {
    CFPtr<CGColorSpaceRef> cs(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    CFPtr<CFDataRef> data(CFDataCreate(nullptr, bmp.rgba.data(), static_cast<CFIndex>(bmp.rgba.size())));
    CFPtr<CGDataProviderRef> prov(CGDataProviderCreateWithCFData(data.get()));
    const CGBitmapInfo info = static_cast<CGBitmapInfo>(bmp.opaque() ? kCGImageAlphaNoneSkipLast : kCGImageAlphaLast) |
                              kCGBitmapByteOrderDefault;
    CGImageRef img = CGImageCreate(static_cast<size_t>(bmp.width), static_cast<size_t>(bmp.height), 8, 32,
                                   static_cast<size_t>(bmp.width) * 4, cs.get(), info, prov.get(), nullptr, false,
                                   kCGRenderingIntentDefault);
    if (!img) throw Error(err::ImageEncodeError, "CGImage konnte nicht erzeugt werden");
    return CFPtr<CGImageRef>(img);
}

}  // namespace

bool codecs_available() { return true; }

Decoded decode(const uint8_t* data, size_t size) {
    @autoreleasepool {
        if (!data || size == 0) throw Error(err::ImageNotAnImage, "Keine Bilddaten");
        CFPtr<CFDataRef> d(CFDataCreate(nullptr, data, static_cast<CFIndex>(size)));
        CFPtr<CGImageSourceRef> src(CGImageSourceCreateWithData(d.get(), nullptr));
        if (!src || CGImageSourceGetCount(src.get()) == 0)
            throw Error(err::ImageDecodeError, "Bildformat nicht lesbar");
        CFPtr<CFDictionaryRef> props(CGImageSourceCopyPropertiesAtIndex(src.get(), 0, nullptr));
        CFPtr<CGImageRef> img(CGImageSourceCreateImageAtIndex(src.get(), 0, nullptr));
        if (!img) throw Error(err::ImageDecodeError, "Bild konnte nicht dekodiert werden");
        const size_t w = CGImageGetWidth(img.get()), h = CGImageGetHeight(img.get());
        if (w == 0 || h == 0) throw Error(err::ImageDecodeError, "Bild hat keine Größe");
        if (w > 32767 || h > 32767) throw Error(err::ImageTooLarge, "Bild größer als 32767 Pixel");

        // RGB-Bilder ohne Farbumrechnung übernehmen (wie GraphicsMagick), andere nach sRGB.
        CGColorSpaceRef own = CGImageGetColorSpace(img.get());
        CFPtr<CGColorSpaceRef> srgb(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
        CGColorSpaceRef cs = (own && CGColorSpaceGetModel(own) == kCGColorSpaceModelRGB) ? own : srgb.get();

        Decoded out;
        CFDictionaryRef pd = props.get();
        out.dpiX = dict_number(pd, kCGImagePropertyDPIWidth, 72);
        out.dpiY = dict_number(pd, kCGImagePropertyDPIHeight, out.dpiX);

        // Schneller, verlustfreier Weg: 8-Bit-RGB(A) in RGB-Farbraum unverändert übernehmen.
        // (Über eine Zeichenfläche ginge Alpha vormultipliziert verloren: 1 Stufe Rundung.)
        const CGBitmapInfo bi = CGImageGetBitmapInfo(img.get());
        const CGImageAlphaInfo ai = CGImageGetAlphaInfo(img.get());
        const bool plainOrder = (bi & kCGBitmapByteOrderMask) == kCGBitmapByteOrderDefault ||
                                (bi & kCGBitmapByteOrderMask) == kCGBitmapByteOrder32Big;
        const bool floatComp = (bi & kCGBitmapFloatComponents) != 0;
        const size_t bpc = CGImageGetBitsPerComponent(img.get()), bpp = CGImageGetBitsPerPixel(img.get());
        if (own && CGColorSpaceGetModel(own) == kCGColorSpaceModelRGB && bpc == 8 && !floatComp && plainOrder &&
            ((bpp == 32 && (ai == kCGImageAlphaLast || ai == kCGImageAlphaNoneSkipLast)) ||
             (bpp == 24 && ai == kCGImageAlphaNone))) {
            CFPtr<CFDataRef> raw(CGDataProviderCopyData(CGImageGetDataProvider(img.get())));
            const size_t row = CGImageGetBytesPerRow(img.get());
            if (raw && static_cast<size_t>(CFDataGetLength(raw.get())) >= row * (h - 1) + w * (bpp / 8)) {
                out.bitmap = Bitmap(static_cast<int>(w), static_cast<int>(h), 0, 0, 0, 255);
                const UInt8* b = CFDataGetBytePtr(raw.get());
                for (size_t y = 0; y < h; ++y) {
                    const UInt8* s = b + y * row;
                    uint8_t* d = out.bitmap.px(0, static_cast<int>(y));
                    for (size_t x = 0; x < w; ++x, s += bpp / 8, d += 4) {
                        d[0] = s[0];
                        d[1] = s[1];
                        d[2] = s[2];
                        d[3] = ai == kCGImageAlphaLast ? s[3] : 255;
                    }
                }
                return out;
            }
        }

        out.bitmap = Bitmap(static_cast<int>(w), static_cast<int>(h), 0, 0, 0, 0);
        CFPtr<CGContextRef> ctx(CGBitmapContextCreate(out.bitmap.rgba.data(), w, h, 8, w * 4, cs,
                                                      kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault));
        if (!ctx) throw Error(err::ImageDecodeError, "Zeichenfläche nicht verfügbar");
        CGContextSetBlendMode(ctx.get(), kCGBlendModeCopy);
        CGContextDrawImage(ctx.get(), CGRectMake(0, 0, w, h), img.get());
        // vormultipliziert → gerade
        auto& p = out.bitmap.rgba;
        for (size_t i = 0; i < p.size(); i += 4) {
            const unsigned a = p[i + 3];
            if (a == 255 || a == 0) continue;
            for (int k = 0; k < 3; ++k) p[i + k] = static_cast<uint8_t>(std::min(255u, (p[i + k] * 255u + a / 2) / a));
        }
        return out;
    }
}

std::vector<uint8_t> encode(const Bitmap& bmp, const std::string& format, int quality, double dpi) {
    @autoreleasepool {
        if (bmp.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
        const std::string f = utf::to_lower_ascii(format);
        const bool jpeg = f == "jpeg" || f == "jpg";
        if (!jpeg && f != "png") throw Error(err::InvalidParameter, "Format muss png oder jpeg sein");
        Bitmap flat;
        const Bitmap* src = &bmp;
        if (jpeg && !bmp.opaque()) {  // JPEG kennt keine Transparenz: auf Weiß legen
            flat = Bitmap(bmp.width, bmp.height);
            composite_over(flat, bmp, 0, 0);
            src = &flat;
        }
        CFPtr<CGImageRef> img = make_cgimage(*src);
        CFPtr<CFMutableDataRef> out(CFDataCreateMutable(nullptr, 0));
        // Typ zur Laufzeit erzeugt, kein CFSTR: ImageIO darf ihn über das Entladen des Plugins hinaus behalten.
        CFPtr<CFStringRef> type(CFStringCreateWithCString(nullptr, jpeg ? "public.jpeg" : "public.png", kCFStringEncodingASCII));
        CFPtr<CGImageDestinationRef> dst(CGImageDestinationCreateWithData(out.get(), type.get(), 1, nullptr));
        if (!dst) throw Error(err::ImageEncodeError, "Bildausgabe nicht verfügbar");
        const double q = std::clamp(quality, 0, 100) / 100.0;
        NSMutableDictionary* opts = [NSMutableDictionary dictionary];
        opts[(__bridge NSString*)kCGImagePropertyDPIWidth] = @(dpi);
        opts[(__bridge NSString*)kCGImagePropertyDPIHeight] = @(dpi);
        if (jpeg) opts[(__bridge NSString*)kCGImageDestinationLossyCompressionQuality] = @(q);
        CGImageDestinationAddImage(dst.get(), img.get(), (__bridge CFDictionaryRef)opts);
        if (!CGImageDestinationFinalize(dst.get())) throw Error(err::ImageEncodeError, "Bild konnte nicht kodiert werden");
        const UInt8* b = CFDataGetBytePtr(out.get());
        return std::vector<uint8_t>(b, b + CFDataGetLength(out.get()));
    }
}

std::string ocr_text(const Bitmap& bmp, const std::string& languages, bool fast) {
    if (@available(macOS 10.15, *)) {
        @autoreleasepool {
            if (bmp.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
            Bitmap flat(bmp.width, bmp.height);
            composite_over(flat, bmp, 0, 0);
            CFPtr<CGImageRef> img = make_cgimage(flat);

            VNRecognizeTextRequest* req = [[VNRecognizeTextRequest alloc] init];
            req.recognitionLevel = fast ? VNRequestTextRecognitionLevelFast : VNRequestTextRecognitionLevelAccurate;
            req.usesLanguageCorrection = YES;
            NSError* err = nil;
            NSArray<NSString*>* supported = nil;
            if (@available(macOS 12.0, *)) {
                supported = [req supportedRecognitionLanguagesAndReturnError:&err];
            } else {
                supported = [VNRecognizeTextRequest supportedRecognitionLanguagesForTextRecognitionLevel:req.recognitionLevel
                                                                                               revision:req.revision
                                                                                                  error:&err];
            }
            NSMutableArray<NSString*>* langs = [NSMutableArray array];
            std::vector<std::string> wanted = ocr_languages(languages), rejected;
            for (const auto& l : wanted) {
                NSString* s = [NSString stringWithUTF8String:l.c_str()];
                if (!supported || [supported containsObject:s]) [langs addObject:s];
                else rejected.push_back(l);
            }
            if (langs.count == 0) {
                std::vector<std::string> sup;
                for (NSString* s in supported) sup.push_back(s.UTF8String);
                std::vector<std::string> q;
                for (const auto& s : sup) q.push_back(json::quote(s));
                std::vector<std::string> r;
                for (const auto& s : rejected) r.push_back(json::quote(s));
                throw Error(err::OcrError, "Sprache wird von der Texterkennung nicht unterstützt",
                            json::object({{"languages", json::array(r)}, {"supported", json::array(q)}}));
            }
            req.recognitionLanguages = langs;
            if (@available(macOS 13.0, *)) req.automaticallyDetectsLanguage = NO;

            VNImageRequestHandler* handler = [[VNImageRequestHandler alloc] initWithCGImage:img.get() options:@{}];
            if (![handler performRequests:@[ req ] error:&err])
                throw Error(err::OcrError, std::string("Texterkennung fehlgeschlagen: ") +
                                               (err ? err.localizedDescription.UTF8String : "unbekannt"));

            struct Line {
                double top, bottom, left;
                std::string text;
            };
            std::vector<Line> lines;
            for (VNRecognizedTextObservation* o in req.results) {
                VNRecognizedText* best = [[o topCandidates:1] firstObject];
                if (!best || best.string.length == 0) continue;
                const CGRect r = o.boundingBox;  // normiert, Ursprung unten links
                lines.push_back({1.0 - CGRectGetMaxY(r), 1.0 - CGRectGetMinY(r), CGRectGetMinX(r), best.string.UTF8String});
            }
            // Lesereihenfolge: Zeilen, deren senkrechte Mitte innerhalb der anderen liegt, gehören zusammen.
            std::sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.top < b.top; });
            std::vector<std::vector<Line>> rows;
            for (const auto& l : lines) {
                const double mid = (l.top + l.bottom) / 2;
                if (!rows.empty()) {
                    const Line& ref = rows.back().front();
                    if (mid >= ref.top && mid <= ref.bottom) {
                        rows.back().push_back(l);
                        continue;
                    }
                }
                rows.push_back({l});
            }
            std::string text;
            for (auto& row : rows) {
                std::sort(row.begin(), row.end(), [](const Line& a, const Line& b) { return a.left < b.left; });
                if (!text.empty()) text += '\r';
                for (size_t i = 0; i < row.size(); ++i) text += (i ? " " : "") + row[i].text;
            }
            return text;
        }
    }
    throw Error(err::NotSupportedOnPlatform, "Texterkennung braucht macOS 10.15 oder neuer");
}

}  // namespace gfm::image
