// gFM Core – Workflow Engine: Anbieter, Funktionskatalog, Wirkungen (siehe workflow.h)
#include <algorithm>
#include <cctype>
#include <cstring>

#include "workflow/workflow.h"

namespace gfm::wf {

// ---- JSON-Helfer ----------------------------------------------------------------------------------------------------
Value str(const std::string& s) {
    Value v;
    v.type = Value::Type::String;
    v.s = s;
    return v;
}
Value num(long long n) {
    Value v;
    v.type = Value::Type::Number;
    v.n = static_cast<double>(n);
    v.s = std::to_string(n);
    return v;
}
Value boolean(bool b) {
    Value v;
    v.type = Value::Type::Bool;
    v.b = b;
    return v;
}
Value object() {
    Value v;
    v.type = Value::Type::Object;
    return v;
}
Value array() {
    Value v;
    v.type = Value::Type::Array;
    return v;
}
Value* member(Value& o, const std::string& key) {
    for (auto& m : o.members)
        if (m.first == key) return &m.second;
    return nullptr;
}
void put(Value& o, const std::string& key, Value v) {
    if (!o.is(Value::Type::Object)) o = object();
    if (Value* m = member(o, key)) *m = std::move(v);
    else o.members.emplace_back(key, std::move(v));
}
bool erase(Value& o, const std::string& key) {
    for (auto it = o.members.begin(); it != o.members.end(); ++it)
        if (it->first == key) {
            o.members.erase(it);
            return true;
        }
    return false;
}
std::string text_of(const Value* o, const std::string& key) {
    const Value* v = o ? o->get(key) : nullptr;
    return v ? v->text() : std::string();
}
bool flag_of(const Value* o, const std::string& key, bool fallback) {
    const Value* v = o ? o->get(key) : nullptr;
    if (!v || v->is(Value::Type::Null)) return fallback;
    if (v->is(Value::Type::Bool)) return v->b;
    const std::string t = utf::to_lower_ascii(v->text());
    return t == "1" || t == "true";
}

// ---- Wirkungen ------------------------------------------------------------------------------------------------------
namespace {
constexpr std::pair<const char*, unsigned> kEffects[] = {{"read", kRead},       {"write", kWrite},
                                                         {"network", kNetwork}, {"execute", kExecute},
                                                         {"destructive", kDestructive}, {"undeclared", kUndeclared}};
}
unsigned effect_from_name(const std::string& name) {
    for (const auto& e : kEffects)
        if (name == e.first) return e.second;
    return 0;
}
std::vector<std::string> effect_names(unsigned effects) {
    std::vector<std::string> out;
    for (const auto& e : kEffects)
        if (effects & e.second) out.emplace_back(e.first);
    return out;
}
Value effects_value(unsigned effects) {
    Value a = array();
    for (const auto& n : effect_names(effects)) a.items.push_back(str(n));
    return a;
}
unsigned effects_from(const Value& list, const std::string& what) {
    unsigned out = 0;
    if (!list.is(Value::Type::Array)) throw Error(err::InvalidParameter, what + ": Liste erwartet, z. B. [\"read\",\"write\"]");
    for (const auto& i : list.items) {
        const unsigned e = effect_from_name(i.text());
        if (e == 0 && i.text() != "none")
            throw Error(err::InvalidParameter, what + ": unbekannte Wirkung „" + i.text() +
                                                   "“ (möglich: none, read, write, network, execute, destructive, undeclared)");
        out |= e;
    }
    return out;
}

// ---- Anbieter -------------------------------------------------------------------------------------------------------
const std::vector<Provider>& builtin_providers() {
    using S = Provider::Style;
    // Aufrufform und Fehlermeldung der Fremdplugins laut deren öffentlicher Dokumentation; kein fremder Code.
    static const std::vector<Provider> list = {
        {"filemaker", "", S::Native, "", {}, "", {}, "", true},
        {"gfm", "", S::Core, "", {}, "", {}, "", true},
        {"workflow", "", S::Workflow, "", {}, "", {}, "", true},
        {"mbs", "MBS", S::Dispatcher, "MBS", {"[MBS]"}, "", {}, "Plugin.Functions", true},
        {"baseelements", "BaseElements", S::Direct, "BE_", {}, "BE_GetLastError", {"", "0"}, "", true},
    };
    return list;
}

const Provider* find_provider(const std::vector<Provider>& list, const std::string& id) {
    for (const auto& p : list)
        if (p.id == id) return &p;
    return nullptr;
}

std::vector<Provider> providers_of(const Value& definition) {
    std::vector<Provider> out = builtin_providers();
    const Value* req = definition.get("requires");
    const Value* list = req ? req->get("plugins") : nullptr;
    if (!list || !list->is(Value::Type::Array)) return out;
    for (const auto& p : list->items) {
        const std::string id = text_of(&p, "id");
        const Value* calls = p.get("calls");
        if (id.empty() || find_provider(out, id) || !calls) continue;  // eingebaute Anbieter lassen sich nicht umdeuten
        Provider x;
        x.id = id;
        x.plugin = text_of(&p, "name");
        const bool dispatcher = text_of(calls, "style") == "dispatcher";
        x.style = dispatcher ? Provider::Style::Dispatcher : Provider::Style::Direct;
        x.function = text_of(calls, dispatcher ? "function" : "prefix");
        if (const Value* e = p.get("errors")) {
            if (const Value* pre = e->get("prefix")) {
                if (pre->is(Value::Type::Array))
                    for (const auto& i : pre->items) x.errorPrefixes.push_back(i.text());
                else if (!pre->text().empty()) x.errorPrefixes.push_back(pre->text());
            }
            x.errorCheck = text_of(e, "check");
            if (const Value* ok = e->get("ok"); ok && ok->is(Value::Type::Array))
                for (const auto& i : ok->items) x.errorOk.push_back(i.text());
            if (x.errorOk.empty()) x.errorOk = {"", "0"};
        }
        out.push_back(std::move(x));
    }
    return out;
}

namespace {
bool plain_name(const std::string& s, bool dots) {
    if (s.empty() || s.size() > 128 || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    return std::all_of(s.begin(), s.end(), [dots](unsigned char c) { return std::isalnum(c) || c == '_' || (dots && c == '.'); });
}
}  // namespace

std::string foreign_name_problem(const Provider& p, const std::string& function) {
    if (p.style == Provider::Style::Dispatcher) {
        const std::string f = utf::to_lower_ascii(p.function);
        if (!plain_name(p.function, false) || native_function(p.function) || f == "gfm" || f.rfind("gfm_", 0) == 0 || f == "evaluate")
            return "Der Dispatcher „" + p.function + "“ ist keine zulässige Plugin-Funktion";
        return plain_name(function, true) ? "" : "Der Funktionsname „" + function + "“ enthält unzulässige Zeichen";
    }
    if (p.function.size() < 2 || !plain_name(p.function, false))
        return "Der Anbieter „" + p.id + "“ braucht ein Funktionspräfix mit mindestens zwei Zeichen (calls.prefix)";
    if (!plain_name(function, false)) return "Der Funktionsname „" + function + "“ enthält unzulässige Zeichen";
    if (function.size() <= p.function.size() ||
        utf::to_lower_ascii(function).rfind(utf::to_lower_ascii(p.function), 0) != 0)
        return "Funktionen von „" + p.id + "“ beginnen mit " + p.function;
    if (native_function(function) || utf::to_lower_ascii(function).rfind("gfm", 0) == 0)
        return "„" + function + "“ ist keine Funktion dieses Plugins";
    return "";
}

std::vector<std::string> split_function_list(const std::string& text) {
    std::map<std::string, std::string> names;  // klein geschrieben → Name; sortiert unabhängig von Groß- und Kleinschreibung
    std::string name;
    for (const char c : text + "\r") {
        if (c != '\r' && c != '\n' && c != ',' && c != ';') {
            if (c != ' ' && c != '\t') name += c;
            continue;
        }
        if (!name.empty()) names.emplace(utf::to_lower_ascii(name), name);
        name.clear();
    }
    std::vector<std::string> out;
    for (auto& n : names) out.push_back(std::move(n.second));
    return out;
}

// ---- Native Funktionen ------------------------------------------------------------------------------------------------
const std::vector<NativeFunction>& native_functions() {
    static const std::vector<NativeFunction> v = {
#define GFM_WF_NATIVE
#include "workflow/native_functions.inc"
#undef GFM_WF_NATIVE
    };
    return v;
}
const std::vector<std::pair<const char*, const char*>>& get_names() {
    static const std::vector<std::pair<const char*, const char*>> v = {
#define GFM_WF_GET
#include "workflow/native_functions.inc"
#undef GFM_WF_GET
    };
    return v;
}
const NativeFunction* native_function(const std::string& name) {
    static const std::map<std::string, const NativeFunction*> index = [] {
        std::map<std::string, const NativeFunction*> m;
        for (const auto& f : native_functions()) m[utf::to_lower_ascii(f.name)] = &f;
        return m;
    }();
    const auto it = index.find(utf::to_lower_ascii(name));
    return it == index.end() ? nullptr : it->second;
}
const char* get_since(const std::string& name) {
    const std::string n = utf::to_lower_ascii(name);
    for (const auto& g : get_names())
        if (utf::to_lower_ascii(g.first) == n) return g.second;
    return nullptr;
}
bool is_get_name(const std::string& name) { return get_since(name) != nullptr; }
bool is_constant(const std::string& name) {
    static const char* const kNames[] = {
        "True", "False", "Pi", "JSONString", "JSONNumber", "JSONObject", "JSONArray", "JSONBoolean", "JSONNull", "JSONRaw",
        "PosixPath", "WinPath", "URLPath", "Plain", "Bold", "Italic", "Underline", "Condense", "Extend", "Strikethrough",
        "SmallCaps", "Superscript", "Subscript", "Uppercase", "Lowercase", "Titlecase", "WordUnderline", "DoubleUnderline",
        "AllStyles", "ValueNumber", "CompactValueRange"};
    const std::string n = utf::to_lower_ascii(name);
    return std::any_of(std::begin(kNames), std::end(kNames), [&](const char* k) { return utf::to_lower_ascii(k) == n; });
}

// ---- gFM Core -------------------------------------------------------------------------------------------------------
namespace {
struct Rule {
    const char* name;  // "Modul.Funktion" oder "Modul.*"
    unsigned effects;
    bool allowed;
    int optionalFrom;          // ab so vielen Argumenten zusätzlich …
    unsigned optionalEffects;  // … diese Wirkung (0 = nie)
};
constexpr unsigned RW = kRead | kWrite, NRW = kNetwork | kRead | kWrite;
// Genaue Namen gehen vor „Modul.*“. Eine Funktion ohne Regel gilt als „undeclared“; der Unit-Test verlangt, dass jede
// Funktion aus function_numbers.inc eine Regel hat.
constexpr Rule kRules[] = {
    {"Workflow.*", 0, false, 0, 0},  // verschachtelt nur über den Anbieter „workflow“; keine Verwaltung aus Workflows heraus
    {"LicenseAdmin.*", 0, false, 0, 0},
    {"License.*", 0, false, 0, 0},
    {"Core.*", kRead, true, 0, 0},
    {"Core.Log", kWrite, true, 0, 0},
    {"Core.SetSetting", 0, false, 0, 0},
    {"Core.ScheduleScript", kExecute, true, 0, 0},
    {"Core.CancelScheduledScript", kExecute, true, 0, 0},
    {"SQL.*", RW, true, 0, 0},
    {"SQL.Execute", RW | kDestructive, true, 0, 0},  // nimmt auch DELETE an
    {"SQL.ExecuteOnIdle", RW | kDestructive, true, 0, 0},
    {"SQL.Delete", RW | kDestructive, true, 0, 0},
    {"SQL.DeleteAll", RW | kDestructive, true, 0, 0},
    {"SQL.LastIdleError", kRead, true, 0, 0},
    {"File.*", kRead, true, 0, 0},
    {"File.CreateFolder", kWrite, true, 0, 0},
    {"File.Write", kWrite | kDestructive, true, 0, 0},  // ersetzt eine vorhandene Datei
    {"File.Rename", kWrite, true, 0, 0},
    {"File.SetPermissions", kWrite, true, 0, 0},
    {"File.Delete", kWrite | kDestructive, true, 0, 0},
    {"Archive.*", RW | kDestructive, true, 0, 0},
    {"Hash.*", kRead, true, 0, 0},
    {"Bank.*", kRead, true, 0, 0},
    {"Barcode.*", 0, true, 0, 0},
    {"Calendar.*", kRead, true, 0, 0},
    {"Calendar.Save", RW, true, 0, 0},
    {"Calendar.CreateCalendar", RW, true, 0, 0},
    {"Calendar.Delete", RW | kDestructive, true, 0, 0},
    {"Calendar.DeleteCalendar", RW | kDestructive, true, 0, 0},
    {"Contacts.*", kRead, true, 0, 0},
    {"Contacts.Save", RW, true, 0, 0},
    {"Contacts.CreateGroup", RW, true, 0, 0},
    {"Contacts.Delete", RW | kDestructive, true, 0, 0},
    {"Contacts.DeleteGroup", RW | kDestructive, true, 0, 0},
    {"Clipboard.*", kRead, true, 0, 0},
    {"CSV.*", 0, true, 3, kWrite | kDestructive},
    {"Date.*", 0, true, 0, 0},
    {"Dialog.*", kRead, true, 0, 0},
    {"EInvoice.*", kRead, true, 0, 0},
    {"EInvoice.Create", kRead, true, 4, kWrite | kDestructive},
    {"EInvoice.Map", kRead | kUndeclared, true, 0, 0},  // wertet Formeln und SQL der Zuordnung aus
    {"IBAN.*", 0, true, 0, 0},
    {"Image.*", 0, true, 0, 0},
    {"Image.Save", kWrite | kDestructive, true, 0, 0},
    {"Mail.*", kNetwork | kRead, true, 0, 0},
    {"Mail.Build", 0, true, 0, 0},
    {"Mail.Parse", kRead, true, 0, 0},
    {"Mail.ValidateAddress", 0, true, 0, 0},
    {"Mail.IsValidAddress", 0, true, 0, 0},
    {"Mail.Close", kNetwork, true, 0, 0},
    {"Mail.Engine", kRead, true, 0, 0},
    {"Mail.EngineStop", kExecute, true, 0, 0},
    {"Mail.Send", NRW, true, 0, 0},
    {"Mail.Append", NRW, true, 0, 0},
    {"Mail.SetFlags", NRW, true, 0, 0},
    {"Mail.Copy", NRW, true, 0, 0},
    {"Mail.CreateFolder", NRW, true, 0, 0},
    {"Mail.RenameFolder", NRW, true, 0, 0},
    {"Mail.Move", NRW | kDestructive, true, 0, 0},
    {"Mail.Delete", NRW | kDestructive, true, 0, 0},
    {"Mail.DeleteFolder", NRW | kDestructive, true, 0, 0},
    {"Mail.POP3Delete", NRW | kDestructive, true, 0, 0},
    {"Mail.Request", NRW | kDestructive, true, 0, 0},  // beliebige Anfrage an die Engine
    {"Mail.RequestAsync", NRW | kDestructive | kExecute, true, 0, 0},
    {"MySQL.*", NRW | kDestructive, true, 0, 0},
    {"MySQL.Connect", kNetwork, true, 0, 0},
    {"MySQL.Close", kNetwork, true, 0, 0},
    {"MySQL.Ping", kNetwork, true, 0, 0},
    {"MySQL.Connections", kRead, true, 0, 0},
    {"MySQL.Engine", kRead, true, 0, 0},
    {"MySQL.EngineStop", kExecute, true, 0, 0},
    {"OCR.*", kRead, true, 0, 0},
    {"Payment.*", 0, true, 0, 0},
    {"PDF.*", kRead, true, 0, 0},
    {"Printer.*", kRead, true, 0, 0},
    {"Printer.SetDefault", kWrite, true, 0, 0},
    {"Process.*", kExecute, true, 0, 0},
    {"Progress.*", 0, true, 0, 0},
    {"Scan.*", kRead, true, 0, 0},
    {"Scan.ImportFolder", RW, true, 0, 0},
    {"SEPA.*", 0, true, 3, kWrite | kDestructive},
    {"SwissQR.*", 0, true, 0, 0},
    {"System.*", kRead, true, 0, 0},
    {"Text.*", 0, true, 0, 0},
    {"Window.*", kRead, true, 0, 0},
    {"XML.*", kRead, true, 0, 0},
    {"AI.*", kNetwork | kRead, true, 0, 0},
    {"AI.AddMessage", 0, true, 0, 0},
    {"AI.Similarity", 0, true, 0, 0},
    {"AI.Image", 0, true, 0, 0},
    {"AI.AllowScripts", 0, false, 0, 0},  // Script-Freigaben gibt nur das Script selbst
    {"AI.Start", kNetwork | kRead | kExecute, true, 0, 0},
    {"AI.StartBatch", kNetwork | kRead | kExecute, true, 0, 0},
    {"AI.ToolResult", kNetwork, true, 0, 0},
    {"AI.EngineStop", kExecute, true, 0, 0},
};
}  // namespace

CoreEffect core_effect(const std::string& function, size_t arguments) {
    const std::string f = utf::to_lower_ascii(function);
    const std::string module = f.substr(0, f.find('.')) + ".*";
    const Rule* hit = nullptr;
    for (const Rule& r : kRules) {
        const std::string n = utf::to_lower_ascii(r.name);
        if (n == f) {
            hit = &r;
            break;
        }
        if (n == module) hit = &r;
    }
    if (!hit) return {kUndeclared, true, false};
    unsigned e = hit->effects;
    if (hit->optionalEffects && arguments >= static_cast<size_t>(hit->optionalFrom)) e |= hit->optionalEffects;
    return {e, hit->allowed, true};
}

// ---- Namen, Versionen ---------------------------------------------------------------------------------------------------
int compare_versions(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    const auto next = [](const std::string& s, size_t& p) -> long long {
        while (p < s.size() && !std::isdigit(static_cast<unsigned char>(s[p]))) ++p;
        long long n = 0;
        while (p < s.size() && std::isdigit(static_cast<unsigned char>(s[p]))) {
            if (n < 100000000000LL) n = n * 10 + (s[p] - '0');
            ++p;
        }
        return n;
    };
    while (i < a.size() || j < b.size()) {
        const long long x = next(a, i), y = next(b, j);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}
bool is_identifier(const std::string& s) { return s.size() <= 64 && plain_name(s, false) && s[0] != '_'; }
bool is_function_name(const std::string& s) {
    if (s.size() > 128 || s.find('.') == std::string::npos) return false;
    size_t start = 0;
    while (true) {
        const size_t dot = s.find('.', start);
        if (!is_identifier(s.substr(start, dot == std::string::npos ? dot : dot - start))) return false;
        if (dot == std::string::npos) return true;
        start = dot + 1;
    }
}
std::string namespace_of(const std::string& name) { return name.substr(0, name.find('.')); }

// ---- Richtlinie -----------------------------------------------------------------------------------------------------
Policy policy_from(const Value& v) {
    Policy p;
    if (!v.is(Value::Type::Object)) throw Error(err::WorkflowStorage, "workflow-policy.json: Objekt erwartet");
    const auto limit = [&](const Value& x, const std::string& k, long long lo, long long hi) {
        const long long n = x.integer(-1);
        if (n < lo || n > hi)
            throw Error(err::WorkflowStorage, "workflow-policy.json: " + k + " muss zwischen " + std::to_string(lo) + " und " +
                                                  std::to_string(hi) + " liegen");
        return n;
    };
    for (const auto& [k, x] : v.members) {
        if (k == "effects") {
            try {
                p.effects = effects_from(x, "effects");
            } catch (const Error& e) {
                throw Error(err::WorkflowStorage, std::string("workflow-policy.json: ") + e.what());
            }
        } else if (k == "maxDepth") p.maxDepth = static_cast<int>(limit(x, k, 1, 32));
        else if (k == "maxSteps") p.maxSteps = limit(x, k, 1, 10000000);
        else if (k == "maxDurationMs") p.maxDurationMs = limit(x, k, 1, 86400000);
        else if (k == "sharedFolder") p.sharedFolder = x.text();
        else if (k == "allowFormulas") p.allowFormulas = flag_of(&v, k);
        else if (k == "namespaces" && x.is(Value::Type::Array)) {
            p.namespaces.clear();
            for (const auto& i : x.items) {
                if (!is_identifier(i.text())) throw Error(err::WorkflowStorage, "workflow-policy.json: ungültiger Namensraum „" + i.text() + "“");
                if (core_effect(i.text() + ".x", 0).known)  // eingebaute Module lassen sich nicht überlagern
                    throw Error(err::WorkflowStorage, "workflow-policy.json: „" + i.text() + "“ ist ein Modul von gFM Core");
                p.namespaces.push_back(i.text());
            }
        } else if (k == "blockedProviders" && x.is(Value::Type::Array)) {
            for (const auto& i : x.items) p.blockedProviders.push_back(i.text());
        } else throw Error(err::WorkflowStorage, "workflow-policy.json: unbekannte oder ungültige Angabe „" + k + "“");
    }
    return p;
}
Value policy_value(const Policy& p) {
    Value v = object();
    put(v, "effects", effects_value(p.effects));
    put(v, "maxDepth", num(p.maxDepth));
    put(v, "maxSteps", num(p.maxSteps));
    put(v, "maxDurationMs", num(p.maxDurationMs));
    Value ns = array(), bl = array();
    for (const auto& n : p.namespaces) ns.items.push_back(str(n));
    for (const auto& n : p.blockedProviders) bl.items.push_back(str(n));
    put(v, "namespaces", ns);
    put(v, "blockedProviders", bl);
    put(v, "sharedFolder", str(p.sharedFolder));
    put(v, "allowFormulas", boolean(p.allowFormulas));
    return v;
}

}  // namespace gfm::wf
