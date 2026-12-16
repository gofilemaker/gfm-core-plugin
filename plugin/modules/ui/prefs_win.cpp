// gFM Core – Info- und Einstellungsdialog für Windows (seit 0.15.0)
//
// FileMaker Pro ruft ihn über Einstellungen > Plugins > gFM Core > „Konfigurieren …“ auf (kFMXT_DoAppPreferences).
// Ein modales Fenster (Besitzer: der Einstellungsdialog von FileMaker) mit zwei Reitern wie unter macOS
// (prefs_mac.mm); Texte und Werte aus prefs_common.h. Änderungen gelten sofort (core/settings.cpp). Größen in
// Punkten bei 96 dpi, umgerechnet auf die Auflösung des Besitzers. Eigene Nachrichtenschleife bis zum Schließen;
// ein WM_QUIT von FileMaker wird weitergereicht.
#include "util/win.h"

#include <commctrl.h>
#include <shellapi.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/fmx.h"
#include "core/settings.h"
#include "prefs_common.h"

namespace gfm {
namespace {

using prefs::T;

enum : int {
    kIdLink0 = 1101,  // bis 1104
    kIdCopy = 1110,
    kIdLang = 1120,
    kIdLevel,
    kIdSize,
    kIdDelay,
    kIdTrace,
    kIdLogOpen,
    kIdEngDelete,
    kIdAllowOpen,
    kIdTabs = 1190,
};
constexpr UINT kMsgRebuild = WM_APP + 41;  // Neuaufbau nach Sprachwechsel (nicht im Ereignis der Auswahlliste selbst)

constexpr int kW = 640, kH = 610;  // Innenmaß bei 96 dpi

struct Combo {
    const char* setting;
    std::vector<std::string> values;
};

struct Dialog {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    HWND tabs = nullptr;
    HWND copied = nullptr;
    HWND engLabel = nullptr;
    HWND engButton = nullptr;
    UINT dpi = 96;
    HFONT font = nullptr, bold = nullptr, title = nullptr, small = nullptr;
    std::string lang;
    int tab = 0;
    bool done = false;
    std::vector<HWND> page[2];
    std::vector<HWND> secondary;  // grau beschriftet
    std::map<HWND, Combo> combos;
    std::vector<std::string> urls;
} d;

int px(int v) { return MulDiv(v, static_cast<int>(d.dpi), 96); }

UINT dpi_of(HWND w) {
    using Fn = UINT(WINAPI*)(HWND);
    static Fn fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    if (fn && w) {
        const UINT v = fn(w);
        if (v) return v;
    }
    HDC dc = GetDC(nullptr);
    const UINT v = static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSY));
    ReleaseDC(nullptr, dc);
    return v ? v : 96;
}

HFONT make_font(int pt, bool boldFace) {
    return CreateFontW(-MulDiv(pt, static_cast<int>(d.dpi), 72), 0, 0, 0, boldFace ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void free_fonts() {
    for (HFONT* f : {&d.font, &d.bold, &d.title, &d.small})
        if (*f) {
            DeleteObject(*f);
            *f = nullptr;
        }
}

HWND add(int page, const wchar_t* cls, const std::string& text, DWORD style, int x, int y, int w, int h, int id = 0,
         HFONT font = nullptr) {
    HWND c = CreateWindowExW(0, cls, win::wide(text).c_str(), WS_CHILD | style, px(x), px(y), px(w), px(h), d.hwnd,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), win::self_module(), nullptr);
    if (!c) return nullptr;
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : d.font), FALSE);
    if (page >= 0) d.page[page].push_back(c);
    return c;
}

HWND label(int page, const std::string& text, int x, int y, int w, HFONT font = nullptr, bool grey = false) {
    HWND c = add(page, L"STATIC", text, SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, x, y, w, 20, 0, font);
    if (grey) d.secondary.push_back(c);
    return c;
}

HWND button(int page, const std::string& text, int x, int y, int w, int id) {
    return add(page, L"BUTTON", text, WS_TABSTOP | BS_PUSHBUTTON, x, y - 4, w, 28, id);
}

HWND combo(int page, int x, int y, int w, int id, const char* setting, const std::vector<std::pair<std::string, std::string>>& items,
           const std::string& current) {
    HWND c = add(page, L"COMBOBOX", "", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x, y - 3, w, 260, id);
    Combo& m = d.combos[c];
    m.setting = setting;
    int sel = 0;
    for (const auto& [title, value] : items) {
        const int i = static_cast<int>(SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(win::wide(title).c_str())));
        if (value == current) sel = i;
        m.values.push_back(value);
    }
    SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
    return c;
}

void show_page(int tab) {
    d.tab = tab;
    for (int p = 0; p < 2; ++p)
        for (HWND c : d.page[p]) ShowWindow(c, p == tab ? SW_SHOW : SW_HIDE);
}

void refresh_engines() {
    int old = 0;
    SetWindowTextW(d.engLabel, win::wide(prefs::engines_status(d.lang, old)).c_str());
    EnableWindow(d.engButton, old > 0);
}

void build() {
    // alte Bedienelemente weg (Sprachwechsel)
    for (HWND c = GetWindow(d.hwnd, GW_CHILD); c;) {
        HWND next = GetWindow(c, GW_HWNDNEXT);
        DestroyWindow(c);
        c = next;
    }
    d.page[0].clear();
    d.page[1].clear();
    d.secondary.clear();
    d.combos.clear();
    d.urls.clear();
    d.lang = settings::ui_language();

    d.tabs = add(-1, WC_TABCONTROLW, "", WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, 12, 10, kW - 24, 30, kIdTabs);
    for (int i = 0; i < 2; ++i) {
        std::wstring t = win::wide(T(d.lang, i == 0 ? "tab.info" : "tab.settings"));
        TCITEMW item{};
        item.mask = TCIF_TEXT;
        item.pszText = t.data();
        SendMessageW(d.tabs, TCM_INSERTITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
    }

    // ---- Info ----
    json::Value info;
    try {
        info = json::parse(core_info_json());
    } catch (...) {
    }
    int y = 58;
    label(0, "gFM Core", 24, y, kW - 48, d.title);
    SetWindowPos(d.page[0].back(), nullptr, 0, 0, px(kW - 48), px(32), SWP_NOMOVE | SWP_NOZORDER);
    y += 36;
    label(0, T(d.lang, "tagline"), 24, y, kW - 48, nullptr, true);
    y += 34;
    for (const auto& [k, v] : prefs::info_rows(d.lang, info)) {
        label(0, k, 24, y, 140, nullptr, true);
        label(0, v, 174, y, kW - 198);
        y += 26;
    }
    y += 16;
    const auto links = prefs::links(d.lang);
    const int bw = (kW - 48 - 8) / 2;  // zwei Reihen zu zwei Knöpfen (lange Übersetzungen)
    for (size_t i = 0; i < links.size(); ++i) {
        const int col = static_cast<int>(i % 2), row = static_cast<int>(i / 2);
        button(0, T(d.lang, links[i].first), 24 + col * (bw + 8), y + row * 36, bw, kIdLink0 + static_cast<int>(i));
        d.urls.push_back(links[i].second);
    }
    y += 2 * 36 + 14;
    button(0, T(d.lang, "copy"), 24, y, 180, kIdCopy);
    d.copied = label(0, "", 214, y + 1, kW - 238, nullptr, true);

    // ---- Einstellungen ----
    const settings::Values s = settings::get();
    const int lx = 24, lw = 180, cx = 214;
    y = 62;
    label(1, T(d.lang, "set.language"), lx, y, lw);
    {
        const std::string autoLang = settings::resolve_language("auto", settings::filemaker_language(), settings::os_language());
        std::vector<std::pair<std::string, std::string>> items = {
            {prefs::fill_in(T(d.lang, "set.language.auto"), i18n::language_name(autoLang)), "auto"}};
        for (const std::string& code : settings::languages()) items.emplace_back(i18n::language_name(code), code);
        combo(1, cx, y, 260, kIdLang, "language", items, s.language);
    }
    y += 40;
    label(1, T(d.lang, "set.log"), lx, y, kW - 48, d.bold);
    y += 28;
    label(1, T(d.lang, "set.log.level"), lx, y, lw);
    {
        std::vector<std::pair<std::string, std::string>> items;
        for (const char* l : {"off", "error", "warn", "info", "debug"}) items.emplace_back(T(d.lang, std::string("log.") + l), l);
        combo(1, cx, y, 260, kIdLevel, "logLevel", items, s.logLevel);
    }
    y += 34;
    label(1, T(d.lang, "set.log.max"), lx, y, lw);
    {
        std::vector<int> sizes = {1, 5, 10, 50, 100};
        if (std::find(sizes.begin(), sizes.end(), s.logMaxMB) == sizes.end()) sizes.push_back(s.logMaxMB);
        std::sort(sizes.begin(), sizes.end());
        std::vector<std::pair<std::string, std::string>> items;
        for (int mb : sizes) items.emplace_back(std::to_string(mb) + " MB", std::to_string(mb));
        combo(1, cx, y, 110, kIdSize, "logMaxMB", items, std::to_string(s.logMaxMB));
    }
    button(1, T(d.lang, "set.log.open"), cx + 120, y, kW - cx - 144, kIdLogOpen);
    y += 34;
    // volle Breite (lange Übersetzungen)
    HWND trace = add(1, L"BUTTON", T(d.lang, "set.trace"), WS_TABSTOP | BS_AUTOCHECKBOX, lx, y, kW - 48, 22, kIdTrace);
    SendMessageW(trace, BM_SETCHECK, settings::trace() || trace_enabled() ? BST_CHECKED : BST_UNCHECKED, 0);

    y += 38;
    label(1, T(d.lang, "set.progress"), lx, y, kW - 48, d.bold);
    y += 28;
    label(1, T(d.lang, "set.progress.delay"), lx, y, lw);
    {
        std::vector<int> delays = {0, 250, 500, 1000, 2000, 5000};
        if (std::find(delays.begin(), delays.end(), s.progressDelayMs) == delays.end()) delays.push_back(s.progressDelayMs);
        std::sort(delays.begin(), delays.end());
        std::vector<std::pair<std::string, std::string>> items;
        for (int ms : delays) items.emplace_back(prefs::seconds_label(d.lang, ms), std::to_string(ms));
        combo(1, cx, y, 160, kIdDelay, "progressDelayMs", items, std::to_string(s.progressDelayMs));
    }

    y += 40;
    label(1, T(d.lang, "info.engines"), lx, y, kW - 48, d.bold);
    y += 28;
    d.engLabel = label(1, "", lx, y, kW - 300);
    d.engButton = button(1, T(d.lang, "engines.delete"), kW - 264, y, 240, kIdEngDelete);
    refresh_engines();

    y += 40;
    label(1, T(d.lang, "set.allow"), lx, y, kW - 48, d.bold);
    y += 28;
    label(1, prefs::allow_status(d.lang), lx, y, kW - 300);
    button(1, T(d.lang, "allow.open"), kW - 264, y, 240, kIdAllowOpen);
    y += 28;
    label(1, T(d.lang, "allow.hint"), lx, y, kW - 48, d.small, true);

    y += 32;
    HWND note = add(1, L"STATIC", T(d.lang, "set.note"), SS_LEFT | SS_NOPREFIX, lx, y, kW - 48, 36, 0, d.small);
    d.secondary.push_back(note);

    // ---- unten ----
    HWND close = add(-1, L"BUTTON", T(d.lang, "close"), WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, kW - 136, kH - 44, 120, 30, IDOK);
    (void)close;
    SendMessageW(d.tabs, TCM_SETCURSEL, static_cast<WPARAM>(d.tab), 0);
    show_page(d.tab);
}

void apply_combo(HWND c) {
    auto it = d.combos.find(c);
    if (it == d.combos.end()) return;
    const LRESULT i = SendMessageW(c, CB_GETCURSEL, 0, 0);
    if (i < 0 || static_cast<size_t>(i) >= it->second.values.size()) return;
    const std::string name = it->second.setting, value = it->second.values[static_cast<size_t>(i)];
    try {
        settings::set(name, value);
        write_log("info", "Einstellung " + name + " = " + value + " (Dialog)");
    } catch (const std::exception& e) {
        MessageBoxW(d.hwnd, win::wide(e.what()).c_str(), L"gFM Core", MB_OK | MB_ICONWARNING);
    }
    if (name == "language") PostMessageW(d.hwnd, kMsgRebuild, 0, 0);
}

// Besitzer vor dem Zerstören wieder freigeben, sonst aktiviert Windows ein anderes Programm.
void close_dialog() {
    if (d.owner) {
        EnableWindow(d.owner, TRUE);
        SetActiveWindow(d.owner);
    }
    DestroyWindow(d.hwnd);
}

void open_folder(const std::string& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
    ShellExecuteW(d.hwnd, L"open", win::wide(dir).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void copy_info() {
    const std::wstring w = win::wide(prefs::copy_text());
    if (!OpenClipboard(d.hwnd)) return;
    EmptyClipboard();
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        if (void* p = GlobalLock(h)) {
            memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
    SetWindowTextW(d.copied, win::wide(T(d.lang, "copied")).c_str());
}

void delete_engines() {
    int old = 0;
    for (const auto& f : settings::engine_folders(kVersion)) old += f.current ? 0 : 1;
    if (old == 0) return;
    const std::wstring q = win::wide(prefs::fill_in(T(d.lang, "engines.confirm"), std::to_string(old), kVersion));
    if (MessageBoxW(d.hwnd, q.c_str(), L"gFM Core", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    const int n = settings::delete_old_engine_folders(kVersion);
    write_log("info", "Alte Engine-Versionen gelöscht: " + std::to_string(n) + " (Dialog)");
    refresh_engines();
}

LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND: {
            const int id = LOWORD(wp), code = HIWORD(wp);
            if (id == IDOK || id == IDCANCEL) {
                close_dialog();
                return 0;
            }
            if (code == CBN_SELCHANGE) {
                apply_combo(reinterpret_cast<HWND>(lp));
                return 0;
            }
            if (code != BN_CLICKED) break;
            if (id >= kIdLink0 && id < kIdLink0 + static_cast<int>(d.urls.size()))
                ShellExecuteW(h, L"open", win::wide(d.urls[static_cast<size_t>(id - kIdLink0)]).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            else if (id == kIdCopy) copy_info();
            else if (id == kIdLogOpen) open_folder(settings::log_dir());
            else if (id == kIdAllowOpen) open_folder(settings::config_dir());
            else if (id == kIdEngDelete) delete_engines();
            else if (id == kIdTrace) {
                const bool on = SendMessageW(reinterpret_cast<HWND>(lp), BM_GETCHECK, 0, 0) == BST_CHECKED;
                settings::set_trace(on);
                write_log("info", std::string("Diagnose ") + (on ? "an" : "aus") + " (Dialog)");
            }
            return 0;
        }
        case WM_NOTIFY: {
            const auto* n = reinterpret_cast<const NMHDR*>(lp);
            if (n && n->hwndFrom == d.tabs && n->code == TCN_SELCHANGE)
                show_page(static_cast<int>(SendMessageW(d.tabs, TCM_GETCURSEL, 0, 0)));
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetBkMode(dc, TRANSPARENT);
            const HWND c = reinterpret_cast<HWND>(lp);
            const bool grey = std::find(d.secondary.begin(), d.secondary.end(), c) != d.secondary.end();
            SetTextColor(dc, GetSysColor(grey ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case kMsgRebuild:
            build();
            return 0;
        case WM_CLOSE:
            close_dialog();
            return 0;
        case WM_DESTROY:
            d.done = true;
            return 0;
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

}  // namespace

void show_preferences() {
    if (!win::on_main_thread() || d.hwnd) return;
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    HWND owner = GetActiveWindow();
    if (!owner) owner = win::owner_window();
    d = Dialog{};
    d.owner = owner;
    d.dpi = dpi_of(owner);
    d.font = make_font(9, false);
    d.bold = make_font(9, true);
    d.title = make_font(16, true);
    d.small = make_font(8, false);

    const wchar_t* name = L"gFMCorePreferences";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = win::self_module();
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = name;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        free_fonts();
        return;
    }
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    RECT r{0, 0, px(kW), px(kH)};
    AdjustWindowRectEx(&r, style, FALSE, exStyle);
    const int ww = r.right - r.left, wh = r.bottom - r.top;
    RECT o{};
    if (owner) GetWindowRect(owner, &o);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &o, 0);
    int x = o.left + ((o.right - o.left) - ww) / 2, y = o.top + ((o.bottom - o.top) - wh) / 2;
    HMONITOR mon = MonitorFromRect(&o, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(mon, &mi)) {
        x = std::max<int>(mi.rcWork.left, std::min<int>(x, mi.rcWork.right - ww));
        y = std::max<int>(mi.rcWork.top, std::min<int>(y, mi.rcWork.bottom - wh));
    }
    d.hwnd = CreateWindowExW(exStyle, name, L"gFM Core", style, x, y, ww, wh, owner, nullptr, win::self_module(), nullptr);
    if (!d.hwnd) {
        free_fonts();
        return;
    }
    build();
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(d.hwnd, SW_SHOW);
    SetForegroundWindow(d.hwnd);

    MSG m;
    bool quit = false;
    WPARAM quitCode = 0;
    while (!d.done) {
        const BOOL got = GetMessageW(&m, nullptr, 0, 0);
        if (got == 0) {  // WM_QUIT gehört FileMaker: nach dem Schließen weiterreichen
            quit = true;
            quitCode = m.wParam;
            break;
        }
        if (got < 0) break;
        if (d.hwnd && IsDialogMessageW(d.hwnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (owner) {
        EnableWindow(owner, TRUE);
        SetActiveWindow(owner);
    }
    if (IsWindow(d.hwnd)) DestroyWindow(d.hwnd);
    d.hwnd = nullptr;
    free_fonts();
    if (quit) PostQuitMessage(static_cast<int>(quitCode));
}

}  // namespace gfm
