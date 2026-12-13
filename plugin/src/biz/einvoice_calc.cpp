// gFM Core – E-Rechnung: Rechnen nach EN 16931 und Prüfen mit Regelnummern (siehe einvoice.h)
#include <algorithm>
#include <cctype>
#include <map>
#include <set>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "biz/iban.h"

namespace gfm::biz::einv {

namespace {

using namespace m;

const Decimal kCent = Decimal::raw(1, 2);

void add(std::vector<Finding>& f, const std::string& rule, const std::string& sev, const std::string& path,
         const std::string& msg) {
    f.push_back({rule, sev, path, msg});
}

bool dec(const V* o, const char* key, Decimal& out) {
    const std::string t = jstr(o, key);
    return !t.empty() && Decimal::parse(t, out);
}

// Nachlass/Zuschlag: Betrag aus Prozent × Basis, wenn nicht angegeben
Decimal allowance_amount(V& a, const Decimal& defaultBase, bool useDefaultBase, std::vector<Finding>& f,
                         const std::string& path) {
    Decimal amount, base, pct;
    const bool hasAmount = dec(&a, "amount", amount), hasBase = dec(&a, "baseAmount", base), hasPct = dec(&a, "percent", pct);
    if (hasPct && !hasBase && useDefaultBase) {
        base = defaultBase;
        set_dec(a, "baseAmount", base.round(2));
    }
    if (hasPct && (hasBase || useDefaultBase)) {
        const Decimal calc = (base * pct).round(6);
        const Decimal c2 = Decimal::divide(calc, Decimal(100), 2);
        if (!hasAmount) {
            set_dec(a, "amount", c2);
            return c2;
        }
        if ((c2 - amount).abs() > kCent)
            add(f, "GFM-ALLOWANCE", "warning", path + ".amount", "Betrag " + amount.str(2) + " passt nicht zu Prozent × Basis = " + c2.str(2));
    }
    if (!hasAmount) {
        add(f, "BR-41", "error", path + ".amount", "Betrag des Nachlasses/Zuschlags fehlt");
        return Decimal();
    }
    return amount;
}

struct TaxKey {
    std::string cat;
    std::string rate;  // Text ohne Nullen am Ende
    bool operator<(const TaxKey& o) const { return std::tie(cat, rate) < std::tie(o.cat, o.rate); }
};

std::string norm_rate(const Decimal& r) { return r.trimmed().str(); }

bool category_without_tax(const std::string& c) {
    return c == "Z" || c == "E" || c == "AE" || c == "K" || c == "G" || c == "O";
}

}  // namespace

namespace detail {

using namespace m;

std::vector<Finding> complete_into(V& inv) {
    std::vector<Finding> f;
    if (!inv.is(T::Object)) throw Error(err::InvalidParameter, "Rechnung muss ein JSON-Objekt sein");
    if (jstr(&inv, "typeCode").empty()) set_str(inv, "typeCode", "380");
    if (jstr(&inv, "currency").empty()) set_str(inv, "currency", "EUR");
    std::map<TaxKey, Decimal> bases;
    std::map<TaxKey, std::string> catOf;
    Decimal lineSum;
    V* lines = member(inv, "lines");
    if (lines && lines->is(T::Array)) {
        for (size_t i = 0; i < lines->items.size(); ++i) {
            V& l = lines->items[i];
            const std::string path = "lines[" + std::to_string(i) + "]";
            if (!l.is(T::Object)) { add(f, "GFM-JSON", "error", path, "Position muss ein Objekt sein"); continue; }
            if (jstr(&l, "id").empty()) set_str(l, "id", std::to_string(i + 1));
            Decimal q, p, g, disc, bq;
            const bool hasQ = dec(&l, "quantity", q);
            bool hasP = dec(&l, "price", p);
            const bool hasG = dec(&l, "grossPrice", g), hasD = dec(&l, "priceDiscount", disc);
            if (!hasP && hasG) {
                p = hasD ? g - disc : g;
                hasP = true;
                set_dec(l, "price", p);
            }
            if (!dec(&l, "priceBaseQuantity", bq) || bq.is_zero()) bq = Decimal(1);
            if (!hasQ) add(f, "BR-22", "error", path + ".quantity", "Menge fehlt");
            if (!hasP) add(f, "BR-26", "error", path + ".price", "Nettopreis fehlt");
            if (hasP && p.sign() < 0) add(f, "BR-27", "error", path + ".price", "Nettopreis darf nicht negativ sein");
            if (hasG && g.sign() < 0) add(f, "BR-28", "error", path + ".grossPrice", "Bruttopreis darf nicht negativ sein");
            if (hasG && hasD && hasP && (g - disc - p).abs() > Decimal::raw(1, 6))
                add(f, "GFM-PRICE", "warning", path + ".price", "Nettopreis ist nicht Bruttopreis minus Preisnachlass");
            const Decimal raw = hasQ && hasP ? Decimal::divide(q * p, bq, 6) : Decimal();
            Decimal net = raw.round(2);
            for (const char* kind : {"allowances", "charges"}) {
                V* list = member(l, kind);
                if (!list || !list->is(T::Array)) continue;
                for (size_t k = 0; k < list->items.size(); ++k) {
                    const std::string ap = path + "." + kind + "[" + std::to_string(k) + "]";
                    const Decimal a = allowance_amount(list->items[k], raw.round(2), true, f, ap);
                    net = std::string(kind) == "allowances" ? net - a : net + a;
                }
            }
            Decimal given;
            if (dec(&l, "net", given)) {
                if (hasQ && hasP && (given - net).abs() > kCent)
                    add(f, "GFM-LINE", "warning", path + ".net",
                        "Positionsbetrag " + given.str(2) + " ≠ Menge × Preis − Nachlässe + Zuschläge = " + net.str(2));
                net = given;
            } else if (hasQ && hasP) {
                set_dec(l, "net", net);
            }
            if (jstr(&l, "unit").empty()) {
                set_str(l, "unit", "H87");  // Stück
                add(f, "GFM-UNIT", "warning", path + ".unit", "Einheit fehlt – H87 (Stück) gesetzt");
            }
            lineSum += net;
            std::string cat = jstr(&l, "taxCategory");
            Decimal rate;
            const bool hasRate = dec(&l, "taxRate", rate);
            if (cat.empty()) {
                if (hasRate && rate.sign() > 0) { cat = "S"; set_str(l, "taxCategory", cat); }
                else add(f, "BR-CO-4", "error", path + ".taxCategory", "Steuerkategorie fehlt (S, Z, E, AE, K, G, O, L, M)");
            }
            if (!hasRate && category_without_tax(cat) && cat != "O") { rate = Decimal(); set_dec(l, "taxRate", rate); }
            if (!hasRate && cat == "S") add(f, "BR-S-05", "error", path + ".taxRate", "Steuersatz fehlt");
            const TaxKey key{cat, cat == "O" ? "" : norm_rate(rate)};
            bases[key] += net;
            catOf[key] = cat;
        }
    }
    // Belegebene
    Decimal allowSum, chargeSum;
    for (const char* kind : {"allowances", "charges"}) {
        V* list = member(inv, kind);
        if (!list || !list->is(T::Array)) continue;
        for (size_t k = 0; k < list->items.size(); ++k) {
            V& a = list->items[k];
            const std::string ap = std::string(kind) + "[" + std::to_string(k) + "]";
            const Decimal amount = allowance_amount(a, Decimal(), false, f, ap);
            std::string cat = jstr(&a, "taxCategory");
            Decimal rate;
            const bool hasRate = dec(&a, "taxRate", rate);
            if (cat.empty()) {
                if (hasRate && rate.sign() > 0) { cat = "S"; set_str(a, "taxCategory", cat); }
                else add(f, std::string(kind) == "allowances" ? "BR-32" : "BR-37", "error", ap + ".taxCategory", "Steuerkategorie fehlt");
            }
            if (!hasRate && category_without_tax(cat) && cat != "O") set_dec(a, "taxRate", Decimal());
            if (std::string(kind) == "allowances") {
                allowSum += amount;
                if (jstr(&a, "reason").empty() && jstr(&a, "reasonCode").empty())
                    add(f, "BR-33", "error", ap + ".reason", "Grund des Nachlasses fehlt (Text oder Code)");
            } else {
                chargeSum += amount;
                if (jstr(&a, "reason").empty() && jstr(&a, "reasonCode").empty())
                    add(f, "BR-38", "error", ap + ".reason", "Grund des Zuschlags fehlt (Text oder Code)");
            }
            const TaxKey key{cat, cat == "O" ? "" : norm_rate(rate)};
            bases[key] += std::string(kind) == "allowances" ? -amount : amount;
            catOf[key] = cat;
        }
    }
    // Steueraufschlüsselung
    V* taxes = member(inv, "taxes");
    const bool givenTaxes = taxes && taxes->is(T::Array) && !taxes->items.empty();
    Decimal taxSum;
    if (!givenTaxes) {
        V list = arr();
        for (const auto& [k, base] : bases) {
            V t = obj();
            set_str(t, "category", k.cat);
            Decimal rate;
            if (!k.rate.empty()) Decimal::parse(k.rate, rate);
            if (k.cat != "O") set_dec(t, "rate", rate);
            t.members.emplace_back("base", num(base.round(2)));
            const Decimal amount = category_without_tax(k.cat) ? Decimal::raw(0, 2) : Decimal::divide(base * rate, Decimal(100), 2);
            t.members.emplace_back("amount", num(amount));
            taxSum += amount;
            list.items.push_back(std::move(t));
        }
        if (!list.items.empty()) set(inv, "taxes", list);
        taxes = member(inv, "taxes");
    } else {
        std::set<TaxKey> seen;
        for (size_t i = 0; i < taxes->items.size(); ++i) {
            V& t = taxes->items[i];
            const std::string path = "taxes[" + std::to_string(i) + "]";
            const std::string cat = jstr(&t, "category");
            Decimal rate, base, amount;
            dec(&t, "rate", rate);
            const TaxKey key{cat, cat == "O" ? "" : norm_rate(rate)};
            seen.insert(key);
            const Decimal expected = bases.count(key) ? bases[key].round(2) : Decimal();
            if (!dec(&t, "base", base)) { base = expected; t.members.emplace_back("base", num(base)); }
            else if ((base - expected).abs() > Decimal::raw(0, 2))
                add(f, "BR-" + (cat.empty() ? std::string("S") : cat) + "-08", "error", path + ".base",
                    "Steuerbasis " + base.str(2) + " ≠ Summe der Positionen, Nachlässe und Zuschläge dieser Kategorie = " + expected.str(2));
            const Decimal expAmount = category_without_tax(cat) ? Decimal() : Decimal::divide(base * rate, Decimal(100), 2);
            if (!dec(&t, "amount", amount)) { amount = expAmount; t.members.emplace_back("amount", num(amount)); }
            else if ((amount - expAmount).abs() > kCent)
                add(f, "BR-" + (cat.empty() ? std::string("S") : cat) + "-09", "error", path + ".amount",
                    "Steuerbetrag " + amount.str(2) + " ≠ Basis × Satz = " + expAmount.str(2));
            taxSum += amount;
        }
        for (const auto& [k, b] : bases)
            if (!seen.count(k))
                add(f, "BR-CO-18", "error", "taxes", "Steueraufschlüsselung fehlt für Kategorie " + k.cat + " " + k.rate + " %");
    }
    // Befreiungsgründe mit Vorgabe
    if (taxes && taxes->is(T::Array)) {
        for (size_t i = 0; i < taxes->items.size(); ++i) {
            V& t = taxes->items[i];
            const std::string cat = jstr(&t, "category");
            if (!jstr(&t, "exemptionReason").empty() || !jstr(&t, "exemptionReasonCode").empty()) continue;
            if (cat == "AE") { set_str(t, "exemptionReasonCode", "VATEX-EU-AE"); set_str(t, "exemptionReason", "Steuerschuldnerschaft des Leistungsempfängers"); }
            else if (cat == "K") { set_str(t, "exemptionReasonCode", "VATEX-EU-IC"); set_str(t, "exemptionReason", "Innergemeinschaftliche Lieferung"); }
            else if (cat == "G") { set_str(t, "exemptionReasonCode", "VATEX-EU-G"); set_str(t, "exemptionReason", "Ausfuhrlieferung"); }
            else if (cat == "O") { set_str(t, "exemptionReasonCode", "VATEX-EU-O"); set_str(t, "exemptionReason", "Nicht steuerbar"); }
            else if (cat == "E" && jflag(&inv, "smallBusiness", false))
                set_str(t, "exemptionReason", s(&inv, "seller.address.country") == "AT"
                                                  ? "Umsatzsteuerbefreit – Kleinunternehmer gemäß § 6 Abs. 1 Z 27 UStG"
                                                  : "Kein Ausweis von Umsatzsteuer, da Kleinunternehmer gemäß § 19 UStG");
            else if (cat == "E")
                add(f, "BR-E-10", "error", "taxes[" + std::to_string(i) + "].exemptionReason",
                    "Steuerbefreiung (E) braucht einen Grund, z. B. „Kleinunternehmer gemäß § 19 UStG“");
        }
    }
    // Summen
    V* totals = member(inv, "totals");
    if (!totals || !totals->is(T::Object)) { set(inv, "totals", obj()); totals = member(inv, "totals"); }
    if (!totals) { inv.members.emplace_back("totals", obj()); totals = &inv.members.back().second; }
    auto total = [&](const char* key, const Decimal& calc, const char* rule, const char* what) {
        Decimal given;
        if (dec(totals, key, given)) {
            if ((given - calc).abs() > Decimal::raw(0, 2))
                add(f, rule, "error", std::string("totals.") + key, std::string(what) + " " + given.str(2) + " ≠ berechnet " + calc.str(2));
            return given;
        }
        totals->members.emplace_back(key, num(calc.round(2)));
        return calc.round(2);
    };
    const Decimal lineNet = total("lineNet", lineSum, "BR-CO-10", "Summe der Positionen");
    Decimal tAllow, tCharge;
    if (allowSum.sign() != 0 || !jstr(totals, "allowances").empty()) tAllow = total("allowances", allowSum, "BR-CO-11", "Summe der Nachlässe");
    if (chargeSum.sign() != 0 || !jstr(totals, "charges").empty()) tCharge = total("charges", chargeSum, "BR-CO-12", "Summe der Zuschläge");
    const Decimal net = total("net", lineNet - tAllow + tCharge, "BR-CO-13", "Nettobetrag");
    const Decimal tax = total("tax", taxSum, "BR-CO-14", "Steuerbetrag");
    const Decimal gross = total("gross", net + tax, "BR-CO-15", "Bruttobetrag");
    Decimal prepaid, rounding, third;
    dec(totals, "prepaid", prepaid);
    dec(totals, "rounding", rounding);
    const V* thirdList = jarr(&inv, "thirdPartyPayments");
    if (thirdList)
        for (size_t i = 0; i < thirdList->items.size(); ++i) {
            Decimal a;
            if (dec(&thirdList->items[i], "amount", a)) third += a;
            else add(f, "BR-DEX-03", "error", "thirdPartyPayments[" + std::to_string(i) + "].amount", "Betrag fehlt");
        }
    total("payable", gross - prepaid + rounding + third, thirdList ? "BR-DEX-09" : "BR-CO-16", "Zahlbetrag");
    // Reihenfolge der Summen wie in der Norm
    static const char* order[] = {"lineNet", "allowances", "charges", "net", "tax", "taxInTaxCurrency", "gross", "prepaid", "rounding", "payable"};
    V sorted = obj();
    for (const char* k : order)
        if (const V* v = totals->get(k)) sorted.members.emplace_back(k, *v);
    for (const auto& mbr : totals->members)
        if (!sorted.get(mbr.first)) sorted.members.push_back(mbr);
    *totals = sorted;
    return f;
}

}  // namespace detail

json::Value complete(const json::Value& invoice, Problems& problems) {
    V inv = invoice;
    std::vector<Finding> notes;
    detail::normalize_into(inv, "", notes);
    for (const Finding& x : detail::complete_into(inv))
        if (x.severity == "error") problems.add(x.path, x.rule + ": " + x.message);
    return inv;
}

// ---------------------------------------------------------------- Prüfen
namespace {

bool is_xrechnung(const std::string& f) { return f == "xrechnung-cii" || f == "xrechnung-ubl" || f == "zugferd-xrechnung"; }
bool valid_date(const std::string& s) {
    datetime::Parts p;
    return s.size() == 10 && datetime::parse(s, p);
}
bool email_ok(const std::string& e) {
    const size_t at = e.find('@');
    return at != std::string::npos && at > 0 && at == e.rfind('@') && e.find('.', at) != std::string::npos &&
           e.back() != '.' && e.find(' ') == std::string::npos;
}

void party_checks(std::vector<Finding>& f, const V* p, const std::string& who, bool seller, bool xr) {
    const std::string path = seller ? "seller" : "buyer";
    if (s(p, "name").empty()) add(f, seller ? "BR-06" : "BR-07", "error", path + ".name", who + ": Name fehlt");
    const V* a = jobj(p, "address");
    if (!a) add(f, seller ? "BR-08" : "BR-10", "error", path + ".address", who + ": Anschrift fehlt");
    const std::string country = s(a, "country");
    if (country.size() != 2) add(f, seller ? "BR-09" : "BR-11", "error", path + ".address.country", who + ": Ländercode (ISO 3166-1, zwei Buchstaben) fehlt");
    if (xr) {
        if (s(a, "city").empty()) add(f, seller ? "BR-DE-3" : "BR-DE-8", "error", path + ".address.city", who + ": Ort fehlt");
        if (s(a, "postcode").empty()) add(f, seller ? "BR-DE-4" : "BR-DE-9", "error", path + ".address.postcode", who + ": Postleitzahl fehlt");
    }
    const std::string vat = s(p, "vatId");
    if (!vat.empty() && (vat.size() < 3 || !std::isalpha(static_cast<unsigned char>(vat[0])) || !std::isalpha(static_cast<unsigned char>(vat[1]))))
        add(f, "BR-CO-9", "error", path + ".vatId", who + ": USt-IdNr. muss mit dem Ländercode beginnen");
    const V* ea = jobj(p, "electronicAddress");
    if (ea && !s(ea, "id").empty() && s(ea, "scheme").empty())
        add(f, seller ? "BR-62" : "BR-63", "error", path + ".electronicAddress.scheme", who + ": Schema der elektronischen Adresse fehlt (z. B. EM, 0204, 9930)");
    if (xr && (!ea || s(ea, "id").empty()))
        add(f, seller ? "PEPPOL-EN16931-R020" : "PEPPOL-EN16931-R010", "error", path + ".electronicAddress",
            who + ": elektronische Adresse ist in XRechnung 3 Pflicht (z. B. E-Mail mit Schema EM, Leitweg-ID mit 0204)");
}

}  // namespace

namespace {
template <typename Pred>
bool lines_have_foreign_scheme(const json::Value* lines, Pred icd) {
    using namespace m;
    if (!lines) return false;
    for (const V& l : lines->items) {
        const std::string sc = s(&l, "standardId.scheme");
        if (!s(&l, "standardId.id").empty() && !sc.empty() && !icd(sc)) return true;
    }
    return false;
}
}  // namespace

std::vector<Finding> check(const json::Value& invoice, const std::string& formatIn, bool normalize) {
    V inv = invoice;
    const std::string format = canonical_format(formatIn.empty() ? jstr(&inv, "format") : formatIn);
    std::vector<Finding> f;
    if (normalize) detail::normalize_into(inv, format, f);
    for (Finding& x : detail::complete_into(inv)) {
        // Factur-X EXTENDED kennt BR-27/BR-28 nicht: negative Einzelpreise sind dort erlaubt (ZUGFeRD 2.6 nennt
        // sie ausdrücklich, die Schematron von 2.5 und 2.6 prüft sie in EXTENDED nicht)
        if (format == "zugferd-extended" && (x.rule == "BR-27" || x.rule == "BR-28")) continue;
        f.push_back(std::move(x));
    }
    const bool xr = is_xrechnung(format);
    const bool minimal = format == "zugferd-minimum" || format == "zugferd-basic-wl";
    if (s(&inv, "number").empty()) add(f, "BR-02", "error", "number", "Rechnungsnummer fehlt");
    const std::string issue = s(&inv, "issueDate");
    if (issue.empty()) add(f, "BR-03", "error", "issueDate", "Rechnungsdatum fehlt");
    else if (!valid_date(issue)) add(f, "GFM-DATE", "error", "issueDate", "Datum im Format JJJJ-MM-TT erwartet");
    for (const char* k : {"dueDate", "taxPointDate", "delivery.date", "period.start", "period.end"}) {
        const std::string v = s(&inv, k);
        if (!v.empty() && !valid_date(v)) add(f, "GFM-DATE", "error", k, "Datum im Format JJJJ-MM-TT erwartet");
    }
    const std::string type = s(&inv, "typeCode");
    static const std::set<std::string> xrTypes = {"326", "380", "384", "389", "381", "875", "876", "877"};
    static const std::set<std::string> enTypes = {"71",  "80",  "81",  "82",  "84",  "102", "130", "202", "203", "204", "211",
                                                  "218", "219", "261", "262", "295", "296", "308", "325", "326", "331", "380",
                                                  "381", "382", "383", "384", "385", "386", "387", "388", "389", "390", "393",
                                                  "394", "395", "396", "420", "456", "457", "458", "527", "532", "553", "575",
                                                  "623", "633", "751", "780", "875", "876", "877", "935"};
    if (!(xr ? xrTypes : enTypes).count(type))
        add(f, xr ? "BR-DE-17" : "BR-CL-01", "error", "typeCode", "Rechnungsart " + type + " nicht zulässig");
    if (type == "384" && !jarr(&inv, "precedingInvoices")) add(f, "BR-DE-26", xr ? "error" : "warning", "precedingInvoices", "Korrekturrechnung (384) braucht die Vorrechnung");
    const bool cii = format.find("cii") != std::string::npos || format.rfind("zugferd", 0) == 0;
    if (cii && jarr(&inv, "precedingInvoices") && jarr(&inv, "precedingInvoices")->items.size() > 1)
        add(f, "GFM-CII-BG3", "warning", "precedingInvoices", "CII kennt nur eine vorherige Rechnung – weitere entfallen (UBL nimmt alle)");
    if (jarr(&inv, "thirdPartyPayments") && !(format == "xrechnung-ubl" && s(&inv, "specificationId").find("extension") != std::string::npos))
        add(f, "GFM-DEX", "warning", "thirdPartyPayments",
            "Zahlungen an Dritte gibt es nur in der XRechnung-Extension (UBL); specificationId der Extension angeben");
    if (format == "zugferd-minimum" || format == "zugferd-basic-wl" || format == "zugferd-basic") {
        Decimal r;
        if (d(&inv, "totals.rounding", r) && !r.is_zero())
            add(f, "GFM-FX-ROUNDING", "error", "totals.rounding",
                "Rundungsbetrag (BT-114) gibt es in MINIMUM, BASIC WL und BASIC nicht – Profil EN 16931 oder höher wählen");
        if (!s(&inv, "taxPointDate").empty())
            add(f, "GFM-FX-TAXPOINT", "warning", "taxPointDate",
                "Steuerdatum (BT-7) gibt es in MINIMUM, BASIC WL und BASIC nicht – es entfällt");
    }
    if (format.rfind("zugferd", 0) == 0 && format != "zugferd-xrechnung") {
        auto icd = [](const std::string& sc) {
            return sc.size() == 4 && std::all_of(sc.begin(), sc.end(), [](char c) { return c >= '0' && c <= '9'; });
        };
        for (const char* party : {"seller", "buyer", "payee"})
            for (const V& i : items_or_empty(jobj(&inv, party), "ids")) {
                const std::string sc = s(&i, "scheme");
                if (!sc.empty() && sc != "SEPA" && !icd(sc))
                    add(f, "GFM-FX-SCHEME", "warning", std::string(party) + ".ids",
                        "Schema " + sc + " ist keine ISO-6523-Kennung – Factur-X schreibt die Kennung ohne Schema");
            }
        if (lines_have_foreign_scheme(jarr(&inv, "lines"), icd))
            add(f, "GFM-FX-SCHEME", "warning", "lines.standardId",
                "Artikelkennung mit Schema außerhalb ISO 6523 – entfällt in Factur-X");
    }
    // ZUGFeRD 2.6 EXTENDED: Preise mit Preisart (BT-X-617/618, Codeliste AAK/AAL), effektiver Nettopreis
    if (const V* lines = jarr(&inv, "lines"))
        for (size_t i = 0; i < lines->items.size(); ++i) {
            const V& l = lines->items[i];
            if (!l.is(T::Object)) continue;
            const std::string path = "lines[" + std::to_string(i) + "]";
            const V* pv = jarr(&l, "priceVariants");
            const bool hasPv = pv && !pv->items.empty();
            if (format != "zugferd-extended") {
                if (hasPv)
                    add(f, "GFM-FX-EXTENDED", "warning", path + ".priceVariants",
                        "Preise mit Preisart gibt es nur in Factur-X EXTENDED – sie entfallen");
                if (!s(&l, "effectivePrice").empty())
                    add(f, "GFM-FX-EXTENDED", "warning", path + ".effectivePrice",
                        "Effektiver Nettopreis gibt es nur in Factur-X EXTENDED – er entfällt");
            } else if (hasPv) {
                int perKind[2] = {0, 0};
                for (size_t k = 0; k < pv->items.size(); ++k) {
                    const V& v = pv->items[k];
                    const std::string vp = path + ".priceVariants[" + std::to_string(k) + "]";
                    const std::string kind = s(&v, "kind"), tc = s(&v, "typeCode");
                    if (kind != "gross" && kind != "net")
                        add(f, "GFM-FX-PRICETYPE", "error", vp + ".kind", "Art des Preises: gross oder net");
                    else ++perKind[kind == "gross" ? 0 : 1];
                    if (tc != "AAK" && tc != "AAL")
                        add(f, "GFM-FX-PRICETYPE", "error", vp + ".typeCode",
                            "Preisart „" + tc + "“ nicht erlaubt (AAK neuer Preis, AAL alter Preis)");
                    if (s(&v, "amount").empty()) add(f, "GFM-FX-PRICETYPE", "error", vp + ".amount", "Betrag fehlt");
                }
                if (perKind[0] > 2 || perKind[1] > 2)
                    add(f, "GFM-FX-PRICETYPE", "error", path + ".priceVariants",
                        "Höchstens zwei Preise mit Preisart je Art (Brutto/Netto); dazu kommt der maßgebliche Preis");
            }
            if (normalize && (!s(&l, "priceInclVat").empty() || !s(&l, "grossPriceInclVat").empty()))
                add(f, "GFM-FX-INCLVAT", "info", path + ".priceInclVat",
                    "Preise inklusive USt werden nicht geschrieben (FeRD rät in Deutschland davon ab)");
        }
    if (format == "peppol") {
        if (s(&inv, "seller.electronicAddress.id").empty())
            add(f, "PEPPOL-EN16931-R020", "error", "seller.electronicAddress", "Peppol: elektronische Adresse des Verkäufers fehlt");
        if (s(&inv, "buyer.electronicAddress.id").empty())
            add(f, "PEPPOL-EN16931-R010", "error", "buyer.electronicAddress", "Peppol: elektronische Adresse des Käufers fehlt");
        // Peppol BIS Billing: Rechnungsarten (P0100) bzw. Gutschriftsarten (P0101); 389 gehört zu Peppol Self-Billing
        static const std::string kPeppolTypes =
            " 71 80 82 84 102 218 219 326 331 380 382 383 384 386 388 393 395 553 575 623 780 817 870 875 876 877"
            " 381 396 81 83 532 ";
        const std::string tc = s(&inv, "typeCode");
        if (!tc.empty() && kPeppolTypes.find(" " + tc + " ") == std::string::npos)
            add(f, "PEPPOL-EN16931-P0100", "error", "typeCode",
                "Peppol BIS Billing: Rechnungsart " + tc + " ist nicht erlaubt (389 Gutschriftsverfahren nur mit Peppol Self-Billing)");
        // GLN (Schema 0088) mit GS1-Prüfziffer (PEPPOL-COMMON-R040)
        auto gln_ok = [](const std::string& v) {
            if (v.size() < 2 || v.find_first_not_of("0123456789") != std::string::npos) return false;
            int sum = 0;
            for (size_t i = 0; i + 1 < v.size(); ++i) sum += (v[v.size() - 2 - i] - '0') * (i % 2 == 0 ? 3 : 1);
            return (10 - sum % 10) % 10 == v.back() - '0';
        };
        for (const char* party : {"seller", "buyer", "payee", "taxRepresentative"}) {
            const V* p = jobj(&inv, party);
            if (!p) continue;
            std::vector<std::pair<const V*, std::string>> ids;
            for (const V& x : items_or_empty(p, "ids")) ids.emplace_back(&x, std::string(party) + ".ids");
            if (const V* l = jobj(p, "legalId")) ids.emplace_back(l, std::string(party) + ".legalId");
            if (const V* e = jobj(p, "electronicAddress")) ids.emplace_back(e, std::string(party) + ".electronicAddress");
            for (const auto& [x, path] : ids)
                if (s(x, "scheme") == "0088" && !s(x, "id").empty() && !gln_ok(s(x, "id")))
                    add(f, "PEPPOL-COMMON-R040", "error", path, "Peppol: GLN „" + s(x, "id") + "“ hat keine gültige GS1-Prüfziffer");
        }
        // Peppol BIS 3.0.22: nur Kennungen aus der Peppol-EAS-Liste, keine E-Mail-Adresse (EM)
        static const std::string kPeppolEas =
            " 0002 0007 0009 0060 0088 0096 0097 0106 0130 0135 0142 0151 0158 0183 0184 0188 0190 0191 0192 0195 0196"
            " 0198 0199 0200 0201 0204 0208 0209 0210 0211 0216 0218 0221 0225 0230 0235 0240 0242 0244 0245 0246 0248"
            " 9910 9913 9914 9915 9918 9919 9920 9922 9923 9924 9925 9926 9927 9928 9929 9930 9931 9932 9933 9934 9935"
            " 9936 9937 9938 9939 9940 9941 9942 9943 9944 9945 9946 9947 9948 9949 9950 9951 9952 9953 9957 9959 ";
        for (const char* party : {"seller", "buyer"}) {
            const std::string scheme = s(&inv, std::string(party) + ".electronicAddress.scheme");
            if (!s(&inv, std::string(party) + ".electronicAddress.id").empty() && !scheme.empty() &&
                (scheme.size() != 4 || kPeppolEas.find(" " + scheme + " ") == std::string::npos))
                add(f, "PEPPOL-EN16931-CL008", "error", std::string(party) + ".electronicAddress.scheme",
                    "Peppol: Schema „" + scheme + "“ der elektronischen Adresse ist nicht erlaubt; nötig ist eine Peppol-Kennung "
                    "(z. B. 0088 GLN, 0204 Leitweg-ID, 9930 deutsche USt-IdNr.), E-Mail (EM) geht nicht");
        }
    }
    // Peppol mit Verkäufer und Käufer in Deutschland: deutsche Länderregeln (DE-R-…, entsprechen BR-DE-…)
    if (format == "peppol" && s(&inv, "seller.address.country") == "DE" && s(&inv, "buyer.address.country") == "DE") {
        const V* c = jobj(jobj(&inv, "seller"), "contact");
        if (!jobj(&inv, "payment")) add(f, "DE-R-001", "error", "payment", "Peppol (DE): Zahlungsanweisungen (BG-16) fehlen");
        if (!c) add(f, "DE-R-002", "error", "seller.contact", "Peppol (DE): Kontakt des Verkäufers (BG-6) fehlt");
        if (s(&inv, "seller.address.city").empty()) add(f, "DE-R-003", "error", "seller.address.city", "Peppol (DE): Ort des Verkäufers fehlt");
        if (s(&inv, "seller.address.postcode").empty()) add(f, "DE-R-004", "error", "seller.address.postcode", "Peppol (DE): PLZ des Verkäufers fehlt");
        if (s(c, "name").empty()) add(f, "DE-R-005", "error", "seller.contact.name", "Peppol (DE): Kontaktname fehlt");
        if (s(c, "phone").empty()) add(f, "DE-R-006", "error", "seller.contact.phone", "Peppol (DE): Telefonnummer fehlt");
        if (s(c, "email").empty()) add(f, "DE-R-007", "error", "seller.contact.email", "Peppol (DE): E-Mail fehlt");
        if (s(&inv, "buyer.address.city").empty()) add(f, "DE-R-008", "error", "buyer.address.city", "Peppol (DE): Ort des Käufers fehlt");
        if (s(&inv, "buyer.address.postcode").empty()) add(f, "DE-R-009", "error", "buyer.address.postcode", "Peppol (DE): PLZ des Käufers fehlt");
        if (const V* da = jobj(jobj(&inv, "delivery"), "address")) {
            if (s(da, "city").empty()) add(f, "DE-R-010", "error", "delivery.address.city", "Peppol (DE): Lieferort fehlt");
            if (s(da, "postcode").empty()) add(f, "DE-R-011", "error", "delivery.address.postcode", "Peppol (DE): Liefer-PLZ fehlt");
        }
        if (s(&inv, "buyerReference").empty()) add(f, "DE-R-015", "error", "buyerReference", "Peppol (DE): Käuferreferenz (BT-10) fehlt");
        const V* pay = jobj(&inv, "payment");
        const std::string mc = s(pay, "meansCode");
        const V* acc = jarr(pay, "accounts");
        if ((mc == "30" || mc == "58") && (!acc || acc->items.empty()))
            add(f, "DE-R-023-1", "error", "payment.accounts", "Peppol (DE): Überweisung braucht ein Konto (IBAN)");
        if (mc == "59" && s(pay, "directDebit.debitedIban").empty())
            add(f, "DE-R-031", "error", "payment.directDebit.debitedIban", "Peppol (DE): Lastschrift ohne Konto des Käufers");
    }
    const std::string cur = s(&inv, "currency");
    if (cur.size() != 3) add(f, "BR-05", "error", "currency", "Währungscode (ISO 4217) fehlt");
    party_checks(f, jobj(&inv, "seller"), "Verkäufer", true, xr);
    party_checks(f, jobj(&inv, "buyer"), "Käufer", false, xr);
    const V* lines = jarr(&inv, "lines");
    if (!minimal && (!lines || lines->items.empty())) add(f, "BR-16", "error", "lines", "mindestens eine Position");
    if (normalize && !format.empty() && lines)
        for (size_t i = 0; i < lines->items.size(); ++i)
            if (const V* sub = jarr(&lines->items[i], "subLines"); sub && !sub->items.empty()) {
                add(f, "GFM-SUBLINES", "warning", "lines[" + std::to_string(i) + "].subLines",
                    "Unterpositionen werden beim Erzeugen nicht geschrieben – nur die Hauptposition mit ihrem Betrag");
                break;
            }
    for (size_t i = 0; lines && i < lines->items.size(); ++i) {
        const V& l = lines->items[i];
        const std::string path = "lines[" + std::to_string(i) + "]";
        if (s(&l, "name").empty()) add(f, "BR-25", "error", path + ".name", "Artikelname fehlt");
        if (xr && s(&l, "taxRate").empty() && s(&l, "taxCategory") != "O")
            add(f, "BR-DE-14", "error", path + ".taxRate", "Steuersatz fehlt");
    }
    // Steuerkategorien
    std::set<std::string> cats;
    if (const V* taxes = jarr(&inv, "taxes"))
        for (const V& t : taxes->items) cats.insert(s(&t, "category"));
    const V* seller = jobj(&inv, "seller");
    const V* buyer = jobj(&inv, "buyer");
    const bool sellerTaxId = !s(seller, "vatId").empty() || !s(seller, "taxNumber").empty() || jobj(&inv, "taxRepresentative");
    if ((cats.count("S") || cats.count("Z") || cats.count("E") || cats.count("L") || cats.count("M")) && !sellerTaxId)
        add(f, "BR-S-02", "error", "seller.vatId", "Verkäufer braucht USt-IdNr. oder Steuernummer");
    if (cats.count("AE") || cats.count("K")) {
        if (s(seller, "vatId").empty() && !jobj(&inv, "taxRepresentative"))
            add(f, cats.count("K") ? "BR-IC-02" : "BR-AE-02", "error", "seller.vatId", "Verkäufer braucht eine USt-IdNr.");
        if (s(buyer, "vatId").empty() && (cats.count("K") || s(buyer, "legalId.id").empty()))
            add(f, cats.count("K") ? "BR-IC-02" : "BR-AE-02", "error", "buyer.vatId", "Käufer braucht eine USt-IdNr.");
    }
    if (cats.count("K")) {
        if (s(&inv, "delivery.date").empty() && s(&inv, "period.start").empty())
            add(f, "BR-IC-11", "error", "delivery.date", "innergemeinschaftliche Lieferung: Lieferdatum oder Leistungszeitraum");
        if (s(&inv, "delivery.address.country").empty())
            add(f, "BR-IC-12", "error", "delivery.address.country", "innergemeinschaftliche Lieferung: Lieferland");
    }
    if (cats.count("O") && cats.size() > 1) add(f, "BR-O-11", "error", "taxes", "Kategorie O (nicht steuerbar) nicht mit anderen Kategorien mischen");
    // Zahlung
    Decimal payable;
    m::d(&inv, "totals.payable", payable);
    const V* pay = jobj(&inv, "payment");
    if (payable.sign() > 0 && s(&inv, "dueDate").empty() && s(&inv, "paymentTerms").empty() &&
        !(pay && jarr(pay, "discountTerms")))
        add(f, "BR-CO-25", "error", "dueDate", "positiver Zahlbetrag: Fälligkeitsdatum oder Zahlungsbedingungen");
    const std::string means = s(pay, "meansCode");
    // Ohne meansCode schreibt Create keine Zahlungsanweisung (BG-16). In XRechnung meldet KoSIT dann BR-DE-1,
    // auch wenn payment Konto oder Verwendungszweck enthält; das meldet hier BR-DE-1 statt BR-49.
    if (pay && means.empty() && !xr && (jarr(pay, "accounts") || jobj(pay, "directDebit")))
        add(f, "BR-49", "error", "payment.meansCode", "Code der Zahlungsart (BT-81) fehlt, z. B. 58 SEPA-Überweisung");
    if (xr && !pay) add(f, "BR-DE-1", "error", "payment", "Zahlungsanweisungen (BG-16) sind in XRechnung Pflicht");
    else if (xr && means.empty())
        add(f, "BR-DE-1", "error", "payment.meansCode",
            "Zahlungsanweisungen (BG-16) sind in XRechnung Pflicht; ohne Code der Zahlungsart (BT-81), z. B. 58 SEPA-Überweisung, entfallen sie");
    const V* accounts = jarr(pay, "accounts");
    if ((means == "30" || means == "58") && (!accounts || accounts->items.empty()))
        add(f, means == "58" ? "BR-DE-23" : "BR-61", "error", "payment.accounts", "Überweisung braucht ein Konto (IBAN)");
    for (size_t i = 0; accounts && i < accounts->items.size(); ++i) {
        const std::string iban = s(&accounts->items[i], "iban");
        if (iban.empty()) continue;
        const IbanInfo info = check_iban(iban);
        if (!info.valid && (means == "58" || iban.size() > 14))
            add(f, "BR-DE-19", xr ? "error" : "warning", "payment.accounts[" + std::to_string(i) + "].iban", "IBAN ungültig (" + info.error + ")");
    }
    if (means == "59") {
        if (s(pay, "directDebit.mandateId").empty()) add(f, "BR-DE-29", xr ? "error" : "warning", "payment.directDebit.mandateId", "Lastschrift: Mandatsreferenz fehlt");
        if (s(pay, "directDebit.creditorId").empty()) add(f, "BR-DE-30", xr ? "error" : "warning", "payment.directDebit.creditorId", "Lastschrift: Gläubiger-ID fehlt");
        else if (!check_creditor_id(s(pay, "directDebit.creditorId")))
            add(f, "GFM-CID", "warning", "payment.directDebit.creditorId", "Gläubiger-ID: Prüfziffer falsch");
        if (s(pay, "directDebit.debitedIban").empty()) add(f, "BR-DE-31", xr ? "error" : "warning", "payment.directDebit.debitedIban", "Lastschrift: Konto des Käufers fehlt");
    }
    if (const V* dt = jarr(pay, "discountTerms"))
        for (size_t i = 0; i < dt->items.size(); ++i) {
            const std::string p = "payment.discountTerms[" + std::to_string(i) + "]";
            if (s(&dt->items[i], "days").empty() || s(&dt->items[i], "percent").empty())
                add(f, "BR-DE-18", xr ? "error" : "warning", p, "Skonto braucht Tage und Prozent");
        }
    // XRechnung
    if (xr || format == "peppol") {
        const std::string br = s(&inv, "buyerReference");
        if (xr && br.empty()) add(f, "BR-DE-15", "error", "buyerReference", "Käuferreferenz (BT-10, z. B. Leitweg-ID) fehlt");
        if (format == "peppol" && br.empty() && s(&inv, "orderReference").empty())
            add(f, "PEPPOL-EN16931-R003", "error", "buyerReference", "Käuferreferenz oder Bestellnummer fehlt");
        // Leitweg-ID-Prüfziffer, wenn es wie eine Leitweg-ID aussieht
        if (!br.empty() && std::isdigit(static_cast<unsigned char>(br[0])) && br.find('-') != std::string::npos && !check_leitweg_id(br))
            add(f, "GFM-LEITWEG", "warning", "buyerReference", "Leitweg-ID: Aufbau oder Prüfziffer passt nicht");
        if (xr) {
            const V* c = jobj(seller, "contact");
            if (!c) add(f, "BR-DE-2", "error", "seller.contact", "Kontakt des Verkäufers (BG-6) fehlt");
            if (s(c, "name").empty()) add(f, "BR-DE-5", "error", "seller.contact.name", "Kontaktname fehlt");
            const std::string phone = s(c, "phone");
            int digits = 0;
            for (char ch : phone)
                if (std::isdigit(static_cast<unsigned char>(ch))) ++digits;
            if (phone.empty()) add(f, "BR-DE-6", "error", "seller.contact.phone", "Telefonnummer fehlt");
            else if (digits < 3) add(f, "BR-DE-27", "warning", "seller.contact.phone", "Telefonnummer mit weniger als drei Ziffern");
            const std::string mail = s(c, "email");
            if (mail.empty()) add(f, "BR-DE-7", "error", "seller.contact.email", "E-Mail fehlt");
            else if (!email_ok(mail)) add(f, "BR-DE-28", "warning", "seller.contact.email", "E-Mail-Adresse unplausibel");
            const V* da = jobj(jobj(&inv, "delivery"), "address");
            if (da) {
                if (s(da, "city").empty()) add(f, "BR-DE-10", "error", "delivery.address.city", "Lieferort fehlt");
                if (s(da, "postcode").empty()) add(f, "BR-DE-11", "error", "delivery.address.postcode", "Liefer-PLZ fehlt");
            }
        }
    }
    // Anhänge: eindeutige Dateinamen
    if (const V* at = jarr(&inv, "attachments")) {
        std::set<std::string> names;
        for (size_t i = 0; i < at->items.size(); ++i) {
            const std::string fn = s(&at->items[i], "filename");
            if (!fn.empty() && !names.insert(fn).second)
                add(f, "BR-DE-22", xr ? "error" : "warning", "attachments[" + std::to_string(i) + "].filename", "Dateiname doppelt");
            if (s(&at->items[i], "id").empty()) add(f, "BR-52", "error", "attachments[" + std::to_string(i) + "].id", "Kennung des Anhangs fehlt");
        }
    }
    return f;
}

}  // namespace gfm::biz::einv
