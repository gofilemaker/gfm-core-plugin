// gFM Core – E-Rechnung empfangen: erkennen, lesen, prüfen, Anlagen herauslösen (siehe einvoice.h)
//
// Für den Posteingang in FileMaker: ein Aufruf liefert alles, was eine Eingangsrechnung braucht – Modell, Kurzfassung
// zum Übernehmen in Felder, Prüfergebnis, Anlagen mit Prüfsummen, Dublettenschlüssel und die HTML-Ansicht.
#include <algorithm>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "pdf/pdf.h"
#include "pdf/pdfa.h"

namespace gfm::biz::einv {

namespace {

using namespace m;

std::string trim_bom(const std::string& s) {
    size_t a = 0;
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) a = 3;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    return s.substr(a);
}

bool is_pdf(const std::string& b) {
    // %PDF- darf in den ersten 1024 Bytes stehen (ISO 32000)
    const size_t p = b.find("%PDF-");
    return p != std::string::npos && p < 1024;
}

std::string upper_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}

// Format aus dem Modell, das check() versteht ("" für Formate ohne eigene Regeln, z. B. ZUGFeRD 1.0)
std::string check_format(const V& inv) {
    try {
        return canonical_format(jstr(&inv, "format"));
    } catch (const Error&) {
        return {};
    }
}

std::string profile_name(const std::string& format) {
    if (format == "xrechnung-cii") return "XRechnung (CII)";
    if (format == "xrechnung-ubl") return "XRechnung (UBL)";
    if (format == "peppol") return "Peppol BIS Billing 3.0";
    if (format == "zugferd-minimum") return "ZUGFeRD/Factur-X MINIMUM";
    if (format == "zugferd-basic-wl") return "ZUGFeRD/Factur-X BASIC WL";
    if (format == "zugferd-basic") return "ZUGFeRD/Factur-X BASIC";
    if (format == "zugferd-en16931") return "ZUGFeRD/Factur-X EN 16931 (COMFORT)";
    if (format == "zugferd-extended") return "ZUGFeRD/Factur-X EXTENDED";
    if (format == "zugferd1") return "ZUGFeRD 1.0";
    if (format == "ebinterface") return "ebInterface";
    if (format == "cii") return "EN 16931 (CII)";
    if (format == "ubl") return "EN 16931 (UBL)";
    return format;
}

}  // namespace

Incoming open_incoming(const std::string& bytesIn) {
    Incoming r;
    r.sha256 = sha256_hex(bytesIn);
    if (is_pdf(bytesIn)) {
        r.container = "pdf";
        const pdf::Document doc = pdf::Document::parse(bytesIn);
        r.xml = pdf::invoice_xml(doc);
        if (r.xml.empty()) throw Error(err::EInvoiceFormat, "Die PDF enthält keine E-Rechnung", json::object({{"container", json::quote("pdf")}}));
        // weitere Dateien in der PDF (außer der Rechnungs-XML)
        int n = 0;
        for (const pdf::Attachment& a : pdf::attachments(doc)) {
            if (!a.stream.is(pdf::Object::Type::Stream)) continue;
            const std::string data = doc.decode(a.stream);
            if (pdf::bytes_to_text(data) == r.xml) { r.invoiceFilename = a.filename.empty() ? a.name : a.filename; continue; }
            IncomingFile f;
            f.id = "pdf-" + std::to_string(++n);
            f.filename = a.filename.empty() ? a.name : a.filename;
            f.mimeType = a.mimeType;
            f.description = a.description;
            f.source = "pdf";
            f.data = data;
            r.files.push_back(std::move(f));
        }
    } else {
        r.container = "xml";
        r.xml = pdf::bytes_to_text(bytesIn);
        const std::string t = trim_bom(r.xml);
        if (t.empty() || t[0] != '<') throw Error(err::EInvoiceParse, "Weder XML noch PDF");
    }
    r.invoice = read(r.xml);
    // Anlagen aus der Rechnung (BG-24) vor die PDF-Anhänge
    std::vector<IncomingFile> own;
    if (V* att = member(r.invoice, "attachments"); att && att->is(T::Array)) {
        for (V& a : att->items) {
            const std::string content = jstr(&a, "content");
            if (content.empty()) continue;
            IncomingFile f;
            f.id = jstr(&a, "id");
            f.filename = jstr(&a, "filename");
            f.mimeType = jstr(&a, "mimeType");
            f.description = jstr(&a, "description");
            f.source = "invoice";
            try {
                f.data = base64_decode(content);
            } catch (const Error&) {
                continue;  // kaputter Anhang: bleibt im Modell, ist aber keine Datei
            }
            own.push_back(std::move(f));
        }
    }
    r.files.insert(r.files.begin(), own.begin(), own.end());
    return r;
}

const IncomingFile& find_incoming_file(const Incoming& in, const std::string& keyIn) {
    std::string key = keyIn;
    while (!key.empty() && key.back() == ' ') key.pop_back();
    if (!key.empty() && key.find_first_not_of("0123456789") == std::string::npos) {
        const size_t i = static_cast<size_t>(std::stoul(key));
        if (i >= 1 && i <= in.files.size()) return in.files[i - 1];
    }
    for (const IncomingFile& f : in.files)
        if (f.filename == key || f.id == key) return f;
    throw Error(err::EInvoiceAttachmentNotFound, "Anlage nicht gefunden: " + key,
                json::object({{"name", json::quote(key)}, {"count", json::number(static_cast<long long>(in.files.size()))}}));
}

std::string incoming_files_json(const Incoming& in) {
    std::vector<std::string> items;
    size_t i = 0;
    for (const IncomingFile& f : in.files) {
        std::vector<std::pair<std::string, std::string>> m = {{"index", json::number(static_cast<long long>(++i))},
                                                               {"id", json::quote(f.id)},
                                                               {"filename", json::quote(f.filename)},
                                                               {"mimeType", json::quote(f.mimeType)},
                                                               {"description", json::quote(f.description)},
                                                               {"source", json::quote(f.source)},
                                                               {"size", json::number(static_cast<long long>(f.data.size()))},
                                                               {"sha256", json::quote(sha256_hex(f.data))}};
        items.push_back(json::object(m));
    }
    return json::array(items);
}

std::string detect_json(const std::string& bytes) {
    const bool pdfFile = is_pdf(bytes);
    const std::string t = trim_bom(bytes);
    const std::string container = pdfFile ? "pdf" : (!t.empty() && t[0] == '<' ? "xml" : "other");
    try {
        const Incoming in = open_incoming(bytes);
        const V& inv = in.invoice;
        const std::string format = jstr(&inv, "format");
        std::vector<std::pair<std::string, std::string>> m = {
            {"isInvoice", json::boolean(true)},
            {"container", json::quote(in.container)},
            {"format", json::quote(format)},
            {"profile", json::quote(profile_name(format))},
            {"syntax", json::quote(jstr(&inv, "syntax"))},
            {"specificationId", json::quote(jstr(&inv, "specificationId"))},
            {"number", json::quote(s(&inv, "number"))},
            {"issueDate", json::quote(s(&inv, "issueDate"))},
            {"seller", json::quote(s(&inv, "seller.name"))},
            {"currency", json::quote(s(&inv, "currency"))},
            {"payable", json::quote(s(&inv, "totals.payable"))},
            {"attachments", json::number(static_cast<long long>(in.files.size()))}};
        if (!in.invoiceFilename.empty()) m.emplace_back("invoiceFilename", json::quote(in.invoiceFilename));
        return json::object(m);
    } catch (const Error& e) {
        return json::object({{"isInvoice", json::boolean(false)},
                             {"container", json::quote(container)},
                             {"reason", json::quote(e.what())},
                             {"code", json::quote(e.code)}});
    }
}

std::string receive_json(const Incoming& in, const json::Value* options) {
    V inv = in.invoice;
    const std::string format = jstr(&inv, "format");
    const std::string fmt = check_format(inv);
    std::vector<Finding> f = check(inv, fmt, false);
    // Schemaprüfung der empfangenen XML (Vorgabe an; {"schema": false} schaltet ab)
    std::string schemaName;
    bool schemaChecked = false;
    long long schemaErrors = 0;
    if (jflag(options, "schema", true) && !in.xml.empty()) {
        try {
            const std::vector<Finding> sf = schema_findings(in.xml, "auto", &schemaName);
            schemaErrors = static_cast<long long>(
                std::count_if(sf.begin(), sf.end(), [](const Finding& x) { return x.severity == "error"; }));
            f.insert(f.begin(), sf.begin(), sf.end());
            schemaChecked = true;
        } catch (const Error& e) {
            f.push_back({"XSD", "info", "", std::string("Schemaprüfung nicht möglich: ") + e.what()});
        }
    }
    long long errors = 0, warnings = 0, infos = 0;
    for (const Finding& x : f) {
        if (x.severity == "error") ++errors;
        else if (x.severity == "warning") ++warnings;
        else ++infos;
    }
    std::vector<std::pair<std::string, std::string>> checkMembers = {{"valid", json::boolean(errors == 0)},
                                                                     {"format", json::quote(fmt)},
                                                                     {"errors", json::number(errors)},
                                                                     {"warnings", json::number(warnings)},
                                                                     {"infos", json::number(infos)}};
    if (schemaChecked) {
        checkMembers.emplace_back("schema", json::quote(schemaName));
        checkMembers.emplace_back("schemaValid", json::boolean(schemaErrors == 0));
    }
    checkMembers.emplace_back("findings", findings_json(f, &inv));
    const std::string checkJson = json::object(checkMembers);
    // Kurzfassung zum Übernehmen in Felder (gerechnete Werte, wo die Rechnung keine angibt)
    Problems ignore;
    const V full = complete(inv, ignore);
    std::string iban;
    if (const V* acc = jarr(jobj(&full, "payment"), "accounts"); acc && !acc->items.empty()) iban = jstr(&acc->items[0], "iban");
    std::vector<std::pair<std::string, std::string>> sum;
    auto put = [&](const char* k, const std::string& v) { sum.emplace_back(k, json::quote(v)); };
    put("number", s(&full, "number"));
    put("typeCode", s(&full, "typeCode"));
    put("issueDate", s(&full, "issueDate"));
    put("dueDate", s(&full, "dueDate"));
    put("seller", s(&full, "seller.name"));
    put("sellerVatId", s(&full, "seller.vatId"));
    put("sellerTaxNumber", s(&full, "seller.taxNumber"));
    put("buyer", s(&full, "buyer.name"));
    put("buyerReference", s(&full, "buyerReference"));
    put("orderReference", s(&full, "orderReference"));
    put("currency", s(&full, "currency"));
    put("net", s(&full, "totals.net"));
    put("tax", s(&full, "totals.tax"));
    put("gross", s(&full, "totals.gross"));
    put("payable", s(&full, "totals.payable"));
    put("paymentMeans", s(&full, "payment.meansCode"));
    put("iban", iban);
    put("remittanceInformation", s(&full, "payment.remittanceInformation"));
    // Dublettenschlüssel: Verkäufer (USt-IdNr., Steuernummer oder Name), Nummer, Datum – unabhängig vom Format
    std::string who = s(&full, "seller.vatId");
    if (who.empty()) who = s(&full, "seller.taxNumber");
    if (who.empty()) who = s(&full, "seller.name");
    std::string whoKey;
    for (char c : upper_ascii(who))
        if (c != ' ' && c != '.' && c != '/' && c != '-') whoKey += c;
    const std::string dup = whoKey + "|" + upper_ascii(s(&full, "number")) + "|" + s(&full, "issueDate");
    // Modell ohne Anlageninhalt (die Dateien gibt es einzeln); mit {"content": true} vollständig
    if (!jflag(options, "content", false))
        if (V* att = member(inv, "attachments"); att && att->is(T::Array))
            for (V& a : att->items)
                if (a.is(T::Object))
                    a.members.erase(std::remove_if(a.members.begin(), a.members.end(),
                                                   [](const auto& mbr) { return mbr.first == "content"; }),
                                    a.members.end());
    std::vector<std::pair<std::string, std::string>> out = {
        {"format", json::quote(format)},
        {"profile", json::quote(profile_name(format))},
        {"syntax", json::quote(jstr(&inv, "syntax"))},
        {"specificationId", json::quote(jstr(&inv, "specificationId"))},
        {"container", json::quote(in.container)},
        {"sha256", json::quote(in.sha256)},
        {"xmlSha256", json::quote(sha256_hex(in.xml))},
        {"duplicateKey", json::quote(dup)},
        {"summary", json::object(sum)},
        {"check", checkJson},
        {"attachments", incoming_files_json(in)},
        {"invoice", json::serialize(inv)}};
    if (!in.invoiceFilename.empty()) out.emplace_back("invoiceFilename", json::quote(in.invoiceFilename));
    if (jflag(options, "xml", false)) out.emplace_back("xml", json::quote(in.xml));
    if (jflag(options, "view", true)) {
        V vopt = obj();
        set_str(vopt, "language", jstr(options, "language"));
        set(vopt, "check", boolean(true));
        set(vopt, "normalize", boolean(false));
        out.emplace_back("html", json::quote(view_html(in.invoice, &vopt)));
    }
    return json::object(out);
}

}  // namespace gfm::biz::einv
