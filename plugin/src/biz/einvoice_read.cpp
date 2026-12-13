// gFM Core – E-Rechnung lesen (siehe einvoice.h): CII (XRechnung, ZUGFeRD 2.x/Factur-X), UBL (XRechnung, Peppol,
// Invoice/CreditNote), ZUGFeRD 1.0, ebInterface 4–6 → ein Modell nach EN 16931 (docs/EINVOICE.md).
#include <algorithm>
#include <cctype>
#include <functional>
#include <set>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "biz/xml_reader.h"

namespace gfm::biz::einv {
namespace {

using namespace m;
using xr::Node;

// "20261209" (Format 102) bzw. "2026-12-09" → "2026-12-09"
std::string date102(const std::string& t) {
    std::string d;
    for (char c : t)
        if (std::isdigit(static_cast<unsigned char>(c))) d += c;
    if (d.size() >= 8) return d.substr(0, 4) + "-" + d.substr(4, 2) + "-" + d.substr(6, 2);
    return t;
}
std::string cii_date(const Node& n) {
    // <ram:IssueDateTime><udt:DateTimeString format="102">20261209</udt:DateTimeString>
    std::string t = n.text("DateTimeString");
    if (t.empty()) t = n.text("DateString");
    if (t.empty()) t = n.text();
    return t.empty() ? "" : date102(t);
}

// Straße und Hausnummer aus einer Zeile ("Musterstraße 12a" → "Musterstraße", "12a"), nur als Lesehilfe
void split_street(V& addr) {
    const std::string line = jstr(&addr, "line1");
    if (line.empty()) return;
    const size_t sp = line.find_last_of(' ');
    if (sp != std::string::npos && sp + 1 < line.size() && std::isdigit(static_cast<unsigned char>(line[sp + 1]))) {
        set_str(addr, "street", line.substr(0, sp));
        set_str(addr, "buildingNumber", line.substr(sp + 1));
    } else {
        set_str(addr, "street", line);
    }
}

// ---------------------------------------------------------------- CII (D16B, ZUGFeRD 2.x, Factur-X, XRechnung)
V cii_address(const Node& a) {
    V o = obj();
    if (!a) return o;
    set_str(o, "line1", a.text("LineOne"));
    set_str(o, "line2", a.text("LineTwo"));
    set_str(o, "line3", a.text("LineThree"));
    set_str(o, "city", a.text("CityName"));
    set_str(o, "postcode", a.text("PostcodeCode"));
    set_str(o, "subdivision", a.text("CountrySubDivisionName"));
    set_str(o, "country", a.text("CountryID"));
    split_street(o);
    return o;
}

V id_scheme(const Node& n) {
    V o = obj();
    set_str(o, "id", n.text());
    set_str(o, "scheme", n.attr("schemeID"));
    return o;
}

V cii_party(const Node& p) {
    V o = obj();
    if (!p) return o;
    set_str(o, "name", p.text("Name"));
    V ids = arr();
    for (const Node& i : p.children("ID")) push(ids, id_scheme(i));
    for (const Node& i : p.children("GlobalID")) push(ids, id_scheme(i));
    set(o, "ids", ids);
    const Node legal = p.child("SpecifiedLegalOrganization");
    set(o, "legalId", id_scheme(legal.child("ID")));
    set_str(o, "tradingName", legal.text("TradingBusinessName"));
    set_str(o, "legalInfo", p.text("Description"));
    for (const Node& t : p.children("SpecifiedTaxRegistration")) {
        const Node id = t.child("ID");
        if (id.attr("schemeID") == "VA") set_str(o, "vatId", id.text());
        else if (id.attr("schemeID") == "FC") set_str(o, "taxNumber", id.text());
    }
    set(o, "electronicAddress", id_scheme(p.at("URIUniversalCommunication/URIID")));
    const Node c = p.child("DefinedTradeContact");
    V contact = obj();
    set_str(contact, "name", c.text("PersonName"));
    set_str(contact, "department", c.text("DepartmentName"));
    set_str(contact, "phone", c.text("TelephoneUniversalCommunication/CompleteNumber"));
    set_str(contact, "email", c.text("EmailURIUniversalCommunication/URIID"));
    set(o, "contact", contact);
    set(o, "address", cii_address(p.child("PostalTradeAddress")));
    return o;
}

V cii_allowance(const Node& a) {
    V o = obj();
    set_num(o, "amount", a.text("ActualAmount"));
    set_num(o, "baseAmount", a.text("BasisAmount"));
    set_num(o, "percent", a.text("CalculationPercent"));
    set_str(o, "reason", a.text("Reason"));
    set_str(o, "reasonCode", a.text("ReasonCode"));
    const Node tax = a.child("CategoryTradeTax");
    set_str(o, "taxCategory", tax.text("CategoryCode"));
    std::string rate = tax.text("RateApplicablePercent");
    if (rate.empty()) rate = tax.text("ApplicablePercent");
    set_num(o, "taxRate", rate);
    return o;
}
bool is_charge(const Node& a) {
    const std::string t = a.text("ChargeIndicator/Indicator");
    return t == "true" || t == "1";
}

// Skonto im Zahlungsbedingungstext (XRechnung): #SKONTO#TAGE=14#PROZENT=2.00#BASISBETRAG=…#
V parse_skonto(const std::string& terms) {
    V list = arr();
    size_t p = 0;
    while ((p = terms.find("#SKONTO#", p)) != std::string::npos) {
        size_t e = terms.find_first_of("\r\n", p);
        const std::string line = terms.substr(p, e == std::string::npos ? std::string::npos : e - p);
        V o = obj();
        size_t q = 8;
        while (q < line.size()) {
            const size_t h = line.find('#', q);
            const std::string kv = line.substr(q, (h == std::string::npos ? line.size() : h) - q);
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) {
                const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
                if (k == "TAGE") set_num(o, "days", v);
                else if (k == "PROZENT") set_num(o, "percent", v);
                else if (k == "BASISBETRAG") set_num(o, "baseAmount", v);
            }
            if (h == std::string::npos) break;
            q = h + 1;
        }
        push(list, o);
        p += 8;
    }
    return list;
}

// Freitext ohne die #SKONTO#-Zeilen
std::string without_skonto(const std::string& terms) {
    std::string out;
    size_t p = 0;
    while (p <= terms.size()) {
        size_t e = terms.find('\n', p);
        if (e == std::string::npos) e = terms.size();
        std::string line = terms.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos || line.compare(a, 8, "#SKONTO#") != 0) out += (out.empty() ? "" : "\n") + line;
        p = e + 1;
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

// CII kennt Unterpositionen nur flach mit ParentLineID: unter ihre Hauptposition (subLines) hängen, wie in UBL.
// Positionen, deren Hauptposition fehlt, bleiben oben (mit parentLineId).
V nest_sub_lines(V flat) {
    std::vector<V>& all = flat.items;
    auto parent_of = [](const V& l) { return jstr(&l, "parentLineId"); };
    bool any = false;
    for (const V& l : all) any |= !parent_of(l).empty();
    if (!any) return flat;
    std::function<V(const std::string&, int)> children = [&](const std::string& id, int depth) {
        V subs = arr();
        if (depth > 32) return subs;
        for (const V& l : all)
            if (parent_of(l) == id) {
                V c = l;
                c.members.erase(std::remove_if(c.members.begin(), c.members.end(),
                                               [](const auto& mbr) { return mbr.first == "parentLineId"; }),
                                c.members.end());
                set(c, "subLines", children(jstr(&l, "id"), depth + 1));
                subs.items.push_back(std::move(c));
            }
        return subs;
    };
    std::set<std::string> ids;
    for (const V& l : all) ids.insert(jstr(&l, "id"));
    V top = arr();
    for (const V& l : all) {
        const std::string p = parent_of(l);
        if (!p.empty() && ids.count(p) && p != jstr(&l, "id")) continue;
        V c = l;
        if (p.empty() || !ids.count(p)) set(c, "subLines", children(jstr(&l, "id"), 1));
        top.items.push_back(std::move(c));
    }
    return top;
}

V cii_line(const Node& li) {
    V o = obj();
    const Node doc = li.child("AssociatedDocumentLineDocument");
    set_str(o, "id", doc.text("LineID"));
    set_str(o, "parentLineId", doc.text("ParentLineID"));                // Factur-X EXTENDED: Unterposition
    set_str(o, "lineStatusReasonCode", doc.text("LineStatusReasonCode"));  // DETAIL, GROUP, INFORMATION
    set_str(o, "note", doc.text("IncludedNote/Content"));
    const Node prod = li.child("SpecifiedTradeProduct");
    set_str(o, "name", prod.text("Name"));
    set_str(o, "description", prod.text("Description"));
    set_str(o, "sellerItemId", prod.text("SellerAssignedID"));
    set_str(o, "buyerItemId", prod.text("BuyerAssignedID"));
    set(o, "standardId", id_scheme(prod.child("GlobalID")));
    set_str(o, "originCountry", prod.text("OriginTradeCountry/ID"));
    V attrs = arr();
    for (const Node& c : prod.children("ApplicableProductCharacteristic")) {
        V a = obj();
        set_str(a, "name", c.text("Description"));
        set_str(a, "value", c.text("Value"));
        push(attrs, a);
    }
    set(o, "attributes", attrs);
    V cls = arr();
    for (const Node& c : prod.children("DesignatedProductClassification")) {
        const Node code = c.child("ClassCode");
        V a = obj();
        set_str(a, "id", code.text());
        set_str(a, "scheme", code.attr("listID"));
        set_str(a, "version", code.attr("listVersionID"));
        push(cls, a);
    }
    set(o, "classifications", cls);
    const Node agr = li.child("SpecifiedLineTradeAgreement");
    set_str(o, "orderLineReference", agr.text("BuyerOrderReferencedDocument/LineID"));
    // ZUGFeRD 2.6 EXTENDED: bis zu drei Brutto- und Nettopreise. Maßgeblich ist der ohne Preisart (BT-X-617/618,
    // BR-FXEXT-13/14); die mit Preisart (AAK neuer, AAL alter Preis) stehen in priceVariants. Fehlt der Nettopreis
    // ohne Preisart (Pflicht nach BR-FXEXT-BR-26), gilt der erste, damit die Position einen Preis behält.
    V variants = arr();
    auto price_group = [&](const char* name, const char* kind) {
        Node applied, first;
        const std::vector<Node> all = agr.children(name);
        for (const Node& p : all) {
            if (!first) first = p;
            if (!applied && p.text("TypeCode").empty()) applied = p;
        }
        if (!applied && std::string(kind) == "net") applied = first;
        for (const Node& p : all) {
            if (p.raw() == applied.raw()) continue;
            V v = obj();
            set_str(v, "kind", kind);
            set_str(v, "typeCode", p.text("TypeCode"));
            set_num(v, "amount", p.text("ChargeAmount"));
            set_num(v, "amountInclVat", p.text("IncludedTradeTax/GrandTotalAmount"));
            set_num(v, "baseQuantity", p.text("BasisQuantity"));
            set_str(v, "baseUnit", p.at("BasisQuantity").attr("unitCode"));
            push(variants, v);
        }
        return applied;
    };
    const Node gross = price_group("GrossPriceProductTradePrice", "gross");
    set_num(o, "grossPrice", gross.text("ChargeAmount"));
    set_num(o, "grossPriceInclVat", gross.text("IncludedTradeTax/GrandTotalAmount"));  // nur EXTENDED (2.6)
    for (const Node& a : gross.children("AppliedTradeAllowanceCharge"))
        if (!is_charge(a)) set_num(o, "priceDiscount", a.text("ActualAmount"));
    const Node net = price_group("NetPriceProductTradePrice", "net");
    set_num(o, "price", net.text("ChargeAmount"));
    set_num(o, "priceInclVat", net.text("IncludedTradeTax/GrandTotalAmount"));  // nur EXTENDED (2.6)
    set(o, "priceVariants", variants);
    set_num(o, "effectivePrice", agr.text("EffectiveNetProductTradePrice/ChargeAmount"));  // EXTENDED (2.6)
    Node bq = net.child("BasisQuantity");
    if (!bq) bq = gross.child("BasisQuantity");
    set_num(o, "priceBaseQuantity", bq.text());
    set_str(o, "priceBaseUnit", bq.attr("unitCode"));
    const Node qty = li.at("SpecifiedLineTradeDelivery/BilledQuantity");
    set_num(o, "quantity", qty.text());
    set_str(o, "unit", qty.attr("unitCode"));
    const Node set_ = li.child("SpecifiedLineTradeSettlement");
    const Node tax = set_.child("ApplicableTradeTax");
    set_str(o, "taxCategory", tax.text("CategoryCode"));
    set_num(o, "taxRate", tax.text("RateApplicablePercent"));
    V period = obj();
    set_str(period, "start", cii_date(set_.at("BillingSpecifiedPeriod/StartDateTime")));
    set_str(period, "end", cii_date(set_.at("BillingSpecifiedPeriod/EndDateTime")));
    set(o, "period", period);
    V al = arr(), ch = arr();
    for (const Node& a : set_.children("SpecifiedTradeAllowanceCharge")) push(is_charge(a) ? ch : al, cii_allowance(a));
    set(o, "allowances", al);
    set(o, "charges", ch);
    set_num(o, "net", set_.text("SpecifiedTradeSettlementLineMonetarySummation/LineTotalAmount"));
    set_str(o, "accountingReference", set_.text("ReceivableSpecifiedTradeAccountingAccount/ID"));
    for (const Node& r : set_.children("AdditionalReferencedDocument"))
        if (r.text("TypeCode") == "130") {
            V ob = obj();
            set_str(ob, "id", r.text("IssuerAssignedID"));
            set_str(ob, "scheme", r.text("ReferenceTypeCode"));
            set(o, "objectId", ob);
        }
    return o;
}

V read_cii(const Node& root) {
    V inv = obj();
    const std::string spec = root.text("ExchangedDocumentContext/GuidelineSpecifiedDocumentContextParameter/ID");
    std::string format = "cii";
    const std::string l = utf::to_lower_ascii(spec);
    if (l.find("xrechnung") != std::string::npos) format = "xrechnung-cii";
    else if (l.find("extended") != std::string::npos) format = "zugferd-extended";
    else if (l.find("basicwl") != std::string::npos) format = "zugferd-basic-wl";
    else if (l.find("minimum") != std::string::npos) format = "zugferd-minimum";
    else if (l.find(":basic") != std::string::npos) format = "zugferd-basic";
    else if (l.find("en16931") != std::string::npos || l.find("comfort") != std::string::npos) format = "zugferd-en16931";
    set_str(inv, "format", format);
    set_str(inv, "syntax", "CII");
    set_str(inv, "specificationId", spec);
    set_str(inv, "businessProcess", root.text("ExchangedDocumentContext/BusinessProcessSpecifiedDocumentContextParameter/ID"));
    const Node doc = root.child("ExchangedDocument");
    set_str(inv, "number", doc.text("ID"));
    set_str(inv, "typeCode", doc.text("TypeCode"));
    set_str(inv, "issueDate", cii_date(doc.child("IssueDateTime")));
    V notes = arr();
    for (const Node& n : doc.children("IncludedNote")) {
        V x = obj();
        set_str(x, "subjectCode", n.text("SubjectCode"));
        set_str(x, "text", n.text("Content"));
        push(notes, x);
    }
    const Node tx = root.child("SupplyChainTradeTransaction");
    const Node agr = tx.child("ApplicableHeaderTradeAgreement");
    const Node del = tx.child("ApplicableHeaderTradeDelivery");
    const Node stl = tx.child("ApplicableHeaderTradeSettlement");
    set_str(inv, "currency", stl.text("InvoiceCurrencyCode"));
    set_str(inv, "taxCurrency", stl.text("TaxCurrencyCode"));
    set_str(inv, "buyerReference", agr.text("BuyerReference"));
    set_str(inv, "projectReference", agr.text("SpecifiedProcuringProject/ID"));
    set_str(inv, "contractReference", agr.text("ContractReferencedDocument/IssuerAssignedID"));
    set_str(inv, "orderReference", agr.text("BuyerOrderReferencedDocument/IssuerAssignedID"));
    set_str(inv, "salesOrderReference", agr.text("SellerOrderReferencedDocument/IssuerAssignedID"));
    set_str(inv, "despatchAdviceReference", del.text("DespatchAdviceReferencedDocument/IssuerAssignedID"));
    set_str(inv, "receivingAdviceReference", del.text("ReceivingAdviceReferencedDocument/IssuerAssignedID"));
    set_str(inv, "buyerAccountingReference", stl.text("ReceivableSpecifiedTradeAccountingAccount/ID"));
    V attachments = arr();
    for (const Node& r : agr.children("AdditionalReferencedDocument")) {
        const std::string type = r.text("TypeCode");
        if (type == "50") set_str(inv, "tenderReference", r.text("IssuerAssignedID"));
        else if (type == "130") {
            V ob = obj();
            set_str(ob, "id", r.text("IssuerAssignedID"));
            set_str(ob, "scheme", r.text("ReferenceTypeCode"));
            set(inv, "objectReference", ob);
        } else {
            V a = obj();
            set_str(a, "id", r.text("IssuerAssignedID"));
            set_str(a, "description", r.text("Name"));
            set_str(a, "uri", r.text("URIID"));
            const Node bin = r.child("AttachmentBinaryObject");
            set_str(a, "mimeType", bin.attr("mimeCode"));
            set_str(a, "filename", bin.attr("filename"));
            std::string content;
            for (char c : bin.text())
                if (!std::isspace(static_cast<unsigned char>(c))) content += c;
            set_str(a, "content", content);
            set_str(a, "typeCode", type);
            push(attachments, a);
        }
    }
    set(inv, "notes", notes);
    V prec = arr();
    for (const Node& r : stl.children("InvoiceReferencedDocument")) {
        V p = obj();
        set_str(p, "number", r.text("IssuerAssignedID"));
        set_str(p, "date", cii_date(r.child("FormattedIssueDateTime")));
        push(prec, p);
    }
    set(inv, "precedingInvoices", prec);
    set(inv, "seller", cii_party(agr.child("SellerTradeParty")));
    set(inv, "buyer", cii_party(agr.child("BuyerTradeParty")));
    {
        const Node p = stl.child("PayeeTradeParty");
        V payee = cii_party(p);
        set(inv, "payee", payee);
        const Node r = agr.child("SellerTaxRepresentativeTradeParty");
        set(inv, "taxRepresentative", cii_party(r));
    }
    V delivery = obj();
    const Node ship = del.child("ShipToTradeParty");
    set_str(delivery, "name", ship.text("Name"));
    set(delivery, "locationId", id_scheme(ship.child("GlobalID") ? ship.child("GlobalID") : ship.child("ID")));
    set(delivery, "address", cii_address(ship.child("PostalTradeAddress")));
    set_str(delivery, "date", cii_date(del.at("ActualDeliverySupplyChainEvent/OccurrenceDateTime")));
    set(inv, "delivery", delivery);
    V period = obj();
    set_str(period, "start", cii_date(stl.at("BillingSpecifiedPeriod/StartDateTime")));
    set_str(period, "end", cii_date(stl.at("BillingSpecifiedPeriod/EndDateTime")));
    set(inv, "period", period);
    // Zahlung
    V pay = obj();
    V accounts = arr();
    for (const Node& pm : stl.children("SpecifiedTradeSettlementPaymentMeans")) {
        if (!member(pay, "meansCode")) {
            set_str(pay, "meansCode", pm.text("TypeCode"));
            set_str(pay, "meansText", pm.text("Information"));
        }
        const Node acc = pm.child("PayeePartyCreditorFinancialAccount");
        if (acc) {
            V a = obj();
            std::string iban = acc.text("IBANID");
            set_str(a, "iban", iban);
            if (iban.empty()) set_str(a, "accountId", acc.text("ProprietaryID"));
            set_str(a, "name", acc.text("AccountName"));
            set_str(a, "bic", pm.text("PayeeSpecifiedCreditorFinancialInstitution/BICID"));
            push(accounts, a);
        }
        const Node card = pm.child("ApplicableTradeSettlementFinancialCard");
        if (card) {
            V c = obj();
            set_str(c, "number", card.text("ID"));
            set_str(c, "holder", card.text("CardholderName"));
            set(pay, "card", c);
        }
        const std::string debited = pm.text("PayerPartyDebtorFinancialAccount/IBANID");
        if (!debited.empty()) {
            V dd = obj();
            set_str(dd, "debitedIban", debited);
            set(pay, "directDebit", dd);
        }
    }
    set(pay, "accounts", accounts);
    set_str(pay, "remittanceInformation", stl.text("PaymentReference"));
    std::string terms;
    V discounts = arr();
    for (const Node& t : stl.children("SpecifiedTradePaymentTerms")) {
        const std::string desc = t.text("Description");
        if (!desc.empty()) terms += (terms.empty() ? "" : "\n") + desc;
        const std::string due = cii_date(t.child("DueDateDateTime"));
        if (!due.empty() && !member(inv, "dueDate")) set_str(inv, "dueDate", due);
        const std::string mandate = t.text("DirectDebitMandateID");
        if (!mandate.empty()) {
            V* dd = member(pay, "directDebit");
            if (!dd) { set(pay, "directDebit", obj()); }
            V tmp = obj();
            set_str(tmp, "mandateId", mandate);
            if (V* d2 = member(pay, "directDebit")) set_str(*d2, "mandateId", mandate);
            else set(pay, "directDebit", tmp);
        }
        for (const Node& dt : t.children("ApplicableTradePaymentDiscountTerms")) {
            V x = obj();
            set_num(x, "days", dt.text("BasisPeriodMeasure"));
            set_num(x, "percent", dt.text("CalculationPercent"));
            set_num(x, "baseAmount", dt.text("BasisAmount"));
            set_num(x, "amount", dt.text("ActualDiscountAmount"));
            push(discounts, x);
        }
    }
    const std::string creditorId = stl.text("CreditorReferenceID");
    if (!creditorId.empty()) {
        if (V* d2 = member(pay, "directDebit")) set_str(*d2, "creditorId", creditorId);
        else { V tmp = obj(); set_str(tmp, "creditorId", creditorId); set(pay, "directDebit", tmp); }
    }
    if (discounts.items.empty())  // strukturiert (EXTENDED) hat Vorrang vor #SKONTO#-Zeilen
        for (V& x : parse_skonto(terms).items) push(discounts, x);
    set(pay, "discountTerms", discounts);
    set(inv, "payment", pay);
    set_str(inv, "paymentTerms", without_skonto(terms));
    // Steuern, Nachlässe, Summen
    V taxes = arr();
    for (const Node& t : stl.children("ApplicableTradeTax")) {
        V x = obj();
        set_str(x, "category", t.text("CategoryCode"));
        set_num(x, "rate", t.text("RateApplicablePercent"));
        set_num(x, "base", t.text("BasisAmount"));
        set_num(x, "amount", t.text("CalculatedAmount"));
        set_str(x, "exemptionReason", t.text("ExemptionReason"));
        set_str(x, "exemptionReasonCode", t.text("ExemptionReasonCode"));
        if (!member(inv, "taxPointDateCode")) set_str(inv, "taxPointDateCode", t.text("DueDateTypeCode"));
        if (!member(inv, "taxPointDate")) set_str(inv, "taxPointDate", cii_date(t.child("TaxPointDate")));
        push(taxes, x);
    }
    V al = arr(), ch = arr();
    for (const Node& a : stl.children("SpecifiedTradeAllowanceCharge")) push(is_charge(a) ? ch : al, cii_allowance(a));
    set(inv, "allowances", al);
    set(inv, "charges", ch);
    set(inv, "taxes", taxes);
    const Node sum = stl.child("SpecifiedTradeSettlementHeaderMonetarySummation");
    V totals = obj();
    set_num(totals, "lineNet", sum.text("LineTotalAmount"));
    set_num(totals, "charges", sum.text("ChargeTotalAmount"));
    set_num(totals, "allowances", sum.text("AllowanceTotalAmount"));
    set_num(totals, "net", sum.text("TaxBasisTotalAmount"));
    const std::string cur = stl.text("InvoiceCurrencyCode"), taxCur = stl.text("TaxCurrencyCode");
    for (const Node& t : sum.children("TaxTotalAmount")) {
        const std::string c = t.attr("currencyID");
        if (c.empty() || c == cur) set_num(totals, "tax", t.text());
        else if (c == taxCur) set_num(totals, "taxInTaxCurrency", t.text());
    }
    set_num(totals, "rounding", sum.text("RoundingAmount"));
    set_num(totals, "gross", sum.text("GrandTotalAmount"));
    set_num(totals, "prepaid", sum.text("TotalPrepaidAmount"));
    set_num(totals, "payable", sum.text("DuePayableAmount"));
    set(inv, "totals", totals);
    set(inv, "attachments", attachments);
    V lines = arr();
    for (const Node& li : tx.children("IncludedSupplyChainTradeLineItem")) push(lines, cii_line(li));
    set(inv, "lines", nest_sub_lines(lines));
    return inv;
}

// ---------------------------------------------------------------- ZUGFeRD 1.0 (CII D14, urn:ferd:…)
V read_zugferd1(const Node& root) {
    V inv = obj();
    const std::string spec = root.text("SpecifiedExchangedDocumentContext/GuidelineSpecifiedDocumentContextParameter/ID");
    set_str(inv, "format", "zugferd1");
    set_str(inv, "syntax", "CII-D14");
    set_str(inv, "specificationId", spec);
    const Node doc = root.child("HeaderExchangedDocument");
    set_str(inv, "number", doc.text("ID"));
    set_str(inv, "typeCode", doc.text("TypeCode"));
    set_str(inv, "issueDate", cii_date(doc.child("IssueDateTime")));
    V notes = arr();
    for (const Node& n : doc.children("IncludedNote")) {
        V x = obj();
        set_str(x, "subjectCode", n.text("SubjectCode"));
        set_str(x, "text", n.text("Content"));
        push(notes, x);
    }
    set(inv, "notes", notes);
    const Node tx = root.child("SpecifiedSupplyChainTradeTransaction");
    const Node agr = tx.child("ApplicableSupplyChainTradeAgreement");
    const Node del = tx.child("ApplicableSupplyChainTradeDelivery");
    const Node stl = tx.child("ApplicableSupplyChainTradeSettlement");
    set_str(inv, "currency", stl.text("InvoiceCurrencyCode"));
    set_str(inv, "buyerReference", agr.text("BuyerReference"));
    set_str(inv, "orderReference", agr.text("BuyerOrderReferencedDocument/ID"));
    set_str(inv, "contractReference", agr.text("ContractReferencedDocument/ID"));
    set(inv, "seller", cii_party(agr.child("SellerTradeParty")));
    set(inv, "buyer", cii_party(agr.child("BuyerTradeParty")));
    V delivery = obj();
    set_str(delivery, "date", cii_date(del.at("ActualDeliverySupplyChainEvent/OccurrenceDateTime")));
    const Node ship = del.child("ShipToTradeParty");
    set_str(delivery, "name", ship.text("Name"));
    set(delivery, "address", cii_address(ship.child("PostalTradeAddress")));
    set(inv, "delivery", delivery);
    V pay = obj(), accounts = arr();
    for (const Node& pm : stl.children("SpecifiedTradeSettlementPaymentMeans")) {
        if (!member(pay, "meansCode")) {
            set_str(pay, "meansCode", pm.text("TypeCode"));
            set_str(pay, "meansText", pm.text("Information"));
        }
        const Node acc = pm.child("PayeePartyCreditorFinancialAccount");
        if (acc) {
            V a = obj();
            set_str(a, "iban", acc.text("IBANID"));
            set_str(a, "name", acc.text("AccountName"));
            set_str(a, "bic", pm.text("PayeeSpecifiedCreditorFinancialInstitution/BICID"));
            push(accounts, a);
        }
    }
    set(pay, "accounts", accounts);
    set_str(pay, "remittanceInformation", stl.text("PaymentReference"));
    std::string terms;
    V discounts = arr();
    for (const Node& t : stl.children("SpecifiedTradePaymentTerms")) {
        const std::string desc = t.text("Description");
        if (!desc.empty()) terms += (terms.empty() ? "" : "\n") + desc;
        const std::string due = cii_date(t.child("DueDateDateTime"));
        if (!due.empty() && !member(inv, "dueDate")) set_str(inv, "dueDate", due);
        for (const Node& dt : t.children("ApplicableTradePaymentDiscountTerms")) {
            V x = obj();
            set_num(x, "days", dt.text("BasisPeriodMeasure"));
            set_num(x, "percent", dt.text("CalculationPercent"));
            set_num(x, "baseAmount", dt.text("BasisAmount"));
            push(discounts, x);
        }
    }
    set(pay, "discountTerms", discounts);
    set(inv, "payment", pay);
    set_str(inv, "paymentTerms", terms);
    V taxes = arr();
    for (const Node& t : stl.children("ApplicableTradeTax")) {
        V x = obj();
        set_str(x, "category", t.text("CategoryCode"));
        set_num(x, "rate", t.text("ApplicablePercent"));
        set_num(x, "base", t.text("BasisAmount"));
        set_num(x, "amount", t.text("CalculatedAmount"));
        set_str(x, "exemptionReason", t.text("ExemptionReason"));
        push(taxes, x);
    }
    set(inv, "taxes", taxes);
    V al = arr(), ch = arr();
    for (const Node& a : stl.children("SpecifiedTradeAllowanceCharge")) push(is_charge(a) ? ch : al, cii_allowance(a));
    set(inv, "allowances", al);
    set(inv, "charges", ch);
    const Node sum = stl.child("SpecifiedTradeSettlementMonetarySummation");
    V totals = obj();
    set_num(totals, "lineNet", sum.text("LineTotalAmount"));
    set_num(totals, "charges", sum.text("ChargeTotalAmount"));
    set_num(totals, "allowances", sum.text("AllowanceTotalAmount"));
    set_num(totals, "net", sum.text("TaxBasisTotalAmount"));
    set_num(totals, "tax", sum.text("TaxTotalAmount"));
    set_num(totals, "gross", sum.text("GrandTotalAmount"));
    set_num(totals, "prepaid", sum.text("TotalPrepaidAmount"));
    set_num(totals, "payable", sum.text("DuePayableAmount"));
    set(inv, "totals", totals);
    V lines = arr();
    for (const Node& li : tx.children("IncludedSupplyChainTradeLineItem")) {
        V o = obj();
        set_str(o, "id", li.text("AssociatedDocumentLineDocument/LineID"));
        set_str(o, "note", li.text("AssociatedDocumentLineDocument/IncludedNote/Content"));
        const Node la = li.child("SpecifiedSupplyChainTradeAgreement");
        set_num(o, "grossPrice", la.text("GrossPriceProductTradePrice/ChargeAmount"));
        set_num(o, "price", la.text("NetPriceProductTradePrice/ChargeAmount"));
        const Node bq = la.at("NetPriceProductTradePrice/BasisQuantity");
        set_num(o, "priceBaseQuantity", bq.text());
        set_str(o, "priceBaseUnit", bq.attr("unitCode"));
        const Node q = li.at("SpecifiedSupplyChainTradeDelivery/BilledQuantity");
        set_num(o, "quantity", q.text());
        set_str(o, "unit", q.attr("unitCode"));
        const Node ls = li.child("SpecifiedSupplyChainTradeSettlement");
        set_str(o, "taxCategory", ls.text("ApplicableTradeTax/CategoryCode"));
        set_num(o, "taxRate", ls.text("ApplicableTradeTax/ApplicablePercent"));
        set_num(o, "net", ls.text("SpecifiedTradeSettlementMonetarySummation/LineTotalAmount"));
        const Node prod = li.child("SpecifiedTradeProduct");
        set_str(o, "name", prod.text("Name"));
        set_str(o, "description", prod.text("Description"));
        set_str(o, "sellerItemId", prod.text("SellerAssignedID"));
        set_str(o, "buyerItemId", prod.text("BuyerAssignedID"));
        set(o, "standardId", id_scheme(prod.child("GlobalID")));
        push(lines, o);
    }
    set(inv, "lines", lines);
    return inv;
}

// ---------------------------------------------------------------- UBL (Invoice, CreditNote)
V ubl_address(const Node& a) {
    V o = obj();
    if (!a) return o;
    set_str(o, "line1", a.text("StreetName"));
    set_str(o, "line2", a.text("AdditionalStreetName"));
    set_str(o, "line3", a.text("AddressLine/Line"));
    set_str(o, "city", a.text("CityName"));
    set_str(o, "postcode", a.text("PostalZone"));
    set_str(o, "subdivision", a.text("CountrySubentity"));
    set_str(o, "country", a.text("Country/IdentificationCode"));
    const std::string bn = a.text("BuildingNumber");
    if (!bn.empty()) {
        set_str(o, "street", a.text("StreetName"));
        set_str(o, "buildingNumber", bn);
    } else {
        split_street(o);
    }
    return o;
}

V ubl_party(const Node& p) {
    V o = obj();
    if (!p) return o;
    const Node legal = p.child("PartyLegalEntity");
    std::string name = legal.text("RegistrationName");
    const std::string pname = p.text("PartyName/Name");
    if (name.empty()) name = pname;
    set_str(o, "name", name);
    if (pname != name) set_str(o, "tradingName", pname);
    V ids = arr();
    for (const Node& i : p.children("PartyIdentification"))
        if (i.child("ID").attr("schemeID") != "SEPA") push(ids, id_scheme(i.child("ID")));  // SEPA → payment.directDebit
    set(o, "ids", ids);
    set(o, "legalId", id_scheme(legal.child("CompanyID")));
    set_str(o, "legalInfo", legal.text("CompanyLegalForm"));
    for (const Node& t : p.children("PartyTaxScheme")) {
        const std::string scheme = t.text("TaxScheme/ID");
        if (scheme == "VAT") set_str(o, "vatId", t.text("CompanyID"));
        else set_str(o, "taxNumber", t.text("CompanyID"));
    }
    set(o, "electronicAddress", id_scheme(p.child("EndpointID")));
    const Node c = p.child("Contact");
    V contact = obj();
    set_str(contact, "name", c.text("Name"));
    set_str(contact, "phone", c.text("Telephone"));
    set_str(contact, "email", c.text("ElectronicMail"));
    set(o, "contact", contact);
    set(o, "address", ubl_address(p.child("PostalAddress")));
    return o;
}

V ubl_allowance(const Node& a) {
    V o = obj();
    set_num(o, "amount", a.text("Amount"));
    set_num(o, "baseAmount", a.text("BaseAmount"));
    set_num(o, "percent", a.text("MultiplierFactorNumeric"));
    set_str(o, "reason", a.text("AllowanceChargeReason"));
    set_str(o, "reasonCode", a.text("AllowanceChargeReasonCode"));
    set_str(o, "taxCategory", a.text("TaxCategory/ID"));
    set_num(o, "taxRate", a.text("TaxCategory/Percent"));
    return o;
}

V ubl_line(const Node& li, bool credit) {
    V o = obj();
    set_str(o, "id", li.text("ID"));
    set_str(o, "note", li.text("Note"));
    const Node q = li.child(credit ? "CreditedQuantity" : "InvoicedQuantity");
    set_num(o, "quantity", q.text());
    set_str(o, "unit", q.attr("unitCode"));
    set_num(o, "net", li.text("LineExtensionAmount"));
    set_str(o, "accountingReference", li.text("AccountingCost"));
    V period = obj();
    set_str(period, "start", li.text("InvoicePeriod/StartDate"));
    set_str(period, "end", li.text("InvoicePeriod/EndDate"));
    set(o, "period", period);
    set_str(o, "orderLineReference", li.text("OrderLineReference/LineID"));
    for (const Node& r : li.children("DocumentReference"))
        if (r.text("DocumentTypeCode") == "130") set(o, "objectId", id_scheme(r.child("ID")));
    V al = arr(), ch = arr();
    for (const Node& a : li.children("AllowanceCharge")) push(a.text("ChargeIndicator") == "true" ? ch : al, ubl_allowance(a));
    set(o, "allowances", al);
    set(o, "charges", ch);
    const Node item = li.child("Item");
    set_str(o, "name", item.text("Name"));
    set_str(o, "description", item.text("Description"));
    set_str(o, "sellerItemId", item.text("SellersItemIdentification/ID"));
    set_str(o, "buyerItemId", item.text("BuyersItemIdentification/ID"));
    set(o, "standardId", id_scheme(item.at("StandardItemIdentification/ID")));
    set_str(o, "originCountry", item.text("OriginCountry/IdentificationCode"));
    V cls = arr();
    for (const Node& c : item.children("CommodityClassification")) {
        const Node code = c.child("ItemClassificationCode");
        V a = obj();
        set_str(a, "id", code.text());
        set_str(a, "scheme", code.attr("listID"));
        set_str(a, "version", code.attr("listVersionID"));
        push(cls, a);
    }
    set(o, "classifications", cls);
    set_str(o, "taxCategory", item.text("ClassifiedTaxCategory/ID"));
    set_num(o, "taxRate", item.text("ClassifiedTaxCategory/Percent"));
    V attrs = arr();
    for (const Node& p : item.children("AdditionalItemProperty")) {
        V a = obj();
        set_str(a, "name", p.text("Name"));
        set_str(a, "value", p.text("Value"));
        push(attrs, a);
    }
    set(o, "attributes", attrs);
    const Node price = li.child("Price");
    set_num(o, "price", price.text("PriceAmount"));
    const Node bq = price.child("BaseQuantity");
    set_num(o, "priceBaseQuantity", bq.text());
    set_str(o, "priceBaseUnit", bq.attr("unitCode"));
    const Node pa = price.child("AllowanceCharge");
    if (pa) {
        set_num(o, "priceDiscount", pa.text("Amount"));
        set_num(o, "grossPrice", pa.text("BaseAmount"));
    }
    // Unterpositionen (XRechnung-Extension, BG-DEX-01): beliebig tief geschachtelt
    V subs = arr();
    for (const Node& sub : li.children(credit ? "SubCreditNoteLine" : "SubInvoiceLine")) push(subs, ubl_line(sub, credit));
    set(o, "subLines", subs);
    return o;
}

V read_ubl(const Node& root) {
    const bool credit = root.name() == "CreditNote";
    V inv = obj();
    const std::string spec = root.text("CustomizationID");
    const std::string l = utf::to_lower_ascii(spec);
    std::string format = "ubl";
    if (l.find("xrechnung") != std::string::npos) format = "xrechnung-ubl";
    else if (l.find("peppol") != std::string::npos) format = "peppol";
    set_str(inv, "format", format);
    set_str(inv, "syntax", credit ? "UBL-CreditNote" : "UBL-Invoice");
    set_str(inv, "specificationId", spec);
    set_str(inv, "businessProcess", root.text("ProfileID"));
    set_str(inv, "number", root.text("ID"));
    set_str(inv, "typeCode", root.text(credit ? "CreditNoteTypeCode" : "InvoiceTypeCode"));
    set_str(inv, "issueDate", root.text("IssueDate"));
    set_str(inv, "dueDate", root.text("DueDate"));
    if (!member(inv, "dueDate")) set_str(inv, "dueDate", root.text("PaymentMeans/PaymentDueDate"));
    V notes = arr();
    for (const Node& n : root.children("Note")) {
        std::string t = n.text();
        V x = obj();
        // EN 16931 in UBL: "#AAI#Text" = Betreffcode
        if (t.size() > 5 && t[0] == '#' && t.find('#', 1) != std::string::npos && t.find('#', 1) <= 4) {
            const size_t h = t.find('#', 1);
            set_str(x, "subjectCode", t.substr(1, h - 1));
            t = t.substr(h + 1);
        }
        set_str(x, "text", t);
        push(notes, x);
    }
    set(inv, "notes", notes);
    set_str(inv, "taxPointDate", root.text("TaxPointDate"));
    set_str(inv, "currency", root.text("DocumentCurrencyCode"));
    set_str(inv, "taxCurrency", root.text("TaxCurrencyCode"));
    set_str(inv, "buyerAccountingReference", root.text("AccountingCost"));
    set_str(inv, "buyerReference", root.text("BuyerReference"));
    V period = obj();
    set_str(period, "start", root.text("InvoicePeriod/StartDate"));
    set_str(period, "end", root.text("InvoicePeriod/EndDate"));
    set(inv, "period", period);
    set_str(inv, "taxPointDateCode", root.text("InvoicePeriod/DescriptionCode"));
    // "NA" ist der Platzhalter für die Pflicht-ID, wenn nur die Auftragsnummer des Verkäufers bekannt ist
    const std::string orderId = root.text("OrderReference/ID"), salesOrder = root.text("OrderReference/SalesOrderID");
    if (!(orderId == "NA" && !salesOrder.empty())) set_str(inv, "orderReference", orderId);
    set_str(inv, "salesOrderReference", salesOrder);
    V prec = arr();
    for (const Node& b : root.children("BillingReference")) {
        V p = obj();
        set_str(p, "number", b.text("InvoiceDocumentReference/ID"));
        set_str(p, "date", b.text("InvoiceDocumentReference/IssueDate"));
        push(prec, p);
    }
    set(inv, "precedingInvoices", prec);
    set_str(inv, "despatchAdviceReference", root.text("DespatchDocumentReference/ID"));
    set_str(inv, "receivingAdviceReference", root.text("ReceiptDocumentReference/ID"));
    set_str(inv, "tenderReference", root.text("OriginatorDocumentReference/ID"));
    set_str(inv, "contractReference", root.text("ContractDocumentReference/ID"));
    set_str(inv, "projectReference", root.text("ProjectReference/ID"));
    V attachments = arr();
    for (const Node& r : root.children("AdditionalDocumentReference")) {
        const std::string type = r.text("DocumentTypeCode");
        if (type == "130") { set(inv, "objectReference", id_scheme(r.child("ID"))); continue; }
        if (type == "50") { set_str(inv, "projectReference", r.text("ID")); continue; }
        V a = obj();
        set_str(a, "id", r.text("ID"));
        set_str(a, "description", r.text("DocumentDescription"));
        const Node bin = r.at("Attachment/EmbeddedDocumentBinaryObject");
        set_str(a, "mimeType", bin.attr("mimeCode"));
        set_str(a, "filename", bin.attr("filename"));
        std::string content;
        for (char c : bin.text())
            if (!std::isspace(static_cast<unsigned char>(c))) content += c;
        set_str(a, "content", content);
        set_str(a, "uri", r.text("Attachment/ExternalReference/URI"));
        push(attachments, a);
    }
    set(inv, "seller", ubl_party(root.at("AccountingSupplierParty/Party")));
    set(inv, "buyer", ubl_party(root.at("AccountingCustomerParty/Party")));
    {
        const Node p = root.child("PayeeParty");
        V payee = obj();
        set_str(payee, "name", p.text("PartyName/Name"));
        V ids = arr();
        for (const Node& i : p.children("PartyIdentification"))
            if (i.child("ID").attr("schemeID") != "SEPA") push(ids, id_scheme(i.child("ID")));
        set(payee, "ids", ids);
        set(payee, "legalId", id_scheme(p.at("PartyLegalEntity/CompanyID")));
        set(inv, "payee", payee);
        const Node r = root.child("TaxRepresentativeParty");
        V rep = obj();
        set_str(rep, "name", r.text("PartyName/Name"));
        set_str(rep, "vatId", r.text("PartyTaxScheme/CompanyID"));
        set(rep, "address", ubl_address(r.child("PostalAddress")));
        set(inv, "taxRepresentative", rep);
    }
    const Node del = root.child("Delivery");
    V delivery = obj();
    set_str(delivery, "date", del.text("ActualDeliveryDate"));
    set(delivery, "locationId", id_scheme(del.at("DeliveryLocation/ID")));
    set(delivery, "address", ubl_address(del.at("DeliveryLocation/Address")));
    set_str(delivery, "name", del.text("DeliveryParty/PartyName/Name"));
    set(inv, "delivery", delivery);
    V pay = obj(), accounts = arr();
    for (const Node& pm : root.children("PaymentMeans")) {
        if (!member(pay, "meansCode")) {
            const Node code = pm.child("PaymentMeansCode");
            set_str(pay, "meansCode", code.text());
            set_str(pay, "meansText", code.attr("name"));
            set_str(pay, "remittanceInformation", pm.text("PaymentID"));
        }
        const Node acc = pm.child("PayeeFinancialAccount");
        if (acc) {
            V a = obj();
            set_str(a, "iban", acc.text("ID"));
            set_str(a, "name", acc.text("Name"));
            set_str(a, "bic", acc.text("FinancialInstitutionBranch/ID"));
            push(accounts, a);
        }
        const Node card = pm.child("CardAccount");
        if (card) {
            V c = obj();
            set_str(c, "number", card.text("PrimaryAccountNumberID"));
            set_str(c, "network", card.text("NetworkID"));
            set_str(c, "holder", card.text("HolderName"));
            set(pay, "card", c);
        }
        const Node mand = pm.child("PaymentMandate");
        if (mand) {
            V dd = obj();
            set_str(dd, "mandateId", mand.text("ID"));
            set_str(dd, "debitedIban", mand.text("PayerFinancialAccount/ID"));
            set(pay, "directDebit", dd);
        }
    }
    set(pay, "accounts", accounts);
    // Gläubiger-ID BT-90: Verkäufer- bzw. Zahlungsempfängerkennung mit schemeID SEPA
    for (const char* path : {"AccountingSupplierParty/Party", "PayeeParty"})
        for (const Node& i : root.at(path).children("PartyIdentification"))
            if (i.child("ID").attr("schemeID") == "SEPA") {
                V* dd = member(pay, "directDebit");
                if (!dd) { set(pay, "directDebit", obj()); dd = member(pay, "directDebit"); }
                if (!dd) { V tmp = obj(); set_str(tmp, "creditorId", i.text("ID")); set(pay, "directDebit", tmp); }
                else set_str(*dd, "creditorId", i.text("ID"));
            }
    std::string terms;
    for (const Node& t : root.children("PaymentTerms")) {
        const std::string n = t.text("Note");
        if (!n.empty()) terms += (terms.empty() ? "" : "\n") + n;
    }
    set(pay, "discountTerms", parse_skonto(terms));
    set(inv, "payment", pay);
    set_str(inv, "paymentTerms", without_skonto(terms));
    // XRechnung-Extension: Zahlungen an Dritte (BG-DEX-09)
    V third = arr();
    for (const Node& pp : root.children("PrepaidPayment")) {
        V x = obj();
        set_str(x, "id", pp.text("ID"));
        set_num(x, "amount", pp.text("PaidAmount"));
        set_str(x, "description", pp.text("InstructionID"));
        push(third, x);
    }
    set(inv, "thirdPartyPayments", third);
    V al = arr(), ch = arr();
    for (const Node& a : root.children("AllowanceCharge")) push(a.text("ChargeIndicator") == "true" ? ch : al, ubl_allowance(a));
    set(inv, "allowances", al);
    set(inv, "charges", ch);
    V taxes = arr();
    V totals = obj();
    const std::string cur = root.text("DocumentCurrencyCode");
    for (const Node& tt : root.children("TaxTotal")) {
        const Node amt = tt.child("TaxAmount");
        const std::string c = amt.attr("currencyID");
        if (c.empty() || c == cur) {
            set_num(totals, "tax", amt.text());
            for (const Node& st : tt.children("TaxSubtotal")) {
                V x = obj();
                const Node cat = st.child("TaxCategory");
                set_str(x, "category", cat.text("ID"));
                set_num(x, "rate", cat.text("Percent"));
                set_num(x, "base", st.text("TaxableAmount"));
                set_num(x, "amount", st.text("TaxAmount"));
                set_str(x, "exemptionReason", cat.text("TaxExemptionReason"));
                set_str(x, "exemptionReasonCode", cat.text("TaxExemptionReasonCode"));
                push(taxes, x);
            }
        } else {
            set_num(totals, "taxInTaxCurrency", amt.text());
        }
    }
    set(inv, "taxes", taxes);
    const Node lmt = root.child("LegalMonetaryTotal");
    set_num(totals, "lineNet", lmt.text("LineExtensionAmount"));
    set_num(totals, "allowances", lmt.text("AllowanceTotalAmount"));
    set_num(totals, "charges", lmt.text("ChargeTotalAmount"));
    set_num(totals, "net", lmt.text("TaxExclusiveAmount"));
    set_num(totals, "gross", lmt.text("TaxInclusiveAmount"));
    set_num(totals, "prepaid", lmt.text("PrepaidAmount"));
    set_num(totals, "rounding", lmt.text("PayableRoundingAmount"));
    set_num(totals, "payable", lmt.text("PayableAmount"));
    set(inv, "totals", totals);
    set(inv, "attachments", attachments);
    V lines = arr();
    for (const Node& li : root.children(credit ? "CreditNoteLine" : "InvoiceLine")) push(lines, ubl_line(li, credit));
    set(inv, "lines", lines);
    return inv;
}

// ---------------------------------------------------------------- ebInterface 4–6
V eb_address(const Node& a) {
    V o = obj();
    if (!a) return o;
    std::string street = a.text("Street");
    set_str(o, "line1", street);
    set_str(o, "line2", a.text("POBox"));
    set_str(o, "city", a.text("Town"));
    set_str(o, "postcode", a.text("ZIP"));
    set_str(o, "country", a.child("Country").attr("CountryCode"));
    split_street(o);
    return o;
}
V eb_party(const Node& p) {
    V o = obj();
    if (!p) return o;
    const Node a = p.child("Address");
    set_str(o, "name", a.text("Name"));
    const std::string vat = p.text("VATIdentificationNumber");
    if (vat != "00000000") set_str(o, "vatId", vat);  // "00000000" = keine USt-IdNr. (ebInterface-Konvention)
    V ids = arr();
    for (const Node& f : p.children("FurtherIdentification")) {
        V i = obj();
        set_str(i, "id", f.text());
        set_str(i, "scheme", f.attr("IdentificationType"));
        push(ids, i);
    }
    std::string own = p.text("BillersInvoiceRecipientID");
    if (!own.empty()) { V i = obj(); set_str(i, "id", own); push(ids, i); }
    set(o, "ids", ids);
    V contact = obj();
    set_str(contact, "name", a.text("Contact"));
    if (!member(contact, "name")) set_str(contact, "name", p.text("Contact/Name"));
    set_str(contact, "phone", a.text("Phone"));
    set_str(contact, "email", a.text("Email"));
    set(o, "contact", contact);
    set(o, "address", eb_address(a));
    return o;
}

V eb_tax(const Node& t) {
    // 6.x: TaxItem (TaxableAmount, TaxPercent@TaxCategoryCode, TaxAmount); 4/5: VATItem/TaxRate
    V x = obj();
    Node pct = t.child("TaxPercent");
    if (!pct) pct = t.child("TaxRate");
    set_str(x, "category", pct.attr("TaxCategoryCode").empty() ? pct.attr("TaxCode") : pct.attr("TaxCategoryCode"));
    set_num(x, "rate", pct.text());
    std::string base = t.text("TaxableAmount");
    if (base.empty()) base = t.text("TaxedAmount");
    set_num(x, "base", base);
    std::string amount = t.text("TaxAmount");
    if (amount.empty()) amount = t.text("Amount");
    set_num(x, "amount", amount);
    return x;
}

V read_ebinterface(const Node& root) {
    V inv = obj();
    set_str(inv, "format", "ebinterface");
    set_str(inv, "syntax", "ebInterface");
    set_str(inv, "specificationId", root.ns());
    const std::string type = root.attr("DocumentType");
    set_str(inv, "typeCode", type == "CreditMemo" ? "381" : type == "InvoiceForAdvancePayment" ? "386"
                             : type == "FinalSettlement" ? "380" : "380");
    set_str(inv, "documentType", type);
    set_str(inv, "currency", root.attr("InvoiceCurrency"));
    set_str(inv, "number", root.text("InvoiceNumber"));
    set_str(inv, "issueDate", root.text("InvoiceDate"));
    const Node del = root.child("Delivery");
    V delivery = obj();
    set_str(delivery, "date", del.text("Date"));
    set(delivery, "address", eb_address(del.child("Address")));
    set_str(delivery, "name", del.text("Address/Name"));
    set(inv, "delivery", delivery);
    V period = obj();
    set_str(period, "start", del.text("Period/FromDate"));
    set_str(period, "end", del.text("Period/ToDate"));
    set(inv, "period", period);
    set(inv, "seller", eb_party(root.child("Biller")));
    const Node rec = root.child("InvoiceRecipient");
    set(inv, "buyer", eb_party(rec));
    set_str(inv, "orderReference", rec.text("OrderReference/OrderID"));
    std::string leitweg;
    for (const Node& f : rec.children("FurtherIdentification"))
        if (f.attr("IdentificationType") == "Leitweg-ID" || f.attr("IdentificationType") == "BuyerReference") leitweg = f.text();
    set_str(inv, "buyerReference", leitweg);
    V lines = arr();
    Node details = root.child("Details");
    for (const Node& li : details.all("ItemList/ListLineItem")) {
        V o = obj();
        set_str(o, "id", li.text("PositionNumber"));
        std::string desc;
        for (const Node& d : li.children("Description")) desc += (desc.empty() ? "" : "\n") + d.text();
        set_str(o, "name", desc);
        for (const Node& a : li.children("ArticleNumber")) {
            const std::string t = a.attr("ArticleNumberType");
            if (t == "GTIN") { V s = obj(); set_str(s, "id", a.text()); set_str(s, "scheme", "0160"); set(o, "standardId", s); }
            else if (t == "InvoiceRecipientsArticleNumber") set_str(o, "buyerItemId", a.text());
            else set_str(o, "sellerItemId", a.text());
        }
        const Node q = li.child("Quantity");
        set_num(o, "quantity", q.text());
        set_str(o, "unit", q.attr("Unit"));
        const Node up = li.child("UnitPrice");
        set_num(o, "price", up.text());
        set_num(o, "priceBaseQuantity", up.attr("BaseQuantity"));
        Node tax = li.child("TaxItem");
        if (!tax) tax = li.child("VATRate");
        if (tax) {
            Node pct = tax.child("TaxPercent");
            if (pct) {
                set_str(o, "taxCategory", pct.attr("TaxCategoryCode"));
                set_num(o, "taxRate", pct.text());
            } else {
                set_num(o, "taxRate", tax.text());
            }
        }
        set_num(o, "net", li.text("LineItemAmount"));
        set_str(o, "orderLineReference", li.text("InvoiceRecipientsOrderReference/OrderPositionNumber"));
        set_str(o, "note", li.text("AdditionalInformation/Comment"));
        push(lines, o);
    }
    set(inv, "lines", lines);
    V notes = arr();
    for (const char* k : {"HeaderDescription", "FooterDescription"}) {
        V n = obj();
        set_str(n, "text", details.text(k));
        push(notes, n);
    }
    V cm = obj();
    set_str(cm, "text", root.text("Comment"));
    push(notes, cm);
    set(inv, "notes", notes);
    V al = arr(), ch = arr();
    for (const Node& r : root.at("ReductionAndSurchargeDetails").children()) {
        V x = obj();
        set_num(x, "baseAmount", r.text("BaseAmount"));
        set_num(x, "percent", r.text("Percentage"));
        set_num(x, "amount", r.text("Amount"));
        set_str(x, "reason", r.text("Comment"));
        const Node ti = r.child("TaxItem");
        if (ti) {
            set_str(x, "taxCategory", ti.child("TaxPercent").attr("TaxCategoryCode"));
            set_num(x, "taxRate", ti.text("TaxPercent"));
        }
        push(r.name() == "Surcharge" ? ch : al, x);
    }
    set(inv, "allowances", al);
    set(inv, "charges", ch);
    V taxes = arr();
    for (const Node& t : root.at("Tax").children("TaxItem")) push(taxes, eb_tax(t));
    for (const Node& t : root.all("Tax/VAT/VATItem")) push(taxes, eb_tax(t));
    set(inv, "taxes", taxes);
    V totals = obj();
    // ebInterface führt die Nettosumme (BT-109) nicht immer: dann Summe der Steuerbemessungsgrundlagen
    std::string net = root.text("NetAmount");
    if (net.empty() && !taxes.items.empty()) {
        Decimal sum, b;
        bool all = true;
        for (const V& t : taxes.items) {
            if (d(&t, "base", b)) sum += b;
            else all = false;
        }
        if (all) net = sum.round(2).fixed(2);
    }
    set_num(totals, "net", net);
    set_num(totals, "gross", root.text("TotalGrossAmount"));
    set_num(totals, "prepaid", root.text("PrepaidAmount"));
    set_num(totals, "rounding", root.text("RoundingAmount"));
    std::string payable = root.text("PayableAmount");
    if (payable.empty()) payable = root.text("TotalGrossAmount");
    set_num(totals, "payable", payable);
    set(inv, "totals", totals);
    const Node pm = root.child("PaymentMethod");
    V pay = obj(), accounts = arr();
    for (const Node& acc : pm.all("UniversalBankTransaction/BeneficiaryAccount")) {
        V a = obj();
        set_str(a, "iban", acc.text("IBAN"));
        set_str(a, "bic", acc.text("BIC"));
        set_str(a, "name", acc.text("BankAccountOwner"));
        push(accounts, a);
    }
    if (!accounts.items.empty()) set_str(pay, "meansCode", "58");
    if (pm.child("DirectDebit")) set_str(pay, "meansCode", "59");  // ältere Versionen
    if (const Node sd = pm.child("SEPADirectDebit")) {
        set_str(pay, "meansCode", "59");
        V dd = obj();
        set_str(dd, "mandateId", sd.text("MandateReference"));
        set_str(dd, "creditorId", sd.text("CreditorID"));
        set_str(dd, "debitedIban", sd.text("IBAN"));
        if (!dd.members.empty()) set(pay, "directDebit", dd);
    }
    set(pay, "accounts", accounts);
    set_str(pay, "remittanceInformation", pm.text("UniversalBankTransaction/PaymentReference"));
    set_str(pay, "meansText", pm.text("Comment"));
    const Node pc = root.child("PaymentConditions");
    set_str(inv, "dueDate", pc.text("DueDate"));
    V discounts = arr();
    for (const Node& d : pc.children("Discount")) {
        V x = obj();
        set_str(x, "date", d.text("PaymentDate"));
        set_num(x, "percent", d.text("Percentage"));
        set_num(x, "baseAmount", d.text("BaseAmount"));
        set_num(x, "amount", d.text("Amount"));
        push(discounts, x);
    }
    set(pay, "discountTerms", discounts);
    set(inv, "payment", pay);
    set_str(inv, "paymentTerms", pc.text("Comment"));
    return inv;
}

}  // namespace

json::Value read(const std::string& xml) {
    const xr::Doc doc = xr::Doc::parse(xml, err::EInvoiceParse);
    const xr::Node root = doc.root();
    const std::string name = root.name(), ns = root.ns();
    V inv;
    if (name == "CrossIndustryInvoice") inv = read_cii(root);
    else if (name == "CrossIndustryDocument") inv = read_zugferd1(root);
    else if ((name == "Invoice" || name == "CreditNote") && ns.find("oasis") != std::string::npos) inv = read_ubl(root);
    else if (name == "Invoice" && ns.find("ebinterface") != std::string::npos) inv = read_ebinterface(root);
    else
        throw Error(err::EInvoiceProfile, "Keine bekannte E-Rechnung: <" + name + ">",
                    json::object({{"root", json::quote(name)}, {"namespace", json::quote(ns)}}));
    return inv;
}

}  // namespace gfm::biz::einv
