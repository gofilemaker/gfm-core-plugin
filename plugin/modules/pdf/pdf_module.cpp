// gFM Core – Modul PDF: PDF lesen (Info, Anhänge, E-Rechnungs-XML) und PDF/A-3b bzw. ZUGFeRD/Factur-X erzeugen.
// Ersetzt die DynaPDF-Aufrufe aus gFM (siehe docs/UMSTELLUNG.md, Abschnitt PDF). Plattformneutral, auch auf
// FileMaker Server nutzbar; kein Zustand zwischen Aufrufen (keine Handles wie DynaPDF.New/Release).
//
// Parameter "pdf": Container (Strom "PDF " oder "FILE") oder Pfad (FileMaker- oder nativer Pfad).
#include <filesystem>
#include <fstream>

#include "core/fmx.h"
#include "pdf/pdf.h"
#include "pdf/pdfa.h"

namespace gfm {
namespace {

namespace fs = std::filesystem;
constexpr std::uintmax_t kMaxFile = 512u * 1024 * 1024;

fs::path to_path(const std::string& utf8) {
#if defined(_WIN32)
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return fs::path(std::wstring(u.begin(), u.end()));
#else
    return fs::path(utf8);
#endif
}

std::string read_file(const std::string& path) {
    const fs::path p = to_path(path);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec))
        throw Error(err::FileNotFound, "Datei nicht gefunden", json::object({{"path", json::quote(path)}}));
    const std::uintmax_t size = fs::file_size(p, ec);
    if (ec) throw Error(err::IoError, "Dateigröße nicht lesbar", json::object({{"path", json::quote(path)}}));
    if (size > kMaxFile) throw Error(err::PdfTooLarge, "Datei größer als 512 MB", json::object({{"path", json::quote(path)}}));
    std::ifstream in(p, std::ios::binary);
    if (!in) throw Error(err::AccessDenied, "Datei nicht lesbar", json::object({{"path", json::quote(path)}}));
    std::string data(static_cast<size_t>(size), '\0');
    in.read(data.data(), static_cast<std::streamsize>(size));
    if (static_cast<std::uintmax_t>(in.gcount()) != size)
        throw Error(err::IoError, "Lesefehler", json::object({{"path", json::quote(path)}}));
    return data;
}

struct Input {
    std::string bytes;
    std::string filename;  // aus dem Container bzw. dem Pfad
};

// Container oder Pfad; streamTypes in der Reihenfolge der Bevorzugung
Input load_input(Context& ctx, fmx::uint32 i, const char* name, std::initializer_list<const char*> streamTypes,
                 const err::Code& notFound) {
    Input in;
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() == fmx::Data::kDTBinary) {
        if (d.IsEmpty()) throw Error(notFound, std::string("Container ist leer: ") + name);
        const ContainerData c = read_container(d, name);
        in.filename = c.filename;
        for (const char* t : streamTypes)
            if (const Stream* s = c.find(t); s && !s->bytes.empty()) {
                in.bytes.assign(reinterpret_cast<const char*>(s->bytes.data()), s->bytes.size());
                return in;
            }
        std::vector<std::string> types;
        for (const Stream& s : c.streams) types.push_back(json::quote(s.type));
        throw Error(notFound, std::string("Container enthält keine passende Datei: ") + name,
                    json::object({{"parameter", json::quote(name)}, {"streams", json::array(types)}}));
    }
    const std::string path = native_path(ctx, ctx.args.required(i, name));
    in.bytes = read_file(path);
    in.filename = to_path(path).filename().u8string();
    return in;
}

pdf::Document load_pdf(Context& ctx, fmx::uint32 i, std::string* filename = nullptr) {
    Input in = load_input(ctx, i, "pdf", {"PDF ", "FILE"}, err::PdfNotAPdf);
    if (filename) *filename = in.filename;
    return pdf::Document::parse(std::move(in.bytes));
}

std::string info_value(const pdf::Document& doc, const pdf::Object& info, const char* key) {
    if (!info.is(pdf::Object::Type::Dict)) return {};
    const pdf::Object* v = info.get(key);
    if (!v) return {};
    const pdf::Object r = doc.resolve(*v);
    return r.is(pdf::Object::Type::String) ? pdf::text_to_utf8(r.s) : std::string{};
}

using pdf::bytes_to_text;

std::string attachment_json(const pdf::Attachment& a, size_t index) {
    return json::object({{"index", json::number(static_cast<long long>(index))},
                         {"name", json::quote(a.name)},
                         {"filename", json::quote(a.filename)},
                         {"description", json::quote(a.description)},
                         {"mimeType", json::quote(a.mimeType)},
                         {"relationship", json::quote(a.relationship)},
                         {"size", json::number(a.size)},
                         {"modDate", json::quote(a.modDate)},
                         {"embedded", json::boolean(a.stream.is(pdf::Object::Type::Stream))},
                         {"inAF", json::boolean(a.inAF)}});
}

// GFM ( "PDF.Info" ; pdf )  → JSON
void pdf_info(Context& ctx) {
    const pdf::Document doc = load_pdf(ctx, 0);
    const pdf::Object info = doc.info();
    const pdf::XmpIds ids = pdf::read_xmp_ids(doc);
    auto date = [&](const char* k) {
        if (!info.is(pdf::Object::Type::Dict) || !info.get(k)) return std::string{};
        const pdf::Object r = doc.resolve(*info.get(k));
        return r.is(pdf::Object::Type::String) ? pdf::date_to_iso(r.s) : std::string{};
    };
    const size_t att = pdf::attachments(doc).size();
    std::vector<std::string> fonts;
    for (const std::string& f : pdf::fonts_not_embedded(doc)) fonts.push_back(json::quote(f));
    std::string einvoice = "null";
    if (!ids.invoiceFile.empty() || !ids.invoiceLevel.empty())
        einvoice = json::object({{"file", json::quote(ids.invoiceFile)},
                                 {"level", json::quote(ids.invoiceLevel)},
                                 {"version", json::quote(ids.invoiceVersion)}});
    set_text(ctx.result,
             json::object({{"version", json::quote(doc.header_version())},
                           {"pages", json::number(doc.page_count())},
                           {"title", json::quote(info_value(doc, info, "Title"))},
                           {"author", json::quote(info_value(doc, info, "Author"))},
                           {"subject", json::quote(info_value(doc, info, "Subject"))},
                           {"keywords", json::quote(info_value(doc, info, "Keywords"))},
                           {"creator", json::quote(info_value(doc, info, "Creator"))},
                           {"producer", json::quote(info_value(doc, info, "Producer"))},
                           {"created", json::quote(date("CreationDate"))},
                           {"modified", json::quote(date("ModDate"))},
                           {"pdfa", json::quote(ids.pdfaPart.empty() ? "" : ids.pdfaPart + ids.pdfaConformance)},
                           {"einvoice", einvoice},
                           {"attachments", json::number(static_cast<long long>(att))},
                           {"fontsNotEmbedded", json::array(fonts)},
                           {"repaired", json::boolean(doc.repaired())}}));
}

// GFM ( "PDF.Attachments" ; pdf )  → JSON-Array
void pdf_attachments(Context& ctx) {
    const pdf::Document doc = load_pdf(ctx, 0);
    std::vector<std::string> items;
    size_t k = 0;
    for (const pdf::Attachment& a : pdf::attachments(doc)) items.push_back(attachment_json(a, ++k));
    set_text(ctx.result, json::array(items));
}

const pdf::Attachment& find_attachment(const std::vector<pdf::Attachment>& list, const std::string& key) {
    for (const pdf::Attachment& a : list)
        if (a.name == key || a.filename == key) return a;
    const std::string low = utf::to_lower_ascii(key);
    for (const pdf::Attachment& a : list)
        if (utf::to_lower_ascii(a.name) == low || utf::to_lower_ascii(a.filename) == low) return a;
    bool digits = !key.empty() && key.size() < 9;
    for (char c : key) digits = digits && c >= '0' && c <= '9';
    if (digits) {
        const long n = std::stol(key);
        if (n >= 1 && static_cast<size_t>(n) <= list.size()) return list[static_cast<size_t>(n - 1)];
    }
    throw Error(err::PdfAttachmentNotFound, "Anhang nicht gefunden: " + key,
                json::object({{"name", json::quote(key)}, {"count", json::number(static_cast<long long>(list.size()))}}));
}

// GFM ( "PDF.Attachment" ; pdf ; name|nummer { ; ausgabe } )
//   nummer ab 1 (Reihenfolge wie PDF.Attachments); ausgabe: text (Vorgabe) | container | json | name | filename |
//   mimetype | description | size | relationship
void pdf_attachment(Context& ctx) {
    const pdf::Document doc = load_pdf(ctx, 0);
    const std::vector<pdf::Attachment> list = pdf::attachments(doc);
    const std::string key = ctx.args.required(1, "name");
    const pdf::Attachment& a = find_attachment(list, key);
    const std::string mode = utf::to_lower_ascii(ctx.args.text(2, "text"));
    size_t index = 1;
    for (const pdf::Attachment& x : list) { if (&x == &a) break; ++index; }
    if (mode == "json") return set_text(ctx.result, attachment_json(a, index));
    if (mode == "name") return set_text(ctx.result, a.name);
    if (mode == "filename") return set_text(ctx.result, a.filename);
    if (mode == "mimetype") return set_text(ctx.result, a.mimeType);
    if (mode == "description") return set_text(ctx.result, a.description);
    if (mode == "relationship") return set_text(ctx.result, a.relationship);
    if (mode != "text" && mode != "" && mode != "container" && mode != "size")
        throw Error(err::InvalidParameter, "ausgabe: text, container, json, name, filename, mimetype, description, size oder relationship",
                    json::object({{"ausgabe", json::quote(mode)}}));
    if (!a.stream.is(pdf::Object::Type::Stream))
        throw Error(err::PdfAttachmentNotFound, "Anhang ist nicht eingebettet: " + key);
    const std::string data = doc.decode(a.stream);
    if (mode == "size") return set_number(ctx.result, static_cast<long long>(data.size()));
    if (mode == "container") return set_file(ctx.result, "FILE", data, a.filename.empty() ? a.name : a.filename);
    set_text(ctx.result, bytes_to_text(data));
}

// GFM ( "PDF.InvoiceXML" ; pdf )  → XML der E-Rechnung als Text; "" ohne Rechnungsdaten
//   Suche: Dateiname aus den XMP-Daten, dann factur-x.xml, xrechnung.xml, zugferd-invoice.xml, ZUGFeRD-invoice.xml,
//   dann der erste XML-Anhang, dessen Wurzel eine Rechnung ist (CII oder UBL).
void pdf_invoice_xml(Context& ctx) {
    const pdf::Document doc = load_pdf(ctx, 0);
    set_text(ctx.result, pdf::invoice_xml(doc));
}

std::string result_name(const std::string& given, const std::string& input) {
    if (!given.empty()) return given;
    if (!input.empty()) return input;
    return "rechnung.pdf";
}

std::string load_icc(Context& ctx, fmx::uint32 i) {
    if (!ctx.args.has(i)) return {};
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() != fmx::Data::kDTBinary && ctx.args.text(i).empty()) return {};
    return load_input(ctx, i, "icc", {"FILE", "MAIN"}, err::InvalidParameter).bytes;
}

// Rechnungs-XML als Text oder als Container (XML-Datei). FileMaker-Text hat immer ¶ (CR) als Zeilenende;
// über einen Container kommen die Bytes unverändert in die PDF (z. B. CRLF aus einer XML-Datei).
std::string load_xml(Context& ctx, fmx::uint32 i) {
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() == fmx::Data::kDTBinary)
        return load_input(ctx, i, "xml", {"FILE", "MAIN"}, err::InvalidParameter).bytes;
    return ctx.args.required(i, "xml");
}

// Änderungen an der Vorlage ins Protokoll (Stufe info), z. B. "PDF.ToPDFA: ANNOTATION_FLAGS×2, WIDGET_ACTIONS×1"
void log_fixes(const char* fn, const pdf::PdfaResult& r) {
    if (r.fixes.empty()) return;
    std::string line = std::string(fn) + ": PDF/A-3b, Änderungen an der Vorlage: ";
    for (size_t k = 0; k < r.fixes.size(); ++k)
        line += (k ? ", " : "") + r.fixes[k].code + "\xC3\x97" + std::to_string(r.fixes[k].count);
    write_log("info", line);
}

// GFM ( "PDF.EInvoice" ; pdf ; xml { ; ergebnisname ; profil ; sprache ; icc } )  → PDF/A-3b-Container
void pdf_einvoice(Context& ctx) {
    std::string inName;
    const Input in = load_input(ctx, 0, "pdf", {"PDF ", "FILE"}, err::PdfNotAPdf);
    inName = in.filename;
    const std::string xml = load_xml(ctx, 1);
    pdf::PdfaOptions o;
    o.level = ctx.args.text(3);
    o.lang = ctx.args.text(4);
    o.icc = load_icc(ctx, 5);
    o.producer = std::string("gFM Core ") + kVersion;
    const pdf::PdfaResult r = pdf::make_pdfa3(in.bytes, xml, o);
    log_fixes("PDF.EInvoice", r);
    set_file(ctx.result, "PDF ", r.pdf, result_name(ctx.args.text(2), inName));
}

// GFM ( "PDF.ToPDFA" ; pdf { ; ergebnisname ; sprache ; icc } )  → PDF/A-3b-Container ohne Rechnungsdaten
void pdf_to_pdfa(Context& ctx) {
    const Input in = load_input(ctx, 0, "pdf", {"PDF ", "FILE"}, err::PdfNotAPdf);
    pdf::PdfaOptions o;
    o.lang = ctx.args.text(2);
    o.icc = load_icc(ctx, 3);
    o.producer = std::string("gFM Core ") + kVersion;
    const pdf::PdfaResult r = pdf::make_pdfa3(in.bytes, "", o);
    log_fixes("PDF.ToPDFA", r);
    set_file(ctx.result, "PDF ", r.pdf, result_name(ctx.args.text(1), in.filename));
}

// GFM ( "PDF.CheckPDFA" ; pdf { ; icc } )  → JSON: ob PDF.ToPDFA die PDF umwandeln kann, was es dabei ändert
// und was die Umwandlung verhindert (dieselbe Prüfung wie bei PDF.ToPDFA und PDF.EInvoice, ohne Ergebnis-PDF)
void pdf_check_pdfa(Context& ctx) {
    const Input in = load_input(ctx, 0, "pdf", {"PDF ", "FILE"}, err::PdfNotAPdf);
    pdf::PdfaOptions o;
    o.icc = load_icc(ctx, 1);
    const pdf::PdfaReport r = pdf::check_pdfa3(in.bytes, o);
    std::vector<std::string> fonts;
    for (const std::string& f : r.fontsNotEmbedded) fonts.push_back(json::quote(f));
    set_text(ctx.result, json::object({{"possible", json::boolean(r.possible())},
                                       {"pages", json::number(r.pages)},
                                       {"outputIntent", json::quote(r.outputIntent)},
                                       {"outputIntentSource", json::quote(r.outputIntentSource)},
                                       {"colorComponents", json::number(r.outputComponents)},
                                       {"fontsNotEmbedded", json::array(fonts)},
                                       {"problems", pdf::issues_json(r.problems)},
                                       {"fixes", pdf::issues_json(r.fixes)}}));
}

// GFM ( "PDF.InvoiceProfile" ; xml )  → JSON {family, level, filename, relationship, guideline, syntax}
void pdf_invoice_profile(Context& ctx) {
    const pdf::Profile p = pdf::detect_profile(load_xml(ctx, 0));
    set_text(ctx.result, json::object({{"family", json::quote(p.family)},
                                       {"level", json::quote(p.level)},
                                       {"filename", json::quote(p.filename)},
                                       {"relationship", json::quote(p.relationship)},
                                       {"guideline", json::quote(p.guideline)},
                                       {"syntax", json::quote(p.syntax)}}));
}

}  // namespace

void register_pdf_module() {
    const std::string all = "mac,win,linux";
    register_function({"PDF.Info", "PDF.Info ( pdf )",
                       "Version, Seiten, Metadaten, PDF/A- und E-Rechnungs-Kennung, Anzahl Anhänge (JSON)", 1, 1, all, true,
                       pdf_info});
    register_function({"PDF.Attachments", "PDF.Attachments ( pdf )", "Eingebettete Dateien als JSON-Array", 1, 1, all,
                       true, pdf_attachments});
    register_function({"PDF.Attachment", "PDF.Attachment ( pdf ; name|nummer { ; ausgabe } )",
                       "Eingebettete Datei als Text (UTF-8), Container oder einzelne Angabe", 2, 3, all, true,
                       pdf_attachment});
    register_function({"PDF.InvoiceXML", "PDF.InvoiceXML ( pdf )",
                       "XML einer ZUGFeRD-/Factur-X-/XRechnung-PDF; leer, wenn keine Rechnungsdaten enthalten sind", 1, 1,
                       all, true, pdf_invoice_xml});
    register_function({"PDF.InvoiceProfile", "PDF.InvoiceProfile ( xml )",
                       "Profil eines Rechnungs-XML (ZUGFeRD/Factur-X/XRechnung CII) als JSON", 1, 1, all, true,
                       pdf_invoice_profile});
    register_function({"PDF.EInvoice", "PDF.EInvoice ( pdf ; xml { ; ergebnisname ; profil ; sprache ; icc } )",
                       "PDF/A-3b mit eingebetteter Rechnung (ZUGFeRD/Factur-X/XRechnung CII, xml als Text oder Container) als Container", 2, 6, all,
                       true, pdf_einvoice});
    register_function({"PDF.ToPDFA", "PDF.ToPDFA ( pdf { ; ergebnisname ; sprache ; icc } )",
                       "PDF in PDF/A-3b umwandeln (Metadaten, OutputIntent) als Container", 1, 4, all, true, pdf_to_pdfa});
    register_function({"PDF.CheckPDFA", "PDF.CheckPDFA ( pdf { ; icc } )",
                       "Prüft, ob sich eine PDF in PDF/A-3b umwandeln lässt, und nennt Befunde und Änderungen (JSON)", 1, 2,
                       all, true, pdf_check_pdfa});
}

}  // namespace gfm
