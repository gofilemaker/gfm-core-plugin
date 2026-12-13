// gFM Core – IBAN, BIC, Gläubiger-ID, Leitweg-ID, Bankleitzahlen (siehe iban.h)
#include "biz/iban.h"

#include <cstring>
#include <fstream>
#include <map>
#include <mutex>

namespace gfm::biz {
namespace {

// SWIFT IBAN Registry (Länge der IBAN, Aufbau der BBAN; leer = nur Länge geprüft). Bankkennung/Filiale/Konto
// als Position in der BBAN (Start, Länge), 0/0 = nicht zerlegt.
struct Country {
    const char* code;
    int length;
    const char* bban;  // z. B. "8!n10!n"
    int bankPos, bankLen, branchPos, branchLen, accountPos, accountLen;
    bool sepa;
};

// Stand: SWIFT IBAN Registry 2025; SEPA-Raum laut EPC-Länderliste (EU/EWR, CH, GB, SM, VA, MC, AD, GI).
const Country kCountries[] = {
    {"AD", 24, "4!n4!n12!c", 0, 4, 4, 4, 8, 12, true},
    {"AE", 23, "3!n16!n", 0, 3, 0, 0, 3, 16, false},
    {"AL", 28, "8!n16!c", 0, 3, 3, 4, 8, 16, false},
    {"AT", 20, "5!n11!n", 0, 5, 0, 0, 5, 11, true},
    {"AZ", 28, "4!a20!c", 0, 4, 0, 0, 4, 20, false},
    {"BA", 20, "3!n3!n8!n2!n", 0, 3, 3, 3, 6, 8, false},
    {"BE", 16, "3!n7!n2!n", 0, 3, 0, 0, 3, 7, true},
    {"BG", 22, "4!a4!n2!n8!c", 0, 4, 4, 4, 10, 8, true},
    {"BH", 22, "4!a14!c", 0, 4, 0, 0, 4, 14, false},
    {"BI", 27, "5!n5!n11!n2!n", 0, 5, 5, 5, 10, 11, false},
    {"BR", 29, "8!n5!n10!n1!a1!c", 0, 8, 8, 5, 13, 10, false},
    {"BY", 28, "4!c4!n16!c", 0, 4, 0, 0, 8, 16, false},
    {"CH", 21, "5!n12!c", 0, 5, 0, 0, 5, 12, true},
    {"CR", 22, "4!n14!n", 0, 4, 0, 0, 4, 14, false},
    {"CY", 28, "3!n5!n16!c", 0, 3, 3, 5, 8, 16, true},
    {"CZ", 24, "4!n6!n10!n", 0, 4, 0, 0, 4, 16, true},
    {"DE", 22, "8!n10!n", 0, 8, 0, 0, 8, 10, true},
    {"DJ", 27, "5!n5!n11!n2!n", 0, 5, 5, 5, 10, 11, false},
    {"DK", 18, "4!n9!n1!n", 0, 4, 0, 0, 4, 10, true},
    {"DO", 28, "4!c20!n", 0, 4, 0, 0, 4, 20, false},
    {"EE", 20, "2!n14!n", 0, 2, 0, 0, 2, 14, true},
    {"EG", 29, "4!n4!n17!n", 0, 4, 4, 4, 8, 17, false},
    {"ES", 24, "4!n4!n1!n1!n10!n", 0, 4, 4, 4, 10, 10, true},
    {"FI", 18, "3!n11!n", 0, 3, 0, 0, 3, 11, true},
    {"FK", 18, "2!a12!n", 0, 2, 0, 0, 2, 12, false},
    {"FO", 18, "4!n9!n1!n", 0, 4, 0, 0, 4, 10, false},
    {"FR", 27, "5!n5!n11!c2!n", 0, 5, 5, 5, 10, 11, true},
    {"GB", 22, "4!a6!n8!n", 0, 4, 4, 6, 10, 8, true},
    {"GE", 22, "2!a16!n", 0, 2, 0, 0, 2, 16, false},
    {"GI", 23, "4!a15!c", 0, 4, 0, 0, 4, 15, true},
    {"GL", 18, "4!n9!n1!n", 0, 4, 0, 0, 4, 10, false},
    {"GR", 27, "3!n4!n16!c", 0, 3, 3, 4, 7, 16, true},
    {"GT", 28, "4!c20!c", 0, 4, 0, 0, 4, 20, false},
    {"HN", 28, "4!a20!n", 0, 4, 0, 0, 4, 20, false},
    {"HR", 21, "7!n10!n", 0, 7, 0, 0, 7, 10, true},
    {"HU", 28, "3!n4!n1!n15!n1!n", 0, 3, 3, 4, 8, 16, true},
    {"IE", 22, "4!a6!n8!n", 0, 4, 4, 6, 10, 8, true},
    {"IL", 23, "3!n3!n13!n", 0, 3, 3, 3, 6, 13, false},
    {"IQ", 23, "4!a3!n12!n", 0, 4, 4, 3, 7, 12, false},
    {"IS", 26, "4!n2!n6!n10!n", 0, 4, 0, 0, 6, 6, true},
    {"IT", 27, "1!a5!n5!n12!c", 1, 5, 6, 5, 11, 12, true},
    {"JO", 30, "4!a4!n18!c", 0, 4, 4, 4, 8, 18, false},
    {"KW", 30, "4!a22!c", 0, 4, 0, 0, 4, 22, false},
    {"KZ", 20, "3!n13!c", 0, 3, 0, 0, 3, 13, false},
    {"LB", 28, "4!n20!c", 0, 4, 0, 0, 4, 20, false},
    {"LC", 32, "4!a24!c", 0, 4, 0, 0, 4, 24, false},
    {"LI", 21, "5!n12!c", 0, 5, 0, 0, 5, 12, true},
    {"LT", 20, "5!n11!n", 0, 5, 0, 0, 5, 11, true},
    {"LU", 20, "3!n13!c", 0, 3, 0, 0, 3, 13, true},
    {"LV", 21, "4!a13!c", 0, 4, 0, 0, 4, 13, true},
    {"LY", 25, "3!n3!n15!n", 0, 3, 3, 3, 6, 15, false},
    {"MC", 27, "5!n5!n11!c2!n", 0, 5, 5, 5, 10, 11, true},
    {"MD", 24, "2!c18!c", 0, 2, 0, 0, 2, 18, false},
    {"ME", 22, "3!n13!n2!n", 0, 3, 0, 0, 3, 13, false},
    {"MK", 19, "3!n10!c2!n", 0, 3, 0, 0, 3, 10, false},
    {"MN", 20, "4!n12!n", 0, 4, 0, 0, 4, 12, false},
    {"MR", 27, "5!n5!n11!n2!n", 0, 5, 5, 5, 10, 11, false},
    {"MT", 31, "4!a5!n18!c", 0, 4, 4, 5, 9, 18, true},
    {"MU", 30, "4!a2!n2!n12!n3!n3!a", 0, 6, 6, 2, 8, 12, false},
    {"NI", 28, "4!a20!n", 0, 4, 0, 0, 4, 20, false},
    {"NL", 18, "4!a10!n", 0, 4, 0, 0, 4, 10, true},
    {"NO", 15, "4!n6!n1!n", 0, 4, 0, 0, 4, 7, true},
    {"OM", 23, "3!n16!c", 0, 3, 0, 0, 3, 16, false},
    {"PK", 24, "4!a16!c", 0, 4, 0, 0, 4, 16, false},
    {"PL", 28, "8!n16!n", 0, 8, 0, 0, 8, 16, true},
    {"PS", 29, "4!a21!c", 0, 4, 0, 0, 4, 21, false},
    {"PT", 25, "4!n4!n11!n2!n", 0, 4, 4, 4, 8, 11, true},
    {"QA", 29, "4!a21!c", 0, 4, 0, 0, 4, 21, false},
    {"RO", 24, "4!a16!c", 0, 4, 0, 0, 4, 16, true},
    {"RS", 22, "3!n13!n2!n", 0, 3, 0, 0, 3, 13, false},
    {"RU", 33, "9!n5!n15!c", 0, 9, 9, 5, 14, 15, false},
    {"SA", 24, "2!n18!c", 0, 2, 0, 0, 2, 18, false},
    {"SC", 31, "4!a2!n2!n16!n3!a", 0, 6, 6, 2, 8, 16, false},
    {"SD", 18, "2!n12!n", 0, 2, 0, 0, 2, 12, false},
    {"SE", 24, "3!n16!n1!n", 0, 3, 0, 0, 3, 17, true},
    {"SI", 19, "5!n8!n2!n", 0, 5, 0, 0, 5, 8, true},
    {"SK", 24, "4!n6!n10!n", 0, 4, 0, 0, 4, 16, true},
    {"SM", 27, "1!a5!n5!n12!c", 1, 5, 6, 5, 11, 12, true},
    {"SO", 23, "4!n3!n12!n", 0, 4, 4, 3, 7, 12, false},
    {"ST", 25, "4!n4!n11!n2!n", 0, 4, 4, 4, 8, 11, false},
    {"SV", 28, "4!a20!n", 0, 4, 0, 0, 4, 20, false},
    {"TL", 23, "3!n14!n2!n", 0, 3, 0, 0, 3, 14, false},
    {"TN", 24, "2!n3!n13!n2!n", 0, 2, 2, 3, 5, 13, false},
    {"TR", 26, "5!n1!n16!c", 0, 5, 0, 0, 6, 16, false},
    {"UA", 29, "6!n19!c", 0, 6, 0, 0, 6, 19, false},
    {"VA", 22, "3!n15!n", 0, 3, 0, 0, 3, 15, true},
    {"VG", 24, "4!a16!n", 0, 4, 0, 0, 4, 16, false},
    {"XK", 20, "4!n10!n2!n", 0, 4, 0, 0, 4, 10, false},
    {"YE", 30, "4!a4!n18!c", 0, 4, 4, 4, 8, 18, false},
};

const Country* find_country(const std::string& code) {
    for (const Country& c : kCountries)
        if (code == c.code) return &c;
    return nullptr;
}

bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

// Prüft die BBAN gegen "8!n10!n" usw.
bool matches_format(const std::string& bban, const char* fmt) {
    size_t pos = 0;
    const char* p = fmt;
    while (*p) {
        int n = 0;
        while (is_digit(*p)) n = n * 10 + (*p++ - '0');
        if (*p == '!') ++p;
        const char kind = *p++;
        for (int i = 0; i < n; ++i, ++pos) {
            if (pos >= bban.size()) return false;
            const char c = bban[pos];
            if (kind == 'n' && !is_digit(c)) return false;
            if (kind == 'a' && !is_upper(c)) return false;
            if (kind == 'c' && !is_digit(c) && !is_upper(c)) return false;
        }
    }
    return pos == bban.size();
}

// Rest modulo 97 einer Zeichenfolge aus Ziffern und Großbuchstaben (A = 10 … Z = 35)
int mod97(const std::string& s) {
    int r = 0;
    for (char c : s) {
        if (is_digit(c)) r = (r * 10 + (c - '0')) % 97;
        else if (is_upper(c)) r = (r * 100 + (c - 'A' + 10)) % 97;
        else return -1;
    }
    return r;
}

std::string normalize(const std::string& text) {
    std::string s;
    for (char c : text) {
        if (c == ' ' || c == '-' || c == '\t' || c == '\n' || c == '\r' || c == '.') continue;
        s += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    }
    if (s.rfind("IBAN", 0) == 0 && s.size() > 6 && is_upper(s[4])) s.erase(0, 4);
    return s;
}

}  // namespace

IbanInfo check_iban(const std::string& text) {
    IbanInfo r;
    const std::string s = normalize(text);
    r.iban = s;
    if (s.empty()) { r.error = "EMPTY"; return r; }
    for (char c : s)
        if (!is_digit(c) && !is_upper(c)) { r.error = "CHARACTERS"; return r; }
    if (s.size() < 5 || !is_upper(s[0]) || !is_upper(s[1]) || !is_digit(s[2]) || !is_digit(s[3])) {
        r.error = "FORMAT";
        return r;
    }
    r.country = s.substr(0, 2);
    r.checkDigits = s.substr(2, 2);
    r.bban = s.substr(4);
    for (size_t i = 0; i < s.size(); i += 4) {
        if (i) r.formatted += ' ';
        r.formatted += s.substr(i, 4);
    }
    const Country* c = find_country(r.country);
    if (!c) { r.error = "COUNTRY_UNKNOWN"; return r; }
    r.expectedLength = c->length;
    r.sepa = c->sepa;
    if (static_cast<int>(s.size()) != c->length) { r.error = "LENGTH"; return r; }
    if (!matches_format(r.bban, c->bban)) { r.error = "FORMAT"; return r; }
    if (mod97(r.bban + s.substr(0, 4)) != 1) { r.error = "CHECKSUM"; return r; }
    if (c->bankLen) r.bankCode = r.bban.substr(static_cast<size_t>(c->bankPos), static_cast<size_t>(c->bankLen));
    if (c->branchLen) r.branchCode = r.bban.substr(static_cast<size_t>(c->branchPos), static_cast<size_t>(c->branchLen));
    if (c->accountLen) r.account = r.bban.substr(static_cast<size_t>(c->accountPos), static_cast<size_t>(c->accountLen));
    r.valid = true;
    return r;
}

std::string iban_check_digits(const std::string& country, const std::string& bban) {
    const int r = mod97(normalize(bban) + normalize(country) + "00");
    if (r < 0) return {};
    const int d = 98 - r;
    return std::string(1, static_cast<char>('0' + d / 10)) + static_cast<char>('0' + d % 10);
}

bool check_bic(const std::string& bicIn) {
    const std::string b = normalize(bicIn);
    if (b.size() != 8 && b.size() != 11) return false;
    for (size_t i = 0; i < 6; ++i)
        if (!is_upper(b[i])) return false;
    for (size_t i = 6; i < b.size(); ++i)
        if (!is_upper(b[i]) && !is_digit(b[i])) return false;
    return true;
}

bool check_creditor_id(const std::string& idIn) {
    const std::string s = normalize(idIn);
    if (s.size() < 8 || s.size() > 35 || !is_upper(s[0]) || !is_upper(s[1]) || !is_digit(s[2]) || !is_digit(s[3]))
        return false;
    for (char c : s)
        if (!is_digit(c) && !is_upper(c)) return false;
    if (s.compare(0, 2, "DE") == 0 && s.size() != 18) return false;
    // Prüfung über nationale Kennung (ab Stelle 8) + Land + Prüfziffern; Geschäftsbereich (5–7) zählt nicht.
    return mod97(s.substr(7) + s.substr(0, 4)) == 1;
}

bool check_leitweg_id(const std::string& idIn) {
    std::string s;
    for (char c : idIn) s += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    // Aufbau: 2–12 Ziffern [- 1–30 Zeichen A–Z/0–9] - 2 Ziffern
    const size_t first = s.find('-'), last = s.rfind('-');
    if (first == std::string::npos) return false;
    const std::string grob = s.substr(0, first), pz = s.substr(last + 1);
    if (grob.size() < 2 || grob.size() > 12 || pz.size() != 2) return false;
    for (char c : grob)
        if (!is_digit(c)) return false;
    for (char c : pz)
        if (!is_digit(c)) return false;
    std::string fein;
    if (last != first) {
        fein = s.substr(first + 1, last - first - 1);
        if (fein.empty() || fein.size() > 30) return false;
        for (char c : fein)
            if (!is_digit(c) && !is_upper(c)) return false;
    }
    return mod97(grob + fein + pz) == 1;
}

// ---- Bankleitzahlendatei ----
namespace {
std::mutex g_bankMutex;
std::map<std::string, BankInfo> g_banks;
std::string g_bankSource;

std::string latin1_to_utf8(const std::string& in) {
    std::string out;
    for (unsigned char c : in) {
        if (c < 0x80) out += static_cast<char>(c);
        else {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}
std::string field(const std::string& line, size_t start1, size_t len) {
    if (line.size() < start1 - 1 + len) return {};
    std::string f = line.substr(start1 - 1, len);
    while (!f.empty() && (f.back() == ' ')) f.pop_back();
    size_t i = 0;
    while (i < f.size() && f[i] == ' ') ++i;
    return latin1_to_utf8(f.substr(i));
}
}  // namespace

size_t load_bank_directory(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return 0;
    std::map<std::string, BankInfo> banks;
    std::map<std::string, std::string> anyBic;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 168) continue;
        const std::string blz = field(line, 1, 8);
        if (blz.size() != 8) continue;
        const std::string bic = field(line, 140, 11);
        if (!bic.empty() && !anyBic.count(blz)) anyBic[blz] = bic;
        if (line[8] != '1') continue;  // nur Hauptstelle (Merkmal 1)
        BankInfo b;
        b.blz = blz;
        b.name = field(line, 10, 58);
        b.postcode = field(line, 68, 5);
        b.city = field(line, 73, 35);
        b.shortName = field(line, 108, 27);
        b.bic = bic;
        b.deleted = line[159] == '1';
        const std::string succ = field(line, 161, 8);
        if (succ != "00000000") b.successor = succ;
        banks[blz] = b;
    }
    for (auto& [blz, b] : banks)
        if (b.bic.empty() && anyBic.count(blz)) b.bic = anyBic[blz];
    if (banks.empty()) return 0;
    std::lock_guard<std::mutex> lock(g_bankMutex);
    g_banks.swap(banks);
    const size_t slash = path.find_last_of("/\\");
    g_bankSource = slash == std::string::npos ? path : path.substr(slash + 1);
    return g_banks.size();
}

bool find_bank(const std::string& blz, BankInfo& out) {
    std::lock_guard<std::mutex> lock(g_bankMutex);
    auto it = g_banks.find(blz);
    if (it == g_banks.end()) return false;
    out = it->second;
    return true;
}

size_t bank_directory_size() {
    std::lock_guard<std::mutex> lock(g_bankMutex);
    return g_banks.size();
}
std::string bank_directory_source() {
    std::lock_guard<std::mutex> lock(g_bankMutex);
    return g_bankSource;
}

}  // namespace gfm::biz
