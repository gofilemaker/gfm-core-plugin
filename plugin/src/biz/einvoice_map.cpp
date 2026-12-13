// gFM Core – E-Rechnung: Modell aus einer Zuordnung bauen (EInvoice.Map, siehe einvoice.h)
//
// Die Zuordnung nennt je Modellpfad einen FileMaker-Ausdruck (Feld oder Formel), feste Werte und Listen per SQL.
// Ausgewertet wird über MapContext (im Plugin: ExprEnv::Evaluate und ExecuteFileSQL im Kontext des aufrufenden
// Datensatzes; in den Unit-Tests: eine Attrappe). Datum und Zahl kommen typisiert und werden unabhängig vom
// Gebietsschema der Datei geschrieben (JJJJ-MM-TT, Dezimalpunkt). _sources merkt sich die Herkunft jedes Werts;
// Check zeigt sie bei Befunden als field an.
#include <cctype>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"

namespace gfm::biz::einv {
namespace {

using namespace m;

struct Problem {
    std::string path, expression, message;
};

// "a.b[2].c" → Schritte; Index -1 = Objektschlüssel
struct Step {
    std::string key;
    long index = -1;
};
std::vector<Step> split_path(const std::string& path) {
    std::vector<Step> steps;
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        const char c = path[i];
        if (c == '.') {
            if (!cur.empty()) steps.push_back({cur, -1});
            cur.clear();
        } else if (c == '[') {
            if (!cur.empty()) steps.push_back({cur, -1});
            cur.clear();
            const size_t e = path.find(']', i);
            const std::string n = e == std::string::npos ? std::string() : path.substr(i + 1, e - i - 1);
            if (n.empty() || n.size() > 4 || n.find_first_not_of("0123456789") != std::string::npos)
                throw Error(err::InvalidParameter, "Modellpfad mit ungültigem Index: " + path,
                            json::object({{"path", json::quote(path)}}));
            steps.push_back({"", std::stol(n)});
            i = e;
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) steps.push_back({cur, -1});
    if (steps.empty() || steps.front().index >= 0)
        throw Error(err::InvalidParameter, "Modellpfad ungültig: \"" + path + "\" (Beispiel: buyer.address.city, lines[0].name)",
                    json::object({{"path", json::quote(path)}}));
    return steps;
}

// Setzt value am Pfad; legt Objekte und Arrays (mit leeren Objekten aufgefüllt) an.
void put(V& root, const std::string& path, V value) {
    const std::vector<Step> steps = split_path(path);
    V* cur = &root;
    for (size_t i = 0; i < steps.size(); ++i) {
        const bool last = i + 1 == steps.size();
        const Step& st = steps[i];
        V* next = nullptr;
        if (st.index < 0) {
            if (!cur->is(T::Object)) *cur = obj();
            next = member(*cur, st.key);
            if (!next) {
                cur->members.emplace_back(st.key, V());
                next = &cur->members.back().second;
            }
        } else {
            if (!cur->is(T::Array)) *cur = arr();
            while (cur->items.size() <= static_cast<size_t>(st.index)) cur->items.push_back(obj());
            next = &cur->items[static_cast<size_t>(st.index)];
        }
        if (last) {
            *next = std::move(value);
            return;
        }
        cur = next;
    }
}

bool has(const V& root, const std::string& path) {
    const V* cur = &root;
    for (const Step& st : split_path(path)) {
        if (st.index < 0) cur = cur->get(st.key);
        else cur = cur->is(T::Array) && static_cast<size_t>(st.index) < cur->items.size() ? &cur->items[st.index] : nullptr;
        if (!cur) return false;
    }
    return true;
}

std::string mime_for(const std::string& filename) {
    std::string ext = utf::to_lower_ascii(filename.substr(filename.find_last_of('.') == std::string::npos ? filename.size()
                                                                                                           : filename.find_last_of('.') + 1));
    if (ext == "pdf") return "application/pdf";
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "csv") return "text/csv";
    if (ext == "xlsx") return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
    if (ext == "ods") return "application/vnd.oasis.opendocument.spreadsheet";
    return "";
}

// Wert ins Modell; leer → false (nichts gesetzt)
bool put_value(V& root, const std::string& path, const MapValue& v, bool keepEmpty) {
    switch (v.kind) {
        case MapValue::Kind::Empty:
            if (!keepEmpty) return false;
            put(root, path, str(""));
            return true;
        case MapValue::Kind::Number: {
            Decimal d;
            if (Decimal::parse(v.text, d)) put(root, path, num(d));
            else put(root, path, str(v.text));
            return true;
        }
        case MapValue::Kind::Binary: {
            put(root, path, str(v.text));
            // Anlage: Dateiname und MIME-Typ daneben, wenn nicht eigens zugeordnet
            const size_t dot = path.rfind('.');
            if (dot != std::string::npos && path.substr(dot + 1) == "content") {
                const std::string base = path.substr(0, dot + 1);
                if (!v.filename.empty() && !has(root, base + "filename")) put(root, base + "filename", str(v.filename));
                const std::string mt = v.mimeType.empty() ? mime_for(v.filename) : v.mimeType;
                if (!mt.empty() && !has(root, base + "mimeType")) put(root, base + "mimeType", str(mt));
            }
            return true;
        }
        default: {
            std::string t = v.text;
            for (char& c : t)
                if (c == '\r') c = '\n';  // FileMaker-Absatz
            put(root, path, str(t));
            return true;
        }
    }
}

// Spaltenausdrücke der SELECT-Liste (für _sources): oberste Ebene, Kommas außerhalb von Klammern/Anführungszeichen
std::vector<std::string> select_columns(const std::string& sql) {
    std::string up;
    for (char c : sql) up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const size_t sel = up.find("SELECT");
    if (sel == std::string::npos) return {};
    std::vector<std::string> cols;
    std::string cur;
    int depth = 0;
    char quote = 0;
    for (size_t i = sel + 6; i < sql.size(); ++i) {
        const char c = sql[i];
        if (quote) {
            if (c == quote) quote = 0;
            cur += c;
            continue;
        }
        if (c == '\'' || c == '"') quote = c;
        if (c == '(') ++depth;
        if (c == ')') --depth;
        if (depth == 0 && (up.compare(i, 6, " FROM ") == 0 || up.compare(i, 6, "\nFROM ") == 0 || up.compare(i, 6, "\rFROM ") == 0 ||
                           up.compare(i, 6, "\tFROM ") == 0)) {
            cols.push_back(cur);
            break;
        }
        if (depth == 0 && c == ',') {
            cols.push_back(cur);
            cur.clear();
            continue;
        }
        cur += c;
    }
    for (std::string& c : cols) {
        const size_t a = c.find_first_not_of(" \t\r\n");
        const size_t b = c.find_last_not_of(" \t\r\n");
        c = a == std::string::npos ? std::string() : c.substr(a, b - a + 1);
    }
    return cols;
}

std::string text_of(const V* v) {
    if (!v) return "";
    if (v->is(T::String)) return v->s;
    if (v->is(T::Number)) return json::serialize(*v);
    return "";
}

void flatten(const V& v, const std::string& path, std::vector<std::pair<std::string, const V*>>& out) {
    if (v.is(T::Object)) {
        for (const auto& mbr : v.members)
            if (!mbr.first.empty() && mbr.first[0] != '_') flatten(mbr.second, path.empty() ? mbr.first : path + "." + mbr.first, out);
    } else if (v.is(T::Array)) {
        for (size_t i = 0; i < v.items.size(); ++i) flatten(v.items[i], path + "[" + std::to_string(i) + "]", out);
    } else {
        out.emplace_back(path, &v);
    }
}

// FileMaker-Textkonstante
std::string fm_literal(const std::string& t) {
    std::string out = "\"";
    for (char c : t) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

const char* column_hint(const std::string& key) {
    static const std::pair<const char*, const char*> kCols[] = {
        {"name", "Bezeichnung"}, {"description", "Beschreibung"}, {"quantity", "Menge"}, {"unit", "Einheit"},
        {"price", "Einzelpreis"}, {"grossPrice", "Listenpreis"}, {"taxCategory", "Steuerkategorie"},
        {"taxRate", "Steuersatz"}, {"sellerId", "Artikelnummer"}, {"buyerId", "Kundenartikelnummer"},
        {"net", "Betrag"}, {"id", "Position"}, {"note", "Hinweis"}, {"orderLineReference", "Bestellposition"}};
    for (const auto& c : kCols)
        if (key == c.first) return c.second;
    return nullptr;
}

}  // namespace

json::Value mapping_template(const std::string& format, const json::Value* options) {
    V topt = obj();
    set(topt, "help", boolean(true));
    if (jflag(options, "optional", false)) set(topt, "optional", boolean(true));
    const V t = template_model(format, &topt);
    V fields = obj();
    std::vector<std::pair<std::string, const V*>> leaves;
    for (const auto& mbr : t.members) {
        if (mbr.first == "lines" || mbr.first == "format" || (!mbr.first.empty() && mbr.first[0] == '_')) continue;
        flatten(mbr.second, mbr.first, leaves);
    }
    for (const auto& [path, v] : leaves) {
        const std::string text = v->is(T::String) ? v->s : json::serialize(*v);
        set_str(fields, path, fm_literal(text));
    }
    V lists = obj();
    if (const V* lines = t.get("lines"); lines && lines->is(T::Array) && !lines->items.empty()) {
        std::vector<std::pair<std::string, const V*>> cols;
        flatten(lines->items[0], "", cols);
        std::string select;
        V columns = arr();
        for (const auto& [path, v] : cols) {
            const char* hint = column_hint(path);
            std::string col = hint ? hint : path;
            for (char& c : col)
                if (c == '.' || c == '[' || c == ']') c = '_';
            select += (select.empty() ? "" : ", ") + col;
            columns.items.push_back(str(path));
        }
        V def = obj();
        set_str(def, "sql", "SELECT " + select + " FROM Positionen WHERE Rechnung_ID = ? ORDER BY Position");
        V params = arr();
        params.items.push_back(str("Rechnungen::ID"));
        set(def, "params", params);
        set(def, "columns", columns);
        set(lists, "lines", def);
    }
    V out = obj();
    set_str(out, "format", jstr(&t, "format").empty() ? format : jstr(&t, "format"));
    set(out, "fields", fields);
    set(out, "lists", lists);
    if (const V* help = t.get("_help")) set(out, "_help", *help);
    return out;
}

json::Value map_model(const json::Value& mapping, MapContext& ctx, const json::Value* options) {
    if (!mapping.is(T::Object))
        throw Error(err::InvalidParameter, "zuordnung: JSON-Objekt mit fields, fixed und lists erwartet");
    for (const auto& mbr : mapping.members)
        if (mbr.first != "fields" && mbr.first != "fixed" && mbr.first != "lists" && mbr.first != "format" && mbr.first[0] != '_')
            throw Error(err::InvalidParameter, "zuordnung: unbekannter Schlüssel \"" + mbr.first + "\" (erlaubt: format, fixed, fields, lists)");
    const bool keepEmpty = jflag(options, "keepEmpty", false);
    const bool withSources = jflag(options, "sources", true);
    V model = obj();
    V sources = obj();
    std::vector<Problem> problems;

    if (const V* f = mapping.get("format"); f && f->is(T::String) && !f->s.empty()) set_str(model, "format", f->s);

    // 1. feste Werte (beliebiges JSON). Verschachtelt (wie JSONSetElement ( "{}" ; "fixed.seller.name" ; … ) es
    //    anlegt) oder mit Pfad als Schlüssel ("seller.name") – beides wird zu Modellpfaden aufgelöst und ergänzt.
    if (const V* fixed = mapping.get("fixed")) {
        if (!fixed->is(T::Object)) throw Error(err::InvalidParameter, "zuordnung.fixed: JSON-Objekt erwartet");
        std::vector<std::pair<std::string, const V*>> leaves;
        flatten(*fixed, "", leaves);
        for (const auto& [path, v] : leaves) put(model, path, *v);
    }

    // 2. Listen per SQL
    if (const V* lists = mapping.get("lists")) {
        if (!lists->is(T::Object)) throw Error(err::InvalidParameter, "zuordnung.lists: JSON-Objekt erwartet");
        for (const auto& mbr : lists->members) {
            const std::string& path = mbr.first;
            const V& def = mbr.second;
            const std::string sql = text_of(def.get("sql"));
            const V* cols = def.get("columns");
            if (sql.empty() || !cols || !cols->is(T::Array) || cols->items.empty()) {
                problems.push_back({path, "", "Liste braucht sql und columns (Modellpfade je Spalte, z. B. [\"name\",\"quantity\"])"});
                continue;
            }
            std::vector<std::string> columns;
            for (const V& c : cols->items) columns.push_back(text_of(&c));
            std::vector<std::string> params;
            if (const V* p = def.get("params"); p && p->is(T::Array))
                for (const V& x : p->items) params.push_back(text_of(&x));
            std::vector<std::vector<MapValue>> rows;
            std::string error;
            if (!ctx.query(text_of(def.get("file")), sql, params, rows, error)) {
                problems.push_back({path, sql, error});
                continue;
            }
            V array = arr();
            for (const auto& row : rows) {
                if (row.size() != columns.size()) {
                    problems.push_back({path, sql, "Abfrage liefert " + std::to_string(row.size()) + " Spalten, columns nennt " +
                                                       std::to_string(columns.size())});
                    break;
                }
                V item = obj();
                if (const V* fx = def.get("fixed"); fx && fx->is(T::Object)) {
                    std::vector<std::pair<std::string, const V*>> leaves;
                    flatten(*fx, "", leaves);
                    for (const auto& [fp, fv] : leaves) put(item, fp, *fv);
                }
                bool scalar = false;
                for (size_t c = 0; c < columns.size(); ++c) {
                    if (columns[c].empty()) continue;  // Spalte nur für die Abfrage (z. B. Sortierung)
                    if (columns[c] == ".") {           // Eintrag ist der Wert selbst (z. B. notes)
                        V holder = obj();
                        if (put_value(holder, "v", row[c], keepEmpty)) item = holder.members.front().second;
                        scalar = true;
                        continue;
                    }
                    put_value(item, columns[c], row[c], keepEmpty);
                }
                if (scalar || !item.members.empty()) array.items.push_back(std::move(item));
            }
            put(model, path, std::move(array));
            if (withSources) {
                const std::vector<std::string> exprs = select_columns(sql);
                const std::string generic = path + "[]";
                set_str(sources, path, "SQL: " + (sql.size() > 200 ? sql.substr(0, 200) + " …" : sql));
                for (size_t c = 0; c < columns.size(); ++c) {
                    if (columns[c].empty()) continue;
                    const std::string what = c < exprs.size() && exprs.size() == columns.size() ? exprs[c] : "Spalte " + std::to_string(c + 1);
                    set_str(sources, columns[c] == "." ? generic : generic + "." + columns[c], "SQL " + path + ": " + what);
                }
            }
        }
    }

    // 3. Felder und Formeln im Kontext des aktuellen Datensatzes
    if (const V* fields = mapping.get("fields")) {
        if (!fields->is(T::Object)) throw Error(err::InvalidParameter, "zuordnung.fields: JSON-Objekt erwartet (Modellpfad → Ausdruck)");
        std::vector<std::pair<std::string, const V*>> leaves;  // auch verschachtelt (JSONSetElement)
        flatten(*fields, "", leaves);
        for (const auto& [path, ev] : leaves) {
            const std::string expr = text_of(ev);
            if (expr.empty()) continue;
            MapValue v;
            std::string error;
            if (!ctx.evaluate(expr, v, error)) {
                problems.push_back({path, expr, error});
                continue;
            }
            put_value(model, path, v, keepEmpty);
            if (withSources) set_str(sources, path, expr);  // auch bei leerem Wert: Check nennt dann das Feld
        }
    }

    if (!problems.empty()) {
        std::vector<std::string> items;
        for (const Problem& p : problems)
            items.push_back(json::object({{"path", json::quote(p.path)}, {"expression", json::quote(p.expression)},
                                          {"message", json::quote(p.message)}}));
        throw Error(err::EInvoiceMapping,
                    "Zuordnung fehlerhaft: " + problems[0].path + (problems[0].message.empty() ? "" : " – " + problems[0].message) +
                        (problems.size() > 1 ? " (und " + std::to_string(problems.size() - 1) + " weitere)" : ""),
                    json::object({{"problems", json::array(items)}}));
    }
    if (withSources && !sources.members.empty()) model.members.emplace_back("_sources", std::move(sources));
    return model;
}

}  // namespace gfm::biz::einv
