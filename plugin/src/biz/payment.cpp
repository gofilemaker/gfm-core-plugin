// gFM Core – GiroCode, Swiss QR, SEPA-Zeichensatz, SEPA-Dateien (siehe payment.h)
#include "biz/payment.h"

#include <cmath>
#include <ctime>
#include <map>
#include <mutex>
#include <tuple>

#include "biz/decimal.h"
#include "biz/iban.h"
#include "biz/json_access.h"
#include "biz/xml_writer.h"

namespace gfm::biz {
namespace {

// höchstens n Zeichen (UTF-8, ohne ein Zeichen zu zerschneiden)
std::string utf8_prefix(const std::string& s, size_t n) {
    size_t chars = 0, i = 0;
    for (; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            if (chars == n) break;
            ++chars;
        }
    }
    return s.substr(0, i);
}

size_t utf8_length(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

bool is_upper(char c) { return c >= 'A' && c <= 'Z'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

int mod97(const std::string& s) {
    int r = 0;
    for (char c : s) {
        if (is_digit(c)) r = (r * 10 + (c - '0')) % 97;
        else if (is_upper(c)) r = (r * 100 + (c - 'A' + 10)) % 97;
        else return -1;
    }
    return r;
}

std::string upper_nospace(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == ' ') continue;
        o += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    }
    return o;
}

// Betrag für Zahlungen: 0,01 … 999.999.999,99, höchstens zwei Nachkommastellen
bool payment_amount(const json::Value* o, const char* key, Decimal& out, Problems& p, const std::string& path,
                    bool required) {
    if (!jdec(o, key, out, p, path)) {
        if (required && jstr(o, key).empty()) p.add(path, "Betrag fehlt");
        return false;
    }
    if (out.round(2) != out) { p.add(path, "mehr als zwei Nachkommastellen: " + out.str()); return false; }
    if (out < Decimal::raw(1, 2) || out > Decimal::raw(99999999999LL, 2)) {
        p.add(path, "Betrag außerhalb 0,01 … 999.999.999,99: " + out.str());
        return false;
    }
    return true;
}

void max_len(Problems& p, const std::string& path, const std::string& v, size_t n) {
    if (utf8_length(v) > n) p.add(path, "länger als " + std::to_string(n) + " Zeichen");
}

}  // namespace

// ---------------------------------------------------------------- Referenzen
bool check_rf_reference(const std::string& refIn) {
    const std::string r = upper_nospace(refIn);
    if (r.size() < 5 || r.size() > 25 || r.compare(0, 2, "RF") != 0 || !is_digit(r[2]) || !is_digit(r[3])) return false;
    for (char c : r)
        if (!is_digit(c) && !is_upper(c)) return false;
    return mod97(r.substr(4) + r.substr(0, 4)) == 1;
}

std::string rf_reference(const std::string& baseIn) {
    const std::string b = upper_nospace(baseIn);
    if (b.empty() || b.size() > 21) return {};
    for (char c : b)
        if (!is_digit(c) && !is_upper(c)) return {};
    const int r = mod97(b + "RF00");
    const int d = 98 - r;
    return std::string("RF") + static_cast<char>('0' + d / 10) + static_cast<char>('0' + d % 10) + b;
}

bool check_qr_reference(const std::string& refIn) {
    const std::string r = upper_nospace(refIn);
    if (r.size() != 27) return false;
    static const int table[10] = {0, 9, 4, 6, 8, 2, 7, 1, 3, 5};
    int carry = 0;
    for (size_t i = 0; i < 26; ++i) {
        if (!is_digit(r[i])) return false;
        carry = table[(carry + (r[i] - '0')) % 10];
    }
    return is_digit(r[26]) && (10 - carry) % 10 == r[26] - '0';
}

// ---------------------------------------------------------------- SEPA-Zeichensatz
std::string sepa_text(const std::string& in, const std::string& charsetIn) {
    const bool dk = utf::to_lower_ascii(charsetIn) == "dk";
    static const std::map<char32_t, const char*> translit = {
        {U'ä', "ae"}, {U'ö', "oe"}, {U'ü', "ue"}, {U'Ä', "Ae"}, {U'Ö', "Oe"}, {U'Ü', "Ue"}, {U'ß', "ss"},
        {U'á', "a"}, {U'à', "a"}, {U'â', "a"}, {U'ã', "a"}, {U'å', "a"}, {U'ā', "a"}, {U'ą', "a"}, {U'æ', "ae"},
        {U'Á', "A"}, {U'À', "A"}, {U'Â', "A"}, {U'Ã', "A"}, {U'Å', "A"}, {U'Ą', "A"}, {U'Æ', "AE"},
        {U'ç', "c"}, {U'č', "c"}, {U'ć', "c"}, {U'Ç', "C"}, {U'Č', "C"}, {U'Ć', "C"}, {U'đ', "d"}, {U'ď', "d"},
        {U'Đ', "D"}, {U'Ď', "D"}, {U'é', "e"}, {U'è', "e"}, {U'ê', "e"}, {U'ë', "e"}, {U'ě', "e"}, {U'ę', "e"},
        {U'É', "E"}, {U'È', "E"}, {U'Ê', "E"}, {U'Ë', "E"}, {U'Ě', "E"}, {U'Ę', "E"}, {U'ğ', "g"}, {U'Ğ', "G"},
        {U'í', "i"}, {U'ì', "i"}, {U'î', "i"}, {U'ï', "i"}, {U'ı', "i"}, {U'Í', "I"}, {U'Ì', "I"}, {U'Î', "I"},
        {U'Ï', "I"}, {U'İ', "I"}, {U'ł', "l"}, {U'ľ', "l"}, {U'Ł', "L"}, {U'Ľ', "L"}, {U'ñ', "n"}, {U'ń', "n"},
        {U'ň', "n"}, {U'Ñ', "N"}, {U'Ń', "N"}, {U'Ň', "N"}, {U'ó', "o"}, {U'ò', "o"}, {U'ô', "o"}, {U'õ', "o"},
        {U'ø', "o"}, {U'ő', "o"}, {U'œ', "oe"}, {U'Ó', "O"}, {U'Ò', "O"}, {U'Ô', "O"}, {U'Õ', "O"}, {U'Ø', "O"},
        {U'Ő', "O"}, {U'Œ', "OE"}, {U'ř', "r"}, {U'Ř', "R"}, {U'š', "s"}, {U'ś', "s"}, {U'ş', "s"}, {U'Š', "S"},
        {U'Ś', "S"}, {U'Ş', "S"}, {U'ť', "t"}, {U'Ť', "T"}, {U'ú', "u"}, {U'ù', "u"}, {U'û', "u"}, {U'ů', "u"},
        {U'ű', "u"}, {U'Ú', "U"}, {U'Ù', "U"}, {U'Û', "U"}, {U'Ů', "U"}, {U'Ű', "U"}, {U'ý', "y"}, {U'ÿ', "y"},
        {U'Ý', "Y"}, {U'Ÿ', "Y"}, {U'ž', "z"}, {U'ź', "z"}, {U'ż', "z"}, {U'Ž', "Z"}, {U'Ź', "Z"}, {U'Ż', "Z"},
        {U'€', "EUR"}, {U'@', "(at)"}, {U'_', "-"}, {U'"', "'"}, {U'„', "'"}, {U'“', "'"}, {U'”', "'"},
        {U'‘', "'"}, {U'’', "'"}, {U'–', "-"}, {U'—', "-"}, {U'\t', " "}, {U'\r', " "}, {U'\n', " "},
        {U'[', "("}, {U']', ")"}, {U'{', "("}, {U'}', ")"}, {U';', ","}, {U'!', "."}, {U'#', "Nr."}};
    const std::u16string u = utf::utf8_to_utf16(in);
    std::string out;
    for (size_t i = 0; i < u.size(); ++i) {
        char32_t c = u[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < u.size()) { c = 0x10000 + ((c - 0xD800) << 10) + (u[i + 1] - 0xDC00); ++i; }
        const bool basic = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                           c == '/' || c == '-' || c == '?' || c == ':' || c == '(' || c == ')' || c == '.' ||
                           c == ',' || c == '\'' || c == '+' || c == ' ';
        if (basic) { out += static_cast<char>(c); continue; }
        if (dk && (c == U'Ä' || c == U'Ö' || c == U'Ü' || c == U'ä' || c == U'ö' || c == U'ü' || c == U'ß' ||
                   c == '&' || c == '*' || c == '$' || c == '%')) {
            std::u16string one(1, static_cast<char16_t>(c));
            out += utf::utf16_to_utf8(one);
            continue;
        }
        if (c == '&') { out += "+"; continue; }
        auto it = translit.find(c);
        out += it != translit.end() ? it->second : ".";
    }
    // doppelte Leerzeichen zusammenfassen, Ränder entfernen
    std::string r;
    for (char c : out)
        if (!(c == ' ' && (r.empty() || r.back() == ' '))) r += c;
    while (!r.empty() && r.back() == ' ') r.pop_back();
    return r;
}

// ---------------------------------------------------------------- GiroCode
std::string girocode_payload(const json::Value& p) {
    Problems pr;
    std::string version = jstr(&p, "version");
    if (version.empty()) version = "002";
    if (version != "001" && version != "002") pr.add("version", "nur 001 oder 002");
    const std::string name = jstr(&p, "name");
    if (name.empty()) pr.add("name", "Empfängername fehlt");
    max_len(pr, "name", name, 70);
    const IbanInfo iban = check_iban(jstr(&p, "iban"));
    if (!iban.valid) pr.add("iban", "IBAN ungültig (" + iban.error + ")");
    else if (!iban.sepa) pr.add("iban", "IBAN liegt nicht im SEPA-Raum");
    const std::string bic = upper_nospace(jstr(&p, "bic"));
    if (!bic.empty() && !check_bic(bic)) pr.add("bic", "BIC ungültig");
    if (bic.empty() && version == "001") pr.add("bic", "Version 001 verlangt die BIC");
    Decimal amount;
    const bool hasAmount = payment_amount(&p, "amount", amount, pr, "amount", false);
    const std::string purpose = upper_nospace(jstr(&p, "purpose"));
    if (!purpose.empty() && (purpose.size() != 4 || !is_upper(purpose[0]) || !is_upper(purpose[1]) ||
                             !is_upper(purpose[2]) || !is_upper(purpose[3])))
        pr.add("purpose", "Zweck-Code: vier Großbuchstaben (ISO 20022 ExternalPurpose1Code, z. B. GDDS, SUPP)");
    const std::string reference = upper_nospace(jstr(&p, "reference"));
    const std::string text = jstr(&p, "text");
    if (!reference.empty() && !text.empty())
        pr.add("reference", "entweder Referenz oder Verwendungszweck, nicht beides (EPC069-12)");
    max_len(pr, "reference", reference, 35);
    if (reference.rfind("RF", 0) == 0 && !check_rf_reference(reference)) pr.add("reference", "RF-Referenz: Prüfziffer falsch");
    max_len(pr, "text", text, 140);
    const std::string info = jstr(&p, "info");
    max_len(pr, "info", info, 70);
    pr.raise_if_any(err::SepaInvalid, "GiroCode-Daten ungültig");
    std::string lines[] = {"BCD", version, "1", "SCT", bic, name, iban.iban,
                           hasAmount ? "EUR" + amount.fixed(2) : "", purpose, reference, text, info};
    size_t last = 11;
    while (last > 6 && lines[last].empty()) --last;
    std::string out;
    for (size_t i = 0; i <= last; ++i) out += (i ? "\n" : "") + lines[i];
    if (out.size() > 331) {
        pr.add("text", "GiroCode-Inhalt länger als 331 Bytes");
        pr.raise_if_any(err::SepaInvalid, "GiroCode-Daten ungültig");
    }
    return out;
}

// ---------------------------------------------------------------- Swiss QR
std::string swissqr_text(const std::string& in, std::string* rejected) {
    // Zeichensatz IG QR-Rechnung 2.4, Kap. 4.1.1: Basic Latin, Latin-1 Supplement, Latin Extended A, Ș ș Ț ț, €.
    // Typografische Zeichen aus FileMaker (Anführungszeichen, Gedankenstrich, Auslassung) werden ersetzt,
    // Zeilenumbrüche und Tabulatoren zu Leerzeichen (sonst zerfiele der Code in falsche Zeilen).
    const std::u16string u = utf::utf8_to_utf16(in);
    std::u16string out;
    std::string bad;
    for (size_t i = 0; i < u.size(); ++i) {
        char32_t c = u[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < u.size()) { c = 0x10000 + ((c - 0xD800) << 10) + (u[i + 1] - 0xDC00); ++i; }
        const bool ok = (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0x17F) || (c >= 0x218 && c <= 0x21B) || c == 0x20AC;
        if (ok) { out += static_cast<char16_t>(c); continue; }
        if (c == '\t' || c == '\r' || c == '\n' || c == 0x2028 || c == 0x2029) { out += u' '; continue; }
        if (c == 0x2018 || c == 0x2019 || c == 0x201A || c == 0x201B || c == 0x2032) { out += u'\''; continue; }
        if (c == 0x201C || c == 0x201D || c == 0x201E || c == 0x201F || c == 0x2033) { out += u'"'; continue; }
        if ((c >= 0x2010 && c <= 0x2015) || c == 0x2212) { out += u'-'; continue; }
        if (c == 0x2026) { out += u"..."; continue; }
        if (c == 0x200B || c == 0x200C || c == 0x200D || c == 0xFEFF || c == 0xAD) continue;
        if (bad.size() < 40) {
            std::u16string one;
            if (c >= 0x10000) { one += static_cast<char16_t>(0xD800 + ((c - 0x10000) >> 10)); one += static_cast<char16_t>(0xDC00 + ((c - 0x10000) & 0x3FF)); }
            else one += static_cast<char16_t>(c);
            if (bad.find(utf::utf16_to_utf8(one)) == std::string::npos) bad += (bad.empty() ? "" : " ") + utf::utf16_to_utf8(one);
        }
    }
    if (rejected) *rejected = bad;
    std::string r = utf::utf16_to_utf8(out);
    // keine Füllzeichen: führende und folgende Leerzeichen entfernen, mehrere zu einem
    std::string t;
    for (char ch : r) {
        if (ch == ' ' && (t.empty() || t.back() == ' ')) continue;
        t += ch;
    }
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
}

namespace {
std::string swiss_field(const std::string& value, const std::string& path, Problems& pr) {
    std::string bad;
    std::string v = swissqr_text(value, &bad);
    if (!bad.empty()) pr.add(path, "Zeichen nicht erlaubt (Swiss-QR-Zeichensatz): " + bad);
    return v;
}

void swiss_address(const json::Value* a, const std::string& path, bool required, std::vector<std::string>& lines,
                   Problems& pr) {
    const std::string name = swiss_field(jstr(a, "name"), path + ".name", pr);
    if (!a || name.empty()) {
        if (required) pr.add(path + ".name", "Name fehlt");
        for (int i = 0; i < 7; ++i) lines.emplace_back();
        return;
    }
    const std::string street = swiss_field(jstr(a, "street"), path + ".street", pr);
    const std::string number = swiss_field(jstr(a, "buildingNumber"), path + ".buildingNumber", pr);
    std::string postcode = swiss_field(jstr(a, "postcode"), path + ".postcode", pr);
    const std::string city = swiss_field(jstr(a, "city"), path + ".city", pr);
    const std::string country = upper_nospace(jstr(a, "country"));
    // Postleitzahl ohne Landeskennzeichen ("CH-8000" → "8000")
    if (country.size() == 2 && postcode.size() > 3 && upper_nospace(postcode.substr(0, 2)) == country &&
        (postcode[2] == '-' || postcode[2] == ' '))
        postcode = swissqr_text(postcode.substr(3), nullptr);
    max_len(pr, path + ".name", name, 70);
    max_len(pr, path + ".street", street, 70);
    max_len(pr, path + ".buildingNumber", number, 16);
    if (postcode.empty()) pr.add(path + ".postcode", "Postleitzahl fehlt");
    max_len(pr, path + ".postcode", postcode, 16);
    if (city.empty()) pr.add(path + ".city", "Ort fehlt");
    max_len(pr, path + ".city", city, 35);
    if (country.size() != 2) pr.add(path + ".country", "Ländercode (ISO 3166, zwei Buchstaben) fehlt");
    lines.insert(lines.end(), {"S", name, street, number, postcode, city, country});
}
}  // namespace

std::string swissqr_payload(const json::Value& b) {
    Problems pr;
    const IbanInfo iban = check_iban(jstr(&b, "iban"));
    if (!iban.valid) pr.add("iban", "IBAN ungültig (" + (iban.error.empty() ? "fehlt" : iban.error) + ")");
    else if (iban.country != "CH" && iban.country != "LI") pr.add("iban", "nur IBAN aus CH oder LI");
    const bool qrIban = iban.valid && iban.bankCode >= "30000" && iban.bankCode <= "31999";
    std::vector<std::string> l = {"SPC", "0200", "1", iban.iban};
    swiss_address(jobj(&b, "creditor"), "creditor", true, l, pr);
    for (int i = 0; i < 7; ++i) l.emplace_back();  // endgültiger Zahlungsempfänger: reserviert
    Decimal amount;
    const bool hasAmount = payment_amount(&b, "amount", amount, pr, "amount", false);
    l.push_back(hasAmount ? amount.fixed(2) : "");
    std::string currency = upper_nospace(jstr(&b, "currency"));
    if (currency.empty()) currency = "CHF";
    if (currency != "CHF" && currency != "EUR") pr.add("currency", "nur CHF oder EUR");
    l.push_back(currency);
    swiss_address(jobj(&b, "debtor"), "debtor", false, l, pr);
    const std::string reference = upper_nospace(jstr(&b, "reference"));
    std::string type = upper_nospace(jstr(&b, "referenceType"));
    if (type.empty()) type = reference.empty() ? "NON" : (reference.rfind("RF", 0) == 0 ? "SCOR" : "QRR");
    if (type == "QRR") {
        if (!check_qr_reference(reference)) pr.add("reference", "QR-Referenz: 27 Ziffern mit Prüfziffer (Modulo 10 rekursiv)");
        if (iban.valid && !qrIban) pr.add("iban", "QR-Referenz verlangt eine QR-IBAN (IID 30000–31999)");
    } else if (type == "SCOR") {
        if (!check_rf_reference(reference)) pr.add("reference", "RF-Referenz ungültig (ISO 11649)");
        if (qrIban) pr.add("iban", "QR-IBAN verlangt eine QR-Referenz");
    } else if (type == "NON") {
        if (!reference.empty()) pr.add("reference", "Referenzart NON ohne Referenz");
        if (qrIban) pr.add("iban", "QR-IBAN verlangt eine QR-Referenz");
    } else {
        pr.add("referenceType", "QRR, SCOR oder NON");
    }
    // IG 2.4 (ab 14.11.2026, Ende von euroSIC): QR-IBAN und QR-Referenz nur noch für Rechnungen in CHF
    if (currency == "EUR" && (qrIban || type == "QRR"))
        pr.add(qrIban ? "iban" : "referenceType", "QR-IBAN/QR-Referenz nur in CHF; in EUR IBAN mit RF-Referenz oder Mitteilung");
    l.push_back(type);
    l.push_back(reference);
    const std::string message = swiss_field(jstr(&b, "message"), "message", pr);
    const std::string billInfo = swiss_field(jstr(&b, "billInformation"), "billInformation", pr);
    if (utf8_length(message) + utf8_length(billInfo) > 140)
        pr.add("message", "Mitteilung und Rechnungsinformationen zusammen höchstens 140 Zeichen");
    l.push_back(message);
    l.push_back("EPD");
    std::vector<std::string> alt;
    if (const json::Value* a = jarr(&b, "alternativeSchemes"))
        for (size_t i = 0; i < a->items.size(); ++i) {
            const json::Value& v = a->items[i];
            // Text oder {"name","instruction"} (der Name erscheint nur gedruckt)
            const std::string raw = v.is(json::Value::Type::Object) ? jstr(&v, "instruction") : jstr(&v, nullptr);
            const std::string path = "alternativeSchemes[" + std::to_string(i) + "]";
            alt.push_back(swiss_field(raw, path, pr));
            max_len(pr, path, alt.back(), 100);
        }
    if (alt.size() > 2) pr.add("alternativeSchemes", "höchstens zwei alternative Verfahren");
    pr.raise_if_any(err::SepaInvalid, "Swiss-QR-Daten ungültig");
    if (!billInfo.empty() || !alt.empty()) l.push_back(billInfo);
    for (const std::string& a : alt) l.push_back(a);
    std::string out;
    for (size_t i = 0; i < l.size(); ++i) out += (i ? "\n" : "") + l[i];
    return out;
}

void draw_swiss_cross(image::Bitmap& q) {
    // Maße des Schweizerkreuzes (Style Guide QR-Rechnung): 7 mm bei 46 mm Code; Einheiten von 19,8:
    // weißes Quadrat 19,8, schwarzes Quadrat 17 (Rand 1,4), Kreuzbalken 3,3 × 11.
    const double size = q.width * 7.0 / 46.0;
    const double u = size / 19.8;
    const double x0 = (q.width - size) / 2.0, y0 = (q.height - size) / 2.0;
    auto fill = [&](double x, double y, double w, double h, uint8_t v) {
        const int xa = static_cast<int>(std::lround(x0 + x * u)), ya = static_cast<int>(std::lround(y0 + y * u));
        const int xb = static_cast<int>(std::lround(x0 + (x + w) * u)), yb = static_cast<int>(std::lround(y0 + (y + h) * u));
        for (int yy = std::max(0, ya); yy < std::min(q.height, yb); ++yy)
            for (int xx = std::max(0, xa); xx < std::min(q.width, xb); ++xx) {
                uint8_t* p = q.px(xx, yy);
                p[0] = p[1] = p[2] = v;
                p[3] = 255;
            }
    };
    fill(0, 0, 19.8, 19.8, 255);
    fill(1.4, 1.4, 17.0, 17.0, 0);
    fill(8.25, 4.4, 3.3, 11.0, 255);
    fill(4.4, 8.25, 11.0, 3.3, 255);
}

// ---------------------------------------------------------------- SEPA-Dateien
namespace {

struct SepaCommon {
    std::string version;   // "pain.001.001.09" …
    bool modern = true;    // .09/.08: BICFI, ReqdExctnDt/Dt
    std::string charset;   // epc | dk
    std::string created;   // ISO
    std::string messageId;
    bool pretty = true;
};

std::string now_iso() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &tm);
    return buf;
}

std::string auto_message_id(const std::string& created) {
    static std::mutex m;
    static int counter = 0;
    std::lock_guard<std::mutex> lock(m);
    std::string digits;
    for (char c : created)
        if (is_digit(c)) digits += c;
    return "GFM" + digits.substr(0, 14) + "-" + std::to_string(++counter);
}

bool sepa_id_ok(const std::string& s) {
    if (s.empty() || s.size() > 35) return false;
    for (char c : s) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || std::string("/-?:().,'+ ").find(c) != std::string::npos;
        if (!ok) return false;
    }
    return s.front() != '/' && s.find("//") == std::string::npos;
}

SepaCommon common(const json::Value& data, const json::Value* opt, bool transfer, Problems& pr) {
    SepaCommon c;
    std::string v = utf::to_lower_ascii(jstr(opt, "version"));
    if (transfer) {
        if (v.empty() || v == "09" || v == "pain.001.001.09") c.version = "pain.001.001.09";
        else if (v == "03" || v == "pain.001.001.03") { c.version = "pain.001.001.03"; c.modern = false; }
        else pr.add("options.version", "pain.001.001.09 oder pain.001.001.03");
    } else {
        if (v.empty() || v == "08" || v == "pain.008.001.08") c.version = "pain.008.001.08";
        else if (v == "02" || v == "pain.008.001.02") { c.version = "pain.008.001.02"; c.modern = false; }
        else pr.add("options.version", "pain.008.001.08 oder pain.008.001.02");
    }
    c.charset = utf::to_lower_ascii(jstr(opt, "charset"));
    if (c.charset.empty()) c.charset = "epc";
    if (c.charset != "epc" && c.charset != "dk") pr.add("options.charset", "epc oder dk");
    c.pretty = jflag(opt, "pretty", true);
    c.created = jstr(opt, "creationDateTime");
    if (c.created.empty()) c.created = now_iso();
    c.messageId = jstr(&data, "messageId");
    if (c.messageId.empty()) c.messageId = auto_message_id(c.created);
    else if (!sepa_id_ok(c.messageId)) pr.add("messageId", "höchstens 35 Zeichen aus A–Z a–z 0–9 / - ? : ( ) . , ' +");
    return c;
}

struct Party {
    std::string name, iban, bic;
};

Party party(const json::Value* o, const std::string& path, Problems& pr, const SepaCommon& c) {
    Party p;
    p.name = sepa_text(jstr(o, "name"), c.charset);
    if (p.name.empty()) pr.add(path + ".name", "Name fehlt");
    p.name = utf8_prefix(p.name, 70);  // Bankformat: 70 Zeichen
    const IbanInfo i = check_iban(jstr(o, "iban"));
    if (!i.valid) pr.add(path + ".iban", "IBAN ungültig (" + (i.error.empty() ? "fehlt" : i.error) + ")");
    else if (!i.sepa) pr.add(path + ".iban", "IBAN liegt nicht im SEPA-Raum");
    p.iban = i.iban;
    p.bic = upper_nospace(jstr(o, "bic"));
    if (!p.bic.empty() && !check_bic(p.bic)) pr.add(path + ".bic", "BIC ungültig");
    return p;
}

void agent(XmlWriter& w, const char* el, const std::string& bic, const SepaCommon& c) {
    w.open(el).open("FinInstnId");
    if (!bic.empty()) w.leaf(c.modern ? "BICFI" : "BIC", bic);
    else w.open("Othr").leaf("Id", "NOTPROVIDED").close();
    w.close().close();
}

void remittance(XmlWriter& w, const json::Value* o, const std::string& path, Problems& pr, const SepaCommon& c) {
    const std::string text = sepa_text(jstr(o, "remittance"), c.charset);
    const std::string ref = upper_nospace(jstr(o, "reference"));
    if (!text.empty() && !ref.empty()) pr.add(path, "entweder remittance (unstrukturiert) oder reference (RF), nicht beides");
    if (utf8_length(text) > 140) pr.add(path + ".remittance", "länger als 140 Zeichen");
    if (!ref.empty()) {
        if (!check_rf_reference(ref)) pr.add(path + ".reference", "RF-Referenz ungültig (ISO 11649)");
        w.open("RmtInf").open("Strd").open("CdtrRefInf").open("Tp").open("CdOrPrtry").leaf("Cd", "SCOR").close();
        w.close().leaf("Ref", ref).close().close().close();
    } else if (!text.empty()) {
        w.open("RmtInf").leaf("Ustrd", text).close();
    }
}

std::string end_to_end(const json::Value* o, const std::string& path, Problems& pr) {
    std::string e = jstr(o, "endToEndId");
    if (e.empty()) return "NOTPROVIDED";
    if (!sepa_id_ok(e)) pr.add(path + ".endToEndId", "höchstens 35 Zeichen aus A–Z a–z 0–9 / - ? : ( ) . , ' +");
    return e;
}

std::string purpose_code(const json::Value* o, const std::string& key, const std::string& path, Problems& pr) {
    const std::string s = upper_nospace(jstr(o, key.c_str()));
    if (!s.empty() && (s.size() != 4 || !is_upper(s[0]) || !is_upper(s[1]) || !is_upper(s[2]) || !is_upper(s[3])))
        pr.add(path + "." + key, "vier Großbuchstaben (ISO 20022 Code)");
    return s;
}

std::string today() {
    std::string n = now_iso();
    return n.substr(0, 10);
}

}  // namespace

std::string sepa_credit_transfer(const json::Value& data, const json::Value* opt) {
    Problems pr;
    if (!data.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "Zahlungsdaten müssen ein JSON-Objekt sein");
    SepaCommon c = common(data, opt, true, pr);
    const Party debtor = party(jobj(&data, "debtor"), "debtor", pr, c);
    std::string initiator = sepa_text(jstr(&data, "initiatingParty"), c.charset);
    if (initiator.empty()) initiator = debtor.name;
    const json::Value* payments = jarr(&data, "payments");
    if (!payments || payments->items.empty()) pr.add("payments", "keine Zahlungen");
    std::string defDate = jdate(&data, "executionDate", pr, "executionDate");
    if (defDate.empty()) defDate = today();
    const bool batch = jflag(&data, "batchBooking", true);
    const bool instant = jflag(&data, "instant", false);
    const std::string category = purpose_code(&data, "categoryPurpose", "", pr);
    std::string currency = upper_nospace(jstr(&data, "currency"));
    if (currency.empty()) currency = "EUR";
    if (currency != "EUR") pr.add("currency", "SEPA-Überweisungen nur in EUR");

    // nach Ausführungsdatum gruppieren
    std::map<std::string, std::vector<size_t>> groups;
    std::vector<Decimal> amounts(payments ? payments->items.size() : 0);
    Decimal total;
    for (size_t i = 0; payments && i < payments->items.size(); ++i) {
        const json::Value& pmt = payments->items[i];
        const std::string path = "payments[" + std::to_string(i) + "]";
        payment_amount(&pmt, "amount", amounts[i], pr, path + ".amount", true);
        const std::string cur = upper_nospace(jstr(&pmt, "currency"));
        if (!cur.empty() && cur != "EUR") pr.add(path + ".currency", "nur EUR");
        std::string d = jdate(&pmt, "executionDate", pr, path + ".executionDate");
        if (d.empty()) d = defDate;
        groups[d].push_back(i);
        total += amounts[i];
    }
    // erst alles prüfen (Parteien der Zahlungen werden beim Schreiben geprüft und gesammelt)
    XmlWriter w(c.pretty);
    w.open("Document", {{"xmlns", "urn:iso:std:iso:20022:tech:xsd:" + c.version},
                        {"xmlns:xsi", "http://www.w3.org/2001/XMLSchema-instance"}});
    w.open("CstmrCdtTrfInitn").open("GrpHdr");
    w.leaf("MsgId", c.messageId).leaf("CreDtTm", c.created);
    w.leaf("NbOfTxs", std::to_string(payments ? payments->items.size() : 0)).leaf("CtrlSum", total.fixed(2));
    w.open("InitgPty").leaf("Nm", utf8_prefix(initiator, 70)).close().close();
    int block = 0;
    for (const auto& [date, idx] : groups) {
        Decimal sum;
        for (size_t i : idx) sum += amounts[i];
        w.open("PmtInf");
        w.leaf("PmtInfId", (c.messageId.substr(0, 30) + "-" + std::to_string(++block)));
        w.leaf("PmtMtd", "TRF").leaf("BtchBookg", batch ? "true" : "false");
        w.leaf("NbOfTxs", std::to_string(idx.size())).leaf("CtrlSum", sum.fixed(2));
        w.open("PmtTpInf").open("SvcLvl").leaf("Cd", "SEPA").close();
        if (instant) w.open("LclInstrm").leaf("Cd", "INST").close();
        if (!category.empty()) w.open("CtgyPurp").leaf("Cd", category).close();
        w.close();
        if (c.modern) w.open("ReqdExctnDt").leaf("Dt", date).close();
        else w.leaf("ReqdExctnDt", date);
        w.open("Dbtr").leaf("Nm", debtor.name).close();
        w.open("DbtrAcct").open("Id").leaf("IBAN", debtor.iban).close().close();
        agent(w, "DbtrAgt", debtor.bic, c);
        w.leaf("ChrgBr", "SLEV");
        for (size_t i : idx) {
            const json::Value& pmt = payments->items[i];
            const std::string path = "payments[" + std::to_string(i) + "]";
            const Party cred = party(jobj(&pmt, "creditor"), path + ".creditor", pr, c);
            w.open("CdtTrfTxInf");
            w.open("PmtId").leaf("EndToEndId", end_to_end(&pmt, path, pr)).close();
            w.open("Amt").leaf("InstdAmt", amounts[i].fixed(2), {{"Ccy", "EUR"}}).close();
            const std::string ultDebtor = sepa_text(jstr(&pmt, "ultimateDebtor"), c.charset);
            if (!ultDebtor.empty()) w.open("UltmtDbtr").leaf("Nm", utf8_prefix(ultDebtor, 70)).close();
            if (!cred.bic.empty()) agent(w, "CdtrAgt", cred.bic, c);
            w.open("Cdtr").leaf("Nm", cred.name).close();
            w.open("CdtrAcct").open("Id").leaf("IBAN", cred.iban).close().close();
            const std::string ultCred = sepa_text(jstr(&pmt, "ultimateCreditor"), c.charset);
            if (!ultCred.empty()) w.open("UltmtCdtr").leaf("Nm", utf8_prefix(ultCred, 70)).close();
            const std::string purpose = purpose_code(&pmt, "purpose", path, pr);
            if (!purpose.empty()) w.open("Purp").leaf("Cd", purpose).close();
            remittance(w, &pmt, path, pr, c);
            w.close();
        }
        w.close();
    }
    w.close().close();
    pr.raise_if_any(err::SepaInvalid, "Überweisungsdaten ungültig");
    return w.str();
}

std::string sepa_direct_debit(const json::Value& data, const json::Value* opt) {
    Problems pr;
    if (!data.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "Lastschriftdaten müssen ein JSON-Objekt sein");
    SepaCommon c = common(data, opt, false, pr);
    const json::Value* credObj = jobj(&data, "creditor");
    const Party creditor = party(credObj, "creditor", pr, c);
    const std::string creditorId = upper_nospace(jstr(credObj, "creditorId"));
    if (!check_creditor_id(creditorId)) pr.add("creditor.creditorId", "Gläubiger-Identifikationsnummer ungültig");
    std::string initiator = sepa_text(jstr(&data, "initiatingParty"), c.charset);
    if (initiator.empty()) initiator = creditor.name;
    const json::Value* debits = jarr(&data, "debits");
    if (!debits || debits->items.empty()) pr.add("debits", "keine Lastschriften");
    std::string defDate = jdate(&data, "collectionDate", pr, "collectionDate");
    if (defDate.empty()) pr.add("collectionDate", "Fälligkeitsdatum fehlt");
    std::string defInstr = upper_nospace(jstr(&data, "localInstrument"));
    if (defInstr.empty()) defInstr = "CORE";
    std::string defSeq = upper_nospace(jstr(&data, "sequenceType"));
    if (defSeq.empty()) defSeq = "RCUR";
    const bool batch = jflag(&data, "batchBooking", true);
    const std::string category = purpose_code(&data, "categoryPurpose", "", pr);

    struct Key { std::string date, instr, seq; bool operator<(const Key& o) const { return std::tie(date, instr, seq) < std::tie(o.date, o.instr, o.seq); } };
    std::map<Key, std::vector<size_t>> groups;
    std::vector<Decimal> amounts(debits ? debits->items.size() : 0);
    Decimal total;
    for (size_t i = 0; debits && i < debits->items.size(); ++i) {
        const json::Value& d = debits->items[i];
        const std::string path = "debits[" + std::to_string(i) + "]";
        payment_amount(&d, "amount", amounts[i], pr, path + ".amount", true);
        Key k;
        k.date = jdate(&d, "collectionDate", pr, path + ".collectionDate");
        if (k.date.empty()) k.date = defDate;
        k.instr = upper_nospace(jstr(&d, "localInstrument"));
        if (k.instr.empty()) k.instr = defInstr;
        if (k.instr != "CORE" && k.instr != "B2B") pr.add(path + ".localInstrument", "CORE oder B2B");
        k.seq = upper_nospace(jstr(&d, "sequenceType"));
        if (k.seq.empty()) k.seq = defSeq;
        if (k.seq != "FRST" && k.seq != "RCUR" && k.seq != "OOFF" && k.seq != "FNAL")
            pr.add(path + ".sequenceType", "FRST, RCUR, OOFF oder FNAL");
        groups[k].push_back(i);
        total += amounts[i];
    }
    XmlWriter w(c.pretty);
    w.open("Document", {{"xmlns", "urn:iso:std:iso:20022:tech:xsd:" + c.version},
                        {"xmlns:xsi", "http://www.w3.org/2001/XMLSchema-instance"}});
    w.open("CstmrDrctDbtInitn").open("GrpHdr");
    w.leaf("MsgId", c.messageId).leaf("CreDtTm", c.created);
    w.leaf("NbOfTxs", std::to_string(debits ? debits->items.size() : 0)).leaf("CtrlSum", total.fixed(2));
    w.open("InitgPty").leaf("Nm", utf8_prefix(initiator, 70)).close().close();
    int block = 0;
    for (const auto& [k, idx] : groups) {
        Decimal sum;
        for (size_t i : idx) sum += amounts[i];
        w.open("PmtInf");
        w.leaf("PmtInfId", c.messageId.substr(0, 30) + "-" + std::to_string(++block));
        w.leaf("PmtMtd", "DD").leaf("BtchBookg", batch ? "true" : "false");
        w.leaf("NbOfTxs", std::to_string(idx.size())).leaf("CtrlSum", sum.fixed(2));
        w.open("PmtTpInf").open("SvcLvl").leaf("Cd", "SEPA").close();
        w.open("LclInstrm").leaf("Cd", k.instr).close();
        w.leaf("SeqTp", k.seq);
        if (!category.empty()) w.open("CtgyPurp").leaf("Cd", category).close();
        w.close();
        w.leaf("ReqdColltnDt", k.date);
        w.open("Cdtr").leaf("Nm", creditor.name).close();
        w.open("CdtrAcct").open("Id").leaf("IBAN", creditor.iban).close().close();
        agent(w, "CdtrAgt", creditor.bic, c);
        w.leaf("ChrgBr", "SLEV");
        w.open("CdtrSchmeId").open("Id").open("PrvtId").open("Othr").leaf("Id", creditorId);
        w.open("SchmeNm").leaf("Prtry", "SEPA").close().close().close().close().close();
        for (size_t i : idx) {
            const json::Value& d = debits->items[i];
            const std::string path = "debits[" + std::to_string(i) + "]";
            const Party debtor = party(jobj(&d, "debtor"), path + ".debtor", pr, c);
            const std::string mandate = jstr(&d, "mandateId");
            if (!sepa_id_ok(mandate)) pr.add(path + ".mandateId", "Mandatsreferenz fehlt oder ungültig (höchstens 35 Zeichen)");
            const std::string signed_ = jdate(&d, "mandateDate", pr, path + ".mandateDate");
            if (signed_.empty()) pr.add(path + ".mandateDate", "Datum der Mandatsunterschrift fehlt");
            w.open("DrctDbtTxInf");
            w.open("PmtId").leaf("EndToEndId", end_to_end(&d, path, pr)).close();
            w.leaf("InstdAmt", amounts[i].fixed(2), {{"Ccy", "EUR"}});
            w.open("DrctDbtTx").open("MndtRltdInf").leaf("MndtId", mandate).leaf("DtOfSgntr", signed_);
            const json::Value* am = jobj(&d, "amendment");
            if (am) {
                w.leaf("AmdmntInd", "true").open("AmdmntInfDtls");
                const std::string oldMandate = jstr(am, "originalMandateId");
                if (!oldMandate.empty()) w.leaf("OrgnlMndtId", oldMandate);
                const std::string oldCid = upper_nospace(jstr(am, "originalCreditorId"));
                const std::string oldName = sepa_text(jstr(am, "originalCreditorName"), c.charset);
                if (!oldCid.empty() || !oldName.empty()) {
                    w.open("OrgnlCdtrSchmeId");
                    if (!oldName.empty()) w.leaf("Nm", utf8_prefix(oldName, 70));
                    if (!oldCid.empty()) {
                        w.open("Id").open("PrvtId").open("Othr").leaf("Id", oldCid);
                        w.open("SchmeNm").leaf("Prtry", "SEPA").close().close().close().close();
                    }
                    w.close();
                }
                const std::string oldIban = upper_nospace(jstr(am, "originalDebtorIban"));
                if (!oldIban.empty()) w.open("OrgnlDbtrAcct").open("Id").leaf("IBAN", oldIban).close().close();
                if (jflag(am, "debtorAgentChanged", false))
                    w.open("OrgnlDbtrAgt").open("FinInstnId").open("Othr").leaf("Id", "SMNDA").close().close().close();
                w.close();
            } else {
                w.leaf("AmdmntInd", "false");
            }
            w.close().close();
            agent(w, "DbtrAgt", debtor.bic, c);
            w.open("Dbtr").leaf("Nm", debtor.name).close();
            w.open("DbtrAcct").open("Id").leaf("IBAN", debtor.iban).close().close();
            const std::string ultDebtor = sepa_text(jstr(&d, "ultimateDebtor"), c.charset);
            if (!ultDebtor.empty()) w.open("UltmtDbtr").leaf("Nm", utf8_prefix(ultDebtor, 70)).close();
            const std::string purpose = purpose_code(&d, "purpose", path, pr);
            if (!purpose.empty()) w.open("Purp").leaf("Cd", purpose).close();
            remittance(w, &d, path, pr, c);
            w.close();
        }
        w.close();
    }
    w.close().close();
    pr.raise_if_any(err::SepaInvalid, "Lastschriftdaten ungültig");
    return w.str();
}

}  // namespace gfm::biz
