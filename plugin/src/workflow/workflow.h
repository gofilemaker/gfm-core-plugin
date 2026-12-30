// gFM Core – Workflow Engine: benutzerdefinierte Komfortfunktionen (seit 0.20.0, ADR-0018)
//
// Ohne FileMaker-SDK, ohne KI und ohne Bezug zu gFM-Business: Definition, Prüfung, Builder, Ablage und Laufzeit
// arbeiten nur mit JSON und der Schnittstelle Host. Das Modul modules/workflow bindet sie an FileMaker.
//
// Eine Definition ist und bleibt JSON (Format gfm-workflow, docs/WORKFLOW-FORMAT.md). Von Hand geschriebene, mit dem Builder
// gebaute und von Werkzeugen erzeugte Workflows sind deshalb dieselbe Datenstruktur und laufen durch dieselbe Prüfung.
//
// Aufteilung: catalog.cpp (Anbieter, Funktionen, Wirkungen) · values.cpp (typisierte Werte) · validate.cpp (Prüfung,
// Wirkungen, Abhängigkeiten, Vorschau) · runtime.cpp (Ausführung) · builder.cpp (Entwürfe) · registry.cpp (Ablage, Freigabe) ·
// tool_schema.cpp (Werkzeugbeschreibung für Tool Calling und MCP).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "util/util.h"

namespace gfm::wf {

using json::Value;

inline constexpr const char* kFormat = "gfm-workflow";
inline constexpr const char* kLibraryFormat = "gfm-workflow-library";
inline constexpr const char* kSchemaVersion = "1.0";
inline constexpr const char* kSchemaUrl = "https://gofilemaker.de/schemas/gfm-workflow-1.0.json";

// ---- JSON-Helfer ----------------------------------------------------------------------------------------------------
Value str(const std::string& s);
Value num(long long n);
Value boolean(bool b);
Value object();
Value array();
Value* member(Value& o, const std::string& key);
void put(Value& o, const std::string& key, Value v);  // ersetzt oder hängt an
bool erase(Value& o, const std::string& key);
std::string text_of(const Value* o, const std::string& key);  // Text oder Zahl als Text, sonst ""
bool flag_of(const Value* o, const std::string& key, bool fallback = false);

// ---- Wirkungen ------------------------------------------------------------------------------------------------------
enum Effect : unsigned {
    kRead = 1,         // liest Daten, Dateien oder Systemangaben
    kWrite = 2,        // legt an oder ändert
    kNetwork = 4,      // spricht mit anderen Rechnern oder Diensten
    kExecute = 8,      // startet Programme oder Scripts
    kDestructive = 16, // löscht oder überschreibt
    kUndeclared = 32,  // Fremdfunktion, deren Wirkung die Definition nicht nennt
};
inline constexpr unsigned kAllEffects = 63;
unsigned effect_from_name(const std::string& name);  // 0 = unbekannt (auch für "none")
std::vector<std::string> effect_names(unsigned effects);
Value effects_value(unsigned effects);
// Liest ["read","write"]; "none" ist erlaubt. Wirft InvalidParameter bei unbekannten Namen.
unsigned effects_from(const Value& list, const std::string& what);

// ---- Anbieter -------------------------------------------------------------------------------------------------------
struct Provider {
    enum class Style { Native, Core, Workflow, Dispatcher, Direct };
    std::string id;       // in der Definition: "mbs"
    std::string plugin;   // Name oder Vier-Zeichen-Kennung laut Get ( InstalledFMPlugins… )
    Style style = Style::Direct;
    std::string function;  // Dispatcher: "MBS"; Direct: Präfix aller Funktionen, z. B. "BE_"
    std::vector<std::string> errorPrefixes;  // Ergebnistext beginnt so → Fehler
    std::string errorCheck;                  // Funktion, die nach dem Aufruf den Fehlerstand liefert
    std::vector<std::string> errorOk;        // Werte von errorCheck, die „kein Fehler“ bedeuten
    std::string listFunction;                // liefert die Funktionsliste des Plugins, sonst leer
    bool builtin = false;
};
const std::vector<Provider>& builtin_providers();
// Eingebaute Anbieter und die aus requires.plugins[] der Definition; nullptr, wenn unbekannt.
std::vector<Provider> providers_of(const Value& definition);
const Provider* find_provider(const std::vector<Provider>& list, const std::string& id);
// Prüft den Funktionsnamen eines Fremdplugins; leer = in Ordnung, sonst Begründung.
std::string foreign_name_problem(const Provider& p, const std::string& function);
// Zerlegt die Funktionsliste eines Fremdplugins (Trenner: Komma, Semikolon oder Zeilenwechsel), sortiert und ohne Doppelte.
std::vector<std::string> split_function_list(const std::string& text);

struct NativeFunction {
    const char* name;
    const char* since;
    const char* group;
    unsigned effects;
    bool formulaOnly;  // Let, While: nur im Schritt „calculate“
};
const NativeFunction* native_function(const std::string& name);  // ohne Groß-/Kleinschreibung
const std::vector<NativeFunction>& native_functions();
bool is_get_name(const std::string& name);
const char* get_since(const std::string& name);
const std::vector<std::pair<const char*, const char*>>& get_names();
bool is_constant(const std::string& name);  // JSONString, PosixPath, True …
// Wirkung einer gFM-Core-Funktion bei dieser Zahl von Argumenten; allowed = false: in Workflows gesperrt.
struct CoreEffect {
    unsigned effects = 0;
    bool allowed = true;
    bool known = false;
};
CoreEffect core_effect(const std::string& function, size_t arguments);

int compare_versions(const std::string& a, const std::string& b);  // "14.4.0.07" gegen "14.4"
bool is_identifier(const std::string& s);                          // Parameter, Schritte
// "Custom.PDF.Archive": Namensraum und mindestens ein weiterer Teil
bool is_function_name(const std::string& s);
std::string namespace_of(const std::string& name);

// ---- Werte ----------------------------------------------------------------------------------------------------------
enum class Type { Any, Text, Number, Date, Time, Timestamp, Boolean, Json, List, Container };
const char* type_name(Type t);
bool type_from_name(const std::string& name, Type& out);

struct Native {  // Wert im Format des Hosts (FileMaker: fmx::Data)
    virtual ~Native() = default;
};
// Ein typisierter Wert. text ist die neutrale Schreibweise (Dezimalpunkt, ISO-Datum, Container: Dateiname); native behält
// den Wert des Hosts, damit Container und genaue Zahlen nie den Umweg über Text oder Base64 nehmen.
struct Datum {
    Type type = Type::Text;
    std::string text;
    std::shared_ptr<const Native> native;
    long long bytes = 0;  // Container: Größe
    bool empty() const { return type == Type::Container ? !native : text.empty(); }
    static Datum of(const std::string& t) { return {Type::Text, t, nullptr, 0}; }
};
Datum literal(const Value& v);                                    // JSON-Wert → Wert
Datum convert(Datum d, Type target, const std::string& what);     // wirft WORKFLOW_VALUE
std::string as_text(const Datum& d);  // wie convert zu Text, ohne Prüfung
class DecimalChar {                   // gilt für diesen Thread, solange das Objekt lebt
public:
    explicit DecimalChar(char c);
    ~DecimalChar();
    DecimalChar(const DecimalChar&) = delete;
    DecimalChar& operator=(const DecimalChar&) = delete;

private:
    char before_;
};
Value datum_value(const Datum& d, size_t maxText = 0);            // für Protokolle (Container nur als Angabe)
bool compare_condition(const std::string& op, const Datum& a, const Datum& b, bool ignoreCase);  // wirft bei unbekanntem op

// ---- Prüfung --------------------------------------------------------------------------------------------------------
struct Policy {  // workflow-policy.json im Einstellungsordner (nur Obergrenzen, von der Verwaltung gesetzt)
    unsigned effects = kAllEffects;
    int maxDepth = 8;
    long long maxSteps = 10000;
    long long maxDurationMs = 300000;
    std::vector<std::string> namespaces{"Custom"};
    std::vector<std::string> blockedProviders;
    std::string sharedFolder;
    bool allowFormulas = true;
};
Policy policy_from(const Value& v);  // unbekannte Angaben werden abgelehnt: ein Tippfehler soll nichts freigeben
Value policy_value(const Policy& p);

struct Resolved {  // ausführbarer Stand eines gespeicherten Workflows
    Value definition;
    std::string id, name, scope, sha256;
    unsigned grants = 0;
};
using Resolver = std::function<bool(const std::string& nameOrId, Resolved& out)>;

struct Finding {
    std::string path, code, message;
};
struct Usage {  // Funktion einer Definition (für Abhängigkeiten)
    std::string provider, function, path;
    unsigned effects = 0;
};
struct Validation {
    std::vector<Finding> problems, warnings;
    unsigned effects = 0;
    std::vector<Usage> usages;
    bool valid() const { return problems.empty(); }
    Value value() const;
};
struct CoreInfo {  // was der Host über gFM Core weiß; ohne Host (Tests) genügt der Katalog
    std::function<bool(const std::string& function, int& minArgs, int& maxArgs)> function;
    Resolver resolver;  // für verschachtelte Workflows; ohne ihn nur Warnung
};
Validation validate(const Value& definition, const Policy& policy, const CoreInfo& core);
void require_valid(const Validation& v, const std::string& name);

std::string definition_hash(const Value& definition);  // SHA-256 über sortierte Schlüssel, ohne $schema
// Fügt Format, Schemaversion und ID hinzu, wenn sie fehlen, und prüft die Schemaversion.
Value normalize(Value definition);
std::string new_id();  // UUID Version 4

// Zerlegt eine Formel in Text und Platzhalter; wirft WORKFLOW_INVALID bei verbotenen Bestandteilen.
struct Piece {
    std::string code;    // Formeltext …
    std::string ref;     // … oder Verweis
    std::string number;  // … oder Dezimalzahl: als Wert übergeben, weil das Trennzeichen von der Datei abhängt
};
struct Formula {
    std::vector<Piece> pieces;
    unsigned effects = 0;
    std::vector<std::string> functions;
};
Formula parse_formula(const std::string& text);
std::vector<Piece> parse_template(const std::string& text);

std::vector<std::string> nested_names(const Value& definition);  // unmittelbar aufgerufene Workflows
struct Reached {  // die Definition selbst (an erster Stelle) und alle freigegebenen Workflows, die sie erreicht
    std::string name;
    Resolved workflow;
    bool released = true;
};
std::vector<Reached> reach(const Value& definition, const Resolver& resolver);

Value preview(const Value& definition, const Validation& v);  // lesbarer Ablauf: { text, steps, … }

// ---- Laufzeit -------------------------------------------------------------------------------------------------------
struct PluginInfo {
    std::string name, id, version, state, description, path;
    bool enabled() const { return state == "Enabled"; }
};
class Host {
public:
    virtual ~Host() = default;
    // Wertet eine Formel aus; values[i] steht im Text an der Stelle value_ref ( i ). Wirft Error.
    virtual Datum evaluate(const std::string& expression, const std::vector<Datum>& values) = 0;
    virtual std::string value_ref(size_t index) = 0;
    virtual Datum call_core(const std::string& function, const std::vector<Datum>& args) = 0;
    virtual std::vector<PluginInfo> plugins() = 0;
    virtual bool resolve(const std::string& nameOrId, Resolved& out) = 0;
    // Zahl der Argumente einer gFM-Core-Funktion; false, wenn es sie nicht gibt
    virtual bool core_function(const std::string&, int& minArgs, int& maxArgs) { return minArgs = 0, maxArgs = -1, true; }
    virtual std::string version(const std::string&) { return {}; }  // "gfmCore" | "fileMaker"; leer = nicht prüfen
    virtual long long now_ms() = 0;  // stetige Uhr
    virtual char decimal() { return '.'; }  // Dezimalzeichen, wenn Zahlen zu Text werden
    virtual void log(const std::string& level, const std::string& text) = 0;
    CoreInfo core_info();
};
struct RunOptions {
    bool test = false;       // Schritte mit Wirkung nur melden
    unsigned testAllow = 0;  // … außer diesen
    bool values = false;     // Werte ins Protokoll (gekürzt); im Test immer
};
struct RunResult {
    Datum value;
    Value report;
    bool ok = false;
    bool fatal = false;  // Grenze, Rekursion oder Berechtigung: auch der aufrufende Workflow endet
    std::shared_ptr<Error> error;
};
using Arguments = std::vector<std::pair<std::string, Datum>>;  // Name (leer = nach Reihenfolge) und Wert
RunResult run(Host& host, const Resolved& workflow, const Arguments& arguments, const RunOptions& options, const Policy& policy);
bool running();  // läuft in diesem Thread gerade ein Workflow?
// Fehlende, abgeschaltete oder zu alte Plugins der Definition
std::vector<Value> missing_plugins(const Value& definition, const std::vector<PluginInfo>& installed);
const PluginInfo* find_plugin(const std::vector<PluginInfo>& installed, const std::string& nameOrId);
std::map<std::string, std::string> required_plugins(const Value& definition);  // Plugin → verlangte Mindestversion oder leer

// ---- Builder --------------------------------------------------------------------------------------------------------
namespace builder {
Value create(const std::string& name);
void set_info(Value& def, const Value& info);
void add_parameter(Value& def, const std::string& name, const std::string& type, const Value& options);
void remove_parameter(Value& def, const std::string& name);
// position: Zahl (1 = zuerst) oder {"after":"id"} | {"before":"id"} | {"into":"id","branch":"then|else|steps","index":n}
// | {"cleanup":true}; ohne Angabe ans Ende. Liefert die ID des Schritts.
std::string add_step(Value& def, Value step, const Value& position);
void update_step(Value& def, const std::string& id, const Value& changes);  // null entfernt eine Angabe
Value remove_step(Value& def, const std::string& id);
void move_step(Value& def, const std::string& id, const Value& position);
void add_condition(Value& def, const std::string& id, const Value& condition);  // null entfernt sie
void set_return(Value& def, const Value& expression, const std::string& type);
const Value* find_step(const Value& def, const std::string& id);
Value step_list(const Value& def);  // flache Liste für Oberflächen: id, kind, title, path, depth, summary …
}  // namespace builder

// ---- Ablage ---------------------------------------------------------------------------------------------------------
struct Record {
    std::string id, name, origin = "own";  // own | imported | ai
    long long revision = 0;
    std::string created, modified;
    Value draft;     // Null, wenn es keinen Entwurf gibt
    Value released;  // { definition, sha256, grants, at, by } oder Null
    bool has_draft() const { return draft.is(Value::Type::Object); }
    bool has_release() const { return released.is(Value::Type::Object); }
    const Value& current() const;  // Entwurf, sonst Freigabe
};
std::string record_text(const Record& r);
Record record_from(const std::string& text);  // wirft WORKFLOW_STORAGE

class Store {
public:
    virtual ~Store() = default;
    virtual std::string scope() const = 0;
    virtual std::vector<Record> list() = 0;
    // expected: Revision, die ersetzt wird (0 = neu). Wirft WORKFLOW_CONFLICT, wenn sie nicht mehr stimmt.
    virtual void save(const Record& r, long long expected) = 0;
    virtual void remove(const std::string& id, long long expected) = 0;
};
class MemoryStore : public Store {
public:
    explicit MemoryStore(std::string scope) : scope_(std::move(scope)) {}
    std::string scope() const override { return scope_; }
    std::vector<Record> list() override;
    void save(const Record& r, long long expected) override;
    void remove(const std::string& id, long long expected) override;

private:
    std::string scope_;
    std::mutex mutex_;
    std::map<std::string, Record> items_;
};
class FolderStore : public Store {  // eine Datei je Workflow, atomar geschrieben, mit Sperrdatei
public:
    FolderStore(std::string scope, std::string folder) : scope_(std::move(scope)), folder_(std::move(folder)) {}
    std::string scope() const override { return scope_; }
    std::vector<Record> list() override;
    void save(const Record& r, long long expected) override;
    void remove(const std::string& id, long long expected) override;

private:
    std::string scope_, folder_;
};

struct Found {
    Store* store = nullptr;
    Record record;
};
class Registry {
public:
    // Reihenfolge der Ablagen = Vorrang bei gleichem Namen
    Registry(std::vector<Store*> stores, Policy policy, std::string now, std::string user)
        : stores_(std::move(stores)), policy_(std::move(policy)), now_(std::move(now)), user_(std::move(user)) {}

    bool find(const std::string& nameOrId, const std::string& scope, Found& out);
    Found require(const std::string& nameOrId, const std::string& scope);
    bool resolve(const std::string& nameOrId, Resolved& out);  // nur freigegebene, unveränderte Stände

    Record add(Value definition, const std::string& scope, const std::string& origin);
    // expectedRevision 0 = ohne Prüfung; gleiche oder kleinere Version bei anderem Inhalt nur mit force
    Record update(const Found& f, Value definition, long long expectedRevision, bool force, const std::string& origin = {});
    Record release(const Found& f, unsigned grants, const std::string& confirm, const CoreInfo& core);
    Record revoke(const Found& f);
    void remove(const Found& f, long long expectedRevision);
    // onConflict: fail | skip | replace | rename. Liefert je Workflow { name, id, action, … }; nichts wird freigegeben.
    Value import(const Value& document, const std::string& scope, const std::string& onConflict, const CoreInfo& core);
    Value library(const std::vector<Record>& records, const std::string& name);
    Value list(const std::string& scope);
    Value info(const Found& f, const CoreInfo& core);
    Value used_by(const std::string& name);

private:
    Store& store(const std::string& scope);
    void check_name(const std::string& name) const;
    std::vector<Store*> stores_;
    Policy policy_;
    std::string now_, user_;
};

// ---- Werkzeugbeschreibung -------------------------------------------------------------------------------------------
struct ToolInfo {
    Value definition;  // Freigabe, sonst Entwurf
    std::string scope, origin;
    bool released = false;
    unsigned effects = 0, grants = 0;
    Value plugins = array();   // benötigte Plugins, auch die verschachtelter Workflows
    Value blockers = array();  // { code, message }: weshalb der Workflow gerade nicht ausführbar ist
};
ToolInfo tool_info(const Record& r, const std::string& scope, Host& host, const Policy& policy);
// format: mcp (Vorgabe) | openai | anthropic. Nennt nie Schritte, Formeln oder benutzte Funktionen.
Value tool_schema(const ToolInfo& info, const std::string& format);
// "Custom.PDF.Archive" → "Custom-PDF-Archive": Sprachmodelle erlauben in Werkzeugnamen keinen Punkt. Workflow.Execute und
// der direkte Aufruf nehmen auch diesen Namen an.
std::string tool_name(const std::string& name);

}  // namespace gfm::wf
