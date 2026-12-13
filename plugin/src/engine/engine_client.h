// gFM Core – Client für externe Engines (Mail, SQL): NDJSON über stdin/stdout (ADR-0005)
//
// Ein Engine-Prozess je Client bedient alle Aufrufe. Er startet beim ersten Aufruf aus dem
// Plugin-Bundle (macOS: Contents/Helpers/<binary>) mit --policy <Einstellungsordner>/<policyFile>;
// stürzt er ab, startet ihn der nächste Aufruf neu. Synchrone Aufrufe warten auf ihre Antwort,
// asynchrone liefern die Antwort per Script-Aufruf aus (on_idle, Core.ScheduleScript-Mechanik).
// Die Betriebsmeldungen der Engine (stderr) landen im gFM-Core-Protokoll.
#pragma once

#include "core/fmx.h"
#include "process/process.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace gfm::engine {

struct Spec {
    std::string label;       // "Mail Engine" – für Meldungen
    std::string binary;      // "gfm-mail-engine"
    std::string policyFile;  // "mail-policy.json" im Einstellungsordner
    const err::Code* engineError = nullptr;    // Engine fehlt/abgestürzt
    const err::Code* timeoutError = nullptr;   // keine Antwort in der Wartezeit
    const err::Code* internalError = nullptr;  // unbekannter Code
    std::vector<const err::Code*> codes;       // Codes, die die Engine liefern kann
};

class Client {
public:
    explicit Client(Spec spec);

    // Anfrage senden, auf die Antwort warten; liefert das ganze Antwortobjekt (ok/result/error).
    json::Value call(json::Value req, long long timeoutMs);
    // Ergebnis als JSON-Text; Fehler der Engine als gfm::Error mit ihrem Code.
    std::string result_of(const json::Value& r) const;
    std::string run(const std::string& op, json::Value req, long long timeoutMs);
    // Anfrage im Hintergrund; das Script erhält die Antwortzeile als Parameter. Liefert die Anfrage-ID.
    std::string start_async(json::Value req, const std::string& file, const std::string& script, fmx::ptrtype session);

    bool running();
    std::string status_json();  // running, pid, path, starts, pendingAsync, hello
    void on_idle();             // Antworten asynchroner Anfragen ausliefern
    void shutdown();            // Engine beenden (startet beim nächsten Aufruf neu)

private:
    struct Async {
        std::string file, script;
        fmx::ptrtype session;
    };
    std::string engine_path() const;
    void drain_stderr_locked();
    bool pump_locked(const std::string& want, json::Value* found);
    void lost_locked(const std::string& why);
    void ensure_started_locked(std::unique_lock<std::mutex>& l);
    json::Value wait_for_locked(std::unique_lock<std::mutex>& l, const std::string& id, long long timeoutMs);
    const err::Code& map_code(const std::string& c) const;
    std::string error_line(const std::string& id, const std::string& message) const;

    Spec spec_;
    std::mutex m_;
    std::shared_ptr<proc::Process> p_;
    long long nextId_ = 1;
    std::map<std::string, json::Value> stash_;  // Antworten für wartende Aufrufe
    std::set<std::string> waiting_;
    std::map<std::string, Async> async_;
    std::atomic<int> asyncCount_{0};
    std::string hello_;  // result von "hello" als JSON
    std::string path_;
    int starts_ = 0;
};

// ---- JSON-Hilfen für Anfragen -----------------------------------------------------------------
json::Value object();
json::Value string_value(const std::string& s);
json::Value number_value(long long n);
void put(json::Value& o, const std::string& k, json::Value v);
// Text als JSON-Objekt; leer → leeres Objekt (oder MissingParameter, wenn required).
json::Value parse_object(const std::string& text, const char* name, bool required);
// Schlüssel aus opts übernehmen (außer id und op).
void merge(json::Value& req, const json::Value& opts);

}  // namespace gfm::engine
