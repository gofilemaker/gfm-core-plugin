// gFM Core – Modul Workflow: Anbindung der Workflow Engine an FileMaker (seit 0.20.0, ADR-0018)
//
// Der Kern liegt SDK-frei in plugin/src/workflow. Dieses Modul liefert ihm die FileMaker-Seite:
//   - Auswerten im Kontext des Aufrufers (ExprEnv::Evaluate). Werte stehen nie im Formeltext: Die Formel holt sie mit
//     GFM ( "~wf" ; kennung ; nummer ) typisiert ab. Container, Zahlen und Datumswerte behalten so ihren FileMaker-Typ.
//   - gFM-Core-Funktionen direkt über den Dispatcher, ohne Formel.
//   - Ablagen: Sitzung (Speicher), Anwender und gemeinsam (Ordner), Lösung (Tabelle gFM_Workflow der aktuellen Datei).
//   - Entwürfe des Builders und das letzte Protokoll, getrennt je Sitzung und Datei.
// Während einer Auswertung wird nie eine Sperre gehalten: Fremdplugins und Scripts dürfen zurückrufen.
#include "core/fmx.h"
#include "core/settings.h"
#include "workflow/workflow.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <thread>

namespace gfm {
namespace {

using json::Value;
using namespace wf;
using T = Value::Type;

constexpr const char* kTable = "gFM_Workflow";

// ---- Werte ----------------------------------------------------------------------------------------------------------
struct FmNative : Native {
    fmx::DataVectUniquePtr hold;  // DataVect kopiert den Wert, Data selbst lässt sich nicht kopieren
    explicit FmNative(const fmx::Data& d) { hold->PushBack(d); }
    const fmx::Data& data() const { return hold->At(0); }
};

std::string two(int n) { return (n < 10 ? "0" : "") + std::to_string(n); }

Datum from_fm(const fmx::Data& d) {
    Datum out;
    const auto t = d.GetNativeType();
    if (t == fmx::Data::kDTBinary) {
        out.type = Type::Container;
        if (d.IsEmpty()) return out;
        const fmx::BinaryData& b = d.GetBinaryData();
        out.bytes = b.GetTotalSize();
        fmx::TextUniquePtr name;
        if (b.GetFNAMData(*name) == 0) {
            const std::string f = to_utf8(*name);
            const size_t p = f.find_last_of("/:\\");
            out.text = p == std::string::npos ? f : f.substr(p + 1);
        }
        out.native = std::make_shared<FmNative>(d);
        return out;
    }
    out.text = to_utf8(d.GetAsText());
    if (d.IsEmpty() || out.text.empty()) return out;
    out.native = std::make_shared<FmNative>(d);
    if (t == fmx::Data::kDTNumber) {
        const std::string n = fm_number_to_json(out.text);
        if (n.empty()) return out;  // „?“ oder Text im Zahlenfeld: bleibt Text
        out.type = Type::Number;
        out.text = n;
    } else if (t == fmx::Data::kDTBoolean) {
        out.type = Type::Boolean;
        out.text = d.GetAsBoolean() ? "1" : "0";
    } else if (t == fmx::Data::kDTDate || t == fmx::Data::kDTTimeStamp) {
        datetime::Parts p;
        if (!date_parts(d, out.text, p)) return out;
        out.type = t == fmx::Data::kDTDate ? Type::Date : Type::Timestamp;
        out.text = datetime::format(p);
    } else if (t == fmx::Data::kDTTime) {
        const fmx::DateTime& x = d.GetAsTime();
        out.type = Type::Time;
        out.text = two(static_cast<int>(x.GetHour())) + ":" + two(x.GetMinute()) + ":" + two(x.GetSec());
    }
    return out;
}

void copy_data(const fmx::Data& from, fmx::Data& to) {
    switch (from.GetNativeType()) {
        case fmx::Data::kDTBinary: to.SetBinaryData(from.GetBinaryData(), true); break;
        case fmx::Data::kDTNumber: to.SetAsNumber(from.GetAsNumber()); break;
        case fmx::Data::kDTBoolean: to.SetAsNumber(from.GetAsNumber(), fmx::Data::kDTBoolean); break;
        case fmx::Data::kDTDate: to.SetAsDate(from.GetAsDate()); break;
        case fmx::Data::kDTTime: to.SetAsTime(from.GetAsTime()); break;
        case fmx::Data::kDTTimeStamp: to.SetAsTimeStamp(from.GetAsTimeStamp()); break;
        default: to.SetAsText(from.GetAsText(), from.GetLocale());
    }
}

// Zahl ohne Umweg über das Gebietsschema: Mantisse durch Zehnerpotenz
bool set_decimal(fmx::Data& out, const std::string& text) {
    std::string digits;
    int scale = 0;
    bool point = false, negative = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '-' && i == 0) negative = true;
        else if (c == '.' && !point) point = true;
        else if (c >= '0' && c <= '9') digits += c, scale += point ? 1 : 0;
        else return false;
    }
    if (digits.empty() || digits.size() > 400) return false;
    const int precision = std::max<int>(16, static_cast<int>(digits.size()) + 2);
    fmx::FixPtUniquePtr n(0, precision), billion(0, precision), part(0, precision), sum(0, precision);
    billion->AssignInt64(1000000000LL);
    const auto scale_up = [&](const std::string& s) {  // n = n · 10^9 + Teil, der erste Teil darf kürzer sein
        size_t i = 0;
        const size_t first = s.size() % 9 ? s.size() % 9 : 9;
        for (size_t len = first; i < s.size(); i += len, len = 9) {
            n->Multiply(*billion, *sum);
            part->AssignInt64(std::stoll(s.substr(i, len)));
            sum->Add(*part, *n);
        }
    };
    scale_up(digits);
    if (scale > 0) {
        fmx::FixPtUniquePtr mantissa(0, precision), divisor(0, precision), quotient(0, precision);
        mantissa->AssignFixPt(*n);
        n->AssignInt(0);
        scale_up("1" + std::string(static_cast<size_t>(scale), '0'));
        divisor->AssignFixPt(*n);
        if (mantissa->Divide(*divisor, *quotient) != 0) return false;
        n->AssignFixPt(*quotient);
    }
    if (negative) n->Negate();
    out.SetAsNumber(*n);
    return true;
}

// locale: Gebietsschema der Datei. Text mit dem des Systems liest GetAsNumber auf einem Server anders als die Datei („1,5“ → 15).
void to_fm(const Datum& d, fmx::Data& out, const fmx::Locale& locale) {
    const auto* n = dynamic_cast<const FmNative*>(d.native.get());
    if (n) {  // Wert aus FileMaker: Typ, Genauigkeit und Textformat bleiben, wie sie waren
        const auto t = n->data().GetNativeType();
        const bool same = d.type == Type::Container ? t == fmx::Data::kDTBinary
                          : d.type == Type::Number  ? t == fmx::Data::kDTNumber || t == fmx::Data::kDTBoolean
                          : d.type == Type::Date    ? t == fmx::Data::kDTDate
                          : d.type == Type::Time    ? t == fmx::Data::kDTTime
                          : d.type == Type::Timestamp ? t == fmx::Data::kDTTimeStamp
                          : d.type == Type::Boolean ? t == fmx::Data::kDTBoolean
                                                    : t == fmx::Data::kDTText;
        if (same) return copy_data(n->data(), out);
    }
    if (d.empty()) return set_text(out, "");
    datetime::Parts p;
    switch (d.type) {
        case Type::Number:
        case Type::Boolean:
            if (set_decimal(out, d.text)) return;
            break;
        case Type::Date:
            if (datetime::parse(d.text, p)) return set_date(out, p.year, p.month, p.day);
            break;
        case Type::Timestamp:
            if (datetime::parse(d.text, p)) {
                fmx::DateTimeUniquePtr x;
                x->SetNormalizedDate(static_cast<fmx::int16>(p.month), static_cast<fmx::int16>(p.day), static_cast<fmx::int16>(p.year));
                x->SetNormalizedTime(p.hour, static_cast<fmx::int16>(p.minute), static_cast<fmx::int16>(p.second));
                return out.SetAsTimeStamp(*x);
            }
            break;
        case Type::Time: {
            int h = 0, m = 0, s = 0;
            if (std::sscanf(d.text.c_str(), "%d:%d:%d", &h, &m, &s) >= 2) {
                fmx::DateTimeUniquePtr x;
                x->SetNormalizedTime(h, static_cast<fmx::int16>(m), static_cast<fmx::int16>(s));
                return out.SetAsTime(*x);
            }
            break;
        }
        default: break;
    }
    fmx::TextUniquePtr t;
    assign_utf8(*t, d.text);
    out.SetAsText(*t, locale);
}

// ---- Werte für laufende Auswertungen -----------------------------------------------------------------------------------
std::mutex g_valueMutex;
std::map<std::string, std::vector<const std::vector<Datum>*>> g_values;  // Kennung → Werte der laufenden Auswertungen

class Published {
public:
    Published(const std::string& token, const std::vector<Datum>& values) : token_(token) {
        const std::lock_guard<std::mutex> l(g_valueMutex);
        g_values[token_].push_back(&values);
    }
    ~Published() {
        const std::lock_guard<std::mutex> l(g_valueMutex);
        const auto it = g_values.find(token_);
        it->second.pop_back();
        if (it->second.empty()) g_values.erase(it);
    }
    Published(const Published&) = delete;
    Published& operator=(const Published&) = delete;

private:
    std::string token_;
};

// ---- Sitzungen --------------------------------------------------------------------------------------------------------
struct Draft {
    Value definition;
    std::string scope = "user", record;  // record: ID des gespeicherten Workflows, leer = noch nicht gespeichert
    long long revision = 0;
};
struct SessionData {
    std::mutex m;
    MemoryStore store{"session"};
    std::map<std::string, Draft> drafts;
    std::string lastRun;
};
using SessionKey = std::pair<fmx::ptrtype, std::string>;
std::mutex g_sessionMutex;
std::map<SessionKey, std::shared_ptr<SessionData>> g_sessions;

std::shared_ptr<SessionData> session_of(const Context& ctx) {
    const SessionKey k{ctx.env.SessionID(), current_file_name(ctx.env)};
    const std::lock_guard<std::mutex> l(g_sessionMutex);
    auto& s = g_sessions[k];
    if (!s) s = std::make_shared<SessionData>();
    return s;
}

// ---- Lösungsbezogene Ablage: Tabelle gFM_Workflow in der aktuellen Datei -------------------------------------------------
class SolutionStore : public Store {
public:
    explicit SolutionStore(Context& ctx) : ctx_(ctx), file_(current_file_name(ctx.env)) {}
    std::string scope() const override { return "solution"; }

    bool available() {
        if (state_ < 0) state_ = !file_.empty() && !sql("SELECT COUNT(*) FROM \"" + std::string(kTable) + "\"", {}, nullptr) ? 1 : 0;
        return state_ == 1;
    }
    std::vector<Record> list() override {
        std::vector<Record> out;
        if (!available()) return out;
        std::vector<std::vector<std::string>> rows;
        if (sql("SELECT \"WorkflowID\", \"Revision\", \"Record\" FROM \"" + std::string(kTable) + "\"", {}, &rows)) return out;
        for (const auto& r : rows) try {
                Record x = record_from(r.at(2));
                const long long n = number_of(r.at(1));  // negativ: wird gerade geändert, bis dahin gilt der bisherige Stand
                if (x.id == r.at(0) && (n < 0 || n == x.revision)) out.push_back(std::move(x));
            } catch (const std::exception&) {  // leere, gesperrte oder beschädigte Datensätze überspringen
            }
        std::sort(out.begin(), out.end(), [](const Record& a, const Record& b) { return a.name == b.name ? a.id < b.id : a.name < b.name; });
        return out;
    }

    // Gleichzeitige Änderungen: Die Spalte Revision ist zugleich das Sperrwort. Wer ändern will, ersetzt die erwartete
    // Revision durch eine eigene negative Marke. Der Vergleich steht im SET, denn WHERE wählt den Datensatz schon vor seiner
    // Sperrung aus: Zwei Clients träfen sonst dieselbe Revision, und der zweite überschriebe den ersten unbemerkt. Nur wer
    // danach seine eigene Marke liest, schreibt. Eine liegen gebliebene Marke (Absturz) verfällt nach kStale Sekunden.
    void save(const Record& r, long long expected) override {
        need();
        const std::string text = record_text(r);
        if (expected == 0) {
            sweep();
            if (row(r.id, true).exists) conflict();
            const long long mine = mark();
            run("INSERT INTO " + table() + " (\"WorkflowID\", \"Name\", \"Revision\", \"Record\") VALUES (?, ?, ?, ?)", {r.id, r.name, mine, std::string()});
            if (count(r.id) != 1) {  // ein anderer Client legt denselben Workflow an: Der eigene Datensatz weicht
                erase(r.id, mine);
                conflict();
            }
            write(r, text, mine);
            return;
        }
        write(r, text, claim(r.id, expected));
    }
    void remove(const std::string& id, long long expected) override {
        need();
        if (expected == 0) conflict();
        const long long mine = claim(id, expected);
        erase(id, mine);
    }

private:
    struct Param {
        std::string text;
        long long number = 0;
        bool isNumber = false;
        Param(const std::string& t) : text(t) {}
        Param(long long n) : number(n), isNumber(true) {}  // Text gegen ein Zahlenfeld endet mit SQL-Fehler 8309
    };
    [[noreturn]] static void conflict() { throw Error(err::WorkflowConflict, "Der Workflow wurde inzwischen geändert: neu laden und die Änderung wiederholen"); }
    void need() {
        if (available()) return;
        throw Error(err::WorkflowStorage, "Die Datei „" + file_ + "“ hat keine Tabelle gFM_Workflow (Felder WorkflowID Text, Name Text, Revision Zahl, Record Text) oder das Konto darf sie nicht lesen",
                    json::object({{"table", json::quote(kTable)}, {"file", json::quote(file_)}}));
    }
    static void check(fmx::errcode e) {
        if (e == 301) conflict();  // Datensatz in Bearbeitung
        if (e) throw Error(err::WorkflowStorage, "FileMaker-SQL-Fehler " + std::to_string(e) + " beim Schreiben in gFM_Workflow", json::object({{"fmError", std::to_string(e)}}));
    }
    // Vorübergehend: 301 (ein anderer Client hält den Datensatz während seiner Prüfung gesperrt) und 101 (er hat gerade einen
    // Datensatz gelöscht, den diese Abfrage schon ausgewählt hatte). Alle Anweisungen sind wiederholbar.
    void run(const std::string& text, const std::vector<Param>& params, std::vector<std::vector<std::string>>* rows = nullptr) {
        for (int i = 0;; ++i) {
            if (rows) rows->clear();
            const fmx::errcode e = sql(text, params, rows);
            if ((e != 301 && e != 101) || i >= 60) return check(e);
            std::this_thread::sleep_for(std::chrono::milliseconds(5 + i));  // zusammen rund 2 s
        }
    }
    // DELETE lässt einen gerade gesperrten Datensatz ohne Fehlermeldung stehen, deshalb nachsehen
    void erase(const std::string& id, long long revision) {
        for (int i = 0; i < 60; ++i) {
            run("DELETE FROM " + table() + " WHERE \"WorkflowID\" = ? AND \"Revision\" = ?", {id, revision});
            std::vector<std::vector<std::string>> rows;
            run("SELECT \"Revision\" FROM " + table() + " WHERE \"WorkflowID\" = ?", {id}, &rows);
            if (std::none_of(rows.begin(), rows.end(), [&](const auto& r) { return number_of(r.at(0)) == revision; })) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(5 + i));
        }
        conflict();
    }
    static std::string table() { return "\"" + std::string(kTable) + "\""; }
    static long long number_of(const std::string& s) { return std::atoll(fm_number_to_json(s).c_str()); }

    static constexpr long long kStale = 30, kSlots = 1LL << 22;
    long long host_seconds() {  // Uhr des Servers: Die Uhren der Clients können voneinander abweichen
        fmx::DataUniquePtr d;
        const fmx::ExprEnv& env = ctx_.env;
        fmx::TextUniquePtr e;
        assign_utf8(*e, "GetAsNumber ( Get ( CurrentHostTimestamp ) )");
        if (env.Evaluate(*e, *d) != 0) throw Error(err::WorkflowStorage, "Die Uhrzeit des Servers ist nicht lesbar");
        return number_of(to_utf8(d->GetAsText())) - 62135596800LL;
    }
    long long mark() {
        static thread_local std::mt19937_64 random{std::random_device{}()};
        started_ = std::chrono::steady_clock::now();
        return -(host_seconds() * kSlots + static_cast<long long>(random() % kSlots));  // bleibt unter 2^53
    }
    long long count(const std::string& id) {
        std::vector<std::vector<std::string>> rows;
        run("SELECT \"Revision\" FROM " + table() + " WHERE \"WorkflowID\" = ?", {id}, &rows);
        return static_cast<long long>(rows.size());
    }
    void sweep() {  // angefangenes Anlegen abgestürzter Clients, dessen Marke verfallen ist
        std::vector<std::vector<std::string>> rows;
        run("SELECT \"WorkflowID\", \"Revision\", \"Record\" FROM " + table() + " WHERE \"Revision\" < 0", {}, &rows);
        for (const auto& r : rows)
            if (const long long n = number_of(r.at(1)); r.at(2).empty() && host_seconds() - -n / kSlots > kStale) erase(r.at(0), n);
    }
    struct Row {
        bool exists = false;
        long long column = 0, revision = 0;  // Inhalt der Spalte (Revision oder Marke), geltende Revision
    };
    Row row(const std::string& id, bool creating) {
        std::vector<std::vector<std::string>> rows;
        run("SELECT \"Revision\", \"Record\" FROM " + table() + " WHERE \"WorkflowID\" = ?", {id}, &rows);
        Row out;
        for (const auto& r : rows) {
            const long long n = number_of(r.at(0));
            if (n < 0 && r.at(1).empty()) {  // angefangenes Anlegen
                if (host_seconds() - -n / kSlots > kStale) erase(id, n);
                else if (creating) conflict();
                continue;  // stört einen vorhandenen Datensatz nicht
            }
            if (out.exists) throw Error(err::WorkflowStorage, "gFM_Workflow enthält den Workflow " + id + " mehrfach");
            out.exists = true;
            out.column = n;
            out.revision = n;
            if (n < 0) {
                if (host_seconds() - -n / kSlots <= kStale) conflict();
                out.revision = record_from(r.at(1)).revision;  // verfallene Marke: Der bisherige Stand gilt
            }
        }
        return out;
    }
    long long claim(const std::string& id, long long expected) {
        const Row now = row(id, false);
        if (!now.exists || now.revision != expected) conflict();
        const long long mine = mark();
        run("UPDATE " + table() + " SET \"Revision\" = CASE WHEN \"Revision\" = " + std::to_string(now.column) + " THEN " + std::to_string(mine) + " ELSE \"Revision\" END WHERE \"WorkflowID\" = ? AND \"Revision\" = ?", {id, now.column});
        std::vector<std::vector<std::string>> rows;
        run("SELECT \"Revision\" FROM " + table() + " WHERE \"WorkflowID\" = ?", {id}, &rows);
        // Daneben können angefangene Datensätze anderer Clients stehen, die gleich wieder verschwinden
        if (std::none_of(rows.begin(), rows.end(), [&](const auto& r) { return number_of(r.at(0)) == mine; })) conflict();
        return mine;
    }
    void write(const Record& r, const std::string& text, long long mine) {
        if (std::chrono::steady_clock::now() - started_ > std::chrono::seconds(kStale / 2)) conflict();  // Marke könnte bald verfallen
        run("UPDATE " + table() + " SET \"Name\" = ?, \"Revision\" = ?, \"Record\" = ? WHERE \"WorkflowID\" = ? AND \"Revision\" = ?", {r.name, r.revision, text, r.id, mine});
    }
    fmx::errcode sql(const std::string& text, const std::vector<Param>& params, std::vector<std::vector<std::string>>* rows) {
        fmx::TextUniquePtr q, f;
        assign_utf8(*q, text);
        assign_utf8(*f, file_);
        fmx::DataVectUniquePtr v;
        for (const auto& p : params) {
            fmx::DataUniquePtr d;
            if (p.isNumber) set_number(*d, p.number);
            else set_text(*d, p.text);
            v->PushBack(*d);
        }
        fmx::RowVectUniquePtr r;
        const fmx::errcode e = ctx_.env.ExecuteFileSQL(*q, *f, *v, *r);
        if (e == 0 && rows)
            for (fmx::uint32 i = 0; i < r->Size(); ++i) {
                std::vector<std::string> row;
                for (fmx::uint32 c = 0; c < r->At(i).Size(); ++c) row.push_back(to_utf8(r->At(i).AtAsText(c)));
                rows->push_back(std::move(row));
            }
        return e;
    }
    Context& ctx_;
    std::string file_;
    int state_ = -1;
    std::chrono::steady_clock::time_point started_{};
};

// ---- Richtlinie, Ablagen ----------------------------------------------------------------------------------------------
std::string policy_path() {
    const std::string d = config_dir_path();
    return d.empty() ? d : (std::filesystem::u8path(d) / "workflow-policy.json").u8string();
}
Policy load_policy() {
    const std::string p = policy_path();
    std::error_code ec;
    if (p.empty() || !std::filesystem::exists(std::filesystem::u8path(p), ec)) return {};
    std::ifstream in(std::filesystem::u8path(p), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    if (!in) throw Error(err::WorkflowStorage, "workflow-policy.json ist nicht lesbar");
    Value v;
    try {
        v = json::parse(ss.str());
    } catch (const Error& e) {  // eine unlesbare Richtlinie hebt keine Grenze auf
        throw Error(err::WorkflowStorage, std::string("workflow-policy.json ist kein gültiges JSON: ") + e.what());
    }
    return policy_from(v);
}

std::string get_text(const fmx::ExprEnv& env, short what) {
    fmx::DataUniquePtr d;
    return env.EvaluateGetFunction(what, *d) == 0 ? to_utf8(d->GetAsText()) : std::string();
}
std::string utc_now() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

// Eigene Workflows des Anwenders. In FileMaker Pro trennt schon das Benutzerkonto des Rechners; auf dem Server laufen alle
// Clients unter demselben Konto, dort trennt der Ordner nach Datei und FileMaker-Konto.
std::string user_folder(const Context& ctx) {
    namespace fs = std::filesystem;
    const std::string d = config_dir_path();
    if (d.empty()) return d;
    const fs::path base = fs::u8path(d) / "workflows";
    if (has_user_interface()) return (base / "user").u8string();
    const std::string who = current_file_name(ctx.env) + "\n" + get_text(ctx.env, fmx::ExprEnv::kGet_AccountName);
    return (base / ("server-" + sha256_hex(who).substr(0, 24))).u8string();
}

class Workspace {  // alles, was ein Aufruf braucht; lebt nur während des Aufrufs
public:
    explicit Workspace(Context& ctx)
        : policy(load_policy()), session(session_of(ctx)), solution(ctx), user("user", user_folder(ctx)), shared("shared", policy.sharedFolder) {
        std::vector<Store*> stores{&session->store, &solution};
        if (!config_dir_path().empty()) stores.push_back(&user);
        if (!policy.sharedFolder.empty()) stores.push_back(&shared);
        for (Store* s : stores) scopes.push_back(s->scope());
        registry = std::make_unique<Registry>(stores, policy, utc_now(), get_text(ctx.env, fmx::ExprEnv::kGet_AccountName));
    }
    Policy policy;
    std::shared_ptr<SessionData> session;
    SolutionStore solution;
    FolderStore user, shared;
    std::vector<std::string> scopes;
    std::unique_ptr<Registry> registry;
};

// ---- Host ---------------------------------------------------------------------------------------------------------------
class FileMakerHost : public Host {
public:
    FileMakerHost(Context& ctx, Workspace& ws) : ctx_(ctx), ws_(ws), token_(new_id()) {}

    char decimal() override {
        fmx::TextUniquePtr e;
        fmx::DataUniquePtr d;
        assign_utf8(*e, "GetAsText ( 1 / 2 )");
        if (ctx_.env.Evaluate(*e, *d) != 0) return '.';
        *locale_ = d->GetLocale();
        return to_utf8(d->GetAsText()).find(',') != std::string::npos ? ',' : '.';
    }
    const fmx::Locale& locale() const { return *locale_; }
    std::string value_ref(size_t index) override { return "GFM ( \"~wf\" ; \"" + token_ + "\" ; " + std::to_string(index) + " )"; }

    Datum evaluate(const std::string& expression, const std::vector<Datum>& values) override {
        fmx::TextUniquePtr e;
        assign_utf8(*e, expression);
        fmx::DataUniquePtr out;
        fmx::errcode rc;
        {
            const Published p(token_, values);
            rc = ctx_.env.Evaluate(*e, *out);
        }
        if (rc != 0) {
            const char* why = rc == 102                  ? " (Feld oder Funktion ohne Parameter unbekannt)"
                              : rc == 106                ? " (Tabellenauftreten im Kontext des Aufrufers nicht erreichbar)"
                              : rc == 15                 ? " (Division durch null)"
                              : rc == 1208 || rc == 1224 ? " (Funktion unbekannt: Plugin nicht geladen, falscher Name oder FileMaker zu alt)"
                              : rc >= 1200 && rc < 1300  ? " (Formel fehlerhaft)"
                                                         : "";
            throw Error(err::WorkflowStep, "FileMaker-Fehler " + std::to_string(rc) + why, json::object({{"fmError", std::to_string(rc)}}));
        }
        return from_fm(*out);
    }

    Datum call_core(const std::string& function, const std::vector<Datum>& args) override {
        fmx::DataVectUniquePtr v;
        for (const auto& a : args) {
            fmx::DataUniquePtr d;
            to_fm(a, *d, *locale_);
            v->PushBack(*d);
        }
        fmx::DataUniquePtr out;
        invoke_function(ctx_.env, function, *v, 0, *out);
        return from_fm(*out);
    }

    std::vector<PluginInfo> plugins() override {
        if (!pluginsRead_) plugins_ = installed_plugins(ctx_.env), pluginsRead_ = true;
        return plugins_;
    }

    static std::vector<PluginInfo> installed_plugins(const fmx::ExprEnv& env) {
        std::vector<PluginInfo> out;
        const std::string j = get_text(env, fmx::ExprEnv::kGet_InstalledFMPluginsAsJSON);  // seit FileMaker 19.2.2
        if (!j.empty() && j[0] == '{') try {
                const Value v = json::parse(j);
                if (const Value* l = v.get("plugins"); l && l->is(T::Array)) {
                    for (const auto& p : l->items) {
                        PluginInfo i;
                        i.name = wf::text_of(&p, "name");
                        i.id = wf::text_of(&p, "id");
                        i.version = wf::text_of(&p, "version");
                        i.state = wf::text_of(&p, "state");
                        i.description = wf::text_of(&p, "description");
                        i.path = wf::text_of(&p, "filepath");
                        out.push_back(std::move(i));
                    }
                    return out;
                }
            } catch (const Error&) {
            }
        std::stringstream ss(get_text(env, fmx::ExprEnv::kGet_InstalledFMPlugins));  // Name;Version;Zustand
        for (std::string line; std::getline(ss, line, '\r');) {
            const size_t a = line.find(';'), b = line.rfind(';');
            if (a == std::string::npos || a == b) continue;
            out.push_back({line.substr(0, a), "", line.substr(a + 1, b - a - 1), line.substr(b + 1), "", ""});
        }
        return out;
    }

    bool resolve(const std::string& nameOrId, Resolved& out) override {
        // Ein Lauf arbeitet mit einem festen Stand: Änderungen anderer Anwender wirken erst beim nächsten Aufruf
        const std::string key = utf::to_lower_ascii(nameOrId);
        const auto it = resolved_.find(key);
        if (it != resolved_.end()) {
            if (it->second) out = *it->second;
            return it->second != nullptr;
        }
        auto r = std::make_shared<Resolved>();
        if (!ws_.registry->resolve(nameOrId, *r)) r.reset();
        resolved_[key] = r;
        if (r) out = *r;
        return r != nullptr;
    }

    bool core_function(const std::string& f, int& lo, int& hi) override {
        const FunctionInfo* i = find_function(f);
        if (!i) return false;
        lo = i->minArgs, hi = i->maxArgs;
        return true;
    }
    std::string version(const std::string& what) override { return what == "gfmCore" ? std::string(kVersion) : runtime().appVersion; }
    long long now_ms() override { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void log(const std::string& level, const std::string& text) override { write_log(level, text); }

private:
    fmx::LocaleUniquePtr locale_;  // Gebietsschema der Datei, setzt decimal() zu Beginn jedes Laufs
    Context& ctx_;
    Workspace& ws_;
    std::string token_;
    std::map<std::string, std::shared_ptr<Resolved>> resolved_;
    std::vector<PluginInfo> plugins_;
    bool pluginsRead_ = false;
};

// ---- Parameter ----------------------------------------------------------------------------------------------------------
Value json_arg(Context& ctx, fmx::uint32 i, const char* name) {
    const std::string t = ctx.args.text(i);
    if (t.empty()) return {};
    try {
        return json::parse(t);
    } catch (const Error& e) {
        throw Error(err::InvalidParameter, std::string(name) + ": " + e.what(), e.detail);
    }
}
Value options(Context& ctx, fmx::uint32 i, std::initializer_list<const char*> known) {
    const Value o = json_arg(ctx, i, "optionen");
    if (o.is(T::Null)) return object();
    if (!o.is(T::Object)) throw Error(err::InvalidParameter, "optionen: JSON-Objekt erwartet");
    for (const auto& m : o.members)
        if (std::none_of(known.begin(), known.end(), [&](const char* k) { return m.first == k; })) {
            std::string l;
            for (const char* k : known) l += (l.empty() ? "" : ", ") + std::string(k);
            throw Error(err::InvalidParameter, "optionen: unbekannte Angabe „" + m.first + "“ (möglich: " + l + ")");
        }
    return o;
}
// Ausdruck oder Text: { … }, [ … ] und Zahlen als JSON, alles andere als Text
Value loose_arg(Context& ctx, fmx::uint32 i) {
    const std::string t = ctx.args.text(i);
    if (t.empty()) return {};
    if (t[0] == '{' || t[0] == '[') return json_arg(ctx, i, "Angabe");
    if (ctx.args.data(i).GetNativeType() == fmx::Data::kDTNumber || t.find_first_not_of("0123456789") == std::string::npos) return num(ctx.args.integer(i, 0));
    return str(t);
}
unsigned allow_of(const Value& o) { return o.get("allow") ? effects_from(*o.get("allow"), "allow") : 0; }
bool is_handle(const std::string& s) { return s.rfind("draft-", 0) == 0; }

Draft get_draft(Workspace& ws, const std::string& handle) {
    const std::lock_guard<std::mutex> l(ws.session->m);
    const auto it = ws.session->drafts.find(handle);
    if (it == ws.session->drafts.end())
        throw Error(err::WorkflowDraftUnknown, "Der Entwurf „" + handle + "“ ist in dieser Sitzung und Datei nicht geöffnet (Workflow.New oder Workflow.Edit)");
    return it->second;
}
std::string open_draft(Workspace& ws, Draft d) {
    const std::lock_guard<std::mutex> l(ws.session->m);
    if (ws.session->drafts.size() >= 200) throw Error(err::WorkflowLimit, "Zu viele offene Entwürfe: nicht mehr benötigte mit Workflow.Discard schließen");
    const std::string h = "draft-" + new_id();
    ws.session->drafts[h] = std::move(d);
    return h;
}
template <typename F>
void change_draft(Context& ctx, F f) {
    const auto s = session_of(ctx);
    const std::string h = ctx.args.required(0, "entwurf");
    const std::lock_guard<std::mutex> l(s->m);
    const auto it = s->drafts.find(h);
    if (it == s->drafts.end()) throw Error(err::WorkflowDraftUnknown, "Der Entwurf „" + h + "“ ist in dieser Sitzung und Datei nicht geöffnet (Workflow.New oder Workflow.Edit)");
    Value copy = it->second.definition;  // eine abgelehnte Änderung lässt den Entwurf, wie er war
    f(copy);
    it->second.definition = std::move(copy);
}

struct Subject {  // Entwurf, Definition oder gespeicherter Workflow
    Value definition;
    bool stored = false;
    Found found;
};
Subject subject(Context& ctx, Workspace& ws, fmx::uint32 i, fmx::uint32 scopeIndex) {
    const std::string t = ctx.args.required(i, "workflow");
    Subject s;
    const size_t a = t.find_first_not_of(" \t\r\n");
    if (is_handle(t)) s.definition = get_draft(ws, t).definition;
    else if (a != std::string::npos && t[a] == '{') s.definition = normalize(json_arg(ctx, i, "definition"));
    else {
        s.found = ws.registry->require(t, ctx.args.text(scopeIndex));
        s.definition = s.found.record.current();
        s.stored = true;
    }
    return s;
}

Datum datum_arg(Context& ctx, fmx::uint32 i) { return from_fm(ctx.args.data(i)); }

// name ; wert ; name ; wert …
void pairs(Context& ctx, fmx::uint32 first, Arguments& out) {
    const fmx::uint32 n = ctx.args.size();
    if (n <= first) return;
    if ((n - first) % 2 != 0) throw Error(err::WorkflowParameter, "Parameter paarweise angeben: name ; wert ; name ; wert");
    for (fmx::uint32 i = first; i + 1 < n; i += 2) {
        const std::string name = ctx.args.required(i, "name");
        out.erase(std::remove_if(out.begin(), out.end(), [&](const auto& x) { return x.first == name; }), out.end());  // der Einzelwert geht vor
        out.emplace_back(name, datum_arg(ctx, i + 1));
    }
}
void named(const Value& o, Arguments& out) {
    if (o.is(T::Null)) return;
    if (!o.is(T::Object)) throw Error(err::WorkflowParameter, "Parameter als JSON-Objekt angeben, z. B. { \"datei\":\"a.pdf\" }");
    for (const auto& [k, v] : o.members) out.emplace_back(k, literal(v));
}

// Führt aus, legt das Protokoll der Sitzung ab und liefert das Ergebnis oder wirft den Fehler
void execute(Context& ctx, Workspace& ws, FileMakerHost& host, const Resolved& r, const Arguments& args) {
    RunResult x = run(host, r, args, {}, ws.policy);
    put(x.report, "scope", str(r.scope));
    {
        const std::lock_guard<std::mutex> l(ws.session->m);
        ws.session->lastRun = json::serialize(x.report);
    }
    if (!x.ok) throw Error(*x.error);
    clear_session(ctx.env.SessionID());  // abgefangene Fehler einzelner Schritte sind kein letzter Fehler
    to_fm(x.value, ctx.result, host.locale());
}

Value saved(const Record& r, const std::string& scope, const Validation& v) {
    Value o = object();
    put(o, "id", str(r.id));
    put(o, "name", str(r.name));
    put(o, "scope", str(scope));
    put(o, "status", str(r.has_release() ? (r.has_draft() ? "changed" : "released") : "draft"));
    put(o, "version", str(wf::text_of(&r.current(), "version")));
    put(o, "revision", num(r.revision));
    put(o, "sha256", str(definition_hash(r.current())));
    const Value c = v.value();
    for (const auto& [k, x] : c.members) put(o, k, x);
    return o;
}
void answer(Context& ctx, const Value& v) { set_text(ctx.result, json::serialize(v)); }
std::string scope_or(Context& ctx, fmx::uint32 i, const char* fallback) {
    const std::string s = utf::to_lower_ascii(ctx.args.text(i));
    return s.empty() ? fallback : s;
}
CoreInfo core_only() {
    CoreInfo c;
    c.function = [](const std::string& f, int& lo, int& hi) {
        const FunctionInfo* i = find_function(f);
        if (!i) return false;
        lo = i->minArgs, hi = i->maxArgs;
        return true;
    };
    return c;
}

// ---- Verwaltung -----------------------------------------------------------------------------------------------------------
void wf_plugins(Context& ctx) {
    const Value o = options(ctx, 0, {"paths"});
    Value out = array();
    for (const auto& p : FileMakerHost::installed_plugins(ctx.env)) {
        Value v = object();
        put(v, "name", str(p.name));
        put(v, "id", str(p.id));
        put(v, "version", str(p.version));
        put(v, "state", str(p.state));
        put(v, "enabled", boolean(p.enabled()));
        std::string provider;
        for (const auto& b : builtin_providers())
            if (!b.plugin.empty() && find_plugin({p}, b.plugin)) provider = b.id;
        if (utf::to_lower_ascii(p.name) == "gfm core") provider = "gfm";
        put(v, "provider", str(provider));  // leer: Aufrufform in requires.plugins beschreiben
        if (!p.description.empty()) put(v, "description", str(p.description));
        if (flag_of(&o, "paths")) put(v, "path", str(p.path));
        out.items.push_back(std::move(v));
    }
    answer(ctx, out);
}

void wf_functions(Context& ctx) {
    const std::string id = utf::to_lower_ascii(ctx.args.required(0, "anbieter")), search = utf::to_lower_ascii(ctx.args.text(1));
    const auto hit = [&](const std::string& s) { return search.empty() || utf::to_lower_ascii(s).find(search) != std::string::npos; };
    Value list = array();
    const auto add = [&](const std::string& name, unsigned effects) -> Value& {
        Value v = object();
        put(v, "function", str(name));
        put(v, "effects", effects_value(effects));
        list.items.push_back(std::move(v));
        return list.items.back();
    };
    if (id == "filemaker") {
        for (const auto& f : native_functions())
            if (hit(f.name)) {
                Value& v = add(f.name, f.effects);
                put(v, "group", str(f.group));
                put(v, "since", str(f.since));
                if (f.formulaOnly) put(v, "calculateOnly", boolean(true));
            }
    } else if (id == "gfm") {
        for (const FunctionInfo* f : all_functions()) {
            const CoreEffect e = core_effect(f->name, static_cast<size_t>(f->minArgs));
            if (!e.allowed || !hit(f->name + " " + f->description)) continue;
            Value& v = add(f->name, e.effects);
            put(v, "group", str(f->name.substr(0, f->name.find('.'))));
            put(v, "signature", str(f->signature));
            put(v, "description", str(f->description));
        }
    } else if (id == "workflow") {
        Workspace ws(ctx);
        std::set<std::string> seen;
        const Value all = ws.registry->list("");
        for (const auto& w : all.items) {
            const std::string name = wf::text_of(&w, "name");
            if (wf::text_of(&w, "status") == "draft" || !hit(name) || !seen.insert(utf::to_lower_ascii(name)).second) continue;
            Value& v = add(name, w.get("grants") ? effects_from(*w.get("grants"), "grants") : 0);
            put(v, "description", str(wf::text_of(&w, "description")));
            put(v, "scope", str(wf::text_of(&w, "scope")));
        }
    } else {
        const Provider* p = find_provider(builtin_providers(), id);
        if (!p) throw Error(err::InvalidParameter, "Unbekannter Anbieter „" + id + "“ (möglich: filemaker, gfm, workflow, mbs, baseelements)");
        const PluginInfo* i = nullptr;
        const auto installed = FileMakerHost::installed_plugins(ctx.env);
        i = find_plugin(installed, p->plugin);
        if (!i || !i->enabled()) throw Error(err::WorkflowPluginMissing, "Das Plugin " + p->plugin + " ist nicht installiert oder nicht aktiviert");
        if (p->listFunction.empty())
            throw Error(err::InvalidParameter, "Das Plugin " + p->plugin + " bietet keine Liste seiner Funktionen; Funktionsnamen aus seiner Dokumentation eintragen");
        Workspace ws(ctx);
        FileMakerHost host(ctx, ws);
        const Datum d = host.evaluate(p->function + " ( " + fm_string_literal(p->listFunction) + " )", {});
        for (const auto& prefix : p->errorPrefixes)  // z. B. ohne Lizenz: melden statt eine leere Liste zu liefern
            if (d.text.rfind(prefix, 0) == 0) throw Error(err::WorkflowStep, d.text, json::object({{"provider", json::quote(p->id)}}));
        std::string line;
        for (const char c : d.text + "\r") {
            if (c != '\r' && c != '\n') line += c;
            else if (!line.empty()) {
                if (hit(line) && foreign_name_problem(*p, line).empty()) add(line, kUndeclared);
                line.clear();
            }
        }
    }
    answer(ctx, list);
}

void wf_validate(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Subject s = subject(ctx, ws, 0, 1);
    Value v = validate(s.definition, ws.policy, host.core_info()).value();
    put(v, "name", str(wf::text_of(&s.definition, "name")));
    put(v, "sha256", str(definition_hash(s.definition)));
    answer(ctx, v);
}

void wf_register(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value def = json_arg(ctx, 0, "definition"), o = options(ctx, 2, {"release", "allow"});
    if (!def.is(T::Object)) throw Error(err::MissingParameter, "Parameter fehlt: definition (JSON-Objekt)");
    const std::string scope = scope_or(ctx, 1, "user");
    // Mit „release“ entweder ganz oder gar nicht: erst prüfen, dann speichern
    const Validation v = validate(normalize(def), ws.policy, host.core_info());
    if (flag_of(&o, "release")) require_valid(v, wf::text_of(&def, "name"));
    Record r = ws.registry->add(def, scope, "own");
    if (flag_of(&o, "release")) try {
            r = ws.registry->release(ws.registry->require(r.id, scope), allow_of(o), "", host.core_info());
        } catch (const Error&) {
            ws.registry->remove(ws.registry->require(r.id, scope), 0);
            throw;
        }
    answer(ctx, saved(r, scope, v));
}

void wf_update(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value o = options(ctx, 3, {"revision", "force", "release", "allow"});
    const Found f = ws.registry->require(ctx.args.required(0, "name"), ctx.args.text(2));
    const Value def = json_arg(ctx, 1, "definition");
    if (!def.is(T::Object)) throw Error(err::MissingParameter, "Parameter fehlt: definition (JSON-Objekt)");
    const Value* rev = o.get("revision");
    Record r = ws.registry->update(f, def, rev ? rev->integer(0) : 0, flag_of(&o, "force"));
    const std::string scope = f.store->scope();
    if (flag_of(&o, "release")) r = ws.registry->release(ws.registry->require(r.id, scope), allow_of(o), "", host.core_info());
    answer(ctx, saved(r, scope, validate(r.current(), ws.policy, host.core_info())));
}

void wf_execute(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const std::string name = ctx.args.required(0, "name");
    Resolved r;
    if (!host.resolve(name, r)) {
        const Found f = ws.registry->require(name, "");
        throw Error(err::WorkflowNotReleased, "Der Workflow „" + f.record.name + "“ ist noch nicht freigegeben (Workflow.Release)", json::object({{"id", json::quote(f.record.id)}}));
    }
    Arguments args;
    named(json_arg(ctx, 1, "parameter"), args);
    pairs(ctx, 2, args);
    execute(ctx, ws, host, r, args);
}

void wf_test(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value o = options(ctx, 2, {"allow", "scope"});
    const std::string t = ctx.args.required(0, "workflow");
    Resolved r;
    if (is_handle(t)) r.definition = get_draft(ws, t).definition;
    else if (t.find_first_not_of(" \t\r\n") != std::string::npos && t[t.find_first_not_of(" \t\r\n")] == '{') r.definition = normalize(json_arg(ctx, 0, "definition"));
    else r.definition = ws.registry->require(t, wf::text_of(&o, "scope")).record.current();
    r.id = wf::text_of(&r.definition, "id");
    r.name = wf::text_of(&r.definition, "name");
    Arguments args;
    named(json_arg(ctx, 1, "parameter"), args);
    pairs(ctx, 3, args);
    const RunResult x = run(host, r, args, {true, allow_of(o), true}, ws.policy);
    clear_session(ctx.env.SessionID());
    const std::string report = json::serialize(x.report);
    {
        const std::lock_guard<std::mutex> l(ws.session->m);
        ws.session->lastRun = report;
    }
    set_text(ctx.result, report);
}

void wf_last_run(Context& ctx) {
    const auto s = session_of(ctx);
    const std::lock_guard<std::mutex> l(s->m);
    set_text(ctx.result, s->lastRun);
}

void wf_list(Context& ctx) {
    Workspace ws(ctx);
    answer(ctx, ws.registry->list(scope_or(ctx, 0, "")));
}

void wf_info(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    answer(ctx, ws.registry->info(ws.registry->require(ctx.args.required(0, "name"), scope_or(ctx, 1, "")), host.core_info()));
}

void wf_delete(Context& ctx) {
    Workspace ws(ctx);
    const Found f = ws.registry->require(ctx.args.required(0, "name"), scope_or(ctx, 1, ""));
    ws.registry->remove(f, ctx.args.integer(2, 0));
    set_text(ctx.result, f.record.id);
}

void wf_revoke(Context& ctx) {
    Workspace ws(ctx);
    const Found f = ws.registry->require(ctx.args.required(0, "name"), scope_or(ctx, 1, ""));
    const Record r = ws.registry->revoke(f);
    answer(ctx, saved(r, f.store->scope(), validate(r.current(), ws.policy, core_only())));
}

void wf_import(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value o = options(ctx, 2, {"onConflict"});
    (void)ctx.args.required(0, "json");
    const std::string c = wf::text_of(&o, "onConflict");
    answer(ctx, ws.registry->import(json_arg(ctx, 0, "json"), scope_or(ctx, 1, "user"), c.empty() ? "fail" : c, host.core_info()));
}

void wf_export(Context& ctx) {
    Workspace ws(ctx);
    const Value o = options(ctx, 2, {"library", "draft"});
    const std::string what = ctx.args.required(0, "name"), scope = scope_or(ctx, 1, "");
    const bool draft = flag_of(&o, "draft");
    std::vector<Record> records;
    if (is_handle(what)) {
        Record r;
        r.draft = get_draft(ws, what).definition;
        records.push_back(std::move(r));
    } else if (what == "*") {
        const Value all = ws.registry->list(scope);
        for (const auto& w : all.items) records.push_back(ws.registry->require(wf::text_of(&w, "id"), wf::text_of(&w, "scope")).record);
    } else {
        std::string line;
        for (const char c : what + "\r") {  // ein Name oder eine Liste von Namen
            if (c != '\r' && c != '\n') line += c;
            else if (!line.empty()) records.push_back(ws.registry->require(line, scope).record), line.clear();
        }
    }
    if (draft)
        for (auto& r : records)
            if (r.has_draft()) r.released = Value{};
    const std::string library = wf::text_of(&o, "library");
    if (library.empty() && records.size() == 1 && what != "*") return answer(ctx, records[0].has_release() ? *records[0].released.get("definition") : records[0].draft);
    answer(ctx, ws.registry->library(records, library.empty() ? "Workflow-Bibliothek" : library));
}

void wf_dependencies(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Subject s = subject(ctx, ws, 0, 1);
    const Validation v = validate(s.definition, ws.policy, host.core_info());
    const auto installed = host.plugins();
    Value out = object(), plugins = array(), functions = array(), workflows = array(), missing = array();
    std::set<std::string> seen;
    std::map<std::string, std::string> needed;
    std::string fm = "19.0";  // älteste unterstützte Version
    const auto all = reach(s.definition, host.core_info().resolver);
    for (size_t q = 0; q < all.size(); ++q) {  // auch über verschachtelte Workflows hinweg
        const Reached& w = all[q];
        if (q > 0) {
            Value x = object();
            put(x, "name", str(w.name));
            put(x, "released", boolean(w.released));
            if (w.released) put(x, "scope", str(w.workflow.scope));
            workflows.items.push_back(std::move(x));
            if (!w.released) continue;
        }
        const Value& d = w.workflow.definition;
        for (const auto& m : missing_plugins(d, installed))
            if (seen.insert("m" + wf::text_of(&m, "plugin")).second) missing.items.push_back(m);
        const Validation x = q == 0 ? v : validate(d, ws.policy, host.core_info());
        for (const auto& u : x.usages) {
            const NativeFunction* n = u.provider == "filemaker" ? native_function(u.function) : nullptr;
            if (n && compare_versions(n->since, fm) > 0) fm = n->since;
            if (!seen.insert("f" + u.provider + "|" + u.function).second) continue;
            Value f = object();
            put(f, "provider", str(u.provider));
            put(f, "function", str(u.function));
            put(f, "effects", effects_value(u.effects));
            if (q > 0) put(f, "through", str(w.name));
            functions.items.push_back(std::move(f));
        }
        for (const auto& [plugin, version] : required_plugins(d)) {
            std::string& m = needed[plugin];
            if (compare_versions(version, m) > 0) m = version;
        }
    }
    for (const auto& [plugin, version] : needed) {
        const PluginInfo* i = find_plugin(installed, plugin);
        Value x = object();
        put(x, "plugin", str(plugin));
        put(x, "minVersion", str(version));
        put(x, "installedVersion", str(i ? i->version : ""));
        put(x, "state", str(i ? i->state : "Missing"));
        plugins.items.push_back(std::move(x));
    }
    put(out, "name", str(wf::text_of(&s.definition, "name")));
    put(out, "ready", boolean(missing.items.empty() && v.valid() && std::all_of(all.begin(), all.end(), [](const Reached& r) { return r.released; })));
    put(out, "effects", effects_value(v.effects));
    put(out, "plugins", std::move(plugins));
    put(out, "missing", std::move(missing));
    put(out, "workflows", std::move(workflows));
    put(out, "functions", std::move(functions));
    put(out, "minimumFileMaker", str(fm));
    put(out, "usedBy", ws.registry->used_by(wf::text_of(&s.definition, "name")));
    answer(ctx, out);
}

// Name, Liste von Namen oder "*". Ein einzelner Name liefert ein Objekt, sonst eine Liste (für tools/list oder tools: [ … ]).
void wf_tool_schema(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const std::string what = ctx.args.required(0, "name"), format = ctx.args.text(1), scope = scope_or(ctx, 2, "");
    const bool marks = format.empty() || utf::to_lower_ascii(format) == "mcp";  // nur dieses Format kann „nicht ausführbar“ ausdrücken
    const auto blocker = [](const ToolInfo& i) { return i.blockers.items.empty() ? std::string() : wf::text_of(&i.blockers.items[0], "message"); };
    Value list = array();
    if (what == "*") {  // alle freigegebenen; bei gleichem Namen gilt wie beim Aufruf die erste Ablage
        std::set<std::string> seen;
        const Value all = ws.registry->list(scope);
        for (const auto& w : all.items) {
            if (wf::text_of(&w, "status") == "draft" || !seen.insert(utf::to_lower_ascii(wf::text_of(&w, "name"))).second) continue;
            const Found f = ws.registry->require(wf::text_of(&w, "id"), wf::text_of(&w, "scope"));
            const ToolInfo i = tool_info(f.record, f.store->scope(), host, ws.policy);
            if (marks || i.blockers.items.empty()) list.items.push_back(tool_schema(i, format));
        }
        return answer(ctx, list);
    }
    std::string line;
    size_t names = 0;
    for (const char c : what + "\r") {
        if (c != '\r' && c != '\n') {
            line += c;
            continue;
        }
        if (line.empty()) continue;
        ++names;
        // Beschrieben wird, was ein Aufruf ausführen würde: Eine Freigabe geht vor einem Entwurf in einer vorrangigen Ablage
        Found f = ws.registry->require(line, scope);
        if (!f.record.has_release() && scope.empty())
            for (const auto& s : ws.scopes) {
                Found g;
                if (ws.registry->find(line, s, g) && g.record.has_release()) {
                    f = std::move(g);
                    break;
                }
            }
        const ToolInfo i = tool_info(f.record, f.store->scope(), host, ws.policy);
        if (!marks && !i.blockers.items.empty())
            throw Error(i.released ? err::WorkflowInvalid : err::WorkflowNotReleased, "„" + f.record.name + "“ ist nicht ausführbar: " + blocker(i));
        list.items.push_back(tool_schema(i, format));
        line.clear();
    }
    answer(ctx, names == 1 ? list.items[0] : list);
}

// ---- Builder ----------------------------------------------------------------------------------------------------------------
void wf_new(Context& ctx) {
    Workspace ws(ctx);
    Draft d;
    d.definition = builder::create(ctx.args.required(0, "name"));
    if (const Value info = json_arg(ctx, 1, "angaben"); !info.is(T::Null)) builder::set_info(d.definition, info);
    set_text(ctx.result, open_draft(ws, std::move(d)));
}
void wf_edit(Context& ctx) {
    Workspace ws(ctx);
    const Subject s = subject(ctx, ws, 0, 1);
    Draft d;
    d.definition = normalize(s.definition);
    // JSON mit der ID eines gespeicherten Workflows (z. B. von Hand geändertes Workflow.Export) gehört wieder zu diesem
    bool stored = s.stored;
    Found f = s.found;
    if (!stored) stored = ws.registry->find(wf::text_of(&d.definition, "id"), ctx.args.text(1), f) && f.record.id == wf::text_of(&d.definition, "id");
    if (stored) d.scope = f.store->scope(), d.record = f.record.id, d.revision = f.record.revision;
    set_text(ctx.result, open_draft(ws, std::move(d)));
}
void wf_set_info(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::set_info(d, json_arg(ctx, 1, "angaben")); });
    set_number(ctx.result, 1);
}
void wf_add_parameter(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::add_parameter(d, ctx.args.required(1, "name"), ctx.args.text(2), json_arg(ctx, 3, "angaben")); });
    set_number(ctx.result, 1);
}
void wf_remove_parameter(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::remove_parameter(d, ctx.args.required(1, "name")); });
    set_number(ctx.result, 1);
}
void wf_add_step(Context& ctx) {
    std::string id;
    change_draft(ctx, [&](Value& d) { id = builder::add_step(d, json_arg(ctx, 1, "schritt"), loose_arg(ctx, 2)); });
    set_text(ctx.result, id);
}
void wf_update_step(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::update_step(d, ctx.args.required(1, "schrittID"), json_arg(ctx, 2, "änderungen")); });
    set_number(ctx.result, 1);
}
void wf_remove_step(Context& ctx) {
    Value removed;
    change_draft(ctx, [&](Value& d) { removed = builder::remove_step(d, ctx.args.required(1, "schrittID")); });
    answer(ctx, removed);  // zum Wiedereinfügen
}
void wf_move_step(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::move_step(d, ctx.args.required(1, "schrittID"), loose_arg(ctx, 2)); });
    set_number(ctx.result, 1);
}
void wf_add_condition(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::add_condition(d, ctx.args.required(1, "schrittID"), json_arg(ctx, 2, "bedingung")); });
    set_number(ctx.result, 1);
}
void wf_set_return(Context& ctx) {
    change_draft(ctx, [&](Value& d) { builder::set_return(d, loose_arg(ctx, 1), ctx.args.text(2)); });
    set_number(ctx.result, 1);
}
void wf_preview(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Subject s = subject(ctx, ws, 0, 1);
    answer(ctx, preview(s.definition, validate(s.definition, ws.policy, host.core_info())));
}

Record save_draft(Workspace& ws, const std::string& handle, const std::string& scope, bool force) {
    Draft d = get_draft(ws, handle);
    Record r;
    if (d.record.empty() || (!scope.empty() && scope != d.scope)) {
        d.scope = scope.empty() ? d.scope : scope;
        r = ws.registry->add(d.definition, d.scope, "own");
    } else {
        r = ws.registry->update(ws.registry->require(d.record, d.scope), d.definition, d.revision, force);
    }
    d.record = r.id;
    d.revision = r.revision;
    const std::lock_guard<std::mutex> l(ws.session->m);
    if (const auto it = ws.session->drafts.find(handle); it != ws.session->drafts.end()) it->second = d;
    return r;
}
void wf_save(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value o = options(ctx, 2, {"force"});
    const std::string h = ctx.args.required(0, "entwurf");
    const Record r = save_draft(ws, h, scope_or(ctx, 1, ""), flag_of(&o, "force"));
    answer(ctx, saved(r, get_draft(ws, h).scope, validate(r.current(), ws.policy, host.core_info())));
}
void wf_release(Context& ctx) {
    Workspace ws(ctx);
    FileMakerHost host(ctx, ws);
    const Value o = options(ctx, 2, {"allow", "confirm"});
    const std::string what = ctx.args.required(0, "name");
    std::string key = what, scope = scope_or(ctx, 1, "");
    if (is_handle(what)) {
        const Record r = save_draft(ws, what, scope, false);
        key = r.id, scope = get_draft(ws, what).scope;
    }
    const Found f = ws.registry->require(key, scope);
    const Record r = ws.registry->release(f, allow_of(o), wf::text_of(&o, "confirm"), host.core_info());
    if (is_handle(what)) {
        const std::lock_guard<std::mutex> l(ws.session->m);
        if (const auto it = ws.session->drafts.find(what); it != ws.session->drafts.end()) it->second.revision = r.revision;
    }
    write_log("info", "Workflow freigegeben: " + r.name + " (" + f.store->scope() + ")");
    answer(ctx, saved(r, f.store->scope(), validate(r.current(), ws.policy, host.core_info())));
}
void wf_discard(Context& ctx) {
    const auto s = session_of(ctx);
    const std::lock_guard<std::mutex> l(s->m);
    set_number(ctx.result, static_cast<long long>(s->drafts.erase(ctx.args.required(0, "entwurf"))));
}

const char* const kSchemaText =
#include "workflow/schema.inc"
    ;
void wf_schema(Context& ctx) { set_text(ctx.result, kSchemaText); }

void wf_policy(Context& ctx) {
    Workspace ws(ctx);
    Value v = policy_value(ws.policy);
    std::error_code ec;
    const std::string p = policy_path();
    put(v, "file", str(p));
    put(v, "fileExists", boolean(!p.empty() && std::filesystem::exists(std::filesystem::u8path(p), ec)));
    Value scopes = array();
    for (const auto& s : ws.scopes)
        if (s != "solution" || ws.solution.available()) scopes.items.push_back(str(s));
    put(v, "scopes", std::move(scopes));
    answer(ctx, v);
}

bool in_namespace(const std::string& name, const Policy& p) {
    const std::string n = utf::to_lower_ascii(namespace_of(name));
    return std::any_of(p.namespaces.begin(), p.namespaces.end(), [&](const std::string& x) { return utf::to_lower_ascii(x) == n; });
}
}  // namespace

// Holt einen Wert der laufenden Auswertung: GFM ( "~wf" ; kennung ; nummer ). Kein angemeldeter Befehl.
void workflow_value(const fmx::DataVect& parms, fmx::Data& result) {
    Datum d;
    {
        const std::lock_guard<std::mutex> l(g_valueMutex);
        const auto it = parms.Size() == 3 ? g_values.find(to_utf8(parms.AtAsText(1))) : g_values.end();
        const long i = parms.Size() == 3 ? static_cast<long>(parms.AtAsNumber(2).AsLong()) : -1;
        if (it == g_values.end() || i < 0 || static_cast<size_t>(i) >= it->second.back()->size())
            throw Error(err::UnknownFunction, "Interner Aufruf der Workflow Engine außerhalb eines Laufs");
        d = (*it->second.back())[static_cast<size_t>(i)];
    }
    to_fm(d, result, parms.At(0).GetLocale());
}

// GFM ( "Custom.PDF.Archive" ; … ): nur Namen, die gFM Core selbst nicht kennt und deren Namensraum freigegeben ist.
bool workflow_direct(Context& ctx, const std::string& name) {
    std::string dotted = name;  // auch der Werkzeugname "Custom-PDF-Archive"
    std::replace(dotted.begin(), dotted.end(), '-', '.');
    if (dotted.find('.') == std::string::npos) return false;
    Workspace ws(ctx);
    if (!in_namespace(dotted, ws.policy)) return false;
    FileMakerHost host(ctx, ws);
    Resolved r;
    if (!host.resolve(name, r)) {
        Found f;
        if (!ws.registry->find(name, "", f)) return false;
        throw Error(err::WorkflowNotReleased, "Der Workflow „" + f.record.name + "“ ist noch nicht freigegeben (Workflow.Release)", json::object({{"id", json::quote(f.record.id)}}));
    }
    ctx.function = r.name;
    Arguments args;
    const fmx::uint32 n = ctx.args.size();
    bool byName = false;
    if (n == 1 && ctx.args.data(0).GetNativeType() == fmx::Data::kDTText) {  // ein JSON-Objekt = benannte Parameter
        const Value* ps = r.definition.get("parameters");
        const bool firstIsJson = ps && ps->is(T::Array) && !ps->items.empty() && wf::text_of(&ps->items[0], "type") == "json";
        const std::string t = ctx.args.text(0);
        const size_t a = t.find_first_not_of(" \t\r\n");
        if (!firstIsJson && a != std::string::npos && t[a] == '{') try {
                const Value o = json::parse(t);
                byName = true;
                named(o, args);
            } catch (const Error&) {
                if (byName) throw;  // gültiges JSON, aber unzulässige Parameter
            }
    }
    if (!byName)
        for (fmx::uint32 i = 0; i < n; ++i) args.emplace_back("", datum_arg(ctx, i));
    execute(ctx, ws, host, r, args);
    return true;
}

void workflow_release_session(fmx::ptrtype session) {
    const std::lock_guard<std::mutex> l(g_sessionMutex);
    for (auto it = g_sessions.begin(); it != g_sessions.end();) it = it->first.first == session ? g_sessions.erase(it) : std::next(it);
}
void workflow_shutdown() {
    const std::lock_guard<std::mutex> l(g_sessionMutex);
    g_sessions.clear();
}

void register_workflow_module() {
    register_function({"Workflow.Plugins", "Workflow.Plugins ( { optionen } )",
        "Installierte FileMaker-Plugins mit Version, Kennung und Zustand als JSON; optionen: paths = 1 nennt auch die Dateipfade",
        0, 1, "mac,win,linux", true, wf_plugins});
    register_function({"Workflow.Functions", "Workflow.Functions ( anbieter { ; suche } )",
        "Verfügbare Funktionen eines Anbieters mit ihrer Wirkung als JSON: filemaker, gfm, workflow oder mbs (fragt das Plugin)",
        1, 2, "mac,win,linux", true, wf_functions});
    register_function({"Workflow.Register", "Workflow.Register ( definition { ; ablage ; optionen } )",
        "Speichert eine Workflow-Definition (JSON) als neue Komfortfunktion; ablage: user (Vorgabe), session, solution, shared; optionen: release, allow",
        1, 3, "mac,win,linux", true, wf_register});
    register_function({"Workflow.Validate", "Workflow.Validate ( workflow { ; ablage } )",
        "Prüft eine Definition, einen Entwurf oder einen gespeicherten Workflow: Fehler, Warnungen und Wirkungen als JSON",
        1, 2, "mac,win,linux", true, wf_validate});
    register_function({"Workflow.Execute", "Workflow.Execute ( name { ; parameterJSON ; name1 ; wert1 ; ... } )",
        "Führt eine freigegebene Komfortfunktion aus und liefert ihr typisiertes Ergebnis; Container und genaue Werte als Paare name ; wert",
        1, -1, "mac,win,linux", true, wf_execute});
    register_function({"Workflow.List", "Workflow.List ( { ablage } )",
        "Gespeicherte Workflows mit Name, Version, Zustand, Herkunft und Ablage als JSON",
        0, 1, "mac,win,linux", true, wf_list});
    register_function({"Workflow.Info", "Workflow.Info ( name { ; ablage } )",
        "Einzelheiten eines Workflows: Parameter, Rückgabetyp, Freigabe, Wirkungen und Prüfergebnis als JSON",
        1, 2, "mac,win,linux", true, wf_info});
    register_function({"Workflow.Update", "Workflow.Update ( name ; definition { ; ablage ; optionen } )",
        "Speichert eine neue Fassung als Entwurf; die freigegebene läuft weiter. optionen: revision, force, release, allow",
        2, 4, "mac,win,linux", true, wf_update});
    register_function({"Workflow.Delete", "Workflow.Delete ( name { ; ablage ; revision } )",
        "Löscht einen gespeicherten Workflow und liefert seine ID; mit revision nur, wenn er seitdem unverändert ist",
        1, 3, "mac,win,linux", true, wf_delete});
    register_function({"Workflow.Import", "Workflow.Import ( json { ; ablage ; optionen } )",
        "Übernimmt einen Workflow oder eine Bibliothek als Entwurf, ohne etwas freizugeben; optionen: onConflict fail, skip, replace oder rename",
        1, 3, "mac,win,linux", true, wf_import});
    register_function({"Workflow.Export", "Workflow.Export ( name { ; ablage ; optionen } )",
        "Liefert die Definition eines Workflows oder Entwurfs als JSON; eine Liste von Namen oder * ergibt eine Bibliothek; optionen: library, draft",
        1, 3, "mac,win,linux", true, wf_export});
    register_function({"Workflow.Dependencies", "Workflow.Dependencies ( workflow { ; ablage } )",
        "Benötigte Plugins, Funktionen und Workflows, was davon fehlt und welche Workflows diesen verwenden, als JSON",
        1, 2, "mac,win,linux", true, wf_dependencies});
    register_function({"Workflow.ToolSchema", "Workflow.ToolSchema ( name { ; format ; ablage } )",
        "Maschinenlesbare Werkzeugbeschreibung für Tool Calling und MCP: Zweck, Parameter, Rückgabe, Voraussetzungen, Wirkungen und Berechtigungen; format: mcp, openai oder anthropic; name: auch Liste oder *",
        1, 3, "mac,win,linux", true, wf_tool_schema});
    register_function({"Workflow.New", "Workflow.New ( name { ; angaben } )",
        "Beginnt einen neuen Workflow und liefert die Kennung des Entwurfs für die Builder-Funktionen",
        1, 2, "mac,win,linux", true, wf_new});
    register_function({"Workflow.Edit", "Workflow.Edit ( workflow { ; ablage } )",
        "Öffnet einen gespeicherten Workflow oder eine JSON-Definition als Entwurf für die Builder-Funktionen",
        1, 2, "mac,win,linux", true, wf_edit});
    register_function({"Workflow.SetInfo", "Workflow.SetInfo ( entwurf ; angaben )",
        "Setzt Angaben eines Entwurfs: name, title, version, description, author, categories, tags, requires, limits, documentation, agent",
        2, 2, "mac,win,linux", true, wf_set_info});
    register_function({"Workflow.AddParameter", "Workflow.AddParameter ( entwurf ; name { ; typ ; angaben } )",
        "Fügt einen Eingabeparameter hinzu oder ersetzt ihn; angaben: required, default, description, position",
        2, 4, "mac,win,linux", true, wf_add_parameter});
    register_function({"Workflow.RemoveParameter", "Workflow.RemoveParameter ( entwurf ; name )",
        "Entfernt einen Eingabeparameter aus dem Entwurf",
        2, 2, "mac,win,linux", true, wf_remove_parameter});
    register_function({"Workflow.AddStep", "Workflow.AddStep ( entwurf ; schritt { ; position } )",
        "Fügt einen Arbeitsschritt (JSON) ein und liefert seine ID; position: Zahl oder JSON mit after, before, into und branch oder cleanup",
        2, 3, "mac,win,linux", true, wf_add_step});
    register_function({"Workflow.UpdateStep", "Workflow.UpdateStep ( entwurf ; schrittID ; änderungen )",
        "Ändert Angaben eines Arbeitsschritts (JSON); null entfernt eine Angabe",
        3, 3, "mac,win,linux", true, wf_update_step});
    register_function({"Workflow.RemoveStep", "Workflow.RemoveStep ( entwurf ; schrittID )",
        "Entfernt einen Arbeitsschritt und liefert ihn als JSON zurück",
        2, 2, "mac,win,linux", true, wf_remove_step});
    register_function({"Workflow.MoveStep", "Workflow.MoveStep ( entwurf ; schrittID ; position )",
        "Verschiebt einen Arbeitsschritt; position wie bei Workflow.AddStep, eine Zahl gilt in derselben Liste",
        3, 3, "mac,win,linux", true, wf_move_step});
    register_function({"Workflow.AddCondition", "Workflow.AddCondition ( entwurf ; schrittID ; bedingung )",
        "Legt fest, wann ein Arbeitsschritt läuft (JSON); eine leere Bedingung hebt sie auf",
        3, 3, "mac,win,linux", true, wf_add_condition});
    register_function({"Workflow.SetReturn", "Workflow.SetReturn ( entwurf ; ausdruck { ; typ } )",
        "Legt den Rückgabewert und seinen Typ fest, z. B. { \"ref\":\"steps.pdf\" } und container",
        2, 3, "mac,win,linux", true, wf_set_return});
    register_function({"Workflow.Preview", "Workflow.Preview ( workflow { ; ablage } )",
        "Zeigt den Ablauf lesbar mit Schrittliste, Wirkungen, Prüfergebnis und Prüfsumme (sha256) als JSON, ohne etwas auszuführen",
        1, 2, "mac,win,linux", true, wf_preview});
    register_function({"Workflow.Test", "Workflow.Test ( workflow { ; parameterJSON ; optionen ; name1 ; wert1 ; ... } )",
        "Probelauf mit Protokoll je Schritt: Schritte, die etwas ändern, werden nicht ausgeführt, außer optionen nennt ihre Wirkung in allow",
        1, -1, "mac,win,linux", true, wf_test});
    register_function({"Workflow.Save", "Workflow.Save ( entwurf { ; ablage ; optionen } )",
        "Speichert den Entwurf, ohne ihn freizugeben; optionen: force übergeht die Versionsprüfung",
        1, 3, "mac,win,linux", true, wf_save});
    register_function({"Workflow.Release", "Workflow.Release ( workflow { ; ablage ; optionen } )",
        "Gibt einen Workflow zur Ausführung frei; optionen: allow nennt die erlaubten Wirkungen, confirm die Prüfsumme aus der Vorschau (bei Importen Pflicht)",
        1, 3, "mac,win,linux", true, wf_release});
    register_function({"Workflow.Revoke", "Workflow.Revoke ( name { ; ablage } )",
        "Zieht die Freigabe zurück; der Workflow bleibt als Entwurf gespeichert",
        1, 2, "mac,win,linux", true, wf_revoke});
    register_function({"Workflow.Discard", "Workflow.Discard ( entwurf )",
        "Schließt einen Entwurf der Sitzung, ohne ihn zu speichern",
        1, 1, "mac,win,linux", true, wf_discard});
    register_function({"Workflow.LastRun", "Workflow.LastRun ( )",
        "Protokoll des letzten Laufs dieser Sitzung mit Zustand, Dauer und Fehler je Schritt als JSON",
        0, 0, "mac,win,linux", true, wf_last_run});
    register_function({"Workflow.Schema", "Workflow.Schema ( )",
        "JSON-Schema des Formats gfm-workflow, z. B. für Editoren und KI-Werkzeuge",
        0, 0, "mac,win,linux", true, wf_schema});
    register_function({"Workflow.Policy", "Workflow.Policy ( )",
        "Geltende Obergrenzen aus workflow-policy.json und die verfügbaren Ablagen als JSON",
        0, 0, "mac,win,linux", true, wf_policy});
}

}  // namespace gfm
