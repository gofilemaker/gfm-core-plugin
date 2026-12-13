// gFM Core – gemeinsame Hilfen für die Windows-Module (Block 10c)
//
// Nur unter _WIN32 einbinden. Header-only: UTF-8 ↔ UTF-16, ein kleiner COM-Zeiger, COM-Initialisierung je
// Aufruf, Hauptthread von FileMaker und das Fenster, dem Dialoge gehören.
#pragma once
#if !defined(_WIN32)
#error "win.h nur unter Windows"
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>

#include <cstdio>
#include <string>

#include "util/util.h"

namespace gfm::win {

inline std::wstring wide(const std::string& utf8) {
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return std::wstring(u.begin(), u.end());
}

inline std::string narrow(const wchar_t* w) {
    if (!w) return {};
    const std::wstring s(w);
    return utf::utf16_to_utf8(std::u16string(s.begin(), s.end()));
}

// COM-Zeiger ohne WRL: gibt beim Verlassen frei.
template <typename T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    Com(Com&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~Com() { reset(); }
    void reset() {
        if (p_) p_->Release();
        p_ = nullptr;
    }
    T** put() {
        reset();
        return &p_;
    }
    void** put_void() { return reinterpret_cast<void**>(put()); }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }

private:
    T* p_ = nullptr;
};

// COM für die Dauer eines Aufrufs. FileMaker hat seinen Hauptthread meist schon als STA initialisiert
// (dann S_FALSE, wird wieder ausgeglichen); RPC_E_CHANGED_MODE heißt: schon MTA – ebenfalls nutzbar.
struct ComInit {
    HRESULT hr;
    ComInit() : hr(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)) {}
    ~ComInit() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
    ComInit(const ComInit&) = delete;
    ComInit& operator=(const ComInit&) = delete;
};

// "0x80070005 Zugriff verweigert" für Fehlermeldungen
inline std::string hresult_text(HRESULT hr) {
    wchar_t* buf = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, static_cast<DWORD>(hr), 0, reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
    std::string msg = n && buf ? narrow(buf) : std::string();
    if (buf) LocalFree(buf);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r' || msg.back() == ' ')) msg.pop_back();
    char code[16];
    std::snprintf(code, sizeof code, "0x%08lX", static_cast<unsigned long>(hr));
    return msg.empty() ? std::string(code) : std::string(code) + " " + msg;
}

// Hauptthread von FileMaker: register_ui_module() merkt ihn sich beim Laden (kFMXT_Init kommt dort an).
inline DWORD& main_thread_id() {
    static DWORD id = 0;
    return id;
}
inline bool on_main_thread() { return main_thread_id() != 0 && GetCurrentThreadId() == main_thread_id(); }

// Fenster von FileMaker, dem Dialoge und das Fortschrittsfenster gehören: das sichtbare oberste Fenster zum
// aktiven Fenster des Hauptthreads (ein unsichtbares Anwendungsfenster als Besitzer zählt nicht), sonst das erste
// sichtbare Hauptfenster dieses Threads.
inline HWND owner_window() {
    HWND w = GetActiveWindow();
    if (w) {
        HWND root = GetAncestor(w, GA_ROOTOWNER);
        return root && IsWindowVisible(root) ? root : GetAncestor(w, GA_ROOT);
    }
    struct Find {
        static BOOL CALLBACK each(HWND h, LPARAM lp) {
            if (GetWindowThreadProcessId(h, nullptr) == main_thread_id() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
                *reinterpret_cast<HWND*>(lp) = h;
                return FALSE;
            }
            return TRUE;
        }
    };
    HWND found = nullptr;
    if (main_thread_id()) EnumWindows(Find::each, reinterpret_cast<LPARAM>(&found));
    return found;
}

// Modul dieser DLL (für RegisterClass); bleibt gültig, solange gFM Core geladen ist.
inline HINSTANCE self_module() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&self_module), &m);
    return m;
}

}  // namespace gfm::win
