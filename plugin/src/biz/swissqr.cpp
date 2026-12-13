// gFM Core – Schweizer QR-Rechnung: Lesen, Prüfen, QR-Referenz, Rechnungsinformationen S1 (siehe swissqr.h)
#include "biz/swissqr.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "biz/decimal.h"
#include "biz/iban.h"
#include "biz/json_access.h"
#include "biz/payment.h"

namespace gfm::biz::swissqr {
namespace {

using Problems = std::vector<std::pair<std::string, std::string>>;

std::vector<std::string> split_lines(const std::string& payload) {
    std::vector<std::string> l;
    std::string cur;
    // LF, CR LF oder nur CR (so speichert FileMaker Zeilenumbrüche in Textfeldern)
    for (size_t i = 0; i < payload.size(); ++i) {
        const char c = payload[i];
        if (c == '\r' || c == '\n') {
            l.push_back(cur);
            cur.clear();
            if (c == '\r' && i + 1 < payload.size() && payload[i + 1] == '\n') ++i;
        } else {
            cur += c;
        }
    }
    l.push_back(cur);
    return l;
}

std::string address_json(const Address& a) {
    return json::object({{"name", json::quote(a.name)},
                         {"street", json::quote(a.street)},
                         {"buildingNumber", json::quote(a.buildingNumber)},
                         {"postcode", json::quote(a.postcode)},
                         {"city", json::quote(a.city)},
                         {"country", json::quote(a.country)}});
}

std::string problems_json(const Problems& p) {
    std::vector<std::string> v;
    for (const auto& x : p) v.push_back(json::object({{"path", json::quote(x.first)}, {"message", json::quote(x.second)}}));
    return json::array(v);
}

void collect(const Error& e, Problems& out) {
    if (!e.detail.empty()) {
        const json::Value d = json::parse(e.detail);
        if (const json::Value* a = jarr(&d, "problems")) {
            for (const json::Value& p : a->items) out.emplace_back(jstr(&p, "path"), jstr(&p, "message"));
            return;
        }
    }
    out.emplace_back("", e.what());
}

// Hinweis für den FileMaker-Entwickler zu einem Feld
std::string hint_for(const std::string& field, const std::string& message) {
    if (message.find("Zeichen nicht erlaubt") != std::string::npos)
        return "Erlaubt sind lateinische Buchstaben mit Akzenten (Basic Latin, Latin-1, Latin Extended-A), Ș ș Ț ț und €. "
               "Emojis, kyrillische oder asiatische Zeichen entfernen; typografische Anführungszeichen und Gedankenstriche "
               "ersetzt gFM Core selbst.";
    if (message.find("nur in CHF") != std::string::npos)
        return "Seit IG 2.4 (14.11.2026) gibt es QR-IBAN und QR-Referenz nur für Rechnungen in CHF. Für EUR die normale "
               "IBAN mit RF-Referenz (Payment.RFReference) oder ohne Referenz verwenden.";
    auto starts = [&](const char* p) { return field.rfind(p, 0) == 0; };
    if (field == "iban")
        return "IBAN des Empfängerkontos (CH oder LI). Zur QR-Referenz gehört die QR-IBAN aus dem E-Banking (Institut "
               "30000–31999), zur RF-Referenz oder Mitteilung die normale IBAN.";
    if (starts("creditor"))
        return "Zahlungsempfänger wie beim Konto geführt, strukturierte Adresse: name, street, buildingNumber, postcode "
               "(ohne Landeskennzeichen), city, country (CH, LI …).";
    if (starts("debtor"))
        return "Zahlungspflichtiger ist freiwillig; wenn angegeben, mit postcode, city und country. Ohne debtor druckt "
               "SwissQR.Bill ein Feld zum Ausfüllen.";
    if (field == "amount")
        return "Betrag 0.01 bis 999 999 999.99 mit höchstens zwei Nachkommastellen; leer lassen, wenn der Zahlende den "
               "Betrag selbst einträgt.";
    if (field == "currency") return "Währung CHF oder EUR.";
    if (field == "reference" || field == "referenceType")
        return "QR-Referenz (27 Ziffern, SwissQR.Reference) nur mit QR-IBAN; mit normaler IBAN eine RF-Referenz "
               "(Payment.RFReference) oder keine Referenz (Mitteilung in message).";
    if (field == "message" || field == "billInformation")
        return "Mitteilung und Rechnungsinformationen zusammen höchstens 140 Zeichen. Rechnungsinformationen mit "
               "SwissQR.BillInformation bilden.";
    if (starts("alternativeSchemes")) return "Höchstens zwei alternative Verfahren (z. B. eBill) mit je höchstens 100 Zeichen.";
    return "";
}

bool all_digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

// ---- S1 ----
std::string escape_s1(const std::string& v) {
    std::string o;
    for (char c : v) {
        if (c == '\\' || c == '/') o += '\\';
        o += c;
    }
    return o;
}

std::string yymmdd(const std::string& text, const std::string& key) {
    if (text.size() == 6 && all_digits(text)) return text;
    datetime::Parts p;
    if (!datetime::parse(text, p))
        throw Error(err::InvalidParameter, key + ": Datum nicht lesbar: " + text);
    char b[8];
    std::snprintf(b, sizeof b, "%02d%02d%02d", p.year % 100, p.month, p.day);
    return b;
}

std::string iso_from_yymmdd(const std::string& v) {
    if (v.size() != 6 || !all_digits(v)) return v;
    return "20" + v.substr(0, 2) + "-" + v.substr(2, 2) + "-" + v.substr(4, 2);
}

std::string dec_text(const json::Value* v, const std::string& key) {
    const std::string s = jstr(v, nullptr);
    Decimal d;
    if (!Decimal::parse(s, d)) throw Error(err::InvalidParameter, key + ": keine Zahl: " + s);
    return d.str();
}

// [{rate, amount}] → "rate:amount;…" ; Einzelwert ohne Betrag → "rate"
std::string pairs(const json::Value* v, const std::string& key, const char* a, const char* b, bool singleAllowed) {
    if (!v) return {};
    if (!v->is(json::Value::Type::Array)) {
        if (singleAllowed) return dec_text(v, key);
        throw Error(err::InvalidParameter, key + ": Liste erwartet");
    }
    std::string out;
    for (const json::Value& e : v->items) {
        const json::Value* x = e.get(a);
        const json::Value* y = e.get(b);
        if (!x) throw Error(err::InvalidParameter, key + ": " + a + " fehlt");
        std::string part = dec_text(x, key);
        if (y && !jstr(y, nullptr).empty()) part += ":" + dec_text(y, key);
        else if (!singleAllowed || v->items.size() > 1) throw Error(err::InvalidParameter, key + ": " + b + " fehlt");
        out += (out.empty() ? "" : ";") + part;
    }
    return out;
}

std::string pairs_json(const std::string& v, const char* a, const char* b) {
    std::vector<std::string> items;
    size_t start = 0;
    while (start <= v.size()) {
        size_t end = v.find(';', start);
        if (end == std::string::npos) end = v.size();
        const std::string part = v.substr(start, end - start);
        const size_t colon = part.find(':');
        Decimal x, y;
        const std::string xs = part.substr(0, colon), ys = colon == std::string::npos ? "" : part.substr(colon + 1);
        std::vector<std::pair<std::string, std::string>> m;
        m.emplace_back(a, Decimal::parse(xs, x) ? x.str() : json::quote(xs));
        if (!ys.empty()) m.emplace_back(b, Decimal::parse(ys, y) ? y.str() : json::quote(ys));
        if (!part.empty()) items.push_back(json::object(m));
        start = end + 1;
    }
    return json::array(items);
}

}  // namespace

// ------------------------------------------------------------------------------------------------- Lesen
Data parse(const std::string& payload, Problems* problems) {
    Problems local;
    Problems& pr = problems ? *problems : local;
    std::vector<std::string> l = split_lines(payload);
    while (l.size() > 31 && l.back().empty()) l.pop_back();  // abschließender Umbruch
    Data d;
    auto at = [&](size_t i) { return i < l.size() ? l[i] : std::string(); };
    d.qrType = at(0);
    d.version = at(1);
    d.coding = at(2);
    d.iban = at(3);
    if (d.qrType != "SPC") pr.emplace_back("qrType", "kein Swiss QR Code (erste Zeile muss SPC sein)");
    if (d.version.size() != 4 || d.version.compare(0, 2, "02") != 0)
        pr.emplace_back("version", "Version " + d.version + " nicht unterstützt (erwartet 0200)");
    if (d.coding != "1") pr.emplace_back("coding", "Codierung muss 1 (UTF-8) sein");
    if (l.size() < 31) pr.emplace_back("", "zu wenige Zeilen (" + std::to_string(l.size()) + " statt mindestens 31)");
    if (l.size() > 34) pr.emplace_back("", "zu viele Zeilen (" + std::to_string(l.size()) + ", höchstens 34)");
    auto address = [&](size_t i, const std::string& path, Address& a) {
        const std::string type = at(i);
        a.name = at(i + 1);
        if (type == "K") {  // kombinierte Adresse (bis IG 2.2): Zeile 1 Straße, Zeile 2 PLZ und Ort
            pr.emplace_back(path, "kombinierte Adresse (Typ K) ist seit IG 2.3 nicht mehr zulässig");
            a.street = at(i + 2);
            a.city = at(i + 3);
        } else {
            if (!type.empty() && type != "S") pr.emplace_back(path, "Adresstyp " + type + " unbekannt");
            a.street = at(i + 2);
            a.buildingNumber = at(i + 3);
            a.postcode = at(i + 4);
            a.city = at(i + 5);
        }
        a.country = at(i + 6);
    };
    address(4, "creditor", d.creditor);
    address(11, "ultimateCreditor", d.ultimateCreditor);
    if (!d.ultimateCreditor.empty()) pr.emplace_back("ultimateCreditor", "endgültiger Zahlungsempfänger darf nicht gefüllt sein");
    d.amount = at(18);
    d.currency = at(19);
    address(20, "debtor", d.debtor);
    d.referenceType = at(27);
    d.reference = at(28);
    d.message = at(29);
    d.trailer = at(30);
    if (l.size() >= 31 && d.trailer != "EPD") pr.emplace_back("trailer", "Abschluss EPD fehlt");
    d.billInformation = at(31);
    for (size_t i = 32; i < l.size() && i < 34; ++i)
        if (!l[i].empty()) d.alternativeSchemes.push_back(l[i]);
    return d;
}

std::string read_json(const std::string& payload) {
    Problems pr;
    const Data d = parse(payload, &pr);
    std::vector<std::pair<std::string, std::string>> m = {
        {"iban", json::quote(d.iban)},
        {"creditor", address_json(d.creditor)},
        {"amount", d.amount.empty() ? json::quote("") : json::quote(d.amount)},
        {"currency", json::quote(d.currency)}};
    if (!d.debtor.empty()) m.emplace_back("debtor", address_json(d.debtor));
    m.emplace_back("referenceType", json::quote(d.referenceType));
    m.emplace_back("reference", json::quote(d.reference));
    m.emplace_back("message", json::quote(d.message));
    m.emplace_back("billInformation", json::quote(d.billInformation));
    std::vector<std::string> alt;
    for (const std::string& a : d.alternativeSchemes) alt.push_back(json::quote(a));
    m.emplace_back("alternativeSchemes", json::array(alt));
    // Inhalt mit denselben Regeln wie beim Erzeugen prüfen (Prüfziffern, Längen, Zeichen, QR-IBAN/Referenz)
    if (pr.empty()) {
        try {
            const std::string again = swissqr_payload(json::parse(json::object(m)));
            (void)again;
        } catch (const Error& e) {
            collect(e, pr);
        }
    }
    if (!d.billInformation.empty() && d.billInformation.rfind("//S1/", 0) == 0) {
        try {
            m.emplace_back("billInformationDetails", bill_information_json(d.billInformation));
        } catch (const Error& e) {
            pr.emplace_back("billInformation", e.what());
        }
    }
    m.emplace_back("formatted", json::object({{"iban", json::quote(format_iban(d.iban))},
                                              {"reference", json::quote(format_reference(d.referenceType, d.reference))},
                                              {"amount", json::quote(format_amount(d.amount))}}));
    m.emplace_back("version", json::quote(d.version));
    m.insert(m.begin(), {"problems", problems_json(pr)});
    m.insert(m.begin(), {"valid", json::boolean(pr.empty())});
    return json::object(m);
}

// ------------------------------------------------------------------------------------------------- Prüfen
std::string check_json(const json::Value& bill) {
    Problems pr;
    std::string payload;
    try {
        payload = swissqr_payload(bill);
    } catch (const Error& e) {
        if (e.code != err::SepaInvalid.code && e.code != err::InvalidParameter.code) throw;
        collect(e, pr);
    }
    std::vector<std::string> errors, warnings;
    for (const auto& p : pr)
        errors.push_back(json::object({{"field", json::quote(p.first)},
                                       {"message", json::quote(p.second)},
                                       {"hint", json::quote(hint_for(p.first, p.second))}}));
    // Hinweise, die den Code nicht ungültig machen
    for (const char* who : {"creditor", "debtor"}) {
        const json::Value* a = jobj(&bill, who);
        const std::string street = jstr(a, "street");
        if (a && jstr(a, "buildingNumber").empty() && !street.empty() &&
            std::isdigit(static_cast<unsigned char>(street.back())))
            warnings.push_back(json::object(
                {{"field", json::quote(std::string(who) + ".street")},
                 {"message", json::quote("Hausnummer steht in der Straße")},
                 {"hint", json::quote("Die Banken erwarten die Hausnummer getrennt in buildingNumber (strukturierte Adresse). "
                                      "EInvoice.SwissQR trennt sie selbst ab.")}}));
    }
    return json::object({{"valid", json::boolean(pr.empty())},
                         {"errors", json::array(errors)},
                         {"warnings", json::array(warnings)},
                         {"payload", json::quote(payload)}});
}

// ------------------------------------------------------------------------------------------------- Referenz
std::string qr_reference(const std::string& baseIn) {
    std::string b;
    for (char c : baseIn) {
        if (c == ' ') continue;
        if (c < '0' || c > '9')
            throw Error(err::InvalidParameter, "QR-Referenz: nur Ziffern erlaubt (z. B. Kunden- und Rechnungsnummer)");
        b += c;
    }
    if (b.empty()) throw Error(err::MissingParameter, "Parameter fehlt: basis");
    if (b.size() > 26) throw Error(err::InvalidParameter, "QR-Referenz: höchstens 26 Ziffern (die 27. ist die Prüfziffer)");
    b = std::string(26 - b.size(), '0') + b;
    static const int table[10] = {0, 9, 4, 6, 8, 2, 7, 1, 3, 5};
    int carry = 0;
    for (char c : b) carry = table[(carry + (c - '0')) % 10];
    return b + static_cast<char>('0' + (10 - carry) % 10);
}

std::string format_iban(const std::string& iban) {
    std::string o;
    for (size_t i = 0; i < iban.size(); ++i) {
        if (i && i % 4 == 0) o += ' ';
        o += iban[i];
    }
    return o;
}

std::string format_reference(const std::string& type, const std::string& r) {
    std::string o;
    if (type == "QRR") {
        // 2 Ziffern, dann Fünfergruppen (von rechts gezählt)
        const size_t first = r.size() % 5;
        for (size_t i = 0; i < r.size(); ++i) {
            if (i && (i == first || (i > first && (i - first) % 5 == 0))) o += ' ';
            o += r[i];
        }
        return o;
    }
    if (type == "SCOR") return format_iban(r);
    return r;
}

std::string format_amount(const std::string& amount) {
    if (amount.empty()) return {};
    const size_t dot = amount.find('.');
    const std::string intPart = amount.substr(0, dot), rest = dot == std::string::npos ? ".00" : amount.substr(dot);
    std::string o;
    for (size_t i = 0; i < intPart.size(); ++i) {
        if (i && (intPart.size() - i) % 3 == 0) o += ' ';
        o += intPart[i];
    }
    return o + rest;
}

// ------------------------------------------------------------------------------------------------- S1
std::string bill_information(const json::Value& info) {
    if (!info.is(json::Value::Type::Object)) throw Error(err::InvalidParameter, "Rechnungsinformationen: JSON-Objekt erwartet");
    static const char* known[] = {"invoiceNumber", "invoiceDate", "customerReference", "vatNumber", "vatDate",
                                  "vatPeriod", "vatRates", "importTax", "conditions", "other"};
    for (const auto& kv : info.members) {
        if (!kv.first.empty() && kv.first[0] == '_') continue;
        bool ok = false;
        for (const char* k : known) ok = ok || kv.first == k;
        if (!ok) throw Error(err::InvalidParameter, "Rechnungsinformationen: unbekannter Schlüssel " + kv.first);
    }
    std::vector<std::pair<int, std::string>> tags;
    auto text = [&](int tag, const char* key) {
        const std::string v = swissqr_text(jstr(&info, key), nullptr);
        if (!v.empty()) tags.emplace_back(tag, escape_s1(v));
    };
    text(10, "invoiceNumber");
    if (!jstr(&info, "invoiceDate").empty()) tags.emplace_back(11, yymmdd(jstr(&info, "invoiceDate"), "invoiceDate"));
    text(20, "customerReference");
    const std::string vat = jstr(&info, "vatNumber");
    if (!vat.empty()) {
        std::string digits;
        for (char c : vat)
            if (c >= '0' && c <= '9') digits += c;
        if (digits.size() != 9)
            throw Error(err::InvalidParameter, "vatNumber: UID mit 9 Ziffern erwartet (CHE-123.456.789)");
        tags.emplace_back(30, digits);
    }
    if (const json::Value* p = jobj(&info, "vatPeriod")) {
        tags.emplace_back(31, yymmdd(jstr(p, "start"), "vatPeriod.start") + yymmdd(jstr(p, "end"), "vatPeriod.end"));
    } else if (!jstr(&info, "vatDate").empty()) {
        tags.emplace_back(31, yymmdd(jstr(&info, "vatDate"), "vatDate"));
    }
    if (const json::Value* v = info.get("vatRates")) {
        const std::string s = pairs(v, "vatRates", "rate", "amount", true);
        if (!s.empty()) tags.emplace_back(32, s);
    }
    if (const json::Value* v = info.get("importTax")) {
        const std::string s = pairs(v, "importTax", "rate", "amount", false);
        if (!s.empty()) tags.emplace_back(33, s);
    }
    if (const json::Value* v = info.get("conditions")) {
        const std::string s = pairs(v, "conditions", "discount", "days", false);
        if (!s.empty()) tags.emplace_back(40, s);
    }
    if (const json::Value* o = jobj(&info, "other"))
        for (const auto& kv : o->members) {
            if (kv.first.size() != 2 || !all_digits(kv.first))
                throw Error(err::InvalidParameter, "other: Schlüssel sind zweistellige Tags (\"50\")");
            tags.emplace_back(std::stoi(kv.first), escape_s1(swissqr_text(jstr(&kv.second, nullptr), nullptr)));
        }
    std::sort(tags.begin(), tags.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string out = "//S1";
    for (size_t i = 0; i < tags.size(); ++i) {
        if (i && tags[i].first == tags[i - 1].first) throw Error(err::InvalidParameter, "Tag doppelt: " + std::to_string(tags[i].first));
        out += "/" + std::to_string(tags[i].first) + "/" + tags[i].second;
    }
    return out == "//S1" ? std::string() : out;
}

std::string bill_information_json(const std::string& textIn) {
    std::string t = textIn;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.rfind("//S1/", 0) != 0) throw Error(err::InvalidParameter, "keine Rechnungsinformationen nach S1 (Beginn //S1/)");
    std::vector<std::pair<std::string, std::string>> m, other;
    size_t i = 4;  // auf dem "/" vor dem ersten Tag
    std::string last;
    while (i < t.size()) {
        if (t[i] != '/') throw Error(err::InvalidParameter, "S1: \"/\" vor dem Tag erwartet (Stelle " + std::to_string(i + 1) + ")");
        size_t j = t.find('/', i + 1);
        if (j == std::string::npos) throw Error(err::InvalidParameter, "S1: Tag ohne Wert");
        const std::string tag = t.substr(i + 1, j - i - 1);
        if (tag.size() != 2 || !all_digits(tag)) throw Error(err::InvalidParameter, "S1: Tag muss zweistellig sein: " + tag);
        if (!last.empty() && tag <= last) throw Error(err::InvalidParameter, "S1: Tags aufsteigend und einmalig (" + tag + ")");
        last = tag;
        // Wert endet vor dem nächsten "/nn/"; "\/" und "\\" sind maskiert
        std::string v;
        size_t e = j + 1;
        for (; e < t.size(); ++e) {
            if (t[e] == '\\' && e + 1 < t.size()) {
                v += t[++e];
                continue;
            }
            if (t[e] == '/' && e + 3 < t.size() && std::isdigit(static_cast<unsigned char>(t[e + 1])) &&
                std::isdigit(static_cast<unsigned char>(t[e + 2])) && t[e + 3] == '/')
                break;
            v += t[e];
        }
        i = e;
        if (tag == "10") m.emplace_back("invoiceNumber", json::quote(v));
        else if (tag == "11") m.emplace_back("invoiceDate", json::quote(iso_from_yymmdd(v)));
        else if (tag == "20") m.emplace_back("customerReference", json::quote(v));
        else if (tag == "30") {
            std::string f = v;
            if (v.size() == 9 && all_digits(v)) f = "CHE-" + v.substr(0, 3) + "." + v.substr(3, 3) + "." + v.substr(6, 3);
            m.emplace_back("vatNumber", json::quote(f));
        } else if (tag == "31") {
            if (v.size() == 12)
                m.emplace_back("vatPeriod", json::object({{"start", json::quote(iso_from_yymmdd(v.substr(0, 6)))},
                                                          {"end", json::quote(iso_from_yymmdd(v.substr(6)))}}));
            else
                m.emplace_back("vatDate", json::quote(iso_from_yymmdd(v)));
        } else if (tag == "32") m.emplace_back("vatRates", pairs_json(v, "rate", "amount"));
        else if (tag == "33") m.emplace_back("importTax", pairs_json(v, "rate", "amount"));
        else if (tag == "40") m.emplace_back("conditions", pairs_json(v, "discount", "days"));
        else other.emplace_back(tag, json::quote(v));
    }
    if (!other.empty()) m.emplace_back("other", json::object(other));
    return json::object(m);
}

}  // namespace gfm::biz::swissqr
