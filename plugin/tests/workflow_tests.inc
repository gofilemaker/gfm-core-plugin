// gFM Core – Unit-Tests der Workflow Engine (0.20.0), eingebunden in unit_tests.cpp
// SDK-freier Teil (plugin/src/workflow); der Host ist nachgebaut: Er rechnet einfache Ausdrücke und stellt erfundene
// Plugins bereit. Nur synthetische Daten. Die Anbindung an FileMaker prüft tools/workflow-test.py.

namespace wftest {

using namespace gfm::wf;
using gfm::Error;
using gfm::json::parse;
using gfm::json::serialize;

struct Blob : Native {
    std::string bytes;
    explicit Blob(std::string b) : bytes(std::move(b)) {}
};
Datum container(const std::string& name, const std::string& bytes) {
    return {Type::Container, name, std::make_shared<Blob>(bytes), static_cast<long long>(bytes.size())};
}

class FakeHost : public Host {
public:
    using Fn = std::function<Datum(const std::vector<Datum>&)>;
    std::map<std::string, Fn> functions;  // "Upper", "ACME:Doc.Open", "XY_Echo", "gfm:Text.X"
    std::vector<PluginInfo> installed{{"ACME", "ACME", "2.4.0.01", "Enabled", "", ""}, {"XyTools", "XyTl", "1.10", "Enabled", "", ""}, {"Aus", "AusX", "1.0", "Disabled", "", ""}};
    Registry* registry = nullptr;
    long long clock = 0, step = 1;
    std::vector<std::string> calls;   // Reihenfolge aller Funktionsaufrufe
    std::vector<std::string> expressions, logs;
    std::string core = "0.20.0", fm = "21.0.1";

    FakeHost() {
        functions["Upper"] = [](const std::vector<Datum>& a) {
            std::string s = a.at(0).text;
            for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            return Datum::of(s);
        };
        functions["Length"] = [](const std::vector<Datum>& a) { return Datum{Type::Number, std::to_string(a.at(0).text.size()), nullptr, 0}; };
        functions["Round"] = [](const std::vector<Datum>& a) { return a.at(0); };
        functions["GetAsNumber"] = [](const std::vector<Datum>&) { return Datum::of("?"); };
        functions["Get"] = [](const std::vector<Datum>& a) { return Datum::of("Get:" + a.at(0).text); };
        functions["ACME:Echo"] = [](const std::vector<Datum>& a) { return a.at(0); };
        functions["ACME:Fail"] = [](const std::vector<Datum>&) { return Datum::of("[ACME] Datei fehlt"); };
        functions["ACME:Doc.Open"] = [this](const std::vector<Datum>&) { return Datum{Type::Number, std::to_string(++handles), nullptr, 0}; };
        functions["ACME:Doc.Close"] = [this](const std::vector<Datum>& a) { return closed.push_back(a.at(0).text), Datum::of("OK"); };
        functions["XY_Echo"] = [](const std::vector<Datum>& a) { return a.at(0); };
        functions["XY_Bad"] = [this](const std::vector<Datum>&) { return xyError = "7", Datum::of(""); };
        functions["XY_LastError"] = [this](const std::vector<Datum>&) {
            const Datum d = Datum::of(xyError);
            xyError = "0";
            return d;
        };
        functions["gfm:Text.TrimAll"] = [](const std::vector<Datum>& a) {
            std::string s = a.at(0).text;
            s.erase(0, s.find_first_not_of(' '));
            s.erase(s.find_last_not_of(' ') + 1);
            return Datum::of(s);
        };
        functions["gfm:File.Delete"] = [this](const std::vector<Datum>& a) { return deleted.push_back(a.at(0).text), Datum::of("1"); };
        functions["gfm:Hash.SHA256"] = [](const std::vector<Datum>& a) {
            const auto* b = dynamic_cast<const Blob*>(a.at(0).native.get());
            return Datum::of(gfm::sha256_hex(b ? b->bytes : a.at(0).text));
        };
    }
    int handles = 0;
    std::vector<std::string> closed, deleted;
    std::string xyError = "0";

    char decimalChar = '.';
    char decimal() override { return decimalChar; }
    std::string value_ref(size_t i) override { return "GFM ( \"~wf\" ; \"t\" ; " + std::to_string(i) + " )"; }

    // Ausdruck: Name | Name ( a ; b ) | "Text" | Zahl | GFM ( "~wf" ; "t" ; n ) | Verkettung mit &
    Datum evaluate(const std::string& e, const std::vector<Datum>& values) override {
        expressions.push_back(e);
        size_t i = 0;
        Datum d = chain(e, i, values);
        return d;
    }
    Datum call_core(const std::string& f, const std::vector<Datum>& args) override { return invoke("gfm:" + f, args); }
    std::vector<PluginInfo> plugins() override { return installed; }
    bool resolve(const std::string& n, Resolved& out) override { return registry && registry->resolve(n, out); }
    std::string version(const std::string& w) override { return w == "gfmCore" ? core : fm; }
    long long now_ms() override { return clock += step; }
    void log(const std::string& level, const std::string& text) override { logs.push_back(level + " " + text); }

private:
    Datum invoke(const std::string& name, const std::vector<Datum>& args) {
        calls.push_back(name);
        const auto it = functions.find(name);
        if (it == functions.end()) throw Error(gfm::err::Internal, "Unbekannte Funktion " + name);
        try {
            return it->second(args);
        } catch (const std::out_of_range&) {  // nachgebaute Funktion ohne Argument aufgerufen
            throw Error(gfm::err::InvalidParameter, "Zu wenige Argumente für " + name);
        }
    }
    static void skip(const std::string& e, size_t& i) {
        while (i < e.size() && e[i] == ' ') ++i;
    }
    Datum chain(const std::string& e, size_t& i, const std::vector<Datum>& v) {
        Datum d = atom(e, i, v);
        for (skip(e, i); i < e.size() && e[i] == '&'; skip(e, i)) {
            ++i;
            d = Datum::of(d.text + atom(e, i, v).text);
        }
        return d;
    }
    Datum atom(const std::string& e, size_t& i, const std::vector<Datum>& v) {
        skip(e, i);
        if (i < e.size() && e[i] == '"') {
            std::string s;
            for (++i; e.at(i) != '"'; ++i) s += e[i] == '\\' ? e.at(++i) : e[i];
            ++i;
            return Datum::of(s);
        }
        std::string name;
        while (i < e.size() && (std::isalnum(static_cast<unsigned char>(e[i])) || e[i] == '_' || e[i] == '.')) name += e[i++];
        if (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0]))) return {Type::Number, name, nullptr, 0};
        skip(e, i);
        std::vector<Datum> args;
        if (i < e.size() && e[i] == '(') {
            ++i;
            for (skip(e, i); e.at(i) != ')'; skip(e, i)) {
                if (e[i] == ';') ++i;
                else args.push_back(chain(e, i, v));
            }
            ++i;
        } else if (!functions.count(name)) {
            return Datum::of(name);  // Konstante oder Get-Name
        }
        if (name == "GFM" && !args.empty() && args[0].text == "~wf") return v.at(static_cast<size_t>(std::stoul(args.at(2).text)));
        if (name == "ACME") {
            const std::string f = args.at(0).text;
            args.erase(args.begin());
            return invoke("ACME:" + f, args);
        }
        return invoke(name, args);
    }
};

const char* kPlugins = R"("requires":{"plugins":[
  {"id":"acme","name":"ACME","minVersion":"2.1","calls":{"style":"dispatcher","function":"ACME"},"errors":{"prefix":["[ACME]"]}},
  {"id":"xy","name":"XyTools","calls":{"style":"direct","prefix":"XY_"},"errors":{"check":"XY_LastError"}}]},)";

Value def(const std::string& name, const std::string& rest) {
    return normalize(parse("{\"name\":\"" + name + "\",\"version\":\"1.0\",\"description\":\"Test\"," + rest + "}"));
}
Resolved ready(const Value& d, unsigned grants = kAllEffects) {
    Resolved r;
    r.definition = d;
    r.id = text_of(&d, "id");
    r.name = text_of(&d, "name");
    r.sha256 = definition_hash(d);
    r.grants = grants;
    return r;
}
RunResult go(FakeHost& h, const Value& d, const Arguments& args = {}, RunOptions o = {}, const Policy& p = {}) {
    const RunResult r = run(h, ready(d), args, o, p);
    if (!r.ok && std::getenv("GFM_WF_TRACE")) std::printf("   %s: %s %s\n", text_of(&d, "name").c_str(), r.error->code.c_str(), r.error->what());
    return r;
}
std::string code_of(const RunResult& r) { return r.error ? r.error->code : ""; }
bool has(const Validation& v, const std::string& code, bool warning = false) {
    for (const auto& f : warning ? v.warnings : v.problems)
        if (f.code == code) return true;
    return false;
}
Validation checked(const Value& d, const Policy& p = {}) { return validate(d, p, {}); }

// ---- Katalog --------------------------------------------------------------------------------------------------------
void test_catalog() {
    CHECK(native_function("substitute") != nullptr);
    CHECK(native_function("Evaluate") == nullptr);
    CHECK(native_function("SetRecursion") == nullptr);
    CHECK(native_function("ExecuteSQL") && native_function("ExecuteSQL")->effects == kRead);
    CHECK(is_get_name("CurrentDate") && !is_get_name("Quatsch"));
    CHECK_EQ(compare_versions("14.4.0.07", "14.4"), 1);
    CHECK_EQ(compare_versions("1.10", "1.9"), 1);
    CHECK_EQ(compare_versions("2.0", "2"), 0);
    // MBS liefert seine Funktionen unsortiert und mit Komma getrennt, andere Plugins zeilenweise
    const auto names = [](const char* t) { std::string o; for (const auto& n : split_function_list(t)) o += n + "|"; return o; };
    CHECK_EQ(names("XL.Book.Create, DynaPDF.New, IBAN.CalcCheckSum, DynaPDF.New"), std::string("DynaPDF.New|IBAN.CalcCheckSum|XL.Book.Create|"));
    CHECK_EQ(names("Eins\r\nZwei\rdrei\n\n; Vier ;"), std::string("drei|Eins|Vier|Zwei|"));
    CHECK_EQ(names(""), std::string(""));
    CHECK(is_function_name("Custom.PDF.Archive") && !is_function_name("Custom") && !is_function_name("Custom..X") && !is_function_name("Custom.X Y"));
    // Jede Funktion von gFM Core hat eine bewusste Einstufung
    for (std::size_t i = 0; i < gfm::typeahead::number_count(); ++i) {
        const std::string n = gfm::typeahead::numbers()[i].name;
        if (!core_effect(n, 1).known) std::printf("   ohne Wirkungsregel: %s\n", n.c_str());
        CHECK(core_effect(n, 1).known);
    }
    CHECK(!core_effect("Workflow.Release", 1).allowed && !core_effect("Core.SetSetting", 2).allowed && !core_effect("AI.AllowScripts", 1).allowed);
    CHECK(core_effect("CSV.Write", 2).effects == 0 && (core_effect("CSV.Write", 3).effects & kDestructive));
    CHECK(throws_code([] { policy_from(parse(R"({"efects":["read"]})")); }, "WORKFLOW_STORAGE"));
    CHECK(throws_code([] { policy_from(parse(R"({"namespaces":["PDF"]})")); }, "WORKFLOW_STORAGE"));
    const Policy p = policy_from(parse(R"({"effects":["read"],"maxDepth":3,"namespaces":["Custom","Meine"]})"));
    CHECK(p.effects == kRead && p.maxDepth == 3 && p.namespaces.size() == 2);
}

// ---- Werte ----------------------------------------------------------------------------------------------------------
void test_values() {
    const auto c = [](const std::string& s, Type t) { return convert(Datum::of(s), t, "x").text; };
    CHECK_EQ(c("1234,50", Type::Number), std::string("1234.5"));
    CHECK_EQ(c("09.12.2026", Type::Date), std::string("2026-12-09"));
    CHECK_EQ(c("2026-12-09 10:30", Type::Timestamp), std::string("2026-12-09 10:30:00"));
    CHECK_EQ(c("27:05", Type::Time), std::string("27:05:00"));
    CHECK_EQ(c("true", Type::Boolean), std::string("1"));
    CHECK_EQ(c("", Type::Number), std::string(""));
    for (const auto& x : std::vector<std::pair<const char*, Type>>{{"abc", Type::Number}, {"31.02.2026", Type::Date}, {"{", Type::Json}, {"x", Type::Container}, {"12:99", Type::Time}})
        CHECK(throws_code([&] { c(x.first, x.second); }, "WORKFLOW_VALUE"));
    CHECK(throws_code([] { convert(container("a.pdf", "x"), Type::Text, "x"); }, "WORKFLOW_VALUE"));
    const Datum n{Type::Number, "10", nullptr, 0}, m{Type::Number, "9.5", nullptr, 0};
    CHECK(compare_condition("gt", n, m, false));
    CHECK(!compare_condition("gt", Datum::of("10"), Datum::of("9.5"), false));  // Text bleibt Text
    CHECK(compare_condition("eq", n, Datum::of("10.0"), false));
    CHECK(compare_condition("eq", Datum::of("ÄRGER"), Datum::of("ärger"), true) && !compare_condition("eq", Datum::of("A"), Datum::of("a"), false));
    CHECK(compare_condition("isEmpty", Datum{}, Datum{}, false) && compare_condition("endsWith", Datum::of("a.pdf"), Datum::of(".pdf"), false));
}

// ---- Prüfung --------------------------------------------------------------------------------------------------------
void test_formulas() {
    CHECK_EQ(parse_formula("Substitute ( {params.a} ; \"x{y}\" ; \"\" )").pieces.size(), size_t(3));
    CHECK_EQ(parse_formula("Kunden::Name & \" \" & Kunden::Ort").effects, unsigned(kRead));
    (void)parse_formula("Let ( [ a = {params.x} ; b = a * 2 ] ; If ( b ≥ 10 and not IsEmpty ( a ) ; \"groß\" ; \"klein\" ) ) /* ok */");
    (void)parse_formula("Get ( CurrentDate ) + 14");
    (void)parse_formula("JSONSetElement ( \"{}\" ; \"a\" ; {params.x} ; JSONString )");
    for (const char* bad : {"Evaluate ( {params.x} )", "$$geheim", "$x & 1", "MBS ( \"Files.DeleteFile\" ; {params.x} )", "MeineFunktion ( 1 )", "Get ( Unfug )",
                            "Name & 1", "\"offen", "1 + }", "GFM ( \"SQL.Delete\" )", "", "BE_FileDelete ( 1 )", "Self", "1,5 + 1", "1.2.3", "Evaluate({params.x})", "/* offen",
                            "Let ( Upper = 1 ; Evaluate ( \"1\" ) )", "Substitute ( {params.x ; 1 )"})
        CHECK(throws_code([&] { parse_formula(bad); }, "WORKFLOW_INVALID"));
    const auto n = parse_formula("Round ( 1.50 ; 2 )").pieces;
    CHECK(n.size() == 3 && n[1].number == "1.5" && n[2].code == " ; 2 )");
    const auto t = parse_template("Datei {params.a}_{{x}}.pdf");
    CHECK(t.size() == 3 && t[1].ref == "params.a" && t[2].code == "_{x}.pdf");
}

void test_validate() {
    CHECK(checked(def("Custom.A", R"("parameters":[{"name":"x"}],"steps":[{"id":"a","call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"params.x"}]}}],"return":{"type":"text","value":{"ref":"steps.a"}})")).valid());
    const auto bad = [](const std::string& rest, const char* code) {
        const Validation v = checked(def("Custom.A", rest));
        const bool ok = has(v, code);
        if (!ok) std::printf("   erwartet %s, gefunden: %s\n", code, serialize(v.value()).c_str());
        CHECK(ok);
    };
    bad(R"("steps":[])", "WF_NO_STEPS");
    bad(R"("steps":[{"id":"a","assign":{"ref":"params.y"}}])", "WF_REF");
    bad(R"("steps":[{"id":"a","assign":{"ref":"steps.b"}},{"id":"b","assign":1}])", "WF_REF");
    bad(R"("steps":[{"id":"a","assign":1},{"id":"a","assign":2}])", "WF_STEP_ID");
    bad(R"("steps":[{"id":"a","assign":1,"calculate":"1"}])", "WF_STEP");
    bad(R"("steps":[{"id":"a","call":{"provider":"unbekannt","function":"X"}}])", "WF_PROVIDER");
    bad(R"("steps":[{"id":"a","call":{"provider":"filemaker","function":"Evaluate","arguments":["1"]}}])", "WF_FUNCTION");
    bad(R"("steps":[{"id":"a","call":{"provider":"baseelements","function":"MBS","arguments":["1"]}}])", "WF_FUNCTION");
    bad(R"("steps":[{"id":"a","call":{"provider":"mbs","function":"Files.Delete\" ) & Evaluate ( \"1"}}])", "WF_FUNCTION");
    bad(R"("steps":[{"id":"a","call":{"provider":"gfm","function":"Workflow.Release","arguments":["x"]}}])", "WF_FUNCTION");
    bad(R"("steps":[{"id":"a","call":{"provider":"workflow","function":"custom.a"}}])", "WF_RECURSION");
    bad(R"("steps":[{"id":"a","while":{"op":"eq","left":1,"right":1},"steps":[{"id":"b","assign":1}]}])", "WF_LOOP");
    bad(R"("steps":[{"id":"a","assign":{"ref":"loop.item"}}])", "WF_REF");
    bad(R"("steps":[{"id":"a","assign":1,"when":{"op":"wie","left":1,"right":1}}])", "WF_CONDITION");
    bad(R"("steps":[{"id":"a","assign":{"value":"x","type":"zahl"}}])", "WF_TYPE");
    bad(R"("steps":[{"id":"a","call":{"provider":"filemaker","function":"Get","arguments":[{"value":"CurrentDate"}]}}])", "WF_ARGUMENTS");
    bad(R"("requires":{"plugins":[{"id":"evil","name":"E","calls":{"style":"dispatcher","function":"Evaluate"}}]},"steps":[{"id":"a","call":{"provider":"evil","function":"X"}}])", "WF_FUNCTION");
    bad(R"("requires":{"plugins":[{"id":"evil","name":"E","calls":{"style":"direct","prefix":"GFM_"}}]},"steps":[{"id":"a","call":{"provider":"evil","function":"GFM_File_Delete"}}])", "WF_FUNCTION");
    CHECK(has(checked(normalize(parse(R"({"name":"PDF.X","steps":[{"id":"a","assign":1}]})"))), "WF_NAMESPACE"));
    Policy noFormulas;
    noFormulas.allowFormulas = false;
    CHECK(has(checked(def("Custom.A", R"("steps":[{"id":"a","calculate":"1+1"}])"), noFormulas), "WF_FORMULA"));
    // Warnungen: bedingter Schritt, unbekannte Angabe, nicht erklärte Fremdfunktion
    const Validation w = checked(def("Custom.A", R"("tipfehler":1,"steps":[{"id":"a","when":{"op":"eq","left":1,"right":1},"assign":1},{"id":"b","assign":{"ref":"steps.a"}},{"id":"c","call":{"provider":"mbs","function":"Version"}}])"));
    CHECK(w.valid() && has(w, "WF_MAYBE_EMPTY", true) && has(w, "WF_UNKNOWN_KEY", true) && has(w, "WF_UNDECLARED", true));
    CHECK_EQ(w.effects, unsigned(kUndeclared));
    // Prüfsumme: Reihenfolge der Schlüssel und Schreibweise der Zahlen sind gleichgültig
    CHECK_EQ(definition_hash(parse(R"({"a":1.0,"b":[1,2]})")), definition_hash(parse(R"({"b":[1,2],"a":1})")));
    CHECK(definition_hash(parse(R"({"a":"1"})")) != definition_hash(parse(R"({"a":1})")));
    CHECK(throws_code([] { normalize(parse(R"({"schemaVersion":"2.0"})")); }, "WORKFLOW_SCHEMA"));
    CHECK(throws_code([] { normalize(parse(R"({"id":"../x"})")); }, "WORKFLOW_INVALID"));
}

// ---- Laufzeit: die zwölf Themen des Auftrags -------------------------------------------------------------------------
void test_run_native() {  // 1: nur FileMaker
    FakeHost h;
    const Value d = def("Custom.Kuerzel", R"("parameters":[{"name":"name","type":"text"},{"name":"trenner","type":"text","default":"-"}],
      "steps":[{"id":"gross","call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"params.name"}]}},
               {"id":"laenge","call":{"provider":"filemaker","function":"Length","arguments":[{"ref":"steps.gross"}]},"type":"number"},
               {"id":"text","calculate":"{steps.gross} & {params.trenner} & {steps.laenge}"}],
      "return":{"type":"text","value":{"ref":"steps.text"}})");
    RunResult r = go(h, d, {{"", Datum::of("abc")}});
    CHECK(r.ok);
    CHECK_EQ(r.value.text, std::string("ABC-3"));
    CHECK_EQ(go(h, d, {{"trenner", Datum::of("/")}, {"name", Datum::of("x")}}).value.text, std::string("X/1"));
    CHECK_EQ(h.expressions.front(), std::string("Upper ( GFM ( \"~wf\" ; \"t\" ; 0 ) )"));  // der Wert steht nie im Formeltext
    CHECK_EQ(code_of(go(h, d)), std::string("WORKFLOW_PARAMETER"));
    CHECK_EQ(code_of(go(h, d, {{"nmae", Datum::of("x")}})), std::string("WORKFLOW_PARAMETER"));
    CHECK_EQ(code_of(go(h, d, {{"", Datum::of("a")}, {"", Datum::of("b")}, {"", Datum::of("c")}})), std::string("WORKFLOW_PARAMETER"));
    // Eingeschleuster Formeltext bleibt ein Wert
    CHECK_EQ(go(h, d, {{"", Datum::of("\" & Evaluate ( \"1\" ) & \"")}}).value.text.substr(0, 14), std::string("\" & EVALUATE ("));
    const Value g = def("Custom.Heute", R"("steps":[{"id":"a","call":{"provider":"filemaker","function":"Get","arguments":[{"constant":"CurrentDate"}]}}],"return":{"value":{"ref":"steps.a"}})");
    CHECK_EQ(go(h, g).value.text, std::string("Get:CurrentDate"));
    // „?“ gilt als Fehler, außer ein Eingangswert enthält es schon
    const Value q = def("Custom.Zahl", R"("parameters":[{"name":"x"}],"steps":[{"id":"a","call":{"provider":"filemaker","function":"GetAsNumber","arguments":[{"ref":"params.x"}]}}],"return":{"value":{"ref":"steps.a"}})");
    CHECK_EQ(code_of(go(h, q, {{"", Datum::of("abc")}})), std::string("WORKFLOW_STEP"));
    CHECK_EQ(go(h, q, {{"", Datum::of("?")}}).value.text, std::string("?"));
}

void test_run_core_and_vendors() {  // 2, 3, 4, 8
    FakeHost h;
    const Value core = def("Custom.Hash", R"("parameters":[{"name":"x"}],"steps":[{"id":"t","call":{"provider":"gfm","function":"Text.TrimAll","arguments":[{"ref":"params.x"}]}},
      {"id":"h","call":{"provider":"gfm","function":"Hash.SHA256","arguments":[{"ref":"steps.t"}]}}],"return":{"type":"text","value":{"ref":"steps.h"}})");
    CHECK_EQ(go(h, core, {{"", Datum::of("  abc ")}}).value.text, gfm::sha256_hex("abc"));
    const std::string many = std::string(kPlugins) + R"("parameters":[{"name":"x"}],"steps":[
      {"id":"a","call":{"provider":"acme","function":"Echo","arguments":[{"ref":"params.x"}],"effects":["none"]}},
      {"id":"b","call":{"provider":"xy","function":"XY_Echo","arguments":[{"ref":"steps.a"}],"effects":["none"]}},
      {"id":"c","call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"steps.b"}]}},
      {"id":"d","call":{"provider":"gfm","function":"Hash.SHA256","arguments":[{"ref":"steps.c"}]}}],"return":{"value":{"ref":"steps.d"}})";
    const Value d = def("Custom.Viele", many);
    CHECK_EQ(go(h, d, {{"", Datum::of("abc")}}).value.text, gfm::sha256_hex("ABC"));
    // Fehlermeldungen der Plugins: Präfix und Fehlerfunktion
    RunResult r = go(h, def("Custom.F", std::string(kPlugins) + R"("steps":[{"id":"oeffnen","title":"Datei öffnen","call":{"provider":"acme","function":"Fail","effects":["read"]}}])"));
    CHECK_EQ(code_of(r), std::string("WORKFLOW_STEP"));
    CHECK(r.error->detail.find("\"step\":\"oeffnen\"") != std::string::npos && r.error->detail.find("[ACME] Datei fehlt") != std::string::npos);
    CHECK_EQ(code_of(go(h, def("Custom.F2", std::string(kPlugins) + R"("steps":[{"id":"a","call":{"provider":"xy","function":"XY_Bad","effects":["read"]}}])"))), std::string("WORKFLOW_STEP"));
    // Fehlende, abgeschaltete, zu alte Plugins: Abbruch vor dem ersten Schritt
    const size_t before = h.calls.size();
    const auto missing = [&](const char* reason) {
        const RunResult x = go(h, d, {{"", Datum::of("abc")}});
        CHECK_EQ(code_of(x), std::string("WORKFLOW_PLUGIN_MISSING"));
        CHECK(x.error && x.error->detail.find(reason) != std::string::npos);
    };
    h.installed[0].version = "2.0";
    missing("outdated");
    h.installed[0].version = "2.1";
    h.installed[0].state = "Disabled";
    missing("disabled");
    h.installed.erase(h.installed.begin());
    missing("missing");
    CHECK_EQ(h.calls.size(), before);
    Value old = d;
    put(*member(old, "requires"), "gfmCore", str("0.21"));
    CHECK_EQ(code_of(go(h, old, {{"", Datum::of("abc")}})), std::string("WORKFLOW_PLUGIN_MISSING"));
}

void test_run_typed_and_container() {  // 5, 6
    FakeHost h;
    const Datum pdf = container("beleg.pdf", std::string("%PDF\0\xFF\x01", 7));
    const Value d = def("Custom.Beleg", std::string(kPlugins) + R"("parameters":[{"name":"datei","type":"container"}],"steps":[
      {"id":"kopie","type":"container","call":{"provider":"acme","function":"Echo","arguments":[{"ref":"params.datei"}],"effects":["none"]}},
      {"id":"summe","call":{"provider":"gfm","function":"Hash.SHA256","arguments":[{"ref":"steps.kopie"}]}}],"return":{"type":"container","value":{"ref":"steps.kopie"}})");
    RunResult r = go(h, d, {{"", pdf}});
    CHECK(r.ok);
    CHECK(r.value.native == pdf.native);  // derselbe Wert, keine Kopie, kein Base64
    CHECK_EQ(r.value.bytes, 7LL);
    CHECK(serialize(r.report).find("\"bytes\":7") != std::string::npos);
    CHECK_EQ(code_of(go(h, d, {{"", Datum::of("kein Container")}})), std::string("WORKFLOW_PARAMETER"));
    const Value t = def("Custom.T", R"("parameters":[{"name":"n","type":"number"},{"name":"d","type":"date"},{"name":"b","type":"boolean","default":false}],
      "steps":[{"id":"s","assign":{"template":"{params.n}|{params.d}|{params.b}"}}],"return":{"value":{"ref":"steps.s"}})");
    CHECK_EQ(go(h, t, {{"", Datum::of("1,50")}, {"", Datum::of("24.12.2026")}}).value.text, std::string("1.5|2026-12-24|0"));
    // Das Protokoll enthält ohne Aufforderung keine Werte
    r = go(h, t, {{"", Datum::of("4711")}, {"", Datum::of("24.12.2026")}});
    CHECK(serialize(r.report).find("4711") == std::string::npos);
    CHECK(serialize(go(h, t, {{"", Datum::of("4711")}, {"", Datum::of("24.12.2026")}}, {false, 0, true}).report).find("4711") != std::string::npos);
    for (const auto& l : h.logs) CHECK(l.find("4711") == std::string::npos);
}

void test_run_control() {
    FakeHost h;
    const Value d = def("Custom.Schleife", R"("parameters":[{"name":"liste","type":"json"}],"steps":[
      {"id":"alle","forEach":{"ref":"params.liste"},"collect":{"ref":"steps.gross"},"steps":[
        {"id":"nur","if":{"op":"startsWith","left":{"ref":"loop.item"},"right":"b"},"then":[{"id":"gross","call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"loop.item"}]}}],"else":[{"id":"x","assign":{"ref":"loop.index"}}]}]}],
      "return":{"type":"json","value":{"ref":"steps.alle"}})");
    CHECK_EQ(go(h, d, {{"", Datum::of(R"(["a","b","bc"])")}}).value.text, std::string(R"(["","B","BC"])"));
    const Value w = def("Custom.Solange", R"("steps":[{"id":"w","while":{"op":"lt","left":{"ref":"loop.index"},"right":4},"maxIterations":10,"steps":[{"id":"a","assign":1}]}],"return":{"type":"number","value":{"ref":"steps.w"}})");
    CHECK_EQ(go(h, w).value.text, std::string("3"));
    const Value endless = def("Custom.Endlos", R"("steps":[{"id":"w","while":{"op":"eq","left":1,"right":1},"maxIterations":5,"onError":"continue","steps":[{"id":"a","assign":1}]}])");
    CHECK_EQ(code_of(go(h, endless)), std::string("WORKFLOW_LIMIT"));  // onError hebt keine Grenze auf
    Policy few;
    few.maxSteps = 3;
    CHECK_EQ(code_of(go(h, w, {}, {}, few)), std::string("WORKFLOW_INVALID"));  // maxIterations über der Grenze
    CHECK_EQ(code_of(go(h, d, {{"", Datum::of(R"(["a","b","c","d"])")}}, {}, few)), std::string("WORKFLOW_LIMIT"));
    h.step = 200000;
    CHECK_EQ(code_of(go(h, w)), std::string("WORKFLOW_LIMIT"));  // Dauer
    h.step = 1;
    // return beendet früh, when überspringt, fail bricht ab
    const Value e = def("Custom.Frueh", R"("parameters":[{"name":"x","default":""}],"steps":[{"id":"leer","when":{"op":"isEmpty","left":{"ref":"params.x"}},"return":"nichts"},
      {"id":"nein","when":{"op":"eq","left":{"ref":"params.x"},"right":"stop"},"fail":{"code":"KEIN_BELEG","message":{"template":"Abbruch bei {params.x}"}}}],"return":{"value":{"ref":"params.x"}})");
    CHECK_EQ(go(h, e).value.text, std::string("nichts"));
    CHECK_EQ(go(h, e, {{"", Datum::of("a")}}).value.text, std::string("a"));
    const RunResult f = go(h, e, {{"", Datum::of("stop")}});
    CHECK_EQ(code_of(f), std::string("WORKFLOW_ABORTED"));
    CHECK(f.error && std::string(f.error->what()) == "Abbruch bei stop" && f.error->detail.find("KEIN_BELEG") != std::string::npos);
}

void test_run_errors_and_cleanup() {
    FakeHost h;
    // Ersatzwert, Fortsetzen, Zugriff auf den Fehler
    const Value d = def("Custom.Ersatz", std::string(kPlugins) + R"("steps":[
      {"id":"a","call":{"provider":"acme","function":"Fail","effects":["read"]},"onError":{"value":{"template":"Fehler: {error.message} in {error.step}"}}},
      {"id":"b","call":{"provider":"acme","function":"Fail","effects":["read"]},"onError":"continue"}],"return":{"value":{"template":"{steps.a}|{steps.b}"}})");
    CHECK_EQ(go(h, d).value.text, std::string("Fehler: [ACME] Datei fehlt in a|"));
    // Handles: rückwärts geschlossen, auch nach einem Fehler, mit den Werten von damals
    const Value r1 = def("Custom.Handles", std::string(kPlugins) + R"("steps":[
      {"id":"eins","call":{"provider":"acme","function":"Doc.Open","effects":["read"]},"release":{"provider":"acme","function":"Doc.Close","arguments":[{"ref":"steps.eins"}],"effects":["read"]}},
      {"id":"zwei","call":{"provider":"acme","function":"Doc.Open","effects":["read"]},"release":{"provider":"acme","function":"Doc.Close","arguments":[{"ref":"steps.zwei"}],"effects":["read"]}},
      {"id":"kaputt","call":{"provider":"acme","function":"Fail","effects":["read"]}}],
      "cleanup":[{"id":"weg","call":{"provider":"gfm","function":"File.Delete","arguments":[{"template":"tmp-{error.step}"}]}}])");
    CHECK_EQ(code_of(go(h, r1)), std::string("WORKFLOW_STEP"));
    CHECK(h.closed == std::vector<std::string>({"2", "1"}));
    CHECK(h.deleted == std::vector<std::string>({"tmp-kaputt"}));
    h.closed.clear();
    const Value loop = def("Custom.HandlesRunde", std::string(kPlugins) + R"("steps":[{"id":"alle","forEach":{"value":["a","b"]},"steps":[
      {"id":"doc","call":{"provider":"acme","function":"Doc.Open","effects":["read"]},"release":{"provider":"acme","function":"Doc.Close","arguments":[{"ref":"steps.doc"}],"effects":["read"]}},
      {"id":"offen","call":{"provider":"acme","function":"Echo","arguments":[1],"effects":["none"]}}]}])");
    h.calls.clear();
    CHECK(go(h, loop).ok);
    CHECK(h.calls == std::vector<std::string>({"ACME:Doc.Open", "ACME:Echo", "ACME:Doc.Close", "ACME:Doc.Open", "ACME:Echo", "ACME:Doc.Close"}));
    // Ein Fehler beim Aufräumen verdeckt das Ergebnis nicht
    const Value c = def("Custom.Sauber", std::string(kPlugins) + R"("steps":[{"id":"a","assign":"gut"}],"cleanup":[{"id":"x","call":{"provider":"acme","function":"Fail","effects":["read"]}},{"id":"y","assign":2}],"return":{"value":{"ref":"steps.a"}})");
    const RunResult ok = go(h, c);
    CHECK(ok.ok && ok.value.text == "gut" && ok.report.get("warnings") != nullptr);
}

void test_run_permissions_and_test_mode() {
    FakeHost h;
    const Value d = def("Custom.Loeschen", R"("parameters":[{"name":"pfad"}],"steps":[{"id":"weg","call":{"provider":"gfm","function":"File.Delete","arguments":[{"ref":"params.pfad"}]},"test":{"result":"simuliert"}}],"return":{"value":{"ref":"steps.weg"}})");
    const Arguments args{{"", Datum::of("/tmp/x")}};
    RunResult r = run(h, ready(d, kRead), args, {}, {});
    CHECK_EQ(code_of(r), std::string("WORKFLOW_PERMISSION"));
    CHECK(r.fatal && h.deleted.empty());
    Policy readonly;
    readonly.effects = kRead;
    CHECK_EQ(code_of(run(h, ready(d), args, {}, readonly)), std::string("WORKFLOW_PERMISSION"));
    // Test: ändert nichts, sagt es und liefert den Ersatzwert
    r = go(h, d, args, {true, 0, false});
    CHECK(r.ok && r.value.text == "simuliert" && h.deleted.empty());
    CHECK(serialize(r.report).find("\"status\":\"simulated\"") != std::string::npos && r.report.get("warnings") != nullptr);
    CHECK(go(h, d, args, {true, kWrite | kDestructive, false}).ok);
    CHECK_EQ(h.deleted.size(), size_t(1));
    // Nicht erklärte Fremdfunktion läuft im Test nie; fehlendes Plugin stört den Test nicht
    const Value u = def("Custom.Fremd", std::string(kPlugins) + R"("steps":[{"id":"a","call":{"provider":"acme","function":"Echo","arguments":["x"]}},{"id":"b","call":{"provider":"xy","function":"XY_Echo","arguments":["y"],"effects":["none"]}}],"return":{"value":{"ref":"steps.b"}})");
    h.calls.clear();
    CHECK(go(h, u, {}, {true, 0, false}).ok);
    CHECK_EQ(std::count(h.calls.begin(), h.calls.end(), "ACME:Echo"), std::ptrdiff_t(0));
    h.installed.clear();
    CHECK(go(h, u, {}, {true, 0, false}).ok);
}

// ---- Ablage, Verschachtelung, Import ----------------------------------------------------------------------------------
struct Setup {
    MemoryStore session{"session"}, user{"user"};
    Registry reg{{&session, &user}, Policy{}, "2026-12-29 12:00:00", "Tester"};
    FakeHost h;
    Setup() { h.registry = &reg; }
    void save(const std::string& name, const std::string& rest, unsigned grants = kAllEffects) {
        const Record r = reg.add(def(name, rest), "user", "own");
        reg.release(reg.require(r.id, "user"), grants, "", h.core_info());
    }
    RunResult call(const std::string& name, const Arguments& args = {}, const RunOptions& o = {}) {
        Resolved r;
        if (!reg.resolve(name, r)) throw Error(gfm::err::WorkflowNotFound, name);
        return run(h, r, args, o, {});
    }
};

void test_provider_details() {
    // MBS meldet sich als „MBS Plug-In“ (Kennung MBSP); ohne Kennung genügt der Name
    CHECK(find_plugin({{"MBS Plug-In", "MBSP", "14.4", "Enabled", "", ""}}, "MBS") != nullptr);
    CHECK(find_plugin({{"MBS Plug-In", "", "14.4", "Enabled", "", ""}}, "mbs") != nullptr);
    CHECK(find_plugin({{"BaseElements", "GyBE", "5.0.0", "Enabled", "", ""}}, "BaseElements") != nullptr);
    CHECK(find_plugin({{"gFM Core", "GFMC", "0.20.0", "Enabled", "", ""}}, "MBS") == nullptr);
    // Fehlerabfrage nicht vorhanden: Ergebnis gilt, der Lauf warnt einmal
    FakeHost h;
    h.functions["XY_LastError"] = [](const std::vector<Datum>&) -> Datum { throw Error(gfm::err::WorkflowStep, "FileMaker-Fehler 102", R"({"fmError":102})"); };
    const RunResult r = go(h, def("Custom.F", std::string(kPlugins) + R"("steps":[{"id":"a","call":{"provider":"xy","function":"XY_Echo","arguments":["1"]}},{"id":"b","call":{"provider":"xy","function":"XY_Echo","arguments":["2"]}}],"return":{"value":{"ref":"steps.b"}})"));
    CHECK(r.ok && r.value.text == "2");
    const Value* w = r.report.get("warnings");
    CHECK(w && w->items.size() == 1 && serialize(*w).find("XY_LastError") != std::string::npos);
    {  // leer der Reihe nach: Standardwert; mit Namen: ausdrücklich leer
        const Value d = def("Custom.V", R"("parameters":[{"name":"a","default":"x"},{"name":"b","default":"y"}],"steps":[{"id":"z","assign":1}],"return":{"value":{"template":"{params.a}|{params.b}"}})");
        FakeHost v;
        CHECK_EQ(go(v, d, {{"", Datum::of("")}, {"", Datum::of("2")}}).value.text, std::string("x|2"));
        CHECK_EQ(go(v, d, {{"a", Datum::of("")}}).value.text, std::string("|y"));
    }
    // Zahl wird Text: Dezimalzeichen von FileMaker, in JSON immer Punkt
    {
        FakeHost de;
        de.decimalChar = ',';
        const std::string steps = R"("parameters":[{"name":"n","type":"number"}],"steps":[{"id":"l","forEach":{"value":[1,2]},"collect":{"ref":"params.n"},"type":"%","steps":[{"id":"z","assign":1}]}],"return":{"value":{"ref":"steps.l"}})";
        const auto with = [&](const std::string& t) { std::string x = steps; x.replace(x.find('%'), 1, t); return go(de, def("Custom.N", x), {{"", Datum::of("2.5")}}).value.text; };
        CHECK_EQ(with("list"), std::string("2,5\r2,5"));
        CHECK_EQ(with("json"), std::string("[2.5,2.5]"));
        CHECK_EQ(go(de, def("Custom.N", R"("parameters":[{"name":"n","type":"number"}],"steps":[{"id":"z","assign":1}],"return":{"type":"text","value":{"template":"{params.n} EUR"}})"), {{"", Datum::of("2.5")}}).value.text, std::string("2,5 EUR"));
        CHECK_EQ(as_text(Datum{Type::Number, "2.5", nullptr, 0}), std::string("2.5"));  // Einstellung gilt nur während des Laufs
    }
    // Listen trennen ihre Werte immer mit CR
    CHECK_EQ(convert(Datum::of("a\nb\r\nc\rd"), Type::List, "x").text, std::string("a\rb\rc\rd"));
}

void test_nested() {  // 7
    Setup s;
    s.save("Custom.Innen", R"("parameters":[{"name":"x"},{"name":"y","default":"!"}],"steps":[{"id":"a","calculate":"Upper ( {params.x} ) & {params.y}"}],"return":{"value":{"ref":"steps.a"}})");
    s.save("Custom.Aussen", R"("parameters":[{"name":"x"}],"steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Innen","arguments":{"x":{"ref":"params.x"}}}},{"id":"b","call":{"provider":"workflow","function":"Custom.Innen","arguments":["b","?"]}}],"return":{"value":{"template":"{steps.a}{steps.b}"}})");
    const RunResult r = s.call("custom.aussen", {{"", Datum::of("a")}});
    CHECK(r.ok && r.value.text == "A!B?");
    CHECK(serialize(r.report).find("\"run\":{") != std::string::npos);
    CHECK_EQ(serialize(s.reg.used_by("Custom.Innen")).find("Custom.Aussen") != std::string::npos, true);
    CHECK(throws_code([&] { s.save("Custom.Falsch", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Innen","arguments":{"z":1}}}])"); }, "WORKFLOW_INVALID"));
    // Wirkung wandert nach außen: Die Freigabe muss auch die innere Wirkung nennen
    s.save("Custom.Weg", R"("steps":[{"id":"a","call":{"provider":"gfm","function":"File.Delete","arguments":["x"]}}])");
    CHECK(throws_code([&] { s.save("Custom.Huelle", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Weg"}}])", kRead); }, "WORKFLOW_PERMISSION"));
    // Im Test bleibt auch der innere Lauf ein Test
    s.reg.release(s.reg.require("Custom.Huelle", "user"), kAllEffects, "", s.h.core_info());
    CHECK(s.call("Custom.Huelle", {}, {true, 0, false}).ok);
    CHECK(s.h.deleted.empty());
    CHECK(s.call("Custom.Huelle").ok);
    CHECK_EQ(s.h.deleted.size(), size_t(1));
    // Rekursion über zwei Workflows und über eine Funktion, die zurückruft
    s.save("Custom.Ping", R"("steps":[{"id":"a","assign":1}])");
    s.save("Custom.Pong", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Ping"}}])");
    Value ping = def("Custom.Ping", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Pong"},"onError":"continue"}])");
    put(ping, "id", str(s.reg.require("Custom.Ping", "").record.id));
    put(ping, "version", str("1.1"));
    s.reg.update(s.reg.require("Custom.Ping", ""), ping, 0, false);
    s.reg.release(s.reg.require("Custom.Ping", ""), kAllEffects, "", s.h.core_info());
    CHECK_EQ(code_of(s.call("Custom.Ping")), std::string("WORKFLOW_RECURSION"));
    CHECK(!running());
    s.save("Custom.Umweg", R"("steps":[{"id":"a","call":{"provider":"filemaker","function":"Round","arguments":[1,0]}}])");
    std::string inner;
    s.h.functions["Round"] = [&](const std::vector<Datum>&) { return inner = code_of(s.call("Custom.Umweg")), Datum::of("1"); };
    CHECK(s.call("Custom.Umweg").ok);
    CHECK_EQ(inner, std::string("WORKFLOW_RECURSION"));
    // Tiefe
    s.save("Custom.T0", R"("steps":[{"id":"a","assign":1}])");
    for (int i = 1; i <= 9; ++i) s.save("Custom.T" + std::to_string(i), R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.T)" + std::to_string(i - 1) + "\"}}]");
    CHECK(s.call("Custom.T7").ok);
    CHECK_EQ(code_of(s.call("Custom.T8")), std::string("WORKFLOW_RECURSION"));
    // Abbruch des inneren Workflows ist für den äußeren ein gewöhnlicher Fehler
    s.save("Custom.Bricht", R"("steps":[{"id":"a","fail":{"code":"X","message":"Schluss"}}])");
    s.save("Custom.Faengt", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Bricht"},"onError":{"value":{"ref":"error.message"}}}],"return":{"value":{"ref":"steps.a"}})");
    CHECK_EQ(s.call("Custom.Faengt").value.text, std::string("Schluss"));
}

void test_registry() {
    Setup s;
    const Value d = def("Custom.A", R"("steps":[{"id":"a","assign":"eins"}],"return":{"value":{"ref":"steps.a"}})");
    const Record r = s.reg.add(d, "user", "own");
    Resolved x;
    CHECK(!s.reg.resolve("Custom.A", x));  // Entwürfe laufen nicht
    CHECK(throws_code([&] { s.reg.add(def("custom.a", R"("steps":[{"id":"a","assign":1}])"), "user", "own"); }, "WORKFLOW_EXISTS"));
    CHECK(throws_code([&] { s.reg.add(def("PDF.Merge", R"("steps":[{"id":"a","assign":1}])"), "user", "own"); }, "WORKFLOW_INVALID"));
    s.reg.release(s.reg.require("Custom.A", ""), 0, "", {});
    CHECK_EQ(s.call("Custom.A").value.text, std::string("eins"));
    // Ein Entwurf stört die laufende Fassung nicht; die Version muss steigen
    Value d2 = def("Custom.A", R"("steps":[{"id":"a","assign":"zwei"}],"return":{"value":{"ref":"steps.a"}})");
    put(d2, "id", str(r.id));
    CHECK(throws_code([&] { s.reg.update(s.reg.require("Custom.A", ""), d2, 0, false); }, "WORKFLOW_CONFLICT"));
    put(d2, "version", str("1.1"));
    CHECK(throws_code([&] { s.reg.update(s.reg.require("Custom.A", ""), d2, 1, false); }, "WORKFLOW_CONFLICT"));  // veraltete Revision
    s.reg.update(s.reg.require("Custom.A", ""), d2, 2, false);
    CHECK_EQ(s.call("Custom.A").value.text, std::string("eins"));
    CHECK(serialize(s.reg.list("")).find("\"status\":\"changed\"") != std::string::npos);
    s.reg.release(s.reg.require("Custom.A", ""), 0, "", {});
    CHECK_EQ(s.call("Custom.A").value.text, std::string("zwei"));
    // Von außen veränderte Freigabe läuft nicht
    Record hacked = s.reg.require("Custom.A", "").record;
    put(*member(hacked.released, "definition"), "description", str("anders"));
    s.user.save(hacked, hacked.revision);
    CHECK(throws_code([&] { s.call("Custom.A"); }, "WORKFLOW_NOT_RELEASED"));
    // Vorrang der Sitzung, Zurückziehen, Löschen
    s.reg.add(def("Custom.B", R"("steps":[{"id":"a","assign":1}])"), "session", "own");
    s.save("Custom.B", R"("steps":[{"id":"a","assign":"nutzer"}],"return":{"value":{"ref":"steps.a"}})");
    CHECK_EQ(s.call("Custom.B").value.text, std::string("nutzer"));  // der Entwurf der Sitzung verdeckt nichts
    s.reg.release(s.reg.require("Custom.B", "session"), 0, "", {});
    CHECK(s.reg.resolve("Custom.B", x) && x.scope == "session");
    CHECK(serialize(s.reg.list("user")).find("\"shadowed\":true") != std::string::npos);
    s.reg.revoke(s.reg.require("Custom.B", "session"));
    CHECK(s.reg.resolve("Custom.B", x) && x.scope == "user");
    s.reg.remove(s.reg.require("Custom.B", "user"), 0);
    CHECK(!s.reg.resolve("Custom.B", x));
    CHECK(throws_code([&] { s.reg.require("Custom.B", "wolke"); }, "INVALID_PARAMETER"));
    // Wirkungen
    s.reg.add(def("Custom.C", R"("steps":[{"id":"a","call":{"provider":"mbs","function":"Files.DeleteFile","arguments":["x"]}}])"), "user", "own");
    CHECK(throws_code([&] { s.reg.release(s.reg.require("Custom.C", ""), kWrite | kDestructive, "", {}); }, "WORKFLOW_PERMISSION"));
    s.reg.release(s.reg.require("Custom.C", ""), kUndeclared, "", {});
}

void test_import_export() {  // 10
    Setup s;
    s.save("Custom.A", R"("steps":[{"id":"a","assign":"alt"}],"return":{"value":{"ref":"steps.a"}})");
    s.save("Custom.B", R"("steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.A"}}],"return":{"value":{"ref":"steps.a"}})");
    const Value lib = s.reg.library({s.reg.require("Custom.A", "").record, s.reg.require("Custom.B", "").record}, "Test");
    const Value again = parse(serialize(lib));
    Setup t;
    const std::string done = serialize(t.reg.import(again, "user", "fail", {}));
    CHECK(done.find("\"action\":\"added\"") != std::string::npos);
    Resolved x;
    CHECK(!t.reg.resolve("Custom.A", x));  // Import gibt nichts frei
    // Freigabe Fremder nur mit der Prüfsumme aus der Vorschau
    CHECK(throws_code([&] { t.reg.release(t.reg.require("Custom.A", ""), 0, "", {}); }, "WORKFLOW_NOT_RELEASED"));
    CHECK(throws_code([&] { t.reg.release(t.reg.require("Custom.A", ""), 0, "falsch", {}); }, "WORKFLOW_NOT_RELEASED"));
    const Value a = t.reg.require("Custom.A", "").record.draft;
    t.reg.release(t.reg.require("Custom.A", ""), 0, definition_hash(a), {});
    CHECK_EQ(t.call("Custom.A").value.text, std::string("alt"));
    CHECK(serialize(t.reg.import(again, "user", "fail", {})).find("\"action\":\"unchanged\"") != std::string::npos);
    // Konflikte
    Value changed = again;
    Value& w = member(changed, "workflows")->items[0];
    put(w, "description", str("neu"));
    CHECK(throws_code([&] { t.reg.import(changed, "user", "fail", {}); }, "WORKFLOW_EXISTS"));
    CHECK(serialize(t.reg.import(changed, "user", "skip", {})).find("\"action\":\"skipped\"") != std::string::npos);
    CHECK(serialize(t.reg.import(changed, "user", "rename", {})).find("\"name\":\"Custom.A2\"") != std::string::npos);
    CHECK(serialize(t.reg.import(changed, "user", "replace", {})).find("\"action\":\"replaced\"") != std::string::npos);
    CHECK_EQ(t.call("Custom.A").value.text, std::string("alt"));  // die freigegebene Fassung läuft weiter
    // Fehler in einem Eintrag: nichts wird geschrieben
    Value half = again;
    put(member(half, "workflows")->items[1], "name", str("Falsch"));
    Setup u;
    CHECK(throws_code([&] { u.reg.import(half, "user", "fail", {}); }, "WORKFLOW_INVALID"));
    CHECK(u.user.list().empty());
    CHECK(throws_code([&] { u.reg.import(parse(R"({"format":"x"})"), "user", "fail", {}); }, "WORKFLOW_SCHEMA"));
    // Kennzeichnung „von KI erzeugt“ bleibt
    Value ki = def("Custom.Ki", R"("agent":{"generatedBy":"Beispiel"},"steps":[{"id":"a","assign":1}])");
    u.reg.import(ki, "user", "fail", {});
    CHECK_EQ(u.reg.require("Custom.Ki", "").record.origin, std::string("ai"));
    // … und gilt auch ohne Import: direkt gespeichert oder später eingetragen, nie ohne Bestätigung freigegeben
    Setup d;
    d.reg.add(ki, "user", "own");
    CHECK_EQ(d.reg.require("Custom.Ki", "").record.origin, std::string("ai"));
    CHECK(throws_code([&] { d.reg.release(d.reg.require("Custom.Ki", ""), 0, "", {}); }, "WORKFLOW_NOT_RELEASED"));
    CHECK(throws_code([&] { d.reg.release(d.reg.require("Custom.Ki", ""), 0, "falsch", {}); }, "WORKFLOW_NOT_RELEASED"));
    const Value shown = d.reg.require("Custom.Ki", "").record.current();
    CHECK(d.reg.release(d.reg.require("Custom.Ki", ""), 0, definition_hash(shown), {}).has_release());
    const std::string own = R"("steps":[{"id":"a","assign":1}])";
    d.reg.add(def("Custom.Eigen", own), "user", "own");
    CHECK(d.reg.release(d.reg.require("Custom.Eigen", ""), 0, "", {}).has_release());
    Value marked = d.reg.require("Custom.Eigen", "").record.current();
    put(marked, "version", str("9.0"));
    put(marked, "agent", parse(R"({"generatedBy":"Beispiel"})"));
    d.reg.update(d.reg.require("Custom.Eigen", ""), marked, 0, false);
    CHECK_EQ(d.reg.require("Custom.Eigen", "").record.origin, std::string("ai"));
    CHECK(throws_code([&] { d.reg.release(d.reg.require("Custom.Eigen", ""), 0, "", {}); }, "WORKFLOW_NOT_RELEASED"));
    // Die Kennzeichnung zu entfernen macht aus einem KI-Entwurf keinen eigenen
    member(marked, "agent")->members.clear();
    d.reg.update(d.reg.require("Custom.Eigen", ""), marked, 0, false);
    CHECK_EQ(d.reg.require("Custom.Eigen", "").record.origin, std::string("ai"));
}

void test_folder_store() {  // 10: übersteht den Neustart
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("gfm-wf-" + new_id());
    const std::string rest = R"("steps":[{"id":"a","assign":"da"}],"return":{"value":{"ref":"steps.a"}})";
    {
        FolderStore st("user", dir.u8string());
        CHECK(st.list().empty());
        Registry reg({&st}, {}, "2026-12-29 12:00:00", "T");
        reg.add(def("Custom.Datei", rest), "user", "own");
        reg.release(reg.require("Custom.Datei", ""), 0, "", {});
    }
    {
        FolderStore st("user", dir.u8string());
        Registry reg({&st}, {}, "2026-12-30 12:00:00", "T");
        FakeHost h;
        Resolved x;
        CHECK(reg.resolve("Custom.Datei", x));
        CHECK_EQ(run(h, x, {}, {}, {}).value.text, std::string("da"));
        std::ofstream(dir / "kaputt.json") << "{";
        CHECK_EQ(st.list().size(), size_t(1));
        const Found f = reg.require("Custom.Datei", "");
        reg.revoke(f);
        CHECK(throws_code([&] { reg.revoke(f); }, "WORKFLOW_CONFLICT"));  // zweiter Schreiber mit altem Stand
        reg.remove(reg.require("Custom.Datei", ""), 0);
        CHECK(st.list().empty());
    }
    // Viele Schreiber gleichzeitig: genau einer gewinnt je Revision, keine Datei ist je halb geschrieben
    FolderStore first("user", dir.u8string());
    Registry base({&first}, {}, "x", "T");
    const Record r = base.add(def("Custom.Viele", rest), "user", "own");
    std::atomic<int> won{0}, lost{0};
    std::vector<std::thread> pool;
    for (int i = 0; i < 8; ++i)
        pool.emplace_back([&] {
            FolderStore st("user", dir.u8string());
            for (int n = 0; n < 25; ++n) {
                std::vector<Record> l = st.list();
                if (l.size() != 1) continue;
                Record x = l[0];
                const long long before = x.revision++;
                try {
                    st.save(x, before);
                    ++won;
                } catch (const Error&) {
                    ++lost;
                }
            }
        });
    for (auto& t : pool) t.join();
    const Record last = base.require(r.id, "").record;
    CHECK_EQ(last.revision, 1LL + won.load());
    CHECK_EQ(won + lost, 200);
    fs::remove_all(dir);
}

void test_parallel() {  // 9
    Setup s;
    s.save("Custom.Innen", R"("parameters":[{"name":"x"}],"steps":[{"id":"a","call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"params.x"}]}}],"return":{"value":{"ref":"steps.a"}})");
    s.save("Custom.Aussen", R"("parameters":[{"name":"x"}],"steps":[{"id":"l","forEach":{"value":[1,2,3]},"steps":[{"id":"a","call":{"provider":"workflow","function":"Custom.Innen","arguments":[{"ref":"params.x"}]}}]}],"return":{"value":{"ref":"steps.a"}})");
    std::atomic<int> wrong{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < 8; ++t)
        pool.emplace_back([&, t] {
            FakeHost h;
            h.registry = &s.reg;  // gemeinsam gelesen, wie eine gemeinsame Ablage
            Resolved x;
            for (int i = 0; i < 200; ++i) {
                const std::string v = "t" + std::to_string(t) + "n" + std::to_string(i);
                if (!s.reg.resolve("Custom.Aussen", x) || run(h, x, {{"", Datum::of(v)}}, {}, {}).value.text != "T" + std::to_string(t) + "N" + std::to_string(i)) ++wrong;
            }
        });
    for (auto& t : pool) t.join();
    CHECK_EQ(wrong.load(), 0);
}

void test_builder() {
    Value d = builder::create("Custom.PDF.Archive");
    builder::set_info(d, parse(R"({"description":"Beleg ablegen","version":"1.0.0"})"));
    builder::add_parameter(d, "datei", "container", {});
    builder::add_parameter(d, "ordner", "text", parse(R"({"default":"Archiv"})"));
    CHECK_EQ(builder::add_step(d, parse(R"({"call":{"provider":"filemaker","function":"Upper","arguments":[{"ref":"params.ordner"}]}})"), {}), std::string("step1"));
    builder::add_step(d, parse(R"({"id":"wenn","if":{"op":"isEmpty","left":{"ref":"params.ordner"}},"then":[]})"), {});
    builder::add_step(d, parse(R"({"id":"innen","assign":1})"), parse(R"({"into":"wenn","branch":"then"})"));
    builder::add_step(d, parse(R"({"id":"vorn","assign":0})"), num(1));
    builder::add_step(d, parse(R"({"id":"ende","assign":0})"), parse(R"({"cleanup":true})"));
    const auto ids = [&] {
        std::string s;
        const Value l = builder::step_list(d);
        for (const auto& i : l.items) s += text_of(&i, "id") + text_of(&i, "depth") + " ";
        return s;
    };
    CHECK_EQ(ids(), std::string("vorn0 step10 wenn0 innen1 ende0 "));
    builder::move_step(d, "vorn", parse(R"({"after":"wenn"})"));
    CHECK_EQ(ids(), std::string("step10 wenn0 innen1 vorn0 ende0 "));
    builder::move_step(d, "vorn", num(1));
    CHECK_EQ(ids(), std::string("vorn0 step10 wenn0 innen1 ende0 "));
    CHECK(throws_code([&] { builder::move_step(d, "wenn", parse(R"({"into":"wenn"})")); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { builder::move_step(d, "wenn", parse(R"({"after":"innen"})")); }, "INVALID_PARAMETER"));
    CHECK_EQ(ids(), std::string("vorn0 step10 wenn0 innen1 ende0 "));
    builder::update_step(d, "step1", parse(R"({"id":"gross","title":"Groß schreiben","type":"text"})"));
    builder::add_condition(d, "gross", parse(R"({"op":"isNotEmpty","left":{"ref":"params.ordner"}})"));
    builder::update_step(d, "innen", parse(R"({"calculate":"1 + 1"})"));  // neue Art ersetzt die alte
    CHECK(builder::find_step(d, "innen")->get("assign") == nullptr);
    CHECK(throws_code([&] { builder::update_step(d, "gross", parse(R"({"id":"wenn"})")); }, "WORKFLOW_EXISTS"));
    CHECK(throws_code([&] { builder::remove_step(d, "gibtsnicht"); }, "WORKFLOW_NOT_FOUND"));
    builder::remove_step(d, "vorn");
    builder::set_return(d, parse(R"({"ref":"steps.gross"})"), "text");
    const Validation v = checked(d);
    CHECK(v.valid());
    // Hin und zurück: das exportierte JSON ist dieselbe Definition und bleibt bearbeitbar
    Value again = parse(serialize(d));
    CHECK_EQ(definition_hash(again), definition_hash(d));
    builder::add_step(again, parse(R"({"assign":1})"), {});
    CHECK(checked(again).valid());
    const Value p = preview(d, v);
    CHECK_EQ(text_of(&p, "signature"), std::string("GFM ( \"Custom.PDF.Archive\" ; datei ; { ordner } )"));
    CHECK(text_of(&p, "text").find("Wenn IsEmpty ( ordner )") != std::string::npos);
}

// Zufällig verstümmelte Definitionen: nie eine fremde Ausnahme, nie ein Absturz
void test_tool_schema() {
    CHECK_EQ(tool_name("Custom.PDF.Archive"), std::string("Custom-PDF-Archive"));
    const std::string longName = "Custom." + std::string(60, 'a') + ".B";
    CHECK(tool_name(longName).size() == 64 && tool_name(longName) != tool_name(longName + "c"));

    Setup s;
    const std::string body = std::string(kPlugins) + R"X("title":"PDF archivieren","description":"Legt ein PDF im Archiv ab","version":"1.2.0",
      "agent":{"whenToUse":"wenn ein Beleg abgelegt werden soll"},
      "parameters":[{"name":"datei","type":"container","description":"Beleg"},{"name":"titel","type":"text","example":"Rechnung 1"},{"name":"datum","type":"date","default":"2026-12-29"},
        {"name":"kopien","type":"number","default":"1,5"},{"name":"aktiv","type":"boolean","default":true},{"name":"wege","type":"list","default":["a","b"]},{"name":"extra","type":"json","required":false}],
      "steps":[{"id":"geheim","call":{"provider":"acme","function":"Echo","arguments":[{"ref":"params.titel"}],"effects":["write"]}},
        {"id":"liste","assign":{"ref":"params.wege"}}],
      "return":{"type":"list","value":{"ref":"steps.liste"}})X";
    s.reg.add(def("Custom.PDF.Archive", body), "user", "own");
    const auto info = [&](const std::string& n) {
        const Found f = s.reg.require(n, "");
        return tool_info(f.record, "user", s.h, Policy{});
    };
    const auto meta = [](const Value& t) { return *t.get("_meta")->get("de.gofilemaker/workflow"); };
    const auto has_blocker = [&](const Value& t, const std::string& code) { return serialize(*meta(t).get("blockers")).find("\"" + code + "\"") != std::string::npos; };

    // Entwurf: vollständig beschrieben, aber nicht ausführbar
    Value t = tool_schema(info("Custom.PDF.Archive"), "");
    CHECK(!flag_of(&*std::make_unique<Value>(meta(t)), "executable", true));
    CHECK(has_blocker(t, "notReleased"));
    s.reg.release(s.reg.require("Custom.PDF.Archive", ""), kWrite, "", s.h.core_info());
    t = tool_schema(info("Custom.PDF.Archive"), "mcp");
    Value m = meta(t);
    CHECK(flag_of(&m, "executable") && flag_of(&m, "released") && flag_of(&m, "confirmationRecommended"));
    CHECK_EQ(text_of(&t, "name"), std::string("Custom-PDF-Archive"));
    CHECK_EQ(text_of(&m, "function"), std::string("Custom.PDF.Archive"));
    CHECK_EQ(serialize(*m.get("requires")->get("plugins")).find("\"ACME\"") != std::string::npos, true);
    CHECK_EQ(serialize(*m.get("permissions")), std::string(R"({"required":["write"],"granted":["write"],"missing":[]})"));
    const Value* in = t.get("inputSchema");
    const Value* p = in->get("properties");
    CHECK_EQ(serialize(*in->get("required")), std::string(R"(["datei","titel"])"));
    CHECK_EQ(serialize(*p->get("datum")), std::string(R"({"type":"string","format":"date","description":"Datum JJJJ-MM-TT","default":"2026-12-29"})"));
    CHECK_EQ(serialize(*p->get("aktiv")), std::string(R"({"type":"boolean","default":true})"));
    CHECK_EQ(serialize(*p->get("wege")), std::string(R"({"type":"array","items":{"type":"string"},"default":["a","b"]})"));
    CHECK_EQ(serialize(*p->get("titel")), std::string(R"({"type":"string","examples":["Rechnung 1"]})"));
    CHECK_EQ(serialize(*m.get("containerParameters")), std::string(R"(["datei"])"));
    CHECK(!flag_of(t.get("annotations"), "readOnlyHint", true) && flag_of(t.get("annotations"), "destructiveHint"));
    CHECK_EQ(serialize(*t.get("outputSchema")->get("properties")->get("result")), std::string(R"({"type":"array","items":{"type":"string"}})"));
    // Die Umsetzung bleibt verborgen, in jedem Format
    for (const char* f : {"mcp", "openai", "anthropic"}) {
        const std::string x = serialize(tool_schema(info("Custom.PDF.Archive"), f));
        CHECK(x.find("geheim") == std::string::npos && x.find("Echo") == std::string::npos && x.find("steps") == std::string::npos);
        CHECK(x.find("Wirkung: legt Daten") != std::string::npos);
        CHECK(x.find("wenn ein Beleg abgelegt") != std::string::npos);
    }
    CHECK_EQ(text_of(tool_schema(info("Custom.PDF.Archive"), "openai").get("function"), "name"), std::string("Custom-PDF-Archive"));
    CHECK(tool_schema(info("Custom.PDF.Archive"), "anthropic").get("input_schema") != nullptr);
    CHECK(throws_code([&] { tool_schema(info("Custom.PDF.Archive"), "xml"); }, "INVALID_PARAMETER"));

    // Werkzeugname und Argumente eines Tool Calls führen direkt zum Lauf
    const RunResult r = s.call("Custom-PDF-Archive", {{"titel", literal(parse("\"R1\""))}, {"wege", literal(parse(R"(["x","y"])"))}, {"datei", container("a.pdf", "%PDF")}});
    CHECK(r.ok && r.value.type == Type::List && r.value.text == "x\ry");
    // Eine fremde ID darf sich nicht als Werkzeugname ausgeben, auch nicht in einer anderen Ablage
    Value trick = def("Custom.Trick", R"("steps":[{"id":"a","assign":1}])");
    put(trick, "id", str("custom-pdf-archive"));
    CHECK(throws_code([&] { s.reg.add(trick, "session", "own"); }, "WORKFLOW_EXISTS"));
    CHECK(throws_code([&] { s.reg.import(trick, "session", "fail", s.h.core_info()); }, "WORKFLOW_EXISTS"));

    // Fehlendes Plugin, auch über einen verschachtelten Workflow: vor dem ersten Schritt
    s.save("Custom.Huelle", R"("description":"Hülle","steps":[{"id":"eins","call":{"provider":"filemaker","function":"Upper","arguments":["a"]}},{"id":"zwei","call":{"provider":"workflow","function":"Custom.PDF.Archive","arguments":{"datei":{"ref":"steps.eins"},"titel":"x"}}}])");
    s.h.installed.clear();
    s.h.calls.clear();
    CHECK_EQ(code_of(s.call("Custom.Huelle")), std::string("WORKFLOW_PLUGIN_MISSING"));
    CHECK(s.h.calls.empty());
    t = tool_schema(info("Custom.Huelle"), "mcp");
    m = meta(t);
    CHECK(!flag_of(&m, "executable", true) && has_blocker(t, "pluginMissing"));
    CHECK(serialize(*m.get("requires")).find("\"ACME\"") != std::string::npos);
    CHECK_EQ(serialize(*m.get("effects")), std::string(R"(["write"])"));

    // Nachträglich veränderte Freigabe; Richtlinie; nur lesend
    Found f = s.reg.require("Custom.PDF.Archive", "");
    put(*member(f.record.released, "definition"), "title", str("anders"));
    CHECK(has_blocker(tool_schema(tool_info(f.record, "user", s.h, Policy{}), ""), "changed"));
    Policy readOnly;
    readOnly.effects = kRead;
    CHECK(has_blocker(tool_schema(tool_info(s.reg.require("Custom.PDF.Archive", "").record, "user", s.h, readOnly), ""), "policy"));
    const auto described = [&](const std::string& name, const std::string& text, const std::string& rest) {
        Value d = def(name, rest);
        put(d, "description", str(text));
        s.reg.release(s.reg.require(s.reg.add(d, "user", "own").id, ""), 0, "", s.h.core_info());
    };
    described("Custom.Lesen", "Liest.", R"("steps":[{"id":"a","call":{"provider":"filemaker","function":"Upper","arguments":["a"]}}])");
    t = tool_schema(info("Custom.Lesen"), "");
    CHECK(flag_of(t.get("annotations"), "readOnlyHint") && !flag_of(t.get("annotations"), "destructiveHint", true) && !flag_of(t.get("annotations"), "openWorldHint", true));
    CHECK_EQ(text_of(&t, "description"), std::string("Liest. Wirkung: ändert nichts."));
    // OpenAI begrenzt die Beschreibung: gekürzt wird der Text, nie die Wirkung
    std::string much;
    for (int i = 0; i < 400; ++i) much += "ä😀 ";
    described("Custom.Lang", much, R"("steps":[{"id":"a","assign":1}])");
    const Value o = tool_schema(info("Custom.Lang"), "openai");
    const std::string text = text_of(o.get("function"), "description");
    CHECK(gfm::utf::utf8_to_utf16(text).size() <= 1024 && text.size() > 1000);
    CHECK(text.find("… Wirkung: ändert nichts.") != std::string::npos);
}

void test_fuzz() {
    const std::string seed = serialize(def("Custom.F", std::string(kPlugins) + R"("parameters":[{"name":"x","type":"number","default":1}],"steps":[{"id":"a","call":{"provider":"acme","function":"Echo","arguments":[{"ref":"params.x"}],"effects":["none"]},"release":{"provider":"acme","function":"Doc.Close","arguments":[{"ref":"steps.a"}],"effects":["none"]}},{"id":"l","forEach":{"value":[1,2]},"collect":{"ref":"loop.item"},"steps":[{"id":"c","calculate":"{loop.item} & \"x\""}]},{"id":"i","if":{"and":[{"op":"eq","left":{"ref":"steps.a"},"right":1}]},"then":[{"id":"t","assign":{"template":"{steps.a}"}}]}],"cleanup":[{"id":"z","assign":1}],"return":{"type":"text","value":{"ref":"steps.l"}})"));
    std::mt19937 rng(20);
    int foreign = 0, parsed = 0, ran = 0;
    for (int it = 0; it < 6000; ++it) {
        std::string s = seed;
        for (int k = 0, n = 1 + static_cast<int>(rng() % 3); k < n; ++k) {
            const size_t p = rng() % s.size();
            switch (rng() % 4) {
                case 0: s.erase(p, 1 + rng() % 12); break;
                case 1: s[p] = "{}[]\",:0a.x"[rng() % 11]; break;
                case 2: s.insert(p, s.substr(rng() % s.size(), rng() % 40)); break;
                default: {  // Wert durch einen anderen Typ ersetzen
                    const size_t c = s.find(':', p);
                    if (c != std::string::npos) s.insert(c + 1, std::vector<const char*>{"null,\"q\":", "[],\"q\":", "{},\"q\":", "7,\"q\":", "\"\",\"q\":"}[rng() % 5]);
                }
            }
            if (s.empty()) s = seed;
        }
        try {
            const Value d = normalize(parse(s));
            ++parsed;
            const Validation v = checked(d);
            (void)preview(d, v);
            FakeHost h;
            Record rec;
            rec.draft = d;
            for (const char* f : {"mcp", "openai", "anthropic"}) (void)parse(serialize(tool_schema(tool_info(rec, "user", h, {}), f)));
            if (run(h, ready(d), {}, {}, {}).ok) ++ran;
        } catch (const Error&) {
        } catch (const std::exception& e) {
            ++foreign;
            std::printf("   Workflow-Fuzz %d: %s\n", it, e.what());
        }
    }
    CHECK_EQ(foreign, 0);
    std::printf("   Workflow-Fuzz: 6000 Varianten, %d lesbar, %d gelaufen\n", parsed, ran);
}

}  // namespace wftest

void test_workflow() {
    wftest::test_catalog();
    wftest::test_values();
    wftest::test_formulas();
    wftest::test_validate();
    wftest::test_run_native();
    wftest::test_run_core_and_vendors();
    wftest::test_run_typed_and_container();
    wftest::test_run_control();
    wftest::test_run_errors_and_cleanup();
    wftest::test_run_permissions_and_test_mode();
    wftest::test_provider_details();
    wftest::test_nested();
    wftest::test_registry();
    wftest::test_import_export();
    wftest::test_folder_store();
    wftest::test_parallel();
    wftest::test_builder();
    wftest::test_tool_schema();
    wftest::test_fuzz();
}
