// gFM Core – Workflow Engine: Ausführung (siehe workflow.h)
//
// Ein Lauf hat einen eigenen Rahmen (Parameter, Zwischenergebnisse, offene Ressourcen). Rahmen liegen nur auf dem Stapel des
// aufrufenden Threads: Läufe verschiedener Clients oder Dateien sehen sich nie. Der thread-lokale Stapel erkennt Rekursion auch
// dann, wenn der zweite Aufruf über eine Formel oder ein Fremdplugin zurückkommt.
#include <algorithm>
#include <set>

#include "workflow/workflow.h"

namespace gfm::wf {

using T = Value::Type;

CoreInfo Host::core_info() {
    CoreInfo c;
    c.function = [this](const std::string& f, int& lo, int& hi) { return core_function(f, lo, hi); };
    c.resolver = [this](const std::string& n, Resolved& r) { return resolve(n, r); };
    return c;
}

const PluginInfo* find_plugin(const std::vector<PluginInfo>& installed, const std::string& nameOrId) {
    const std::string n = utf::to_lower_ascii(nameOrId);
    // Der übliche Name weicht vom angemeldeten ab; die Kennung fehlt in Get ( InstalledFMPlugins ) vor FileMaker 19.2.2
    for (const char* also : n == "mbs" ? std::vector<const char*>{"MBSP", "MBS Plug-In"} : n == "baseelements" ? std::vector<const char*>{"GyBE"} : std::vector<const char*>{})
        if (const PluginInfo* p = find_plugin(installed, also)) return p;
    const PluginInfo* off = nullptr;
    for (const auto& p : installed)
        if (utf::to_lower_ascii(p.name) == n || (!p.id.empty() && utf::to_lower_ascii(p.id) == n)) {
            if (p.enabled()) return &p;  // eine abgeschaltete zweite Fassung stört nicht
            off = &p;
        }
    return off;
}

namespace {
void used_providers(const Value& list, std::set<std::string>& out) {
    if (!list.is(T::Array)) return;
    for (const auto& st : list.items) {
        if (flag_of(&st, "disabled")) continue;
        for (const char* k : {"call", "release"})
            if (const Value* c = st.get(k); c && c->is(T::Object)) out.insert(text_of(c, "provider"));
        for (const char* k : {"then", "else", "steps"})
            if (const Value* b = st.get(k)) used_providers(*b, out);
    }
}

// ---- Rahmen ---------------------------------------------------------------------------------------------------------
struct Budget {  // für alle verschachtelten Läufe zusammen
    long long steps = 0, maxSteps = 0, deadline = 0;
};
struct Frame {
    std::string id, name;
    Budget* budget = nullptr;
    bool test = false;
    unsigned testAllow = 0;
};
thread_local std::vector<Frame> tStack;

struct Stop {  // endet den Lauf und alle aufrufenden Läufe; kein onError greift
    Error error;
};
struct StepError : Error {  // nennt den Schritt bereits
    using Error::Error;
};
struct AbortError : StepError {  // Schritt „fail“: endet diesen Workflow, der aufrufende darf ihn abfangen
    using StepError::StepError;
};
struct Done {};  // Schritt „return“

Value error_value(const Error& e) {
    Value v = object();
    put(v, "code", str(e.code));
    put(v, "num", num(e.num));
    put(v, "message", str(e.what()));
    if (!e.detail.empty()) try {
            put(v, "detail", json::parse(e.detail));
        } catch (const Error&) {
        }
    return v;
}

class Run {
public:
    Run(Host& host, const Resolved& wf, const RunOptions& o, const Policy& policy, Budget& budget)
        : host_(host), wf_(wf), def_(wf.definition), options_(o), policy_(policy), budget_(budget), providers_(providers_of(wf.definition)) {
        const Value* l = def_.get("limits");
        maxSteps_ = limit(l, "maxSteps", policy.maxSteps);
        deadline_ = host.now_ms() + limit(l, "maxDurationMs", policy.maxDurationMs);
        allowed_ = o.test ? policy.effects & (kRead | o.testAllow) : wf.grants & policy.effects;
    }

    RunResult execute(const Arguments& args) {
        RunResult out;
        const long long t0 = host_.now_ms();
        report_ = object();
        put(report_, "runId", str(new_id()));
        put(report_, "workflow", str(wf_.name));
        put(report_, "id", str(wf_.id));
        put(report_, "version", str(text_of(&def_, "version")));
        put(report_, "test", boolean(options_.test));
        Value log = array();
        log_ = &log;
        std::shared_ptr<Error> error;
        try {
            prepare();
            bind(args);
            try {
                if (const Value* s = def_.get("steps")) steps(*s);
                if (const Value* r = def_.get("return"); r && r->is(T::Object) && r->get("value")) result_ = expression(*r->get("value"));
            } catch (const Done&) {
            }
            if (const Value* r = def_.get("return"); r && r->is(T::Object)) {
                Type t = Type::Any;
                type_from_name(text_of(r, "type"), t);
                result_ = convert(std::move(result_), t, "Rückgabewert");
            }
            out.ok = true;
        } catch (const Stop& s) {
            error = std::make_shared<Error>(s.error);
            set_error(s.error, "");
            out.fatal = true;
        } catch (const Error& e) {
            error = std::make_shared<Error>(e);
            set_error(e, "");
        }
        clean_up();
        if (options_.test) {
            const unsigned need = static_effects_ & ~kRead;
            put(report_, "effects", effects_value(static_effects_));
            if (need & ~options_.testAllow)
                warn("", "Schritte mit Wirkung (" + names(need & ~options_.testAllow) + ") wurden nicht ausgeführt, nur gemeldet.");
        }
        put(report_, "ok", boolean(out.ok));
        put(report_, "durationMs", num(host_.now_ms() - t0));
        put(report_, "stepsExecuted", num(executed_));
        if (out.ok) put(report_, "result", shown(result_));
        if (error) put(report_, "error", error_value(*error));
        if (omitted_ > 0) put(report_, "stepsOmitted", num(omitted_));
        if (!warnings_.items.empty()) put(report_, "warnings", warnings_);
        put(report_, "steps", std::move(log));
        out.value = out.ok ? std::move(result_) : Datum{};
        out.error = error;
        out.report = std::move(report_);
        host_.log(out.ok ? "info" : "error", "Workflow " + wf_.name + (options_.test ? " (Test)" : "") + ": " +
                                                 (out.ok ? "in Ordnung" : error->code + " " + error->what()) + ", " + std::to_string(executed_) +
                                                 " Schritte, " + std::to_string(host_.now_ms() - t0) + " ms");
        return out;
    }

private:
    static long long limit(const Value* l, const char* key, long long max) {
        const Value* v = l ? l->get(key) : nullptr;
        const long long n = v ? v->integer(max) : max;
        return n < 1 ? max : std::min(n, max);
    }
    static std::string names(unsigned e) {
        std::string s;
        for (const auto& n : effect_names(e)) s += (s.empty() ? "" : ", ") + n;
        return s;
    }
    void warn(const std::string& step, const std::string& message) {
        Value v = object();
        if (!step.empty()) put(v, "step", str(step));
        put(v, "message", str(message));
        warnings_.items.push_back(std::move(v));
    }
    Value shown(const Datum& d) const {  // ohne Freigabe der Werte nur Typ und Größe
        if (options_.values || options_.test) return datum_value(d, 500);
        Value v = object();
        put(v, "type", str(type_name(d.type)));
        if (d.type == Type::Container) put(v, "bytes", num(d.bytes));
        else put(v, "characters", num(static_cast<long long>(utf::utf8_to_utf16(d.text).size())));
        return v;
    }

    // Alles, was sich vor dem ersten Schritt klären lässt, wird vorher geklärt: Kein Workflow bricht auf halbem Weg ab,
    // weil ein Plugin fehlt oder eine Wirkung nicht freigegeben ist.
    void prepare() {
        const Validation v = validate(def_, policy_, host_.core_info());
        require_valid(v, wf_.name);
        static_effects_ = v.effects;
        if (!options_.test && (v.effects & ~allowed_)) {
            const unsigned policy = v.effects & ~policy_.effects;
            throw Stop{Error(err::WorkflowPermission,
                             "Der Workflow „" + wf_.name + "“ braucht die Wirkung " + names(v.effects & ~allowed_) +
                                 (policy ? "; workflow-policy.json erlaubt sie nicht" : "; die Freigabe erlaubt sie nicht"),
                             json::object({{"missing", json::serialize(effects_value(v.effects & ~allowed_))}}))};
        }
        const Value* req = def_.get("requires");
        for (const auto& [key, label] : {std::pair<const char*, const char*>{"gfmCore", "gFM Core"}, {"fileMaker", "FileMaker"}}) {
            const std::string want = text_of(req, key), have = host_.version(key);
            if (!want.empty() && !have.empty() && compare_versions(have, want) < 0)
                throw Error(err::WorkflowPluginMissing, "Der Workflow „" + wf_.name + "“ braucht " + label + " ab " + want + " (vorhanden: " + have + ")");
        }
        // Auch die Plugins verschachtelter Workflows, sonst fiele das Fehlen erst nach den ersten Schritten auf
        std::vector<Value> missing;
        std::set<std::string> known;
        const auto all = tStack.size() > 1 ? std::vector<Reached>{} : reach(def_, host_.core_info().resolver);
        const auto look = [&](const Value& d, bool own) {
            if (required_plugins(d).empty()) return;
            for (auto& m : missing_plugins(d, host_.plugins())) {
                if (own) missing_.insert(text_of(&m, "provider"));
                if (known.insert(utf::to_lower_ascii(text_of(&m, "plugin"))).second) missing.push_back(std::move(m));
            }
        };
        look(def_, true);
        for (size_t i = 1; i < all.size(); ++i)
            if (all[i].released) look(all[i].workflow.definition, false);
        if (missing.empty()) return;
        std::string text;
        Value list = array();
        for (const auto& m : missing) {
            text += (text.empty() ? "" : "; ") + text_of(&m, "message");
            list.items.push_back(m);
        }
        if (options_.test) return warn("", text + ". Die Schritte dieses Plugins werden im Test nicht ausgeführt.");
        throw Error(err::WorkflowPluginMissing, "Der Workflow „" + wf_.name + "“ kann nicht laufen: " + text, json::object({{"plugins", json::serialize(list)}}));
    }

    void bind(const Arguments& args) {
        static const std::vector<Value> kNone;
        const Value* ps = def_.get("parameters");
        const auto& list = ps && ps->is(T::Array) ? ps->items : kNone;
        std::map<std::string, const Datum*> given;
        size_t position = 0;
        for (const auto& [name, value] : args) {
            std::string key = name;
            if (key.empty()) {
                if (position >= list.size())
                    throw Error(err::WorkflowParameter, "Zu viele Parameter: „" + wf_.name + "“ hat " + std::to_string(list.size()));
                const Value& p = list[position++];
                // Der Reihe nach übergeben heißt leer „ausgelassen“ wie bei den Funktionen von gFM Core: Es gilt der
                // Standardwert. Wer ausdrücklich leer übergeben will, nennt den Namen (JSON oder Name ; Wert).
                if (value.empty() && p.get("default")) continue;
                key = text_of(&p, "name");
            }
            if (std::none_of(list.begin(), list.end(), [&](const Value& p) { return text_of(&p, "name") == key; }))
                throw Error(err::WorkflowParameter, "„" + wf_.name + "“ hat keinen Parameter „" + key + "“", json::object({{"parameter", json::quote(key)}}));
            if (!given.emplace(key, &value).second)
                throw Error(err::WorkflowParameter, "Parameter „" + key + "“ ist doppelt angegeben", json::object({{"parameter", json::quote(key)}}));
        }
        for (const auto& p : list) {
            const std::string name = text_of(&p, "name");
            Type t = Type::Any;
            type_from_name(text_of(&p, "type"), t);
            const Value* d = p.get("default");
            const auto it = given.find(name);
            const bool empty = it == given.end() || it->second->empty();
            if (empty && flag_of(&p, "required", !d))
                throw Error(err::WorkflowParameter, "Pflichtparameter „" + name + "“ fehlt oder ist leer", json::object({{"parameter", json::quote(name)}}));
            try {
                params_[name] = it != given.end() ? convert(*it->second, t, "Parameter „" + name + "“") : d ? convert(literal(*d), t, "Standardwert „" + name + "“") : Datum{t, "", nullptr, 0};
            } catch (const Error& e) {
                throw Error(err::WorkflowParameter, e.what(), json::object({{"parameter", json::quote(name)}}));
            }
        }
    }

    void tick() {
        ++executed_;
        const long long now = host_.now_ms();
        if (cleaning_) {
            if (executed_ - cleaningFrom_ > 1000 || now > cleanDeadline_) throw Stop{Error(err::WorkflowLimit, "Das Aufräumen dauert zu lange")};
            return;
        }
        if (executed_ > maxSteps_ || ++budget_.steps > budget_.maxSteps)
            throw Stop{Error(err::WorkflowLimit, "Höchstzahl der Schritte erreicht (" + std::to_string(std::min(maxSteps_, budget_.maxSteps)) + ")")};
        if (now > deadline_ || now > budget_.deadline) throw Stop{Error(err::WorkflowLimit, "Höchstdauer überschritten")};
    }

    Datum lookup(const std::string& ref) const {
        const size_t dot = ref.find('.');
        const std::string root = ref.substr(0, dot), key = dot == std::string::npos ? "" : ref.substr(dot + 1);
        if (root == "params" || root == "steps") {
            const auto& m = root == "params" ? params_ : values_;
            const auto it = m.find(key);
            return it == m.end() ? Datum{} : it->second;
        }
        if (root == "loop" && !loops_.empty()) return key == "index" ? Datum{Type::Number, std::to_string(loops_.back().index), nullptr, 0} : loops_.back().item;
        if (root == "error") return Datum::of(key == "code" ? error_.code : key == "step" ? error_.step : error_.message);
        throw Error(err::WorkflowInvalid, "Unbekannter Verweis „" + ref + "“");
    }

    Datum expression(const Value& e) {
        if (!e.is(T::Object)) return literal(e);
        Datum d;
        if (const Value* r = e.get("ref")) d = lookup(r->text());
        else if (const Value* t = e.get("template")) {
            std::string s;
            for (const auto& p : parse_template(t->text())) s += p.ref.empty() ? p.code : convert(lookup(p.ref), Type::Text, "Platzhalter {" + p.ref + "}").text;
            d = Datum::of(s);
        } else if (const Value* v = e.get("value")) d = literal(*v);
        Type t = Type::Any;
        type_from_name(text_of(&e, "type"), t);
        return convert(std::move(d), t, "Wert");
    }

    bool condition(const Value& c) {
        if (const Value* l = c.get("and")) return std::all_of(l->items.begin(), l->items.end(), [this](const Value& i) { return condition(i); });
        if (const Value* l = c.get("or")) return std::any_of(l->items.begin(), l->items.end(), [this](const Value& i) { return condition(i); });
        if (const Value* n = c.get("not")) return !condition(*n);
        const Value* r = c.get("right");
        return compare_condition(text_of(&c, "op"), expression(*c.get("left")), r ? expression(*r) : Datum{}, flag_of(&c, "ignoreCase"));
    }

    // FileMaker liefert „?“, wenn eine Berechnung scheitert. Enthält schon ein Eingangswert ein Fragezeichen, ist das kein Fehler.
    static void check_native(const Datum& r, const std::vector<Datum>& values, const std::string& what) {
        if (r.type == Type::Container || r.text != "?") return;
        if (std::any_of(values.begin(), values.end(), [](const Datum& d) { return d.type != Type::Container && d.text.find('?') != std::string::npos; })) return;
        throw Error(err::WorkflowStep, what + " liefert „?“: Werte passen nicht zur Funktion");
    }

    Datum formula(const Value& body) {
        const Formula f = parse_formula(body.is(T::Object) ? text_of(&body, "formula") : body.text());
        std::string code;
        std::vector<Datum> values;
        for (const auto& p : f.pieces) {
            if (!p.code.empty()) {
                code += p.code;
                continue;
            }
            code += " " + host_.value_ref(values.size()) + " ";
            values.push_back(p.ref.empty() ? Datum{Type::Number, p.number, nullptr, 0} : lookup(p.ref));
        }
        Datum r = host_.evaluate(code, values);
        if (code.find('?') == std::string::npos) check_native(r, values, "Die Formel");
        return r;
    }

    struct Prepared {  // Aufruf mit festgehaltenen Argumenten
        const Provider* provider = nullptr;
        std::string function;
        std::vector<Datum> values;
        std::vector<std::string> constants;  // je Argument: Konstante statt Wert
        Arguments named;
        unsigned effects = 0;
        std::string step;
    };
    Prepared prepare_call(const Value& c, const std::string& step) {
        Prepared p;
        p.step = step;
        p.provider = find_provider(providers_, text_of(&c, "provider"));
        if (!p.provider) throw Error(err::WorkflowInvalid, "Unbekannter Anbieter „" + text_of(&c, "provider") + "“");
        p.function = text_of(&c, "function");
        if (const Value* a = c.get("arguments")) {
            for (const auto& i : a->items) {
                const Value* k = i.is(T::Object) ? i.get("constant") : nullptr;
                p.constants.push_back(k ? k->text() : "");
                p.values.push_back(k ? Datum{} : expression(i));
            }
            for (const auto& [k, v] : a->members) p.named.emplace_back(k, expression(v));
        }
        using S = Provider::Style;
        switch (p.provider->style) {
            case S::Native: p.effects = native_function(p.function) ? native_function(p.function)->effects : kUndeclared; break;
            case S::Core: p.effects = core_effect(p.function, p.values.size()).effects; break;
            case S::Workflow: break;  // der verschachtelte Lauf prüft selbst
            default: p.effects = c.get("effects") ? effects_from(*c.get("effects"), "effects") : static_cast<unsigned>(kUndeclared);
        }
        return p;
    }
    bool simulate(const Prepared& p) const {
        if (!options_.test) return false;
        Resolved r;
        if (p.provider->style == Provider::Style::Workflow) return !host_.resolve(p.function, r);
        return (p.effects & ~(kRead | options_.testAllow)) || missing_.count(p.provider->id);
    }

    Datum invoke(const Prepared& p, Value* entry) {
        if (p.effects & ~allowed_) throw Stop{Error(err::WorkflowPermission, p.function + " braucht die Wirkung " + names(p.effects & ~allowed_))};
        using S = Provider::Style;
        if (p.provider->style == S::Core) return host_.call_core(p.function, p.values);
        if (p.provider->style == S::Workflow) return nested(p, entry);
        std::string args;
        std::vector<Datum> values;
        for (size_t i = 0; i < p.values.size(); ++i) {
            args += args.empty() ? "" : " ; ";
            if (!p.constants[i].empty()) args += p.constants[i];
            else {
                args += host_.value_ref(values.size());
                values.push_back(p.values[i]);
            }
        }
        if (p.provider->style == S::Native) {
            const std::string name = native_function(p.function)->name;
            Datum r = host_.evaluate(args.empty() ? name : name + " ( " + args + " )", values);
            check_native(r, values, name);
            return r;
        }
        const bool dispatcher = p.provider->style == S::Dispatcher;
        const std::string expr = dispatcher ? p.provider->function + " ( " + fm_string_literal(p.function) + (args.empty() ? "" : " ; " + args) + " )"
                                            : args.empty() ? p.function : p.function + " ( " + args + " )";
        Datum r = host_.evaluate(expr, values);
        if (r.type != Type::Container) {
            for (const auto& prefix : p.provider->errorPrefixes)
                if (!prefix.empty() && r.text.rfind(prefix, 0) == 0) throw Error(err::WorkflowStep, r.text, json::object({{"provider", json::quote(p.provider->id)}, {"function", json::quote(p.function)}}));
        }
        if (!p.provider->errorCheck.empty()) {
            Datum state;
            try {
                state = host_.evaluate(p.provider->errorCheck, {});
            } catch (const Error& e) {
                // Die Abfrage selbst fehlt, z. B. weil das Plugin unter dieser FileMaker-Version nur einen Teil seiner Funktionen
                // anmeldet: Das Ergebnis gilt, aber der Lauf sagt, dass ein Fehler des Plugins unbemerkt bliebe.
                const std::string fm = e.detail;
                if (fm.find("102") == std::string::npos && fm.find("1208") == std::string::npos && fm.find("1224") == std::string::npos) throw;
                if (uncheckable_.insert(p.provider->id).second)
                    warn("", "Fehler von " + p.provider->plugin + " lassen sich nicht erkennen: Die Funktion " + p.provider->errorCheck + " gibt es hier nicht.");
                return r;
            }
            const auto& ok = p.provider->errorOk;
            if (std::find(ok.begin(), ok.end(), state.text) == ok.end())
                throw Error(err::WorkflowStep, p.function + " meldet Fehler " + state.text,
                            json::object({{"provider", json::quote(p.provider->id)}, {"function", json::quote(p.function)}, {"pluginError", json::quote(state.text)}}));
        }
        return r;
    }

    Datum nested(const Prepared& p, Value* entry) {
        Resolved r;
        if (!host_.resolve(p.function, r)) throw Error(err::WorkflowNotReleased, "Der Workflow „" + p.function + "“ ist nicht freigegeben vorhanden");
        if (!options_.test && (r.grants & ~allowed_))
            throw Stop{Error(err::WorkflowPermission, "„" + p.function + "“ hat inzwischen mehr Wirkung als freigegeben: " + names(r.grants & ~allowed_))};
        Arguments args = p.named;
        for (const auto& v : p.values) args.emplace_back("", v);
        RunResult x = wf::run(host_, r, args, options_, policy_);
        if (entry) put(*entry, "run", x.report);
        if (x.ok) return std::move(x.value);
        if (x.fatal) throw Stop{*x.error};
        throw Error(*x.error);
    }

    // ---- Schritte ----
    Value& add_entry(const Value& st, const std::string& id, const std::string& kind) {
        static thread_local Value waste;
        if (log_->items.size() >= 500) {  // lange Wiederholungen: nur zählen
            ++omitted_;
            waste = object();
            return waste;
        }
        Value v = object();
        put(v, "id", str(id));
        if (const std::string t = text_of(&st, "title"); !t.empty()) put(v, "title", str(t));
        put(v, "kind", str(kind));
        if (cleaning_) put(v, "cleanup", boolean(true));
        if (!loops_.empty()) put(v, "iteration", num(loops_.back().index));
        log_->items.push_back(std::move(v));
        return log_->items.back();
    }
    static std::string kind_of(const Value& st) {
        for (const char* k : {"call", "calculate", "assign", "if", "forEach", "while", "fail", "return"})
            if (st.get(k)) return k;
        return "";
    }
    void set_error(const Error& e, const std::string& id) {
        std::string step = id, code = e.code, message = e.what();
        if (dynamic_cast<const StepError*>(&e)) try {
                const Value d = json::parse(e.detail);
                step = text_of(&d, "step");
                if (const Value* c = d.get("cause")) code = text_of(c, "code"), message = text_of(c, "message");
            } catch (const Error&) {
            }
        error_ = {code, message, step};
    }

    void steps(const Value& list) {
        for (const auto& st : list.items) step(st);
    }

    void step(const Value& st) {
        const std::string id = text_of(&st, "id"), kind = kind_of(st);
        if (flag_of(&st, "disabled")) return;
        tick();
        const long long t0 = host_.now_ms();
        // Verschachtelte Blöcke hängen ihre Einträge hinten an: den eigenen Eintrag nur über seine Nummer ansprechen
        add_entry(st, id, kind);
        const size_t at = log_->items.size() - 1;
        const bool logged = !log_->items.empty() && text_of(&log_->items[at], "id") == id && !log_->items[at].get("status");
        Value local = object();
        const auto finish = [&](const char* status) {
            put(local, "status", str(status));
            put(local, "durationMs", num(host_.now_ms() - t0));
            if (logged)
                for (auto& [k, v] : local.members) put(log_->items[at], k, std::move(v));
        };
        const bool block = kind == "if" || kind == "forEach" || kind == "while";
        const char* status = "ok";
        try {
            if (const Value* w = st.get("when"); w && !w->is(T::Null) && !condition(*w)) {
                values_.erase(id);
                return finish("skipped");
            }
            Datum d = perform(st, id, kind, local, status);
            Type t = Type::Any;
            type_from_name(text_of(&st, "type"), t);
            d = convert(std::move(d), t, "Ergebnis");
            put(local, "value", shown(d));
            const bool done = kind == "return";
            if (done) result_ = d;
            values_[id] = std::move(d);
            finish(status);
            if (done) throw Done{};
        } catch (const Stop& s) {
            put(local, "error", error_value(s.error));
            finish("failed");
            throw;
        } catch (const Error& e) {
            const bool named = dynamic_cast<const StepError*>(&e) != nullptr;
            const Value* on = st.get("onError");
            const bool aborted = dynamic_cast<const AbortError*>(&e) != nullptr;
            const bool caught = on && !on->is(T::Null) && !(on->is(T::String) && on->s == "stop") && !aborted;
            if (!(block && named)) put(local, "error", error_value(e));
            if (caught) {
                set_error(e, id);
                Datum d;
                if (on->is(T::Object)) d = expression(*on->get("value"));
                put(local, "value", shown(d));
                values_[id] = std::move(d);
                return finish(on->is(T::Object) ? "replaced" : "continued");
            }
            finish("failed");
            if (named) throw;
            Value cause = error_value(e), detail = object();
            put(detail, "step", str(id));
            if (const std::string ti = text_of(&st, "title"); !ti.empty()) put(detail, "title", str(ti));
            put(detail, "cause", cause);
            throw StepError(err::WorkflowStep, "Schritt „" + id + "“: " + e.what(), json::serialize(detail));
        }
    }

    Datum perform(const Value& st, const std::string& id, const std::string& kind, Value& local, const char*& status) {
        const Value& body = *st.get(kind);
        if (kind == "call") {
            const Prepared p = prepare_call(body, id);
            put(local, "provider", str(p.provider->id));
            put(local, "function", str(p.function));
            if (simulate(p)) {
                status = "simulated";
                const Value* t = st.get("test");
                const Value* r = t ? t->get("result") : nullptr;
                warn(id, p.function + (missing_.count(p.provider->id) ? " nicht ausgeführt (Plugin fehlt)" : p.effects == 0 ? " nicht ausgeführt (nicht freigegeben vorhanden)" : " nicht ausgeführt (Wirkung: " + names(p.effects & ~kRead) + ")") +
                             (r ? "; Ergebnis aus test.result" : "; Ergebnis leer, weil test.result fehlt"));
                return r ? expression(*r) : Datum{};
            }
            Datum d = invoke(p, &local);
            if (const Value* r = st.get("release"); r && r->is(T::Object)) {
                // Argumente sofort festhalten: Das Freigeben braucht den Wert von jetzt, nicht den der nächsten Runde
                values_[id] = d;
                releases_.push_back(prepare_call(*r, id));
            }
            return d;
        }
        if (kind == "calculate") return formula(body);
        if (kind == "assign" || kind == "return") return expression(body);
        if (kind == "fail") {
            const std::string reason = text_of(&body, "code");
            throw AbortError(err::WorkflowAborted, convert(expression(*body.get("message")), Type::Text, "Meldung").text,
                        json::object({{"step", json::quote(id)}, {"reason", json::quote(reason)}}));
        }
        if (kind == "if") {
            const bool yes = condition(body);
            put(local, "branch", str(yes ? "then" : "else"));
            if (const Value* b = st.get(yes ? "then" : "else"); b && b->is(T::Array)) steps(*b);
            return {Type::Boolean, yes ? "1" : "0", nullptr, 0};
        }
        return loop(st, kind, body);
    }

    Datum loop(const Value& st, const std::string& kind, const Value& body) {
        const Value* m = st.get("maxIterations");
        const long long max = m ? m->integer(maxSteps_) : maxSteps_;
        std::vector<Datum> items;
        const bool each = kind == "forEach";
        if (each) {
            const Datum d = expression(body);
            if (d.type == Type::Container) throw Error(err::WorkflowValue, "forEach braucht eine Liste oder ein JSON-Array, keinen Container");
            size_t i = d.text.find_first_not_of(" \t\r\n");
            if (d.type != Type::List && i != std::string::npos && d.text[i] == '[') {
                for (const auto& v : json::parse(d.text).items) items.push_back(literal(v));
            } else if (d.type == Type::Json && i != std::string::npos) {
                throw Error(err::WorkflowValue, "forEach braucht ein JSON-Array");
            } else {
                std::string line;
                for (const char c : d.text + "\n") {
                    if (c != '\n' && c != '\r') line += c;
                    else if (!line.empty()) items.push_back(Datum::of(line)), line.clear();
                }
            }
            if (static_cast<long long>(items.size()) > max)
                throw Stop{Error(err::WorkflowLimit, "Die Liste hat " + std::to_string(items.size()) + " Einträge, erlaubt sind " + std::to_string(max))};
        }
        const Value* collect = st.get("collect");
        Value list = array();
        std::string lines;
        loops_.push_back({});
        struct Pop {
            std::vector<Loop>& l;
            ~Pop() { l.pop_back(); }
        } pop{loops_};
        long long n = 0;
        for (;; ++n) {
            if (each && n >= static_cast<long long>(items.size())) break;
            loops_.back() = {each ? items[static_cast<size_t>(n)] : Datum{}, n + 1};
            if (!each) {
                if (!condition(body)) break;
                if (n >= max) throw Stop{Error(err::WorkflowLimit, "Die Wiederholung endet nach " + std::to_string(max) + " Runden nicht")};
            }
            const size_t mark = releases_.size();
            if (const Value* b = st.get("steps")) steps(*b);
            if (collect) {
                const Datum d = expression(*collect);
                if (d.type == Type::Container) throw Error(err::WorkflowValue, "collect sammelt Text, Zahlen und JSON, keine Container");
                lines += as_text(d) + "\r";
                if (d.type == Type::Json && !d.text.empty()) list.items.push_back(json::parse(d.text));
                else if (d.type == Type::Boolean) list.items.push_back(boolean(d.text == "1"));
                else if (d.type == Type::Number && !d.text.empty()) list.items.push_back(json::parse(d.text));
                else list.items.push_back(str(d.text));
            }
            release_down_to(mark);  // Ressourcen einer Runde leben nicht länger als die Runde
        }
        if (!collect) return {Type::Number, std::to_string(n), nullptr, 0};
        if (text_of(&st, "type") == "list") return {Type::List, lines.empty() ? lines : lines.substr(0, lines.size() - 1), nullptr, 0};
        return {Type::Json, json::serialize(list), nullptr, 0};
    }

    void release_down_to(size_t mark) {
        while (releases_.size() > mark) {
            const Prepared p = std::move(releases_.back());
            releases_.pop_back();
            if (simulate(p)) continue;
            Value e = object();
            put(e, "id", str(p.step));
            put(e, "kind", str("release"));
            put(e, "function", str(p.function));
            try {
                invoke(p, nullptr);
                put(e, "status", str("ok"));
            } catch (const Stop& s) {
                released_badly(p, s.error, e);
            } catch (const Error& x) {
                released_badly(p, x, e);
            }
            if (log_->items.size() < 500) log_->items.push_back(std::move(e));
            else ++omitted_;
        }
    }
    void released_badly(const Prepared& p, const Error& x, Value& e) {
        put(e, "status", str("failed"));
        put(e, "error", error_value(x));
        warn(p.step, "Freigeben mit " + p.function + " fehlgeschlagen: " + x.what());
    }

    void clean_up() {
        cleaning_ = true;
        cleaningFrom_ = executed_;
        cleanDeadline_ = host_.now_ms() + 30000;
        loops_.clear();
        release_down_to(0);
        const Datum keep = result_;
        if (const Value* c = def_.get("cleanup"); c && c->is(T::Array) && prepared_ok())
            for (const auto& st : c->items) try {
                    step(st);
                } catch (const Stop& s) {
                    warn(text_of(&st, "id"), std::string("Aufräumen abgebrochen: ") + s.error.what());
                    break;
                } catch (const Error& e) {
                    warn(text_of(&st, "id"), std::string("Aufräumen: ") + e.what());
                } catch (const Done&) {
                }
        release_down_to(0);
        result_ = keep;
    }
    bool prepared_ok() const { return executed_ > 0; }  // ohne einen einzigen Schritt gibt es nichts aufzuräumen

    struct Loop {
        Datum item;
        long long index = 0;
    };
    struct ErrorState {
        std::string code, message, step;
    };

    Host& host_;
    const Resolved& wf_;
    const Value& def_;
    const RunOptions& options_;
    const Policy& policy_;
    Budget& budget_;
    std::set<std::string> uncheckable_;  // Anbieter ohne erreichbare Fehlerabfrage, je Lauf einmal gemeldet
    std::vector<Provider> providers_;
    unsigned allowed_ = 0, static_effects_ = 0;
    std::set<std::string> missing_;  // Anbieter, deren Plugin im Test fehlt
    std::map<std::string, Datum> params_, values_;
    std::vector<Loop> loops_;
    std::vector<Prepared> releases_;
    ErrorState error_;
    Datum result_;
    Value report_, warnings_ = array();
    Value* log_ = nullptr;
    long long executed_ = 0, omitted_ = 0, maxSteps_ = 0, deadline_ = 0, cleaningFrom_ = 0, cleanDeadline_ = 0;
    bool cleaning_ = false;
};
}  // namespace

std::map<std::string, std::string> required_plugins(const Value& definition) {
    std::map<std::string, std::string> out;
    const auto providers = providers_of(definition);
    std::set<std::string> used;
    for (const char* k : {"steps", "cleanup"})
        if (const Value* l = definition.get(k)) used_providers(*l, used);
    std::map<std::string, std::string> minimum;
    if (const Value* r = definition.get("requires"))
        if (const Value* l = r->get("plugins"); l && l->is(T::Array))
            for (const auto& p : l->items) used.insert(text_of(&p, "id")), minimum[text_of(&p, "id")] = text_of(&p, "minVersion");
    for (const auto& id : used)
        if (const Provider* p = find_provider(providers, id); p && !p->plugin.empty()) {
            std::string& m = out[p->plugin];
            if (compare_versions(minimum[id], m) > 0) m = minimum[id];
        }
    return out;
}

std::vector<Value> missing_plugins(const Value& definition, const std::vector<PluginInfo>& installed) {
    std::vector<Value> out;
    const auto providers = providers_of(definition);
    std::set<std::string> used;
    if (const Value* s = definition.get("steps")) used_providers(*s, used);
    if (const Value* s = definition.get("cleanup")) used_providers(*s, used);
    std::map<std::string, std::string> minimum;
    if (const Value* r = definition.get("requires"))
        if (const Value* l = r->get("plugins"); l && l->is(T::Array))
            for (const auto& p : l->items) {
                used.insert(text_of(&p, "id"));
                minimum[text_of(&p, "id")] = text_of(&p, "minVersion");
            }
    for (const auto& id : used) {
        const Provider* p = find_provider(providers, id);
        if (!p || p->plugin.empty()) continue;
        const PluginInfo* i = find_plugin(installed, p->plugin);
        const std::string min = minimum[id];
        std::string reason, message;
        if (!i) reason = "missing", message = "Das Plugin " + p->plugin + " ist nicht installiert";
        else if (!i->enabled()) reason = "disabled", message = "Das Plugin " + p->plugin + " ist nicht aktiviert";
        else if (!min.empty() && compare_versions(i->version, min) < 0) reason = "outdated", message = "Das Plugin " + p->plugin + " " + i->version + " ist zu alt (nötig: " + min + ")";
        else continue;
        Value v = object();
        put(v, "provider", str(id));
        put(v, "plugin", str(p->plugin));
        put(v, "reason", str(reason));
        put(v, "installedVersion", str(i ? i->version : ""));
        put(v, "minVersion", str(min));
        put(v, "message", str(message));
        out.push_back(std::move(v));
    }
    return out;
}

bool running() { return !tStack.empty(); }

RunResult run(Host& host, const Resolved& wf, const Arguments& args, const RunOptions& options, const Policy& policy) {
    const DecimalChar decimal(host.decimal());
    Budget own;
    Budget* budget = &own;
    RunOptions o = options;
    std::shared_ptr<Error> refused;
    if (tStack.empty()) {
        own.maxSteps = policy.maxSteps;
        own.deadline = host.now_ms() + policy.maxDurationMs;
    } else {
        budget = tStack.back().budget;
        // Im Test bleibt auch ein Aufruf über Umwege ein Test
        if (tStack.back().test) o.test = true, o.testAllow = tStack.back().testAllow;
        const std::string name = utf::to_lower_ascii(wf.name);
        for (const auto& f : tStack)
            if (f.id == wf.id || utf::to_lower_ascii(f.name) == name) {
                std::string path;
                for (const auto& x : tStack) path += x.name + " → ";
                refused = std::make_shared<Error>(err::WorkflowRecursion, "Rekursion: " + path + wf.name);
                break;
            }
        if (!refused && static_cast<int>(tStack.size()) >= policy.maxDepth)
            refused = std::make_shared<Error>(err::WorkflowRecursion, "Zu tief verschachtelt (höchstens " + std::to_string(policy.maxDepth) + " Ebenen)");
    }
    if (refused) {
        RunResult r;
        r.fatal = true;
        r.error = refused;
        r.report = object();
        put(r.report, "workflow", str(wf.name));
        put(r.report, "ok", boolean(false));
        put(r.report, "error", error_value(*refused));
        return r;
    }
    struct Guard {
        ~Guard() { tStack.pop_back(); }
    };
    tStack.push_back({wf.id, wf.name, budget, o.test, o.testAllow});
    Guard guard;
    return Run(host, wf, o, policy, *budget).execute(args);
}

}  // namespace gfm::wf
