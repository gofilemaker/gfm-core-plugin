// gFM Core – Modul UI für Windows (Block 10c): Dialog.* (IFileDialog) und Progress.* (eigenes Fenster)
//
// Gleiche Aufrufe und Ergebnisse wie ui_mac.mm. Alles läuft auf dem Hauptthread von FileMaker; ohne
// Benutzeroberfläche (Server) oder außerhalb des Hauptthreads tut Progress.* nichts und Dialog.* meldet einen
// Fehler.
//
// Fortschrittsfenster: ein Werkzeugfenster ohne Schließfeld, das FileMaker gehört (bleibt darüber) und weder
// beim Zeigen noch beim Klick auf „Abbrechen“ aktiv wird (WM_MOUSEACTIVATE → MA_NOACTIVATE; die Schaltfläche
// holt sich keinen Fokus, sonst würde Windows FileMaker mitten im Plugin-Aufruf deaktivieren). Es erscheint
// über dem FileMaker-Fenster auf dessen Bildschirm, innerhalb des Arbeitsbereichs, in dessen Auflösung (dpi). Balken und Texte zeichnet es selbst (doppelt gepuffert): Das Standard-
// Fortschrittssteuerelement animiert über Zeitgeber, die während eines Scripts nicht laufen, und hängt von der
// Version der Common Controls im Prozess ab. Bei jedem Aufruf wird sofort neu gezeichnet (UpdateWindow);
// Progress.Update/Step/Cancelled stellen nur Nachrichten dieses Fensters und seiner Schaltfläche zu; Mausbewegungen
// und Klicks an andere Fenster verwerfen sie, Tastatur und alle übrigen Nachrichten bleiben für FileMaker
// (siehe pump_window_messages). Den Klick auf „Abbrechen“ erkennen zusätzlich ein thread-lokaler Maus-Hook und der
// Tastenzustand, und zwar nach der Lage auf dem Bildschirm: Während eines Scripts hält FileMaker die Maus fest, der
// Klick ist dann an ein FileMaker-Fenster adressiert (siehe point_on_button, mouse_hook).
//
// Austausch im laufenden Betrieb: Die Fensterklasse trägt die Ladeadresse im Namen und wird in ui_shutdown()
// mit dem Fenster und den Schriften abgebaut, bevor FileMaker die DLL entlädt (vgl. ui_mac.mm).
//
// Status: Progress.* auf Windows bestätigt (FileMaker Pro 21.0.2, Windows 10, Block 11, Etappe 7, einschließlich
// Abbrechen während eines Scripts); Dialog.* siehe docs/tests/plattformtest.md.
#include "util/win.h"

#include <shobjidl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "core/fmx.h"
#include "image/image.h"
#include "progress_run.h"

namespace gfm {
namespace {

using win::Com;
using win::narrow;
using win::wide;

void require_main_thread(const Context& ctx) {
    if (!win::on_main_thread())
        throw Error(err::NotSupportedOnPlatform, ctx.function + " geht nur auf dem Hauptthread von FileMaker Pro");
}

// "pdf xml", "pdf;xml", "*.pdf, *.xml" → {"pdf", "xml"} (wie ui_mac.mm)
std::vector<std::wstring> file_types(const std::string& list) {
    std::vector<std::wstring> out;
    std::string cur;
    auto flush = [&] {
        size_t b = 0;
        while (b < cur.size() && (cur[b] == '*' || cur[b] == '.')) ++b;
        if (b < cur.size()) out.push_back(wide(cur.substr(b)));
        cur.clear();
    };
    for (char c : list) {
        if (c == ' ' || c == ';' || c == ',' || c == '|' || c == '\r' || c == '\n' || c == '\t') flush();
        else cur.push_back(c);
    }
    flush();
    return out;
}

std::string check_format(const Context& ctx, fmx::uint32 index) {
    const std::string f = utf::to_lower_ascii(ctx.args.text(index, "native"));
    if (f != "native" && f != "filemaker") throw Error(err::InvalidParameter, "format muss \"native\" oder \"filemaker\" sein");
    return f;
}

std::string result_path(const Context& ctx, const std::string& p, const std::string& format, bool directory) {
    if (format != "filemaker") return p;
    return filemaker_path(ctx, directory && !p.empty() && p.back() != '\\' ? p + "\\" : p);
}

std::string item_path(IShellItem* item) {
    PWSTR s = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &s)) || !s) return {};
    std::string p = narrow(s);
    CoTaskMemFree(s);
    return p;
}

[[noreturn]] void dialog_error(const char* what, HRESULT hr) {
    throw Error(err::Internal, std::string("Dateidialog: ") + what,
                json::object({{"system", json::quote(win::hresult_text(hr))}}));
}

// Gemeinsame Einstellungen; liefert false, wenn der Benutzer abbricht.
bool run_dialog(const Context& ctx, IFileDialog* d, const std::string& title, const std::string& folder,
                const std::vector<std::wstring>& types, FILEOPENDIALOGOPTIONS extra) {
    FILEOPENDIALOGOPTIONS o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | extra);
    if (!title.empty()) d->SetTitle(wide(title).c_str());
    if (!folder.empty()) {
        Com<IShellItem> start;
        if (SUCCEEDED(SHCreateItemFromParsingName(wide(native_path(ctx, folder)).c_str(), nullptr, IID_IShellItem,
                                                  start.put_void())))
            d->SetFolder(start.get());
    }
    std::wstring name, spec;
    if (!types.empty()) {
        for (const auto& t : types) {
            name += (name.empty() ? L"" : L", ") + t;
            spec += (spec.empty() ? L"*." : L";*.") + t;
        }
        const COMDLG_FILTERSPEC f[] = {{name.c_str(), spec.c_str()}};
        d->SetFileTypes(1, f);
        d->SetFileTypeIndex(1);
    }
    const HRESULT hr = d->Show(win::owner_window());
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return false;
    if (FAILED(hr)) dialog_error("konnte nicht angezeigt werden", hr);
    return true;
}

// GFM ( "Dialog.OpenFile" { ; titel ; startordner ; dateitypen ; mehrfach ; format } )
void dialog_open_file(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 4);
    win::ComInit com;
    Com<IFileOpenDialog> d;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, d.put_void());
    if (FAILED(hr)) dialog_error("nicht verfügbar", hr);
    const bool multi = ctx.args.integer(3, 0) != 0;
    if (!run_dialog(ctx, d.get(), ctx.args.text(0), ctx.args.text(1), file_types(ctx.args.text(2)),
                    FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | (multi ? FOS_ALLOWMULTISELECT : 0))) {
        set_text(ctx.result, "");
        return;
    }
    Com<IShellItemArray> items;
    if (FAILED(hr = d->GetResults(items.put()))) dialog_error("Auswahl nicht lesbar", hr);
    DWORD n = 0;
    items->GetCount(&n);
    std::string out;
    for (DWORD i = 0; i < n; ++i) {
        Com<IShellItem> it;
        if (FAILED(items->GetItemAt(i, it.put()))) continue;
        const std::string p = item_path(it.get());
        if (!p.empty()) out += (out.empty() ? "" : "\r") + result_path(ctx, p, format, false);
    }
    set_text(ctx.result, out);
}

// GFM ( "Dialog.SaveFile" { ; titel ; dateiname ; startordner ; dateitypen ; format } )   wie BE_FileSaveDialog
void dialog_save_file(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 4);
    win::ComInit com;
    Com<IFileSaveDialog> d;
    HRESULT hr = CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileSaveDialog, d.put_void());
    if (FAILED(hr)) dialog_error("nicht verfügbar", hr);
    const std::vector<std::wstring> types = file_types(ctx.args.text(3));
    if (!ctx.args.text(1).empty()) d->SetFileName(wide(ctx.args.text(1)).c_str());
    if (!types.empty()) d->SetDefaultExtension(types.front().c_str());
    if (!run_dialog(ctx, d.get(), ctx.args.text(0), ctx.args.text(2), types, FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST)) {
        set_text(ctx.result, "");
        return;
    }
    Com<IShellItem> it;
    if (FAILED(hr = d->GetResult(it.put()))) dialog_error("Auswahl nicht lesbar", hr);
    const std::string p = item_path(it.get());
    set_text(ctx.result, p.empty() ? std::string() : result_path(ctx, p, format, false));
}

// GFM ( "Dialog.SelectFolder" { ; titel ; startordner ; format } )
void dialog_select_folder(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 2);
    win::ComInit com;
    Com<IFileOpenDialog> d;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, d.put_void());
    if (FAILED(hr)) dialog_error("nicht verfügbar", hr);
    if (!run_dialog(ctx, d.get(), ctx.args.text(0), ctx.args.text(1), {}, FOS_PICKFOLDERS | FOS_PATHMUSTEXIST)) {
        set_text(ctx.result, "");
        return;
    }
    Com<IShellItem> it;
    if (FAILED(hr = d->GetResult(it.put()))) dialog_error("Auswahl nicht lesbar", hr);
    const std::string p = item_path(it.get());
    set_text(ctx.result, p.empty() ? std::string() : result_path(ctx, p, format, true));
}

// ================================================================== Fortschrittsfenster
struct ProgressState {
    std::string title = "gFM";
    std::string top;
    std::string bottom;
    std::string button = i18n::text("cancel");
    double value = -1;  // < 0: unbestimmt
};

ProgressState& state() {
    static ProgressState s;
    return s;
}

constexpr int kButtonId = 1001;

struct Window {
    HWND hwnd = nullptr;
    HWND button = nullptr;
    HFONT font = nullptr, bold = nullptr;
    UINT dpi = 96;
    bool cancelled = false;
    bool pressing = false;          // Maus über „Abbrechen“ gedrückt
    bool wantVisible = false;       // zwischen Zeigen und Ausblenden (Fenster nach Verlust neu anlegen)
    WNDPROC buttonProc = nullptr;   // ursprüngliche Fensterprozedur der Schaltfläche
    std::wstring className;
    HHOOK mouseHook = nullptr;      // WH_MOUSE dieses Threads, solange das Fenster sichtbar ist
    bool hookDown = false;          // Maustaste über „Abbrechen“ gedrückt (über den Hook gesehen)
    bool polledDown = false;        // ebenso, über den Tastenzustand gesehen
};
Window g;

int px(int v) { return MulDiv(v, static_cast<int>(g.dpi), 96); }

UINT dpi_for(HWND w) {
    using Fn = UINT(WINAPI*)(HWND);
    static Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    if (fn && w) {
        const UINT d = fn(w);
        if (d) return d;
    }
    HDC dc = GetDC(nullptr);
    const int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return d > 0 ? static_cast<UINT>(d) : 96;
}

void make_fonts() {
    if (g.font) DeleteObject(g.font);
    if (g.bold) DeleteObject(g.bold);
    const int h = -MulDiv(9, static_cast<int>(g.dpi), 72);
    g.font = CreateFontW(h, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g.bold = CreateFontW(h, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

// Maße in 96 dpi (wie ui_mac.mm: 440 × 132)
constexpr int kW = 440, kH = 132;
constexpr DWORD kStyle = WS_POPUP | WS_CAPTION;
constexpr DWORD kExStyle = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;

// Fenstergröße samt Rahmen für eine Auflösung (AdjustWindowRectExForDpi ab Windows 10 1607)
SIZE window_size(UINT dpi) {
    using Fn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi")));
    RECT r{0, 0, MulDiv(kW, static_cast<int>(dpi), 96), MulDiv(kH, static_cast<int>(dpi), 96)};
    if (!fn || !fn(&r, kStyle, FALSE, kExStyle, dpi)) AdjustWindowRectEx(&r, kStyle, FALSE, kExStyle);
    return SIZE{r.right - r.left, r.bottom - r.top};
}

void layout() {
    if (!g.button) return;
    SetWindowPos(g.button, nullptr, px(kW - 120), px(kH - 44), px(100), px(28), SWP_NOZORDER | SWP_NOACTIVATE);
}

void paint(HDC target) {
    RECT rc;
    GetClientRect(g.hwnd, &rc);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bmp = CreateCompatibleBitmap(target, rc.right, rc.bottom);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    FillRect(dc, &rc, GetSysColorBrush(COLOR_BTNFACE));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    const ProgressState& s = state();

    HGDIOBJ oldFont = SelectObject(dc, g.bold);
    RECT top{px(20), px(16), rc.right - px(20), px(38)};
    const std::wstring t = wide(s.top);
    DrawTextW(dc, t.c_str(), static_cast<int>(t.size()), &top, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS | DT_NOPREFIX);

    RECT bar{px(20), px(46), rc.right - px(20), px(62)};
    HBRUSH frame = GetSysColorBrush(COLOR_BTNSHADOW);
    FrameRect(dc, &bar, frame);
    RECT inner{bar.left + 1, bar.top + 1, bar.right - 1, bar.bottom - 1};
    FillRect(dc, &inner, GetSysColorBrush(COLOR_WINDOW));
    const int width = inner.right - inner.left;
    RECT fill = inner;
    if (s.value < 0) {  // unbestimmt: ein Viertel breites Stück, das mit der Zeit wandert
        const int seg = std::max(1, width / 4);
        const int pos = static_cast<int>((GetTickCount64() / 6) % static_cast<ULONGLONG>(width + seg)) - seg;
        fill.left = inner.left + std::max(0, pos);
        fill.right = inner.left + std::min(width, pos + seg);
    } else {
        fill.right = inner.left + static_cast<int>(width * std::min(100.0, s.value) / 100.0 + 0.5);
    }
    if (fill.right > fill.left) FillRect(dc, &fill, GetSysColorBrush(COLOR_HIGHLIGHT));

    SelectObject(dc, g.font);
    RECT bottom{px(20), px(kH - 46), s.button.empty() ? rc.right - px(20) : px(kW - 130), px(kH - 14)};
    const std::wstring b = wide(s.bottom);
    DrawTextW(dc, b.c_str(), static_cast<int>(b.size()), &bottom, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);

    BitBlt(target, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wp) == kButtonId && HIWORD(wp) == BN_CLICKED) {
                g.cancelled = true;
                EnableWindow(g.button, FALSE);
                return 0;
            }
            break;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            if (g.hwnd == h) paint(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_CLOSE:  // kein Schließfeld; Alt+F4 zählt als Abbrechen
            g.cancelled = true;
            return 0;
        case WM_MOUSEACTIVATE:  // Klicks aktivieren das Fenster nicht (FileMaker bleibt aktiv)
            return MA_NOACTIVATE;
        case WM_NCDESTROY:  // auch, wenn Windows es mit seinem Besitzer zerstört
            if (g.hwnd == h) g.hwnd = g.button = nullptr;
            g.pressing = false;
            break;
        case WM_DPICHANGED: {
            g.dpi = HIWORD(wp);
            make_fonts();
            SendMessageW(g.button, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), TRUE);
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            layout();
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// „Abbrechen“ ohne Fokus: Die Standard-Schaltfläche ruft beim Drücken SetFocus und aktiviert damit das Fenster.
// Hier übernimmt die Unterklasse Drücken, Ziehen und Loslassen selbst und meldet nur den Klick.
LRESULT CALLBACK button_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            if (IsWindowEnabled(h)) {
                g.pressing = true;
                SetCapture(h);
                SendMessageW(h, BM_SETSTATE, TRUE, 0);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (!g.pressing) break;  // Hover-Darstellung macht die Schaltfläche selbst
            if (!(wp & MK_LBUTTON)) {  // außerhalb losgelassen, ohne dass das Loslassen ankam (FileMaker im Hintergrund)
                g.pressing = false;
                ReleaseCapture();
                SendMessageW(h, BM_SETSTATE, FALSE, 0);
                return 0;
            } else {
                RECT rc;
                GetClientRect(h, &rc);
                const POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                SendMessageW(h, BM_SETSTATE, PtInRect(&rc, pt) ? TRUE : FALSE, 0);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g.pressing) {
                g.pressing = false;
                RECT rc;
                GetClientRect(h, &rc);
                const POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                ReleaseCapture();
                SendMessageW(h, BM_SETSTATE, FALSE, 0);
                if (PtInRect(&rc, pt) && g.hwnd)
                    SendMessageW(g.hwnd, WM_COMMAND, MAKEWPARAM(kButtonId, BN_CLICKED), reinterpret_cast<LPARAM>(h));
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (g.pressing) {
                g.pressing = false;
                SendMessageW(h, BM_SETSTATE, FALSE, 0);
            }
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        default:
            break;
    }
    return g.buttonProc ? CallWindowProcW(g.buttonProc, h, msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
}

// Arbeitsbereich des Bildschirms, auf dem das Fenster erscheinen soll: der des Besitzers, sonst der Hauptbildschirm
RECT work_area(HWND owner) {
    HMONITOR mon = owner && !IsIconic(owner) ? MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST)
                                              : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (mon && GetMonitorInfoW(mon, &mi)) return mi.rcWork;
    return RECT{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
}

// Schriften und Größe an die Auflösung des Bildschirms anpassen, auf dem das Fenster jetzt liegt
void sync_dpi() {
    const UINT d = dpi_for(g.hwnd);
    if (d == g.dpi && g.font) return;
    g.dpi = d;
    make_fonts();
    if (g.button) SendMessageW(g.button, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), FALSE);
    const SIZE sz = window_size(g.dpi);
    SetWindowPos(g.hwnd, nullptr, 0, 0, sz.cx, sz.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    layout();
}

// Vor dem Zeigen: Besitzer prüfen (das FileMaker-Fenster kann gewechselt haben), auf dessen Bildschirm bringen,
// mittig im oberen Drittel des Besitzers, ganz im Arbeitsbereich
void place_window() {
    HWND owner = win::owner_window();
    if (owner == g.hwnd) owner = nullptr;
    if (owner && GetWindow(g.hwnd, GW_OWNER) != owner) SetWindowLongPtrW(g.hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner));
    owner = GetWindow(g.hwnd, GW_OWNER);
    SetWindowPos(g.hwnd, owner ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    const RECT wa = work_area(owner);
    SetWindowPos(g.hwnd, nullptr, wa.left, wa.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    sync_dpi();
    RECT w;
    GetWindowRect(g.hwnd, &w);
    const int ww = w.right - w.left, wh = w.bottom - w.top;
    RECT a = wa;
    if (owner && !IsIconic(owner)) GetWindowRect(owner, &a);
    int x = (a.left + a.right) / 2 - ww / 2;
    int y = std::max<int>(a.top, (a.top + a.bottom) / 2 - wh / 2 - (a.bottom - a.top) / 6);
    x = std::max<int>(wa.left, std::min<int>(x, wa.right - ww));
    y = std::max<int>(wa.top, std::min<int>(y, wa.bottom - wh));
    SetWindowPos(g.hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    sync_dpi();  // falls die Lage den Bildschirm gewechselt hat
}

bool ensure_window() {
    if (g.hwnd && !IsWindow(g.hwnd)) g.hwnd = g.button = nullptr;  // mit dem Besitzer untergegangen
    if (g.hwnd) return true;
    HINSTANCE inst = win::self_module();
    wchar_t name[64];
    std::swprintf(name, 64, L"gFMCoreProgress_%p", static_cast<void*>(inst));
    g.className = name;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.lpszClassName = name;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    HWND owner = win::owner_window();
    const RECT wa = work_area(owner);
    const SIZE sz = window_size(dpi_for(owner));
    g.hwnd = CreateWindowExW(kExStyle | (owner ? 0 : WS_EX_TOPMOST), name, L"gFM", kStyle, wa.left, wa.top, sz.cx, sz.cy, owner,
                             nullptr, inst, nullptr);
    if (!g.hwnd) return false;
    g.button = CreateWindowExW(0, L"BUTTON", win::wide(i18n::text("cancel")).c_str(), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, g.hwnd,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(kButtonId)), inst, nullptr);
    if (g.button)
        g.buttonProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g.button, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(button_proc)));
    g.dpi = 0;  // sync_dpi setzt Schriften, Größe und Lage der Schaltfläche
    sync_dpi();
    return true;
}

void apply_state() {
    const ProgressState& s = state();
    SetWindowTextW(g.hwnd, wide(s.title).c_str());
    SetWindowTextW(g.button, wide(s.button).c_str());
    ShowWindow(g.button, s.button.empty() ? SW_HIDE : SW_SHOWNA);
}

void show_window(bool fresh = true);

void redraw() {
    if (g.wantVisible && (!g.hwnd || !IsWindow(g.hwnd))) {  // mit seinem FileMaker-Fenster untergegangen: neu anlegen
        show_window(false);
        return;
    }
    if (!g.hwnd || !IsWindowVisible(g.hwnd)) return;
    apply_state();
    // Während ein Script läuft, kommt FileMaker nicht zum Zeichnen: sofort selbst zeichnen.
    RedrawWindow(g.hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_FRAME);
}

void click_cancel(const char* weg) {
    if (!g.hwnd || !g.button || !IsWindowEnabled(g.button)) return;
    if (trace_enabled()) write_log("trace", std::string("Progress: Abbrechen über ") + weg);
    SendMessageW(g.hwnd, WM_COMMAND, MAKEWPARAM(kButtonId, BN_CLICKED), reinterpret_cast<LPARAM>(g.button));
}

// Liegt der Bildschirmpunkt sichtbar auf „Abbrechen“? Während ein Script läuft, hält FileMaker die Maus fest
// (Capture): Klicks auf „Abbrechen“ sind dann an ein FileMaker-Fenster adressiert, nicht an die Schaltfläche
// (Block 11, Etappe 7, Trace unter Windows: WM_LBUTTONDOWN/UP „woanders“). Maßgeblich ist deshalb die Lage.
bool point_on_button(POINT pt) {
    if (!g.button || !g.hwnd || !IsWindowVisible(g.hwnd)) return false;
    RECT r;
    if (!GetWindowRect(g.button, &r) || !PtInRect(&r, pt)) return false;
    const HWND w = WindowFromPoint(pt);
    return w == g.button || w == g.hwnd;
}

std::string class_of(HWND h) {
    wchar_t c[64] = L"";
    if (h) GetClassNameW(h, c, 64);
    return narrow(c);
}

// Der thread-lokale Maus-Hook wird bei jedem Abholen einer Mausnachricht aufgerufen, gleich wer sie abholt
// (FileMaker selbst oder pump_window_messages), und meldet Drücken und Loslassen über der Schaltfläche.
LRESULT CALLBACK mouse_hook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && g.button && g.hwnd && IsWindowVisible(g.hwnd)) {
        const auto* ms = reinterpret_cast<const MOUSEHOOKSTRUCT*>(lp);
        const bool over = ms->hwnd == g.button || point_on_button(ms->pt);
        if (trace_enabled() && (over || wp == WM_LBUTTONUP) && wp != WM_MOUSEMOVE)
            write_log("trace", "Progress: Hook " + std::to_string(static_cast<unsigned>(wp)) + (over ? " auf Abbrechen" : " woanders") +
                                   " (an " + class_of(ms->hwnd) + ")");
        if ((wp == WM_LBUTTONDOWN || wp == WM_LBUTTONDBLCLK) && over && IsWindowEnabled(g.button)) {
            g.hookDown = true;
            SendMessageW(g.button, BM_SETSTATE, TRUE, 0);
        } else if (wp == WM_LBUTTONUP && g.hookDown) {
            g.hookDown = false;
            SendMessageW(g.button, BM_SETSTATE, FALSE, 0);
            if (over) click_cancel("Maus-Hook");
        }
    }
    return CallNextHookEx(g.mouseHook, code, wp, lp);
}

void install_hook() {
    if (!g.mouseHook) g.mouseHook = SetWindowsHookExW(WH_MOUSE, mouse_hook, nullptr, GetCurrentThreadId());
}

void remove_hook() {
    if (g.mouseHook) UnhookWindowsHookEx(g.mouseHook);
    g.mouseHook = nullptr;
    g.hookDown = false;
}

// Rückfall ohne Nachrichten: Zustand der (primären) Maustaste, während der Zeiger über „Abbrechen“ steht.
// Drücken und Loslassen über der Schaltfläche zählen als Klick; einen Klick, der ganz zwischen zwei Aufrufen
// liegt, fängt der Hook.
void poll_button() {
    if (!g.button || !IsWindowVisible(g.hwnd) || !IsWindowEnabled(g.button)) return;
    const int vk = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    POINT pt;
    const bool over = GetCursorPos(&pt) && point_on_button(pt);
    if (down) {
        if (over && !g.polledDown && !g.hookDown && !g.pressing) {
            if (trace_enabled()) write_log("trace", "Progress: Taste gedrückt über Abbrechen");
            g.polledDown = true;
            SendMessageW(g.button, BM_SETSTATE, TRUE, 0);
        }
        return;
    }
    if (g.polledDown) {
        g.polledDown = false;
        SendMessageW(g.button, BM_SETSTATE, FALSE, 0);
        if (over) click_cancel("Tastenzustand");
    }
}

bool is_mouse_input(UINT msg) {
    return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_NCMOUSEMOVE && msg <= WM_NCXBUTTONDBLCLK);
}

// Klick auf „Abbrechen“ abholen und Zeichnen, ohne FileMaker-Code auszuführen.
// Windows stellt Eingaben streng der Reihe nach zu: Ein Filter nur auf die Schaltfläche findet deren Klick nicht,
// solange davor noch eine Mausbewegung über FileMaker in der Warteschlange steht – und die gibt es fast immer, weil
// die Maus auf dem Weg zu „Abbrechen“ über das FileMaker-Fenster fährt (Block 11, Etappe 7: Klick kam nie an).
// Deshalb wird der Anfang der Eingabe-Warteschlange angesehen: Mausnachrichten an dieses Fenster werden zugestellt,
// Mausbewegungen und Klicks an andere Fenster verworfen (FileMaker ist beschäftigt; aufgestaute Klicks würden sonst
// nach dem Script ausgelöst). An der ersten anderen Eingabe (Tastatur) ist Schluss, sie bleibt für FileMaker.
// Klicks in die Titelleiste werden nie zugestellt: Deren Verschiebe-Schleife würde alle Nachrichten des Threads
// verteilen und FileMaker-Code mitten im Plugin-Aufruf ausführen.
void pump_window_messages() {
    if (!g.hwnd || !IsWindowVisible(g.hwnd)) return;
    MSG m;
    for (int i = 0; i < 500 && PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE | PM_QS_INPUT); ++i) {
        if (!is_mouse_input(m.message)) break;
        const UINT msg = m.message;
        const bool button = g.button && m.hwnd == g.button && msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST;
        if (trace_enabled() && msg != WM_MOUSEMOVE && msg != WM_NCMOUSEMOVE)
            write_log("trace", "Progress: Warteschlange " + std::to_string(msg) + (button ? " an Abbrechen" : " an " + class_of(m.hwnd)) +
                                   (point_on_button(m.pt) ? ", Punkt auf Abbrechen" : ""));
        if (!PeekMessageW(&m, m.hwnd, msg, msg, PM_REMOVE | PM_QS_INPUT)) break;
        if (button) DispatchMessageW(&m);
    }
    if (g.button)
        for (int i = 0; i < 20 && PeekMessageW(&m, g.button, WM_MOUSEHOVER, WM_MOUSELEAVE, PM_REMOVE); ++i) DispatchMessageW(&m);
    for (HWND h : {g.button, g.hwnd})
        for (int i = 0; h && i < 5 && PeekMessageW(&m, h, WM_PAINT, WM_PAINT, PM_REMOVE); ++i) DispatchMessageW(&m);
    poll_button();
}

bool ui_available() { return has_user_interface() && win::on_main_thread(); }

// fresh: neues Zeigen (Abbruch zurücksetzen); sonst Wiederherstellen nach Verlust des Fensters
void show_window(bool fresh) {
    if (!ensure_window()) return;
    g.wantVisible = true;
    if (fresh) g.cancelled = false;
    EnableWindow(g.button, g.cancelled ? FALSE : TRUE);
    apply_state();
    if (!IsWindowVisible(g.hwnd)) place_window();
    SetWindowPos(g.hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    install_hook();
    redraw();
}

void hide_window() {
    g.wantVisible = false;
    if (g.pressing) ReleaseCapture();  // WM_CAPTURECHANGED setzt den Zustand zurück
    remove_hook();
    g.polledDown = false;
    if (g.hwnd) ShowWindow(g.hwnd, SW_HIDE);
}

void progress_show(Context& ctx) {
    ProgressState& s = state();
    if (ctx.args.has(0)) s.title = ctx.args.text(0);
    if (ctx.args.has(1)) s.top = ctx.args.text(1);
    if (ctx.args.has(2)) s.bottom = ctx.args.text(2);
    if (ctx.args.has(3)) s.button = ctx.args.text(3);
    if (!ui_available()) return;
    show_window();
}

void progress_hide(Context&) {
    if (ui_available()) hide_window();
}

void progress_update(Context&) {
    if (!ui_available()) return;
    redraw();
    pump_window_messages();
}

template <std::string ProgressState::*Member>
void progress_set_text(Context& ctx) {
    state().*Member = ctx.args.text(0);
    if (ui_available()) redraw();
}

// GFM ( "Progress.SetValue" ; wert )   0 … 100; negativ oder leer = unbestimmt (Lauflicht)
void progress_set_value(Context& ctx) {
    state().value = ctx.args.text(0).empty() ? -1.0 : ctx.args.data(0).GetAsNumber().AsFloat();
    if (ui_available()) redraw();
}

// GFM ( "Progress.Start" ; titel ; text { ; optionen } )  optionen: total, cancel, delayMs (500) – wie ui_mac.mm
void progress_start(Context& ctx) {
    const json::Value opt = ctx.args.text(2).empty() ? json::Value{} : json::parse(ctx.args.text(2));
    progress::Run& r = progress::run();
    r.begin(opt.is(json::Value::Type::Object) ? &opt : nullptr);
    ProgressState& s = state();
    s.title = ctx.args.text(0, "gFM");
    s.top = ctx.args.text(1);
    s.bottom = r.status_text();
    s.button = r.cancelLabel;
    s.value = r.percent() < 0 ? -1 : 0;
    if (ui_available() && r.due_draw(false)) {
        show_window();
        r.shown = true;
    }
    set_number(ctx.result, 1);
}

// GFM ( "Progress.Step" { ; text ; schritte } )  → 1, wenn „Abbrechen“ geklickt wurde, sonst 0
void progress_step(Context& ctx) {
    progress::Run& r = progress::run();
    if (!r.active) r.begin(nullptr);
    r.current += ctx.args.integer(1, 1);
    ProgressState& s = state();
    const std::string text = ctx.args.text(0);
    if (!text.empty()) s.top = text;
    s.value = r.percent();
    s.bottom = r.status_text();
    long long cancelled = 0;
    if (ui_available()) {
        if (r.due_draw(false)) {
            if (!r.shown) {
                show_window();
                r.shown = true;
            } else {
                redraw();
            }
            pump_window_messages();
        }
        if (r.shown) cancelled = g.cancelled ? 1 : 0;
    }
    set_number(ctx.result, cancelled);
}

// GFM ( "Progress.End" )  → Dauer in Sekunden seit Progress.Start
void progress_end(Context& ctx) {
    progress::Run& r = progress::run();
    const double secs = r.active ? r.elapsed_s() : 0;
    const bool shown = r.shown;
    r = progress::Run{};
    if (shown && ui_available()) hide_window();
    set_real(ctx.result, static_cast<double>(static_cast<long long>(secs * 10 + 0.5)) / 10);
}

// GFM ( "Progress.Cancelled" ) → 1, wenn seit Progress.Show „Abbrechen“ geklickt wurde
void progress_cancelled(Context& ctx) {
    long long r = 0;
    if (ui_available()) {
        pump_window_messages();
        r = g.cancelled ? 1 : 0;
    }
    set_number(ctx.result, r);
}

// ================================================================== Window.ID, Clipboard.* (Block 11, Etappe 3)
// GFM ( "Window.ID" )   Nummer des vordersten FileMaker-Fensters (HWND des aktiven Dokumentfensters; bei MDI
//   das aktive Kindfenster). 0, wenn FileMaker nicht vorn liegt und kein Fenster aktiv ist.
void window_id(Context& ctx) {
    (void)ctx;
    HWND w = GetActiveWindow();
    if (!w) {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (pid == GetCurrentProcessId()) w = fg;
    }
    if (w) {
        HWND root = GetAncestor(w, GA_ROOTOWNER);
        if (root) w = root;
        if (HWND client = FindWindowExW(w, nullptr, L"MDIClient", nullptr)) {
            if (HWND child = reinterpret_cast<HWND>(SendMessageW(client, WM_MDIGETACTIVE, 0, 0))) w = child;
        }
    }
    set_number(ctx.result, static_cast<long long>(reinterpret_cast<intptr_t>(w)));
}

struct ClipboardLock {
    bool ok = false;
    ClipboardLock() {
        for (int i = 0; i < 10 && !ok; ++i) {
            ok = OpenClipboard(nullptr) != 0;
            if (!ok) Sleep(20);
        }
    }
    ~ClipboardLock() {
        if (ok) CloseClipboard();
    }
};

std::vector<uint8_t> global_bytes(HANDLE h) {
    std::vector<uint8_t> out;
    if (!h) return out;
    const SIZE_T n = GlobalSize(h);
    const void* p = GlobalLock(h);
    if (p && n) out.assign(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
    if (p) GlobalUnlock(h);
    return out;
}

// GFM ( "Clipboard.GetText" )
void clipboard_get_text(Context& ctx) {
    ClipboardLock lock;
    if (!lock.ok) throw Error(err::AccessDenied, "Zwischenablage ist belegt");
    std::string out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) {
            out = win::narrow(p);
            GlobalUnlock(h);
        }
    }
    set_text(ctx.result, out);
}

// GFM ( "Clipboard.GetImage" { ; format ; dateiname } )
void clipboard_get_image(Context& ctx) {
    std::string format = utf::to_lower_ascii(ctx.args.text(0, "png"));
    if (format.empty()) format = "png";
    if (format == "jpg") format = "jpeg";
    if (format != "png" && format != "jpeg") throw Error(err::InvalidParameter, "format muss PNG oder JPEG sein");
    std::string name = ctx.args.text(1);
    if (name.empty()) name = format == "png" ? "image.png" : "image.jpg";
    std::vector<uint8_t> raw;
    {
        ClipboardLock lock;
        if (!lock.ok) throw Error(err::AccessDenied, "Zwischenablage ist belegt");
        const UINT png = RegisterClipboardFormatW(L"PNG");
        if (png && IsClipboardFormatAvailable(png)) raw = global_bytes(GetClipboardData(png));
        if (raw.empty() && IsClipboardFormatAvailable(CF_DIB)) {
            const std::vector<uint8_t> dib = global_bytes(GetClipboardData(CF_DIB));
            if (dib.size() >= sizeof(BITMAPINFOHEADER)) {
                // BMP-Datei = 14-Byte-Kopf + DIB; Datenbeginn nach Kopf, Farbmasken und Palette
                const BITMAPINFOHEADER* bih = reinterpret_cast<const BITMAPINFOHEADER*>(dib.data());
                DWORD offset = 14 + bih->biSize;
                if (bih->biCompression == BI_BITFIELDS && bih->biSize == sizeof(BITMAPINFOHEADER)) offset += 12;
                const DWORD colors = bih->biClrUsed ? bih->biClrUsed : (bih->biBitCount <= 8 ? (1u << bih->biBitCount) : 0);
                offset += colors * 4;
                const DWORD total = static_cast<DWORD>(14 + dib.size());
                raw = {'B', 'M',
                       static_cast<uint8_t>(total), static_cast<uint8_t>(total >> 8), static_cast<uint8_t>(total >> 16), static_cast<uint8_t>(total >> 24),
                       0, 0, 0, 0,
                       static_cast<uint8_t>(offset), static_cast<uint8_t>(offset >> 8), static_cast<uint8_t>(offset >> 16), static_cast<uint8_t>(offset >> 24)};
                raw.insert(raw.end(), dib.begin(), dib.end());
            }
        }
    }
    if (raw.empty()) throw Error(err::ClipboardNoImage, "Kein Bild in der Zwischenablage");
    const image::Decoded dec = image::decode(raw.data(), raw.size());
    const std::vector<uint8_t> out = image::encode(dec.bitmap, format, 90, dec.dpiX);
    set_image(ctx.result, format == "png" ? "PNGf" : "JPEG", out, dec.bitmap.width, dec.bitmap.height, name);
}

}  // namespace

void ui_startup() {}  // Windows: DestroyWindow im Shutdown zerstört die Fenster sofort, es bleibt nichts verwaist

void ui_shutdown() {
    // Shutdown kommt auf dem Hauptthread; Fenster dürfen nur von ihrem Thread zerstört werden.
    if (!win::on_main_thread()) return;
    remove_hook();  // die Hook-Prozedur liegt in dieser DLL
    if (g.button && g.buttonProc) SetWindowLongPtrW(g.button, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g.buttonProc));
    if (g.hwnd && IsWindow(g.hwnd)) DestroyWindow(g.hwnd);  // zerstört auch die Schaltfläche
    g.hwnd = g.button = nullptr;
    g.buttonProc = nullptr;
    g.wantVisible = false;
    if (g.font) DeleteObject(g.font);
    if (g.bold) DeleteObject(g.bold);
    g.font = g.bold = nullptr;
    if (!g.className.empty()) UnregisterClassW(g.className.c_str(), win::self_module());
    g.className.clear();
}

void register_ui_module() {
    win::main_thread_id() = GetCurrentThreadId();  // kFMXT_Init kommt auf dem Hauptthread
    const char* p = "mac,win";
    register_function({"Window.ID", "Window.ID", "Nummer des vordersten FileMaker-Fensters (wie MBS Window.Current)", 0, 0,
                       "mac,win", false, window_id});
    register_function({"Clipboard.GetText", "Clipboard.GetText", "Text der Zwischenablage (leer, wenn keiner da ist)", 0, 0,
                       "mac,win", false, clipboard_get_text});
    register_function({"Clipboard.GetImage", "Clipboard.GetImage { ( format ; dateiname ) }",
                       "Bild der Zwischenablage als PNG (Vorgabe) oder JPEG", 0, 2, "mac,win", false, clipboard_get_image});
    register_function({"Dialog.OpenFile", "Dialog.OpenFile { ( titel ; startordner ; dateitypen ; mehrfach ; format ) }",
                       "Datei auswählen; Ergebnis Pfad(e), Abbrechen → leer; dateitypen z. B. \"pdf xml\"; format native|filemaker",
                       0, 5, p, false, dialog_open_file});
    register_function({"Dialog.SaveFile", "Dialog.SaveFile { ( titel ; dateiname ; startordner ; dateitypen ; format ) }",
                       "Speicherort wählen (wie BE_FileSaveDialog); Abbrechen → leer", 0, 5, p, false, dialog_save_file});
    register_function({"Dialog.SelectFolder", "Dialog.SelectFolder { ( titel ; startordner ; format ) }",
                       "Ordner auswählen; Abbrechen → leer", 0, 3, p, false, dialog_select_folder});

    register_function({"Progress.Show", "Progress.Show { ( titel ; text oben ; text unten ; schaltfläche ) }",
                       "Fortschrittsfenster zeigen (Ersatz für MBS ProgressDialog.Show); auf dem Server wirkungslos",
                       0, 4, p, true, progress_show});
    register_function({"Progress.Hide", "Progress.Hide", "Fortschrittsfenster ausblenden", 0, 0, p, true, progress_hide});
    register_function({"Progress.Update", "Progress.Update", "Neu zeichnen und Klick auf „Abbrechen“ annehmen",
                       0, 0, p, true, progress_update});
    register_function({"Progress.SetValue", "Progress.SetValue ( wert )", "Fortschritt 0 … 100; negativ = unbestimmt",
                       1, 1, p, true, progress_set_value});
    register_function({"Progress.SetTitle", "Progress.SetTitle ( text )", "Fenstertitel", 1, 1, p, true,
                       progress_set_text<&ProgressState::title>});
    register_function({"Progress.SetTopText", "Progress.SetTopText ( text )", "Text über dem Balken", 1, 1, p, true,
                       progress_set_text<&ProgressState::top>});
    register_function({"Progress.SetBottomText", "Progress.SetBottomText ( text )", "Text unter dem Balken", 1, 1, p, true,
                       progress_set_text<&ProgressState::bottom>});
    register_function({"Progress.SetButton", "Progress.SetButton ( text )", "Beschriftung der Schaltfläche; leer blendet sie aus",
                       1, 1, p, true, progress_set_text<&ProgressState::button>});
    register_function({"Progress.Cancelled", "Progress.Cancelled", "1, wenn „Abbrechen“ seit Progress.Show geklickt wurde",
                       0, 0, p, true, progress_cancelled});
    register_function({"Progress.Start", "Progress.Start ( titel ; text { ; optionen } )",
                       "Fortschritt beginnen (Fenster nach delayMs, total, cancel)", 0, 3, "mac,win,linux", true, progress_start});
    register_function({"Progress.Step", "Progress.Step { ( text ; schritte ) }",
                       "Weiterzählen, Prozent und Restzeit anzeigen → 1, wenn abgebrochen", 0, 2, "mac,win,linux", true,
                       progress_step});
    register_function({"Progress.End", "Progress.End", "Fortschritt beenden → Dauer in Sekunden", 0, 0, "mac,win,linux", true,
                       progress_end});
}

}  // namespace gfm
