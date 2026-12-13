// gFM Core – Formatieren, Vorlagen, CSV, Feiertage (siehe text.h)
#include "biz/text.h"

#include <algorithm>
#include <cstring>
#include <functional>

namespace gfm::biz {
namespace {

struct Lang {
    const char* group;
    const char* decimal;
    int names;  // 0 de, 1 en, 2 fr, 3 it, 4 de-AT
};

Lang language(const std::string& codeIn) {
    const std::string c = utf::to_lower_ascii(codeIn);
    if (c.empty() || c == "de" || c == "de-de") return {".", ",", 0};
    if (c == "de-at") return {".", ",", 4};
    if (c == "de-ch" || c == "de-li") return {"\xE2\x80\x99", ".", 0};
    if (c == "en" || c == "en-us" || c == "en-gb") return {",", ".", 1};
    if (c == "fr" || c == "fr-fr") return {"\xE2\x80\xAF", ",", 2};
    if (c == "fr-ch") return {"\xE2\x80\xAF", ".", 2};
    if (c == "it" || c == "it-it") return {".", ",", 3};
    if (c == "it-ch") return {"\xE2\x80\x99", ".", 3};
    if (c == "iso" || c == "c") return {"", ".", 1};
    throw Error(err::InvalidParameter, "Unbekannte Sprache: " + codeIn,
                json::object({{"language", json::quote(codeIn)},
                              {"allowed", json::quote("de, de-AT, de-CH, en, en-GB, fr, fr-CH, it, it-CH, iso")}}));
}

const char* const kMonths[5][12] = {
    {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"},
    {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
    {"janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre", "octobre", "novembre", "décembre"},
    {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"},
    {"Jänner", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"},
};
const char* const kMonthsShort[5][12] = {
    {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"},
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
    {"janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc."},
    {"gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"},
    {"Jän", "Feb", "Mär", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"},
};
const char* const kDays[5][7] = {
    {"Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"},
    {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"},
    {"lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi", "dimanche"},
    {"lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato", "domenica"},
    {"Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"},
};
const char* const kDaysShort[5][7] = {
    {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"},
    {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},
    {"lun.", "mar.", "mer.", "jeu.", "ven.", "sam.", "dim."},
    {"lun", "mar", "mer", "gio", "ven", "sab", "dom"},
    {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"},
};

std::string pad(long long v, int width) {
    std::string s = std::to_string(v < 0 ? -v : v);
    if (static_cast<int>(s.size()) < width) s.insert(0, static_cast<size_t>(width) - s.size(), '0');
    return (v < 0 ? "-" : "") + s;
}

bool date_char(char c) { return std::strchr("yMdEHhmsQw", c) != nullptr; }

int iso_week(int y, int m, int d, int* weekYear) {
    const long long days = days_from_civil(y, m, d);
    const int wd = weekday(y, m, d);
    const long long thursday = days + (4 - wd);
    int ty, tm, td;
    civil_from_days(thursday, ty, tm, td);
    const long long jan1 = days_from_civil(ty, 1, 1);
    if (weekYear) *weekYear = ty;
    return static_cast<int>((thursday - jan1) / 7 + 1);
}

}  // namespace

// ---------------------------------------------------------------- Zahlen
std::string format_number(const Decimal& valueIn, const std::string& pattern, const std::string& languageCode) {
    const Lang L = language(languageCode);
    const size_t first = pattern.find_first_of("#0");
    if (first == std::string::npos)
        throw Error(err::InvalidParameter, "Zahlenmuster ohne # oder 0: " + pattern);
    size_t end = first;
    while (end < pattern.size() && std::strchr("#0,.", pattern[end])) ++end;
    const std::string prefix = pattern.substr(0, first), body = pattern.substr(first, end - first),
                      suffix = pattern.substr(end);
    const size_t dot = body.find('.');
    const std::string intPart = body.substr(0, dot), fracPart = dot == std::string::npos ? "" : body.substr(dot + 1);
    int minInt = 0, minFrac = 0, maxFrac = 0;
    for (char c : intPart)
        if (c == '0') ++minInt;
    for (char c : fracPart) {
        if (c == '0') { ++minFrac; ++maxFrac; }
        else if (c == '#') ++maxFrac;
    }
    const bool grouping = intPart.find(',') != std::string::npos;
    Decimal value = valueIn;
    if (prefix.find('%') != std::string::npos || suffix.find('%') != std::string::npos) value = value * Decimal(100);
    const Decimal r = value.round(maxFrac);
    std::string digits = r.abs().str(maxFrac);  // "1234.50"
    std::string ip = digits.substr(0, digits.find('.')), fp;
    if (digits.find('.') != std::string::npos) fp = digits.substr(digits.find('.') + 1);
    while (static_cast<int>(fp.size()) > minFrac && !fp.empty() && fp.back() == '0') fp.pop_back();
    if (ip == "0" && minInt == 0) ip.clear();
    while (static_cast<int>(ip.size()) < minInt) ip.insert(0, "0");
    if (ip.empty() && fp.empty()) ip = "0";
    std::string grouped;
    if (grouping && *L.group) {
        int n = 0;
        for (size_t i = ip.size(); i > 0; --i) {
            if (n && n % 3 == 0) grouped.insert(0, L.group);
            grouped.insert(grouped.begin(), ip[i - 1]);
            ++n;
        }
    } else {
        grouped = ip;
    }
    std::string out = prefix;
    if (r.sign() < 0) out += "-";
    out += grouped;
    if (!fp.empty()) out += std::string(L.decimal) + fp;
    return out + suffix;
}

// ---------------------------------------------------------------- Datum
bool is_date_pattern(const std::string& p) {
    const std::string l = utf::to_lower_ascii(p);
    if (l == "iso" || l == "de" || l == "datev") return true;
    bool quoted = false;
    for (char c : p) {
        if (c == '\'') quoted = !quoted;
        else if (!quoted && date_char(c)) return true;
    }
    return false;
}

std::string format_date(const datetime::Parts& v, const std::string& patternIn, const std::string& languageCode) {
    const Lang L = language(languageCode);
    std::string pattern = patternIn;
    const std::string l = utf::to_lower_ascii(patternIn);
    if (l == "iso") pattern = v.hasTime ? "yyyy-MM-dd'T'HH:mm:ss" : "yyyy-MM-dd";
    else if (l == "de") pattern = v.hasTime ? "dd.MM.yyyy HH:mm" : "dd.MM.yyyy";
    else if (l == "datev") pattern = "ddMM";
    if (v.month < 1 || v.month > 12 || v.day < 1 || v.day > 31) throw Error(err::InvalidParameter, "Ungültiges Datum");
    std::string out;
    for (size_t i = 0; i < pattern.size();) {
        const char c = pattern[i];
        if (c == '\'') {
            const size_t e = pattern.find('\'', i + 1);
            if (e == i + 1) { out += '\''; i += 2; continue; }  // '' = Apostroph
            out += pattern.substr(i + 1, (e == std::string::npos ? pattern.size() : e) - i - 1);
            i = e == std::string::npos ? pattern.size() : e + 1;
            continue;
        }
        if (!date_char(c)) { out += c; ++i; continue; }
        size_t n = 1;
        while (i + n < pattern.size() && pattern[i + n] == c) ++n;
        switch (c) {
        case 'y': out += n == 2 ? pad(v.year % 100, 2) : pad(v.year, static_cast<int>(n)); break;
        case 'M':
            if (n >= 4) out += kMonths[L.names][v.month - 1];
            else if (n == 3) out += kMonthsShort[L.names][v.month - 1];
            else out += pad(v.month, static_cast<int>(n));
            break;
        case 'd': out += pad(v.day, static_cast<int>(n)); break;
        case 'E': {
            const int wd = weekday(v.year, v.month, v.day);
            out += n >= 4 ? kDays[L.names][wd - 1] : kDaysShort[L.names][wd - 1];
            break;
        }
        case 'H': out += pad(v.hour, static_cast<int>(n)); break;
        case 'h': out += pad(v.hour % 12 == 0 ? 12 : v.hour % 12, static_cast<int>(n)); break;
        case 'm': out += pad(v.minute, static_cast<int>(n)); break;
        case 's': out += pad(v.second, static_cast<int>(n)); break;
        case 'Q': out += std::to_string((v.month - 1) / 3 + 1); break;
        case 'w': out += pad(iso_week(v.year, v.month, v.day, nullptr), static_cast<int>(n)); break;
        }
        i += n;
    }
    return out;
}

// ---------------------------------------------------------------- Vorlagen
namespace {

struct Tag {
    size_t start, end;   // im Text, inklusive {{ }}
    char kind;           // '#', '/', 'e' (else), '!', 'v' (Wert)
    std::string name;    // "if pfad" bei '#', "if" bei '/', Pfad bei 'v'
    bool standalone = false;
    size_t trimStart = 0, trimEnd = 0;  // zu entfernender Bereich bei standalone
};

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}

[[noreturn]] void template_error(const std::string& msg, size_t pos) {
    throw Error(err::TemplateError, msg, json::object({{"position", json::number(static_cast<long long>(pos))}}));
}

std::vector<Tag> scan_tags(const std::string& t) {
    std::vector<Tag> tags;
    size_t pos = 0;
    while ((pos = t.find("{{", pos)) != std::string::npos) {
        const size_t close = t.find("}}", pos + 2);
        if (close == std::string::npos) template_error("„{{“ ohne „}}“", pos);
        Tag tag{pos, close + 2, 'v', trim(t.substr(pos + 2, close - pos - 2))};
        if (!tag.name.empty() && (tag.name[0] == '#' || tag.name[0] == '/' || tag.name[0] == '!')) {
            tag.kind = tag.name[0];
            tag.name = trim(tag.name.substr(1));
        } else if (tag.name == "else") {
            tag.kind = 'e';
        }
        if (tag.kind != 'v') {
            size_t ls = tag.start;
            while (ls > 0 && (t[ls - 1] == ' ' || t[ls - 1] == '\t')) --ls;
            const bool lineStart = ls == 0 || t[ls - 1] == '\n' || t[ls - 1] == '\r';
            size_t le = tag.end;
            while (le < t.size() && (t[le] == ' ' || t[le] == '\t')) ++le;
            bool lineEnd = le == t.size();
            if (le < t.size() && (t[le] == '\r' || t[le] == '\n')) {
                lineEnd = true;
                if (t[le] == '\r' && le + 1 < t.size() && t[le + 1] == '\n') ++le;
                ++le;
            }
            if (lineStart && lineEnd) {
                tag.standalone = true;
                tag.trimStart = ls;
                tag.trimEnd = le;
            }
        }
        tags.push_back(tag);
        pos = close + 2;
    }
    return tags;
}

struct Node {
    enum Kind { Text, Value, If, Unless, Each } kind = Text;
    std::string text;  // Text bzw. Pfad (+ Filter)
    std::vector<Node> children, elseChildren;
};

using Scope = std::vector<const json::Value*>;

const json::Value* lookup_in(const json::Value* base, const std::string& path) {
    const json::Value* v = base;
    size_t i = 0;
    while (v && i < path.size()) {
        if (path[i] == '.') { ++i; continue; }
        if (path[i] == '[') {
            const size_t e = path.find(']', i);
            if (e == std::string::npos) return nullptr;
            const std::string idx = path.substr(i + 1, e - i - 1);
            if (!v->is(json::Value::Type::Array) || idx.empty() || idx.find_first_not_of("0123456789") != std::string::npos)
                return nullptr;
            const size_t n = std::stoul(idx);
            v = n < v->items.size() ? &v->items[n] : nullptr;
            i = e + 1;
            continue;
        }
        size_t e = path.find_first_of(".[", i);
        if (e == std::string::npos) e = path.size();
        v = v->get(path.substr(i, e - i));
        i = e;
    }
    return v;
}

struct Renderer {
    const TemplateOptions& opt;
    std::vector<Scope::value_type> scopes;
    struct Loop { size_t index, count; };
    std::vector<Loop> loops;

    const json::Value* lookup(const std::string& path) const {
        if (path == "." || path == "this") return scopes.back();
        const std::string first = path.substr(0, path.find_first_of(".["));
        for (size_t i = scopes.size(); i > 0; --i) {
            const json::Value* s = scopes[i - 1];
            if (s->is(json::Value::Type::Object) && s->get(first)) return lookup_in(s, path);
        }
        return nullptr;
    }

    static bool truthy(const json::Value* v) {
        if (!v) return false;
        switch (v->type) {
        case json::Value::Type::Null: return false;
        case json::Value::Type::Bool: return v->b;
        case json::Value::Type::Number: return v->n != 0;
        case json::Value::Type::String: return !v->s.empty() && v->s != "0";
        case json::Value::Type::Array: return !v->items.empty();
        case json::Value::Type::Object: return !v->members.empty();
        }
        return false;
    }

    std::string escape(const std::string& s) const {
        if (opt.escape.empty()) return s;
        std::string o;
        for (char c : s) {
            switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            case '\'': o += opt.escape == "xml" ? "&apos;" : "&#39;"; break;
            default: o += c;
            }
        }
        return o;
    }

    std::string value_text(const std::string& expr) const {
        std::string path = expr, filter;
        const size_t bar = expr.find('|');
        if (bar != std::string::npos) {
            path = trim(expr.substr(0, bar));
            filter = trim(expr.substr(bar + 1));
        }
        std::string text;
        if (!path.empty() && path[0] == '@') {
            if (loops.empty()) return {};
            const Loop& l = loops.back();
            if (path == "@index") text = std::to_string(l.index);
            else if (path == "@number") text = std::to_string(l.index + 1);
            else if (path == "@first") text = l.index == 0 ? "1" : "";
            else if (path == "@last") text = l.index + 1 == l.count ? "1" : "";
            else if (opt.strict) throw Error(err::TemplateError, "Unbekannte Schleifenvariable: " + path);
            return text;
        }
        const json::Value* v = lookup(path);
        if (!v || v->is(json::Value::Type::Null)) {
            if (opt.strict) throw Error(err::TemplateError, "Wert fehlt: " + path,
                                        json::object({{"path", json::quote(path)}}));
            return {};
        }
        switch (v->type) {
        case json::Value::Type::String: text = v->s; break;
        case json::Value::Type::Number: text = v->s; break;
        case json::Value::Type::Bool: text = v->b ? "1" : "0"; break;
        default: text = json::serialize(*v);
        }
        if (!filter.empty()) {
            const std::string lf = utf::to_lower_ascii(filter);
            if (lf == "upper" || lf == "lower") {
                // ASCII und deutsche Umlaute
                std::string o;
                for (size_t i = 0; i < text.size(); ++i) {
                    unsigned char c = static_cast<unsigned char>(text[i]);
                    if (lf == "upper" && c >= 'a' && c <= 'z') o += static_cast<char>(c - 32);
                    else if (lf == "lower" && c >= 'A' && c <= 'Z') o += static_cast<char>(c + 32);
                    else if (c == 0xC3 && i + 1 < text.size()) {
                        unsigned char d = static_cast<unsigned char>(text[i + 1]);
                        if (lf == "upper" && (d == 0xA4 || d == 0xB6 || d == 0xBC)) d = static_cast<unsigned char>(d - 0x20);
                        if (lf == "lower" && (d == 0x84 || d == 0x96 || d == 0x9C)) d = static_cast<unsigned char>(d + 0x20);
                        o += static_cast<char>(c);
                        o += static_cast<char>(d);
                        ++i;
                    } else o += static_cast<char>(c);
                }
                text = o;
            } else if (lf == "trim") {
                text = trim(text);
            } else if (is_date_pattern(filter)) {
                datetime::Parts p;
                if (!datetime::parse(text, p)) {
                    if (opt.strict) throw Error(err::TemplateError, "Kein Datum in " + path + ": " + text);
                } else {
                    text = format_date(p, filter, opt.language);
                }
            } else {
                Decimal d;
                if (Decimal::parse(text, d)) text = format_number(d, filter, opt.language);
                else if (opt.strict) throw Error(err::TemplateError, "Keine Zahl in " + path + ": " + text);
            }
        }
        return escape(text);
    }

    void render(const std::vector<Node>& nodes, std::string& out) {
        for (const Node& n : nodes) {
            switch (n.kind) {
            case Node::Text: out += n.text; break;
            case Node::Value: out += value_text(n.text); break;
            case Node::If:
            case Node::Unless: {
                // Schleifenvariablen (@first, @last, @index …) wie Werte behandeln: "1"/Zahl ≠ 0 gilt als wahr
                const bool isTrue = !n.text.empty() && n.text[0] == '@' ? (value_text(n.text) != "" && value_text(n.text) != "0")
                                                                         : truthy(lookup(n.text));
                const bool t = isTrue == (n.kind == Node::If);
                render(t ? n.children : n.elseChildren, out);
                break;
            }
            case Node::Each: {
                const json::Value* v = lookup(n.text);
                if (!v || (!v->is(json::Value::Type::Array) && !v->is(json::Value::Type::Object))) {
                    if (opt.strict && !v) throw Error(err::TemplateError, "Liste fehlt: " + n.text);
                    render(n.elseChildren, out);
                    break;
                }
                const size_t count = v->is(json::Value::Type::Array) ? v->items.size() : v->members.size();
                if (count == 0) { render(n.elseChildren, out); break; }
                for (size_t i = 0; i < count; ++i) {
                    scopes.push_back(v->is(json::Value::Type::Array) ? &v->items[i] : &v->members[i].second);
                    loops.push_back({i, count});
                    render(n.children, out);
                    loops.pop_back();
                    scopes.pop_back();
                }
                break;
            }
            }
        }
    }
};

}  // namespace

std::string render_template(const std::string& t, const json::Value& data, const TemplateOptions& options) {
    const std::vector<Tag> tags = scan_tags(t);
    // Baum bauen
    Node root;
    struct Frame { Node* node; bool inElse; std::string name; size_t pos; };
    std::vector<Frame> stack{{&root, false, "", 0}};
    size_t textPos = 0;
    auto add_text = [&](size_t from, size_t to) {
        if (to > from) {
            Frame& f = stack.back();
            Node n;
            n.text = t.substr(from, to - from);
            (f.inElse ? f.node->elseChildren : f.node->children).push_back(std::move(n));
        }
    };
    for (const Tag& tag : tags) {
        const size_t cut = tag.standalone ? tag.trimStart : tag.start;
        add_text(textPos, std::max(cut, textPos));
        textPos = tag.standalone ? tag.trimEnd : tag.end;
        Frame& f = stack.back();
        auto& list = f.inElse ? f.node->elseChildren : f.node->children;
        switch (tag.kind) {
        case 'v': { Node n; n.kind = Node::Value; n.text = tag.name; list.push_back(std::move(n)); break; }
        case '!': break;
        case '#': {
            const size_t sp = tag.name.find(' ');
            const std::string kw = tag.name.substr(0, sp), arg = sp == std::string::npos ? "" : trim(tag.name.substr(sp + 1));
            Node n;
            if (kw == "if") n.kind = Node::If;
            else if (kw == "unless") n.kind = Node::Unless;
            else if (kw == "each") n.kind = Node::Each;
            else template_error("Unbekannter Block: #" + kw, tag.start);
            if (arg.empty()) template_error("Block ohne Pfad: #" + kw, tag.start);
            n.text = arg;
            list.push_back(std::move(n));
            stack.push_back({&list.back(), false, kw, tag.start});
            break;
        }
        case 'e':
            if (stack.size() < 2 || f.inElse) template_error("{{else}} ohne passenden Block", tag.start);
            f.inElse = true;
            break;
        case '/':
            if (stack.size() < 2 || stack.back().name != tag.name)
                template_error("{{/" + tag.name + "}} passt nicht zum offenen Block", tag.start);
            stack.pop_back();
            break;
        }
    }
    if (stack.size() > 1) template_error("Block nicht geschlossen: #" + stack.back().name, stack.back().pos);
    add_text(textPos, t.size());
    Renderer r{options, {&data}, {}};
    std::string out;
    r.render(root.children, out);
    return out;
}

// ---------------------------------------------------------------- CSV
std::string write_csv(const json::Value& rows, const CsvOptions& o) {
    if (!rows.is(json::Value::Type::Array)) throw Error(err::InvalidParameter, "Zeilen müssen ein JSON-Array sein");
    std::vector<std::string> columns = o.columns;
    if (columns.empty()) {
        for (const json::Value& r : rows.items)
            if (r.is(json::Value::Type::Object)) {
                for (const auto& m : r.members) columns.push_back(m.first);
                break;
            }
    }
    auto cell = [&](const json::Value* v) -> std::string {
        if (!v) return {};
        std::string s;
        switch (v->type) {
        case json::Value::Type::Null: return {};
        case json::Value::Type::Bool: s = v->b ? "1" : "0"; break;
        case json::Value::Type::Number: {
            s = v->s;
            if (o.decimalSeparator != ".") {
                const size_t d = s.find('.');
                if (d != std::string::npos) s.replace(d, 1, o.decimalSeparator);
            }
            break;
        }
        case json::Value::Type::String: s = v->s; break;
        default: s = json::serialize(*v);
        }
        const bool needs = o.quoteAll || (!o.quote.empty() &&
            (s.find(o.delimiter) != std::string::npos || s.find(o.quote) != std::string::npos ||
             s.find('\r') != std::string::npos || s.find('\n') != std::string::npos));
        if (!needs || o.quote.empty()) return s;
        std::string q = o.quote;
        size_t p = 0;
        while ((p = s.find(o.quote, p)) != std::string::npos) { s.insert(p, o.quote); p += 2 * o.quote.size(); }
        return q + s + q;
    };
    std::string out;
    size_t lines = 0;
    auto end_line = [&]() { out += o.lineEnd; ++lines; };
    if (o.header) {
        const std::vector<std::string>& names = o.headerNames.empty() ? columns : o.headerNames;
        for (size_t i = 0; i < names.size(); ++i) {
            if (i) out += o.delimiter;
            json::Value v;
            v.type = json::Value::Type::String;
            v.s = names[i];
            out += cell(&v);
        }
        end_line();
    }
    for (const json::Value& r : rows.items) {
        if (r.is(json::Value::Type::Array)) {
            for (size_t i = 0; i < r.items.size(); ++i) {
                if (i) out += o.delimiter;
                out += cell(&r.items[i]);
            }
        } else if (r.is(json::Value::Type::Object)) {
            for (size_t i = 0; i < columns.size(); ++i) {
                if (i) out += o.delimiter;
                out += cell(r.get(columns[i]));
            }
        } else {
            out += cell(&r);
        }
        end_line();
    }
    if (!o.finalLineEnd && lines && out.size() >= o.lineEnd.size()) out.resize(out.size() - o.lineEnd.size());
    return out;
}

std::string utf8_to_single_byte(const std::string& in, bool windows1252, size_t* unmappable) {
    static const struct { uint32_t cp; unsigned char b; } k1252[] = {
        {0x20AC, 0x80}, {0x201A, 0x82}, {0x0192, 0x83}, {0x201E, 0x84}, {0x2026, 0x85}, {0x2020, 0x86}, {0x2021, 0x87},
        {0x02C6, 0x88}, {0x2030, 0x89}, {0x0160, 0x8A}, {0x2039, 0x8B}, {0x0152, 0x8C}, {0x017D, 0x8E}, {0x2018, 0x91},
        {0x2019, 0x92}, {0x201C, 0x93}, {0x201D, 0x94}, {0x2022, 0x95}, {0x2013, 0x96}, {0x2014, 0x97}, {0x02DC, 0x98},
        {0x2122, 0x99}, {0x0161, 0x9A}, {0x203A, 0x9B}, {0x0153, 0x9C}, {0x017E, 0x9E}, {0x0178, 0x9F}};
    const std::u16string u = utf::utf8_to_utf16(in);
    std::string out;
    size_t bad = 0;
    for (size_t i = 0; i < u.size(); ++i) {
        uint32_t cp = u[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < u.size()) { ++i; cp = 0x10000; }
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF) || (!windows1252 && cp >= 0x80 && cp <= 0xFF)) {
            out += static_cast<char>(cp);
            continue;
        }
        bool found = false;
        if (windows1252)
            for (const auto& m : k1252)
                if (m.cp == cp) { out += static_cast<char>(m.b); found = true; break; }
        if (!found) { out += '?'; ++bad; }
    }
    if (unmappable) *unmappable = bad;
    return out;
}

// ---------------------------------------------------------------- Kalender
long long days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = static_cast<unsigned>((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

void civil_from_days(long long z, int& y, int& m, int& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(static_cast<long long>(yoe) + era * 400 + (m <= 2));
}

int weekday(int y, int m, int d) {
    const long long z = days_from_civil(y, m, d);  // 1970-01-01 = Donnerstag
    long long w = (z + 3) % 7;                      // 0 = Montag
    if (w < 0) w += 7;
    return static_cast<int>(w) + 1;
}

namespace {

long long easter(int y) {
    const int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3,
              h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7,
              m = (a + 11 * h + 22 * l) / 451, month = (h + l - 7 * m + 114) / 31, day = (h + l - 7 * m + 114) % 31 + 1;
    return days_from_civil(y, month, day);
}

bool in(const std::string& s, std::initializer_list<const char*> list) {
    for (const char* x : list)
        if (s == x) return true;
    return false;
}

}  // namespace

std::vector<Holiday> holidays(int year, const std::string& regionIn) {
    std::string region;
    for (char c : regionIn) region += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    if (region.empty()) region = "DE";
    if (year < 1900 || year > 2200) throw Error(err::InvalidParameter, "Jahr außerhalb 1900–2200");
    const bool de = region == "DE" || region.rfind("DE-", 0) == 0;
    const std::string st = de && region.size() == 5 ? region.substr(3) : "";
    if (de && region != "DE" && !in(st, {"BW", "BY", "BE", "BB", "HB", "HH", "HE", "MV", "NI", "NW", "RP", "SL", "SN", "ST", "SH", "TH"}))
        throw Error(err::InvalidParameter, "Unbekanntes Bundesland: " + regionIn);
    if (!de && region != "AT" && region != "CH")
        throw Error(err::InvalidParameter, "Unbekannte Region: " + regionIn,
                    json::object({{"allowed", json::quote("DE, DE-BW … DE-TH, AT, CH")}}));
    std::vector<Holiday> out;
    auto add = [&](long long days, const char* name) {
        Holiday h;
        civil_from_days(days, h.year, h.month, h.day);
        h.name = name;
        out.push_back(h);
    };
    auto fixed = [&](int m, int d, const char* name) { add(days_from_civil(year, m, d), name); };
    const long long e = easter(year);
    if (de) {
        fixed(1, 1, "Neujahr");
        if (in(st, {"BW", "BY", "ST"})) fixed(1, 6, "Heilige Drei Könige");
        if ((st == "BE" && year >= 2019) || (st == "MV" && year >= 2023)) fixed(3, 8, "Internationaler Frauentag");
        add(e - 2, "Karfreitag");
        if (st == "BB") add(e, "Ostersonntag");
        add(e + 1, "Ostermontag");
        fixed(5, 1, "Tag der Arbeit");
        if (st == "BE" && (year == 2020 || year == 2025)) fixed(5, 8, "Tag der Befreiung");
        add(e + 39, "Christi Himmelfahrt");
        if (st == "BB") add(e + 49, "Pfingstsonntag");
        add(e + 50, "Pfingstmontag");
        if (in(st, {"BW", "BY", "HE", "NW", "RP", "SL"})) add(e + 60, "Fronleichnam");
        if (st == "SL") fixed(8, 15, "Mariä Himmelfahrt");
        if (st == "TH" && year >= 2019) fixed(9, 20, "Weltkindertag");
        fixed(10, 3, "Tag der Deutschen Einheit");
        if (year == 2017 || in(st, {"BB", "MV", "SN", "ST", "TH"}) || (year >= 2018 && in(st, {"HB", "HH", "NI", "SH"})))
            fixed(10, 31, "Reformationstag");
        if (in(st, {"BW", "BY", "NW", "RP", "SL"})) fixed(11, 1, "Allerheiligen");
        if (st == "SN") {
            const int wd = weekday(year, 11, 22);
            add(days_from_civil(year, 11, 22) - ((wd - 3 + 7) % 7), "Buß- und Bettag");
        }
        fixed(12, 25, "1. Weihnachtstag");
        fixed(12, 26, "2. Weihnachtstag");
    } else if (region == "AT") {
        fixed(1, 1, "Neujahr");
        fixed(1, 6, "Heilige Drei Könige");
        add(e + 1, "Ostermontag");
        fixed(5, 1, "Staatsfeiertag");
        add(e + 39, "Christi Himmelfahrt");
        add(e + 50, "Pfingstmontag");
        add(e + 60, "Fronleichnam");
        fixed(8, 15, "Mariä Himmelfahrt");
        fixed(10, 26, "Nationalfeiertag");
        fixed(11, 1, "Allerheiligen");
        fixed(12, 8, "Mariä Empfängnis");
        fixed(12, 25, "Christtag");
        fixed(12, 26, "Stefanitag");
    } else {  // CH: Bundesfeiertag und die in fast allen Kantonen geltenden Feiertage
        fixed(1, 1, "Neujahr");
        add(e - 2, "Karfreitag");
        add(e + 1, "Ostermontag");
        add(e + 39, "Auffahrt");
        add(e + 50, "Pfingstmontag");
        fixed(8, 1, "Bundesfeiertag");
        fixed(12, 25, "Weihnachten");
        fixed(12, 26, "Stephanstag");
    }
    std::sort(out.begin(), out.end(), [](const Holiday& a, const Holiday& b) {
        return days_from_civil(a.year, a.month, a.day) < days_from_civil(b.year, b.month, b.day);
    });
    return out;
}

bool is_workday(int year, int month, int day, const std::string& region, const std::string& workdays) {
    const int wd = weekday(year, month, day);
    if (workdays.find(static_cast<char>('0' + wd)) == std::string::npos) return false;
    for (const Holiday& h : holidays(year, region))
        if (h.month == month && h.day == day) return false;
    return true;
}

}  // namespace gfm::biz
