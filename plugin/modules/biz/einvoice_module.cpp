// gFM Core – Modul E-Rechnung: lesen, rechnen, prüfen, erzeugen, in PDF/A-3 einbetten, anzeigen
//
// Ein JSON-Modell nach EN 16931 für alle Formate (docs/EINVOICE.md). Ersetzt in gFM den Aufbau der XRechnung/ZUGFeRD-
// XML aus Textbausteinen, das Lesen über BE_XPath und die DynaPDF-Kette (zusammen mit PDF.EInvoice).
#include <algorithm>

#include "biz/einvoice.h"
#include "biz_io.h"
#include "core/fmx.h"
#include "pdf/pdf.h"
#include "pdf/pdfa.h"

namespace gfm {
namespace {

std::string trim_left(const std::string& s) {
    size_t a = 0;
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) a = 3;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    return s.substr(a);
}

// XML aus Text, XML-Datei oder PDF (ZUGFeRD/Factur-X/XRechnung)
std::string xml_from_input(const bizio::Input& in) {
    if (in.bytes.compare(0, 5, "%PDF-") == 0) {
        const pdf::Document doc = pdf::Document::parse(in.bytes);
        const std::string xml = pdf::invoice_xml(doc);
        if (xml.empty()) throw Error(err::EInvoiceFormat, "Die PDF enthält keine E-Rechnung");
        return xml;
    }
    return pdf::bytes_to_text(in.bytes);
}

// Modell aus JSON, XML oder PDF; fromXml meldet, ob es aus einer empfangenen Rechnung gelesen wurde
json::Value model_arg(Context& ctx, fmx::uint32 i, bool* fromXml = nullptr, std::string* xmlOut = nullptr) {
    const bizio::Input in = bizio::load(ctx, i, "rechnung", {"FILE", "PDF ", "MAIN"});
    const std::string t = trim_left(in.bytes);
    if (fromXml) *fromXml = t.empty() || t[0] != '{';
    if (!t.empty() && t[0] == '{') {
        try {
            return json::parse(t);
        } catch (const Error& e) {
            throw Error(err::InvalidParameter, std::string("rechnung: ") + e.what(), e.detail);
        }
    }
    std::string xml = xml_from_input(in);
    json::Value v = biz::einv::read(xml);
    if (xmlOut) *xmlOut = std::move(xml);
    return v;
}

json::Value options_arg(Context& ctx, fmx::uint32 i) { return bizio::json_arg(ctx, i, "optionen", false); }

// GFM ( "EInvoice.SwissQR" ; rechnung { ; optionen ; pdf } )  → Daten der QR-Rechnung (JSON) oder mit output wie
// SwissQR.Bill (pdf, svg, json, payload, png); rechnung: Modell oder E-Rechnung (XML/PDF)
void einvoice_swissqr(Context& ctx) {
    const json::Value inv = model_arg(ctx, 0);
    const json::Value opt = options_arg(ctx, 1);
    const json::Value* o = opt.is(json::Value::Type::Object) ? &opt : nullptr;
    const json::Value bill = biz::einv::swissqr_bill(inv, o);
    const std::string out = utf::to_lower_ascii(biz::jstr(o, "output"));
    if (out.empty() || out == "data" || out == "daten") return set_text(ctx.result, json::serialize(bill));
    bizio::swissqr_output(ctx, bill, o, 2);
}
const json::Value* opt_ptr(const json::Value& v) { return v.is(json::Value::Type::Object) ? &v : nullptr; }

// GFM ( "EInvoice.Read" ; rechnung )   rechnung: XML (Text), XML- oder PDF-Datei als Container oder Pfad → Modell (JSON)
void einvoice_read(Context& ctx) {
    const bizio::Input in = bizio::load(ctx, 0, "rechnung", {"FILE", "PDF ", "MAIN"});
    set_text(ctx.result, json::serialize(biz::einv::read(xml_from_input(in))));
}

// GFM ( "EInvoice.Complete" ; rechnung )  → Modell mit gerechneten Positionsbeträgen, Steueraufschlüsselung und Summen
void einvoice_complete(Context& ctx) {
    biz::Problems p;
    const json::Value v = biz::einv::complete(model_arg(ctx, 0), p);
    set_text(ctx.result, json::serialize(v));
}

// GFM ( "EInvoice.Check" ; rechnung { ; format ; optionen } )
//   → {"valid":…, "errors":n, "warnings":n, "infos":n, "findings":[…]}
// optionen: {"normalize": true|false} – Vorgabe: true für JSON aus der eigenen Lösung, false für XML/PDF
void einvoice_check(Context& ctx) {
    bool fromXml = false;
    std::string xml;
    const json::Value inv = model_arg(ctx, 0, &fromXml, &xml);
    const json::Value opt = options_arg(ctx, 2);
    const bool normalize = biz::jflag(opt_ptr(opt), "normalize", !fromXml);
    std::vector<biz::einv::Finding> f = biz::einv::check(inv, ctx.args.text(1), normalize);
    // Schemaprüfung: Vorgabe bei XML-Eingabe an, beim Modell aus (dann wird die XML im angegebenen Format erzeugt).
    // "schema": true | false | Name (cii, ubl, ebinterface …)
    const json::Value* so = opt_ptr(opt) ? opt.get("schema") : nullptr;
    const bool schemaWanted = so ? !(so->is(json::Value::Type::Bool) && !so->b) && !(so->is(json::Value::Type::Null))
                                 : fromXml;
    std::string schemaName;
    bool schemaChecked = false;
    long long schemaErrors = 0;
    if (schemaWanted) {
        const std::string which = so && so->is(json::Value::Type::String) ? so->s : "auto";
        bool hasErrors = false;
        for (const auto& x : f) hasErrors = hasErrors || x.severity == "error";
        if (!fromXml && ctx.args.text(1).empty()) {
            f.push_back({"XSD", "info", "", "Schemaprüfung braucht ein Format (zweiter Parameter) oder eine XML-Rechnung"});
        } else if (!fromXml && hasErrors) {
            f.push_back({"XSD", "info", "", "Schemaprüfung übersprungen: erst die Fehler oben beheben, dann wird die XML erzeugt und geprüft"});
        } else {
            try {
                if (!fromXml) xml = biz::einv::create(inv, ctx.args.text(1), nullptr);
                const auto sf = biz::einv::schema_findings(xml, which, &schemaName);
                schemaErrors = static_cast<long long>(
                    std::count_if(sf.begin(), sf.end(), [](const auto& x) { return x.severity == "error"; }));
                f.insert(f.begin(), sf.begin(), sf.end());
                schemaChecked = true;
            } catch (const Error& e) {
                f.push_back({"XSD", "info", "", std::string("Schemaprüfung nicht möglich: ") + e.what()});
            }
        }
    }
    long long errors = 0, warnings = 0, infos = 0;
    for (const auto& x : f) {
        if (x.severity == "error") ++errors;
        else if (x.severity == "warning") ++warnings;
        else ++infos;
    }
    std::vector<std::pair<std::string, std::string>> out = {{"valid", json::boolean(errors == 0)},
                                                            {"errors", json::number(errors)},
                                                            {"warnings", json::number(warnings)},
                                                            {"infos", json::number(infos)}};
    if (schemaChecked) {
        out.emplace_back("schema", json::quote(schemaName));
        out.emplace_back("schemaValid", json::boolean(schemaErrors == 0));
    }
    out.emplace_back("findings", biz::einv::findings_json(f, &inv));
    set_text(ctx.result, json::object(out));
}

// GFM ( "EInvoice.Explain" { ; regel } )  → Erklärung einer Regel, eines Schlüssels oder einer BT-Nummer (JSON)
// Zuordnung im Kontext des aufrufenden Datensatzes: Formeln über ExprEnv::Evaluate, Listen über ExecuteFileSQL
// (typisiert: Datum und Zahl unabhängig vom Gebietsschema).
class FileMakerMapContext : public biz::einv::MapContext {
public:
    explicit FileMakerMapContext(Context& ctx) : ctx_(ctx) {}

    bool evaluate(const std::string& expression, biz::einv::MapValue& out, std::string& error) override {
        fmx::DataUniquePtr d;
        if (!eval(expression, *d, error)) return false;
        convert(*d, out);
        return true;
    }

    bool query(const std::string& file, const std::string& sql, const std::vector<std::string>& params,
               std::vector<std::vector<biz::einv::MapValue>>& rows, std::string& error) override {
        fmx::DataVectUniquePtr values;
        for (const std::string& p : params) {
            fmx::DataUniquePtr d;
            if (!eval(p, *d, error)) {
                error = "Parameter " + p + ": " + error;
                return false;
            }
            values->PushBack(*d);
        }
        const std::string f = file.empty() ? current_file_name(ctx_.env) : file;
        fmx::TextUniquePtr q, fn;
        assign_utf8(*q, sql);
        assign_utf8(*fn, f);
        fmx::RowVectUniquePtr result;
        const fmx::errcode e = ctx_.env.ExecuteFileSQL(*q, *fn, *values, *result);
        if (e != 0) {
            // Meldung der SQL-Engine („FQL0007/…“) holt nur die Textvariante
            fmx::DataUniquePtr msg;
            (void)ctx_.env.ExecuteFileSQLTextResult(*q, *fn, *values, *msg, 9, 13);
            const std::string m = to_utf8(msg->GetAsText());
            error = "FileMaker-SQL-Fehler " + std::to_string(e) + (m.empty() || m == "?" ? std::string() : ": " + m);
            return false;
        }
        for (fmx::uint32 r = 0; r < result->Size(); ++r) {
            const fmx::DataVect& row = result->At(r);
            std::vector<biz::einv::MapValue> out(row.Size());
            for (fmx::uint32 c = 0; c < row.Size(); ++c) convert(row.At(c), out[c]);
            rows.push_back(std::move(out));
        }
        return true;
    }

private:
    bool eval(const std::string& expression, fmx::Data& out, std::string& error) {
        fmx::TextUniquePtr e;
        assign_utf8(*e, expression);
        const fmx::errcode rc = ctx_.env.Evaluate(*e, out);
        if (rc == 0) {
            // FileMaker zeigt Formelfehler (z. B. fehlende Felder in manchen Kontexten) als „?“ – nie als Rechnungswert
            if (out.GetNativeType() != fmx::Data::kDTBinary && to_utf8(out.GetAsText()) == "?") {
                error = "Ausdruck liefert „?“ (Formelfehler oder Feld nicht erreichbar)";
                return false;
            }
            return true;
        }
        // Feldbezüge gelten im Kontext des aufrufenden Layouts (dessen Tabellenauftreten)
        const char* why = rc == 102 ? " (Feld fehlt)"
                          : rc == 106 ? " (Tabellenauftreten fehlt – im Kontext des aktuellen Layouts nicht erreichbar)"
                          : rc == 15  ? " (Division durch null)"
                          : rc == 1208 || rc == 1224 ? " (Funktion unbekannt)"
                          : rc >= 1200 && rc < 1300 ? " (Formel fehlerhaft)"
                                                    : "";
        error = "FileMaker-Fehler " + std::to_string(rc) + why;
        return false;
    }

    static void convert(const fmx::Data& d, biz::einv::MapValue& out) {
        using K = biz::einv::MapValue::Kind;
        out = biz::einv::MapValue{};
        if (d.IsEmpty()) return;
        const auto t = d.GetNativeType();
        if (t == fmx::Data::kDTBinary) {
            const ContainerData c = read_container(d, "feld");
            const Stream* s = nullptr;
            for (const char* type : {"FILE", "PDF ", "PNGf", "JPEG", "MAIN"})
                if ((s = c.find(type)) && !s->bytes.empty()) break;
            if (!s || s->bytes.empty()) return;
            out.kind = K::Binary;
            out.text = base64_encode(std::string(reinterpret_cast<const char*>(s->bytes.data()), s->bytes.size()));
            out.filename = c.filename;
            return;
        }
        const std::string text = to_utf8(d.GetAsText());
        if (t == fmx::Data::kDTDate || t == fmx::Data::kDTTimeStamp) {
            datetime::Parts p;
            if (date_parts(d, text, p)) {
                char buf[16];
                std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", p.year, p.month, p.day);
                out.kind = K::Date;
                out.text = buf;
                return;
            }
        }
        if (t == fmx::Data::kDTNumber || t == fmx::Data::kDTBoolean) {
            const std::string j = fm_number_to_json(text);
            if (!j.empty()) {
                out.kind = K::Number;
                out.text = j;
                return;
            }
        }
        if (text.empty()) return;
        out.kind = K::Text;
        out.text = text;
    }

    Context& ctx_;
};

// GFM ( "EInvoice.Map" ; zuordnung { ; optionen } )  → Modell (JSON) aus Feldern, Formeln, festen Werten und SQL-Listen
void einvoice_map(Context& ctx) {
    const json::Value mapping = bizio::json_arg(ctx, 0, "zuordnung", true);
    const json::Value opt = options_arg(ctx, 1);
    FileMakerMapContext mc(ctx);
    set_text(ctx.result, json::serialize(biz::einv::map_model(mapping, mc, opt_ptr(opt))));
}

void einvoice_explain(Context& ctx) { set_text(ctx.result, biz::einv::explain_json(ctx.args.text(0))); }

// GFM ( "EInvoice.Template" { ; format ; optionen } )  → Vorlage des Modells mit Beispielwerten (JSON)
void einvoice_template(Context& ctx) {
    const json::Value opt = options_arg(ctx, 1);
    if (biz::jflag(opt_ptr(opt), "mapping", false))
        return set_text(ctx.result, json::serialize(biz::einv::mapping_template(ctx.args.text(0), opt_ptr(opt))));
    set_text(ctx.result, json::serialize(biz::einv::template_model(ctx.args.text(0), opt_ptr(opt))));
}

// GFM ( "EInvoice.Create" ; rechnung ; format { ; optionen ; ziel } )  → XML (Text, Container oder Datei)
void einvoice_create(Context& ctx) {
    const json::Value inv = model_arg(ctx, 0);
    const json::Value opt = options_arg(ctx, 2);
    const std::string xml = biz::einv::create(inv, ctx.args.required(1, "format"), opt_ptr(opt));
    bizio::output(ctx, xml, xml, ctx.args.text(3));
}

std::string pdf_level(const std::string& format) {
    const std::string f = utf::to_lower_ascii(format);
    if (f.find("minimum") != std::string::npos) return "MINIMUM";
    if (f.find("basic-wl") != std::string::npos || f.find("basicwl") != std::string::npos) return "BASIC WL";
    if (f.find("basic") != std::string::npos) return "BASIC";
    if (f.find("extended") != std::string::npos) return "EXTENDED";
    if (f.find("xrechnung") != std::string::npos) return "XRECHNUNG";
    return "";  // aus dem XML
}

// GFM ( "EInvoice.PDF" ; pdf ; rechnung { ; format ; optionen ; ergebnisname } )  → PDF/A-3b mit eingebetteter Rechnung
// rechnung: Modell (JSON) – dann wird im Format (Vorgabe zugferd-en16931) erzeugt – oder fertiges CII-XML.
// optionen: wie EInvoice.Create, dazu "language" (PDF-Sprache) und "checks".
void einvoice_pdf(Context& ctx) {
    const bizio::Input pdfIn = bizio::load(ctx, 0, "pdf", {"PDF ", "FILE", "MAIN"});
    if (pdfIn.bytes.compare(0, 5, "%PDF-") != 0) throw Error(err::PdfNotAPdf, "Parameter pdf ist keine PDF");
    const bizio::Input inv = bizio::load(ctx, 1, "rechnung", {"FILE", "MAIN"});
    const json::Value opt = options_arg(ctx, 3);
    std::string format = ctx.args.text(2);
    const std::string t = trim_left(inv.bytes);
    std::string xml;
    if (!t.empty() && t[0] == '{') {
        if (format.empty()) format = "zugferd-en16931";
        if (utf::to_lower_ascii(format).find("ubl") != std::string::npos || utf::to_lower_ascii(format) == "peppol" ||
            utf::to_lower_ascii(format) == "ebinterface")
            throw Error(err::EInvoiceFormat, "In PDF/A-3 wird CII eingebettet (ZUGFeRD/Factur-X oder XRechnung CII)",
                        json::object({{"format", json::quote(format)}}));
        xml = biz::einv::create(json::parse(t), format, opt_ptr(opt));
    } else {
        xml = pdf::bytes_to_text(inv.bytes);
    }
    pdf::PdfaOptions o;
    o.level = pdf_level(format);
    o.lang = biz::jstr(&opt, "language");
    o.producer = std::string("gFM Core ") + kVersion;
    const pdf::PdfaResult r = pdf::make_pdfa3(pdfIn.bytes, xml, o);
    std::string name = ctx.args.text(4);
    if (name.empty()) name = pdfIn.filename.empty() ? "rechnung.pdf" : pdfIn.filename;
    set_file(ctx.result, "PDF ", r.pdf, name);
}

// GFM ( "EInvoice.View" ; rechnung { ; optionen } )  → HTML (für einen Webviewer: "data:text/html," & …)
// Eigene Modelle (JSON) werden vorher übersetzt, empfangene Rechnungen (XML/PDF) so gezeigt, wie sie sind.
void einvoice_view(Context& ctx) {
    bool fromXml = false;
    const json::Value inv = model_arg(ctx, 0, &fromXml);
    json::Value opt = options_arg(ctx, 1);
    if (!opt.is(json::Value::Type::Object)) opt = json::parse("{}");
    if (!opt.get("normalize")) {
        json::Value b;
        b.type = json::Value::Type::Bool;
        b.b = !fromXml;
        opt.members.emplace_back("normalize", b);
    }
    set_text(ctx.result, biz::einv::view_html(inv, &opt));
}

biz::einv::Incoming incoming_arg(Context& ctx, fmx::uint32 i) {
    const bizio::Input in = bizio::load(ctx, i, "rechnung", {"FILE", "PDF ", "MAIN"});
    return biz::einv::open_incoming(in.bytes);
}

// GFM ( "EInvoice.Detect" ; datei )  → {"isInvoice":…, "format", "profile", …}; wirft nicht bei fremden Dateien
void einvoice_detect(Context& ctx) {
    const bizio::Input in = bizio::load(ctx, 0, "datei", {"FILE", "PDF ", "MAIN"});
    set_text(ctx.result, biz::einv::detect_json(in.bytes));
}

// GFM ( "EInvoice.Receive" ; rechnung { ; optionen } )  → Modell, Kurzfassung, Prüfung, Anlagen, Prüfsumme, HTML
void einvoice_receive(Context& ctx) {
    const biz::einv::Incoming in = incoming_arg(ctx, 0);
    const json::Value opt = options_arg(ctx, 1);
    set_text(ctx.result, biz::einv::receive_json(in, opt_ptr(opt)));
}

// GFM ( "EInvoice.Attachments" ; rechnung )  → [{"index","id","filename","mimeType","description","source","size","sha256"}]
void einvoice_attachments(Context& ctx) { set_text(ctx.result, biz::einv::incoming_files_json(incoming_arg(ctx, 0))); }

// GFM ( "EInvoice.Attachment" ; rechnung ; nummer_oder_name { ; ausgabe } )
//   ausgabe: container (Vorgabe), base64, text, json
void einvoice_attachment(Context& ctx) {
    const biz::einv::Incoming in = incoming_arg(ctx, 0);
    const biz::einv::IncomingFile& f = biz::einv::find_incoming_file(in, ctx.args.required(1, "anlage"));
    const std::string mode = utf::to_lower_ascii(ctx.args.text(2, "container"));
    if (mode == "base64") return set_text(ctx.result, base64_encode(f.data));
    if (mode == "text") return set_text(ctx.result, pdf::bytes_to_text(f.data));
    if (mode == "json")
        return set_text(ctx.result, json::object({{"id", json::quote(f.id)},
                                                  {"filename", json::quote(f.filename)},
                                                  {"mimeType", json::quote(f.mimeType)},
                                                  {"description", json::quote(f.description)},
                                                  {"source", json::quote(f.source)},
                                                  {"size", json::number(static_cast<long long>(f.data.size()))},
                                                  {"sha256", json::quote(sha256_hex(f.data))}}));
    if (mode != "container" && !mode.empty())
        throw Error(err::InvalidParameter, "ausgabe: container, base64, text oder json", json::object({{"ausgabe", json::quote(mode)}}));
    std::string name = f.filename.empty() ? (f.id.empty() ? "anlage" : f.id) : f.filename;
    // nur der Dateiname, kein Pfad (Anlagen kommen von außen)
    const size_t slash = name.find_last_of("/\\:");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    if (name.empty()) name = "anlage";
    set_file(ctx.result, f.data.compare(0, 5, "%PDF-") == 0 ? "PDF " : "FILE", f.data, name);
}

// GFM ( "EInvoice.Formats" )  → Liste der Formate (¶)
void einvoice_formats(Context& ctx) {
    std::string list = biz::einv::formats_list(), out;
    for (size_t p = 0; p < list.size();) {
        size_t e = list.find(", ", p);
        if (e == std::string::npos) e = list.size();
        out += (out.empty() ? "" : "\r") + list.substr(p, e - p);
        p = e + 2;
    }
    set_text(ctx.result, out);
}

}  // namespace

void register_einvoice_module() {
    const std::string all = "mac,win,linux";
    register_function({"EInvoice.Read", "EInvoice.Read ( rechnung )",
                       "E-Rechnung lesen (XRechnung CII/UBL, ZUGFeRD 1/2, Factur-X, Peppol, ebInterface; XML oder PDF) → JSON",
                       1, 1, all, true, einvoice_read});
    register_function({"EInvoice.Complete", "EInvoice.Complete ( rechnung )",
                       "Positionsbeträge, Steueraufschlüsselung und Summen nach EN 16931 rechnen", 1, 1, all, true, einvoice_complete});
    register_function({"EInvoice.Check", "EInvoice.Check ( rechnung { ; format ; optionen } )",
                       "Pflichtangaben und Rechenregeln prüfen (BR-…, BR-DE-…) → JSON", 1, 3, all, true, einvoice_check});
    register_function({"EInvoice.Explain", "EInvoice.Explain ( { regel } )",
                       "Erklärung und Hinweis zu einer Prüfregel, einem Modellschlüssel oder einer BT-Nummer", 0, 1, all, true,
                       einvoice_explain});
    register_function({"EInvoice.Map", "EInvoice.Map ( zuordnung { ; optionen } )",
                       "Rechnungsmodell aus Feldern, Formeln, festen Werten und SQL-Listen des aktuellen Datensatzes", 1, 2, all,
                       true, einvoice_map});
    register_function({"EInvoice.Template", "EInvoice.Template ( { format ; optionen } )",
                       "Vorlage des Rechnungsmodells mit Beispielwerten für ein Format", 0, 2, all, true, einvoice_template});
    register_function({"EInvoice.Create", "EInvoice.Create ( rechnung ; format { ; optionen ; ziel } )",
                       "E-Rechnung erzeugen (XRechnung CII/UBL, ZUGFeRD/Factur-X, Peppol, ebInterface)", 2, 4, all, true,
                       einvoice_create});
    register_function({"EInvoice.PDF", "EInvoice.PDF ( pdf ; rechnung { ; format ; optionen ; ergebnisname } )",
                       "PDF/A-3b mit eingebetteter ZUGFeRD/Factur-X- bzw. XRechnung erzeugen", 2, 5, all, true, einvoice_pdf});
    register_function({"EInvoice.View", "EInvoice.View ( rechnung { ; optionen } )", "Lesbare HTML-Ansicht einer E-Rechnung",
                       1, 2, all, true, einvoice_view});
    register_function({"EInvoice.SwissQR", "EInvoice.SwissQR ( rechnung { ; optionen ; pdf } )",
                       "Schweizer QR-Rechnung aus dem E-Rechnungsmodell: Daten (JSON) oder direkt Zahlteil als PDF/SVG", 1, 3,
                       all, true, einvoice_swissqr});
    register_function({"EInvoice.Detect", "EInvoice.Detect ( datei )",
                       "Erkennt, ob eine Datei (XML oder PDF) eine E-Rechnung ist, und in welchem Format", 1, 1, all, true,
                       einvoice_detect});
    register_function({"EInvoice.Receive", "EInvoice.Receive ( rechnung { ; optionen } )",
                       "Eingangsrechnung in einem Aufruf: Modell, Kurzfassung, Prüfung, Anlagen, Prüfsumme, Ansicht", 1, 2, all,
                       true, einvoice_receive});
    register_function({"EInvoice.Attachments", "EInvoice.Attachments ( rechnung )",
                       "Anlagen einer E-Rechnung (in der XML und in der PDF) als JSON-Liste", 1, 1, all, true,
                       einvoice_attachments});
    register_function({"EInvoice.Attachment", "EInvoice.Attachment ( rechnung ; anlage { ; ausgabe } )",
                       "Eine Anlage als Container (oder Base64, Text, JSON)", 2, 3, all, true, einvoice_attachment});
    register_function({"EInvoice.Formats", "EInvoice.Formats", "Unterstützte Formate für EInvoice.Create", 0, 0, all, true,
                       einvoice_formats});
}

}  // namespace gfm
