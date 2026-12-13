// gFM Core – E-Rechnung → Schweizer QR-Rechnung (EInvoice.SwissQR): dasselbe JSON-Modell, aus dem die E-Rechnung
// entsteht, liefert die Daten für Zahlteil und Empfangsschein (SwissQR.Bill, Barcode.SwissQR).
#include <cstdio>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "biz/iban.h"
#include "biz/payment.h"
#include "biz/swissqr.h"

namespace gfm::biz::einv {
namespace {

using namespace m;

size_t utf8_len(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// "Bahnhofstrasse 12a" → {"Bahnhofstrasse", "12a"}; "12, rue de la Gare" → {"rue de la Gare", "12"}
std::pair<std::string, std::string> split_street(const std::string& in) {
    std::string s = in;
    while (!s.empty() && s.back() == ' ') s.pop_back();
    const size_t sp = s.find_last_of(' ');
    if (sp != std::string::npos && sp + 1 < s.size() && is_digit(s[sp + 1]) && s.size() - sp - 1 <= 16) {
        std::string street = s.substr(0, sp);
        while (!street.empty() && (street.back() == ',' || street.back() == ' ')) street.pop_back();
        if (!street.empty()) return {street, s.substr(sp + 1)};
    }
    size_t n = 0;
    while (n < s.size() && (is_digit(s[n]) || (n > 0 && std::isalpha(static_cast<unsigned char>(s[n])) && n < 6))) ++n;
    if (n > 0 && n < s.size() && (s[n] == ',' || s[n] == ' ')) {
        size_t r = n;
        while (r < s.size() && (s[r] == ',' || s[r] == ' ')) ++r;
        if (r < s.size()) return {s.substr(r), s.substr(0, n)};
    }
    return {s, ""};
}

V address(const V* party, const std::string& nameOverride, std::vector<std::string>& notes, const char* who) {
    V a = obj();
    set_str(a, "name", nameOverride.empty() ? s(party, "name") : nameOverride);
    const V* ad = jobj(party, "address");
    std::string street = s(ad, "street");
    if (street.empty()) street = s(ad, "line1");
    std::string number = s(ad, "buildingNumber");
    if (number.empty() && !street.empty()) {
        const auto [st, no] = split_street(street);
        if (!no.empty()) {
            notes.push_back(std::string(who) + ": Hausnummer \"" + no + "\" aus der Strasse getrennt");
            street = st;
            number = no;
        }
    }
    set_str(a, "street", street);
    set_str(a, "buildingNumber", number);
    set_str(a, "postcode", s(ad, "postcode"));
    set_str(a, "city", s(ad, "city"));
    set_str(a, "country", s(ad, "country"));
    return a;
}

// Tage zwischen zwei ISO-Daten (b − a); false, wenn nicht lesbar
bool days_between(const std::string& a, const std::string& b, long& out) {
    datetime::Parts pa, pb;
    if (!datetime::parse(a, pa) || !datetime::parse(b, pb)) return false;
    auto days = [](int y, int mo, int d) {  // Tage seit 1970-01-01 (proleptisch gregorianisch)
        y -= mo <= 2;
        const long era = (y >= 0 ? y : y - 399) / 400;
        const long yoe = y - era * 400;
        const long doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + doe - 719468;
    };
    out = days(pb.year, pb.month, pb.day) - days(pa.year, pa.month, pa.day);
    return true;
}

const char* invoice_word(const std::string& lang) {
    if (lang == "fr") return "Facture";
    if (lang == "it") return "Fattura";
    if (lang == "rm") return "Quint";
    if (lang == "en") return "Invoice";
    return "Rechnung";
}

}  // namespace

json::Value swissqr_bill(const json::Value& invoice, const json::Value* opt) {
    V inv = invoice;
    std::vector<Finding> ignored;
    if (jflag(opt, "normalize", true)) detail::normalize_into(inv, "", ignored);
    (void)detail::complete_into(inv);
    std::vector<std::string> notes;
    const std::string type = s(&inv, "typeCode");
    if (type == "381" || type == "261" || type == "396")
        throw Error(err::InvalidParameter, "Gutschrift (Art " + type + "): dafür gibt es keine QR-Rechnung");
    const std::string currency = s(&inv, "currency").empty() ? "CHF" : s(&inv, "currency");
    if (currency != "CHF" && currency != "EUR")
        throw Error(err::InvalidParameter, "QR-Rechnung nur in CHF oder EUR (Rechnung in " + currency + ")");

    // Konto: Option iban, sonst das erste Konto aus CH/LI
    std::string iban = jstr(opt, "iban"), holder;
    const V* pay = jobj(&inv, "payment");
    for (const V& acc : items_or_empty(pay, "accounts")) {
        const IbanInfo i = check_iban(s(&acc, "iban"));
        if (iban.empty() && i.valid && (i.country == "CH" || i.country == "LI")) {
            iban = i.iban;
            holder = s(&acc, "name");
        }
    }
    if (iban.empty())
        throw Error(err::InvalidParameter,
                    "Kein Konto aus CH oder LI in payment.accounts – IBAN des Empfängerkontos als Option iban angeben");
    const IbanInfo ib = check_iban(iban);
    const bool qrIban = ib.valid && ib.bankCode >= "30000" && ib.bankCode <= "31999";

    V bill = obj();
    set_str(bill, "iban", ib.valid ? ib.iban : iban);
    // Empfänger = Kontoinhaber (IG: Name wie beim Konto geführt)
    set(bill, "creditor", address(jobj(&inv, "seller"), holder, notes, "creditor"));
    Decimal payable;
    if (d(&inv, "totals.payable", payable)) {
        if (payable.sign() <= 0) throw Error(err::InvalidParameter, "Zahlbetrag ist 0 oder negativ – keine QR-Rechnung nötig");
        if (jflag(opt, "amount", true)) set_str(bill, "amount", payable.fixed(2));
    }
    set_str(bill, "currency", currency);
    if (jflag(opt, "debtor", true) && jobj(&inv, "buyer")) set(bill, "debtor", address(jobj(&inv, "buyer"), "", notes, "debtor"));

    // Referenz: Option reference, Verwendungszweck (BT-83) als QR-/RF-Referenz, bei QR-IBAN aus der Rechnungsnummer
    const std::string number = s(&inv, "number");
    const std::string remittance = s(pay, "remittanceInformation");
    std::string reference = jstr(opt, "reference");
    std::string compact;
    for (char c : remittance)
        if (c != ' ') compact += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    bool remittanceIsReference = false;
    if (reference.empty() && (check_qr_reference(compact) || check_rf_reference(compact))) {
        reference = compact;
        remittanceIsReference = true;
    }
    if (reference.empty() && qrIban) {
        std::string digits = jstr(opt, "referenceBase");
        if (digits.empty())
            for (char c : number)
                if (is_digit(c)) digits += c;
        if (digits.empty())
            throw Error(err::InvalidParameter, "QR-IBAN verlangt eine QR-Referenz: Rechnungsnummer ohne Ziffern – Option referenceBase angeben");
        if (digits.size() > 26) digits = digits.substr(digits.size() - 26);
        reference = swissqr::qr_reference(digits);
        notes.push_back("QR-Referenz " + reference + " aus " + (jstr(opt, "referenceBase").empty() ? "der Rechnungsnummer" : "referenceBase") + " gebildet");
    }
    if (reference.empty() && jflag(opt, "rf", false) && !number.empty()) {
        reference = rf_reference(number);
        notes.push_back("RF-Referenz " + reference + " aus der Rechnungsnummer gebildet");
    }
    if (!reference.empty()) set_str(bill, "reference", reference);

    // Mitteilung
    const std::string language = jstr(opt, "language").empty() ? "de" : utf::to_lower_ascii(jstr(opt, "language"));
    std::string message;
    if (opt && opt->get("message")) message = jstr(opt, "message");
    else if (!remittance.empty() && !remittanceIsReference) message = remittance;
    else if (reference.empty() && !number.empty()) message = std::string(invoice_word(language)) + " " + number;
    message = swissqr_text(message, nullptr);
    set_str(bill, "message", message);

    // Rechnungsinformationen (S1): was nicht in die 140 Zeichen passt, entfällt von hinten
    if (jflag(opt, "billInformation", true)) {
        std::vector<std::pair<std::string, V>> parts;
        if (!number.empty()) parts.emplace_back("invoiceNumber", str(number));
        if (!s(&inv, "issueDate").empty()) parts.emplace_back("invoiceDate", str(s(&inv, "issueDate")));
        const std::string vat = s(&inv, "seller.vatId");
        std::string vatDigits;
        for (char c : vat)
            if (is_digit(c)) vatDigits += c;
        if (vat.rfind("CHE", 0) == 0 && vatDigits.size() == 9) parts.emplace_back("vatNumber", str(vat));
        V rates = arr();
        Decimal firstRate;
        bool oneRate = true, any = false;
        for (const V& t : items_or_empty(&inv, "taxes")) {
            Decimal rate, base;
            if (!d(&t, "rate", rate) || !d(&t, "base", base)) continue;
            if (any && rate != firstRate) oneRate = false;
            if (!any) firstRate = rate;
            any = true;
            V r = obj();
            set_dec(r, "rate", rate);
            set_dec(r, "amount", base);
            push(rates, r);
        }
        if (any && !(oneRate && firstRate.is_zero())) {
            if (oneRate) {
                V one = arr();
                V r = obj();
                set_dec(r, "rate", firstRate);
                push(one, r);
                parts.emplace_back("vatRates", one);
            } else {
                parts.emplace_back("vatRates", rates);
            }
        }
        const std::string customerRef = !s(&inv, "orderReference").empty() ? s(&inv, "orderReference") : s(&inv, "buyerReference");
        if (!customerRef.empty()) parts.emplace_back("customerReference", str(customerRef));
        if (!s(&inv, "period.start").empty() && !s(&inv, "period.end").empty()) {
            V p = obj();
            set_str(p, "start", s(&inv, "period.start"));
            set_str(p, "end", s(&inv, "period.end"));
            parts.emplace_back("vatPeriod", p);
        } else if (!s(&inv, "delivery.date").empty()) {
            parts.emplace_back("vatDate", str(s(&inv, "delivery.date")));
        }
        V cond = arr();
        for (const V& t : items_or_empty(pay, "discountTerms")) {
            Decimal days, pct;
            if (!d(&t, "days", days) || !d(&t, "percent", pct)) continue;
            V c = obj();
            set_dec(c, "discount", pct);
            set_dec(c, "days", days);
            push(cond, c);
        }
        long due = 0;
        if (days_between(s(&inv, "issueDate"), s(&inv, "dueDate"), due) && due >= 0) {
            V c = obj();
            set_dec(c, "discount", Decimal::raw(0, 0));
            set_dec(c, "days", Decimal::raw(due, 0));
            push(cond, c);
        }
        if (!cond.items.empty()) parts.emplace_back("conditions", cond);
        // Reihenfolge oben = Wichtigkeit; gekürzt wird von hinten
        const size_t budget = 140 - std::min<size_t>(140, utf8_len(message));
        std::string info;
        for (size_t n = parts.size(); n > 0; --n) {
            V o = obj();
            for (size_t i = 0; i < n; ++i) set(o, parts[i].first, parts[i].second);
            info = swissqr::bill_information(o);
            if (utf8_len(info) <= budget) {
                if (n < parts.size()) {
                    std::string dropped;
                    for (size_t i = n; i < parts.size(); ++i) dropped += (dropped.empty() ? "" : ", ") + parts[i].first;
                    notes.push_back("Rechnungsinformationen gekürzt (140 Zeichen): ohne " + dropped);
                }
                break;
            }
            info.clear();
        }
        if (!info.empty()) set_str(bill, "billInformation", info);
    }
    if (const V* alt = jarr(opt, "alternativeSchemes")) set(bill, "alternativeSchemes", *alt);
    if (!notes.empty()) {
        V n = arr();
        for (const std::string& x : notes) push(n, str(x));
        set(bill, "_notes", n);
    }
    return bill;
}

}  // namespace gfm::biz::einv
