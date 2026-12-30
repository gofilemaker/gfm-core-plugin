// gFM Core – Workflow Engine: typisierte Werte und Vergleiche (siehe workflow.h)
#include <algorithm>
#include <cstdio>

#include "biz/decimal.h"
#include "workflow/workflow.h"

namespace gfm::wf {

namespace {
constexpr std::pair<const char*, Type> kTypes[] = {
    {"any", Type::Any},   {"text", Type::Text},           {"number", Type::Number},   {"date", Type::Date},
    {"time", Type::Time}, {"timestamp", Type::Timestamp}, {"boolean", Type::Boolean}, {"json", Type::Json},
    {"list", Type::List}, {"container", Type::Container}};

[[noreturn]] void mismatch(const Datum& d, Type target, const std::string& what) {
    throw Error(err::WorkflowValue,
                what + ": " + (d.type == Type::Container ? "Container" : "„" + d.text.substr(0, 60) + "“") + " passt nicht zum Typ " +
                    type_name(target),
                json::object({{"expected", json::quote(type_name(target))}, {"found", json::quote(type_name(d.type))}}));
}

// "hh:mm[:ss]", auch über 24 Stunden wie in FileMaker
bool parse_time(const std::string& s, std::string& out) {
    int h = 0, m = 0, sec = 0, n = 0;
    if (std::sscanf(s.c_str(), "%d:%d%n", &h, &m, &n) != 2) return false;
    if (static_cast<size_t>(n) < s.size()) {
        int k = 0;
        if (std::sscanf(s.c_str() + n, ":%d%n", &sec, &k) != 1 || n + static_cast<size_t>(k) != s.size()) return false;
    }
    if (h < 0 || m < 0 || m > 59 || sec < 0 || sec > 59) return false;
    char buf[40];
    std::snprintf(buf, sizeof buf, "%02d:%02d:%02d", h, m, sec);
    out = buf;
    return true;
}

// Kleinbuchstaben für ASCII und die Buchstaben des Latin-1-Bereichs (Ä, É, Ø …)
std::string fold(const std::string& s) {
    std::string t = utf::to_lower_ascii(s);
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(t[i]), b = static_cast<unsigned char>(t[i + 1]);
        if (a == 0xC3 && b >= 0x80 && b <= 0x9E && b != 0x97) t[i + 1] = static_cast<char>(b + 0x20);
    }
    return t;
}

std::string number_text(const std::string& s) {
    biz::Decimal d;
    if (biz::Decimal::parse(s, d)) return d.trimmed().str();
    return fm_number_to_json(s);  // lange oder besonders geschriebene FileMaker-Zahlen
}
thread_local char g_decimal = '.';
}  // namespace

DecimalChar::DecimalChar(char c) : before_(g_decimal) { g_decimal = c == ',' ? ',' : '.'; }
DecimalChar::~DecimalChar() { g_decimal = before_; }
std::string as_text(const Datum& d) {
    std::string t = d.text;
    if (d.type == Type::Number && g_decimal != '.')
        if (const size_t i = t.find('.'); i != std::string::npos) t[i] = g_decimal;
    return t;
}

const char* type_name(Type t) {
    for (const auto& x : kTypes)
        if (x.second == t) return x.first;
    return "any";
}
bool type_from_name(const std::string& name, Type& out) {
    for (const auto& x : kTypes)
        if (name == x.first) {
            out = x.second;
            return true;
        }
    return false;
}

Datum literal(const Value& v) {
    switch (v.type) {
        case Value::Type::Null: return Datum::of("");
        case Value::Type::Bool: return {Type::Boolean, v.b ? "1" : "0", nullptr, 0};
        case Value::Type::Number: {
            const std::string n = number_text(v.s);
            return {Type::Number, n.empty() ? v.s : n, nullptr, 0};
        }
        case Value::Type::String: return Datum::of(v.s);
        default: return {Type::Json, json::serialize(v), nullptr, 0};
    }
}

Datum convert(Datum d, Type target, const std::string& what) {
    if (target == Type::Any || target == d.type) return d;
    if (d.empty()) return {target, "", nullptr, 0};  // leer bleibt leer
    if (target == Type::Container || d.type == Type::Container) mismatch(d, target, what);
    Datum out{target, d.text, nullptr, 0};
    switch (target) {
        case Type::Number:
            out.text = number_text(d.text);
            if (out.text.empty()) mismatch(d, target, what);
            if (d.type == Type::Number) out.native = d.native;
            break;
        case Type::Boolean: {
            const std::string t = utf::to_lower_ascii(d.text);
            if (t == "true" || t == "false") out.text = t == "true" ? "1" : "0";
            else {
                biz::Decimal n;
                if (!biz::Decimal::parse(d.text, n)) mismatch(d, target, what);
                out.text = n.is_zero() ? "0" : "1";
            }
            break;
        }
        case Type::Date:
        case Type::Timestamp: {
            datetime::Parts p;
            if (!datetime::parse(d.text, p)) mismatch(d, target, what);
            p.hasTime = target == Type::Timestamp;
            out.text = datetime::format(p);
            break;
        }
        case Type::Time:
            if (!parse_time(d.text, out.text)) mismatch(d, target, what);
            break;
        case Type::Json:
            try {
                (void)json::parse(d.text);
            } catch (const Error&) {
                mismatch(d, target, what);
            }
            break;
        case Type::List:
            // Wie in FileMaker trennt ¶ (CR) die Werte, gleich woher die Liste kommt
            if (const Value v = d.type == Type::Json ? json::parse(d.text) : Value{}; v.is(Value::Type::Array)) {  // [ "a", "b" ]
                out.text.clear();
                for (size_t i = 0; i < v.items.size(); ++i) out.text += (i ? "\r" : "") + as_text(literal(v.items[i]));
                break;
            }
            out.text.clear();
            for (size_t i = 0; i < d.text.size(); ++i)
                if (d.text[i] != '\n') out.text += d.text[i];
                else if (i == 0 || d.text[i - 1] != '\r') out.text += '\r';
            if (d.type == Type::Number) out.text = as_text(d);
            break;
        // Text: Zahlen mit dem Dezimalzeichen von FileMaker, denn GetAsNumber ( "297.5" ) ergibt in einem deutschen FileMaker
        // 2975. Datum und Zeit bleiben in der neutralen ISO-Schreibweise.
        default: out.text = as_text(d); break;
    }
    return out;
}

Value datum_value(const Datum& d, size_t maxText) {
    Value v = object();
    put(v, "type", str(type_name(d.type)));
    if (d.type == Type::Container) {
        put(v, "filename", str(d.text));
        put(v, "bytes", num(d.bytes));
        return v;
    }
    const std::u16string u = utf::utf8_to_utf16(d.text);
    const bool cut = maxText > 0 && u.size() > maxText;
    put(v, "value", str(cut ? utf::utf16_to_utf8(u.substr(0, maxText)) + "…" : d.text));
    if (cut) put(v, "characters", num(static_cast<long long>(u.size())));
    return v;
}

bool compare_condition(const std::string& op, const Datum& a, const Datum& b, bool ignoreCase) {
    if (op == "isEmpty") return a.empty();
    if (op == "isNotEmpty") return !a.empty();
    if (op == "isTrue") return !a.empty() && convert(a, Type::Boolean, "Bedingung").text == "1";
    std::string x = a.text, y = b.text;
    if (ignoreCase) x = fold(x), y = fold(y);
    if (op == "contains") return x.find(y) != std::string::npos;
    if (op == "startsWith") return x.rfind(y, 0) == 0;
    if (op == "endsWith") return x.size() >= y.size() && x.compare(x.size() - y.size(), y.size(), y) == 0;
    int c;
    biz::Decimal m, n;
    // Zahlen vergleicht die Engine als Zahlen, sobald eine Seite eine Zahl ist und die andere als Zahl lesbar ist
    const bool numeric = a.type == Type::Number || b.type == Type::Number || a.type == Type::Boolean || b.type == Type::Boolean;
    if (numeric && biz::Decimal::parse(a.text, m) && biz::Decimal::parse(b.text, n)) c = compare(m, n);
    else c = x < y ? -1 : (x > y ? 1 : 0);
    if (op == "eq") return c == 0;
    if (op == "ne") return c != 0;
    if (op == "lt") return c < 0;
    if (op == "le") return c <= 0;
    if (op == "gt") return c > 0;
    if (op == "ge") return c >= 0;
    throw Error(err::WorkflowInvalid, "Unbekannter Vergleich „" + op + "“");
}

}  // namespace gfm::wf
