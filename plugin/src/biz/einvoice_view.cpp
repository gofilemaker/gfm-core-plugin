// gFM Core – E-Rechnung als lesbare HTML-Seite (EInvoice.View): eigenständig, ohne Skripte, ohne externe Inhalte.
#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "biz/text.h"

namespace gfm::biz::einv {
namespace {

using namespace m;

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        case '\n': o += "<br>"; break;
        default: o += c;
        }
    }
    return o;
}

struct Labels {
    bool de;
    const char* operator()(const char* d, const char* e) const { return de ? d : e; }
};

std::string money(const V* o, const std::string& path, const std::string& cur, bool de) {
    Decimal d;
    if (!m::d(o, path, d)) return "";
    return format_number(d.round(2), "#,##0.00", de ? "de" : "en") + " " + cur;
}
std::string num(const V* o, const std::string& path, bool de) {
    Decimal d;
    if (!m::d(o, path, d)) return s(o, path);
    return format_number(d, "#,##0.######", de ? "de" : "en");
}
std::string date(const std::string& iso, bool de) {
    if (iso.size() != 10 || !de) return iso;
    return iso.substr(8, 2) + "." + iso.substr(5, 2) + "." + iso.substr(0, 4);
}
std::string type_name(const std::string& t, const Labels& L) {
    if (t == "380") return L("Rechnung", "Invoice");
    if (t == "381") return L("Gutschrift (Rechnungskorrektur)", "Credit note");
    if (t == "384") return L("Korrekturrechnung", "Corrected invoice");
    if (t == "389") return L("Gutschrift (Selbstfakturierung)", "Self-billed invoice");
    if (t == "326") return L("Teilrechnung", "Partial invoice");
    if (t == "386") return L("Vorauszahlungsrechnung", "Prepayment invoice");
    if (t == "875") return L("Abschlagsrechnung (Bau)", "Partial construction invoice");
    if (t == "876") return L("Teilschlussrechnung (Bau)", "Partial final construction invoice");
    if (t == "877") return L("Schlussrechnung (Bau)", "Final construction invoice");
    return L("Rechnung", "Invoice") + std::string(" (") + t + ")";
}
std::string means_name(const std::string& c, const Labels& L) {
    if (c == "58") return L("SEPA-Überweisung", "SEPA credit transfer");
    if (c == "59") return L("SEPA-Lastschrift", "SEPA direct debit");
    if (c == "30") return L("Überweisung", "Credit transfer");
    if (c == "10") return L("Bar", "Cash");
    if (c == "48" || c == "54" || c == "55") return L("Kartenzahlung", "Card payment");
    if (c == "57") return L("Dauerauftrag", "Standing agreement");
    if (c == "1" || c == "ZZZ") return L("sonstige", "other");
    return c;
}

std::string party_block(const char* title, const V* p) {
    if (!p) return "";
    std::string h = "<div class=\"party\"><h3>" + esc(title) + "</h3><p><strong>" + esc(s(p, "name")) + "</strong>";
    const V* a = jobj(p, "address");
    std::string line1 = s(a, "line1");
    if (line1.empty()) line1 = s(a, "street") + (s(a, "buildingNumber").empty() ? "" : " " + s(a, "buildingNumber"));
    for (const std::string& x : {line1, s(a, "line2"), s(a, "line3")})
        if (!x.empty()) h += "<br>" + esc(x);
    const std::string city = s(a, "postcode") + (s(a, "postcode").empty() ? "" : " ") + s(a, "city");
    if (!city.empty()) h += "<br>" + esc(city);
    if (!s(a, "country").empty()) h += "<br>" + esc(s(a, "country"));
    h += "</p><p class=\"small\">";
    if (!s(p, "vatId").empty()) h += "USt-IdNr./VAT: " + esc(s(p, "vatId")) + "<br>";
    if (!s(p, "taxNumber").empty()) h += "St.-Nr.: " + esc(s(p, "taxNumber")) + "<br>";
    if (!s(p, "legalId.id").empty()) h += "ID: " + esc(s(p, "legalId.id")) + "<br>";
    if (!s(p, "electronicAddress.id").empty())
        h += "E-Adresse: " + esc(s(p, "electronicAddress.id")) + " (" + esc(s(p, "electronicAddress.scheme")) + ")<br>";
    const V* c = jobj(p, "contact");
    for (const char* k : {"name", "phone", "email"})
        if (!s(c, k).empty()) h += esc(s(c, k)) + "<br>";
    return h + "</p></div>";
}

bool clean_base64(const std::string& b) {
    for (char c : b)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=' ||
              c == '\n' || c == '\r'))
            return false;
    return true;
}

// Position mit Unterpositionen (eingerückt, beliebig tief)
void line_rows(std::string& h, const V& l, int depth, const std::string& cur, const Labels& L) {
    const bool de = L.de;
    std::string item = "<strong>" + esc(s(&l, "name")) + "</strong>";
    const std::string status = s(&l, "lineStatusReasonCode");
    if (status == "GROUP") item += " <span class=\"small\">(" + std::string(L("Gruppe", "group")) + ")</span>";
    else if (status == "INFORMATION") item += " <span class=\"small\">(" + std::string(L("nur Information", "information only")) + ")</span>";
    if (!s(&l, "description").empty()) item += "<br><span class=\"small\">" + esc(s(&l, "description")) + "</span>";
    if (!s(&l, "sellerItemId").empty()) item += "<br><span class=\"small\">" + std::string(L("Art.-Nr. ", "Item no. ")) + esc(s(&l, "sellerItemId")) + "</span>";
    if (!s(&l, "standardId.id").empty()) item += "<br><span class=\"small\">GTIN/ID " + esc(s(&l, "standardId.id")) + "</span>";
    if (!s(&l, "period.start").empty())
        item += "<br><span class=\"small\">" + esc(date(s(&l, "period.start"), de) + " – " + date(s(&l, "period.end"), de)) + "</span>";
    for (const V& a : items_or_empty(&l, "attributes"))
        item += "<br><span class=\"small\">" + esc(s(&a, "name")) + ": " + esc(s(&a, "value")) + "</span>";
    if (!s(&l, "orderLineReference").empty())
        item += "<br><span class=\"small\">" + std::string(L("Bestellposition ", "Order line ")) + esc(s(&l, "orderLineReference")) + "</span>";
    if (!s(&l, "note").empty()) item += "<br><span class=\"small\">" + esc(s(&l, "note")) + "</span>";
    for (const char* kind : {"allowances", "charges"})
        for (const V& a : items_or_empty(&l, kind))
            item += "<br><span class=\"small\">" + std::string(std::string(kind) == "allowances" ? L("Nachlass", "Allowance") : L("Zuschlag", "Charge")) +
                    " " + esc(s(&a, "reason")) + ": " + money(&a, "amount", cur, de) + "</span>";
    std::string price;
    Decimal p;
    if (m::d(&l, "price", p)) price = format_number(p, "#,##0.00##", de ? "de" : "en") + " " + cur;
    if (!s(&l, "priceBaseQuantity").empty() && s(&l, "priceBaseQuantity") != "1") price += " / " + num(&l, "priceBaseQuantity", de);
    const std::string rate = s(&l, "taxCategory") + (s(&l, "taxRate").empty() ? "" : " " + num(&l, "taxRate", de) + " %");
    const std::string cls = depth > 0 ? " class=\"sub\" style=\"--d:" + std::to_string(depth) + "\"" : "";
    h += "<tr" + cls + "><td>" + esc(s(&l, "id")) + "</td><td class=\"item\">" + item + "</td><td class=\"n\">" +
         esc(num(&l, "quantity", de)) + "</td><td>" + esc(s(&l, "unit")) + "</td><td class=\"n\">" + esc(price) +
         "</td><td class=\"n\">" + esc(rate) + "</td><td class=\"n\">" + esc(money(&l, "net", cur, de)) + "</td></tr>";
    if (depth < 16)
        for (const V& sub : items_or_empty(&l, "subLines")) line_rows(h, sub, depth + 1, cur, L);
}

// Prüfbefunde als Kasten oben auf der Seite
std::string check_box(const V& invoice, const json::Value* options, bool normalize, const Labels& L) {
    std::string fmt = jstr(options, "format");
    if (fmt.empty()) fmt = jstr(&invoice, "format");
    try {
        fmt = canonical_format(fmt);
    } catch (const Error&) {
        fmt.clear();
    }
    const std::vector<Finding> f = check(invoice, fmt, normalize);
    int errors = 0, warnings = 0;
    for (const Finding& x : f) {
        if (x.severity == "error") ++errors;
        else if (x.severity == "warning") ++warnings;
    }
    std::string h = std::string("<div class=\"check ") + (errors ? "bad" : "ok") + "\"><strong>";
    if (errors) h += std::to_string(errors) + L(" Fehler", " errors");
    else h += L("Keine Fehler gefunden", "No errors found");
    if (warnings) h += std::string(", ") + std::to_string(warnings) + L(" Warnungen", " warnings");
    h += "</strong> <span class=\"small\">(" + std::string(L("Vorprüfung im Plugin", "pre-check in the plug-in")) +
         (fmt.empty() ? "" : ", " + fmt) + ")</span>";
    if (errors || warnings) {
        h += "<ul>";
        for (const Finding& x : f) {
            if (x.severity == "info") continue;
            h += "<li><span class=\"sev-" + x.severity + "\">" + esc(x.rule) + "</span> " + esc(x.message);
            const json::Value one = json::parse(findings_json({x}, &invoice));
            if (!one.items.empty() && one.items[0].get("hint"))
                h += "<br><span class=\"small\">" + esc(one.items[0].get("hint")->text()) + "</span>";
            h += "</li>";
        }
        h += "</ul>";
    }
    return h + "</div>\n";
}

}  // namespace

std::string view_html(const json::Value& invoice, const json::Value* options) {
    const std::string lang = utf::to_lower_ascii(jstr(options, "language"));
    const Labels L{lang != "en"};
    const bool de = L.de;
    V inv = invoice;
    const bool normalize = jflag(options, "normalize", true);
    std::vector<Finding> translated;
    if (normalize) detail::normalize_into(inv, "", translated);
    detail::complete_into(inv);
    const std::string cur = s(&inv, "currency");
    std::string title = jstr(options, "title");
    if (title.empty()) title = type_name(s(&inv, "typeCode"), L) + " " + s(&inv, "number");
    std::string h;
    h += "<!DOCTYPE html>\n<html lang=\"" + std::string(de ? "de" : "en") + "\"><head><meta charset=\"utf-8\">";
    h += "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'; img-src data:\">";
    h += "<title>" + esc(title) + "</title><style>"
         "body{font:14px/1.45 -apple-system,'Segoe UI',Helvetica,Arial,sans-serif;color:#222;margin:24px;max-width:1000px}"
         "h1{font-size:22px;margin:0 0 4px}h2{font-size:16px;margin:24px 0 8px;border-bottom:1px solid #ccc}"
         "h3{font-size:13px;text-transform:uppercase;color:#666;margin:0 0 4px}"
         ".parties{display:flex;gap:32px;flex-wrap:wrap}.party{flex:1;min-width:220px}"
         "table{border-collapse:collapse;width:100%}th,td{padding:4px 6px;border-bottom:1px solid #e3e3e3;vertical-align:top}"
         "th{text-align:left;background:#f4f4f4;font-weight:600}td.n,th.n{text-align:right;white-space:nowrap}"
         ".small{font-size:12px;color:#555}.meta td:first-child{color:#666;width:40%}"
         ".total td{font-weight:700;border-top:2px solid #333}"
         "tr.sub td{background:#fafafa;font-size:13px}tr.sub td.item{padding-left:calc(6px + var(--d,1)*18px)}"
         ".check{border:1px solid #ccc;border-radius:6px;padding:8px 12px;margin:12px 0}.check.ok{border-color:#2e7d32;background:#f1f8f1}"
         ".check.bad{border-color:#c62828;background:#fdf2f2}.check li{margin:2px 0}.sev-error{color:#c62828;font-weight:600}"
         ".sev-warning{color:#a15c00;font-weight:600}.sev-info{color:#555}.thumbs img{max-width:240px;max-height:240px;"
         "border:1px solid #ddd;margin:4px 8px 4px 0}"
         "@media print{body{margin:0}}</style></head><body>\n";
    h += "<h1>" + esc(title) + "</h1><p class=\"small\">" + esc(s(&inv, "specificationId")) + "</p>\n";
    if (jflag(options, "check", false)) h += check_box(invoice, options, normalize, L);
    h += "<div class=\"parties\">" + party_block(L("Verkäufer", "Seller"), jobj(&inv, "seller")) +
         party_block(L("Käufer", "Buyer"), jobj(&inv, "buyer"));
    if (const V* p = jobj(&inv, "payee"); p && !s(p, "name").empty())
        h += party_block(L("Zahlungsempfänger", "Payee"), p);
    h += "</div>\n";
    // Kopfdaten
    h += "<h2>" + std::string(L("Angaben", "Details")) + "</h2><table class=\"meta\">";
    auto row = [&](const char* label, const std::string& v) {
        if (!v.empty()) h += "<tr><td>" + esc(label) + "</td><td>" + esc(v) + "</td></tr>";
    };
    row(L("Rechnungsnummer", "Invoice number"), s(&inv, "number"));
    row(L("Rechnungsdatum", "Issue date"), date(s(&inv, "issueDate"), de));
    row(L("Fälligkeit", "Due date"), date(s(&inv, "dueDate"), de));
    row(L("Leistungsdatum", "Delivery date"), date(s(&inv, "delivery.date"), de));
    if (!s(&inv, "period.start").empty())
        row(L("Leistungszeitraum", "Invoicing period"), date(s(&inv, "period.start"), de) + " – " + date(s(&inv, "period.end"), de));
    row(L("Käuferreferenz / Leitweg-ID", "Buyer reference"), s(&inv, "buyerReference"));
    row(L("Bestellnummer", "Purchase order"), s(&inv, "orderReference"));
    row(L("Auftragsnummer", "Sales order"), s(&inv, "salesOrderReference"));
    row(L("Vertrag", "Contract"), s(&inv, "contractReference"));
    row(L("Projekt", "Project"), s(&inv, "projectReference"));
    row(L("Lieferschein", "Despatch advice"), s(&inv, "despatchAdviceReference"));
    for (const V& p : items_or_empty(&inv, "precedingInvoices"))
        row(L("Vorherige Rechnung", "Preceding invoice"), s(&p, "number") + (s(&p, "date").empty() ? "" : " (" + date(s(&p, "date"), de) + ")"));
    row(L("Währung", "Currency"), cur);
    row(L("Buchungsreferenz", "Accounting reference"), s(&inv, "buyerAccountingReference"));
    if (const V* d = jobj(&inv, "delivery")) {
        const V* a = jobj(d, "address");
        std::string where = s(d, "name");
        for (const std::string& x : {s(a, "street") + (s(a, "buildingNumber").empty() ? "" : " " + s(a, "buildingNumber")), s(a, "line1"),
                                     s(a, "postcode") + (s(a, "postcode").empty() ? "" : " ") + s(a, "city"), s(a, "country")})
            if (!x.empty() && x != " ") where += (where.empty() ? "" : ", ") + x;
        row(L("Lieferung an", "Deliver to"), where);
    }
    h += "</table>\n";
    // Positionen
    h += "<h2>" + std::string(L("Positionen", "Lines")) + "</h2><table><tr><th>#</th><th>" + L("Bezeichnung", "Item") +
         "</th><th class=\"n\">" + L("Menge", "Qty") + "</th><th>" + L("Einheit", "Unit") + "</th><th class=\"n\">" +
         L("Preis", "Price") + "</th><th class=\"n\">" + L("USt.", "VAT") + "</th><th class=\"n\">" + L("Betrag", "Amount") + "</th></tr>";
    for (const V& l : items_or_empty(&inv, "lines")) line_rows(h, l, 0, cur, L);
    h += "</table>\n";
    // Nachlässe/Zuschläge auf Belegebene
    const auto& al = items_or_empty(&inv, "allowances");
    const auto& ch = items_or_empty(&inv, "charges");
    if (!al.empty() || !ch.empty()) {
        h += "<h2>" + std::string(L("Nachlässe und Zuschläge", "Allowances and charges")) + "</h2><table>";
        for (const V& a : al) h += "<tr><td>− " + esc(s(&a, "reason")) + "</td><td class=\"n\">" + esc(money(&a, "amount", cur, de)) + "</td></tr>";
        for (const V& a : ch) h += "<tr><td>+ " + esc(s(&a, "reason")) + "</td><td class=\"n\">" + esc(money(&a, "amount", cur, de)) + "</td></tr>";
        h += "</table>\n";
    }
    // Steuern und Summen
    h += "<h2>" + std::string(L("Summen", "Totals")) + "</h2><table>";
    const V* t = jobj(&inv, "totals");
    auto trow = [&](const char* label, const char* key, bool strong = false) {
        const std::string v = money(t, key, cur, de);
        if (!v.empty()) h += std::string("<tr") + (strong ? " class=\"total\"" : "") + "><td>" + esc(label) + "</td><td class=\"n\">" + esc(v) + "</td></tr>";
    };
    trow(L("Summe Positionen", "Sum of lines"), "lineNet");
    trow(L("Nachlässe", "Allowances"), "allowances");
    trow(L("Zuschläge", "Charges"), "charges");
    trow(L("Nettobetrag", "Total without VAT"), "net");
    for (const V& x : items_or_empty(&inv, "taxes")) {
        std::string label = std::string(L("USt. ", "VAT ")) + s(&x, "category");
        if (!s(&x, "rate").empty()) label += " " + num(&x, "rate", de) + " %";
        label += std::string(L(" auf ", " on ")) + money(&x, "base", cur, de);
        if (!s(&x, "exemptionReason").empty()) label += " – " + s(&x, "exemptionReason");
        h += "<tr><td>" + esc(label) + "</td><td class=\"n\">" + esc(money(&x, "amount", cur, de)) + "</td></tr>";
    }
    trow(L("Bruttobetrag", "Total with VAT"), "gross");
    trow(L("Bereits gezahlt", "Paid amount"), "prepaid");
    trow(L("Rundung", "Rounding"), "rounding");
    trow(L("Zahlbetrag", "Amount due"), "payable", true);
    h += "</table>\n";
    // Zahlung
    const V* pay = jobj(&inv, "payment");
    if (pay || !s(&inv, "paymentTerms").empty()) {
        h += "<h2>" + std::string(L("Zahlung", "Payment")) + "</h2><table class=\"meta\">";
        row(L("Zahlungsart", "Payment means"), means_name(s(pay, "meansCode"), L) + (s(pay, "meansText").empty() ? "" : " – " + s(pay, "meansText")));
        row(L("Verwendungszweck", "Remittance information"), s(pay, "remittanceInformation"));
        for (const V& a : items_or_empty(pay, "accounts"))
            row(L("Konto", "Account"), s(&a, "iban") + s(&a, "accountId") + (s(&a, "bic").empty() ? "" : " · BIC " + s(&a, "bic")) +
                                           (s(&a, "name").empty() ? "" : " · " + s(&a, "name")));
        row(L("Mandatsreferenz", "Mandate reference"), s(pay, "directDebit.mandateId"));
        row(L("Gläubiger-ID", "Creditor ID"), s(pay, "directDebit.creditorId"));
        row(L("Belastetes Konto", "Debited account"), s(pay, "directDebit.debitedIban"));
        for (const V& x : items_or_empty(pay, "discountTerms"))
            row(L("Skonto", "Discount"), num(&x, "percent", de) + " % " + L("bei Zahlung innerhalb von ", "if paid within ") +
                                             num(&x, "days", de) + L(" Tagen", " days"));
        row(L("Zahlungsbedingungen", "Payment terms"), s(&inv, "paymentTerms"));
        h += "</table>\n";
    }
    // Bemerkungen, Anhänge
    const auto& notes = items_or_empty(&inv, "notes");
    if (!notes.empty()) {
        h += "<h2>" + std::string(L("Bemerkungen", "Notes")) + "</h2>";
        for (const V& n : notes) h += "<p>" + esc(s(&n, "text")) + "</p>";
    }
    const auto& att = items_or_empty(&inv, "attachments");
    if (!att.empty()) {
        h += "<h2>" + std::string(L("Anlagen", "Attachments")) + "</h2><ul>";
        std::string thumbs;
        for (const V& a : att) {
            const std::string content = s(&a, "content");
            std::string size;
            if (!content.empty()) size = " · " + format_number(Decimal(static_cast<long long>(content.size() / 4 * 3 / 1024 + 1)), "#,##0", de ? "de" : "en") + " KB";
            h += "<li>" + esc(s(&a, "id")) + " " + esc(s(&a, "filename")) + " " + esc(s(&a, "description")) +
                 (s(&a, "mimeType").empty() ? "" : " · " + esc(s(&a, "mimeType"))) + size +
                 (s(&a, "uri").empty() ? "" : " (" + esc(s(&a, "uri")) + ")") + "</li>";
            // Bildvorschau nur für Rasterbilder, nur gültiges Base64, höchstens 4 MB
            const std::string mt = utf::to_lower_ascii(s(&a, "mimeType"));
            if (jflag(options, "images", true) && (mt == "image/png" || mt == "image/jpeg" || mt == "image/gif") &&
                !content.empty() && content.size() < 4u * 1024 * 1024 * 4 / 3 && clean_base64(content))
            {
                std::string b64;
                for (char c : content)
                    if (c != '\n' && c != '\r') b64 += c;
                thumbs += "<img alt=\"" + esc(s(&a, "filename")) + "\" src=\"data:" + mt + ";base64," + b64 + "\">";
            }
        }
        h += "</ul>";
        if (!thumbs.empty()) h += "<div class=\"thumbs\">" + thumbs + "</div>";
    }
    h += "<p class=\"small\">" + std::string(L("Ansicht erzeugt mit gFM Core. Maßgeblich sind die Daten der E-Rechnung.",
                                               "View generated by gFM Core. The e-invoice data is authoritative.")) +
         "</p></body></html>\n";
    return h;
}

}  // namespace gfm::biz::einv
