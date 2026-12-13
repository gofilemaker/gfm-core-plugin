// gFM Core – Zugriff auf JSON-Eingaben der Komfortbefehle und Sammeln von Problemen (ohne FileMaker-SDK)
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "biz/decimal.h"
#include "util/util.h"

namespace gfm::biz {

// Text eines Strings, einer Zahl (wie im JSON) oder eines Wahrheitswerts ("true"/"false"); sonst "".
inline std::string jstr(const json::Value* o, const char* key) {
    if (!o) return {};
    const json::Value* v = key ? o->get(key) : o;
    if (!v) return {};
    if (v->is(json::Value::Type::String) || v->is(json::Value::Type::Number)) {
        std::string s = v->s;
        size_t a = 0, b = s.size();
        while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
        while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
        return s.substr(a, b - a);
    }
    if (v->is(json::Value::Type::Bool)) return v->b ? "true" : "false";
    return {};
}
inline const json::Value* jobj(const json::Value* o, const char* key) {
    if (!o) return nullptr;
    const json::Value* v = o->get(key);
    return v && v->is(json::Value::Type::Object) ? v : nullptr;
}
inline const json::Value* jarr(const json::Value* o, const char* key) {
    if (!o) return nullptr;
    const json::Value* v = o->get(key);
    return v && v->is(json::Value::Type::Array) ? v : nullptr;
}
// true/false, 1/0, "1"/"0", "true"/"false", "ja"/"nein"
inline bool jflag(const json::Value* o, const char* key, bool fallback) {
    const std::string s = utf::to_lower_ascii(jstr(o, key));
    if (s.empty()) return fallback;
    return s == "1" || s == "true" || s == "ja" || s == "yes";
}

struct Problems {
    std::vector<std::pair<std::string, std::string>> items;  // Pfad, Meldung
    void add(const std::string& path, const std::string& message) { items.emplace_back(path, message); }
    bool empty() const { return items.empty(); }
    std::string json_array() const {
        std::vector<std::string> v;
        for (const auto& p : items)
            v.push_back(json::object({{"path", json::quote(p.first)}, {"message", json::quote(p.second)}}));
        return json::array(v);
    }
    // Wirft code mit detail.problems, wenn Probleme gesammelt wurden.
    void raise_if_any(const err::Code& code, const std::string& message) const {
        if (items.empty()) return;
        std::string m = message + ": " + items.front().first + " – " + items.front().second;
        if (items.size() > 1) m += " (und " + std::to_string(items.size() - 1) + " weitere)";
        throw Error(code, m, json::object({{"problems", json_array()}}));
    }
};

// Zahl aus JSON (Zahl oder Text, auch "12,50"); leer → has = false. Ungültig → Problem.
inline bool jdec(const json::Value* o, const char* key, Decimal& out, Problems& p, const std::string& path) {
    const std::string s = jstr(o, key);
    if (s.empty()) return false;
    if (!Decimal::parse(s, out)) {
        p.add(path, "keine gültige Zahl: " + s);
        return false;
    }
    return true;
}

// Datum aus JSON ("2026-12-09", "09.12.2026", …) als "YYYY-MM-DD"; leer → "". Ungültig → Problem.
inline std::string jdate(const json::Value* o, const char* key, Problems& p, const std::string& path) {
    const std::string s = jstr(o, key);
    if (s.empty()) return {};
    datetime::Parts d;
    if (!datetime::parse(s, d)) {
        p.add(path, "kein gültiges Datum: " + s);
        return {};
    }
    d.hasTime = false;
    return datetime::format(d);
}

}  // namespace gfm::biz
