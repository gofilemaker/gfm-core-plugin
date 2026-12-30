// gFM Core – Workflow Engine: Prüfung, Wirkungen, Abhängigkeiten und Vorschau einer Definition (siehe workflow.h)
#include <algorithm>
#include <cctype>
#include <random>
#include <set>

#include "biz/decimal.h"
#include "workflow/workflow.h"

namespace gfm::wf {

using T = Value::Type;

// ---- Vorlagen und Formeln -------------------------------------------------------------------------------------------
namespace {
[[noreturn]] void bad(const std::string& message) { throw Error(err::WorkflowInvalid, message); }

// Liest "{params.x}" ab i (auf '{'); liefert den Verweis und setzt i hinter '}'.
std::string read_ref(const std::string& s, size_t& i) {
    const size_t e = s.find('}', i);
    if (e == std::string::npos) bad("Platzhalter ohne schließende Klammer: " + s.substr(i, 40));
    std::string ref = s.substr(i + 1, e - i - 1);
    const size_t a = ref.find_first_not_of(' '), b = ref.find_last_not_of(' ');
    ref = a == std::string::npos ? "" : ref.substr(a, b - a + 1);
    if (ref.empty() || ref.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") != std::string::npos)
        bad("Ungültiger Platzhalter {" + ref + "}");
    i = e + 1;
    return ref;
}
}  // namespace

std::vector<Piece> parse_template(const std::string& s) {
    std::vector<Piece> out;
    std::string cur;
    for (size_t i = 0; i < s.size();) {
        if ((s[i] == '{' || s[i] == '}') && i + 1 < s.size() && s[i + 1] == s[i]) {
            cur += s[i];
            i += 2;
        } else if (s[i] == '{') {
            if (!cur.empty()) out.push_back({cur, "", ""});
            cur.clear();
            out.push_back({"", read_ref(s, i), ""});
        } else if (s[i] == '}') {
            bad("Einzelne geschweifte Klammer in der Vorlage: als }} schreiben");
        } else {
            cur += s[i++];
        }
    }
    if (!cur.empty()) out.push_back({cur, "", ""});
    return out;
}

// Formeln dürfen nur Funktionen aus dem Katalog, Let-Variablen, Feldverweise und Platzhalter enthalten. So bleibt auch
// ein Schritt „calculate“ ein kontrollierter Aufruf: kein Evaluate, keine Fremdplugins, keine Custom Functions, keine
// $-Variablen. Werte kommen nur über Platzhalter hinein, nie als Text.
Formula parse_formula(const std::string& s) {
    Formula f;
    std::string cur;
    std::vector<std::string> bare;
    std::set<std::string> declared;
    const auto ident_start = [](unsigned char c) { return std::isalpha(c) || c == '_' || c >= 0x80; };
    const auto ident_part = [](unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; };
    const auto skip_space = [&](size_t i) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        return i;
    };
    // Mehrbyte-Zeichen, die keine Buchstaben sind (≠ ≤ ≥ ¶ und typografische Anführungszeichen)
    const auto symbol = [&](size_t i) -> size_t {
        for (const char* o : {"≠", "≤", "≥", "¶"})
            if (s.compare(i, std::string(o).size(), o) == 0) return std::string(o).size();
        for (const char* q : {"„", "“", "”"})
            if (s.compare(i, std::string(q).size(), q) == 0) bad("Typografische Anführungszeichen außerhalb eines Textes in der Formel");
        return 0;
    };
    bool get = false;  // das nächste Wort ist die Angabe von Get ( … )
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '"') {
            const size_t a = i++;
            while (i < s.size() && s[i] != '"') i += s[i] == '\\' ? 2 : 1;
            if (i >= s.size()) bad("Text ohne schließendes Anführungszeichen in der Formel");
            cur += s.substr(a, ++i - a);
        } else if (s.compare(i, 2, "//") == 0) {
            while (i < s.size() && s[i] != '\n' && s[i] != '\r') ++i;
            cur += ' ';
        } else if (s.compare(i, 2, "/*") == 0) {
            const size_t e = s.find("*/", i + 2);
            if (e == std::string::npos) bad("Kommentar ohne Ende in der Formel");
            i = e + 2;
            cur += ' ';
        } else if (c == '{') {
            if (!cur.empty()) f.pieces.push_back({cur, "", ""});
            cur.clear();
            f.pieces.push_back({"", read_ref(s, i), ""});
        } else if (c == '}') {
            bad("Einzelne geschweifte Klammer in der Formel");
        } else if (c == '$') {
            bad("Variablen ($, $$) sind in Formeln nicht erlaubt; Werte als Parameter übergeben");
        } else if (std::isdigit(c) || (c == '.' && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            const size_t a = i;
            while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.')) ++i;
            const std::string n = s.substr(a, i - a);
            if (i + 1 < s.size() && s[i] == ',' && std::isdigit(static_cast<unsigned char>(s[i + 1]))) bad("Dezimalzahlen in Formeln mit Punkt schreiben: " + n + ".…");
            biz::Decimal d;
            if (n.find('.') == std::string::npos) cur += n;
            else if (!biz::Decimal::parse(n, d)) bad("Ungültige Zahl " + n);
            else {
                if (!cur.empty()) f.pieces.push_back({cur, "", ""});
                cur.clear();
                f.pieces.push_back({"", "", d.trimmed().str()});
            }
        } else if (const size_t n = c >= 0x80 ? symbol(i) : 0) {
            cur += s.substr(i, n);
            i += n;
        } else if (ident_start(c)) {
            const size_t a = i;
            while (i < s.size() && ident_part(static_cast<unsigned char>(s[i])) &&
                   !(static_cast<unsigned char>(s[i]) >= 0x80 && symbol(i)))
                ++i;
            const std::string word = s.substr(a, i - a);
            const std::string low = utf::to_lower_ascii(word);
            const size_t j = skip_space(i);
            cur += word;
            if (get) {
                if (!is_get_name(word)) bad("Get ( " + word + " ) ist unbekannt");
                get = false;
            } else if (s.compare(i, 2, "::") == 0) {  // Feldverweis Tabelle::Feld
                i += 2;
                const size_t b = i;
                while (i < s.size() && ident_part(static_cast<unsigned char>(s[i]))) ++i;
                if (i == b) bad("Feldname fehlt nach " + word + "::");
                cur += s.substr(a + word.size(), i - a - word.size());
                f.effects |= kRead;
            } else if (low == "and" || low == "or" || low == "xor" || low == "not") {
            } else if (j < s.size() && s[j] == '(') {
                const NativeFunction* nf = native_function(word);
                if (!nf)
                    bad("Die Funktion „" + word + "“ ist in Formeln nicht erlaubt. Plugin-Funktionen und eigene Workflows ruft ein "
                        "Schritt mit „call“ auf.");
                f.effects |= nf->effects;
                f.functions.emplace_back(nf->name);
                get = std::string(nf->name) == "Get";
            } else if (j < s.size() && s[j] == '=' ) {
                declared.insert(low);
                bare.push_back(word);
            } else {
                bare.push_back(word);
            }
        } else {
            cur += s[i++];
        }
    }
    if (!cur.empty()) f.pieces.push_back({cur, "", ""});
    for (const auto& b : bare)
        if (!declared.count(utf::to_lower_ascii(b)) && !is_constant(b))
            bad("Unbekannter Name „" + b + "“ in der Formel (Felder als Tabelle::Feld, Werte als {params.name})");
    if (f.pieces.empty()) bad("Leere Formel");
    return f;
}

// ---- Prüfung --------------------------------------------------------------------------------------------------------
namespace {
const std::set<std::string> kConditionOps = {"eq", "ne", "lt", "le", "gt", "ge", "contains", "startsWith", "endsWith",
                                             "isEmpty", "isNotEmpty", "isTrue"};
const std::vector<std::string> kKinds = {"call", "calculate", "assign", "if", "forEach", "while", "fail", "return"};
constexpr int kMaxNesting = 16;

struct Scope {
    std::set<std::string> steps;     // sicher vorhanden
    std::set<std::string> perhaps;   // aus Zweigen, Wiederholungen, bedingten Schritten
    int loops = 0;
    bool error = false;              // {error.…} erlaubt
    bool cleanup = false;            // Schritte können übersprungen worden sein
};

class Checker {
public:
    Checker(const Value& def, const Policy& policy, const CoreInfo& core)
        : def_(def), policy_(policy), core_(core), providers_(providers_of(def)) {}

    Validation run() {
        if (!def_.is(T::Object)) {
            problem("", "WF_FORMAT", "Die Definition ist kein JSON-Objekt");
            return std::move(out_);
        }
        header();
        requirements();
        parameters();
        Scope s;
        const Value* st = def_.get("steps");
        if (!st || !st->is(T::Array) || st->items.empty()) problem("steps", "WF_NO_STEPS", "Mindestens ein Schritt ist nötig");
        else steps(*st, "steps", s, 0);
        Scope c = s;
        if (const Value* r = def_.get("return"); r && !r->is(T::Null)) {
            if (!r->is(T::Object) || !r->get("value")) problem("return", "WF_RETURN", "return braucht { \"type\", \"value\" }");
            else {
                type(*r, "return");
                expression(*r->get("value"), "return.value", s);
            }
        } else if (!returns_) {
            warning("return", "WF_NO_RETURN", "Kein Rückgabewert festgelegt; das Ergebnis ist leer");
        }
        if (const Value* cl = def_.get("cleanup"); cl && !cl->is(T::Null)) {
            c.error = c.cleanup = true;
            if (!cl->is(T::Array)) problem("cleanup", "WF_CLEANUP", "cleanup ist eine Liste von Schritten");
            else steps(*cl, "cleanup", c, 0);
        }
        return std::move(out_);
    }

private:
    void problem(const std::string& p, const char* c, const std::string& m) { out_.problems.push_back({p, c, m}); }
    void warning(const std::string& p, const char* c, const std::string& m) { out_.warnings.push_back({p, c, m}); }

    void known_keys(const Value& o, const std::string& path, std::initializer_list<const char*> keys) {
        for (const auto& [k, v] : o.members) {
            (void)v;
            if (k.rfind("x-", 0) == 0 || k == "$schema") continue;
            if (std::none_of(keys.begin(), keys.end(), [&k = k](const char* a) { return k == a; }))
                warning(path.empty() ? k : path + "." + k, "WF_UNKNOWN_KEY", "Unbekannte Angabe „" + k + "“ wird ignoriert (eigene Angaben mit x- beginnen)");
        }
    }

    void header() {
        known_keys(def_, "", {"format", "schemaVersion", "id", "name", "title", "version", "description", "author", "categories", "tags",
                              "requires", "parameters", "steps", "cleanup", "return", "limits", "documentation", "agent"});
        const std::string name = text_of(&def_, "name");
        if (!is_function_name(name))
            problem("name", "WF_NAME", "Der Name „" + name + "“ ist ungültig: Namensraum, Punkt, Funktion, z. B. Custom.PDF.Archive");
        else {
            const std::string ns = utf::to_lower_ascii(namespace_of(name));
            if (std::none_of(policy_.namespaces.begin(), policy_.namespaces.end(),
                             [&](const std::string& n) { return utf::to_lower_ascii(n) == ns; })) {
                std::string list;
                for (const auto& n : policy_.namespaces) list += (list.empty() ? "" : ", ") + n;
                problem("name", "WF_NAMESPACE", "Der Namensraum „" + namespace_of(name) + "“ ist nicht freigegeben (erlaubt: " + list + ")");
            }
        }
        const std::string version = text_of(&def_, "version");
        if (version.empty()) warning("version", "WF_VERSION", "Ohne Version lassen sich Aktualisierungen nicht unterscheiden");
        else if (version.find_first_not_of("0123456789.") != std::string::npos) problem("version", "WF_VERSION", "Version nur aus Ziffern und Punkten, z. B. 1.2.0");
        if (text_of(&def_, "description").empty()) warning("description", "WF_DESCRIPTION", "Beschreibung fehlt");
        for (const char* k : {"categories", "tags"})
            if (const Value* v = def_.get(k); v && !v->is(T::Null) && !v->is(T::Array)) problem(k, "WF_TYPE", std::string(k) + " ist eine Liste");
        if (const Value* l = def_.get("limits"); l && !l->is(T::Null)) {
            for (const char* k : {"maxSteps", "maxDurationMs"})
                if (const Value* v = l->get(k); v && v->integer(0) < 1) problem(std::string("limits.") + k, "WF_LIMIT", "Grenze muss mindestens 1 sein");
        }
    }

    void requirements() {
        const Value* r = def_.get("requires");
        if (!r || r->is(T::Null)) return;
        known_keys(*r, "requires", {"gfmCore", "fileMaker", "plugins"});
        const Value* list = r->get("plugins");
        if (!list || list->is(T::Null)) return;
        if (!list->is(T::Array)) return problem("requires.plugins", "WF_TYPE", "requires.plugins ist eine Liste");
        std::set<std::string> seen;
        for (size_t i = 0; i < list->items.size(); ++i) {
            const Value& p = list->items[i];
            const std::string at = "requires.plugins[" + std::to_string(i) + "]", id = text_of(&p, "id");
            known_keys(p, at, {"id", "name", "minVersion", "calls", "errors", "url"});
            if (!is_identifier(id)) problem(at + ".id", "WF_PROVIDER", "Anbieterkennung fehlt oder ist ungültig");
            else if (!seen.insert(id).second) problem(at + ".id", "WF_PROVIDER", "Anbieter „" + id + "“ steht doppelt");
            const Provider* known = find_provider(builtin_providers(), id);
            if (known) {
                if (known->plugin.empty()) problem(at + ".id", "WF_PROVIDER", "„" + id + "“ ist ein eingebauter Anbieter und kein Plugin");
                if (p.get("calls")) warning(at + ".calls", "WF_PROVIDER", "Die Aufrufform von „" + id + "“ ist eingebaut; diese Angabe wird ignoriert");
                continue;
            }
            if (text_of(&p, "name").empty()) problem(at + ".name", "WF_PROVIDER", "Plugin-Name laut Get ( InstalledFMPlugins ) fehlt");
            const Value* c = p.get("calls");
            const std::string style = text_of(c, "style");
            if (!c) problem(at + ".calls", "WF_PROVIDER", "Für „" + id + "“ fehlt die Aufrufform: calls { style, prefix } oder calls { style, function }");
            else if (style != "direct" && style != "dispatcher") problem(at + ".calls.style", "WF_PROVIDER", "style ist direct oder dispatcher");
        }
    }

    void type(const Value& o, const std::string& path) {
        const Value* t = o.get("type");
        Type x;
        if (t && !type_from_name(t->text(), x))
            problem(path + ".type", "WF_TYPE", "Unbekannter Typ „" + t->text() + "“ (any, text, number, date, time, timestamp, boolean, json, list, container)");
    }

    void parameters() {
        const Value* list = def_.get("parameters");
        if (!list || list->is(T::Null)) return;
        if (!list->is(T::Array)) return problem("parameters", "WF_TYPE", "parameters ist eine Liste");
        bool optional = false;
        for (size_t i = 0; i < list->items.size(); ++i) {
            const Value& p = list->items[i];
            const std::string at = "parameters[" + std::to_string(i) + "]", name = text_of(&p, "name");
            known_keys(p, at, {"name", "type", "required", "default", "description", "example"});
            if (!is_identifier(name)) problem(at + ".name", "WF_PARAMETER", "Parametername fehlt oder ist ungültig: Buchstaben, Ziffern und _");
            else if (!params_.insert(name).second) problem(at + ".name", "WF_PARAMETER", "Parameter „" + name + "“ steht doppelt");
            type(p, at);
            Type t = Type::Text;
            type_from_name(text_of(&p, "type"), t);
            const Value* d = p.get("default");
            const bool required = flag_of(&p, "required", !d);
            if (d && !d->is(T::Null)) {
                if (required) warning(at + ".default", "WF_PARAMETER", "Ein Pflichtparameter braucht keinen Standardwert");
                try {
                    (void)convert(literal(*d), t, "Standardwert");
                } catch (const Error& e) {
                    problem(at + ".default", "WF_PARAMETER", e.what());
                }
            }
            if (required && optional) warning(at, "WF_PARAMETER", "Pflichtparameter nach optionalen: beim Aufruf nach Reihenfolge leicht zu verwechseln");
            optional = optional || !required;
        }
    }

    void reference(const std::string& ref, const std::string& path, const Scope& s) {
        const size_t dot = ref.find('.');
        const std::string root = ref.substr(0, dot), rest = dot == std::string::npos ? "" : ref.substr(dot + 1);
        if (root == "params") {
            if (!params_.count(rest)) problem(path, "WF_REF", "Parameter „" + rest + "“ gibt es nicht");
        } else if (root == "steps") {
            if (s.steps.count(rest)) return;
            if (s.perhaps.count(rest) || (s.cleanup && all_.count(rest))) {
                if (!s.cleanup) warning(path, "WF_MAYBE_EMPTY", "Schritt „" + rest + "“ läuft nicht immer; sein Wert kann leer sein");
            } else if (all_.count(rest) || later(rest)) {
                problem(path, "WF_REF", "Schritt „" + rest + "“ steht erst nach dieser Stelle");
            } else {
                problem(path, "WF_REF", "Schritt „" + rest + "“ gibt es nicht");
            }
        } else if (root == "loop") {
            if (s.loops == 0) problem(path, "WF_REF", "loop.… gibt es nur in einer Wiederholung");
            else if (rest != "item" && rest != "index") problem(path, "WF_REF", "Es gibt loop.item und loop.index");
        } else if (root == "error") {
            if (!s.error) problem(path, "WF_REF", "error.… gibt es nur in onError und cleanup");
            else if (rest != "code" && rest != "message" && rest != "step") problem(path, "WF_REF", "Es gibt error.code, error.message und error.step");
        } else {
            problem(path, "WF_REF", "Unbekannter Verweis „" + ref + "“ (params.…, steps.…, loop.…, error.…)");
        }
    }
    bool later(const std::string& id) {
        const Value* s = builder::find_step(def_, id);
        return s != nullptr;
    }

    // constantFor: Name der nativen Funktion, wenn {"constant":…} erlaubt ist
    void expression(const Value& e, const std::string& path, const Scope& s, const NativeFunction* native = nullptr) {
        if (!e.is(T::Object)) {
            if (e.is(T::Array)) problem(path, "WF_EXPRESSION", "Listen als { \"value\": [ … ] } schreiben");
            return;
        }
        int n = 0;
        for (const char* k : {"value", "ref", "template", "constant"}) n += e.get(k) ? 1 : 0;
        if (n != 1) return problem(path, "WF_EXPRESSION", "Genau eine Angabe aus value, ref, template oder constant ist nötig");
        known_keys(e, path, {"value", "ref", "template", "constant", "type"});
        type(e, path);
        if (const Value* r = e.get("ref")) {
            reference(r->text(), path + ".ref", s);
        } else if (const Value* t = e.get("template")) {
            try {
                for (const auto& p : parse_template(t->text()))
                    if (!p.ref.empty()) reference(p.ref, path + ".template", s);
            } catch (const Error& x) {
                problem(path + ".template", "WF_TEMPLATE", x.what());
            }
        } else if (const Value* c = e.get("constant")) {
            const bool get = native && std::string(native->name) == "Get";
            if (!native) problem(path + ".constant", "WF_CONSTANT", "constant gibt es nur als Argument nativer Funktionen");
            else if (get ? !is_get_name(c->text()) : !is_constant(c->text()))
                problem(path + ".constant", "WF_CONSTANT", (get ? "Get ( " + c->text() + " ) ist unbekannt" : "Die Konstante „" + c->text() + "“ ist unbekannt"));
        } else if (const Value* t2 = e.get("type")) {
            Type x;
            if (type_from_name(t2->text(), x)) try {
                    (void)convert(literal(*e.get("value")), x, "Wert");
                } catch (const Error& er) {
                    problem(path + ".value", "WF_TYPE", er.what());
                }
        }
    }

    void condition(const Value& c, const std::string& path, const Scope& s, int depth = 0) {
        if (!c.is(T::Object)) return problem(path, "WF_CONDITION", "Bedingung ist ein Objekt, z. B. { \"op\":\"eq\", \"left\":…, \"right\":… }");
        if (depth > kMaxNesting) return problem(path, "WF_CONDITION", "Bedingung zu tief verschachtelt");
        for (const char* k : {"and", "or"})
            if (const Value* list = c.get(k)) {
                if (!list->is(T::Array) || list->items.empty()) return problem(path + "." + k, "WF_CONDITION", std::string(k) + " braucht eine Liste von Bedingungen");
                for (size_t i = 0; i < list->items.size(); ++i) condition(list->items[i], path + "." + k + "[" + std::to_string(i) + "]", s, depth + 1);
                return;
            }
        if (const Value* n = c.get("not")) return condition(*n, path + ".not", s, depth + 1);
        const std::string op = text_of(&c, "op");
        if (!kConditionOps.count(op)) {
            std::string l;
            for (const auto& o : kConditionOps) l += (l.empty() ? "" : ", ") + o;
            return problem(path + ".op", "WF_CONDITION", "Unbekannter Vergleich „" + op + "“ (" + l + ")");
        }
        known_keys(c, path, {"op", "left", "right", "ignoreCase"});
        if (const Value* l = c.get("left")) expression(*l, path + ".left", s);
        else problem(path + ".left", "WF_CONDITION", "left fehlt");
        const bool unary = op.rfind("is", 0) == 0;
        if (const Value* r = c.get("right")) expression(*r, path + ".right", s);
        else if (!unary) problem(path + ".right", "WF_CONDITION", "right fehlt");
    }

    unsigned call(const Value& c, const std::string& path, const Scope& s) {
        if (!c.is(T::Object)) {
            problem(path, "WF_CALL", "call ist ein Objekt mit provider, function und arguments");
            return 0;
        }
        known_keys(c, path, {"provider", "function", "arguments", "effects"});
        const std::string pid = text_of(&c, "provider"), fn = text_of(&c, "function");
        const Value* args = c.get("arguments");
        size_t count = args && args->is(T::Array) ? args->items.size() : 0;
        if (args && args->is(T::Null)) args = nullptr;
        const Provider* p = find_provider(providers_, pid);
        if (std::find(policy_.blockedProviders.begin(), policy_.blockedProviders.end(), pid) != policy_.blockedProviders.end())
            problem(path + ".provider", "WF_PROVIDER_BLOCKED", "Der Anbieter „" + pid + "“ ist durch workflow-policy.json gesperrt");
        if (!p) {
            problem(path + ".provider", "WF_PROVIDER", pid.empty() ? "provider fehlt" : "Unbekannter Anbieter „" + pid + "“; unter requires.plugins beschreiben");
            return 0;
        }
        if (fn.empty()) problem(path + ".function", "WF_FUNCTION", "function fehlt");
        const bool named = args && args->is(T::Object);
        if (args && !args->is(T::Array) && !(named && p->style == Provider::Style::Workflow))
            problem(path + ".arguments", "WF_ARGUMENTS", "arguments ist eine Liste (benannte Argumente nur beim Anbieter workflow)");
        unsigned e = 0;
        const NativeFunction* nf = nullptr;
        bool declared = false;
        if (const Value* de = c.get("effects")) {
            if (p->style != Provider::Style::Dispatcher && p->style != Provider::Style::Direct)
                warning(path + ".effects", "WF_EFFECTS", "Die Wirkung dieser Funktion ist bekannt; effects gilt nur für Fremdplugins");
            else try {
                    e = effects_from(*de, "effects");
                    declared = true;
                } catch (const Error& x) {
                    problem(path + ".effects", "WF_EFFECTS", x.what());
                }
        }
        switch (p->style) {
            case Provider::Style::Native:
                nf = native_function(fn);
                if (!nf) problem(path + ".function", "WF_FUNCTION", "„" + fn + "“ ist keine freigegebene FileMaker-Funktion (englischer Name nötig; Evaluate ist gesperrt)");
                else if (nf->formulaOnly) problem(path + ".function", "WF_FUNCTION", std::string(nf->name) + " gibt es nur in einem Schritt mit calculate");
                else e = nf->effects;
                break;
            case Provider::Style::Core: {
                const CoreEffect ce = core_effect(fn, count);
                e = ce.effects;
                int lo = 0, hi = -1;
                if (!ce.allowed) problem(path + ".function", "WF_FUNCTION", "„" + fn + "“ ist in Workflows gesperrt");
                else if (core_.function && !core_.function(fn, lo, hi)) problem(path + ".function", "WF_FUNCTION", "gFM Core hat keine Funktion „" + fn + "“");
                else if (static_cast<int>(count) < lo || (hi >= 0 && static_cast<int>(count) > hi))
                    problem(path + ".arguments", "WF_ARGUMENTS", fn + " erwartet " + std::to_string(lo) + (hi < 0 ? " oder mehr" : hi == lo ? "" : " bis " + std::to_string(hi)) + " Argumente");
                break;
            }
            case Provider::Style::Workflow: {
                Resolved r;
                if (!is_function_name(fn)) problem(path + ".function", "WF_FUNCTION", "„" + fn + "“ ist kein Name eines Workflows");
                else if (utf::to_lower_ascii(fn) == utf::to_lower_ascii(text_of(&def_, "name"))) problem(path + ".function", "WF_RECURSION", "Ein Workflow darf sich nicht selbst aufrufen");
                else if (core_.resolver) {
                    if (core_.resolver(fn, r)) {
                        e = r.grants;
                        nested_arguments(r.definition, args, path);
                    } else {
                        warning(path + ".function", "WF_NESTED", "„" + fn + "“ ist hier nicht freigegeben vorhanden");
                    }
                }
                break;
            }
            default: {
                const std::string why = foreign_name_problem(*p, fn);
                if (!why.empty()) problem(path + ".function", "WF_FUNCTION", why);
                if (!declared) {
                    e = kUndeclared;
                    warning(path + ".effects", "WF_UNDECLARED", "Wirkung von " + pid + " " + fn + " nicht angegeben; die Freigabe muss „undeclared“ erlauben");
                }
            }
        }
        if (args && args->is(T::Array))
            for (size_t i = 0; i < args->items.size(); ++i) expression(args->items[i], path + ".arguments[" + std::to_string(i) + "]", s, nf);
        else if (named)
            for (const auto& [k, v] : args->members) expression(v, path + ".arguments." + k, s);
        if (nf && std::string(nf->name) == "Get" && (count != 1 || !args->items[0].get("constant")))
            problem(path + ".arguments", "WF_ARGUMENTS", "Get braucht genau ein Argument der Form { \"constant\": \"CurrentDate\" }");
        out_.usages.push_back({pid, fn, path, e});
        out_.effects |= e;
        return e;
    }

    void nested_arguments(const Value& def, const Value* args, const std::string& path) {
        const Value* ps = def.get("parameters");
        std::set<std::string> known;
        size_t i = 0, count = args && args->is(T::Array) ? args->items.size() : 0;
        if (ps && ps->is(T::Array))
            for (const auto& p : ps->items) {
                const std::string n = text_of(&p, "name");
                known.insert(n);
                const bool given = args && (args->is(T::Object) ? args->get(n) != nullptr : i < count);
                if (!given && flag_of(&p, "required", !p.get("default"))) problem(path + ".arguments", "WF_ARGUMENTS", "Argument „" + n + "“ fehlt");
                ++i;
            }
        if (args && args->is(T::Object)) {
            for (const auto& m : args->members)
                if (!known.count(m.first)) problem(path + ".arguments." + m.first, "WF_ARGUMENTS", "Der Workflow hat keinen Parameter „" + m.first + "“");
        } else if (count > known.size()) {
            problem(path + ".arguments", "WF_ARGUMENTS", "Zu viele Argumente");
        }
    }

    void steps(const Value& list, const std::string& path, Scope& s, int depth) {
        if (depth > kMaxNesting) return problem(path, "WF_NESTING", "Schritte zu tief verschachtelt (höchstens 16 Ebenen)");
        for (size_t i = 0; i < list.items.size(); ++i) step(list.items[i], path + "[" + std::to_string(i) + "]", s, depth);
    }

    void step(const Value& st, const std::string& path, Scope& s, int depth) {
        if (!st.is(T::Object)) return problem(path, "WF_STEP", "Schritt ist ein Objekt");
        known_keys(st, path, {"id", "title", "note", "disabled", "when", "onError", "type", "release", "test", "call", "calculate", "assign", "if",
                              "then", "else", "forEach", "while", "maxIterations", "collect", "steps", "fail", "return"});
        const std::string id = text_of(&st, "id");
        if (!is_identifier(id)) problem(path + ".id", "WF_STEP_ID", "Schritt-ID fehlt oder ist ungültig: Buchstaben, Ziffern und _");
        else if (!all_.insert(id).second) problem(path + ".id", "WF_STEP_ID", "Schritt-ID „" + id + "“ steht doppelt");
        std::string kind;
        for (const auto& k : kKinds)
            if (st.get(k)) {
                if (!kind.empty()) return problem(path, "WF_STEP", "Ein Schritt hat genau eine Art; hier stehen " + kind + " und " + k);
                kind = k;
            }
        if (kind.empty()) return problem(path, "WF_STEP", "Art des Schritts fehlt (call, calculate, assign, if, forEach, while, fail, return)");
        const bool disabled = flag_of(&st, "disabled");
        const Value* when = st.get("when");
        if (when && !when->is(T::Null)) condition(*when, path + ".when", s);
        type(st, path);
        const Value& body = *st.get(kind);
        if (kind == "call") {
            const unsigned e = call(body, path + ".call", s);
            if (const Value* t = st.get("test")) {
                if (!t->is(T::Object) || !t->get("result")) problem(path + ".test", "WF_TEST", "test braucht { \"result\": … }");
                else expression(*t->get("result"), path + ".test.result", s);
            } else if (e & ~kRead) {
                warning(path + ".test", "WF_NO_SIMULATION", "Schritt „" + id + "“ wird im Test nicht ausgeführt; ohne test.result ist sein Wert dort leer");
            }
        } else if (kind == "calculate") {
            const Value* f = body.is(T::Object) ? body.get("formula") : &body;
            if (!policy_.allowFormulas) problem(path + ".calculate", "WF_FORMULA", "Formeln sind durch workflow-policy.json gesperrt");
            if (!f || !f->is(T::String)) problem(path + ".calculate", "WF_FORMULA", "Formel als Text oder { \"formula\": \"…\" } angeben");
            else try {
                    const Formula x = parse_formula(f->s);
                    for (const auto& p : x.pieces)
                        if (!p.ref.empty()) reference(p.ref, path + ".calculate", s);
                    for (const auto& n : x.functions) out_.usages.push_back({"filemaker", n, path + ".calculate", x.effects});
                    out_.effects |= x.effects;
                } catch (const Error& x) {
                    problem(path + ".calculate", "WF_FORMULA", x.what());
                }
        } else if (kind == "assign" || kind == "return") {
            expression(body, path + "." + kind, s);
            if (kind == "return") {
                returns_ = true;
                if (s.cleanup) problem(path, "WF_CLEANUP", "return ist in cleanup nicht möglich");
            }
        } else if (kind == "fail") {
            if (!body.is(T::Object) || !body.get("message")) problem(path + ".fail", "WF_FAIL", "fail braucht { \"code\", \"message\" }");
            else expression(*body.get("message"), path + ".fail.message", s);
        } else if (kind == "if") {
            condition(body, path + ".if", s);
            bool any = false;
            Scope merged = s;
            for (const char* branch : {"then", "else"})
                if (const Value* b = st.get(branch); b && !b->is(T::Null)) {
                    any = true;
                    Scope inner = s;
                    if (!b->is(T::Array)) problem(path + "." + branch, "WF_STEP", std::string(branch) + " ist eine Liste von Schritten");
                    else steps(*b, path + "." + branch, inner, depth + 1);
                    merged.perhaps.insert(inner.steps.begin(), inner.steps.end());
                    merged.perhaps.insert(inner.perhaps.begin(), inner.perhaps.end());
                }
            if (!any) problem(path, "WF_STEP", "if braucht then oder else");
            s = merged;
        } else {  // forEach, while
            const long long max = st.get("maxIterations") ? st.get("maxIterations")->integer(-1) : 0;
            if (kind == "while" && max == 0) problem(path + ".maxIterations", "WF_LOOP", "while braucht maxIterations");
            else if (max < 0 || max > policy_.maxSteps) problem(path + ".maxIterations", "WF_LOOP", "maxIterations muss zwischen 1 und " + std::to_string(policy_.maxSteps) + " liegen");
            Scope inner = s;
            if (kind == "forEach") expression(body, path + ".forEach", s);
            inner.loops++;
            const Value* b = st.get("steps");
            if (!b || !b->is(T::Array) || b->items.empty()) problem(path + ".steps", "WF_LOOP", "Die Wiederholung braucht mindestens einen Schritt");
            else {
                if (kind == "while") collect(*b, inner.perhaps);  // die Bedingung darf Werte der vorigen Runde lesen
                if (kind == "while") condition(body, path + ".while", inner);
                steps(*b, path + ".steps", inner, depth + 1);
                if (const Value* c = st.get("collect")) expression(*c, path + ".collect", inner);
            }
            s.perhaps.insert(inner.steps.begin(), inner.steps.end());
            s.perhaps.insert(inner.perhaps.begin(), inner.perhaps.end());
        }
        if (const Value* r = st.get("release"); r && !r->is(T::Null)) {
            if (kind != "call") problem(path + ".release", "WF_RELEASE", "release gibt es nur bei call");
            else {
                Scope inner = s;
                inner.steps.insert(id);
                call(*r, path + ".release", inner);
            }
        }
        bool continues = false;
        if (const Value* o = st.get("onError"); o && !o->is(T::Null)) {
            if (o->is(T::String)) {
                continues = o->s == "continue";
                if (!continues && o->s != "stop") problem(path + ".onError", "WF_ON_ERROR", "onError ist stop, continue oder { \"value\": … }");
            } else if (o->is(T::Object) && o->get("value")) {
                Scope inner = s;
                inner.error = true;
                expression(*o->get("value"), path + ".onError.value", inner);
            } else {
                problem(path + ".onError", "WF_ON_ERROR", "onError ist stop, continue oder { \"value\": … }");
            }
        }
        const bool always = !disabled && !continues && (!when || when->is(T::Null));
        if (!id.empty()) (always ? s.steps : s.perhaps).insert(id);
    }

    static void collect(const Value& list, std::set<std::string>& out) {
        for (const auto& st : list.items) {
            out.insert(text_of(&st, "id"));
            for (const char* k : {"then", "else", "steps"})
                if (const Value* b = st.get(k); b && b->is(T::Array)) collect(*b, out);
        }
    }

    const Value& def_;
    const Policy& policy_;
    const CoreInfo& core_;
    std::vector<Provider> providers_;
    Validation out_;
    std::set<std::string> params_, all_;
    bool returns_ = false;
};

Value findings(const std::vector<Finding>& list) {
    Value a = array();
    for (const auto& f : list) {
        Value v = object();
        put(v, "path", str(f.path));
        put(v, "code", str(f.code));
        put(v, "message", str(f.message));
        a.items.push_back(v);
    }
    return a;
}

void canonical(const Value& v, std::string& out) {
    switch (v.type) {
        case T::Array:
            out += '[';
            for (const auto& i : v.items) canonical(i, out), out += ',';
            out += ']';
            break;
        case T::Object: {
            std::vector<const std::pair<std::string, Value>*> m;
            for (const auto& x : v.members) m.push_back(&x);
            std::sort(m.begin(), m.end(), [](const auto* a, const auto* b) { return a->first < b->first; });
            out += '{';
            for (const auto* x : m) out += json::quote(x->first) + ":", canonical(x->second, out), out += ',';
            out += '}';
            break;
        }
        case T::Number: {  // FileMaker schreibt Zahlen beim Bearbeiten um (1.0 → 1)
            biz::Decimal d;
            out += biz::Decimal::parse(v.s, d) ? d.trimmed().str() : v.s;
            break;
        }
        default: out += json::serialize(v);
    }
}
}  // namespace

Value Validation::value() const {
    Value v = object();
    put(v, "valid", boolean(valid()));
    put(v, "problems", findings(problems));
    put(v, "warnings", findings(warnings));
    put(v, "effects", effects_value(effects));
    return v;
}

Validation validate(const Value& definition, const Policy& policy, const CoreInfo& core) { return Checker(definition, policy, core).run(); }

void require_valid(const Validation& v, const std::string& name) {
    if (v.valid()) return;
    std::string m = "Der Workflow „" + name + "“ ist fehlerhaft: " + v.problems.front().path + " – " + v.problems.front().message;
    if (v.problems.size() > 1) m += " (und " + std::to_string(v.problems.size() - 1) + " weitere)";
    throw Error(err::WorkflowInvalid, m, json::object({{"problems", json::serialize(findings(v.problems))}}));
}

std::string definition_hash(const Value& definition) {
    Value d = definition;
    erase(d, "$schema");
    std::string c;
    canonical(d, c);
    return sha256_hex(c);
}

std::string new_id() {
    static thread_local std::mt19937_64 rng{[] {
        std::random_device rd;
        std::seed_seq seq{rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd()};
        return std::mt19937_64(seq);
    }()};
    std::string s;
    const char* hex = "0123456789abcdef";
    for (int i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) s += '-';
        else if (i == 14) s += '4';
        else if (i == 19) s += hex[8 + rng() % 4];
        else s += hex[rng() % 16];
    }
    return s;
}

Value normalize(Value d) {
    if (!d.is(T::Object)) throw Error(err::WorkflowInvalid, "Die Definition ist kein JSON-Objekt");
    const std::string format = text_of(&d, "format"), version = text_of(&d, "schemaVersion");
    if (!format.empty() && format != kFormat) throw Error(err::WorkflowSchema, "Unbekanntes Format „" + format + "“ (erwartet: gfm-workflow)");
    if (!version.empty() && version.substr(0, version.find('.')) != "1")
        throw Error(err::WorkflowSchema, "Schemaversion " + version + " ist neuer als dieses Plugin (unterstützt: 1.x)");
    if (format.empty()) put(d, "format", str(kFormat));
    if (version.empty()) put(d, "schemaVersion", str(kSchemaVersion));
    const std::string id = text_of(&d, "id");
    if (id.empty()) put(d, "id", str(new_id()));
    else if (id.size() > 64 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos)
        throw Error(err::WorkflowInvalid, "Die Workflow-ID enthält unzulässige Zeichen (erlaubt: Buchstaben, Ziffern, - und _)");
    return d;
}

// ---- Vorschau -------------------------------------------------------------------------------------------------------
namespace {
std::string show(const Value& e) {
    if (!e.is(T::Object)) return e.is(T::String) ? json::quote(e.s) : json::serialize(e);
    if (const Value* r = e.get("ref")) {
        const std::string t = r->text();
        return t.rfind("params.", 0) == 0 || t.rfind("steps.", 0) == 0 ? t.substr(t.find('.') + 1) : t;
    }
    if (const Value* t = e.get("template")) return json::quote(t->text());
    if (const Value* c = e.get("constant")) return c->text();
    if (const Value* v = e.get("value")) return v->is(T::String) ? json::quote(v->s) : json::serialize(*v);
    return "?";
}
std::string show_condition(const Value& c) {
    for (const char* k : {"and", "or"})
        if (const Value* l = c.get(k)) {
            std::string s;
            for (const auto& i : l->items) s += (s.empty() ? "" : std::string(" ") + k + " ") + show_condition(i);
            return "( " + s + " )";
        }
    if (const Value* n = c.get("not")) return "not " + show_condition(*n);
    static const std::map<std::string, std::string> kOps = {{"eq", "="}, {"ne", "≠"}, {"lt", "<"}, {"le", "≤"}, {"gt", ">"}, {"ge", "≥"}};
    const std::string op = text_of(&c, "op"), l = c.get("left") ? show(*c.get("left")) : "?";
    if (op == "isTrue") return l;
    if (op == "isEmpty") return "IsEmpty ( " + l + " )";
    if (op == "isNotEmpty") return "not IsEmpty ( " + l + " )";
    const auto it = kOps.find(op);
    return l + " " + (it == kOps.end() ? op : it->second) + " " + (c.get("right") ? show(*c.get("right")) : "?");
}
std::string show_call(const Value& c, const std::vector<Provider>& providers) {
    const Provider* p = find_provider(providers, text_of(&c, "provider"));
    const std::string f = text_of(&c, "function");
    std::string args;
    if (const Value* a = c.get("arguments")) {
        for (const auto& i : a->items) args += (args.empty() ? "" : " ; ") + show(i);
        for (const auto& [k, v] : a->members) args += (args.empty() ? "" : " ; ") + k + ": " + show(v);
    }
    const bool dispatcher = p && (p->style == Provider::Style::Dispatcher || p->style == Provider::Style::Core || p->style == Provider::Style::Workflow);
    if (dispatcher)
        return (p->style == Provider::Style::Dispatcher ? p->function : "GFM") + " ( " + json::quote(f) + (args.empty() ? "" : " ; " + args) + " )";
    return args.empty() ? f : f + " ( " + args + " )";
}
std::string show_action(const Value& st, const std::vector<Provider>& providers) {  // was der Schritt tut, in einer Zeile
    if (const Value* c = st.get("call")) return show_call(*c, providers);
    if (const Value* f = st.get("calculate")) return f->is(T::Object) ? text_of(f, "formula") : f->text();
    if (const Value* a = st.get("assign")) return show(*a);
    if (const Value* i = st.get("if")) return "Wenn " + show_condition(*i);
    if (const Value* e = st.get("forEach")) return "Für jeden Eintrag in " + show(*e);
    if (const Value* w = st.get("while")) return "Solange " + show_condition(*w) + " (höchstens " + text_of(&st, "maxIterations") + "-mal)";
    if (const Value* x = st.get("fail")) return "Abbruch: " + (x->get("message") ? show(*x->get("message")) : "");
    if (const Value* r = st.get("return")) return "Ergebnis " + show(*r) + " und Ende";
    return "";
}
void show_steps(const Value& list, const std::vector<Provider>& providers, int depth, std::string& text) {
    const std::string pad(static_cast<size_t>(depth) * 2, ' ');
    for (const auto& st : list.items) {
        std::string line = pad;
        if (flag_of(&st, "disabled")) line += "(aus) ";
        if (const Value* w = st.get("when"); w && !w->is(T::Null)) line += "wenn " + show_condition(*w) + ": ";
        if (st.get("call") || st.get("calculate") || st.get("assign")) line += text_of(&st, "id") + " = ";
        line += show_action(st, providers);
        text += line + "\n";
        if (const Value* r = st.get("release"); r && r->is(T::Object)) text += pad + "  am Ende: " + show_call(*r, providers) + "\n";
        for (const char* k : {"then", "steps"})
            if (const Value* b = st.get(k); b && b->is(T::Array)) show_steps(*b, providers, depth + 1, text);
        if (const Value* b = st.get("else"); b && b->is(T::Array)) {
            text += pad + "Sonst\n";
            show_steps(*b, providers, depth + 1, text);
        }
    }
}
}  // namespace

Value preview(const Value& d, const Validation& v) {
    const auto providers = providers_of(d);
    std::string sig, text;
    if (const Value* ps = d.get("parameters"); ps && ps->is(T::Array))
        for (const auto& p : ps->items) {
            const bool req = flag_of(&p, "required", !p.get("default"));
            sig += (sig.empty() ? "" : " ; ") + std::string(req ? "" : "{ ") + text_of(&p, "name") + (req ? "" : " }");
        }
    const std::string signature = "GFM ( " + json::quote(text_of(&d, "name")) + (sig.empty() ? "" : " ; " + sig) + " )";
    text = signature + "\n";
    if (const Value* s = d.get("steps"); s && s->is(T::Array)) show_steps(*s, providers, 1, text);
    if (const Value* c = d.get("cleanup"); c && c->is(T::Array) && !c->items.empty()) {
        text += "  Aufräumen\n";
        show_steps(*c, providers, 2, text);
    }
    if (const Value* r = d.get("return"); r && r->is(T::Object) && r->get("value"))
        text += "  Ergebnis (" + (text_of(r, "type").empty() ? "any" : text_of(r, "type")) + "): " + show(*r->get("value")) + "\n";
    Value out = object();
    put(out, "signature", str(signature));
    put(out, "text", str(text));
    Value steps = builder::step_list(d);
    for (auto& e : steps.items)
        if (const Value* st = builder::find_step(d, text_of(&e, "id"))) {
            put(e, "summary", str(show_action(*st, providers)));
            if (const Value* w = st->get("when"); w && !w->is(T::Null)) put(e, "condition", str(show_condition(*w)));
        }
    put(out, "steps", std::move(steps));
    put(out, "sha256", str(definition_hash(d)));
    const Value check = v.value();
    for (const auto& [k, x] : check.members) put(out, k, x);
    return out;
}

}  // namespace gfm::wf
