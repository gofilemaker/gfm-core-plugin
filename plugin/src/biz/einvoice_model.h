// gFM Core – E-Rechnung: Hilfen zum Bauen und Lesen des JSON-Modells (intern, nur für einvoice_*.cpp)
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "biz/decimal.h"
#include "biz/json_access.h"
#include "util/util.h"

namespace gfm::biz::einv::m {

using V = json::Value;
using T = json::Value::Type;

inline V obj() { V v; v.type = T::Object; return v; }
inline V arr() { V v; v.type = T::Array; return v; }
inline V str(const std::string& s) { V v; v.type = T::String; v.s = s; return v; }
inline V num(const Decimal& d) { V v; v.type = T::Number; v.s = d.str(); v.n = d.to_double(); return v; }
inline V boolean(bool b) { V v; v.type = T::Bool; v.b = b; return v; }

inline bool is_empty(const V& v) {
    switch (v.type) {
    case T::Null: return true;
    case T::String: return v.s.empty();
    case T::Array: return v.items.empty();
    case T::Object: return v.members.empty();
    default: return false;
    }
}

// Setzt bzw. ersetzt key, wenn v nicht leer ist.
inline void set(V& o, const std::string& key, V v) {
    if (is_empty(v)) return;
    for (auto& m : o.members)
        if (m.first == key) { m.second = std::move(v); return; }
    o.members.emplace_back(key, std::move(v));
}
inline void set_str(V& o, const std::string& key, const std::string& s) { set(o, key, str(s)); }
// Zahl aus Text (XML); nicht lesbare Zahlen bleiben Text, damit nichts verloren geht.
inline void set_num(V& o, const std::string& key, const std::string& s) {
    if (s.empty()) return;
    Decimal d;
    if (Decimal::parse(s, d)) set(o, key, num(d));
    else set(o, key, str(s));
}
inline void set_dec(V& o, const std::string& key, const Decimal& d) { set(o, key, num(d)); }
inline void push(V& a, V v) {
    if (!is_empty(v)) a.items.push_back(std::move(v));
}
inline V* member(V& o, const std::string& key) {
    for (auto& m : o.members)
        if (m.first == key) return &m.second;
    return nullptr;
}

// Lesen mit Pfad "a.b" (nur Objekte)
inline const V* at(const V* o, const std::string& path) {
    const V* v = o;
    size_t s = 0;
    while (v && s <= path.size()) {
        const size_t e = path.find('.', s);
        v = v->get(path.substr(s, e == std::string::npos ? std::string::npos : e - s));
        if (e == std::string::npos) break;
        s = e + 1;
    }
    return v;
}
inline std::string s(const V* o, const std::string& path) {
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos) return jstr(o, path.c_str());
    return jstr(at(o, path.substr(0, dot)), path.substr(dot + 1).c_str());
}
inline bool d(const V* o, const std::string& path, Decimal& out) {
    const std::string t = s(o, path);
    return !t.empty() && Decimal::parse(t, out);
}
inline const V* list(const V* o, const char* key) { return jarr(o, key); }
inline const std::vector<V>& items_or_empty(const V* o, const char* key) {
    static const std::vector<V> empty;
    const V* a = jarr(o, key);
    return a ? a->items : empty;
}

}  // namespace gfm::biz::einv::m
