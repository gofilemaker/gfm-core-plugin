// gFM Core – Modul Scanner für Windows (Block 10c, WIA 2.0)
//
// Gleiche Aufrufe und Ergebnisse wie scan_mac.mm (Ersatz für MBS ImageCapture.*/IKScannerDevicePanel.*):
//   Scan.Devices       WIA-Scanner (USB, Netzwerk/WSD) als JSON
//   Scan.SelectDevice  Windows-Auswahlfenster (IWiaDevMgr2::SelectDeviceDlgID); merkt sich die Wahl
//   Scan.Panel         Windows-Scanfenster mit Vorschau (IWiaDevMgr2::GetImageDlg)
//   Scan.Acquire       Scan ohne Fenster (IWiaItem2 + IWiaTransfer) mit Quelle, Auflösung, Farbe, Papier, Duplex
// PDF entsteht mit der eigenen PDF-Bibliothek (pdf/image_pdf.h): JPEG-Seiten unverändert, sonst Flate;
// mehrseitige TIFF-Dateien (Scanfenster mit Einzug) ergeben je Seite eine PDF-Seite.
//
// Die WIA-2.0-Deklarationen, die in den mingw-Headern fehlen, stehen in util/wia_win.h.
//
// Scan.Acquire läuft auf einem eigenen Thread (COM-MTA): FileMaker wartet wie bei einem modalen Dialog, aber die
// Zeitgrenze (timeoutSeconds) gilt auch, wenn der Treiber hängt – dann bricht IWiaTransfer::Cancel ab. Reagiert
// der Scanner selbst darauf nicht, kehrt der Aufruf 15 s später mit Zeitüberschreitung zurück; der Thread endet
// im Hintergrund und hält bis dahin gFM Core geladen (Modulreferenz) und den Scanner belegt (SCAN_BUSY).
// Scan.Panel und Scan.SelectDevice sind modale Fenster von Windows auf dem Hauptthread.
//
// Status: gebaut, nicht bestätigt – gilt erst nach dem Test mit einem Scanner unter Windows
// (docs/tests/plattformtest.md).
#include "util/wia_win.h"

#include <oleauto.h>
#include <propidl.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>

#include "core/fmx.h"
#include "image/image.h"
#include "pdf/image_pdf.h"

namespace gfm {
namespace {

using win::Com;
using win::narrow;
using win::wide;
using wia::read_long;
using wia::read_text;
using json::Value;
namespace fs = std::filesystem;

// ---- Hilfen ---------------------------------------------------------------------------------------
void require_main_thread(const Context& ctx) {
    if (!win::on_main_thread())
        throw Error(err::NotSupportedOnPlatform, ctx.function + " geht nur auf dem Hauptthread von FileMaker Pro");
}

const Value* member(const Value& v, const char* key) {
    const Value* x = v.get(key);
    return x && !x->is(Value::Type::Null) ? x : nullptr;
}
std::string opt_text(const Value& o, const char* key, const std::string& fallback = {}) {
    const Value* x = member(o, key);
    return x ? x->text(fallback) : fallback;
}
long long opt_int(const Value& o, const char* key, long long fallback) {
    const Value* x = member(o, key);
    return x ? x->integer(fallback) : fallback;
}
bool opt_flag(const Value& o, const char* key, bool fallback) {
    const Value* x = member(o, key);
    if (!x) return fallback;
    if (x->is(Value::Type::Bool)) return x->b;
    if (x->is(Value::Type::Number)) return x->n != 0;
    const std::string t = utf::to_lower_ascii(x->text());
    return t == "1" || t == "true" || t == "ja" || t == "yes" || t == "wahr";
}
Value options_arg(const Context& ctx, fmx::uint32 i) {
    const std::string text = ctx.args.text(i);
    if (text.empty()) {
        Value v;
        v.type = Value::Type::Object;
        return v;
    }
    Value v = json::parse(text);
    if (!v.is(Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
    return v;
}

std::string sys(HRESULT hr) { return json::object({{"system", json::quote(win::hresult_text(hr))}}); }

struct Bstr {
    BSTR b = nullptr;
    Bstr() = default;
    explicit Bstr(const std::string& s) : b(SysAllocString(wide(s).c_str())) {}
    ~Bstr() {
        if (b) SysFreeString(b);
    }
    Bstr(const Bstr&) = delete;
    Bstr& operator=(const Bstr&) = delete;
};

bool write_long(wia::Props* ps, PROPID id, LONG value) {
    PROPSPEC s = wia::spec(id);
    PROPVARIANT v;
    PropVariantInit(&v);
    v.vt = VT_I4;
    v.lVal = value;
    return ps && SUCCEEDED(ps->WriteMultiple(1, &s, &v, WIA_IPA_FIRST));
}
bool write_guid(wia::Props* ps, PROPID id, const GUID& g) {
    PROPSPEC s = wia::spec(id);
    PROPVARIANT v;
    PropVariantInit(&v);
    GUID copy = g;
    v.vt = VT_CLSID;
    v.puuid = &copy;
    return ps && SUCCEEDED(ps->WriteMultiple(1, &s, &v, WIA_IPA_FIRST));
}

// Gültige Werte einer Zahl-Eigenschaft: Liste oder Bereich laut Treiber. Liefert den nächstgelegenen
// zulässigen Wert (bei Bereichen mit Schrittweite; bei Gleichstand den größeren, z. B. 150 dpi → 200 statt 100)
// bzw. wanted, wenn der Treiber nichts angibt.
LONG nearest_valid(wia::Props* ps, PROPID id, LONG wanted) {
    PROPSPEC s = wia::spec(id);
    ULONG flags = 0;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (!ps || ps->GetPropertyAttributes(1, &s, &flags, &v) != S_OK) return wanted;
    LONG best = wanted;
    if (v.vt == (VT_VECTOR | VT_I4) || v.vt == (VT_VECTOR | VT_UI4)) {
        const LONG* e = v.cal.pElems;
        const ULONG n = v.cal.cElems;
        if ((flags & WIA_PROP_RANGE) && n > WIA_RANGE_MAX && e[0] <= e[WIA_RANGE_MAX]) {
            const LONG lo = e[0], hi = e[WIA_RANGE_MAX], step = n > 3 && e[3] > 0 ? e[3] : 1;
            best = std::clamp(wanted, lo, hi);
            best = lo + ((best - lo + step / 2) / step) * step;  // halbe Schrittweite rundet auf
            best = std::min(best, hi);
        } else if ((flags & WIA_PROP_LIST) && n > WIA_LIST_VALUES) {
            long long bestDiff = -1;
            for (ULONG i = WIA_LIST_VALUES; i < n; ++i) {
                const long long d = std::llabs(static_cast<long long>(e[i]) - wanted);
                if (bestDiff < 0 || d < bestDiff || (d == bestDiff && e[i] > best)) bestDiff = d, best = e[i];
            }
        }
    }
    PropVariantClear(&v);
    return best;
}

LONG range_max(wia::Props* ps, PROPID id, LONG fallback) {
    PROPSPEC s = wia::spec(id);
    ULONG flags = 0;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (!ps || ps->GetPropertyAttributes(1, &s, &flags, &v) != S_OK) return fallback;
    LONG out = fallback;
    if ((flags & WIA_PROP_RANGE) && (v.vt == (VT_VECTOR | VT_I4) || v.vt == (VT_VECTOR | VT_UI4)) && v.cal.cElems > WIA_RANGE_MAX)
        out = v.cal.pElems[WIA_RANGE_MAX];
    PropVariantClear(&v);
    return out;
}

Com<wia::Props> props_of(IUnknown* item) {
    Com<wia::Props> ps;
    if (item) item->QueryInterface(IID_IWiaPropertyStorage, ps.put_void());
    return ps;
}

Com<IWiaDevMgr2> manager() {
    Com<IWiaDevMgr2> m;
    const HRESULT hr = CoCreateInstance(CLSID_WiaDevMgr2, nullptr, CLSCTX_LOCAL_SERVER, IID_IWiaDevMgr2, m.put_void());
    if (FAILED(hr)) throw Error(err::ScanFailed, "Windows-Bilderfassung (WIA) nicht verfügbar – Dienst „stisvc“ gestartet?", sys(hr));
    return m;
}

struct Device {
    std::string id, name, port;
};

// Anschluss aus Port und Geräte-ID: Netzwerkscanner über eSCL/Mopria (Windows 10 1903+, Geräte-ID „SWD\Escl\…“)
// oder WSD melden keinen IP-Port (Block 11, Etappe 7: EPSON ET-8550 kam als „other“).
std::string transport_of(const std::string& port, const std::string& id) {
    const std::string p = utf::to_lower_ascii(port), i = utf::to_lower_ascii(id);
    if (p.find("usb") != std::string::npos) return "usb";
    if (p.find("wsd") != std::string::npos || p.find("tcp") != std::string::npos || p.find("http") != std::string::npos ||
        p.find("ip") != std::string::npos || p.find("escl") != std::string::npos || i.find("\\escl\\") != std::string::npos ||
        i.find("\\wsd\\") != std::string::npos)
        return "network";
    return p.empty() ? "unknown" : "other";
}

std::vector<Device> devices(IWiaDevMgr2* mgr) {
    std::vector<Device> out;
    Com<IEnumWIA_DEV_INFO> en;
    if (FAILED(mgr->EnumDeviceInfo(WIA_DEVINFO_ENUM_LOCAL, en.put())) || !en) return out;
    for (int guard = 0; guard < 256; ++guard) {
        Com<wia::Props> ps;
        if (wia::next_device(en.get(), ps) != S_OK) break;
        LONG type = 0;
        if (read_long(ps.get(), WIA_DIP_DEV_TYPE, type) && GET_STIDEVICE_TYPE(type) != StiDeviceTypeScanner) continue;
        out.push_back({read_text(ps.get(), WIA_DIP_DEV_ID), read_text(ps.get(), WIA_DIP_DEV_NAME), read_text(ps.get(), WIA_DIP_PORT_NAME)});
    }
    return out;
}

std::string device_names(const std::vector<Device>& ds) {
    std::vector<std::string> n;
    for (const auto& d : ds) n.push_back(json::quote(d.name));
    return json::array(n);
}

std::string& remembered_device() {
    static std::string s;
    return s;
}

// Belegt, solange ein Scan oder ein Scannerfenster läuft. Scan.Acquire gibt die Belegung an seinen Thread weiter.
std::atomic<bool> g_busy{false};
struct BusyGuard {
    bool owned = true;
    BusyGuard() {
        if (g_busy.exchange(true)) throw Error(err::ScanBusy, "Es läuft bereits ein Scan oder ein Scannerfenster");
    }
    ~BusyGuard() {
        if (owned) g_busy = false;
    }
    BusyGuard(const BusyGuard&) = delete;
    BusyGuard& operator=(const BusyGuard&) = delete;
};

// Gerät nach Name oder Kennung; ohne Angabe die gemerkte Auswahl, sonst den einzigen Scanner (wie macOS).
Device find_scanner(IWiaDevMgr2* mgr, const std::string& requested) {
    const std::vector<Device> ds = devices(mgr);
    const std::string want = requested.empty() ? remembered_device() : requested;
    if (!want.empty()) {
        for (const auto& d : ds)
            if (d.name == want || d.id == want) return d;
        throw Error(err::ScanNoDevice, "Scanner nicht gefunden: " + want,
                    json::object({{"device", json::quote(want)}, {"devices", device_names(ds)}}));
    }
    if (ds.size() == 1) return ds.front();
    if (ds.empty()) throw Error(err::ScanNoDevice, "Kein Scanner gefunden", json::object({{"devices", "[]"}}));
    throw Error(err::ScanNoDevice, "Mehrere Scanner gefunden – optionen.device angeben oder Scan.SelectDevice aufrufen",
                json::object({{"devices", device_names(ds)}}));
}

const char* category_name(const GUID& g) {
    if (IsEqualGUID(g, wia::kCatFlatbed)) return "flatbed";
    if (IsEqualGUID(g, wia::kCatFeeder)) return "feeder";
    if (IsEqualGUID(g, wia::kCatFilm)) return "film";
    return "unknown";
}

// ---- Dateien ----
fs::path to_path(const std::string& utf8) { return fs::path(wide(utf8)); }
std::string from_path(const fs::path& p) { return narrow(p.wstring().c_str()); }

fs::path unique_path(const fs::path& folder, const std::string& base, const std::string& ext) {
    fs::path p = folder / to_path(base + "." + ext);
    std::error_code ec;
    for (int i = 2; fs::exists(p, ec) && i < 10000; ++i) p = folder / to_path(base + " (" + std::to_string(i) + ")." + ext);
    return p;
}

fs::path scan_folder(Context& ctx, const Value& o) {
    fs::path folder;
    const std::string given = opt_text(o, "folder");
    if (!given.empty()) {
        folder = to_path(native_path(ctx, given));
    } else {
        GUID g;
        CoCreateGuid(&g);
        char stamp[16];
        std::snprintf(stamp, sizeof stamp, "%08lX", static_cast<unsigned long>(g.Data1));
        std::error_code ec;
        folder = fs::temp_directory_path(ec) / L"gFM Core" / L"Scan" / to_path(stamp);
    }
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec || !fs::is_directory(folder))
        throw Error(err::IoError, "Scan-Ordner nicht anlegbar: " + ec.message(), json::object({{"path", json::quote(from_path(folder))}}));
    return folder;
}

void write_file(const fs::path& p, const std::string& bytes) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!f) throw Error(err::IoError, "Datei nicht schreibbar", json::object({{"path", json::quote(from_path(p))}}));
}

std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw Error(err::ScanFailed, "Gescannte Seite nicht lesbar", json::object({{"path", json::quote(from_path(p))}}));
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

std::string files_json(Context& ctx, const std::vector<fs::path>& files) {
    std::vector<std::string> items;
    for (const auto& f : files) {
        std::error_code ec;
        const auto size = fs::file_size(f, ec);
        const std::string path = from_path(f);
        items.push_back(json::object({{"name", json::quote(from_path(f.filename()))},
                                      {"path", json::quote(path)},
                                      {"fileMakerPath", json::quote(filemaker_path(ctx, path))},
                                      {"size", json::number(ec ? 0LL : static_cast<long long>(size))}}));
    }
    return json::array(items);
}

bool is_jpeg(const std::string& b) { return b.size() > 3 && static_cast<unsigned char>(b[0]) == 0xFF && static_cast<unsigned char>(b[1]) == 0xD8; }

// Dateiinhalte → PDF-Seiten; mehrseitige TIFF-Dateien ergeben mehrere Seiten. dpi 0 = aus dem Bild.
std::vector<pdf::ImagePage> pdf_pages(const std::vector<std::string>& files, double dpi) {
    std::vector<pdf::ImagePage> ps;
    for (const std::string& b : files) {
        if (is_jpeg(b)) {
            pdf::ImagePage p;
            p.jpeg = b;
            p.dpiX = p.dpiY = dpi > 0 ? dpi : 72;  // ohne Angabe im Kopf 72 wie decode()
            double dx = 0, dy = 0;
            if (dpi <= 0 && image::header_dpi(reinterpret_cast<const uint8_t*>(b.data()), b.size(), dx, dy) == image::HeaderDpi::Found)
                p.dpiX = dx, p.dpiY = dy;
            ps.push_back(std::move(p));
            continue;
        }
        for (image::Decoded& d : image::decode_pages(reinterpret_cast<const uint8_t*>(b.data()), b.size())) {
            pdf::ImagePage p;
            p.width = d.bitmap.width;
            p.height = d.bitmap.height;
            p.rgba = std::move(d.bitmap.rgba);
            p.dpiX = dpi > 0 ? dpi : d.dpiX;
            p.dpiY = dpi > 0 ? dpi : d.dpiY;
            ps.push_back(std::move(p));
        }
    }
    return ps;
}

// combine = eine Datei, sonst eine je Seite
std::vector<fs::path> write_pdfs(const std::vector<std::string>& files, double dpi, const fs::path& folder, const std::string& name,
                                 bool combine) {
    const std::vector<pdf::ImagePage> ps = pdf_pages(files, dpi);
    const std::string producer = std::string("gFM Core ") + GFM_VERSION;
    std::vector<fs::path> out;
    if (combine) {
        const fs::path target = unique_path(folder, name, "pdf");
        write_file(target, pdf::images_to_pdf(ps, producer));
        out.push_back(target);
    } else {
        for (size_t i = 0; i < ps.size(); ++i) {
            const fs::path target = unique_path(folder, ps.size() == 1 ? name : name + " " + std::to_string(i + 1), "pdf");
            write_file(target, pdf::images_to_pdf({ps[i]}, producer));
            out.push_back(target);
        }
    }
    return out;
}

std::string stream_bytes(IStream* s) {
    STATSTG st{};
    if (FAILED(s->Stat(&st, STATFLAG_NONAME))) return {};
    std::string out(static_cast<size_t>(st.cbSize.QuadPart), '\0');
    LARGE_INTEGER zero{};
    s->Seek(zero, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    if (!out.empty() && FAILED(s->Read(out.data(), static_cast<ULONG>(out.size()), &got))) return {};
    out.resize(got);
    return out;
}

// ================================================================== Scan ohne Fenster (eigener Thread)
struct Paper {
    const char* name;
    double wIn, hIn;
    LONG code;  // WIA_IPS_PAGE_SIZE
};
const Paper kPapers[] = {{"a4", 8.268, 11.693, wia::kPageA4}, {"a5", 5.827, 8.268, wia::kPageA5},
                         {"letter", 8.5, 11.0, wia::kPageLetter}, {"legal", 8.5, 14.0, wia::kPageLegal}};

// Gemeinsamer Stand von FileMaker-Thread und Scan-Thread (shared_ptr: der Scan-Thread kann länger leben)
struct AcquireJob {
    // Eingaben (vom Hauptthread, danach nur gelesen)
    std::string deviceId, source, color, format;
    LONG dpi = 300;
    bool duplex = false;
    const Paper* paper = nullptr;
    ULONGLONG deadline = 0;
    // Ergebnis (vom Scan-Thread, gelesen erst nach done)
    std::vector<std::string> pages;
    LONG usedRes = 0;
    std::string unit;
    bool timedOut = false;
    std::exception_ptr error;
    // Abbruch
    std::atomic<bool> cancel{false};
    std::mutex m;
    wia::Transfer* transfer = nullptr;  // unter m; Zeiger aus dem MTA, AddRef gehalten
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    AcquireJob() = default;
    AcquireJob(const AcquireJob&) = delete;
    AcquireJob& operator=(const AcquireJob&) = delete;
    ~AcquireJob() {
        if (done) CloseHandle(done);
    }
};

// Empfängt die Seiten eines Downloads in Speicherströmen. Lebt auf dem Heap mit echter Referenzzählung:
// Der WIA-Dienst (anderer Prozess) kann Referenzen auch nach Download noch freigeben.
class TransferSink final : public IWiaTransferCallback {
public:
    explicit TransferSink(std::shared_ptr<AcquireJob> job) : job_(std::move(job)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (!out) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IWiaTransferCallback)) {
            *out = static_cast<IWiaTransferCallback*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&ref_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const LONG n = InterlockedDecrement(&ref_);
        if (n == 0) delete this;
        return static_cast<ULONG>(n);
    }

    HRESULT STDMETHODCALLTYPE TransferCallback(LONG, WiaTransferParams* p) override {
        if (p && FAILED(p->hrErrorStatus) && p->lMessage != wia::kMsgDeviceStatus) {
            std::lock_guard<std::mutex> l(m_);
            error_ = p->hrErrorStatus;
        }
        if (job_->cancel || GetTickCount64() > job_->deadline) {
            timedOut_ = true;
            return S_FALSE;  // bricht den Download ab
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetNextStream(LONG, BSTR, BSTR, IStream** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (job_->cancel) return S_FALSE;
        IStream* s = nullptr;
        const HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &s);
        if (FAILED(hr)) return hr;
        std::lock_guard<std::mutex> l(m_);
        streams_.push_back(s);  // eigene Referenz
        s->AddRef();            // Referenz für WIA
        *out = s;
        return S_OK;
    }

    std::vector<std::string> pages() {
        std::lock_guard<std::mutex> l(m_);
        std::vector<std::string> out;
        for (IStream* s : streams_) {
            std::string b = stream_bytes(s);
            if (!b.empty()) out.push_back(std::move(b));
        }
        return out;
    }
    HRESULT error() {
        std::lock_guard<std::mutex> l(m_);
        return error_;
    }
    bool timed_out() const { return timedOut_; }
    LONG refs() const { return InterlockedCompareExchange(const_cast<LONG*>(&ref_), 0, 0); }

private:
    ~TransferSink() {
        for (IStream* s : streams_) s->Release();
    }
    LONG ref_ = 1;
    std::mutex m_;
    std::vector<IStream*> streams_;
    HRESULT error_ = S_OK;
    std::atomic<bool> timedOut_{false};
    std::shared_ptr<AcquireJob> job_;
};

// Hält job.transfer für den Abbruch-Thread bereit, solange Download läuft
struct TransferSlot {
    AcquireJob& job;
    TransferSlot(AcquireJob& j, wia::Transfer* t) : job(j) {
        std::lock_guard<std::mutex> l(job.m);
        t->AddRef();
        job.transfer = t;
    }
    ~TransferSlot() {
        std::lock_guard<std::mutex> l(job.m);
        if (job.transfer) job.transfer->Release();
        job.transfer = nullptr;
    }
    TransferSlot(const TransferSlot&) = delete;
    TransferSlot& operator=(const TransferSlot&) = delete;
};

// Der eigentliche Scan; läuft im MTA des Scan-Threads und legt Seiten bzw. Fehler in job ab.
void run_acquire(const std::shared_ptr<AcquireJob>& jp) {
    AcquireJob& job = *jp;
    Com<IWiaDevMgr2> mgr = manager();
    Bstr id(job.deviceId);
    Com<IWiaItem2> root;
    HRESULT hr = mgr->CreateDevice(0, id.b, root.put());
    if (FAILED(hr)) throw Error(err::ScanBusy, "Scanner nicht verfügbar (von einem anderen Programm belegt?)", sys(hr));

    // Vorlagen (Kinder des Geräts) nach Kategorie
    Com<IWiaItem2> flatbed, feeder, first;
    std::vector<std::string> units;
    Com<IEnumWiaItem2> en;
    if (SUCCEEDED(root->EnumChildItems(nullptr, en.put())) && en) {
        for (int guard = 0; guard < 64; ++guard) {
            Com<IWiaItem2> it;
            ULONG got = 0;
            if (en->Next(1, it.put(), &got) != S_OK || got == 0) break;
            GUID cat{};
            it->GetItemCategory(&cat);
            units.push_back(json::quote(category_name(cat)));
            Com<IWiaItem2>* slot = IsEqualGUID(cat, wia::kCatFlatbed) ? &flatbed : IsEqualGUID(cat, wia::kCatFeeder) ? &feeder : nullptr;
            if (slot && !*slot) {
                it->AddRef();
                *slot->put() = it.get();
            }
            if (!first) {
                it->AddRef();
                *first.put() = it.get();
            }
        }
    }
    IWiaItem2* item = nullptr;
    const std::string& source = job.source;
    if (source == "flatbed") item = flatbed.get(), job.unit = "flatbed";
    else if (source == "feeder") item = feeder.get(), job.unit = "feeder";
    else if (flatbed) item = flatbed.get(), job.unit = "flatbed";
    else if (feeder) item = feeder.get(), job.unit = "feeder";
    else if (first) item = first.get(), job.unit = "unknown";
    if (!item)
        throw Error(err::InvalidParameter, "Der Scanner hat keine Vorlage " + (source == "auto" ? std::string() : source),
                    json::object({{"units", json::array(units)}}));
    Com<wia::Props> ps = props_of(item);
    if (!ps) throw Error(err::ScanFailed, "Scanner meldet keine Einstellungen");

    // Farbe: der Datentyp muss gelten; die Farbtiefe leiten manche Treiber selbst ab (Schreibfehler dort egal)
    const LONG dataType = job.color == "bw" ? WIA_DATA_THRESHOLD : job.color == "gray" ? WIA_DATA_GRAYSCALE : WIA_DATA_COLOR;
    if (!write_long(ps.get(), WIA_IPA_DATATYPE, dataType))
        throw Error(err::InvalidParameter, "Der Scanner unterstützt colorMode " + job.color + " nicht",
                    json::object({{"colorMode", json::quote(job.color)}, {"source", json::quote(job.unit)}}));
    write_long(ps.get(), WIA_IPA_DEPTH, job.color == "bw" ? 1 : job.color == "gray" ? 8 : 24);

    const LONG res = nearest_valid(ps.get(), WIA_IPS_XRES, job.dpi);
    write_long(ps.get(), WIA_IPS_XRES, res);
    write_long(ps.get(), WIA_IPS_YRES, nearest_valid(ps.get(), WIA_IPS_YRES, res));
    if (job.unit == "feeder") {
        LONG caps = 0;
        const bool capsKnown = read_long(ps.get(), wia::kDocHandlingCaps, caps);
        if (job.duplex && capsKnown && !(caps & DUPLEX)) throw Error(err::InvalidParameter, "Der Einzug scannt nicht beidseitig");
        if (!write_long(ps.get(), wia::kDocHandlingSelect, job.duplex ? DUPLEX : FRONT_ONLY) && job.duplex)
            throw Error(err::InvalidParameter, "Der Einzug scannt nicht beidseitig (der Treiber lehnt Duplex ab)");
        write_long(ps.get(), wia::kPages, 0);  // alle Blätter im Einzug
        if (!job.paper || !write_long(ps.get(), wia::kPageSize, job.paper->code)) write_long(ps.get(), wia::kPageSize, wia::kPageAuto);
    } else {
        if (job.duplex) throw Error(err::InvalidParameter, "duplex geht nur mit dem Einzug (source = feeder)");
        LONG xres = res, yres = res;
        read_long(ps.get(), WIA_IPS_XRES, xres);
        read_long(ps.get(), WIA_IPS_YRES, yres);
        LONG maxW = 0, maxH = 0;  // 1/1000 Zoll
        read_long(ps.get(), wia::kMaxHorizontal, maxW);
        read_long(ps.get(), wia::kMaxVertical, maxH);
        LONG w = range_max(ps.get(), WIA_IPS_XEXTENT, maxW > 0 ? MulDiv(maxW, xres, 1000) : 0);
        LONG h = range_max(ps.get(), WIA_IPS_YEXTENT, maxH > 0 ? MulDiv(maxH, yres, 1000) : 0);
        if (job.paper) {
            w = std::min<LONG>(w > 0 ? w : LONG_MAX, static_cast<LONG>(job.paper->wIn * xres + 0.5));
            h = std::min<LONG>(h > 0 ? h : LONG_MAX, static_cast<LONG>(job.paper->hIn * yres + 0.5));
        }
        write_long(ps.get(), WIA_IPS_XPOS, 0);
        write_long(ps.get(), WIA_IPS_YPOS, 0);
        if (w > 0 && w != LONG_MAX) write_long(ps.get(), WIA_IPS_XEXTENT, w);
        if (h > 0 && h != LONG_MAX) write_long(ps.get(), WIA_IPS_YEXTENT, h);
    }
    // Wunschformat des Scanners; sonst BMP (kann jeder WIA-Treiber) und später umwandeln
    const GUID wanted = job.format == "png" || (job.format == "pdf" && job.color == "bw") ? WiaImgFmt_PNG
                        : job.format == "tiff"                                           ? WiaImgFmt_TIFF
                                                                                         : WiaImgFmt_JPEG;
    write_long(ps.get(), WIA_IPA_TYMED, TYMED_FILE);
    if (!write_guid(ps.get(), WIA_IPA_FORMAT, wanted)) write_guid(ps.get(), WIA_IPA_FORMAT, WiaImgFmt_BMP);

    // Scannen
    Com<wia::Transfer> transfer;
    if (FAILED(hr = item->QueryInterface(wia::kIID_IWiaTransfer, transfer.put_void())))
        throw Error(err::ScanFailed, "Scanner kann nicht übertragen", sys(hr));
    Com<TransferSink> sink;
    *sink.put() = new TransferSink(jp);
    {
        TransferSlot slot(job, transfer.get());
        if (!job.cancel) hr = transfer->Download(0, sink.get());
    }
    // Späte Aufrufe des Dienstes ins Leere laufen lassen. Laufen noch Rückrufe, trennt COM erst danach: kurz warten,
    // bis nur noch die eigene Referenz besteht, damit die letzte Freigabe hier geschieht und nicht auf einem
    // RPC-Thread, wenn gFM Core womöglich schon entladen ist.
    CoDisconnectObject(static_cast<IUnknown*>(sink.get()), 0);
    for (int i = 0; i < 200 && sink->refs() > 1; ++i) Sleep(10);
    job.pages = sink->pages();
    if (sink->timed_out() || job.cancel) {
        job.timedOut = true;
        return;
    }
    const HRESULT failure = FAILED(hr) ? hr : sink->error();
    if (FAILED(failure) && !(failure == WIA_ERROR_PAPER_EMPTY && !job.pages.empty())) {
        if (failure == WIA_ERROR_PAPER_EMPTY) throw Error(err::ScanFailed, "Der Scanner hat keine Seite geliefert (Einzug leer?)", sys(failure));
        throw Error(err::ScanFailed, "Scan fehlgeschlagen", sys(failure));
    }
    if (job.pages.empty()) throw Error(err::ScanFailed, "Der Scanner hat keine Seite geliefert (Einzug leer?)");
    job.usedRes = res;
    read_long(ps.get(), WIA_IPS_XRES, job.usedRes);
}

// Threads, die länger leben können als der Aufruf, halten eine Referenz auf diese DLL (FreeLibraryAndExitThread)
struct ThreadStart {
    std::shared_ptr<AcquireJob> job;
    HMODULE self = nullptr;
};

DWORD WINAPI acquire_thread(LPVOID p) {
    std::unique_ptr<ThreadStart> a(static_cast<ThreadStart*>(p));
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    try {
        run_acquire(a->job);
    } catch (...) {
        a->job->error = std::current_exception();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    g_busy = false;  // vor done: ein gleich folgender Aufruf soll nicht SCAN_BUSY bekommen
    SetEvent(a->job->done);
    HMODULE self = a->self;
    a.reset();
    if (self) FreeLibraryAndExitThread(self, 0);
    return 0;
}

DWORD WINAPI cancel_thread(LPVOID p) {
    std::unique_ptr<ThreadStart> a(static_cast<ThreadStart*>(p));
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    wia::Transfer* t = nullptr;
    {
        std::lock_guard<std::mutex> l(a->job->m);
        t = a->job->transfer;
        if (t) t->AddRef();
    }
    if (t) {
        t->Cancel();
        t->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    HMODULE self = a->self;
    a.reset();
    if (self) FreeLibraryAndExitThread(self, 0);
    return 0;
}

// Liefert S_OK oder den Fehler von CreateThread
HRESULT start_thread(LPTHREAD_START_ROUTINE fn, const std::shared_ptr<AcquireJob>& job) {
    auto* a = new ThreadStart{job, nullptr};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&start_thread), &a->self);
    HANDLE t = CreateThread(nullptr, 0, fn, a, 0, nullptr);
    if (!t) {
        const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        if (a->self) FreeLibrary(a->self);
        delete a;
        return hr;
    }
    CloseHandle(t);
    return S_OK;
}

// Warten wie ein modaler Dialog, ohne FileMakers Nachrichten zu verteilen. PeekMessage ohne Entnehmen zeigt
// Windows, dass der Thread lebt (sonst nach 5 s „Keine Rückmeldung“); dabei stellt Windows wie bei jedem modalen
// Dialog Nachrichten zu, die andere Threads mit SendMessage schicken.
bool wait_done(HANDLE ev, ULONGLONG until) {
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const DWORD slice = now >= until ? 0 : static_cast<DWORD>(std::min<ULONGLONG>(until - now, 100));
        if (WaitForSingleObject(ev, slice) == WAIT_OBJECT_0) return true;
        if (now >= until) return false;
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
    }
}

// Eingaben, die während des Scans an FileMaker gingen, verwerfen – wie bei einem modalen Dialog. Sonst würde z. B.
// ein Klick auf die Scan-Schaltfläche nach dem Scan nachgeholt und das Script ein zweites Mal starten.
void discard_input() {
    MSG m;
    for (const auto& r : {std::pair<UINT, UINT>{WM_KEYFIRST, WM_KEYLAST}, {WM_MOUSEFIRST, WM_MOUSELAST}, {WM_NCMOUSEMOVE, WM_NCXBUTTONDBLCLK}})
        for (int i = 0; i < 10000 && PeekMessageW(&m, nullptr, r.first, r.second, PM_REMOVE); ++i) {
        }
}

// ================================================================== Funktionen
// GFM ( "Scan.Devices" { ; wartezeit } ) – wartezeit wird unter Windows nicht gebraucht (WIA meldet sofort)
void scan_devices(Context& ctx) {
    require_main_thread(ctx);
    win::ComInit com;
    Com<IWiaDevMgr2> mgr = manager();
    std::vector<std::string> items;
    for (const Device& d : devices(mgr.get()))
        items.push_back(json::object({{"name", json::quote(d.name)},
                                      {"id", json::quote(d.id)},
                                      {"transport", json::quote(transport_of(d.port, d.id))},
                                      {"selected", json::boolean(d.name == remembered_device())}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Scan.SelectDevice" { ; titel } ) → Name des gewählten Scanners, leer bei Abbruch (Titel gibt Windows vor)
void scan_select_device(Context& ctx) {
    require_main_thread(ctx);
    BusyGuard busy;
    win::ComInit com;
    Com<IWiaDevMgr2> mgr = manager();
    Bstr id;
    const HRESULT hr = mgr->SelectDeviceDlgID(win::owner_window(), StiDeviceTypeScanner, WIA_SELECT_DEVICE_NODEFAULT, &id.b);
    if (hr == WIA_S_NO_DEVICE_AVAILABLE) throw Error(err::ScanNoDevice, "Kein Scanner gefunden", json::object({{"devices", "[]"}}));
    if (hr != S_OK || !id.b) {
        set_text(ctx.result, "");
        return;
    }
    const std::string chosen = narrow(id.b);
    for (const Device& d : devices(mgr.get()))
        if (d.id == chosen) remembered_device() = d.name;
    set_text(ctx.result, remembered_device());
}

// GFM ( "Scan.Acquire" { ; optionen } ) – optionen und Ergebnis wie macOS (scan_mac.mm)
void scan_acquire(Context& ctx) {
    require_main_thread(ctx);
    const Value o = options_arg(ctx, 0);
    auto job = std::make_shared<AcquireJob>();
    if (!job->done) throw Error(err::ScanFailed, "Scan konnte nicht vorbereitet werden", sys(HRESULT_FROM_WIN32(GetLastError())));
    job->source = utf::to_lower_ascii(opt_text(o, "source", "auto"));
    job->color = utf::to_lower_ascii(opt_text(o, "colorMode", "color"));
    const std::string paper = utf::to_lower_ascii(opt_text(o, "paper", "max"));
    const std::string requestedFormat = utf::to_lower_ascii(opt_text(o, "format", "pdf"));  // im Ergebnis wie angegeben (macOS)
    std::string format = requestedFormat;
    if (format == "jpeg") format = "jpg";
    if (format == "tif") format = "tiff";
    if (format != "pdf" && format != "jpg" && format != "png" && format != "tiff")
        throw Error(err::InvalidParameter, "format: pdf, jpg, png oder tiff", json::object({{"format", json::quote(format)}}));
    job->format = format;
    const long long dpi = opt_int(o, "resolution", 300);
    job->duplex = opt_flag(o, "duplex", false);
    const bool combine = opt_flag(o, "combine", true);
    const long long timeout = std::max(10LL, std::min(3600LL, opt_int(o, "timeoutSeconds", 300)));
    const std::string name = opt_text(o, "name", "Scan");
    if (job->source != "auto" && job->source != "flatbed" && job->source != "feeder")
        throw Error(err::InvalidParameter, "source: auto, flatbed oder feeder");
    if (job->color != "color" && job->color != "gray" && job->color != "bw") throw Error(err::InvalidParameter, "colorMode: color, gray oder bw");
    if (dpi < 50 || dpi > 2400) throw Error(err::InvalidParameter, "resolution: 50 bis 2400 dpi");
    job->dpi = static_cast<LONG>(dpi);
    for (const Paper& p : kPapers)
        if (paper == p.name) job->paper = &p;
    if (!job->paper && paper != "max" && !paper.empty()) throw Error(err::InvalidParameter, "paper: max, a4, a5, letter oder legal");

    BusyGuard busy;
    const ULONGLONG t0 = GetTickCount64();
    win::ComInit com;
    Device dev;
    {
        Com<IWiaDevMgr2> mgr = manager();
        dev = find_scanner(mgr.get(), opt_text(o, "device"));
    }
    const fs::path folder = scan_folder(ctx, o);
    job->deviceId = dev.id;
    job->deadline = t0 + static_cast<ULONGLONG>(timeout) * 1000;

    // Scannen auf eigenem Thread; der Thread gibt die Belegung frei, wenn er endet
    const HRESULT started = start_thread(acquire_thread, job);
    if (FAILED(started)) throw Error(err::ScanFailed, "Scan konnte nicht gestartet werden", sys(started));
    busy.owned = false;
    bool finished = wait_done(job->done, job->deadline);
    if (!finished) {
        job->cancel = true;
        start_thread(cancel_thread, job);
        finished = wait_done(job->done, GetTickCount64() + 15000);
    }
    discard_input();
    if (!finished)
        throw Error(err::ScanFailed, "Zeitüberschreitung beim Scannen – der Scanner reagiert nicht; er bleibt belegt, bis er aufgibt",
                    json::object({{"timeoutSeconds", json::number(timeout)}}));
    if (job->error) std::rethrow_exception(job->error);
    if (job->timedOut)
        throw Error(err::ScanFailed, "Zeitüberschreitung beim Scannen", json::object({{"timeoutSeconds", json::number(timeout)}}));

    const std::vector<std::string>& pages = job->pages;
    const LONG usedRes = job->usedRes;
    std::vector<fs::path> files;
    if (format == "pdf") {
        files = write_pdfs(pages, usedRes, folder, name, combine);
    } else {
        for (size_t i = 0; i < pages.size(); ++i) {
            std::string bytes = pages[i];
            const bool asIs = (format == "jpg" && is_jpeg(bytes)) || (format == "png" && bytes.rfind("\x89PNG", 0) == 0) ||
                              (format == "tiff" && (bytes.rfind("II*", 0) == 0 || bytes.rfind("MM", 0) == 0));
            if (!asIs) {
                const image::Decoded d = image::decode(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
                const std::vector<uint8_t> e = format == "tiff" ? image::encode_tiff({d.bitmap}, usedRes)
                                                                : image::encode(d.bitmap, format == "jpg" ? "jpeg" : "png", 90, usedRes);
                bytes.assign(reinterpret_cast<const char*>(e.data()), e.size());
            }
            const fs::path target = unique_path(folder, pages.size() == 1 ? name : name + " " + std::to_string(i + 1), format);
            write_file(target, bytes);
            files.push_back(target);
        }
    }
    set_text(ctx.result, json::object({{"files", files_json(ctx, files)},
                                       {"pages", json::number(static_cast<long long>(pages.size()))},
                                       {"device", json::quote(dev.name)},
                                       {"source", json::quote(job->unit)},
                                       {"resolution", json::number(static_cast<long long>(usedRes))},
                                       {"format", json::quote(requestedFormat)},
                                       {"folder", json::quote(from_path(folder))},
                                       {"ms", json::number(static_cast<long long>(GetTickCount64() - t0))}}));
}

// GFM ( "Scan.Panel" { ; optionen } ) – Windows-Scanfenster; optionen: device, folder, name, format (pdf); title/mode
// gibt Windows vor. Rückgabe wie macOS: {"files", "device", "folder", "error"}
void scan_panel(Context& ctx) {
    require_main_thread(ctx);
    const Value o = options_arg(ctx, 0);
    const std::string format = utf::to_lower_ascii(opt_text(o, "format"));
    if (!format.empty() && format != "pdf") throw Error(err::InvalidParameter, "format: leer (wie gescannt) oder pdf");
    const std::string name = opt_text(o, "name", "Scan");
    BusyGuard busy;
    win::ComInit com;
    Com<IWiaDevMgr2> mgr = manager();
    const Device dev = find_scanner(mgr.get(), opt_text(o, "device"));
    const fs::path folder = scan_folder(ctx, o);
    Bstr id(dev.id), dir(from_path(folder)), file(name);
    LONG n = 0;
    BSTR* paths = nullptr;
    Com<IWiaItem2> used;
    const HRESULT hr = mgr->GetImageDlg(0, id.b, win::owner_window(), dir.b, file.b, &n, &paths, used.put());
    std::vector<fs::path> files;
    for (LONG i = 0; paths && i < n; ++i) {
        if (paths[i]) files.push_back(fs::path(std::wstring(paths[i])));
        SysFreeString(paths[i]);
    }
    if (paths) CoTaskMemFree(paths);
    std::string error;
    if (FAILED(hr)) error = win::hresult_text(hr);
    if (format == "pdf" && !files.empty()) {
        std::vector<std::string> pages;
        for (const auto& f : files) pages.push_back(read_file(f));
        const std::vector<fs::path> pdfs = write_pdfs(pages, 0, folder, name, true);  // alle Seiten, auch aus mehrseitigem TIFF
        std::error_code ec;
        for (const auto& f : files)
            if (f != pdfs.front()) fs::remove(f, ec);
        files = pdfs;
    }
    set_text(ctx.result, json::object({{"files", files_json(ctx, files)},
                                       {"device", json::quote(dev.name)},
                                       {"folder", json::quote(from_path(folder))},
                                       {"error", json::quote(error)}}));
}

}  // namespace

void scan_shutdown() {}  // ein noch laufender Scan-Thread hält die DLL selbst (FreeLibraryAndExitThread)

void register_scan_module() {
    auto reg = [](const char* name, const char* sig, const char* desc, int mn, int mx, Handler h) {
        register_function({name, sig, desc, mn, mx, "mac,win", false, h});
    };
    reg("Scan.Devices", "Scan.Devices { ( wartezeit ) }",
        "Scanner (USB, Netzwerk, freigegeben) als JSON-Array (name, id, transport, selected); wartezeit in ms", 0, 1, scan_devices);
    reg("Scan.SelectDevice", "Scan.SelectDevice { ( titel ) }",
        "Fenster zur Scannerauswahl; liefert den Namen (leer bei Abbruch) und merkt ihn für Scan.Acquire/Scan.Panel", 0, 1,
        scan_select_device);
    reg("Scan.Panel", "Scan.Panel { ( optionen ) }",
        "Scanfenster des Systems mit Vorschau (optionen: device, title, folder, name, mode, format); liefert die Dateien als JSON",
        0, 1, scan_panel);
    reg("Scan.Acquire", "Scan.Acquire { ( optionen ) }",
        "Scannt ohne Fenster (optionen: device, source, duplex, resolution, colorMode, paper, format, combine, folder, name, "
        "timeoutSeconds); liefert die Dateien als JSON",
        0, 1, scan_acquire);
}

}  // namespace gfm
