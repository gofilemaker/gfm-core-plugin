// gFM Core – XML lesen nach lokalen Namen (siehe xml_reader.h)
#include "biz/xml_reader.h"

#include <libxml/parser.h>
#include <libxml/tree.h>

#include <climits>
#include <cstring>

namespace gfm::biz::xr {
namespace {

bool is_element(xmlNode* n) { return n && n->type == XML_ELEMENT_NODE; }
bool local_is(xmlNode* n, const char* local) {
    return is_element(n) && (!local || std::strcmp(local, "*") == 0 ||
                             std::strcmp(reinterpret_cast<const char*>(n->name), local) == 0);
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::strchr(" \t\r\n", s[a])) ++a;
    while (b > a && std::strchr(" \t\r\n", s[b - 1])) --b;
    return s.substr(a, b - a);
}

void collect_text(xmlNode* n, std::string& out) {
    for (xmlNode* c = n->children; c; c = c->next) {
        if (c->type == XML_TEXT_NODE || c->type == XML_CDATA_SECTION_NODE) {
            if (c->content) out += reinterpret_cast<const char*>(c->content);
        } else if (c->type == XML_ELEMENT_NODE) {
            collect_text(c, out);
        }
    }
}

std::vector<std::string> split_path(const std::string& p) {
    std::vector<std::string> parts;
    size_t s = 0;
    while (s <= p.size()) {
        const size_t e = p.find('/', s);
        const std::string part = p.substr(s, e == std::string::npos ? std::string::npos : e - s);
        if (!part.empty()) parts.push_back(part);
        if (e == std::string::npos) break;
        s = e + 1;
    }
    return parts;
}

void all_rec(xmlNode* n, const std::vector<std::string>& parts, size_t i, std::vector<Node>& out) {
    if (i == parts.size()) {
        out.emplace_back(n);
        return;
    }
    for (xmlNode* c = n->children; c; c = c->next)
        if (local_is(c, parts[i].c_str())) all_rec(c, parts, i + 1, out);
}

}  // namespace

std::string Node::name() const { return n_ ? reinterpret_cast<const char*>(n_->name) : ""; }
std::string Node::ns() const {
    return n_ && n_->ns && n_->ns->href ? reinterpret_cast<const char*>(n_->ns->href) : "";
}
Node Node::child(const char* local) const {
    if (!n_) return Node();
    for (xmlNode* c = n_->children; c; c = c->next)
        if (local_is(c, local)) return Node(c);
    return Node();
}
std::vector<Node> Node::children(const char* local) const {
    std::vector<Node> v;
    if (!n_) return v;
    for (xmlNode* c = n_->children; c; c = c->next)
        if (local_is(c, local)) v.emplace_back(c);
    return v;
}
Node Node::at(const std::string& path) const {
    Node n = *this;
    for (const std::string& part : split_path(path)) {
        if (!n) break;
        n = n.child(part.c_str());
    }
    return n;
}
std::vector<Node> Node::all(const std::string& path) const {
    std::vector<Node> out;
    if (n_) all_rec(n_, split_path(path), 0, out);
    return out;
}
std::string Node::text() const {
    if (!n_) return {};
    std::string s;
    collect_text(n_, s);
    return trim(s);
}
std::string Node::attr(const char* name) const {
    if (!n_) return {};
    xmlChar* v = xmlGetProp(n_, reinterpret_cast<const xmlChar*>(name));
    if (!v) return {};
    std::string s = reinterpret_cast<const char*>(v);
    xmlFree(v);
    return trim(s);
}
Node Node::parent() const { return n_ && is_element(n_->parent) ? Node(n_->parent) : Node(); }

void Doc::Free::operator()(_xmlDoc* d) const {
    if (d) xmlFreeDoc(d);
}
Doc::~Doc() = default;

Doc Doc::parse(const std::string& xmlIn, const err::Code& code) {
    std::string xml = xmlIn;
    if (xml.size() >= 3 && static_cast<unsigned char>(xml[0]) == 0xEF && static_cast<unsigned char>(xml[1]) == 0xBB &&
        static_cast<unsigned char>(xml[2]) == 0xBF)
        xml.erase(0, 3);
    if (xml.empty()) throw Error(code, "Kein XML übergeben");
    if (xml.size() > static_cast<size_t>(INT_MAX)) throw Error(code, "XML zu groß");
    xmlParserCtxt* ctxt = xmlNewParserCtxt();
    if (!ctxt) throw Error(err::OutOfMemory, "Kein Speicher für den XML-Parser");
    // Kodierung: aus der XML-Deklaration (Dateien); Text aus FileMaker ist UTF-8 und hat meist keine
    // abweichende Deklaration. Gültiges UTF-8 mit Deklaration ISO-8859-1 stammt aus FileMaker-Text.
    const char* enc = nullptr;
    if (utf::is_valid_utf8(xml)) {
        const std::string head = xml.substr(0, 200);
        if (head.find("encoding") != std::string::npos && head.find("UTF-8") == std::string::npos &&
            head.find("utf-8") == std::string::npos) {
            bool ascii = true;
            for (unsigned char c : xml)
                if (c >= 0x80) { ascii = false; break; }
            if (!ascii) enc = "UTF-8";
        }
    }
    xmlDoc* doc = xmlCtxtReadMemory(ctxt, xml.data(), static_cast<int>(xml.size()), "gfm.xml", enc,
                                    XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    if (!doc) {
        const xmlError* e = xmlCtxtGetLastError(ctxt);
        std::string msg = e && e->message ? trim(e->message) : "unbekannter Fehler";
        const int line = e ? e->line : 0;
        xmlFreeParserCtxt(ctxt);
        throw Error(code, "XML nicht lesbar: " + msg, json::object({{"line", json::number(line)}}));
    }
    xmlFreeParserCtxt(ctxt);
    Doc d;
    d.doc_.reset(doc);
    return d;
}

Node Doc::root() const { return Node(doc_ ? xmlDocGetRootElement(doc_.get()) : nullptr); }

}  // namespace gfm::biz::xr
