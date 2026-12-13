// gFM Core – Prüfhilfen für die Unit-Tests (macOS): Barcodes mit Vision lesen, Text zeichnen.
// Gehört nicht zum Plugin; prüft unabhängig von Zint, ob ein erzeugter Code lesbar ist.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <Vision/Vision.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "image/image.h"

namespace gfm::testprobe {

namespace {
// Weißer Rand von 10 % (mind. 16 px): Zint erzeugt wie MBS keine Ruhezone, Leser brauchen eine.
CGImageRef to_cgimage(const image::Bitmap& src) {
    const int m = std::max(16, std::max(src.width, src.height) / 10);
    image::Bitmap flat(src.width + 2 * m, src.height + 2 * m);
    image::composite_over(flat, src, m, m);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CFDataRef data = CFDataCreate(nullptr, flat.rgba.data(), static_cast<CFIndex>(flat.rgba.size()));
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGImageRef img = CGImageCreate(flat.width, flat.height, 8, 32, flat.width * 4, cs,
                                   kCGImageAlphaNoneSkipLast | kCGBitmapByteOrderDefault, prov, nullptr, false,
                                   kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);
    CFRelease(data);
    CGColorSpaceRelease(cs);
    return img;
}
}  // namespace

// Liefert (Symbologie, Inhalt) aller erkannten Codes; Symbologie wie Vision sie nennt.
std::vector<std::pair<std::string, std::string>> detect_barcodes(const image::Bitmap& bmp) {
    std::vector<std::pair<std::string, std::string>> out;
    @autoreleasepool {
        CGImageRef img = to_cgimage(bmp);
        VNDetectBarcodesRequest* req = [[VNDetectBarcodesRequest alloc] init];
        VNImageRequestHandler* h = [[VNImageRequestHandler alloc] initWithCGImage:img options:@{}];
        NSError* err = nil;
        if ([h performRequests:@[ req ] error:&err]) {
            for (VNBarcodeObservation* o in req.results)
                out.emplace_back(o.symbology ? o.symbology.UTF8String : "", o.payloadStringValue ? o.payloadStringValue.UTF8String : "");
        }
        CGImageRelease(img);
    }
    return out;
}

// Schwarzer Text auf Weiß (Helvetica), linksbündig, eine Zeile je "\n".
image::Bitmap render_text(const std::string& text, int width, int height, double size) {
    image::Bitmap bmp(width, height);
    @autoreleasepool {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(bmp.rgba.data(), width, height, 8, width * 4, cs,
                                                 kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault);
        CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
        CGContextFillRect(ctx, CGRectMake(0, 0, width, height));
        CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), size, nullptr);
        NSString* all = [NSString stringWithUTF8String:text.c_str()];
        NSArray<NSString*>* lines = [all componentsSeparatedByString:@"\n"];
        double y = height - size * 1.6;
        for (NSString* line in lines) {
            NSDictionary* attrs = @{(__bridge NSString*)kCTFontAttributeName : (__bridge id)font,
                                    (__bridge NSString*)kCTForegroundColorFromContextAttributeName : @YES};
            NSAttributedString* as = [[NSAttributedString alloc] initWithString:line attributes:attrs];
            CTLineRef l = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)as);
            CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
            CGContextSetTextPosition(ctx, size, y);
            CTLineDraw(l, ctx);
            CFRelease(l);
            y -= size * 1.5;
        }
        CFRelease(font);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
    }
    return bmp;  // deckend: vormultipliziert = gerade
}


// ---- PDF (Quartz, wie FileMaker Pro auf dem Mac sie schreibt) ---------------------------------------
// Eine Rechnungsseite je Eintrag: Text in Helvetica, Times und Courier (mit Umlauten und €), Linien,
// gefüllte Fläche; Titel/Ersteller als Metadaten.
std::string make_pdf(const std::vector<std::string>& pages, const std::string& title) {
    std::string out;
    @autoreleasepool {
        CFMutableDataRef data = CFDataCreateMutable(nullptr, 0);
        CGDataConsumerRef cons = CGDataConsumerCreateWithCFData(data);
        CGRect box = CGRectMake(0, 0, 595, 842);
        NSDictionary* aux = @{(__bridge NSString*)kCGPDFContextTitle : [NSString stringWithUTF8String:title.c_str()],
                              (__bridge NSString*)kCGPDFContextCreator : @"gFM Core Unit-Test"};
        CGContextRef ctx = CGPDFContextCreate(cons, &box, (__bridge CFDictionaryRef)aux);
        const char* fonts[] = {"Helvetica", "Times-Roman", "Courier"};
        for (const std::string& page : pages) {
            CGPDFContextBeginPage(ctx, nullptr);
            CGContextSetRGBFillColor(ctx, 0.9, 0.93, 1.0, 1);
            CGContextFillRect(ctx, CGRectMake(40, 700, 515, 60));
            CGContextSetRGBStrokeColor(ctx, 0.2, 0.2, 0.2, 1);
            CGContextSetLineWidth(ctx, 0.8);
            CGContextStrokeRect(ctx, CGRectMake(40, 100, 515, 560));
            NSString* all = [NSString stringWithUTF8String:page.c_str()];
            NSArray<NSString*>* lines = [all componentsSeparatedByString:@"\n"];
            double y = 730;
            int k = 0;
            for (NSString* line in lines) {
                CTFontRef font = CTFontCreateWithName((__bridge CFStringRef)[NSString stringWithUTF8String:fonts[k % 3]], k ? 11 : 18, nullptr);
                NSDictionary* attrs = @{(__bridge NSString*)kCTFontAttributeName : (__bridge id)font,
                                        (__bridge NSString*)kCTForegroundColorFromContextAttributeName : @YES};
                NSAttributedString* as = [[NSAttributedString alloc] initWithString:line attributes:attrs];
                CTLineRef l = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)as);
                CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
                CGContextSetTextPosition(ctx, 50, y);
                CTLineDraw(l, ctx);
                CFRelease(l);
                CFRelease(font);
                y -= k ? 16 : 40;
                ++k;
            }
            CGPDFContextEndPage(ctx);
        }
        CGPDFContextClose(ctx);
        CGContextRelease(ctx);
        CGDataConsumerRelease(cons);
        out.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(data)), static_cast<size_t>(CFDataGetLength(data)));
        CFRelease(data);
    }
    return out;
}

namespace {
CGPDFDocumentRef open_pdf(const std::string& pdf) {
    CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(pdf.data()), static_cast<CFIndex>(pdf.size()));
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(prov);
    CGDataProviderRelease(prov);
    CFRelease(data);
    return doc;
}

std::string pdf_text(CGPDFStringRef s) {
    if (!s) return {};
    CFStringRef cf = CGPDFStringCopyTextString(s);
    if (!cf) return {};
    const char* u = [(__bridge NSString*)cf UTF8String];
    std::string r = u ? u : "";
    CFRelease(cf);
    return r;
}

void collect_files(CGPDFDictionaryRef node, int depth, std::vector<std::pair<std::string, std::string>>& out) {
    if (!node || depth > 16) return;
    CGPDFArrayRef names = nullptr;
    if (CGPDFDictionaryGetArray(node, "Names", &names)) {
        const size_t n = CGPDFArrayGetCount(names);
        for (size_t k = 0; k + 1 < n; k += 2) {
            CGPDFStringRef key = nullptr;
            CGPDFDictionaryRef fs = nullptr, ef = nullptr;
            CGPDFStreamRef stm = nullptr;
            CGPDFArrayGetString(names, k, &key);
            if (!CGPDFArrayGetDictionary(names, k + 1, &fs) || !CGPDFDictionaryGetDictionary(fs, "EF", &ef)) continue;
            if (!CGPDFDictionaryGetStream(ef, "UF", &stm) && !CGPDFDictionaryGetStream(ef, "F", &stm)) continue;
            CGPDFDataFormat fmt;
            CFDataRef d = CGPDFStreamCopyData(stm, &fmt);
            std::string bytes;
            if (d) {
                bytes.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(d)), static_cast<size_t>(CFDataGetLength(d)));
                CFRelease(d);
            }
            out.emplace_back(pdf_text(key), bytes);
        }
    }
    CGPDFArrayRef kids = nullptr;
    if (CGPDFDictionaryGetArray(node, "Kids", &kids))
        for (size_t k = 0; k < CGPDFArrayGetCount(kids); ++k) {
            CGPDFDictionaryRef kid = nullptr;
            if (CGPDFArrayGetDictionary(kids, k, &kid)) collect_files(kid, depth + 1, out);
        }
}
}  // namespace

// Seitenzahl laut Apple PDFKit-Kern (CGPDF); -1, wenn Apple das PDF nicht öffnen kann.
int cg_page_count(const std::string& pdf) {
    CGPDFDocumentRef doc = open_pdf(pdf);
    if (!doc) return -1;
    const int n = static_cast<int>(CGPDFDocumentGetNumberOfPages(doc));
    CGPDFDocumentRelease(doc);
    return n;
}

// Seite als RGBA-Bitmap (weißer Grund, 72 dpi × scale)
image::Bitmap cg_render(const std::string& pdf, int pageNo, double scale) {
    CGPDFDocumentRef doc = open_pdf(pdf);
    if (!doc) return image::Bitmap(1, 1);
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, static_cast<size_t>(pageNo));
    if (!page) { CGPDFDocumentRelease(doc); return image::Bitmap(1, 1); }
    const CGRect r = CGPDFPageGetBoxRect(page, kCGPDFMediaBox);
    const int w = static_cast<int>(r.size.width * scale), h = static_cast<int>(r.size.height * scale);
    image::Bitmap bmp(w, h);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(bmp.rgba.data(), w, h, 8, w * 4, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault);
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    CGContextScaleCTM(ctx, scale, scale);
    CGContextDrawPDFPage(ctx, page);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    CGPDFDocumentRelease(doc);
    return bmp;
}

// Eingebettete Dateien laut CGPDF (Namensbaum /EmbeddedFiles): (Name, entpackte Bytes)
std::vector<std::pair<std::string, std::string>> cg_attachments(const std::string& pdf) {
    std::vector<std::pair<std::string, std::string>> out;
    CGPDFDocumentRef doc = open_pdf(pdf);
    if (!doc) return out;
    CGPDFDictionaryRef cat = CGPDFDocumentGetCatalog(doc), names = nullptr, ef = nullptr;
    if (cat && CGPDFDictionaryGetDictionary(cat, "Names", &names) && CGPDFDictionaryGetDictionary(names, "EmbeddedFiles", &ef))
        collect_files(ef, 0, out);
    CGPDFDocumentRelease(doc);
    return out;
}

}  // namespace gfm::testprobe
