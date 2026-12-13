// gFM Core – Modul XML: XPath 1.0 und Formatieren (libxml2)
//
// Ersetzt BE_XPath (Parameterfolge gleich: xml ; xpath { ; namespaces ; asText }) und BE_XMLTidy.
// Die Regeln für Treffer und Rückgabe stehen in src/xml/xml.h; der Vergleich mit BaseElements
// läuft über tools/be-vergleich.py in der Testdatei.
#include "../biz/biz_io.h"
#include "core/fmx.h"
#include "xml/xml.h"
#include "xml/xsd.h"

namespace gfm {
namespace {

std::string lf_to_cr(std::string s) {
    for (char& c : s)
        if (c == '\n') c = '\r';
    return s;
}

// GFM ( "XML.XPath" ; xml ; xpath { ; namensräume ; asText } )
// asText wie bei BE_XPath ohne Wirkung (0/1/True); "xml" liefert das innere XML des Treffers.
void xml_xpath(Context& ctx) {
    const std::string xml = ctx.args.text(0);
    const std::string expression = ctx.args.required(1, "xpath");
    const bool innerXml = utf::to_lower_ascii(ctx.args.text(3)) == "xml";
    set_text(ctx.result, xml::xpath_first(xml, expression, ctx.args.text(2), innerXml));
}

// GFM ( "XML.XPathAll" ; xml ; xpath { ; namensräume ; format } )   format: "json" (Vorgabe) | "lines"
void xml_xpath_all(Context& ctx) {
    const std::string xml = ctx.args.text(0);
    const std::string expression = ctx.args.required(1, "xpath");
    const std::string fmt = utf::to_lower_ascii(ctx.args.text(3, "json"));
    if (fmt != "json" && fmt != "lines")
        throw Error(err::InvalidParameter, "format muss \"json\" oder \"lines\" sein");
    const auto values = xml::xpath_all(xml, expression, ctx.args.text(2));
    if (fmt == "lines") {
        std::string out;
        for (size_t i = 0; i < values.size(); ++i) out += (i ? "\r" : "") + values[i];
        set_text(ctx.result, out);
    } else {
        std::vector<std::string> items;
        items.reserve(values.size());
        for (const auto& v : values) items.push_back(json::quote(v));
        set_text(ctx.result, json::array(items));
    }
}

// GFM ( "XML.Format" ; xml )   eingerückt, Zeilenende ¶
void xml_format(Context& ctx) {
    set_text(ctx.result, lf_to_cr(xml::format(ctx.args.text(0))));
}

std::string trim_ws(const std::string& s) {
    size_t a = 0;
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) a = 3;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// GFM ( "XML.Validate" ; xml { ; schema ; ausgabe } )
//   xml: Text, Container oder Pfad. schema: leer/"auto" (E-Rechnung nach dem Wurzelelement), eingebauter Name
//   (cii, ubl, ubl-invoice, ubl-creditnote, ebinterface; Aliase zugferd, factur-x, xrechnung-cii …), XSD als Text,
//   XSD-Datei als Container oder Pfad (dann mit include/import relativ zur Datei).
//   ausgabe: "json" (Vorgabe), "valid" → 1/0, "text" → eine Zeile je Fehler
void xml_validate(Context& ctx) {
    const bizio::Input in = bizio::load(ctx, 0, "xml", {"FILE", "MAIN"});
    if (in.bytes.compare(0, 5, "%PDF-") == 0)
        throw Error(err::InvalidParameter,
                    "Das ist eine PDF. Für ZUGFeRD/Factur-X: EInvoice.Check (prüft das Schema mit) oder die XML vorher mit PDF.InvoiceXML holen");
    xml::SchemaSource src;
    src.builtin = "auto";
    if (ctx.args.has(1) && (ctx.args.data(1).GetNativeType() == fmx::Data::kDTBinary || !ctx.args.text(1).empty())) {
        const bizio::Input s = bizio::load(ctx, 1, "schema", {"FILE", "MAIN"});
        const std::string t = trim_ws(s.bytes);
        if (s.fromText && !xml::builtin_schema_name(t).empty()) {
            src.builtin = t;
        } else if (!s.nativePath.empty()) {
            src.path = s.nativePath;
        } else if (!t.empty() && t[0] == '<') {
            src.text = s.bytes;
        } else {
            throw Error(err::InvalidParameter,
                        "schema: eingebauter Name (cii, ubl, ubl-invoice, ubl-creditnote, ebinterface, auto), XSD als Text, "
                        "Container oder Pfad erwartet",
                        json::object({{"schema", json::quote(t.substr(0, 200))}}));
        }
    }
    const std::string out = utf::to_lower_ascii(ctx.args.text(2, "json"));
    if (out != "json" && out != "valid" && out != "text")
        throw Error(err::InvalidParameter, "ausgabe muss \"json\", \"valid\" oder \"text\" sein");
    const xml::ValidationResult r = xml::validate(in.bytes, src);
    if (out == "valid") return set_number(ctx.result, r.valid ? 1 : 0);
    if (out == "text") {
        std::string t;
        for (const auto& is : r.errors) {
            if (!t.empty()) t += "\r";
            t += (is.line > 0 ? "Zeile " + std::to_string(is.line) + ": " : std::string()) +
                 (is.element.empty() ? std::string() : is.element + ": ") + is.message;
        }
        if (r.errorCount > r.errors.size()) t += "\r… und " + std::to_string(r.errorCount - r.errors.size()) + " weitere";
        return set_text(ctx.result, t);
    }
    set_text(ctx.result, xml::validation_json(r));
}

}  // namespace

void register_xml_module() {
    xml::init();
    const std::string all = "mac,win,linux";
    register_function({"XML.XPath", "XML.XPath ( xml ; xpath { ; namensräume ; asText } )",
                       "Erster XPath-Treffer als Text wie BE_XPath; namensräume: \"präfix=uri präfix2=uri2\"; asText \"xml\": inneres XML",
                       2, 4, all, true, xml_xpath});
    register_function({"XML.XPathAll", "XML.XPathAll ( xml ; xpath { ; namensräume ; format } )",
                       "Alle XPath-Treffer als JSON-Array (Vorgabe) oder Zeilen (format \"lines\")",
                       2, 4, all, true, xml_xpath_all});
    register_function({"XML.Format", "XML.Format ( xml )", "XML eingerückt ausgeben (Ersatz für BE_XMLTidy)",
                       1, 1, all, true, xml_format});
    register_function({"XML.Validate", "XML.Validate ( xml { ; schema ; ausgabe } )",
                       "Gegen ein XML-Schema prüfen: eingebaut CII D16B (ZUGFeRD/Factur-X, XRechnung), UBL 2.1, ebInterface 6.1 "
                       "oder eigene XSD; Fehler mit Zeile, Pfad und deutscher Meldung",
                       1, 3, all, true, xml_validate});
}

}  // namespace gfm
