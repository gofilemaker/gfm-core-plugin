// gFM Core – Einstiegspunkt des FileMaker-Plugins und Dispatcher GFM("Modul.Funktion"; …)
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/fmx.h"
#include "core/settings.h"
#include "core/typeahead.h"
#if defined(_WIN32)
#include "util/win.h"
#endif

FMX_ExternCallPtr gFMX_ExternCallPtr = nullptr;

namespace {

constexpr short kFunctionIdGFM = 100;
// Optionen: ID "GFMC", '1', Einstellungsdialog ('Y', seit 0.15.0: „Konfigurieren …“ in den FileMaker-
// Einstellungen), 'n', Init/Shutdown ('Y'), Idle ('Y' – Script-Rückrufe von Process.OnData/Core.ScheduleScript),
// Sitzungs-/Dateiende ('Y'), 'n'.
constexpr const char* kOptions = "GFMC1YnYYYn";
constexpr const char* kName = "gFM Core";

fmx::QuadCharUniquePtr plugin_id() { return fmx::QuadCharUniquePtr('G', 'F', 'M', 'C'); }

// Ablaufverfolgung für Abstürze beim Laden: mit der Umgebungsvariable GFM_CORE_TRACE=1 (FileMaker aus einer
// Konsole mit gesetzter Variable starten) oder seit 0.15.0 über „Diagnose aufzeichnen“ im Einstellungsdialog
// bzw. Core.SetSetting ( "trace" ; 1 ) bis zum Neustart. Schreibt jeden Aufruf von FileMaker ins Protokoll,
// Idle nur die ersten 40 Male. Eingeführt in Block 11, Etappe 7 (Absturz von FileMaker Pro 21 beim Kaltstart).
bool trace_on() {
    static const bool env = [] {
        const char* v = std::getenv("GFM_CORE_TRACE");
        return v && v[0] == '1';
    }();
    return env || gfm::settings::trace();
}

std::string thread_tag() {
    return std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()) % 100000);
}

void trace(const std::string& text) {
    if (!trace_on()) return;
#if defined(_WIN32)
    // HeapValidate prüft den ganzen Prozess-Heap (UCRT und FileMaker teilen ihn): zeigt, nach welchem Aufruf
    // er zuerst beschädigt ist.
    const bool heapOk = HeapValidate(GetProcessHeap(), 0, nullptr) != 0;
    gfm::write_log("trace", text + " [t" + thread_tag() + (heapOk ? ", Heap ok]" : ", HEAP BESCHAEDIGT]"));
#else
    gfm::write_log("trace", text + " [t" + thread_tag() + "]");
#endif
}

}  // namespace

std::string gfm::invoke_function(const fmx::ExprEnv& env, const std::string& name, const fmx::DataVect& parms, fmx::uint32 offset,
                                 fmx::Data& result) {
    const FunctionInfo* f = find_function(name);
    if (!f) {
        // Auf diesem Betriebssystem nicht angemeldet, aber auf einem anderen vorhanden (Linux: Dialoge, Drucker …)
        if (const typeahead::Elsewhere* o = typeahead::elsewhere(name))
            throw Error(err::NotSupportedOnPlatform, std::string(o->name) + " gibt es auf dieser Plattform nicht",
                        json::object({{"platforms", json::quote(o->platforms)}}));
        throw Error(err::UnknownFunction, "Unbekannte Funktion: " + name,
                    json::object({{"hint", json::quote("GFM ( \"Core.Functions\" ) listet alle Funktionen")}}));
    }
    const Args args(parms, offset);
    const int n = static_cast<int>(args.size());
    const std::string signature = json::object({{"signature", json::quote(f->signature)}});
    if (n < f->minArgs) throw Error(err::MissingParameter, "Zu wenige Parameter für " + f->name, signature);
    if (f->maxArgs >= 0 && n > f->maxArgs) throw Error(err::TooManyParameters, "Zu viele Parameter für " + f->name, signature);
    if (("," + f->platforms + ",").find(std::string(",") + platform_id() + ",") == std::string::npos)
        throw Error(err::NotSupportedOnPlatform, f->name + " gibt es auf dieser Plattform nicht", json::object({{"platforms", json::quote(f->platforms)}}));
    if (!f->server && !has_user_interface()) throw Error(err::NotSupportedOnServer, f->name + " braucht FileMaker Pro mit Benutzeroberfläche");
    // Core.LastError darf den gespeicherten Fehler nicht vor dem Lesen löschen.
    if (utf::to_lower_ascii(f->name) != "core.lasterror") clear_session(env.SessionID());
    Context ctx{env, args, result, f->name};
    f->handler(ctx);
    return f->name;
}

namespace {

// Ein Aufruf: GFM ( "Modul.Funktion" ; … ) mit fixedName = nullptr (Name im ersten Parameter), sonst ein
// Einzelfunktion GFM_Modul_Funktion mit festem Namen und allen Parametern als Argumente.
fmx::errcode run(const fmx::ExprEnv& env, const fmx::DataVect& parms, fmx::Data& result, const std::string* fixedName) {
    std::string name;
    fmx::ptrtype session = 0;
    try {
        session = env.SessionID();
        if (fixedName) {
            name = *fixedName;
        } else {
            if (parms.Size() < 1)
                throw gfm::Error(gfm::err::MissingParameter, "Funktionsname fehlt");
            name = gfm::to_utf8(parms.AtAsText(0));
        }
        if (!fixedName && name == "~wf") {  // Wert eines laufenden Workflows; ohne Protokoll, ohne den letzten Fehler zu löschen
            gfm::workflow_value(parms, result);
            return 0;
        }
        if (!fixedName && name == "~env") {  // SQL-Anweisung, die nur innerhalb einer Formel gelingt (file_sql); ebenso ohne Protokoll
            gfm::nested_env_call(env, parms);
            return 0;
        }
        trace("GFM " + name);
        if (!fixedName && !gfm::find_function(name)) {  // eigene Komfortfunktion? Eingebaute Namen gehen immer vor
            gfm::clear_session(session);
            const gfm::Args args(parms, 1);
            gfm::Context ctx{env, args, result, name};
            if (gfm::workflow_direct(ctx, name)) return 0;
        }
        name = gfm::invoke_function(env, name, parms, fixedName ? 0 : 1, result);
    } catch (const gfm::Error& e) {
        const std::string j = gfm::error_json(e, name);
        gfm::set_last_error(session, j);
        gfm::set_text(result, j);
    } catch (const std::bad_alloc&) {
        const std::string j = gfm::error_json(gfm::Error(gfm::err::OutOfMemory, "Nicht genug Speicher"), name);
        gfm::set_last_error(session, j);
        try { gfm::set_text(result, j); } catch (...) {}
    } catch (const std::exception& e) {
        const std::string j = gfm::error_json(gfm::Error(gfm::err::Internal, e.what()), name);
        gfm::set_last_error(session, j);
        try { gfm::set_text(result, j); } catch (...) {}
    } catch (...) {
        const std::string j = gfm::error_json(gfm::Error(gfm::err::Internal, "Unbekannter Fehler"), name);
        gfm::set_last_error(session, j);
        try { gfm::set_text(result, j); } catch (...) {}
    }
    // Fehler werden im Ergebnis gemeldet; FileMaker bekommt immer 0, damit Formeln nicht "?" liefern.
    return 0;
}

FMX_PROC(fmx::errcode) Dispatch(short /*functionId*/, const fmx::ExprEnv& env, const fmx::DataVect& parms,
                      fmx::Data& result) {
    return run(env, parms, result, nullptr);
}

// Einzelfunktionen für die Vorschlagsliste (seit 0.15.1, siehe core/typeahead.h): jede Funktion zusätzlich als
// GFM_Modul_Funktion mit fester Nummer aus core/function_numbers.inc. Die Beschreibung beginnt mit den
// Suchwörtern („Wörter|Text“, SDK ab FileMaker 15), damit FileMaker sie beim Tippen findet.
std::vector<std::pair<short, std::string>>& alias_table() {  // Nummer → "Modul.Funktion", nach Nummer sortiert
    static std::vector<std::pair<short, std::string>> v;
    return v;
}

FMX_PROC(fmx::errcode) DispatchAlias(short functionId, const fmx::ExprEnv& env, const fmx::DataVect& parms,
                           fmx::Data& result) {
    const auto& v = alias_table();
    const auto it = std::lower_bound(v.begin(), v.end(), functionId,
                                     [](const std::pair<short, std::string>& x, short id) { return x.first < id; });
    if (it == v.end() || it->first != functionId) return 0;
    return run(env, parms, result, &it->second);
}

void register_aliases() {
    auto& table = alias_table();
    table.clear();
    int ok = 0;
    std::string without, failed;
    for (const gfm::FunctionInfo* f : gfm::all_functions()) {
        const short id = gfm::typeahead::number_of(f->name);
        if (id == 0) {  // tools/funktionsnummern.py pruefen verhindert das im Build
            without += (without.empty() ? "" : ", ") + f->name;
            continue;
        }
        fmx::uint32 flags = fmx::ExprEnv::kDisplayInAllDialogs;
        const std::string pl = "," + f->platforms + ",";
        if (pl.find(",mac,") != std::string::npos) flags |= fmx::ExprEnv::kMacCompatible;
        if (pl.find(",win,") != std::string::npos) flags |= fmx::ExprEnv::kWinCompatible;
        if (f->server) flags |= fmx::ExprEnv::kServerCompatible;
        fmx::TextUniquePtr n, pr, d;
        gfm::assign_utf8(*n, gfm::typeahead::alias_name(f->name));
        gfm::assign_utf8(*pr, gfm::typeahead::prototype(f->name, f->signature));
        gfm::assign_utf8(*d, gfm::typeahead::words(f->name) + "|" + f->description);
        const fmx::errcode e = fmx::ExprEnv::RegisterExternalFunctionEx(
            *plugin_id(), id, *n, *pr, *d, static_cast<short>(f->minArgs), static_cast<short>(f->maxArgs), flags,
            DispatchAlias);
        if (e == 0) {
            ++ok;
            table.emplace_back(id, f->name);
        } else {
            failed += (failed.empty() ? "" : ", ") + f->name + " (" + std::to_string(int(e)) + ")";
        }
    }
#if defined(__linux__)
    // Funktionen ohne Linux: Eine Formel mit GFM_Dialog_OpenFile soll auf dem Server NOT_SUPPORTED_ON_PLATFORM liefern
    // statt „?“. Nur hier, denn unter Windows stünden sie sonst in der Vorschlagsliste.
    for (std::size_t i = 0; i < gfm::typeahead::elsewhere_count(); ++i) {
        const std::string name = gfm::typeahead::elsewhere_table()[i].name;
        const short id = gfm::typeahead::number_of(name);
        if (id == 0 || gfm::find_function(name)) continue;
        fmx::TextUniquePtr n, pr, d;
        gfm::assign_utf8(*n, gfm::typeahead::alias_name(name));
        gfm::assign_utf8(*pr, gfm::typeahead::alias_name(name));
        gfm::assign_utf8(*d, name);
        const fmx::errcode e = fmx::ExprEnv::RegisterExternalFunctionEx(*plugin_id(), id, *n, *pr, *d, 0, -1,
                                                                         fmx::ExprEnv::kServerCompatible, DispatchAlias);
        if (e == 0)
            table.emplace_back(id, name);
        else
            failed += (failed.empty() ? "" : ", ") + name + " (" + std::to_string(int(e)) + ")";
    }
#endif
    std::sort(table.begin(), table.end());
    gfm::write_log(failed.empty() && without.empty() ? "info" : "warn",
                   "Einzelfunktionen: " + std::to_string(ok) + " angemeldet" +
                       (without.empty() ? "" : "; ohne Funktionsnummer: " + without) +
                       (failed.empty() ? "" : "; abgelehnt: " + failed));
}

void unregister_aliases() {
    for (const auto& a : alias_table()) fmx::ExprEnv::UnRegisterExternalFunction(*plugin_id(), a.first);
    alias_table().clear();
}

void do_init(FMX_ExternCallPtr pb) {
    pb->result = static_cast<FMX_PtrType>(kDoNotEnable);
    if (pb->extnVersion < k190ExtnVersion) {
        pb->result = static_cast<FMX_PtrType>(kBadExtnVersion);
        gfm::write_log("error", "Init: Plugin-API " + std::to_string(int(pb->extnVersion)) + " zu alt (mindestens FileMaker 19)");
        return;
    }
    gfm::Runtime& rt = gfm::runtime();
    rt.extnVersion = pb->extnVersion;
    rt.application = pb->parm1;
    if (pb->parm2) {
        const auto* s = reinterpret_cast<const FMX_Unichar*>(pb->parm2);
        std::u16string v;
        for (size_t i = 0; s[i] != 0 && i < 256; ++i) v += static_cast<char16_t>(s[i]);
        rt.appVersion = gfm::utf::utf16_to_utf8(v);
    }
    try {
        gfm::register_core_module();
        trace("Init: core");
        gfm::register_sql_module();
        trace("Init: sql");
        gfm::register_file_module();
        trace("Init: file");
        gfm::register_xml_module();
        trace("Init: xml");
        gfm::register_system_module();
        trace("Init: system");
        gfm::register_ui_module();
        trace("Init: ui");
        gfm::register_image_module();
        trace("Init: image");
        gfm::register_printer_module();
        trace("Init: printer");
        gfm::register_pdf_module();
        trace("Init: pdf");
        gfm::register_payment_module();
        trace("Init: payment");
        gfm::register_text_module();
        trace("Init: text");
        gfm::register_einvoice_module();
        trace("Init: einvoice");
        gfm::register_swissqr_module();
        trace("Init: swissqr");
        gfm::register_process_module();
        trace("Init: process");
        gfm::register_mail_module();
        trace("Init: mail");
        gfm::register_mysql_module();
        trace("Init: mysql");
        gfm::register_ai_module();
        trace("Init: ai");
        gfm::register_workflow_module();
        trace("Init: workflow");
#if !defined(GFM_NO_LICENSE)  // Build ohne Lizenzserver: GFM_OHNE_LIZENZ=1 (tools/build-mac.sh, build-cross.sh)
        gfm::register_license_module();
        trace("Init: license");
#endif
#if defined(__APPLE__)
        gfm::register_pim_module();
        trace("Init: pim");
#endif
#if defined(__APPLE__) || defined(_WIN32)
        gfm::register_scan_module();
        trace("Init: scan");
#endif

        fmx::TextUniquePtr name, prototype, description;
        name->Assign("GFM", fmx::Text::kEncoding_UTF8);
        prototype->Assign("GFM ( funktion { ; parameter1 ; ... } )", fmx::Text::kEncoding_UTF8);
        gfm::assign_utf8(*description, "GFM|gFM Core: ruft eine Modulfunktion auf, z. B. GFM ( \"Core.Version\" )");
        const fmx::uint32 flags = fmx::ExprEnv::kDisplayInAllDialogs | fmx::ExprEnv::kMacCompatible |
                                  fmx::ExprEnv::kWinCompatible | fmx::ExprEnv::kServerCompatible;
        const fmx::errcode e = fmx::ExprEnv::RegisterExternalFunctionEx(
            *plugin_id(), kFunctionIdGFM, *name, *prototype, *description, 1, -1, flags, Dispatch);
        if (e == 0) pb->result = static_cast<FMX_PtrType>(kCurrentExtnVersion);
        if (e == 0) register_aliases();
        if (e == 0) gfm::ui_startup();  // Absturzschutz nach dem Austausch einer älteren Version (macOS)
        gfm::write_log(e == 0 ? "info" : "error",
                       std::string("Init ") + gfm::kVersion + ": host=" + std::to_string(int(pb->parm1)) +
                           " app=\"" + rt.appVersion + "\" extn=" + std::to_string(int(pb->extnVersion)) +
                           " RegisterExternalFunctionEx=" + std::to_string(int(e)));
    } catch (const std::exception& ex) {
        pb->result = static_cast<FMX_PtrType>(kDoNotEnable);
        gfm::write_log("error", std::string("Init fehlgeschlagen: ") + ex.what());
    } catch (...) {
        pb->result = static_cast<FMX_PtrType>(kDoNotEnable);
        gfm::write_log("error", "Init fehlgeschlagen: unbekannte Ausnahme");
    }
}

void do_shutdown() {
    try {
        gfm::mail_shutdown();
    } catch (...) {
    }
    try {
        gfm::mysql_shutdown();
    } catch (...) {
    }
    try {
        gfm::workflow_shutdown();
    } catch (...) {
    }
    try {
        gfm::ai_shutdown();
    } catch (...) {
    }
#if !defined(GFM_NO_LICENSE)
    try {
        gfm::license_shutdown();
    } catch (...) {
    }
#endif
#if defined(__APPLE__) || defined(_WIN32)
    try {
        gfm::scan_shutdown();
    } catch (...) {
    }
#endif
    try {
        gfm::ui_shutdown();
    } catch (...) {
    }
    try {
        gfm::process_release_session(0);
    } catch (...) {
    }
    try {
        fmx::ExprEnv::UnRegisterExternalFunction(*plugin_id(), kFunctionIdGFM);
    } catch (...) {
    }
    try {
        unregister_aliases();
    } catch (...) {
    }
}

void do_get_string(FMX_ExternCallPtr pb) {
    std::string s;
    try {
        // parm2: Sprache der FileMaker-Oberfläche als Windows-LANGID (auch unter macOS)
        const unsigned langid = static_cast<unsigned>(pb->parm2 & 0xFFFF);
        gfm::settings::set_filemaker_langid(langid);
        static std::atomic<bool> langLogged{false};
        if (!langLogged.exchange(true))
            gfm::write_log("debug", "FileMaker-Sprache: LANGID " + std::to_string(langid) + " -> " +
                                        gfm::settings::filemaker_language() + ", Plugin-Fenster: " + gfm::settings::ui_language());
        switch (pb->parm1) {
            case kFMXT_NameStr: s = kName; break;
            case kFMXT_AppConfigStr: s = gfm::i18n::text("appconfig"); break;
            case kFMXT_OptionsStr: s = kOptions; break;
            case kFMXT_HelpURLStr: s = gfm::i18n::site_url(gfm::settings::ui_language(), "dokumentation/funktionsreferenz/"); break;
            default: break;
        }
    } catch (...) {
        if (pb->parm1 == kFMXT_NameStr) s = kName;
        else if (pb->parm1 == kFMXT_OptionsStr) s = kOptions;
    }
    try {
        fmx::TextUniquePtr t;
        gfm::assign_utf8(*t, s);
        auto* out = reinterpret_cast<FMX_Unichar*>(pb->result);
        const fmx::uint32 max = static_cast<fmx::uint32>(pb->parm3);
        if (!out || max == 0) return;
        const fmx::uint32 n = std::min<fmx::uint32>(t->GetSize(), max - 1);
        if (n) t->GetUnicode(reinterpret_cast<fmx::uint16*>(out), 0, n);
        out[n] = 0;
    } catch (...) {
    }
}

}  // namespace

bool gfm::trace_enabled() noexcept { return trace_on(); }

// FMX_ENTRYPT ist bei GCC/Clang leer; mit -fvisibility=hidden (Linux, Windows) wäre der Einstieg sonst
// unsichtbar. Windows exportiert zusätzlich über die .def-Datei aus tools/build-cross.sh.
#if defined(__GNUC__)
__attribute__((visibility("default")))
#endif
void FMX_ENTRYPT FMExternCallProc(FMX_ExternCallPtr pb) {
    gFMX_ExternCallPtr = pb;
    static std::atomic<int> idleTraced{0};
    const bool traced = trace_on() && (pb->whichCall != kFMXT_Idle || idleTraced.fetch_add(1) < 40);
    if (traced)
        trace("Aufruf " + std::to_string(int(pb->whichCall)) + " p1=" + std::to_string(int(pb->parm1)) +
              " p2=" + std::to_string(static_cast<unsigned long long>(pb->parm2)) +
              " p3=" + std::to_string(static_cast<unsigned long long>(pb->parm3)) + " unsafe=" + std::to_string(int(pb->unsafeCalls)));
    switch (pb->whichCall) {
        case kFMXT_Init: do_init(pb); break;
        case kFMXT_Shutdown: do_shutdown(); break;
        case kFMXT_GetString: do_get_string(pb); break;
        case kFMXT_DoAppPreferences:
            try {
                gfm::show_preferences();
            } catch (const std::exception& e) {
                gfm::write_log("error", std::string("Einstellungsdialog: ") + e.what());
            } catch (...) {
                gfm::write_log("error", "Einstellungsdialog: unbekannte Ausnahme");
            }
            break;
        case kFMXT_Idle:
            if (!pb->unsafeCalls) {
                try {
                    gfm::mail_on_idle();
                    gfm::mysql_on_idle();
                    gfm::ai_on_idle();
                    gfm::process_on_idle(pb->parm1);
                    gfm::sql_on_idle(pb->parm1);
                } catch (...) {
                }
            }
            break;
        case kFMXT_SessionShutdown:
            gfm::clear_session(static_cast<fmx::ptrtype>(pb->parm2));
            try {
                gfm::sql_release_session(static_cast<fmx::ptrtype>(pb->parm2));
                gfm::process_release_session(static_cast<fmx::ptrtype>(pb->parm2));
            } catch (...) {
            }
            try {
                gfm::workflow_release_session(static_cast<fmx::ptrtype>(pb->parm2));
            } catch (...) {
            }
            try {
                gfm::ai_release_session(static_cast<fmx::ptrtype>(pb->parm2));
            } catch (...) {
            }
#if !defined(GFM_NO_LICENSE)
            try {
                gfm::license_release_session(static_cast<fmx::ptrtype>(pb->parm2));
            } catch (...) {
            }
#endif
            break;
        default: break;
    }
    if (traced) trace("Ende " + std::to_string(int(pb->whichCall)));
}

#if defined(__linux__)
// Destruktoren statischer Objekte verwaltet das Plugin unter Linux selbst (seit 0.20.2).
// Üblich ist: Jedes statische Objekt meldet seinen Destruktor bei der C-Laufzeit an, und der Startcode des Compilers
// (crtbeginS.o) ruft sie beim Entladen auf. Diesen Startcode bindet zig bei Bibliotheken nicht ein. Die Destruktoren
// blieben deshalb angemeldet, obwohl der Code schon entladen war, und die Script-Engine von FileMaker Server stürzte
// beim Beenden ab. Nur __cxa_finalize nachzuholen genügt nicht: Das ruft auch die Altlasten einer vorher im selben
// Prozess entladenen Version bis 0.20.1 auf, wenn sie an derselben Adresse lag (Absturz beim Plugin-Austausch im
// laufenden Server, 31.12.2026). Mit der eigenen Liste erfährt die C-Laufzeit von diesen Destruktoren nichts.
// tools/build-cross.sh prüft, dass die fertige Datei __cxa_atexit nicht importiert.
namespace {
struct AtUnload {
    void (*fn)(void*);
    void* arg;
    AtUnload* next;
};
std::atomic<AtUnload*> g_atUnload{nullptr};  // ohne Konstruktor, steht also schon vor dem ersten statischen Objekt bereit
}  // namespace

extern "C" __attribute__((visibility("hidden"))) int __cxa_atexit(void (*fn)(void*), void* arg, void* /*dso*/) {
    auto* n = static_cast<AtUnload*>(std::malloc(sizeof(AtUnload)));
    if (!n) return -1;
    n->fn = fn, n->arg = arg, n->next = g_atUnload.load();
    while (!g_atUnload.compare_exchange_weak(n->next, n)) {
    }
    return 0;
}

__attribute__((destructor)) static void gfm_run_static_destructors() {
    // zuletzt Angemeldetes zuerst; ein Destruktor darf dabei weitere anmelden
    while (AtUnload* n = g_atUnload.load()) {
        g_atUnload.store(n->next);
        const AtUnload job = *n;
        std::free(n);
        job.fn(job.arg);
    }
}
#endif
