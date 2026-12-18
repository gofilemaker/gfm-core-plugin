// gFM Core – gemeinsame Texte für den Info- und Einstellungsdialog (prefs_mac.mm, prefs_win.cpp; seit 0.15.0)
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/fmx.h"
#include "core/settings.h"

namespace gfm::prefs {

inline std::string T(const std::string& lang, const std::string& key) { return i18n::text(lang, key); }

// Ersetzt %1 und %2
inline std::string fill_in(std::string s, const std::string& a, const std::string& b = {}) {
    for (const auto& kv : {std::pair<std::string, std::string>{"%1", a}, {"%2", b}})
        if (const size_t p = s.find(kv.first); p != std::string::npos) s.replace(p, kv.first.size(), kv.second);
    return s;
}

// 0 → "sofort", 250 → "0,25 s", 1000 → "1 s" (Dezimalzeichen der Sprache)
inline std::string seconds_label(const std::string& lang, int ms) {
    if (ms <= 0) return T(lang, "delay.0");
    std::string s = std::to_string(ms / 1000);
    if (const int rest = ms % 1000) {
        std::string frac = std::to_string(1000 + rest).substr(1);
        while (!frac.empty() && frac.back() == '0') frac.pop_back();
        s += T(lang, "decimal") + frac;
    }
    return s + " s";
}

inline std::string signature_text(const std::string& lang, const json::Value* sig) {
    if (!sig) return T(lang, "sig.unknown");
    const std::string st = sig->get("status") ? sig->get("status")->text() : "unknown";
    const json::Value* n = sig->get("notarized");
    const bool notarized = n && n->is(json::Value::Type::Bool) && n->b;
    if (st == "developerId") return T(lang, notarized ? "sig.notarized" : "sig.developerId");
    if (st == "signed" || st == "adhoc" || st == "unsigned" || st == "invalid") return T(lang, "sig." + st);
    return T(lang, "sig.unknown");
}

inline std::string engines_text(const std::string& lang, const json::Value* list) {
    std::string out;
    if (!list || !list->is(json::Value::Type::Array)) return out;
    for (const auto& e : list->items) {
        const std::string name = e.get("name") ? e.get("name")->text() : "";
        const bool present = e.get("present") && e.get("present")->b;
        const std::string label = name == "gfm-mail-engine" ? "Mail Engine" : name == "gfm-sql-engine" ? "SQL Engine"
                                  : name == "gfm-license-engine" ? "License Engine" : name;
        if (!out.empty()) out += "  \xC2\xB7  ";
        out += label + (lang == "fr" ? "\xC2\xA0: " : ": ") + T(lang, present ? "engine.present" : "engine.missing");
    }
    return out;
}

// Zeilen des Info-Reiters (Beschriftung, Wert)
inline std::vector<std::pair<std::string, std::string>> info_rows(const std::string& lang, const json::Value& info) {
    auto field = [&](const char* k) { return info.get(k) ? info.get(k)->text() : std::string(); };
    std::string build = field("build");
    if (build.size() > 10) build.resize(10);
    const size_t modules = info.get("modules") ? info.get("modules")->items.size() : 0;
    const std::string dot = "  \xC2\xB7  ";
    return {
        {T(lang, "info.version"), field("version") + (build.empty() ? "" : dot + "Build " + build)},
        {T(lang, "info.platform"), field("platform") + dot + field("arch")},
        {T(lang, "info.filemaker"), field("appVersion").empty() ? "\xE2\x80\x93" : field("appVersion")},
        {T(lang, "info.signature"), signature_text(lang, info.get("signature"))},
        {T(lang, "info.license"), "Apache-2.0"},
        {T(lang, "info.functions"), fill_in(T(lang, "info.functions.value"), field("functions"), std::to_string(modules))},
        {T(lang, "info.engines"), engines_text(lang, info.get("engines"))},
    };
}

// Link-Schaltflächen: Schlüssel und Adresse
inline std::vector<std::pair<std::string, std::string>> links(const std::string& lang) {
    return {{"link.plugin", i18n::site_url(lang, "")},
            {"link.docs", i18n::site_url(lang, "dokumentation/")},
            {"link.reference", i18n::site_url(lang, "dokumentation/funktionsreferenz/")},
            {"link.github", "https://github.com/gofilemaker/gfm-core-plugin"}};
}

// Text der Engine-Zeile im Einstellungsreiter; old = Zahl der alten Versionen
inline std::string engines_status(const std::string& lang, int& old) {
    const auto folders = settings::engine_folders(kVersion);
    old = 0;
    long long bytes = 0;
    for (const auto& f : folders)
        if (!f.current) {
            ++old;
            bytes += f.bytes;
        }
    if (folders.empty()) return T(lang, "engines.bundle");
    if (old == 0) return T(lang, "engines.noold");
    return fill_in(T(lang, "engines.old"), std::to_string(old), std::to_string((bytes + 524288) / 1048576));
}

// Zahl der freigegebenen Programme; der Hinweis (allow.hint) steht im Dialog in einer eigenen Zeile
inline std::string allow_status(const std::string& lang) {
    const auto allowed = settings::allowed_programs();
    return allowed.empty() ? T(lang, "allow.none") : fill_in(T(lang, "allow.count"), std::to_string(allowed.size()));
}

inline std::string copy_text() {
    return "gFM Core " + std::string(kVersion) + "\nCore.Info: " + core_info_json() +
           "\nCore.Settings: " + settings::to_json(settings::get()) + "\n";
}

}  // namespace gfm::prefs
