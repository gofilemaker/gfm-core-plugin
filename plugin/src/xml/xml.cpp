// gFM Core – XML-Kern (siehe xml.h)
#include "xml/xml.h"

#include <climits>
#include <memory>

#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxml/xpath.h>
#include <libxml/xpathInternals.h>

#include "util/util.h"

namespace gfm::xml {
namespace {

// Kein XML_PARSE_NOENT (würde Entitäten ersetzen und externe nachladen), kein XML_PARSE_DTDLOAD,
// kein XML_PARSE_HUGE. NOERROR/NOWARNING: Meldungen nicht auf stderr, wir lesen sie am Kontext.
constexpr int kParseOptions = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;

struct FreeDoc { void operator()(xmlDoc* d) const { xmlFreeDoc(d); } };
struct FreeParser { void operator()(xmlParserCtxt* c) const { xmlFreeParserCtxt(c); } };
struct FreeXPathCtx { void operator()(xmlXPathContext* c) const { xmlXPathFreeContext(c); } };
struct FreeXPathComp { void operator()(xmlXPathCompExpr* c) const { xmlXPathFreeCompExpr(c); } };
struct FreeXPathObj { void operator()(xmlXPathObject* o) const { xmlXPathFreeObject(o); } };
struct FreeBuffer { void operator()(xmlBuffer* b) const { xmlBufferFree(b); } };
struct FreeXmlChar { void operator()(xmlChar* p) const { xmlFree(p); } };

using DocPtr = std::unique_ptr<xmlDoc, FreeDoc>;

std::string trim_message(const char* msg) {
    std::string m = msg ? msg : "";
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r' || m.back() == ' ')) m.pop_back();
    return m;
}

std::string to_string(const xmlChar* s) { return s ? std::string(reinterpret_cast<const char*>(s)) : std::string(); }

std::string owned(xmlChar* s) {
    std::unique_ptr<xmlChar, FreeXmlChar> guard(s);
    return to_string(s);
}

DocPtr parse(const std::string& xml, int extraOptions = 0) {
    if (xml.empty()) throw Error(err::XmlParseError, "Kein XML übergeben");
    if (xml.size() > static_cast<size_t>(INT_MAX)) throw Error(err::XmlParseError, "XML zu groß");
    std::unique_ptr<xmlParserCtxt, FreeParser> ctxt(xmlNewParserCtxt());
    if (!ctxt) throw Error(err::OutOfMemory, "Kein Speicher für den XML-Parser");
    // Text aus FileMaker ist immer Unicode und kommt hier als UTF-8 an; eine abweichende Angabe in
    // der XML-Deklaration (z. B. ISO-8859-1) beschreibt die ursprüngliche Datei, nicht diesen Text.
    xmlDoc* doc = xmlCtxtReadMemory(ctxt.get(), xml.data(), static_cast<int>(xml.size()), "gfm.xml", "UTF-8",
                                    kParseOptions | extraOptions);
    if (!doc) {
        const xmlError* e = xmlCtxtGetLastError(ctxt.get());
        std::string msg = e ? trim_message(e->message) : "unbekannter Fehler";
        throw Error(err::XmlParseError, "XML nicht lesbar: " + msg,
                    json::object({{"line", json::number(e ? e->line : 0)},
                                  {"column", json::number(e ? e->int2 : 0)},
                                  {"libxml2", json::quote(msg)}}));
    }
    return DocPtr(doc);
}

// Ab libxml2 2.12 bekommt der Fehlerrückruf ein const xmlError* (macOS bringt 2.9, Windows/Linux 2.15).
#if LIBXML_VERSION >= 21200
using XmlErrorArg = const xmlError*;
#else
using XmlErrorArg = xmlErrorPtr;
#endif

struct XPathErrors {
    std::string message;
    static void collect(void* user, XmlErrorArg e) {
        auto* self = static_cast<XPathErrors*>(user);
        if (e && e->message && self->message.empty()) self->message = trim_message(e->message);
    }
};

// Text eines Treffers nach den Regeln von xpath_first.
std::string node_value(xmlDoc* doc, xmlNode* node, bool innerXml) {
    if (!node) return "";
    if (node->type == XML_NAMESPACE_DECL) return to_string(reinterpret_cast<xmlNs*>(node)->href);
    if (innerXml && (node->type == XML_ELEMENT_NODE || node->type == XML_DOCUMENT_NODE)) {
        std::unique_ptr<xmlBuffer, FreeBuffer> buf(xmlBufferCreate());
        if (!buf) throw Error(err::OutOfMemory, "Kein Speicher für die XML-Ausgabe");
        for (xmlNode* c = node->children; c; c = c->next) xmlNodeDump(buf.get(), doc, c, 0, 0);
        return to_string(xmlBufferContent(buf.get()));
    }
    switch (node->type) {
        case XML_ELEMENT_NODE:
        case XML_ATTRIBUTE_NODE:
        case XML_DOCUMENT_NODE:
            // XPath-Zeichenkettenwert: aller Text darin (auch in Kindelementen, CDATA roh, Entitäten
            // aufgelöst, ohne Kommentare) – so liefert es BE_XPath (Vergleich 09.12.2026).
            return owned(xmlNodeGetContent(node));
        case XML_TEXT_NODE:
        case XML_CDATA_SECTION_NODE:
        case XML_COMMENT_NODE:
        case XML_PI_NODE:
            return to_string(node->content);
        default:
            return owned(xmlNodeGetContent(node));
    }
}

template <typename Fn>
void evaluate(const std::string& xml, const std::string& expression, const std::string& namespaces, Fn&& use) {
    if (expression.empty()) throw Error(err::MissingParameter, "XPath-Ausdruck fehlt");
    const auto nsList = parse_namespaces(namespaces);
    DocPtr doc = parse(xml);
    std::unique_ptr<xmlXPathContext, FreeXPathCtx> xc(xmlXPathNewContext(doc.get()));
    if (!xc) throw Error(err::OutOfMemory, "Kein Speicher für den XPath-Kontext");
    XPathErrors errors;
    xc->userData = &errors;
    xc->error = &XPathErrors::collect;
    for (const auto& ns : nsList) {
        if (xmlXPathRegisterNs(xc.get(), BAD_CAST ns.first.c_str(), BAD_CAST ns.second.c_str()) != 0)
            throw Error(err::InvalidParameter, "Namensraum nicht registrierbar: " + ns.first);
    }
    std::unique_ptr<xmlXPathCompExpr, FreeXPathComp> comp(xmlXPathCtxtCompile(xc.get(), BAD_CAST expression.c_str()));
    if (!comp)
        throw Error(err::XmlXPathError, "XPath-Ausdruck fehlerhaft: " + (errors.message.empty() ? expression : errors.message),
                    json::object({{"xpath", json::quote(expression)}, {"libxml2", json::quote(errors.message)}}));
    std::unique_ptr<xmlXPathObject, FreeXPathObj> res(xmlXPathCompiledEval(comp.get(), xc.get()));
    if (!res)
        throw Error(err::XmlXPathError, "XPath-Auswertung fehlgeschlagen: " + (errors.message.empty() ? expression : errors.message),
                    json::object({{"xpath", json::quote(expression)}, {"libxml2", json::quote(errors.message)}}));
    use(doc.get(), res.get());
}

std::string scalar(xmlXPathObject* res) {
    return owned(xmlXPathCastToString(res));
}

}  // namespace

void init() { xmlInitParser(); }

std::vector<std::pair<std::string, std::string>> parse_namespaces(const std::string& list) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t i = 0;
    const auto is_sep = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '|'; };
    while (i < list.size()) {
        while (i < list.size() && is_sep(static_cast<unsigned char>(list[i]))) ++i;
        size_t j = i;
        while (j < list.size() && !is_sep(static_cast<unsigned char>(list[j]))) ++j;
        if (j > i) {
            std::string entry = list.substr(i, j - i);
            const size_t eq = entry.find('=');
            if (eq == std::string::npos)
                throw Error(err::InvalidParameter, "Namensraum ohne \"=\": " + entry + " (erwartet präfix=uri)");
            std::string prefix = entry.substr(0, eq), uri = entry.substr(eq + 1);
            if (prefix.rfind("xmlns:", 0) == 0) prefix = prefix.substr(6);
            if (uri.size() >= 2 && (uri.front() == '"' || uri.front() == '\'') && uri.back() == uri.front())
                uri = uri.substr(1, uri.size() - 2);
            if (prefix.empty() || uri.empty())
                throw Error(err::InvalidParameter, "Namensraum unvollständig: " + entry + " (erwartet präfix=uri)");
            out.emplace_back(prefix, uri);
        }
        i = j;
    }
    return out;
}

std::string xpath_first(const std::string& xml, const std::string& expression, const std::string& namespaces,
                        bool innerXml) {
    std::string out;
    evaluate(xml, expression, namespaces, [&](xmlDoc* doc, xmlXPathObject* res) {
        if (res->type == XPATH_NODESET) {
            if (res->nodesetval && res->nodesetval->nodeNr > 0)
                out = node_value(doc, res->nodesetval->nodeTab[0], innerXml);
        } else {
            out = scalar(res);
        }
    });
    return out;
}

std::vector<std::string> xpath_all(const std::string& xml, const std::string& expression,
                                   const std::string& namespaces) {
    std::vector<std::string> out;
    evaluate(xml, expression, namespaces, [&](xmlDoc* doc, xmlXPathObject* res) {
        if (res->type == XPATH_NODESET) {
            if (!res->nodesetval) return;
            for (int k = 0; k < res->nodesetval->nodeNr; ++k)
                out.push_back(node_value(doc, res->nodesetval->nodeTab[k], false));
        } else {
            out.push_back(scalar(res));
        }
    });
    return out;
}

std::string format(const std::string& xml) {
    DocPtr doc = parse(xml, XML_PARSE_NOBLANKS);
    xmlChar* mem = nullptr;
    int size = 0;
    xmlDocDumpFormatMemoryEnc(doc.get(), &mem, &size, "UTF-8", 1);
    std::unique_ptr<xmlChar, FreeXmlChar> guard(mem);
    if (!mem) throw Error(err::OutOfMemory, "XML-Ausgabe fehlgeschlagen");
    std::string out(reinterpret_cast<const char*>(mem), static_cast<size_t>(size));
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

}  // namespace gfm::xml
