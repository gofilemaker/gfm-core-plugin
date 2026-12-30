// gFM Core – Workflow Engine: schrittweises Bauen und Ändern einer Definition (siehe workflow.h)
//
// Der Builder ändert nur das JSON. Halbfertige Entwürfe sind erlaubt; geprüft wird mit validate, vor Speichern und Freigabe.
// So lässt sich jede von Hand geschriebene Definition mit denselben Funktionen weiterbearbeiten.
#include <algorithm>

#include "workflow/workflow.h"

namespace gfm::wf::builder {

using T = Value::Type;

namespace {
const char* const kBranches[] = {"then", "else", "steps"};
const char* const kKinds[] = {"call", "calculate", "assign", "if", "forEach", "while", "fail", "return"};

Value& list_at(Value& o, const char* key) {
    Value* l = member(o, key);
    if (!l || !l->is(T::Array)) {
        put(o, key, array());
        l = member(o, key);
    }
    return *l;
}

struct Place {
    Value* list = nullptr;
    size_t index = 0;
};
bool locate(Value& list, const std::string& id, Place& out) {
    if (!list.is(T::Array)) return false;
    for (size_t i = 0; i < list.items.size(); ++i) {
        Value& st = list.items[i];
        if (text_of(&st, "id") == id) {
            out = {&list, i};
            return true;
        }
        for (const char* b : kBranches)
            if (Value* inner = member(st, b); inner && locate(*inner, id, out)) return true;
    }
    return false;
}
Place require_step(Value& def, const std::string& id) {
    Place p;
    for (const char* k : {"steps", "cleanup"})
        if (Value* l = member(def, k); l && locate(*l, id, p)) return p;
    throw Error(err::WorkflowNotFound, "Schritt „" + id + "“ gibt es im Workflow nicht");
}

Place target(Value& def, const Value& position) {
    if (position.is(T::Null) || (position.is(T::String) && position.s.empty())) {
        Value& l = list_at(def, "steps");
        return {&l, l.items.size()};
    }
    const auto clamp = [](Value& l, long long n) -> Place { return {&l, n < 1 ? 0 : std::min(static_cast<size_t>(n - 1), l.items.size())}; };
    if (!position.is(T::Object)) {
        const long long n = position.integer(-1);
        if (n < 1) throw Error(err::InvalidParameter, "Position: Zahl ab 1 oder { \"after\": \"id\" }, { \"before\": \"id\" }, { \"into\": \"id\", \"branch\": \"then\" }");
        return clamp(list_at(def, "steps"), n);
    }
    if (const std::string a = text_of(&position, "after"); !a.empty()) {
        Place p = require_step(def, a);
        ++p.index;
        return p;
    }
    if (const std::string b = text_of(&position, "before"); !b.empty()) return require_step(def, b);
    const Value* index = position.get("index");
    const long long n = index ? index->integer(1) : 1LL << 40;
    if (const std::string into = text_of(&position, "into"); !into.empty()) {
        const Place p = require_step(def, into);
        Value& st = p.list->items[p.index];
        std::string branch = text_of(&position, "branch");
        if (branch.empty()) branch = st.get("if") ? "then" : "steps";
        const bool fits = st.get("if") ? branch == "then" || branch == "else" : (st.get("forEach") || st.get("while")) && branch == "steps";
        if (!fits) throw Error(err::InvalidParameter, "Schritt „" + into + "“ hat keinen Zweig „" + branch + "“");
        return clamp(list_at(st, branch.c_str()), n);
    }
    return clamp(list_at(def, flag_of(&position, "cleanup") ? "cleanup" : "steps"), n);
}

bool id_used(const Value& def, const std::string& id) { return find_step(def, id) != nullptr; }

const Value* find_in(const Value& list, const std::string& id) {
    if (!list.is(T::Array)) return nullptr;
    for (const auto& st : list.items) {
        if (text_of(&st, "id") == id) return &st;
        for (const char* b : kBranches)
            if (const Value* inner = st.get(b))
                if (const Value* f = find_in(*inner, id)) return f;
    }
    return nullptr;
}

void check_step(const Value& st) {
    if (!st.is(T::Object)) throw Error(err::InvalidParameter, "Schritt: JSON-Objekt erwartet, z. B. { \"id\":\"a\", \"call\":{ … } }");
    int kinds = 0;
    for (const char* k : kKinds) kinds += st.get(k) ? 1 : 0;
    if (kinds != 1) throw Error(err::InvalidParameter, "Ein Schritt hat genau eine Art: call, calculate, assign, if, forEach, while, fail oder return");
}

std::string kind_of(const Value& st) {
    for (const char* k : kKinds)
        if (st.get(k)) return k;
    return "";
}

void walk(const Value& list, const std::string& path, const std::string& parent, const std::string& branch, int depth, Value& out) {
    if (!list.is(T::Array)) return;
    for (size_t i = 0; i < list.items.size(); ++i) {
        const Value& st = list.items[i];
        const std::string at = path + "[" + std::to_string(i) + "]", kind = kind_of(st), id = text_of(&st, "id");
        Value e = object();
        put(e, "number", num(static_cast<long long>(out.items.size()) + 1));
        put(e, "id", str(id));
        put(e, "kind", str(kind));
        put(e, "title", str(text_of(&st, "title")));
        if (const Value* c = st.get("call"); c && c->is(T::Object)) {
            put(e, "provider", str(text_of(c, "provider")));
            put(e, "function", str(text_of(c, "function")));
        }
        put(e, "type", str(text_of(&st, "type")));
        put(e, "path", str(at));
        put(e, "parent", str(parent));
        put(e, "branch", str(branch));
        put(e, "depth", num(depth));
        put(e, "position", num(static_cast<long long>(i) + 1));
        put(e, "disabled", boolean(flag_of(&st, "disabled")));
        const Value* w = st.get("when");
        put(e, "conditional", boolean(w && !w->is(T::Null)));
        out.items.push_back(std::move(e));
        for (const char* b : kBranches)
            if (const Value* inner = st.get(b)) walk(*inner, at + "." + b, id, b, depth + 1, out);
    }
}
}  // namespace

Value create(const std::string& name) {
    if (!is_function_name(name)) throw Error(err::WorkflowInvalid, "Der Name „" + name + "“ ist ungültig: Namensraum, Punkt, Funktion, z. B. Custom.PDF.Archive");
    Value d = object();
    put(d, "$schema", str(kSchemaUrl));
    put(d, "format", str(kFormat));
    put(d, "schemaVersion", str(kSchemaVersion));
    put(d, "id", str(new_id()));
    put(d, "name", str(name));
    put(d, "version", str("1.0.0"));
    put(d, "description", str(""));
    put(d, "parameters", array());
    put(d, "steps", array());
    return d;
}

void set_info(Value& def, const Value& info) {
    if (!info.is(T::Object)) throw Error(err::InvalidParameter, "Angaben: JSON-Objekt erwartet, z. B. { \"description\":\"…\", \"version\":\"1.1.0\" }");
    static const char* const kAllowed[] = {"name", "title", "version", "description", "author", "categories", "tags", "requires", "limits", "documentation", "agent"};
    for (const auto& [k, v] : info.members) {
        const std::string& key = k;
        if (key.rfind("x-", 0) != 0 && std::none_of(std::begin(kAllowed), std::end(kAllowed), [&](const char* a) { return key == a; }))
            throw Error(err::InvalidParameter, "„" + key + "“ lässt sich hier nicht setzen (id, format und Schritte haben eigene Funktionen)");
        if (key == "name" && !is_function_name(v.text())) throw Error(err::WorkflowInvalid, "Der Name „" + v.text() + "“ ist ungültig");
        if (v.is(T::Null)) erase(def, key);
        else put(def, key, v);
    }
}

void add_parameter(Value& def, const std::string& name, const std::string& type, const Value& options) {
    if (!is_identifier(name)) throw Error(err::InvalidParameter, "Parametername „" + name + "“ ist ungültig: Buchstaben, Ziffern und _, vorn ein Buchstabe");
    Type t;
    if (!type_from_name(type.empty() ? "text" : type, t)) throw Error(err::InvalidParameter, "Unbekannter Typ „" + type + "“");
    Value p = object();
    put(p, "name", str(name));
    put(p, "type", str(type_name(t)));
    long long position = 0;
    if (options.is(T::Object)) {
        for (const auto& [k, v] : options.members) {
            if (k == "position") position = v.integer(0);
            else if (k != "name" && k != "type" && !v.is(T::Null)) put(p, k, v);
        }
    } else if (!options.is(T::Null)) {
        throw Error(err::InvalidParameter, "Angaben zum Parameter: JSON-Objekt erwartet, z. B. { \"required\":false, \"default\":\"A4\" }");
    }
    Value& list = list_at(def, "parameters");
    const auto it = std::find_if(list.items.begin(), list.items.end(), [&](const Value& x) { return text_of(&x, "name") == name; });
    size_t at = list.items.size();
    if (it != list.items.end()) {  // vorhandener Name: ersetzen
        at = static_cast<size_t>(it - list.items.begin());
        list.items.erase(it);
    }
    if (position > 0) at = std::min(static_cast<size_t>(position - 1), list.items.size());
    list.items.insert(list.items.begin() + static_cast<std::ptrdiff_t>(at), std::move(p));
}

void remove_parameter(Value& def, const std::string& name) {
    Value& list = list_at(def, "parameters");
    const auto it = std::find_if(list.items.begin(), list.items.end(), [&](const Value& x) { return text_of(&x, "name") == name; });
    if (it == list.items.end()) throw Error(err::WorkflowNotFound, "Parameter „" + name + "“ gibt es im Workflow nicht");
    list.items.erase(it);
}

std::string add_step(Value& def, Value step, const Value& position) {
    check_step(step);
    std::string id = text_of(&step, "id");
    if (id.empty()) {
        for (int n = 1; id.empty() || id_used(def, id); ++n) id = "step" + std::to_string(n);
        Value s = object();  // id steht vorn
        put(s, "id", str(id));
        for (auto& [k, v] : step.members)
            if (k != "id") put(s, k, std::move(v));
        step = std::move(s);
    } else if (!is_identifier(id)) {
        throw Error(err::InvalidParameter, "Schritt-ID „" + id + "“ ist ungültig: Buchstaben, Ziffern und _, vorn ein Buchstabe");
    } else if (id_used(def, id)) {
        throw Error(err::WorkflowExists, "Schritt-ID „" + id + "“ ist schon vergeben");
    }
    const Place p = target(def, position);
    p.list->items.insert(p.list->items.begin() + static_cast<std::ptrdiff_t>(p.index), std::move(step));
    return id;
}

void update_step(Value& def, const std::string& id, const Value& changes) {
    if (!changes.is(T::Object)) throw Error(err::InvalidParameter, "Änderungen: JSON-Objekt erwartet; null entfernt eine Angabe");
    const Place p = require_step(def, id);
    Value st = p.list->items[p.index];
    std::string kind;
    for (const char* k : kKinds)
        if (const Value* v = changes.get(k); v && !v->is(T::Null)) kind = k;
    if (!kind.empty())  // neue Art ersetzt die alte
        for (const char* k : kKinds)
            if (kind != k) erase(st, k);
    for (const auto& [k, v] : changes.members) {
        if (k == "id" && v.text() != id) {
            if (!is_identifier(v.text())) throw Error(err::InvalidParameter, "Schritt-ID „" + v.text() + "“ ist ungültig");
            if (id_used(def, v.text())) throw Error(err::WorkflowExists, "Schritt-ID „" + v.text() + "“ ist schon vergeben");
        }
        if (v.is(T::Null)) erase(st, k);
        else put(st, k, v);
    }
    check_step(st);
    p.list->items[p.index] = std::move(st);
}

Value remove_step(Value& def, const std::string& id) {
    const Place p = require_step(def, id);
    Value st = std::move(p.list->items[p.index]);
    p.list->items.erase(p.list->items.begin() + static_cast<std::ptrdiff_t>(p.index));
    return st;
}

void move_step(Value& def, const std::string& id, const Value& position) {
    Value copy = def;  // erst am Ende übernehmen: Eine ungültige Position verliert keinen Schritt
    Value st = remove_step(copy, id);
    if (position.is(T::Object))
        for (const char* k : {"after", "before", "into"})
            if (const std::string t = text_of(&position, k); !t.empty()) {
                Value inner = array();
                inner.items.push_back(st);
                if (find_in(inner, t)) throw Error(err::InvalidParameter, "Ein Schritt lässt sich nicht in sich selbst verschieben");
            }
    if (position.is(T::Number) || position.is(T::String)) {  // Zahl: Platz in derselben Liste
        Place old = require_step(def, id);
        const long long n = position.integer(-1);
        if (n < 1) throw Error(err::InvalidParameter, "Position: Zahl ab 1");
        Value moved = std::move(old.list->items[old.index]);
        old.list->items.erase(old.list->items.begin() + static_cast<std::ptrdiff_t>(old.index));
        const size_t at = std::min(static_cast<size_t>(n - 1), old.list->items.size());
        old.list->items.insert(old.list->items.begin() + static_cast<std::ptrdiff_t>(at), std::move(moved));
        return;
    }
    const Place p = target(copy, position);
    p.list->items.insert(p.list->items.begin() + static_cast<std::ptrdiff_t>(p.index), std::move(st));
    def = std::move(copy);
}

void add_condition(Value& def, const std::string& id, const Value& condition) {
    const Place p = require_step(def, id);
    Value& st = p.list->items[p.index];
    if (condition.is(T::Null)) {
        erase(st, "when");
        return;
    }
    if (!condition.is(T::Object)) throw Error(err::InvalidParameter, "Bedingung: JSON-Objekt erwartet, z. B. { \"op\":\"isNotEmpty\", \"left\":{ \"ref\":\"params.x\" } }");
    put(st, "when", condition);
}

void set_return(Value& def, const Value& expression, const std::string& type) {
    Type t;
    if (!type_from_name(type.empty() ? "any" : type, t)) throw Error(err::InvalidParameter, "Unbekannter Typ „" + type + "“");
    if (expression.is(T::Null)) {
        erase(def, "return");
        return;
    }
    Value r = object();
    put(r, "type", str(type_name(t)));
    put(r, "value", expression);
    put(def, "return", std::move(r));
}

const Value* find_step(const Value& def, const std::string& id) {
    for (const char* k : {"steps", "cleanup"})
        if (const Value* l = def.get(k))
            if (const Value* f = find_in(*l, id)) return f;
    return nullptr;
}

Value step_list(const Value& def) {
    Value out = array();
    if (const Value* s = def.get("steps")) walk(*s, "steps", "", "", 0, out);
    if (const Value* s = def.get("cleanup")) walk(*s, "cleanup", "", "cleanup", 0, out);
    return out;
}

}  // namespace gfm::wf::builder
