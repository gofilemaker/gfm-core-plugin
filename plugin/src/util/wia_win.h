// gFM Core – WIA 2.0 unter Windows: Deklarationen, die in den mingw-Headern fehlen (Block 10c)
//
// mingw hat WIA nur auf dem Stand von Windows XP: IWiaPropertyStorage ist dort eine leere Hülle, IWiaTransfer und
// die Kennungen der Vorlagen fehlen. Werte und Methodenreihenfolge wie in den Windows-Metadaten
// (Win32.Devices.ImageAcquisition). Gemeinsam für scan_win.cpp und den Windows-Selbsttest, damit der Selbsttest
// dieselben Deklarationen benutzt wie das Plugin.
#pragma once
#if !defined(_WIN32)
#error "wia_win.h nur unter Windows"
#endif

#include "util/win.h"

#include <oleauto.h>
#include <propidl.h>
#include <sti.h>
#include <wia_lh.h>
#include <wiadef.h>

#include <string>

namespace gfm::wia {

constexpr PROPID kDocHandlingCaps = 3086;    // WIA_IPS_/DPS_DOCUMENT_HANDLING_CAPABILITIES
constexpr PROPID kDocHandlingSelect = 3088;  // WIA_IPS_DOCUMENT_HANDLING_SELECT
constexpr PROPID kPages = 3096;              // WIA_IPS_PAGES (0 = alle)
constexpr PROPID kPageSize = 3097;           // WIA_IPS_PAGE_SIZE
constexpr PROPID kMaxHorizontal = 6165;      // WIA_IPS_MAX_HORIZONTAL_SIZE (1/1000 Zoll)
constexpr PROPID kMaxVertical = 6166;        // WIA_IPS_MAX_VERTICAL_SIZE
constexpr LONG kPageA4 = 0, kPageLetter = 1, kPageLegal = 3, kPageA5 = 11, kPageAuto = 100;
constexpr LONG kMsgDeviceStatus = 5;  // WIA_TRANSFER_MSG_DEVICE_STATUS
inline const GUID kCatFlatbed = {0xfb607b1f, 0x43f3, 0x488b, {0x85, 0x5b, 0xfb, 0x70, 0x3e, 0xc3, 0x42, 0xa6}};
inline const GUID kCatFeeder = {0xfe131934, 0xf84c, 0x42ad, {0x8d, 0xa4, 0x61, 0x29, 0xcd, 0xdd, 0x72, 0x88}};
inline const GUID kCatFilm = {0xfcf65be7, 0x3ce3, 0x4473, {0xaf, 0x85, 0xf5, 0xd3, 0x7d, 0x21, 0xb6, 0x8a}};
inline const IID kIID_IWiaTransfer = {0xc39d6942, 0x2f4e, 0x4d04, {0x92, 0xfe, 0x4e, 0xf4, 0xd3, 0xa1, 0xde, 0x5a}};

// IWiaPropertyStorage: die ersten zwölf Methoden wie IPropertyStorage, dann die WIA-eigenen
struct Props : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE ReadMultiple(ULONG n, const PROPSPEC specs[], PROPVARIANT values[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE WriteMultiple(ULONG n, const PROPSPEC specs[], const PROPVARIANT values[], PROPID nameFirst) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeleteMultiple(ULONG n, const PROPSPEC specs[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadPropertyNames(ULONG n, const PROPID ids[], LPOLESTR names[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE WritePropertyNames(ULONG n, const PROPID ids[], const LPCOLESTR names[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE DeletePropertyNames(ULONG n, const PROPID ids[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE Commit(DWORD flags) = 0;
    virtual HRESULT STDMETHODCALLTYPE Revert() = 0;
    virtual HRESULT STDMETHODCALLTYPE Enum(IUnknown** e) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetTimes(const FILETIME* c, const FILETIME* a, const FILETIME* m) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetClass(REFCLSID clsid) = 0;
    virtual HRESULT STDMETHODCALLTYPE Stat(STATPROPSETSTG* stat) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyAttributes(ULONG n, PROPSPEC specs[], ULONG flags[], PROPVARIANT values[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCount(ULONG* count) = 0;
};

struct Transfer : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Download(LONG lFlags, IWiaTransferCallback* callback) = 0;
    virtual HRESULT STDMETHODCALLTYPE Upload(LONG lFlags, IStream* source, IWiaTransferCallback* callback) = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
    virtual HRESULT STDMETHODCALLTYPE EnumWIA_FORMAT_INFO(IUnknown** formats) = 0;
};

inline PROPSPEC spec(PROPID id) {
    PROPSPEC s{};
    s.ulKind = PRSPEC_PROPID;
    s.propid = id;
    return s;
}

inline bool read_prop(Props* ps, PROPID id, PROPVARIANT& v) {
    PROPSPEC s = spec(id);
    PropVariantInit(&v);
    return ps && ps->ReadMultiple(1, &s, &v) == S_OK;
}
inline bool read_long(Props* ps, PROPID id, LONG& out) {
    PROPVARIANT v;
    if (!read_prop(ps, id, v)) return false;
    const bool ok = v.vt == VT_I4 || v.vt == VT_UI4;
    if (ok) out = v.lVal;
    PropVariantClear(&v);
    return ok;
}
inline std::string read_text(Props* ps, PROPID id) {
    PROPVARIANT v;
    if (!read_prop(ps, id, v)) return {};
    const std::string s = v.vt == VT_BSTR ? win::narrow(v.bstrVal) : v.vt == VT_LPWSTR ? win::narrow(v.pwszVal) : std::string();
    PropVariantClear(&v);
    return s;
}

// Nächstes Element einer Geräteaufzählung als Props (mingw deklariert den Ausgabetyp als die leere Hülle)
inline HRESULT next_device(IEnumWIA_DEV_INFO* en, win::Com<Props>& out) {
    ULONG got = 0;
    const HRESULT hr = en->Next(1, reinterpret_cast<IWiaPropertyStorage**>(out.put()), &got);
    return hr == S_OK && got == 1 ? S_OK : S_FALSE;
}

}  // namespace gfm::wia
