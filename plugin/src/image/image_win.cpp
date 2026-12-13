// gFM Core – Bildkodierung (WIC) und Texterkennung (Windows.Media.Ocr) unter Windows (Block 10c)
//
// Gegenstück zu image_mac.mm mit denselben Ergebnissen:
//   decode   WIC liest PNG, JPEG, TIFF, GIF, BMP, ICO, JPEG XR und HEIF/WebP, sofern die Erweiterung installiert
//            ist; Pixel als 8-Bit-RGBA ohne Vormultiplikation, ohne Farbumrechnung (wie GraphicsMagick).
//            Auflösung wie ImageIO (image::header_dpi: PNG, JPEG samt EXIF, BMP, TIFF), sonst 72 dpi.
//   encode   PNG mit png.cpp (zlib, wie Linux), JPEG mit WIC (Qualität 0 … 100, auf Weiß, mit dpi).
//   ocr_text Windows.Media.Ocr (Windows 10/11, Sprachpaket mit Texterkennung nötig). Die WinRT-Schnittstellen
//            der Texterkennung fehlen in den mingw-Headern; die Deklarationen unten folgen den Windows-Metadaten
//            (Windows.Media.Ocr, Schnittstellen-IDs und Methodenreihenfolge wie in den Windows-Metadaten).
//
// Status: gebaut, nicht bestätigt – gilt erst nach dem Test auf Windows (docs/tests/plattformtest.md).
#include "image/image.h"

#include "util/win.h"

#include <inspectable.h>
#include <roapi.h>
#include <wincodec.h>
#include <winstring.h>
#include <asyncinfo.h>
#include <windows.globalization.h>
#include <windows.graphics.imaging.h>
#include <windows.security.cryptography.h>
#include <windows.storage.streams.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gfm::image {
namespace {

using win::Com;

// ================================================================== WIC
Com<IWICImagingFactory> wic_factory() {
    Com<IWICImagingFactory> f;
    const HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, f.put_void());
    if (FAILED(hr))
        throw Error(err::ImageDecodeError, "Windows Imaging Component nicht verfügbar",
                    json::object({{"system", json::quote(win::hresult_text(hr))}}));
    return f;
}

// ================================================================== WinRT (Texterkennung)
const IID kIID_IOcrEngineStatics = {0x5bffa85a, 0x3384, 0x3540, {0x99, 0x40, 0x69, 0x91, 0x20, 0xd4, 0x28, 0xa8}};
const IID kIID_ILanguageFactory = {0x9b0252ac, 0x0c27, 0x44f8, {0xb7, 0x92, 0x97, 0x93, 0xfb, 0x66, 0xc6, 0x3e}};
const IID kIID_ISoftwareBitmapStatics = {0xdf0385db, 0x672f, 0x4a9d, {0x80, 0x6e, 0xc2, 0x44, 0x2f, 0x34, 0x3e, 0x86}};
const IID kIID_ICryptographicBufferStatics = {0x320b7e22, 0x3cb0, 0x4cdf, {0x86, 0x63, 0x1d, 0x28, 0x91, 0x00, 0x65, 0xeb}};
const IID kIID_IAsyncInfo = {0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

using ABI::Windows::Globalization::ILanguage;
using ABI::Windows::Globalization::ILanguageFactory;
using ABI::Windows::Graphics::Imaging::ISoftwareBitmap;
using ABI::Windows::Graphics::Imaging::ISoftwareBitmapStatics;
using ABI::Windows::Security::Cryptography::ICryptographicBufferStatics;
using ABI::Windows::Storage::Streams::IBuffer;

// IVectorView<T> für Schnittstellenzeiger (Reihenfolge der Methoden wie Windows.Foundation.Collections)
struct IVectorViewRaw : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32 index, void** item) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT32* size) = 0;
    virtual HRESULT STDMETHODCALLTYPE IndexOf(void* value, UINT32* index, boolean* found) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMany(UINT32 start, UINT32 capacity, void** items, UINT32* actual) = 0;
};
// IAsyncOperation<T>: put_Completed, get_Completed, GetResults
struct IAsyncOperationRaw : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(void* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(void** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(void** results) = 0;
};
struct IOcrWord : public IInspectable {  // 3c2a477a-5cd9-3525-ba2a-23d1e0a68a1d
    virtual HRESULT STDMETHODCALLTYPE get_BoundingRect(ABI::Windows::Foundation::Rect* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Text(HSTRING* value) = 0;
};
struct IOcrLine : public IInspectable {  // 0043a16f-e31f-3a24-899c-d444bd088124
    virtual HRESULT STDMETHODCALLTYPE get_Words(IVectorViewRaw** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Text(HSTRING* value) = 0;
};
struct IOcrResult : public IInspectable {  // 9bd235b2-175b-3d6a-92e2-388c206e2f63
    virtual HRESULT STDMETHODCALLTYPE get_Lines(IVectorViewRaw** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TextAngle(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Text(HSTRING* value) = 0;
};
struct IOcrEngine : public IInspectable {  // 5a14bc41-5b76-3140-b680-8825562683ac
    virtual HRESULT STDMETHODCALLTYPE RecognizeAsync(ISoftwareBitmap* bitmap, IAsyncOperationRaw** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RecognizerLanguage(ILanguage** value) = 0;
};
struct IOcrEngineStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_MaxImageDimension(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AvailableRecognizerLanguages(IVectorViewRaw** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsLanguageSupported(ILanguage* language, boolean* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryCreateFromLanguage(ILanguage* language, IOcrEngine** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryCreateFromUserProfileLanguages(IOcrEngine** result) = 0;
};

struct HStr {
    HSTRING h = nullptr;
    explicit HStr(const std::wstring& s) { WindowsCreateString(s.c_str(), static_cast<UINT32>(s.size()), &h); }
    HStr() = default;
    ~HStr() {
        if (h) WindowsDeleteString(h);
    }
    HStr(const HStr&) = delete;
    HStr& operator=(const HStr&) = delete;
    std::string utf8() const {
        UINT32 n = 0;
        const wchar_t* w = WindowsGetStringRawBuffer(h, &n);
        return w ? win::narrow(std::wstring(w, n).c_str()) : std::string();
    }
};

[[noreturn]] void ocr_fail(const std::string& what, HRESULT hr) {
    throw Error(err::OcrError, "Texterkennung: " + what, json::object({{"system", json::quote(win::hresult_text(hr))}}));
}

template <typename T>
Com<T> factory(const wchar_t* runtimeClass, const IID& iid) {
    Com<T> f;
    HStr name{std::wstring(runtimeClass)};
    const HRESULT hr = RoGetActivationFactory(name.h, iid, f.put_void());
    if (FAILED(hr)) ocr_fail(std::string("nicht verfügbar (") + win::narrow(runtimeClass) + ", Windows 10 oder neuer nötig)", hr);
    return f;
}

std::string language_tag(ILanguage* l) {
    HStr t;
    if (!l || FAILED(l->get_LanguageTag(&t.h))) return {};
    return t.utf8();
}

std::vector<std::string> available_languages(IOcrEngineStatics* s) {
    std::vector<std::string> out;
    Com<IVectorViewRaw> v;
    UINT32 n = 0;
    if (FAILED(s->get_AvailableRecognizerLanguages(v.put())) || !v || FAILED(v->get_Size(&n))) return out;
    for (UINT32 i = 0; i < n; ++i) {
        Com<ILanguage> l;
        if (SUCCEEDED(v->GetAt(i, l.put_void()))) out.push_back(json::quote(language_tag(l.get())));
    }
    return out;
}

// WIC-Decoder für Bilddaten im Speicher (die Daten müssen leben, solange der Decoder benutzt wird)
Com<IWICBitmapDecoder> open_decoder(IWICImagingFactory* f, const uint8_t* data, size_t size, Com<IWICStream>& stream) {
    if (!data || size == 0) throw Error(err::ImageNotAnImage, "Keine Bilddaten");
    if (size > 0xFFFFFFFFu) throw Error(err::ImageTooLarge, "Bilddaten größer als 4 GB");
    HRESULT hr = f->CreateStream(stream.put());
    if (SUCCEEDED(hr)) hr = stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size));
    Com<IWICBitmapDecoder> dec;
    if (SUCCEEDED(hr)) hr = f->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, dec.put());
    if (FAILED(hr)) throw Error(err::ImageDecodeError, "Bildformat nicht lesbar", json::object({{"system", json::quote(win::hresult_text(hr))}}));
    return dec;
}

// Eine Seite nach RGBA; dpi bleibt 72, die Auflösung setzt der Aufrufer
Decoded decode_frame(IWICImagingFactory* f, IWICBitmapDecoder* dec, UINT index, Com<IWICBitmapFrameDecode>& frame) {
    HRESULT hr = dec->GetFrame(index, frame.put());
    if (FAILED(hr))
        throw Error(err::ImageDecodeError, "Bild konnte nicht dekodiert werden", json::object({{"system", json::quote(win::hresult_text(hr))}}));
    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);
    if (w == 0 || h == 0) throw Error(err::ImageDecodeError, "Bild hat keine Größe");
    if (w > 32767 || h > 32767) throw Error(err::ImageTooLarge, "Bild größer als 32767 Pixel");
    Com<IWICFormatConverter> conv;
    if (FAILED(hr = f->CreateFormatConverter(conv.put())) ||
        FAILED(hr = conv->Initialize(frame.get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        throw Error(err::ImageDecodeError, "Bild lässt sich nicht nach RGBA umwandeln", json::object({{"system", json::quote(win::hresult_text(hr))}}));
    Decoded out;
    out.bitmap = Bitmap(static_cast<int>(w), static_cast<int>(h), 0, 0, 0, 0);
    if (FAILED(hr = conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.bitmap.rgba.size()), out.bitmap.rgba.data())))
        throw Error(err::ImageDecodeError, "Bildpunkte nicht lesbar", json::object({{"system", json::quote(win::hresult_text(hr))}}));
    return out;
}

// Auflösung laut WIC; dessen Vorgabe 96 heißt „keine Angabe“ → false
bool wic_dpi(IWICBitmapFrameDecode* frame, double& dx, double& dy) {
    double wx = 0, wy = 0;
    if (FAILED(frame->GetResolution(&wx, &wy)) || wx <= 0) return false;
    if (std::fabs(wx - 96) < 0.01 && std::fabs(wy - 96) < 0.01) return false;
    dx = wx;
    dy = wy > 0 ? wy : wx;
    return true;
}

// Erste Seite mit der Auflösung wie ImageIO
Decoded decode_first(IWICImagingFactory* f, IWICBitmapDecoder* dec, const uint8_t* data, size_t size) {
    Com<IWICBitmapFrameDecode> frame;
    Decoded out = decode_frame(f, dec, 0, frame);
    double dx = 72, dy = 72;
    const HeaderDpi hd = header_dpi(data, size, dx, dy);
    if (hd == HeaderDpi::Found || (hd == HeaderDpi::NotApplicable && wic_dpi(frame.get(), dx, dy))) {
        out.dpiX = dx;
        out.dpiY = dy;
    }  // sonst: Datei ohne Angabe → 72 wie ImageIO (WIC meldet dann 96 oder bei JFIF ohne Einheit die Dichte)
    return out;
}

}  // namespace

bool codecs_available() { return true; }

Decoded decode(const uint8_t* data, size_t size) {
    win::ComInit com;
    Com<IWICImagingFactory> f = wic_factory();
    Com<IWICStream> stream;
    Com<IWICBitmapDecoder> dec = open_decoder(f.get(), data, size, stream);
    return decode_first(f.get(), dec.get(), data, size);
}

std::vector<Decoded> decode_pages(const uint8_t* data, size_t size) {
    win::ComInit com;
    Com<IWICImagingFactory> f = wic_factory();
    Com<IWICStream> stream;
    Com<IWICBitmapDecoder> dec = open_decoder(f.get(), data, size, stream);
    UINT n = 1;
    if (FAILED(dec->GetFrameCount(&n)) || n == 0) n = 1;
    std::vector<Decoded> out;
    out.push_back(decode_first(f.get(), dec.get(), data, size));
    for (UINT i = 1; i < n; ++i) {
        Com<IWICBitmapFrameDecode> frame;
        Decoded d = decode_frame(f.get(), dec.get(), i, frame);
        if (!wic_dpi(frame.get(), d.dpiX, d.dpiY)) d.dpiX = out.front().dpiX, d.dpiY = out.front().dpiY;
        out.push_back(std::move(d));
    }
    return out;
}

std::vector<uint8_t> encode_tiff(const std::vector<Bitmap>& pages, double dpi) {
    if (pages.empty()) throw Error(err::InvalidParameter, "Keine Seiten für TIFF");
    win::ComInit com;
    Com<IWICImagingFactory> f = wic_factory();
    Com<IStream> ms;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, ms.put());
    Com<IWICBitmapEncoder> enc;
    if (SUCCEEDED(hr)) hr = f->CreateEncoder(GUID_ContainerFormatTiff, nullptr, enc.put());
    if (SUCCEEDED(hr)) hr = enc->Initialize(ms.get(), WICBitmapEncoderNoCache);
    for (const Bitmap& bmp : pages) {
        if (FAILED(hr)) break;
        if (bmp.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
        // 24 Bit BGR gehört zu den Formaten, die der TIFF-Encoder von WIC selbst schreibt; Scans sind deckend
        Bitmap flat(bmp.width, bmp.height);
        composite_over(flat, bmp, 0, 0);
        std::vector<BYTE> bgr(static_cast<size_t>(flat.width) * flat.height * 3);
        for (size_t i = 0, j = 0; i < flat.rgba.size(); i += 4, j += 3) {
            bgr[j] = flat.rgba[i + 2];
            bgr[j + 1] = flat.rgba[i + 1];
            bgr[j + 2] = flat.rgba[i];
        }
        Com<IWICBitmapFrameEncode> frame;
        Com<IPropertyBag2> bag;
        hr = enc->CreateNewFrame(frame.put(), bag.put());
        if (SUCCEEDED(hr)) hr = frame->Initialize(bag.get());
        WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
        if (SUCCEEDED(hr)) hr = frame->SetSize(static_cast<UINT>(flat.width), static_cast<UINT>(flat.height));
        if (SUCCEEDED(hr)) hr = frame->SetResolution(dpi, dpi);
        if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&pf);
        if (SUCCEEDED(hr) && !IsEqualGUID(pf, GUID_WICPixelFormat24bppBGR)) hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
        if (SUCCEEDED(hr))
            hr = frame->WritePixels(static_cast<UINT>(flat.height), static_cast<UINT>(flat.width) * 3, static_cast<UINT>(bgr.size()), bgr.data());
        if (SUCCEEDED(hr)) hr = frame->Commit();
    }
    if (SUCCEEDED(hr)) hr = enc->Commit();
    if (FAILED(hr)) throw Error(err::ImageEncodeError, "TIFF konnte nicht geschrieben werden", json::object({{"system", json::quote(win::hresult_text(hr))}}));
    STATSTG st{};
    ms->Stat(&st, STATFLAG_NONAME);
    std::vector<uint8_t> out(static_cast<size_t>(st.cbSize.QuadPart));
    LARGE_INTEGER zero{};
    ms->Seek(zero, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    if (!out.empty() && (FAILED(ms->Read(out.data(), static_cast<ULONG>(out.size()), &got)) || got != out.size()))
        throw Error(err::ImageEncodeError, "TIFF nicht lesbar");
    return out;
}

std::vector<uint8_t> encode(const Bitmap& bmp, const std::string& format, int quality, double dpi) {
    if (bmp.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
    const std::string fmt = utf::to_lower_ascii(format);
    if (fmt == "png") return encode_png(bmp, dpi);
    if (fmt != "jpeg" && fmt != "jpg") throw Error(err::InvalidParameter, "Format muss png oder jpeg sein");

    // JPEG kennt keine Transparenz: auf Weiß legen, dann als 24-Bit-BGR an WIC
    Bitmap flat(bmp.width, bmp.height);
    composite_over(flat, bmp, 0, 0);
    std::vector<BYTE> bgr(static_cast<size_t>(flat.width) * flat.height * 3);
    for (size_t i = 0, j = 0; i < flat.rgba.size(); i += 4, j += 3) {
        bgr[j] = flat.rgba[i + 2];
        bgr[j + 1] = flat.rgba[i + 1];
        bgr[j + 2] = flat.rgba[i];
    }

    win::ComInit com;
    Com<IWICImagingFactory> f = wic_factory();
    Com<IStream> ms;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, ms.put());
    Com<IWICBitmapEncoder> enc;
    if (SUCCEEDED(hr)) hr = f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, enc.put());
    if (SUCCEEDED(hr)) hr = enc->Initialize(ms.get(), WICBitmapEncoderNoCache);
    Com<IWICBitmapFrameEncode> frame;
    Com<IPropertyBag2> bag;
    if (SUCCEEDED(hr)) hr = enc->CreateNewFrame(frame.put(), bag.put());
    if (SUCCEEDED(hr)) {
        PROPBAG2 opt{};
        opt.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = static_cast<float>(std::clamp(quality, 0, 100) / 100.0);
        bag->Write(1, &opt, &v);
        hr = frame->Initialize(bag.get());
    }
    WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(hr)) hr = frame->SetSize(static_cast<UINT>(flat.width), static_cast<UINT>(flat.height));
    if (SUCCEEDED(hr)) hr = frame->SetResolution(dpi, dpi);
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&pf);
    if (SUCCEEDED(hr) && !IsEqualGUID(pf, GUID_WICPixelFormat24bppBGR)) hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
    if (SUCCEEDED(hr))
        hr = frame->WritePixels(static_cast<UINT>(flat.height), static_cast<UINT>(flat.width) * 3, static_cast<UINT>(bgr.size()), bgr.data());
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = enc->Commit();
    if (FAILED(hr)) throw Error(err::ImageEncodeError, "JPEG konnte nicht kodiert werden", json::object({{"system", json::quote(win::hresult_text(hr))}}));

    STATSTG st{};
    ms->Stat(&st, STATFLAG_NONAME);
    std::vector<uint8_t> out(static_cast<size_t>(st.cbSize.QuadPart));
    LARGE_INTEGER zero{};
    ms->Seek(zero, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    if (!out.empty() && (FAILED(ms->Read(out.data(), static_cast<ULONG>(out.size()), &got)) || got != out.size()))
        throw Error(err::ImageEncodeError, "JPEG nicht lesbar");
    return out;
}

std::string ocr_text(const Bitmap& bmp, const std::string& languages, bool fast) {
    (void)fast;  // Windows.Media.Ocr kennt nur eine Stufe
    if (bmp.empty()) throw Error(err::InvalidParameter, "Bild ist leer");
    win::ComInit com;
    Com<IOcrEngineStatics> statics = factory<IOcrEngineStatics>(L"Windows.Media.Ocr.OcrEngine", kIID_IOcrEngineStatics);
    Com<ILanguageFactory> langs = factory<ILanguageFactory>(L"Windows.Globalization.Language", kIID_ILanguageFactory);

    // Sprache: die erste gewünschte, die Windows erkennen kann (OcrEngine arbeitet mit genau einer Sprache)
    Com<IOcrEngine> engine;
    std::vector<std::string> rejected;
    for (const std::string& tag : ocr_languages(languages)) {
        HStr t{win::wide(tag)};
        Com<ILanguage> lang;
        boolean ok = false;
        if (FAILED(langs->CreateLanguage(t.h, lang.put())) || FAILED(statics->IsLanguageSupported(lang.get(), &ok)) || !ok) {
            rejected.push_back(json::quote(tag));
            continue;
        }
        if (SUCCEEDED(statics->TryCreateFromLanguage(lang.get(), engine.put())) && engine) break;
        rejected.push_back(json::quote(tag));
    }
    if (!engine)
        throw Error(err::OcrError, "Sprache wird von der Texterkennung nicht unterstützt (Sprachpaket mit Texterkennung installieren)",
                    json::object({{"languages", json::array(rejected)}, {"supported", json::array(available_languages(statics.get()))}}));

    // Bild auf Weiß legen, bei Bedarf auf die Höchstgröße verkleinern, als BGRA8 übergeben
    Bitmap flat(bmp.width, bmp.height);
    composite_over(flat, bmp, 0, 0);
    UINT32 maxDim = 0;
    statics->get_MaxImageDimension(&maxDim);
    if (maxDim > 0 && (static_cast<UINT32>(flat.width) > maxDim || static_cast<UINT32>(flat.height) > maxDim)) {
        const double k = static_cast<double>(maxDim) / std::max(flat.width, flat.height);
        flat = scale(flat, std::max(1, static_cast<int>(flat.width * k)), std::max(1, static_cast<int>(flat.height * k)));
    }
    std::vector<BYTE> bgra(flat.rgba.size());
    for (size_t i = 0; i < bgra.size(); i += 4) {
        bgra[i] = flat.rgba[i + 2];
        bgra[i + 1] = flat.rgba[i + 1];
        bgra[i + 2] = flat.rgba[i];
        bgra[i + 3] = 255;
    }
    Com<ICryptographicBufferStatics> cb =
        factory<ICryptographicBufferStatics>(L"Windows.Security.Cryptography.CryptographicBuffer", kIID_ICryptographicBufferStatics);
    Com<IBuffer> buffer;
    HRESULT hr = cb->CreateFromByteArray(static_cast<UINT32>(bgra.size()), bgra.data(), buffer.put());
    if (FAILED(hr)) ocr_fail("Puffer nicht anlegbar", hr);
    Com<ISoftwareBitmapStatics> sbs = factory<ISoftwareBitmapStatics>(L"Windows.Graphics.Imaging.SoftwareBitmap", kIID_ISoftwareBitmapStatics);
    Com<ISoftwareBitmap> sb;
    if (FAILED(hr = sbs->CreateCopyFromBuffer(buffer.get(), ABI::Windows::Graphics::Imaging::BitmapPixelFormat_Bgra8, flat.width,
                                              flat.height, sb.put())))
        ocr_fail("Bild nicht übergebbar", hr);

    // Erkennen (asynchron; Status abfragen, bis fertig – höchstens 120 s). PeekMessage ohne Entnehmen zeigt
    // Windows, dass der Thread lebt (sonst nach 5 s „Keine Rückmeldung“); FileMakers Nachrichten bleiben liegen.
    Com<IAsyncOperationRaw> op;
    if (FAILED(hr = engine->RecognizeAsync(sb.get(), op.put()))) ocr_fail("Start fehlgeschlagen", hr);
    Com<IAsyncInfo> info;
    if (FAILED(hr = op->QueryInterface(kIID_IAsyncInfo, info.put_void()))) ocr_fail("Status nicht abfragbar", hr);
    AsyncStatus status = Started;
    const ULONGLONG deadline = GetTickCount64() + 120000;
    while (SUCCEEDED(info->get_Status(&status)) && status == Started) {
        if (GetTickCount64() > deadline) {
            info->Cancel();
            throw Error(err::OcrError, "Texterkennung: Zeitüberschreitung");
        }
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
        Sleep(5);
    }
    if (status != Completed) {
        HRESULT e = E_FAIL;
        info->get_ErrorCode(&e);
        ocr_fail(status == Canceled ? "abgebrochen" : "fehlgeschlagen", e);
    }
    Com<IOcrResult> result;
    if (FAILED(hr = op->GetResults(result.put_void())) || !result) ocr_fail("kein Ergebnis", hr);

    // Zeilen mit Lage (aus den Wörtern) in Lesereihenfolge bringen – wie image_mac.mm
    struct Line {
        double top, bottom, left;
        std::string text;
    };
    std::vector<Line> lines;
    Com<IVectorViewRaw> vl;
    UINT32 nl = 0;
    if (SUCCEEDED(result->get_Lines(vl.put())) && vl && SUCCEEDED(vl->get_Size(&nl))) {
        for (UINT32 i = 0; i < nl; ++i) {
            Com<IOcrLine> line;
            if (FAILED(vl->GetAt(i, line.put_void())) || !line) continue;
            HStr text;
            line->get_Text(&text.h);
            Line l{1e18, -1e18, 1e18, text.utf8()};
            if (l.text.empty()) continue;
            Com<IVectorViewRaw> vw;
            UINT32 nw = 0;
            if (SUCCEEDED(line->get_Words(vw.put())) && vw && SUCCEEDED(vw->get_Size(&nw))) {
                for (UINT32 k = 0; k < nw; ++k) {
                    Com<IOcrWord> word;
                    ABI::Windows::Foundation::Rect r{};
                    if (FAILED(vw->GetAt(k, word.put_void())) || !word || FAILED(word->get_BoundingRect(&r))) continue;
                    l.top = std::min<double>(l.top, r.Y);
                    l.bottom = std::max<double>(l.bottom, r.Y + r.Height);
                    l.left = std::min<double>(l.left, r.X);
                }
            }
            if (l.bottom < l.top) l.top = l.bottom = l.left = static_cast<double>(i);  // ohne Lage: Reihenfolge von Windows
            lines.push_back(l);
        }
    }
    std::stable_sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.top < b.top; });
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
    std::string out;
    for (auto& row : rows) {
        std::stable_sort(row.begin(), row.end(), [](const Line& a, const Line& b) { return a.left < b.left; });
        if (!out.empty()) out += '\r';
        for (size_t i = 0; i < row.size(); ++i) out += (i ? " " : "") + row[i].text;
    }
    return out;
}

}  // namespace gfm::image
