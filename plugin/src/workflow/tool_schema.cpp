// gFM Core – Workflow Engine: maschinenlesbare Werkzeugbeschreibung eines Workflows (siehe workflow.h)
//
// Ein KI-Agent oder ein anderes Programm soll eine Komfortfunktion aufrufen können, ohne ihre Schritte zu kennen. Alles hier
// stammt aus der gespeicherten Definition und ihrer Freigabe; eine KI ist dafür nicht nötig. Formate:
//   mcp        Werkzeug nach Model Context Protocol (name, title, description, inputSchema, outputSchema, annotations, _meta)
//   openai     { "type":"function", "function":{ name, description, parameters } } – auch für AI.Chat und AI.Start
//   anthropic  { name, description, input_schema }
// Schritte, Formeln und Namen der benutzten Plugin-Funktionen stehen nie in der Ausgabe.
#include <set>

#include "workflow/workflow.h"

namespace gfm::wf {

using T = Value::Type;

namespace {
constexpr unsigned kMayChange = kWrite | kExecute | kDestructive | kUndeclared;  // in dieser FileMaker-Umgebung
constexpr size_t kOpenAiDescription = 1024;                                      // Obergrenze der Schnittstelle in Zeichen

Value list_of(std::initializer_list<const char*> l) {
    Value a = array();
    for (const char* s : l) a.items.push_back(str(s));
    return a;
}

Value type_schema(Type t) {
    Value s = object();
    const auto text = [&](const char* format, const char* pattern, const char* hint) {
        put(s, "type", str("string"));
        if (*format) put(s, "format", str(format));
        if (*pattern) put(s, "pattern", str(pattern));
        if (*hint) put(s, "description", str(hint));
    };
    switch (t) {
        case Type::Text: text("", "", ""); break;
        case Type::Number: put(s, "type", str("number")); break;
        case Type::Boolean: put(s, "type", str("boolean")); break;
        case Type::Date: text("date", "", "Datum JJJJ-MM-TT"); break;
        case Type::Time: text("", "^[0-9]+:[0-5][0-9](:[0-5][0-9])?$", "Uhrzeit oder Dauer hh:mm:ss"); break;
        case Type::Timestamp: text("", "^[0-9]{4}-[0-9]{2}-[0-9]{2}[ T][0-9]{2}:[0-9]{2}(:[0-9]{2})?$", "Zeitstempel JJJJ-MM-TT hh:mm:ss, Ortszeit"); break;
        case Type::Json: put(s, "type", list_of({"object", "array"})); break;
        case Type::List: {
            Value item = object();
            put(item, "type", str("string"));
            put(s, "type", str("array"));
            put(s, "items", std::move(item));
            break;
        }
        case Type::Container:
            // Ein Sprachmodell kann keine Containerdaten liefern: Die Anwendung setzt den Container für die Kennung ein
            text("", "", "Datei oder Bild. Hier nur die Kennung angeben, die die Anwendung nennt; den Container übergibt sie selbst");
            break;
        default: break;  // any: keine Einschränkung
    }
    return s;
}

// Vorgabe oder Beispiel in der Schreibweise des Schemas; false, wenn sie nicht passt
bool typed_value(const Value& v, Type t, Value& out) {
    if (t == Type::Any || t == Type::Json) {
        out = v;
        return true;
    }
    if (t == Type::Container) return false;
    if (t == Type::List && v.is(T::Array)) {
        out = v;
        return true;
    }
    Datum d;
    try {
        d = convert(literal(v), t, "Wert");
    } catch (const Error&) {
        return false;
    }
    if (d.empty() && t != Type::Text) return false;
    if (t == Type::Number) out = json::parse(d.text);
    else if (t == Type::Boolean) out = boolean(d.text == "1");
    else if (t == Type::List) {
        out = array();
        std::string line;
        for (const char c : d.text + "\n") {
            if (c != '\n' && c != '\r') line += c;
            else if (!line.empty()) out.items.push_back(str(line)), line.clear();
        }
    } else out = str(d.text);
    return true;
}

Type type_of(const Value* o) {
    Type t = Type::Any;
    type_from_name(text_of(o, "type"), t);
    return t;
}

std::string sentence(const std::string& s) { return s.empty() || s.back() == '.' || s.back() == '!' || s.back() == '?' ? s : s + "."; }

// Was das Modell vor dem Aufruf wissen muss, auch in Formaten ohne eigene Angaben zur Wirkung. Die Wirkung steht am Ende und
// bleibt auch dann erhalten, wenn der Text gekürzt werden muss.
std::string description(const Value& d, unsigned effects, size_t max) {
    std::string out = sentence(text_of(&d, "description"));
    const auto add = [&](const std::string& s) {
        if (!s.empty()) out += (out.empty() ? "" : " ") + sentence(s);
    };
    if (out.empty()) add(text_of(&d, "title"));
    if (const Value* a = d.get("agent"); a && a->is(T::Object)) {
        if (const std::string w = text_of(a, "whenToUse"); !w.empty()) add("Verwenden: " + w);
        if (const std::string w = text_of(a, "whenNotToUse"); !w.empty()) add("Nicht verwenden: " + w);
    }
    std::string does;
    const auto effect = [&](unsigned bit, const char* text) {
        if (effects & bit) does += (does.empty() ? "" : ", ") + std::string(text);
    };
    effect(kWrite, "legt Daten oder Dateien an oder ändert sie");
    effect(kDestructive, "kann löschen oder überschreiben");
    effect(kNetwork, "greift auf das Netzwerk zu");
    effect(kExecute, "startet Programme oder Scripts");
    effect(kUndeclared, "ruft Plugin-Funktionen mit nicht angegebener Wirkung auf");
    const std::string tail = does.empty() ? "Wirkung: ändert nichts." : "Wirkung: " + does + ".";
    if (max > 0) {
        const std::u16string u = utf::utf8_to_utf16(out);
        const size_t room = max - utf::utf8_to_utf16(tail).size() - 2;
        if (u.size() > room) {
            size_t n = room;
            if (u[n - 1] >= 0xD800 && u[n - 1] < 0xDC00) --n;  // Ersatzpaare nicht trennen
            out = utf::utf16_to_utf8(u.substr(0, n)) + "…";
        }
    }
    return out + (out.empty() ? "" : " ") + tail;
}
}  // namespace

std::string tool_name(const std::string& name) {
    std::string t = name;
    for (char& c : t)
        if (c == '.') c = '-';  // eindeutig umkehrbar: Workflow-Namen enthalten keinen Bindestrich
    return t.size() <= 64 ? t : t.substr(0, 55) + "-" + sha256_hex(utf::to_lower_ascii(name)).substr(0, 8);
}

ToolInfo tool_info(const Record& r, const std::string& scope, Host& host, const Policy& policy) {
    ToolInfo t;
    t.scope = scope;
    t.origin = r.origin;
    t.released = r.has_release();
    const Value* def = r.released.get("definition");
    const auto block = [&](const char* code, const std::string& message) {
        Value v = object();
        put(v, "code", str(code));
        put(v, "message", str(message));
        t.blockers.items.push_back(std::move(v));
    };
    if (t.released && (!def || definition_hash(*def) != text_of(&r.released, "sha256"))) {
        t.released = false;
        block("changed", "Die freigegebene Fassung wurde nach der Freigabe verändert");
    } else if (!t.released) {
        block("notReleased", "Der Workflow ist noch nicht freigegeben");
    }
    t.definition = def ? *def : r.draft;
    if (const Value* g = r.released.get("grants"); g && t.released) t.grants = effects_from(*g, "grants");

    const Validation v = validate(t.definition, policy, host.core_info());
    t.effects = v.effects;
    // Ohne Einzelheiten: Sie würden Schritte und Funktionen nennen. Workflow.Validate zeigt sie dem Entwickler.
    if (!v.valid()) block("invalid", "Die Prüfung meldet Fehler (Workflow.Validate)");
    if (const unsigned m = v.effects & ~policy.effects) block("policy", "workflow-policy.json erlaubt nicht: " + json::serialize(effects_value(m)));
    if (const unsigned m = v.effects & ~t.grants & policy.effects; m && t.released) block("permission", "Die Freigabe erlaubt nicht: " + json::serialize(effects_value(m)));

    std::map<std::string, std::string> minimum;  // Plugin → höchste verlangte Version
    std::set<std::string> blocked;
    for (const auto& x : reach(t.definition, host.core_info().resolver)) {
        if (!x.released) {
            block("workflowMissing", "Ein benötigter Workflow fehlt oder ist nicht freigegeben: " + x.name);
            continue;
        }
        const Value& d = x.workflow.definition;
        const Value* req = d.get("requires");
        for (const auto& [key, label] : {std::pair<const char*, const char*>{"gfmCore", "gFM Core"}, {"fileMaker", "FileMaker"}}) {
            const std::string want = text_of(req, key), have = host.version(key);
            if (!want.empty() && !have.empty() && compare_versions(have, want) < 0) block("version", std::string(label) + " ab " + want + " nötig (vorhanden: " + have + ")");
        }
        for (const auto& [plugin, version] : required_plugins(d)) {
            std::string& m = minimum[plugin];
            if (compare_versions(version, m) > 0) m = version;
        }
        if (required_plugins(d).empty()) continue;
        for (const auto& m : missing_plugins(d, host.plugins()))
            if (blocked.insert(text_of(&m, "message")).second) block("pluginMissing", text_of(&m, "message"));
    }
    for (const auto& [plugin, version] : minimum) {
        Value p = object();
        put(p, "name", str(plugin));
        if (!version.empty()) put(p, "minVersion", str(version));
        t.plugins.items.push_back(std::move(p));
    }
    return t;
}

Value tool_schema(const ToolInfo& info, const std::string& format) {
    const Value& d = info.definition;
    const std::string f = format.empty() ? "mcp" : utf::to_lower_ascii(format);
    if (f != "mcp" && f != "openai" && f != "anthropic") throw Error(err::InvalidParameter, "format ist mcp, openai oder anthropic");
    const std::string name = text_of(&d, "name");

    Value properties = object(), required = array(), containers = array();
    if (const Value* ps = d.get("parameters"); ps && ps->is(T::Array))
        for (const auto& p : ps->items) {
            const std::string key = text_of(&p, "name");
            const Type t = type_of(&p);
            Value s = type_schema(t);
            std::string text = text_of(&p, "description");
            if (const std::string hint = text_of(&s, "description"); !hint.empty()) text = text.empty() ? hint : sentence(text) + " " + hint;
            erase(s, "description");
            if (!text.empty()) put(s, "description", str(text));
            Value v;
            const Value* def = p.get("default");
            if (def && !def->is(T::Null) && typed_value(*def, t, v)) put(s, "default", v);
            if (const Value* e = p.get("example"); e && typed_value(*e, t, v)) {
                Value l = array();
                l.items.push_back(v);
                put(s, "examples", std::move(l));
            }
            if (flag_of(&p, "required", !def)) required.items.push_back(str(key));
            if (t == Type::Container) containers.items.push_back(str(key));
            put(properties, key, std::move(s));
        }
    Value input = object();
    put(input, "type", str("object"));
    put(input, "properties", std::move(properties));
    put(input, "required", std::move(required));
    put(input, "additionalProperties", boolean(false));

    const std::string text = description(d, info.effects, f == "openai" ? kOpenAiDescription : 0);
    Value out = object();
    if (f == "openai") {
        Value fn = object();
        put(fn, "name", str(tool_name(name)));
        put(fn, "description", str(text));
        put(fn, "parameters", std::move(input));
        put(out, "type", str("function"));
        put(out, "function", std::move(fn));
        return out;
    }
    put(out, "name", str(tool_name(name)));
    if (f == "anthropic") {
        put(out, "description", str(text));
        put(out, "input_schema", std::move(input));
        return out;
    }
    const std::string title = text_of(&d, "title").empty() ? name : text_of(&d, "title");
    put(out, "title", str(title));
    put(out, "description", str(text));
    put(out, "inputSchema", std::move(input));

    // MCP verlangt für strukturierte Ergebnisse ein Objekt: Der Rückgabewert steht unter „result“
    const Value* ret = d.get("return");
    const Type rt = type_of(ret);
    Value result = object(), rp = object(), rr = array();
    put(rp, "result", type_schema(rt));
    if (rt == Type::Container) put(*member(rp, "result"), "description", str("Dateiname; den Container selbst liefert Workflow.Execute an die Anwendung"));
    rr.items.push_back(str("result"));
    put(result, "type", str("object"));
    put(result, "properties", std::move(rp));
    put(result, "required", std::move(rr));
    put(out, "outputSchema", std::move(result));

    // Vorsichtig: false heißt nach MCP „fügt nur hinzu“, das lässt sich für „write“ nicht zusichern. Genau steht es in _meta.
    const bool readOnly = !(info.effects & (kMayChange | kNetwork));
    Value hints = object();
    put(hints, "title", str(title));
    put(hints, "readOnlyHint", boolean(readOnly));
    put(hints, "destructiveHint", boolean((info.effects & kMayChange) != 0));
    put(hints, "idempotentHint", boolean(readOnly));
    put(hints, "openWorldHint", boolean((info.effects & (kNetwork | kExecute | kUndeclared)) != 0));
    put(out, "annotations", std::move(hints));

    Value meta = object();
    put(meta, "function", str(name));  // Name für Workflow.Execute und GFM ( … )
    put(meta, "id", str(text_of(&d, "id")));
    put(meta, "version", str(text_of(&d, "version")));
    put(meta, "sha256", str(definition_hash(d)));
    if (!info.scope.empty()) put(meta, "scope", str(info.scope));
    if (!info.origin.empty()) put(meta, "origin", str(info.origin));
    put(meta, "released", boolean(info.released));
    put(meta, "executable", boolean(info.released && info.blockers.items.empty()));
    put(meta, "blockers", info.blockers);
    put(meta, "effects", effects_value(info.effects));
    Value rights = object();  // Wirkungen, die die Freigabe erlauben muss
    put(rights, "required", effects_value(info.effects));
    put(rights, "granted", effects_value(info.grants));
    put(rights, "missing", effects_value(info.effects & ~info.grants));
    put(meta, "permissions", std::move(rights));
    put(meta, "confirmationRecommended", boolean(!readOnly));  // Empfehlung an die Anwendung: vorher einen Menschen fragen
    Value req = object();
    const Value* r = d.get("requires");
    for (const char* k : {"gfmCore", "fileMaker"})
        if (const std::string x = text_of(r, k); !x.empty()) put(req, k, str(x));
    put(req, "plugins", info.plugins);
    put(meta, "requires", std::move(req));
    put(meta, "returnType", str(type_name(rt)));
    if (!containers.items.empty()) put(meta, "containerParameters", std::move(containers));
    if (const Value* doc = d.get("documentation"); doc && doc->get("examples")) put(meta, "examples", *doc->get("examples"));
    Value wrap = object();
    put(wrap, "de.gofilemaker/workflow", std::move(meta));
    put(out, "_meta", std::move(wrap));
    return out;
}

}  // namespace gfm::wf
