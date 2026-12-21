// gFM Core – Lizenzmodul: Ansprüche lesen (siehe claims.h)
#include "license/claims.h"

#include <cstdio>
#include <cstdlib>

namespace gfm::license {

const json::Value* claim(const json::Value& o, const std::string& key) {
    if (!o.is(json::Value::Type::Object)) return nullptr;
    const json::Value* found = nullptr;
    for (const auto& m : o.members)
        if (m.first == key) found = &m.second;
    return found;
}

bool claim_null(const json::Value& o, const std::string& key) {
    const json::Value* v = claim(o, key);
    return !v || v->is(json::Value::Type::Null);
}

bool claim_is_string(const json::Value& o, const std::string& key) {
    const json::Value* v = claim(o, key);
    return v && v->is(json::Value::Type::String);
}

std::string claim_string(const json::Value& o, const std::string& key) {
    const json::Value* v = claim(o, key);
    return v && v->is(json::Value::Type::String) ? v->s : std::string();
}

bool value_int(const json::Value* v, long long& out) {
    if (!v || !v->is(json::Value::Type::Number)) return false;
    const std::string& t = v->s;
    size_t i = t[0] == '-' ? 1 : 0;
    if (i >= t.size() || t.size() - i > 18) return false;
    for (size_t k = i; k < t.size(); ++k)
        if (t[k] < '0' || t[k] > '9') return false;
    if (t.size() - i > 1 && t[i] == '0') return false;
    out = std::strtoll(t.c_str(), nullptr, 10);
    return true;
}

bool claim_int(const json::Value& o, const std::string& key, long long& out) { return value_int(claim(o, key), out); }

namespace {
long long days_from_civil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}
void civil_from_days(long long z, long long& y, unsigned& m, unsigned& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<long long>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += m <= 2;
}
}  // namespace

bool parse_utc(const json::Value* v, long long& out) {
    if (!v || !v->is(json::Value::Type::String) || v->s.size() != 20) return false;
    const std::string& s = v->s;
    static const char* pattern = "dddd-dd-ddTdd:dd:ddZ";
    for (size_t i = 0; i < 20; ++i) {
        if (pattern[i] == 'd') {
            if (s[i] < '0' || s[i] > '9') return false;
        } else if (s[i] != pattern[i]) {
            return false;
        }
    }
    auto num = [&](size_t pos, size_t len) { return std::atoi(s.substr(pos, len).c_str()); };
    const int y = num(0, 4), mo = num(5, 2), d = num(8, 2), h = num(11, 2), mi = num(14, 2), se = num(17, 2);
    static const int mdays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if (mo < 1 || mo > 12 || d < 1 || d > mdays[mo - 1] + (mo == 2 && leap ? 1 : 0) || h > 23 || mi > 59 || se > 59) return false;
    out = days_from_civil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400 + h * 3600 + mi * 60 + se;
    return true;
}

std::string format_utc(long long t) {
    long long days = t / 86400, rest = t % 86400;
    if (rest < 0) {
        rest += 86400;
        --days;
    }
    long long y;
    unsigned m, d;
    civil_from_days(days, y, m, d);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04lld-%02u-%02uT%02lld:%02lld:%02lldZ", y, m, d, rest / 3600, rest % 3600 / 60, rest % 60);
    return buf;
}

}  // namespace gfm::license
