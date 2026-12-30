// gFM Core – Testanbieter für die Workflow Engine (nur für Tests, nie ausliefern)
//
// Kleines, selbst geschriebenes Plugin mit den beiden üblichen Aufrufformen fremder Plugins. So lassen sich Anbieter-Anbindung,
// Handles, Container, Fehlerstand und Rückrufe ohne Fremdplugin und ohne Lizenz prüfen, auch auf dem Testserver.
//   WFT ( "Funktion" ; … )   ein Verteiler; Fehler beginnen mit [WFT]
//   WFT_Funktion ( … )       einzelne Funktionen; Fehlerstand danach in WFT_LastError
// Funktionen: Echo ( wert ), Open ( name ), Close ( handle ), OpenCount, Fail ( text ), Container ( text ; name ), Sleep ( ms ),
//             Call ( formel ) wertet im Kontext des Aufrufers aus (Rückruf aus einem fremden Plugin), Functions, LastError
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>

// Windows-Querbau: Typbreiten des SDK wie unter MSVC, siehe plugin/src/core/fmx.h
#if defined(_WIN32) && !defined(_MSC_VER)
#define _MSC_VER 1900
#define WFT_MSC_VER_GESETZT 1
#endif
#include "FMWrapper/FMXTypes.h"
#include "FMWrapper/FMXExtern.h"
#include "FMWrapper/FMXBinaryData.h"
#include "FMWrapper/FMXCalcEngine.h"
#include "FMWrapper/FMXData.h"
#include "FMWrapper/FMXDateTime.h"
#include "FMWrapper/FMXExtern.h"
#include "FMWrapper/FMXFixPt.h"
#include "FMWrapper/FMXText.h"
#include "FMWrapper/FMXTextStyle.h"
#if defined(WFT_MSC_VER_GESETZT)
#undef _MSC_VER
static_assert(sizeof(fmx::ptrtype) == 8 && sizeof(fmx::unusedid) == 2 && sizeof(FMX_ExternCallStruct) == 72, "FMX: Layout weicht von FileMaker ab");
#endif

FMX_ExternCallPtr gFMX_ExternCallPtr = nullptr;

namespace {
const char* const kFunctions[] = {"Echo", "Open", "Close", "OpenCount", "Fail", "Container", "Sleep", "Call", "Functions", "LastError"};
std::mutex g_mutex;
std::map<fmx::ptrtype, std::set<int>> g_open;  // offene Handles je Sitzung
std::map<fmx::ptrtype, std::string> g_error;
int g_next = 0;

fmx::QuadCharUniquePtr plugin_id() { return fmx::QuadCharUniquePtr('W', 'F', 'T', 'P'); }

std::string text(const fmx::DataVect& p, fmx::uint32 i) {
    if (i >= p.Size()) return {};
    const fmx::Text& t = p.AtAsText(i);
    std::string s(t.GetSize() * 4 + 1, '\0');
    t.GetBytes(&s[0], static_cast<fmx::uint32>(s.size()), 0, t.GetSize(), fmx::Text::kEncoding_UTF8);
    return s.c_str();
}
void put(fmx::Data& r, const std::string& s) {
    fmx::TextUniquePtr t;
    t->Assign(s.c_str(), fmx::Text::kEncoding_UTF8);
    fmx::LocaleUniquePtr l;
    r.SetAsText(*t, *l);
}
void put(fmx::Data& r, int n) {
    fmx::FixPtUniquePtr f;
    f->AssignInt(n);
    r.SetAsNumber(*f);
}

// a = Index des ersten Parameters
fmx::errcode call(const std::string& f, bool dispatcher, const fmx::ExprEnv& env, const fmx::DataVect& p, fmx::uint32 a, fmx::Data& r) {
    const fmx::ptrtype session = env.SessionID();
    const auto fail = [&](const std::string& why) {
        if (dispatcher) return put(r, "[WFT] " + why);
        const std::lock_guard<std::mutex> l(g_mutex);
        g_error[session] = why;
        put(r, "");
    };
    if (f == "LastError") {
        const std::lock_guard<std::mutex> l(g_mutex);
        put(r, g_error[session]);
        g_error.erase(session);
        return 0;
    }
    if (f == "Functions") {
        std::string s;
        for (const char* k : kFunctions) s += (s.empty() ? "" : "\r") + std::string(k);
        put(r, s);
        return 0;
    }
    if (f == "Echo") {
        if (p.Size() <= a) return fail("Parameter fehlt"), 0;
        const fmx::Data& d = p.At(a);
        switch (d.GetNativeType()) {  // Typ erhalten
            case fmx::Data::kDTBinary: r.SetBinaryData(d.GetBinaryData(), true); break;
            case fmx::Data::kDTNumber: r.SetAsNumber(d.GetAsNumber()); break;
            case fmx::Data::kDTDate: r.SetAsDate(d.GetAsDate()); break;
            case fmx::Data::kDTTime: r.SetAsTime(d.GetAsTime()); break;
            case fmx::Data::kDTTimeStamp: r.SetAsTimeStamp(d.GetAsTimeStamp()); break;
            default: r.SetAsText(d.GetAsText(), d.GetLocale());
        }
        return 0;
    }
    if (f == "Open") {
        const std::lock_guard<std::mutex> l(g_mutex);
        g_open[session].insert(++g_next);
        put(r, g_next);
        return 0;
    }
    if (f == "Close") {
        bool ok;
        {
            const std::lock_guard<std::mutex> l(g_mutex);
            ok = g_open[session].erase(std::atoi(text(p, a).c_str())) > 0;
        }
        if (ok) put(r, "OK");
        else fail("Handle unbekannt: " + text(p, a));
        return 0;
    }
    if (f == "OpenCount") {
        const std::lock_guard<std::mutex> l(g_mutex);
        put(r, static_cast<int>(g_open[session].size()));
        return 0;
    }
    if (f == "Fail") return fail(text(p, a)), 0;
    if (f == "Container") {
        const std::string s = text(p, a), name = text(p, a + 1);
        fmx::TextUniquePtr n;
        n->Assign(name.empty() ? "test.txt" : name.c_str(), fmx::Text::kEncoding_UTF8);
        fmx::BinaryDataUniquePtr b(*n, static_cast<fmx::uint32>(s.size()), const_cast<char*>(s.data()));
        r.SetBinaryData(*b, true);
        return 0;
    }
    if (f == "Sleep") {
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(5000, std::atoi(text(p, a).c_str()))));
        put(r, "OK");
        return 0;
    }
    if (f == "Call") return env.Evaluate(p.AtAsText(a), r);
    fail("Funktion unbekannt: " + f);
    return 0;
}

FMX_PROC(fmx::errcode) Dispatch(short id, const fmx::ExprEnv& env, const fmx::DataVect& p, fmx::Data& r) {
    if (id == 100) return call(text(p, 0), true, env, p, 1, r);
    return call(kFunctions[id - 101], false, env, p, 0, r);
}

void add(short id, const std::string& name, short lo, short hi) {
    fmx::TextUniquePtr n, pr, d;
    n->Assign(name.c_str());
    pr->Assign((name + " ( … )").c_str(), fmx::Text::kEncoding_UTF8);
    d->Assign("Testanbieter der Workflow Engine");
    fmx::ExprEnv::RegisterExternalFunctionEx(*plugin_id(), id, *n, *pr, *d, lo, hi,
                                             fmx::ExprEnv::kDisplayInAllDialogs | fmx::ExprEnv::kMacCompatible | fmx::ExprEnv::kWinCompatible | fmx::ExprEnv::kServerCompatible, Dispatch);
}

void string_for(FMX_ExternCallPtr pb) {
    const char* s = "";
    switch (pb->parm1) {
        case kFMXT_NameStr: s = "gFM Workflow Testanbieter"; break;
        case kFMXT_AppConfigStr: s = "Nur für Tests der Workflow Engine von gFM Core"; break;
        case kFMXT_OptionsStr: s = "WFTP1nnYnnn"; break;
        default: break;
    }
    fmx::TextUniquePtr t;
    t->Assign(s, fmx::Text::kEncoding_UTF8);
    const fmx::uint32 n = std::min<fmx::uint32>(t->GetSize(), static_cast<fmx::uint32>(pb->parm3) - 1);
    auto* out = reinterpret_cast<FMX_Unichar*>(pb->result);
    t->GetUnicode(out, 0, n);
    out[n] = 0;
}
}  // namespace

void FMX_ENTRYPT FMExternCallProc(FMX_ExternCallPtr pb) {
    gFMX_ExternCallPtr = pb;
    switch (pb->whichCall) {
        case kFMXT_Init: {
            if (pb->extnVersion < k190ExtnVersion) {
                pb->result = static_cast<FMX_PtrType>(kBadExtnVersion);
                break;
            }
            add(100, "WFT", 1, -1);
            for (short i = 0; i < static_cast<short>(sizeof kFunctions / sizeof *kFunctions); ++i) add(static_cast<short>(101 + i), std::string("WFT_") + kFunctions[i], 0, 3);
            pb->result = kCurrentExtnVersion;
            break;
        }
        case kFMXT_Shutdown:
            for (short id = 100; id < 100 + 1 + static_cast<short>(sizeof kFunctions / sizeof *kFunctions); ++id) fmx::ExprEnv::UnRegisterExternalFunction(*plugin_id(), id);
            break;
        case kFMXT_GetString: string_for(pb); break;
        default: break;
    }
}
