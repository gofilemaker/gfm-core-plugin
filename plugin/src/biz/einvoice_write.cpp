// gFM Core – E-Rechnung erzeugen (siehe einvoice.h): Modell → CII (XRechnung, ZUGFeRD/Factur-X MINIMUM … EXTENDED),
// UBL (XRechnung, Peppol BIS 3, EN 16931; Invoice bzw. CreditNote) und ebInterface 6.1.
//
// Reihenfolge der Elemente folgt den Schemata (CII D16B, UBL 2.1); Elemente, die ein Factur-X-Profil nicht kennt,
// werden je Profilstufe weggelassen. Beträge mit zwei Nachkommastellen, Preise und Mengen wie übergeben.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>

#include "biz/einvoice.h"
#include "biz/iban.h"
#include "biz/einvoice_model.h"
#include "biz/xml_writer.h"

namespace gfm::biz::einv {

namespace {

using namespace m;
using A = XmlWriter::Attrs;

const char* kXrSpec = "urn:cen.eu:en16931:2017#compliant#urn:xeinkauf.de:kosit:xrechnung_3.0";
const char* kPeppolSpec = "urn:cen.eu:en16931:2017#compliant#urn:fdc:peppol.eu:2017:poacc:billing:3.0";
const char* kPeppolProcess = "urn:fdc:peppol.eu:2017:poacc:billing:01:1.0";

enum class Syntax { CII, UBL, EB };
struct Format {
    std::string name;
    Syntax syntax = Syntax::CII;
    int level = 4;  // CII: 1 MINIMUM, 2 BASIC WL, 3 BASIC, 4 EN 16931, 5 EXTENDED
    bool xr = false, peppol = false;
    std::string spec, process;
};

Format format_info(const std::string& in) {
    std::string f = utf::to_lower_ascii(in);
    for (char& c : f)
        if (c == '_' || c == ' ') c = '-';
    if (f.rfind("factur-x", 0) == 0) f = "zugferd" + f.substr(8);
    if (f == "xrechnung") f = "xrechnung-cii";
    if (f == "zugferd" || f == "zugferd-comfort" || f == "zugferd-en-16931") f = "zugferd-en16931";
    if (f == "zugferd-basicwl") f = "zugferd-basic-wl";
    if (f == "peppol-bis" || f == "peppol-bis3") f = "peppol";
    Format r;
    r.name = f;
    if (f == "xrechnung-cii" || f == "zugferd-xrechnung") { r.xr = true; r.spec = kXrSpec; r.process = kPeppolProcess; }
    else if (f == "cii" || f == "zugferd-en16931") { r.spec = "urn:cen.eu:en16931:2017"; }
    else if (f == "zugferd-minimum") { r.level = 1; r.spec = "urn:factur-x.eu:1p0:minimum"; }
    else if (f == "zugferd-basic-wl") { r.level = 2; r.spec = "urn:factur-x.eu:1p0:basicwl"; }
    else if (f == "zugferd-basic") { r.level = 3; r.spec = "urn:cen.eu:en16931:2017#compliant#urn:factur-x.eu:1p0:basic"; }
    else if (f == "zugferd-extended") { r.level = 5; r.spec = "urn:cen.eu:en16931:2017#conformant#urn:factur-x.eu:1p0:extended"; }
    else if (f == "xrechnung-ubl") { r.syntax = Syntax::UBL; r.xr = true; r.spec = kXrSpec; r.process = kPeppolProcess; }
    else if (f == "peppol") { r.syntax = Syntax::UBL; r.peppol = true; r.spec = kPeppolSpec; r.process = kPeppolProcess; }
    else if (f == "ubl") { r.syntax = Syntax::UBL; r.spec = "urn:cen.eu:en16931:2017"; }
    else if (f == "ebinterface" || f == "ebinterface-6.1" || f == "ebinterface-61") { r.syntax = Syntax::EB; r.name = "ebinterface"; }
    else
        throw Error(err::EInvoiceFormat, "Unbekanntes Format: " + in + " (bekannt: " + formats_list() + ")",
                    json::object({{"format", json::quote(in)}}));
    return r;
}

// ---------------------------------------------------------------- Werte
std::string amount(const V* o, const std::string& path) {
    Decimal d;
    if (!m::d(o, path, d)) return {};
    return d.round(2).fixed(2);
}
std::string number_text(const V* o, const std::string& path) {
    Decimal d;
    if (!m::d(o, path, d)) return {};
    return d.trimmed().str();
}
std::string percent(const V* o, const std::string& path) {
    Decimal d;
    if (!m::d(o, path, d)) return {};
    return d.trimmed().str(2);
}
std::string d102(const std::string& iso) {
    std::string r;
    for (char c : iso)
        if (std::isdigit(static_cast<unsigned char>(c))) r += c;
    return r.substr(0, 8);
}
bool is_credit_note_type(const std::string& t) {
    return t == "381" || t == "396" || t == "81" || t == "83" || t == "532";
}
std::string address_line1(const V* a) {
    std::string l = s(a, "line1");
    if (!l.empty()) return l;
    l = s(a, "street");
    const std::string bn = s(a, "buildingNumber");
    if (!bn.empty()) l += (l.empty() ? "" : " ") + bn;
    return l;
}
const V* items(const V* o, const char* key) {
    static const V empty = arr();
    const V* a = jarr(o, key);
    return a ? a : &empty;
}

// Zahlungsbedingungen mit Skonto-Zeilen nach XRechnung (BR-DE-18): #SKONTO#TAGE=14#PROZENT=2.00#[BASISBETRAG=…#]⏎
std::string terms_text(const V* inv, bool skontoLines) {
    std::string t = s(inv, "paymentTerms");
    // bereits enthaltene #SKONTO#-Zeilen nicht doppelt schreiben; nach der letzten muss ein Zeilenende stehen
    if (t.find("#SKONTO#") != std::string::npos) {
        if (t.back() != '\n') t += "\n";
        return t;
    }
    if (!skontoLines) return t;
    std::string sk;
    for (const V& x : items(jobj(inv, "payment"), "discountTerms")->items) {
        Decimal days, pct;
        if (!m::d(&x, "days", days) || !m::d(&x, "percent", pct)) continue;
        sk += "#SKONTO#TAGE=" + days.round(0).str() + "#PROZENT=" + pct.round(2).fixed(2) + "#";
        Decimal base;
        if (m::d(&x, "baseAmount", base)) sk += "BASISBETRAG=" + base.round(2).fixed(2) + "#";
        sk += "\n";
    }
    if (sk.empty()) return t;
    return t.empty() ? sk : t + "\n" + sk;
}

// ---------------------------------------------------------------- CII
class Cii {
public:
    Cii(const V& inv, const Format& f, bool pretty) : inv_(inv), f_(f), w_(pretty), L_(f.level) {}

    std::string write() {
        cur_ = s(&inv_, "currency");
        w_.open("rsm:CrossIndustryInvoice",
                {{"xmlns:rsm", "urn:un:unece:uncefact:data:standard:CrossIndustryInvoice:100"},
                 {"xmlns:ram", "urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:100"},
                 {"xmlns:qdt", "urn:un:unece:uncefact:data:standard:QualifiedDataType:100"},
                 {"xmlns:udt", "urn:un:unece:uncefact:data:standard:UnqualifiedDataType:100"}});
        w_.open("rsm:ExchangedDocumentContext");
        std::string process = s(&inv_, "businessProcess");
        if (process.empty()) process = f_.process;
        if (!process.empty()) w_.open("ram:BusinessProcessSpecifiedDocumentContextParameter").leaf("ram:ID", process).close();
        w_.open("ram:GuidelineSpecifiedDocumentContextParameter").leaf("ram:ID", f_.spec).close();
        w_.close();
        w_.open("rsm:ExchangedDocument");
        w_.leaf("ram:ID", s(&inv_, "number"));
        w_.leaf("ram:TypeCode", s(&inv_, "typeCode"));
        date_time("ram:IssueDateTime", s(&inv_, "issueDate"));
        if (L_ >= 2)
            for (const V& n : items(&inv_, "notes")->items) {
                if (s(&n, "text").empty()) continue;
                w_.open("ram:IncludedNote");
                w_.leaf("ram:Content", s(&n, "text"));
                w_.opt("ram:SubjectCode", s(&n, "subjectCode"));
                w_.close();
            }
        w_.close();
        w_.open("rsm:SupplyChainTradeTransaction");
        if (L_ >= 3)
            for (const V& l : items(&inv_, "lines")->items) line(l);
        agreement();
        delivery();
        settlement();
        w_.close();
        w_.close();
        return w_.str();
    }

private:
    // Factur-X/ZUGFeRD prüfen GlobalID-Schemata gegen ISO 6523 (vierstellige ICD); XRechnung-eigene Schemata wie
    // XR01 wären dort Fehler (FX-SCH-A-…). XRechnung und reines CII schreiben sie unverändert.
    bool global_scheme_ok(const std::string& scheme) const {
        if (f_.xr || f_.name.rfind("zugferd", 0) != 0) return true;
        return scheme.size() == 4 && std::all_of(scheme.begin(), scheme.end(), [](char c) { return c >= '0' && c <= '9'; });
    }
    void date_time(const char* el, const std::string& iso, const char* inner = "udt:DateTimeString") {
        if (iso.empty()) return;
        w_.open(el).leaf(inner, d102(iso), {{"format", "102"}}).close();
    }
    void period(const V* p) {
        if (!p || (s(p, "start").empty() && s(p, "end").empty())) return;
        w_.open("ram:BillingSpecifiedPeriod");
        date_time("ram:StartDateTime", s(p, "start"));
        date_time("ram:EndDateTime", s(p, "end"));
        w_.close();
    }
    void address(const V* a, bool countryOnly = false) {
        if (!a) return;
        w_.open("ram:PostalTradeAddress");
        if (!countryOnly) {
            w_.opt("ram:PostcodeCode", s(a, "postcode"));
            w_.opt("ram:LineOne", address_line1(a));
            w_.opt("ram:LineTwo", s(a, "line2"));
            w_.opt("ram:LineThree", s(a, "line3"));
            w_.opt("ram:CityName", s(a, "city"));
        }
        w_.leaf("ram:CountryID", s(a, "country"));
        if (!countryOnly) w_.opt("ram:CountrySubDivisionName", s(a, "subdivision"));
        w_.close();
    }
    void party_ids(const V* p) {
        for (const V& i : items(p, "ids")->items) {
            const std::string id = s(&i, "id"), scheme = s(&i, "scheme");
            if (id.empty() || scheme == "SEPA") continue;
            if (scheme.empty() || !global_scheme_ok(scheme)) w_.leaf("ram:ID", id);
        }
        for (const V& i : items(p, "ids")->items) {
            const std::string id = s(&i, "id"), scheme = s(&i, "scheme");
            if (!id.empty() && !scheme.empty() && scheme != "SEPA" && global_scheme_ok(scheme))
                w_.leaf("ram:GlobalID", id, {{"schemeID", scheme}});
        }
    }
    void legal(const V* p) {
        const std::string id = s(p, "legalId.id"), trading = L_ >= 2 ? s(p, "tradingName") : "";
        if (id.empty() && trading.empty()) return;
        w_.open("ram:SpecifiedLegalOrganization");
        if (!id.empty()) {
            const std::string scheme = s(p, "legalId.scheme");
            w_.leaf("ram:ID", id, scheme.empty() ? A{} : A{{"schemeID", scheme}});
        }
        w_.opt("ram:TradingBusinessName", trading);
        w_.close();
    }
    void contact(const V* c) {
        if (!c || L_ < 4) return;
        w_.open("ram:DefinedTradeContact");
        w_.opt("ram:PersonName", s(c, "name"));
        w_.opt("ram:DepartmentName", s(c, "department"));
        if (!s(c, "phone").empty()) w_.open("ram:TelephoneUniversalCommunication").leaf("ram:CompleteNumber", s(c, "phone")).close();
        if (!s(c, "email").empty()) w_.open("ram:EmailURIUniversalCommunication").leaf("ram:URIID", s(c, "email")).close();
        w_.close();
    }
    void electronic(const V* p) {
        const std::string id = s(p, "electronicAddress.id");
        if (id.empty() || L_ < 2) return;
        w_.open("ram:URIUniversalCommunication").leaf("ram:URIID", id, {{"schemeID", s(p, "electronicAddress.scheme")}}).close();
    }
    void tax_regs(const V* p, bool withNumber) {
        if (!s(p, "vatId").empty())
            w_.open("ram:SpecifiedTaxRegistration").leaf("ram:ID", s(p, "vatId"), {{"schemeID", "VA"}}).close();
        if (withNumber && !s(p, "taxNumber").empty())
            w_.open("ram:SpecifiedTaxRegistration").leaf("ram:ID", s(p, "taxNumber"), {{"schemeID", "FC"}}).close();
    }
    void seller(const V* p) {
        w_.open("ram:SellerTradeParty");
        if (L_ >= 2) party_ids(p);
        w_.leaf("ram:Name", s(p, "name"));
        if (L_ >= 4) w_.opt("ram:Description", s(p, "legalInfo"));
        legal(p);
        contact(jobj(p, "contact"));
        address(jobj(p, "address"), L_ < 2);
        electronic(p);
        tax_regs(p, true);
        w_.close();
    }
    void buyer(const V* p) {
        w_.open("ram:BuyerTradeParty");
        if (L_ >= 2) party_ids(p);
        w_.leaf("ram:Name", s(p, "name"));
        legal(p);
        contact(jobj(p, "contact"));
        if (L_ >= 2) address(jobj(p, "address"));
        electronic(p);
        if (L_ >= 2) tax_regs(p, false);
        w_.close();
    }
    void tax(const char* el, const V* o, const char* catKey, const char* rateKey) {
        w_.open(el);
        w_.leaf("ram:TypeCode", "VAT");
        const std::string cat = s(o, catKey);
        w_.leaf("ram:CategoryCode", cat);
        if (cat != "O") w_.opt("ram:RateApplicablePercent", percent(o, rateKey));
        w_.close();
    }
    void allowance_charge(const V& a, bool charge, bool withTax) {
        w_.open("ram:SpecifiedTradeAllowanceCharge");
        w_.open("ram:ChargeIndicator").leaf("udt:Indicator", charge ? "true" : "false").close();
        w_.opt("ram:CalculationPercent", percent(&a, "percent"));
        w_.opt("ram:BasisAmount", amount(&a, "baseAmount"));
        w_.leaf("ram:ActualAmount", amount(&a, "amount"));
        w_.opt("ram:ReasonCode", s(&a, "reasonCode"));
        w_.opt("ram:Reason", s(&a, "reason"));
        if (withTax) tax("ram:CategoryTradeTax", &a, "taxCategory", "taxRate");
        w_.close();
    }
    // EXTENDED (ZUGFeRD 2.6): weitere Brutto- bzw. Nettopreise mit Preisart (AAK neuer, AAL alter Preis) nach dem
    // maßgeblichen Preis ohne Preisart; Preise inklusive USt werden bewusst nicht geschrieben (GFM-FX-INCLVAT)
    void price_variants(const V& l, const char* kind, const std::string& unit) {
        for (const V& v : items(&l, "priceVariants")->items) {
            if (s(&v, "kind") != kind) continue;
            w_.open(std::string(kind) == "gross" ? "ram:GrossPriceProductTradePrice" : "ram:NetPriceProductTradePrice");
            w_.leaf("ram:TypeCode", s(&v, "typeCode"));
            w_.leaf("ram:ChargeAmount", number_text(&v, "amount"));
            const std::string bq = number_text(&v, "baseQuantity");
            if (!bq.empty()) w_.leaf("ram:BasisQuantity", bq, {{"unitCode", s(&v, "baseUnit").empty() ? unit : s(&v, "baseUnit")}});
            w_.close();
        }
    }
    void line(const V& l) {
        w_.open("ram:IncludedSupplyChainTradeLineItem");
        w_.open("ram:AssociatedDocumentLineDocument");
        w_.leaf("ram:LineID", s(&l, "id"));
        if (!s(&l, "note").empty()) w_.open("ram:IncludedNote").leaf("ram:Content", s(&l, "note")).close();
        w_.close();
        w_.open("ram:SpecifiedTradeProduct");
        if (!s(&l, "standardId.id").empty() && global_scheme_ok(s(&l, "standardId.scheme")))
            w_.leaf("ram:GlobalID", s(&l, "standardId.id"), {{"schemeID", s(&l, "standardId.scheme")}});
        if (L_ >= 4) {
            w_.opt("ram:SellerAssignedID", s(&l, "sellerItemId"));
            w_.opt("ram:BuyerAssignedID", s(&l, "buyerItemId"));
        }
        w_.leaf("ram:Name", s(&l, "name"));
        if (L_ >= 4) {
            w_.opt("ram:Description", s(&l, "description"));
            for (const V& a : items(&l, "attributes")->items) {
                w_.open("ram:ApplicableProductCharacteristic");
                w_.leaf("ram:Description", s(&a, "name"));
                w_.leaf("ram:Value", s(&a, "value"));
                w_.close();
            }
            for (const V& c : items(&l, "classifications")->items) {
                A at{{"listID", s(&c, "scheme")}};
                if (!s(&c, "version").empty()) at.emplace_back("listVersionID", s(&c, "version"));
                w_.open("ram:DesignatedProductClassification").leaf("ram:ClassCode", s(&c, "id"), at).close();
            }
            if (!s(&l, "originCountry").empty())
                w_.open("ram:OriginTradeCountry").leaf("ram:ID", s(&l, "originCountry")).close();
        }
        w_.close();
        w_.open("ram:SpecifiedLineTradeAgreement");
        if (L_ >= 4 && !s(&l, "orderLineReference").empty())
            w_.open("ram:BuyerOrderReferencedDocument").leaf("ram:LineID", s(&l, "orderLineReference")).close();
        const std::string baseQty = number_text(&l, "priceBaseQuantity");
        const std::string baseUnit = s(&l, "priceBaseUnit").empty() ? s(&l, "unit") : s(&l, "priceBaseUnit");
        if (!s(&l, "grossPrice").empty()) {
            w_.open("ram:GrossPriceProductTradePrice");
            w_.leaf("ram:ChargeAmount", number_text(&l, "grossPrice"));
            if (!baseQty.empty()) w_.leaf("ram:BasisQuantity", baseQty, {{"unitCode", baseUnit}});
            if (!s(&l, "priceDiscount").empty()) {
                w_.open("ram:AppliedTradeAllowanceCharge");
                w_.open("ram:ChargeIndicator").leaf("udt:Indicator", "false").close();
                w_.leaf("ram:ActualAmount", number_text(&l, "priceDiscount"));
                w_.close();
            }
            w_.close();
        }
        if (L_ >= 5) price_variants(l, "gross", baseUnit);
        w_.open("ram:NetPriceProductTradePrice");
        w_.leaf("ram:ChargeAmount", number_text(&l, "price"));
        if (!baseQty.empty()) w_.leaf("ram:BasisQuantity", baseQty, {{"unitCode", baseUnit}});
        w_.close();
        if (L_ >= 5) {
            price_variants(l, "net", baseUnit);
            // EXTENDED (ZUGFeRD 2.6): effektiver Nettopreis, letztes Element der Positionsvereinbarung
            if (!s(&l, "effectivePrice").empty())
                w_.open("ram:EffectiveNetProductTradePrice").leaf("ram:ChargeAmount", number_text(&l, "effectivePrice")).close();
        }
        w_.close();
        w_.open("ram:SpecifiedLineTradeDelivery");
        w_.leaf("ram:BilledQuantity", number_text(&l, "quantity"), {{"unitCode", s(&l, "unit")}});
        w_.close();
        w_.open("ram:SpecifiedLineTradeSettlement");
        tax("ram:ApplicableTradeTax", &l, "taxCategory", "taxRate");
        period(jobj(&l, "period"));
        for (const V& a : items(&l, "allowances")->items) allowance_charge(a, false, false);
        for (const V& a : items(&l, "charges")->items) allowance_charge(a, true, false);
        w_.open("ram:SpecifiedTradeSettlementLineMonetarySummation").leaf("ram:LineTotalAmount", amount(&l, "net")).close();
        if (L_ >= 4 && !s(&l, "objectId.id").empty()) {
            w_.open("ram:AdditionalReferencedDocument");
            w_.leaf("ram:IssuerAssignedID", s(&l, "objectId.id"));
            w_.leaf("ram:TypeCode", "130");
            w_.opt("ram:ReferenceTypeCode", s(&l, "objectId.scheme"));
            w_.close();
        }
        if (L_ >= 4 && !s(&l, "accountingReference").empty())
            w_.open("ram:ReceivableSpecifiedTradeAccountingAccount").leaf("ram:ID", s(&l, "accountingReference")).close();
        w_.close();
        w_.close();
    }
    void doc_ref(const char* el, const std::string& id) {
        if (!id.empty()) w_.open(el).leaf("ram:IssuerAssignedID", id).close();
    }
    void agreement() {
        w_.open("ram:ApplicableHeaderTradeAgreement");
        w_.opt("ram:BuyerReference", s(&inv_, "buyerReference"));
        seller(jobj(&inv_, "seller"));
        buyer(jobj(&inv_, "buyer"));
        if (L_ >= 2) {
            const V* r = jobj(&inv_, "taxRepresentative");
            if (r && !s(r, "name").empty()) {
                w_.open("ram:SellerTaxRepresentativeTradeParty");
                w_.leaf("ram:Name", s(r, "name"));
                address(jobj(r, "address"));
                tax_regs(r, false);
                w_.close();
            }
        }
        if (L_ >= 4) doc_ref("ram:SellerOrderReferencedDocument", s(&inv_, "salesOrderReference"));
        doc_ref("ram:BuyerOrderReferencedDocument", s(&inv_, "orderReference"));
        if (L_ >= 2) doc_ref("ram:ContractReferencedDocument", s(&inv_, "contractReference"));
        if (L_ >= 4) {
            for (const V& a : items(&inv_, "attachments")->items) {
                w_.open("ram:AdditionalReferencedDocument");
                w_.leaf("ram:IssuerAssignedID", s(&a, "id"));
                w_.opt("ram:URIID", s(&a, "uri"));
                w_.leaf("ram:TypeCode", s(&a, "typeCode").empty() ? "916" : s(&a, "typeCode"));
                w_.opt("ram:Name", s(&a, "description"));
                if (!s(&a, "content").empty())
                    w_.leaf("ram:AttachmentBinaryObject", s(&a, "content"),
                            {{"mimeCode", s(&a, "mimeType")}, {"filename", s(&a, "filename")}});
                w_.close();
            }
            if (!s(&inv_, "tenderReference").empty()) {
                w_.open("ram:AdditionalReferencedDocument");
                w_.leaf("ram:IssuerAssignedID", s(&inv_, "tenderReference"));
                w_.leaf("ram:TypeCode", "50");
                w_.close();
            }
            if (!s(&inv_, "objectReference.id").empty()) {
                w_.open("ram:AdditionalReferencedDocument");
                w_.leaf("ram:IssuerAssignedID", s(&inv_, "objectReference.id"));
                w_.leaf("ram:TypeCode", "130");
                w_.opt("ram:ReferenceTypeCode", s(&inv_, "objectReference.scheme"));
                w_.close();
            }
            if (!s(&inv_, "projectReference").empty()) {
                w_.open("ram:SpecifiedProcuringProject");
                w_.leaf("ram:ID", s(&inv_, "projectReference"));
                w_.leaf("ram:Name", s(&inv_, "projectName").empty() ? "Project reference" : s(&inv_, "projectName"));
                w_.close();
            }
        }
        w_.close();
    }
    void delivery() {
        w_.open("ram:ApplicableHeaderTradeDelivery");
        if (L_ >= 2) {
            const V* d = jobj(&inv_, "delivery");
            const V* a = jobj(d, "address");
            const std::string locId = s(d, "locationId.id"), name = s(d, "name");
            if (a || !locId.empty() || !name.empty()) {
                w_.open("ram:ShipToTradeParty");
                if (!locId.empty()) {
                    const std::string scheme = s(d, "locationId.scheme");
                    if (scheme.empty() || !global_scheme_ok(scheme)) w_.leaf("ram:ID", locId);
                    else w_.leaf("ram:GlobalID", locId, {{"schemeID", scheme}});
                }
                w_.opt("ram:Name", name);
                address(a);
                w_.close();
            }
            if (!s(d, "date").empty()) {
                w_.open("ram:ActualDeliverySupplyChainEvent");
                date_time("ram:OccurrenceDateTime", s(d, "date"));
                w_.close();
            }
            doc_ref("ram:DespatchAdviceReferencedDocument", s(&inv_, "despatchAdviceReference"));
            if (L_ >= 4) doc_ref("ram:ReceivingAdviceReferencedDocument", s(&inv_, "receivingAdviceReference"));
        }
        w_.close();
    }
    void settlement() {
        const V* pay = jobj(&inv_, "payment");
        w_.open("ram:ApplicableHeaderTradeSettlement");
        if (L_ >= 2) {
            w_.opt("ram:CreditorReferenceID", s(pay, "directDebit.creditorId"));
            w_.opt("ram:PaymentReference", s(pay, "remittanceInformation"));
            w_.opt("ram:TaxCurrencyCode", s(&inv_, "taxCurrency"));
        }
        w_.leaf("ram:InvoiceCurrencyCode", cur_);
        if (L_ >= 2) {
            const V* p = jobj(&inv_, "payee");
            if (p && !s(p, "name").empty()) {
                w_.open("ram:PayeeTradeParty");
                party_ids(p);
                w_.leaf("ram:Name", s(p, "name"));
                if (!s(p, "legalId.id").empty()) {
                    const std::string scheme = s(p, "legalId.scheme");
                    w_.open("ram:SpecifiedLegalOrganization")
                        .leaf("ram:ID", s(p, "legalId.id"), scheme.empty() ? A{} : A{{"schemeID", scheme}})
                        .close();
                }
                w_.close();
            }
            payment_means(pay);
            bool firstTax = true;
            for (const V& t : items(&inv_, "taxes")->items) {
                const std::string cat = s(&t, "category");
                w_.open("ram:ApplicableTradeTax");
                w_.leaf("ram:CalculatedAmount", amount(&t, "amount"));
                w_.leaf("ram:TypeCode", "VAT");
                w_.opt("ram:ExemptionReason", s(&t, "exemptionReason"));
                w_.leaf("ram:BasisAmount", amount(&t, "base"));
                w_.leaf("ram:CategoryCode", cat);
                w_.opt("ram:ExemptionReasonCode", s(&t, "exemptionReasonCode"));
                // BT-7/BT-8 nur einmal (CII-SR-461/462); BT-7 gibt es erst ab EN 16931 (BASIC/BASIC WL-XSD)
                if (firstTax && L_ >= 4 && !s(&inv_, "taxPointDate").empty())
                    w_.open("ram:TaxPointDate").leaf("udt:DateString", d102(s(&inv_, "taxPointDate")), {{"format", "102"}}).close();
                if (firstTax) w_.opt("ram:DueDateTypeCode", s(&inv_, "taxPointDateCode"));
                // Satz in der Aufschlüsselung immer, bei O mit 0 (XRechnung BR-DE-14)
                w_.leaf("ram:RateApplicablePercent", percent(&t, "rate").empty() ? "0" : percent(&t, "rate"));
                w_.close();
                firstTax = false;
            }
            period(jobj(&inv_, "period"));
            for (const V& a : items(&inv_, "allowances")->items) allowance_charge(a, false, true);
            for (const V& a : items(&inv_, "charges")->items) allowance_charge(a, true, true);
            const std::string due = s(&inv_, "dueDate"), mandate = s(pay, "directDebit.mandateId");
            const V* discounts = items(pay, "discountTerms");
            std::string terms = terms_text(&inv_, L_ < 5);
            // EXTENDED: Skonto strukturiert; die #SKONTO#-Zeilen nur, wenn sonst weder Text noch Fälligkeit da wäre (BR-CO-25)
            if (L_ >= 5 && terms.empty() && due.empty()) terms = terms_text(&inv_, true);
            auto discount = [&](const V& x) {
                w_.open("ram:ApplicableTradePaymentDiscountTerms");
                if (!s(&x, "days").empty()) w_.leaf("ram:BasisPeriodMeasure", number_text(&x, "days"), {{"unitCode", "DAY"}});
                w_.opt("ram:BasisAmount", amount(&x, "baseAmount"));
                w_.opt("ram:CalculationPercent", percent(&x, "percent"));
                w_.opt("ram:ActualDiscountAmount", amount(&x, "amount"));
                w_.close();
            };
            const bool structured = L_ >= 5 && !discounts->items.empty();
            if (!terms.empty() || !due.empty() || !mandate.empty() || structured) {
                w_.open("ram:SpecifiedTradePaymentTerms");
                w_.opt("ram:Description", terms);
                date_time("ram:DueDateDateTime", due);
                w_.opt("ram:DirectDebitMandateID", mandate);
                if (structured) discount(discounts->items[0]);
                w_.close();
                for (size_t k = 1; structured && k < discounts->items.size(); ++k) {
                    w_.open("ram:SpecifiedTradePaymentTerms");
                    discount(discounts->items[k]);
                    w_.close();
                }
            }
        }
        const V* t = jobj(&inv_, "totals");
        w_.open("ram:SpecifiedTradeSettlementHeaderMonetarySummation");
        if (L_ >= 2) {
            w_.leaf("ram:LineTotalAmount", amount(t, "lineNet"));
            w_.opt("ram:ChargeTotalAmount", amount(t, "charges"));
            w_.opt("ram:AllowanceTotalAmount", amount(t, "allowances"));
        }
        w_.leaf("ram:TaxBasisTotalAmount", amount(t, "net"));
        w_.leaf("ram:TaxTotalAmount", amount(t, "tax"), {{"currencyID", cur_}});
        const std::string taxCur = s(&inv_, "taxCurrency");
        if (L_ >= 2 && !taxCur.empty() && taxCur != cur_ && !amount(t, "taxInTaxCurrency").empty())
            w_.leaf("ram:TaxTotalAmount", amount(t, "taxInTaxCurrency"), {{"currencyID", taxCur}});
        if (L_ >= 4) w_.opt("ram:RoundingAmount", amount(t, "rounding"));
        w_.leaf("ram:GrandTotalAmount", amount(t, "gross"));
        if (L_ >= 2) w_.opt("ram:TotalPrepaidAmount", amount(t, "prepaid"));
        w_.leaf("ram:DuePayableAmount", amount(t, "payable"));
        w_.close();
        if (L_ >= 2) {
            // CII D16B kennt nur eine vorherige Rechnung (UBL beliebig viele); check() warnt bei mehreren
            for (const V& p : items(&inv_, "precedingInvoices")->items) {
                w_.open("ram:InvoiceReferencedDocument");
                w_.leaf("ram:IssuerAssignedID", s(&p, "number"));
                date_time("ram:FormattedIssueDateTime", s(&p, "date"), "qdt:DateTimeString");
                w_.close();
                break;
            }
            if (!s(&inv_, "buyerAccountingReference").empty())
                w_.open("ram:ReceivableSpecifiedTradeAccountingAccount").leaf("ram:ID", s(&inv_, "buyerAccountingReference")).close();
        }
        w_.close();
    }
    void payment_means(const V* pay) {
        if (!pay) return;
        const std::string code = s(pay, "meansCode");
        if (code.empty()) return;
        const V* accounts = items(pay, "accounts");
        const std::string debited = s(pay, "directDebit.debitedIban");
        const size_t n = accounts->items.empty() ? 1 : accounts->items.size();
        for (size_t i = 0; i < n; ++i) {
            const V* acc = accounts->items.empty() ? nullptr : &accounts->items[i];
            w_.open("ram:SpecifiedTradeSettlementPaymentMeans");
            w_.leaf("ram:TypeCode", code);
            if (L_ >= 4) w_.opt("ram:Information", s(pay, "meansText"));
            if (L_ >= 4 && i == 0 && !s(pay, "card.number").empty()) {
                w_.open("ram:ApplicableTradeSettlementFinancialCard");
                w_.leaf("ram:ID", s(pay, "card.number"));
                w_.opt("ram:CardholderName", s(pay, "card.holder"));
                w_.close();
            }
            if (i == 0 && !debited.empty())
                w_.open("ram:PayerPartyDebtorFinancialAccount").leaf("ram:IBANID", debited).close();
            if (acc) {
                w_.open("ram:PayeePartyCreditorFinancialAccount");
                w_.opt("ram:IBANID", s(acc, "iban"));
                if (L_ >= 4) w_.opt("ram:AccountName", s(acc, "name"));
                if (s(acc, "iban").empty()) w_.opt("ram:ProprietaryID", s(acc, "accountId"));
                w_.close();
                if (L_ >= 4 && !s(acc, "bic").empty())
                    w_.open("ram:PayeeSpecifiedCreditorFinancialInstitution").leaf("ram:BICID", s(acc, "bic")).close();
            }
            w_.close();
        }
    }

    const V& inv_;
    const Format& f_;
    XmlWriter w_;
    int L_;
    std::string cur_;
};

// ---------------------------------------------------------------- UBL
class Ubl {
public:
    Ubl(const V& inv, const Format& f, bool pretty) : inv_(inv), f_(f), w_(pretty) {}

    std::string write() {
        cur_ = s(&inv_, "currency");
        credit_ = is_credit_note_type(s(&inv_, "typeCode"));
        const std::string root = credit_ ? "CreditNote" : "Invoice";
        w_.open(root, {{"xmlns", "urn:oasis:names:specification:ubl:schema:xsd:" + root + "-2"},
                       {"xmlns:cac", "urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2"},
                       {"xmlns:cbc", "urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2"}});
        w_.leaf("cbc:CustomizationID", f_.spec);
        std::string process = s(&inv_, "businessProcess");
        if (process.empty()) process = f_.process;
        w_.opt("cbc:ProfileID", process);
        w_.leaf("cbc:ID", s(&inv_, "number"));
        w_.leaf("cbc:IssueDate", s(&inv_, "issueDate"));
        if (!credit_) w_.opt("cbc:DueDate", s(&inv_, "dueDate"));
        if (credit_) w_.opt("cbc:TaxPointDate", s(&inv_, "taxPointDate"));
        w_.leaf(credit_ ? "cbc:CreditNoteTypeCode" : "cbc:InvoiceTypeCode", s(&inv_, "typeCode"));
        notes();
        if (!credit_) w_.opt("cbc:TaxPointDate", s(&inv_, "taxPointDate"));
        w_.leaf("cbc:DocumentCurrencyCode", cur_);
        w_.opt("cbc:TaxCurrencyCode", s(&inv_, "taxCurrency"));
        w_.opt("cbc:AccountingCost", s(&inv_, "buyerAccountingReference"));
        w_.opt("cbc:BuyerReference", s(&inv_, "buyerReference"));
        invoice_period(jobj(&inv_, "period"), s(&inv_, "taxPointDateCode"));
        if (!s(&inv_, "orderReference").empty() || !s(&inv_, "salesOrderReference").empty()) {
            w_.open("cac:OrderReference");
            // ID ist im Schema Pflicht; ohne Bestellnummer schreibt EN 16931 "NA"
            w_.leaf("cbc:ID", s(&inv_, "orderReference").empty() ? "NA" : s(&inv_, "orderReference"));
            w_.opt("cbc:SalesOrderID", s(&inv_, "salesOrderReference"));
            w_.close();
        }
        for (const V& p : items(&inv_, "precedingInvoices")->items) {
            w_.open("cac:BillingReference").open("cac:InvoiceDocumentReference");
            w_.leaf("cbc:ID", s(&p, "number"));
            w_.opt("cbc:IssueDate", s(&p, "date"));
            w_.close().close();
        }
        ref("cac:DespatchDocumentReference", s(&inv_, "despatchAdviceReference"));
        ref("cac:ReceiptDocumentReference", s(&inv_, "receivingAdviceReference"));
        if (!credit_) ref("cac:OriginatorDocumentReference", s(&inv_, "tenderReference"));
        ref("cac:ContractDocumentReference", s(&inv_, "contractReference"));
        if (!s(&inv_, "objectReference.id").empty()) {
            w_.open("cac:AdditionalDocumentReference");
            const std::string scheme = s(&inv_, "objectReference.scheme");
            w_.leaf("cbc:ID", s(&inv_, "objectReference.id"), scheme.empty() ? A{} : A{{"schemeID", scheme}});
            w_.leaf("cbc:DocumentTypeCode", "130");
            w_.close();
        }
        if (credit_ && !s(&inv_, "projectReference").empty()) {
            w_.open("cac:AdditionalDocumentReference");
            w_.leaf("cbc:ID", s(&inv_, "projectReference"));
            w_.leaf("cbc:DocumentTypeCode", "50");
            w_.close();
        }
        for (const V& a : items(&inv_, "attachments")->items) {
            w_.open("cac:AdditionalDocumentReference");
            w_.leaf("cbc:ID", s(&a, "id"));
            w_.opt("cbc:DocumentDescription", s(&a, "description"));
            if (!s(&a, "content").empty() || !s(&a, "uri").empty()) {
                w_.open("cac:Attachment");
                if (!s(&a, "content").empty())
                    w_.leaf("cbc:EmbeddedDocumentBinaryObject", s(&a, "content"),
                            {{"mimeCode", s(&a, "mimeType")}, {"filename", s(&a, "filename")}});
                if (!s(&a, "uri").empty()) w_.open("cac:ExternalReference").leaf("cbc:URI", s(&a, "uri")).close();
                w_.close();
            }
            w_.close();
        }
        if (credit_) ref("cac:OriginatorDocumentReference", s(&inv_, "tenderReference"));
        if (!credit_ && !s(&inv_, "projectReference").empty())
            w_.open("cac:ProjectReference").leaf("cbc:ID", s(&inv_, "projectReference")).close();
        const V* pay = jobj(&inv_, "payment");
        const std::string creditorId = s(pay, "directDebit.creditorId");
        const V* payee = jobj(&inv_, "payee");
        const bool payeeParty = payee && !s(payee, "name").empty();
        w_.open("cac:AccountingSupplierParty");
        party(jobj(&inv_, "seller"), true, payeeParty ? "" : creditorId);
        w_.close();
        w_.open("cac:AccountingCustomerParty");
        party(jobj(&inv_, "buyer"), false, "");
        w_.close();
        if (payeeParty) {
            w_.open("cac:PayeeParty");
            for (const V& i : items(payee, "ids")->items) id_element("cac:PartyIdentification", &i);
            if (!creditorId.empty())
                w_.open("cac:PartyIdentification").leaf("cbc:ID", creditorId, {{"schemeID", "SEPA"}}).close();
            w_.open("cac:PartyName").leaf("cbc:Name", s(payee, "name")).close();
            if (!s(payee, "legalId.id").empty()) {
                const std::string scheme = s(payee, "legalId.scheme");
                w_.open("cac:PartyLegalEntity")
                    .leaf("cbc:CompanyID", s(payee, "legalId.id"), scheme.empty() ? A{} : A{{"schemeID", scheme}})
                    .close();
            }
            w_.close();
        }
        const V* rep = jobj(&inv_, "taxRepresentative");
        if (rep && !s(rep, "name").empty()) {
            w_.open("cac:TaxRepresentativeParty");
            w_.open("cac:PartyName").leaf("cbc:Name", s(rep, "name")).close();
            postal(jobj(rep, "address"));
            w_.open("cac:PartyTaxScheme").leaf("cbc:CompanyID", s(rep, "vatId"));
            w_.open("cac:TaxScheme").leaf("cbc:ID", "VAT").close().close();
            w_.close();
        }
        delivery();
        payment_means(pay);
        const std::string terms = terms_text(&inv_, f_.xr);
        if (!terms.empty()) w_.open("cac:PaymentTerms").leaf("cbc:Note", terms).close();
        for (const V& x : items(&inv_, "thirdPartyPayments")->items) {  // XRechnung-Extension BG-DEX-09
            w_.open("cac:PrepaidPayment");
            w_.leaf("cbc:ID", s(&x, "id"));
            money("cbc:PaidAmount", amount(&x, "amount"));
            w_.opt("cbc:InstructionID", s(&x, "description"));
            w_.close();
        }
        for (const V& a : items(&inv_, "allowances")->items) allowance_charge(a, false, true);
        for (const V& a : items(&inv_, "charges")->items) allowance_charge(a, true, true);
        const V* t = jobj(&inv_, "totals");
        w_.open("cac:TaxTotal");
        w_.leaf("cbc:TaxAmount", amount(t, "tax"), {{"currencyID", cur_}});
        for (const V& x : items(&inv_, "taxes")->items) {
            w_.open("cac:TaxSubtotal");
            w_.leaf("cbc:TaxableAmount", amount(&x, "base"), {{"currencyID", cur_}});
            w_.leaf("cbc:TaxAmount", amount(&x, "amount"), {{"currencyID", cur_}});
            tax_category("cac:TaxCategory", &x, "category", "rate", true);
            w_.close();
        }
        w_.close();
        const std::string taxCur = s(&inv_, "taxCurrency");
        if (!taxCur.empty() && taxCur != cur_ && !amount(t, "taxInTaxCurrency").empty())
            w_.open("cac:TaxTotal").leaf("cbc:TaxAmount", amount(t, "taxInTaxCurrency"), {{"currencyID", taxCur}}).close();
        w_.open("cac:LegalMonetaryTotal");
        money("cbc:LineExtensionAmount", amount(t, "lineNet"));
        money("cbc:TaxExclusiveAmount", amount(t, "net"));
        money("cbc:TaxInclusiveAmount", amount(t, "gross"));
        money("cbc:AllowanceTotalAmount", amount(t, "allowances"));
        money("cbc:ChargeTotalAmount", amount(t, "charges"));
        money("cbc:PrepaidAmount", amount(t, "prepaid"));
        money("cbc:PayableRoundingAmount", amount(t, "rounding"));
        money("cbc:PayableAmount", amount(t, "payable"));
        w_.close();
        for (const V& l : items(&inv_, "lines")->items) line(l);
        w_.close();
        return w_.str();
    }

private:
    void money(const char* el, const std::string& v) {
        if (!v.empty()) w_.leaf(el, v, {{"currencyID", cur_}});
    }
    void ref(const char* el, const std::string& id) {
        if (!id.empty()) w_.open(el).leaf("cbc:ID", id).close();
    }
    void id_element(const char* el, const V* i) {
        const std::string id = s(i, "id"), scheme = s(i, "scheme");
        if (id.empty() || scheme == "SEPA") return;
        w_.open(el).leaf("cbc:ID", id, scheme.empty() ? A{} : A{{"schemeID", scheme}}).close();
    }
    void notes() {
        std::vector<std::string> list;
        for (const V& n : items(&inv_, "notes")->items) {
            const std::string text = s(&n, "text"), code = s(&n, "subjectCode");
            if (text.empty()) continue;
            list.push_back(code.empty() || f_.peppol ? text : "#" + code + "#" + text);
        }
        if (f_.peppol && list.size() > 1) {  // Peppol: höchstens eine Bemerkung (PEPPOL-EN16931-R002)
            std::string joined;
            for (const std::string& x : list) joined += (joined.empty() ? "" : "\n") + x;
            list = {joined};
        }
        for (const std::string& x : list) w_.leaf("cbc:Note", x);
    }
    void invoice_period(const V* p, const std::string& code) {
        const std::string a = s(p, "start"), b = s(p, "end");
        if (a.empty() && b.empty() && code.empty()) return;
        w_.open("cac:InvoicePeriod");
        w_.opt("cbc:StartDate", a);
        w_.opt("cbc:EndDate", b);
        w_.opt("cbc:DescriptionCode", code);
        w_.close();
    }
    void postal(const V* a, const char* el = "cac:PostalAddress") {
        if (!a) return;
        w_.open(el);
        w_.opt("cbc:StreetName", address_line1(a));
        w_.opt("cbc:AdditionalStreetName", s(a, "line2"));
        w_.opt("cbc:CityName", s(a, "city"));
        w_.opt("cbc:PostalZone", s(a, "postcode"));
        w_.opt("cbc:CountrySubentity", s(a, "subdivision"));
        if (!s(a, "line3").empty()) w_.open("cac:AddressLine").leaf("cbc:Line", s(a, "line3")).close();
        w_.open("cac:Country").leaf("cbc:IdentificationCode", s(a, "country")).close();
        w_.close();
    }
    void party(const V* p, bool seller, const std::string& creditorId) {
        w_.open("cac:Party");
        if (!s(p, "electronicAddress.id").empty())
            w_.leaf("cbc:EndpointID", s(p, "electronicAddress.id"), {{"schemeID", s(p, "electronicAddress.scheme")}});
        for (const V& i : items(p, "ids")->items) id_element("cac:PartyIdentification", &i);
        if (!creditorId.empty())
            w_.open("cac:PartyIdentification").leaf("cbc:ID", creditorId, {{"schemeID", "SEPA"}}).close();
        if (!s(p, "tradingName").empty()) w_.open("cac:PartyName").leaf("cbc:Name", s(p, "tradingName")).close();
        postal(jobj(p, "address"));
        if (!s(p, "vatId").empty()) {
            w_.open("cac:PartyTaxScheme").leaf("cbc:CompanyID", s(p, "vatId"));
            w_.open("cac:TaxScheme").leaf("cbc:ID", "VAT").close().close();
        }
        if (seller && !s(p, "taxNumber").empty()) {
            w_.open("cac:PartyTaxScheme").leaf("cbc:CompanyID", s(p, "taxNumber"));
            w_.open("cac:TaxScheme").leaf("cbc:ID", "FC").close().close();
        }
        w_.open("cac:PartyLegalEntity");
        w_.leaf("cbc:RegistrationName", s(p, "name"));
        if (!s(p, "legalId.id").empty()) {
            const std::string scheme = s(p, "legalId.scheme");
            w_.leaf("cbc:CompanyID", s(p, "legalId.id"), scheme.empty() ? A{} : A{{"schemeID", scheme}});
        }
        if (seller) w_.opt("cbc:CompanyLegalForm", s(p, "legalInfo"));
        w_.close();
        const V* c = jobj(p, "contact");
        if (c && (!s(c, "name").empty() || !s(c, "phone").empty() || !s(c, "email").empty())) {
            w_.open("cac:Contact");
            w_.opt("cbc:Name", s(c, "name"));
            w_.opt("cbc:Telephone", s(c, "phone"));
            w_.opt("cbc:ElectronicMail", s(c, "email"));
            w_.close();
        }
        w_.close();
    }
    void delivery() {
        const V* d = jobj(&inv_, "delivery");
        if (!d) return;
        const std::string date = s(d, "date"), locId = s(d, "locationId.id"), name = s(d, "name");
        const V* a = jobj(d, "address");
        if (date.empty() && locId.empty() && name.empty() && !a) return;
        w_.open("cac:Delivery");
        w_.opt("cbc:ActualDeliveryDate", date);
        if (!locId.empty() || a) {
            w_.open("cac:DeliveryLocation");
            if (!locId.empty()) {
                const std::string scheme = s(d, "locationId.scheme");
                w_.leaf("cbc:ID", locId, scheme.empty() ? A{} : A{{"schemeID", scheme}});
            }
            postal(a, "cac:Address");
            w_.close();
        }
        if (!name.empty()) w_.open("cac:DeliveryParty").open("cac:PartyName").leaf("cbc:Name", name).close().close();
        w_.close();
    }
    void payment_means(const V* pay) {
        if (!pay || s(pay, "meansCode").empty()) return;
        const V* accounts = items(pay, "accounts");
        const size_t n = accounts->items.empty() ? 1 : accounts->items.size();
        for (size_t i = 0; i < n; ++i) {
            const V* acc = accounts->items.empty() ? nullptr : &accounts->items[i];
            w_.open("cac:PaymentMeans");
            const std::string text = i == 0 ? s(pay, "meansText") : "";  // höchstens einmal (UBL-SR-46)
            w_.leaf("cbc:PaymentMeansCode", s(pay, "meansCode"), text.empty() ? A{} : A{{"name", text}});
            if (credit_ && i == 0) w_.opt("cbc:PaymentDueDate", s(&inv_, "dueDate"));
            if (i == 0) w_.opt("cbc:PaymentID", s(pay, "remittanceInformation"));
            if (i == 0 && !s(pay, "card.number").empty()) {
                w_.open("cac:CardAccount");
                w_.leaf("cbc:PrimaryAccountNumberID", s(pay, "card.number"));
                w_.leaf("cbc:NetworkID", s(pay, "card.network").empty() ? "NA" : s(pay, "card.network"));
                w_.opt("cbc:HolderName", s(pay, "card.holder"));
                w_.close();
            }
            if (acc) {
                w_.open("cac:PayeeFinancialAccount");
                w_.leaf("cbc:ID", s(acc, "iban").empty() ? s(acc, "accountId") : s(acc, "iban"));
                w_.opt("cbc:Name", s(acc, "name"));
                if (!s(acc, "bic").empty()) w_.open("cac:FinancialInstitutionBranch").leaf("cbc:ID", s(acc, "bic")).close();
                w_.close();
            }
            if (i == 0 && (!s(pay, "directDebit.mandateId").empty() || !s(pay, "directDebit.debitedIban").empty())) {
                w_.open("cac:PaymentMandate");
                w_.opt("cbc:ID", s(pay, "directDebit.mandateId"));
                if (!s(pay, "directDebit.debitedIban").empty())
                    w_.open("cac:PayerFinancialAccount").leaf("cbc:ID", s(pay, "directDebit.debitedIban")).close();
                w_.close();
            }
            w_.close();
        }
    }
    void tax_category(const char* el, const V* o, const char* catKey, const char* rateKey, bool exemption) {
        const std::string cat = s(o, catKey);
        w_.open(el);
        w_.leaf("cbc:ID", cat);
        // Aufschlüsselung (exemption): Satz immer, bei O mit 0 (XRechnung BR-DE-14); Position/Nachlass bei O ohne Satz
        if (exemption) w_.leaf("cbc:Percent", percent(o, rateKey).empty() ? "0" : percent(o, rateKey));
        else if (cat != "O") w_.opt("cbc:Percent", percent(o, rateKey));
        if (exemption) {
            w_.opt("cbc:TaxExemptionReasonCode", s(o, "exemptionReasonCode"));
            w_.opt("cbc:TaxExemptionReason", s(o, "exemptionReason"));
        }
        w_.open("cac:TaxScheme").leaf("cbc:ID", "VAT").close();
        w_.close();
    }
    void allowance_charge(const V& a, bool charge, bool withTax) {
        w_.open("cac:AllowanceCharge");
        w_.leaf("cbc:ChargeIndicator", charge ? "true" : "false");
        w_.opt("cbc:AllowanceChargeReasonCode", s(&a, "reasonCode"));
        w_.opt("cbc:AllowanceChargeReason", s(&a, "reason"));
        w_.opt("cbc:MultiplierFactorNumeric", number_text(&a, "percent"));
        money("cbc:Amount", amount(&a, "amount"));
        money("cbc:BaseAmount", amount(&a, "baseAmount"));
        if (withTax) tax_category("cac:TaxCategory", &a, "taxCategory", "taxRate", false);
        w_.close();
    }
    void line(const V& l) {
        w_.open(credit_ ? "cac:CreditNoteLine" : "cac:InvoiceLine");
        w_.leaf("cbc:ID", s(&l, "id"));
        w_.opt("cbc:Note", s(&l, "note"));
        w_.leaf(credit_ ? "cbc:CreditedQuantity" : "cbc:InvoicedQuantity", number_text(&l, "quantity"), {{"unitCode", s(&l, "unit")}});
        money("cbc:LineExtensionAmount", amount(&l, "net"));
        w_.opt("cbc:AccountingCost", s(&l, "accountingReference"));
        invoice_period(jobj(&l, "period"), "");
        if (!s(&l, "orderLineReference").empty())
            w_.open("cac:OrderLineReference").leaf("cbc:LineID", s(&l, "orderLineReference")).close();
        if (!s(&l, "objectId.id").empty()) {
            w_.open("cac:DocumentReference");
            const std::string scheme = s(&l, "objectId.scheme");
            w_.leaf("cbc:ID", s(&l, "objectId.id"), scheme.empty() ? A{} : A{{"schemeID", scheme}});
            w_.leaf("cbc:DocumentTypeCode", "130");
            w_.close();
        }
        for (const V& a : items(&l, "allowances")->items) allowance_charge(a, false, false);
        for (const V& a : items(&l, "charges")->items) allowance_charge(a, true, false);
        w_.open("cac:Item");
        w_.opt("cbc:Description", s(&l, "description"));
        w_.leaf("cbc:Name", s(&l, "name"));
        if (!s(&l, "buyerItemId").empty()) w_.open("cac:BuyersItemIdentification").leaf("cbc:ID", s(&l, "buyerItemId")).close();
        if (!s(&l, "sellerItemId").empty()) w_.open("cac:SellersItemIdentification").leaf("cbc:ID", s(&l, "sellerItemId")).close();
        if (!s(&l, "standardId.id").empty())
            w_.open("cac:StandardItemIdentification")
                .leaf("cbc:ID", s(&l, "standardId.id"), {{"schemeID", s(&l, "standardId.scheme")}})
                .close();
        if (!s(&l, "originCountry").empty())
            w_.open("cac:OriginCountry").leaf("cbc:IdentificationCode", s(&l, "originCountry")).close();
        for (const V& c : items(&l, "classifications")->items) {
            A at{{"listID", s(&c, "scheme")}};
            if (!s(&c, "version").empty()) at.emplace_back("listVersionID", s(&c, "version"));
            w_.open("cac:CommodityClassification").leaf("cbc:ItemClassificationCode", s(&c, "id"), at).close();
        }
        tax_category("cac:ClassifiedTaxCategory", &l, "taxCategory", "taxRate", false);
        for (const V& a : items(&l, "attributes")->items) {
            w_.open("cac:AdditionalItemProperty");
            w_.leaf("cbc:Name", s(&a, "name"));
            w_.leaf("cbc:Value", s(&a, "value"));
            w_.close();
        }
        w_.close();
        w_.open("cac:Price");
        w_.leaf("cbc:PriceAmount", number_text(&l, "price"), {{"currencyID", cur_}});
        const std::string baseQty = number_text(&l, "priceBaseQuantity");
        if (!baseQty.empty()) {
            const std::string unit = s(&l, "priceBaseUnit").empty() ? s(&l, "unit") : s(&l, "priceBaseUnit");
            w_.leaf("cbc:BaseQuantity", baseQty, {{"unitCode", unit}});
        }
        if (!s(&l, "priceDiscount").empty() || !s(&l, "grossPrice").empty()) {
            w_.open("cac:AllowanceCharge");
            w_.leaf("cbc:ChargeIndicator", "false");
            Decimal disc;
            if (!m::d(&l, "priceDiscount", disc)) disc = Decimal::raw(0, 2);
            w_.leaf("cbc:Amount", disc.trimmed().str(), {{"currencyID", cur_}});
            if (!s(&l, "grossPrice").empty()) w_.leaf("cbc:BaseAmount", number_text(&l, "grossPrice"), {{"currencyID", cur_}});
            w_.close();
        }
        w_.close();
        w_.close();
    }

    const V& inv_;
    const Format& f_;
    XmlWriter w_;
    std::string cur_;
    bool credit_ = false;
};

// ---------------------------------------------------------------- ebInterface 6.1
// Nach dem Schema ebInterface 6.1 (www.ebinterface.at); geprüft gegen Invoice.xsd (tools/einvoice-pruefung.py, Teil 6).
class EbInterface {
public:
    EbInterface(const V& inv, bool pretty) : inv_(inv), w_(pretty) {}

    std::string write() {
        cur_ = s(&inv_, "currency");
        const std::string type = s(&inv_, "typeCode");
        std::string docType = s(&inv_, "documentType");
        if (docType.empty()) docType = type == "381" ? "CreditMemo" : type == "386" ? "InvoiceForAdvancePayment" : "Invoice";
        w_.open("Invoice", {{"xmlns", "http://www.ebinterface.at/schema/6p1/"},
                            {"GeneratingSystem", "gFM Core"},
                            {"DocumentType", docType},
                            {"InvoiceCurrency", cur_},
                            {"Language", language()}});
        w_.leaf("InvoiceNumber", s(&inv_, "number"));
        w_.leaf("InvoiceDate", s(&inv_, "issueDate"));
        const V* d = jobj(&inv_, "delivery");
        const V* period = jobj(&inv_, "period");
        if (!s(d, "date").empty() || !s(period, "start").empty()) {
            w_.open("Delivery");
            if (!s(d, "date").empty()) w_.leaf("Date", s(d, "date"));
            else w_.open("Period").leaf("FromDate", s(period, "start")).leaf("ToDate", s(period, "end")).close();
            if (jobj(d, "address")) address(jobj(d, "address"), s(d, "name"), nullptr);
            w_.close();
        }
        party("Biller", jobj(&inv_, "seller"), true);
        party("InvoiceRecipient", jobj(&inv_, "buyer"), false);
        w_.open("Details");
        std::string header, footer;
        for (const V& n : items(&inv_, "notes")->items) header += (header.empty() ? "" : "\n") + s(&n, "text");
        w_.opt("HeaderDescription", header);
        w_.open("ItemList");
        size_t pos = 0;
        for (const V& l : items(&inv_, "lines")->items) line(l, ++pos);
        w_.close();
        w_.opt("FooterDescription", footer);
        w_.close();
        const V* al = items(&inv_, "allowances");
        const V* ch = items(&inv_, "charges");
        if (!al->items.empty() || !ch->items.empty()) {
            w_.open("ReductionAndSurchargeDetails");
            for (const V& a : al->items) reduction("Reduction", a);
            for (const V& a : ch->items) reduction("Surcharge", a);
            w_.close();
        }
        w_.open("Tax");
        for (const V& t : items(&inv_, "taxes")->items) {
            w_.open("TaxItem");
            w_.leaf("TaxableAmount", amount(&t, "base"));
            w_.leaf("TaxPercent", percent(&t, "rate").empty() ? "0.00" : percent(&t, "rate"),
                    {{"TaxCategoryCode", s(&t, "category")}});
            w_.leaf("TaxAmount", amount(&t, "amount"));
            w_.close();
        }
        w_.close();
        const V* t = jobj(&inv_, "totals");
        w_.leaf("TotalGrossAmount", amount(t, "gross"));
        w_.opt("PrepaidAmount", amount(t, "prepaid"));
        w_.opt("RoundingAmount", amount(t, "rounding"));
        w_.leaf("PayableAmount", amount(t, "payable"));
        const V* pay = jobj(&inv_, "payment");
        const V* accounts = items(pay, "accounts");
        if (!accounts->items.empty() || s(pay, "meansCode") == "59") {
            w_.open("PaymentMethod");
            w_.opt("Comment", s(pay, "meansText"));
            if (s(pay, "meansCode") == "59") {
                const V* dd = jobj(pay, "directDebit");
                w_.open("SEPADirectDebit");
                w_.opt("IBAN", s(dd, "debitedIban"));
                w_.opt("CreditorID", s(dd, "creditorId"));
                w_.opt("MandateReference", s(dd, "mandateId"));
                w_.close();
            } else {
                w_.open("UniversalBankTransaction");
                for (const V& a : accounts->items) {
                    w_.open("BeneficiaryAccount");
                    if (check_bic(s(&a, "bic"))) w_.leaf("BIC", s(&a, "bic"));  // Platzhalter wie "[BIC]" fallen weg
                    w_.opt("IBAN", s(&a, "iban"));
                    w_.opt("BankAccountOwner", s(&a, "name"));
                    w_.close();
                }
                w_.opt("PaymentReference", s(pay, "remittanceInformation"));
                w_.close();
            }
            w_.close();
        }
        const std::string due = s(&inv_, "dueDate"), terms = s(&inv_, "paymentTerms");
        if (!due.empty()) {
            w_.open("PaymentConditions");
            w_.leaf("DueDate", due);
            for (const V& x : items(pay, "discountTerms")->items) {
                std::string date = s(&x, "date");
                Decimal days;
                if (date.empty() && m::d(&x, "days", days)) {
                    datetime::Parts p;
                    if (datetime::parse(s(&inv_, "issueDate"), p))  // Rechnungsdatum + Tage
                        date = add_days(s(&inv_, "issueDate"), days.round(0).mantissa());
                }
                if (date.empty()) continue;
                w_.open("Discount");
                w_.leaf("PaymentDate", date);
                w_.opt("Percentage", percent(&x, "percent"));
                w_.opt("BaseAmount", amount(&x, "baseAmount"));
                w_.close();
            }
            w_.opt("Comment", terms);
            w_.close();
        }
        w_.close();
        return w_.str();
    }

private:
    static std::string add_days(const std::string& iso, long long n) {
        int y = std::stoi(iso.substr(0, 4)), mo = std::stoi(iso.substr(5, 2)), d = std::stoi(iso.substr(8, 2));
        // Tage seit 1970 (Howard Hinnant)
        auto from = [](int yy, int mm, int dd) {
            yy -= mm <= 2;
            const long long era = (yy >= 0 ? yy : yy - 399) / 400;
            const unsigned yoe = static_cast<unsigned>(yy - era * 400);
            const unsigned doy = (153 * (mm + (mm > 2 ? -3 : 9)) + 2) / 5 + dd - 1;
            const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
            return era * 146097 + static_cast<long long>(doe) - 719468;
        };
        long long z = from(y, mo, d) + n + 719468;
        const long long era = (z >= 0 ? z : z - 146096) / 146097;
        const unsigned doe = static_cast<unsigned>(z - era * 146097);
        const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const unsigned mp = (5 * doy + 2) / 153;
        const unsigned dd = doy - (153 * mp + 2) / 5 + 1;
        const unsigned mm = mp < 10 ? mp + 3 : mp - 9;
        const long long yy = static_cast<long long>(yoe) + era * 400 + (mm <= 2);
        char buf[16];
        std::snprintf(buf, sizeof buf, "%04lld-%02u-%02u", yy, mm, dd);
        return buf;
    }
    void address(const V* a, const std::string& name, const V* contact) {
        w_.open("Address");
        w_.leaf("Name", name);
        w_.opt("Street", address_line1(a));
        w_.leaf("Town", s(a, "city"));
        w_.leaf("ZIP", s(a, "postcode"));
        w_.leaf("Country", s(a, "country"), {{"CountryCode", s(a, "country")}});
        if (contact) {
            w_.opt("Phone", s(contact, "phone"));
            w_.opt("Email", s(contact, "email"));
        }
        w_.close();
    }
    void party(const char* el, const V* p, bool biller) {
        w_.open(el);
        w_.leaf("VATIdentificationNumber", s(p, "vatId").empty() ? "00000000" : s(p, "vatId"));
        for (const V& i : items(p, "ids")->items)
            if (!s(&i, "id").empty() && !s(&i, "scheme").empty())
                w_.leaf("FurtherIdentification", s(&i, "id"), {{"IdentificationType", s(&i, "scheme")}});
        if (!biller) {
            if (!s(&inv_, "buyerReference").empty())
                w_.leaf("FurtherIdentification", s(&inv_, "buyerReference"), {{"IdentificationType", "BuyerReference"}});
            if (!s(&inv_, "orderReference").empty())
                w_.open("OrderReference").leaf("OrderID", s(&inv_, "orderReference")).close();
        }
        address(jobj(p, "address"), s(p, "name"), jobj(p, "contact"));
        const V* c = jobj(p, "contact");
        if (c && !s(c, "name").empty()) {
            w_.open("Contact");
            w_.leaf("Name", s(c, "name"));
            w_.opt("Phone", s(c, "phone"));
            w_.opt("Email", s(c, "email"));
            w_.close();
        }
        w_.close();
    }
    // Sprachcode nach ISO 639-1 (das Schema verlangt genau zwei Buchstaben); Vorgabe Deutsch
    std::string language() const {
        std::string l = s(&inv_, "language");
        if (l.size() > 2) l = l.substr(0, 2);
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return l.size() == 2 && std::isalpha(static_cast<unsigned char>(l[0])) && std::isalpha(static_cast<unsigned char>(l[1])) ? l : "de";
    }
    // Ab- und Zuschläge auf Belegebene brauchen in ebInterface eine Steuerzeile (TaxItem)
    void reduction(const char* el, const V& a) {
        w_.open(el);
        w_.leaf("BaseAmount", amount(&a, "baseAmount").empty() ? amount(&a, "amount") : amount(&a, "baseAmount"));
        w_.opt("Percentage", percent(&a, "percent"));
        w_.leaf("Amount", amount(&a, "amount"));
        w_.opt("Comment", s(&a, "reason"));
        w_.open("TaxItem");
        w_.leaf("TaxableAmount", amount(&a, "amount"));
        w_.leaf("TaxPercent", percent(&a, "taxRate").empty() ? "0.00" : percent(&a, "taxRate"),
                {{"TaxCategoryCode", s(&a, "taxCategory")}});
        w_.close();
        w_.close();
    }
    // PositionNumber ist im Schema eine positive Ganzzahl: Positions-IDs wie "A-1" werden durch die laufende Nummer ersetzt
    static bool positive_integer(const std::string& v) {
        return !v.empty() && v.size() <= 18 && v.find_first_not_of("0123456789") == std::string::npos &&
               v.find_first_not_of('0') != std::string::npos;
    }
    void line(const V& l, size_t pos) {
        w_.open("ListLineItem");
        w_.leaf("PositionNumber", positive_integer(s(&l, "id")) ? s(&l, "id") : std::to_string(pos));
        w_.leaf("Description", s(&l, "name"));
        if (!s(&l, "description").empty()) w_.leaf("Description", s(&l, "description"));
        if (!s(&l, "sellerItemId").empty()) w_.leaf("ArticleNumber", s(&l, "sellerItemId"), {{"ArticleNumberType", "BillersArticleNumber"}});
        if (!s(&l, "buyerItemId").empty())
            w_.leaf("ArticleNumber", s(&l, "buyerItemId"), {{"ArticleNumberType", "InvoiceRecipientsArticleNumber"}});
        if (!s(&l, "standardId.id").empty()) w_.leaf("ArticleNumber", s(&l, "standardId.id"), {{"ArticleNumberType", "GTIN"}});
        w_.leaf("Quantity", number_text(&l, "quantity"), {{"Unit", s(&l, "unit")}});
        // UnitPrice erlaubt höchstens 4 Nachkommastellen: Preis und Preiseinheit gleich skalieren (0,01146 je 1 → 114,6 je 10000)
        Decimal price, base;
        const bool hasBase = m::d(&l, "priceBaseQuantity", base);
        std::string priceText = number_text(&l, "price"), baseText = number_text(&l, "priceBaseQuantity");
        if (m::d(&l, "price", price) && price.trimmed().scale() > 4) {
            long long p10 = 1;
            for (int k = price.trimmed().scale() - 4; k > 0; --k) p10 *= 10;
            const Decimal factor = Decimal::raw(p10, 0);
            priceText = (price * factor).trimmed().str();
            baseText = ((hasBase ? base : Decimal::raw(1, 0)) * factor).trimmed().str();
        }
        A up;
        if (!baseText.empty()) up.emplace_back("BaseQuantity", baseText);
        w_.leaf("UnitPrice", priceText, up);
        w_.open("TaxItem");
        w_.leaf("TaxableAmount", amount(&l, "net"));
        w_.leaf("TaxPercent", percent(&l, "taxRate").empty() ? "0.00" : percent(&l, "taxRate"),
                {{"TaxCategoryCode", s(&l, "taxCategory")}});
        w_.close();
        w_.leaf("LineItemAmount", amount(&l, "net"));
        w_.close();
    }

    const V& inv_;
    XmlWriter w_;
    std::string cur_;
};

}  // namespace

std::string formats_list() {
    return "xrechnung-cii, xrechnung-ubl, peppol, ubl, cii, zugferd-minimum, zugferd-basic-wl, zugferd-basic, "
           "zugferd-en16931, zugferd-extended, zugferd-xrechnung, ebinterface";
}

std::string create(const json::Value& invoice, const std::string& format, const json::Value* options) {
    Format f = format_info(format.empty() ? jstr(&invoice, "format") : format);
    const std::string modelSpec = jstr(&invoice, "specificationId");
    if (f.xr && modelSpec.find("xeinkauf.de:kosit") != std::string::npos) f.spec = modelSpec;  // Extension, CVD
    if (!jstr(options, "specificationId").empty()) f.spec = jstr(options, "specificationId");
    const bool checks = jflag(options, "checks", true);
    const bool pretty = jflag(options, "pretty", true);
    if (checks) {
        Problems p;
        for (const Finding& x : check(invoice, f.name))
            if (x.severity == "error") p.add(x.path, x.rule + ": " + x.message);
        p.raise_if_any(err::EInvoiceInvalid, "Rechnung unvollständig oder widersprüchlich");
    }
    V inv = invoice;
    std::vector<Finding> notes;
    detail::normalize_into(inv, f.name, notes);
    detail::complete_into(inv);
    switch (f.syntax) {
    case Syntax::CII: return Cii(inv, f, pretty).write();
    case Syntax::UBL: return Ubl(inv, f, pretty).write();
    case Syntax::EB: return EbInterface(inv, pretty).write();
    }
    return {};
}

std::string canonical_format(const std::string& format) {
    if (format.empty()) return {};
    return format_info(format).name;
}

}  // namespace gfm::biz::einv
