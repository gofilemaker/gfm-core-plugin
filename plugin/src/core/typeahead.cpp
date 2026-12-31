#include "core/typeahead.h"

#include <algorithm>
#include <vector>

#include "util/util.h"

namespace gfm::typeahead {

namespace {
constexpr Number kNumbers[] = {
#include "core/function_numbers.inc"
};

constexpr Elsewhere kElsewhere[] = {
#include "core/function_platforms.inc"
};

bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_lower(char c) { return c >= 'a' && c <= 'z'; }
}  // namespace

const Number* numbers() { return kNumbers; }
std::size_t number_count() { return sizeof(kNumbers) / sizeof(kNumbers[0]); }

short number_of(const std::string& name) {
    for (const Number& n : kNumbers)
        if (name == n.name) return n.id;
    return 0;
}

const Elsewhere* elsewhere_table() { return kElsewhere; }
std::size_t elsewhere_count() { return sizeof(kElsewhere) / sizeof(kElsewhere[0]); }

const Elsewhere* elsewhere(const std::string& name) {
    const std::string wanted = utf::to_lower_ascii(name);
    for (const Elsewhere& e : kElsewhere)
        if (wanted == utf::to_lower_ascii(e.name)) return &e;
    return nullptr;
}

std::string alias_name(const std::string& name) {
    std::string a = "GFM_" + name;
    std::replace(a.begin(), a.end(), '.', '_');
    return a;
}

std::string prototype(const std::string& name, const std::string& signature) {
    // Die Signatur der Referenz hat schon die Form, die FileMaker anzeigt; nur der Name wird ersetzt.
    if (signature.compare(0, name.size(), name) == 0) return alias_name(name) + signature.substr(name.size());
    return alias_name(name);
}

std::string words(const std::string& name) {
    const std::size_t dot = name.find('.');
    const std::string mod = name.substr(0, dot);
    const std::string fn = dot == std::string::npos ? std::string() : name.substr(dot + 1);
    std::vector<std::string> w = {"GFM", mod};
    if (!fn.empty()) w.push_back(fn);
    // Wortteile: CheckPDFA → Check, PDFA; ToPDFA → To, PDFA; GetHTTPHeader → Get, HTTP, Header
    std::vector<std::string> parts;
    std::string cur;
    for (std::size_t i = 0; i < fn.size(); ++i) {
        const char c = fn[i];
        const bool prevLow = i > 0 && is_lower(fn[i - 1]);
        const bool prevUp = i > 0 && is_upper(fn[i - 1]);
        const bool nextLow = i + 1 < fn.size() && is_lower(fn[i + 1]);
        if (is_upper(c) && !cur.empty() && (prevLow || (prevUp && nextLow))) {
            parts.push_back(cur);
            cur.clear();
        }
        cur += c;
    }
    if (!cur.empty()) parts.push_back(cur);
    if (parts.size() > 1)
        for (const auto& p : parts)
            if (p.size() > 1 && std::find(w.begin(), w.end(), p) == w.end()) w.push_back(p);
    w.push_back(name);
    std::string out;
    for (const auto& x : w) out += (out.empty() ? "" : " ") + x;
    return out;
}

}  // namespace gfm::typeahead
