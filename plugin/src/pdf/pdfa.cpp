// gFM Core – PDF/A-3b und E-Rechnung (siehe pdfa.h)
#include "pdf/pdfa.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <set>

#include "gfm/errors.h"
#include "pdf/pdf.h"
#include "util/util.h"
#include "xml/xml.h"

namespace gfm::pdf {
namespace {

std::string trim(std::string s) {
    const char* ws = " \t\r\n";
    s.erase(0, s.find_first_not_of(ws));
    const size_t e = s.find_last_not_of(ws);
    s.erase(e == std::string::npos ? 0 : e + 1);
    return s;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string xml_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            case '\'': o += "&apos;"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20 && c != '\t' && c != '\n' && c != '\r') continue;
                o += c;
        }
    }
    return o;
}

// ---- ICC ---------------------------------------------------------------------------------------------
void be32(std::string& s, uint32_t v) {
    for (int k = 3; k >= 0; --k) s += static_cast<char>((v >> (8 * k)) & 0xFF);
}
void be16(std::string& s, uint16_t v) { s += static_cast<char>(v >> 8); s += static_cast<char>(v & 0xFF); }
void s15(std::string& s, double v) { be32(s, static_cast<uint32_t>(static_cast<int32_t>(std::lround(v * 65536.0)))); }
void pad4(std::string& s) { while (s.size() % 4) s += '\0'; }

std::string xyz_tag(double x, double y, double z) {
    std::string t = "XYZ ";
    be32(t, 0);
    s15(t, x); s15(t, y); s15(t, z);
    return t;
}

}  // namespace

std::string srgb_icc() {
    struct Tag { const char* sig; std::string data; };
    std::vector<Tag> tags;
    {
        const std::string text = "sRGB IEC61966-2.1 (gFM Core)";
        std::string d = "desc";
        be32(d, 0);
        be32(d, static_cast<uint32_t>(text.size() + 1));
        d += text;
        d += '\0';
        be32(d, 0);  // Unicode-Sprache
        be32(d, 0);  // Unicode-Anzahl
        be16(d, 0);  // ScriptCode
        d += '\0';   // ScriptCode-Anzahl
        d.append(67, '\0');
        tags.push_back({"desc", d});
    }
    {
        std::string d = "text";
        be32(d, 0);
        d += "No copyright, use freely";
        d += '\0';
        tags.push_back({"cprt", d});
    }
    tags.push_back({"wtpt", xyz_tag(0.9642, 1.0, 0.8249)});
    tags.push_back({"rXYZ", xyz_tag(0.4360747, 0.2225045, 0.0139322)});
    tags.push_back({"gXYZ", xyz_tag(0.3850649, 0.7168786, 0.0971045)});
    tags.push_back({"bXYZ", xyz_tag(0.1430804, 0.0606169, 0.7141733)});
    std::string curv = "curv";
    be32(curv, 0);
    be32(curv, 1024);
    for (int i = 0; i < 1024; ++i) {
        const double x = i / 1023.0;
        const double y = x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
        be16(curv, static_cast<uint16_t>(std::lround(y * 65535.0)));
    }
    // Tag-Tabelle: rTRC/gTRC/bTRC teilen sich die Daten
    const size_t count = tags.size() + 3;
    std::string body;
    std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> table;
    const uint32_t base = static_cast<uint32_t>(128 + 4 + 12 * count);
    for (const Tag& t : tags) {
        table.push_back({t.sig, {static_cast<uint32_t>(base + body.size()), static_cast<uint32_t>(t.data.size())}});
        body += t.data;
        pad4(body);
    }
    const uint32_t curvOff = static_cast<uint32_t>(base + body.size());
    body += curv;
    pad4(body);
    for (const char* sig : {"rTRC", "gTRC", "bTRC"}) table.push_back({sig, {curvOff, static_cast<uint32_t>(curv.size())}});
    std::string h;
    const uint32_t total = static_cast<uint32_t>(base + body.size());
    be32(h, total);
    be32(h, 0);              // CMM
    be32(h, 0x02100000);     // Version 2.1
    h += "mntr";
    h += "RGB ";
    h += "XYZ ";
    for (uint16_t v : {2026, 12, 9, 0, 0, 0}) be16(h, v);
    h += "acsp";
    be32(h, 0);              // Plattform
    be32(h, 0);              // Flags
    be32(h, 0);              // Hersteller
    be32(h, 0);              // Modell
    be32(h, 0); be32(h, 0);  // Attribute
    be32(h, 0);              // Rendering Intent: wahrnehmungsorientiert
    s15(h, 0.9642); s15(h, 1.0); s15(h, 0.8249);
    be32(h, 0);              // Ersteller
    h.append(16, '\0');      // Profil-ID (v2: leer)
    h.append(28, '\0');
    be32(h, static_cast<uint32_t>(count));
    for (const auto& [sig, off] : table) {
        h += sig;
        be32(h, off.first);
        be32(h, off.second);
    }
    return h + body;
}

std::string now_iso() {
    const std::time_t t = std::time(nullptr);
    std::tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &t);
    long off = 0;
    _get_timezone(&off);
    long gmtoff = -off + (lt.tm_isdst > 0 ? 3600 : 0);
#else
    localtime_r(&t, &lt);
    const long gmtoff = lt.tm_gmtoff;
#endif
    char b[64];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &lt);
    const long a = std::labs(gmtoff);
    char z[16];
    std::snprintf(z, sizeof z, "%c%02ld:%02ld", gmtoff < 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
    return std::string(b) + z;
}

std::string iso_to_pdf_date(const std::string& iso) {
    // YYYY-MM-DDTHH:MM:SS[(+|-)HH:MM|Z]
    std::string d = "D:";
    size_t p = 0;
    for (; p < iso.size() && p < 19; ++p)
        if (std::isdigit(static_cast<unsigned char>(iso[p]))) d += iso[p];
    if (p < iso.size()) {
        const char z = iso[p];
        if (z == 'Z') d += "Z";
        else if ((z == '+' || z == '-') && p + 5 < iso.size() + 1 && iso.size() >= p + 6)
            d += std::string(1, z) + iso.substr(p + 1, 2) + "'" + iso.substr(p + 4, 2) + "'";
    }
    return d;
}

// ---- Profil -------------------------------------------------------------------------------------------
Profile detect_profile(const std::string& xmlText) {
    xml::init();
    Profile pr;
    const std::string root = trim(xml::xpath_first(xmlText, "local-name(/*)", "", false));
    std::string id;
    if (root == "CrossIndustryInvoice") {
        pr.syntax = "CII";
        id = trim(xml::xpath_first(xmlText,
            "/*/*[local-name()='ExchangedDocumentContext']/*[local-name()='GuidelineSpecifiedDocumentContextParameter']"
            "/*[local-name()='ID']", "", false));
    } else if (root == "CrossIndustryDocument") {
        pr.syntax = "CII-D14";
        id = trim(xml::xpath_first(xmlText,
            "/*/*[local-name()='SpecifiedExchangedDocumentContext']/*[local-name()='GuidelineSpecifiedDocumentContextParameter']"
            "/*[local-name()='ID']", "", false));
    } else if (root == "Invoice" || root == "CreditNote") {
        throw Error(err::EInvoiceProfile,
                    "UBL-Rechnungen (XRechnung UBL, Peppol) werden nicht in PDFs eingebettet – nur CII (ZUGFeRD/Factur-X)",
                    json::object({{"root", json::quote(root)}}));
    } else {
        throw Error(err::EInvoiceProfile, "Kein Rechnungs-XML (CII) erkannt", json::object({{"root", json::quote(root)}}));
    }
    pr.guideline = id;
    const std::string low = [&] { std::string s = id; for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }();
    if (pr.syntax == "CII-D14" || low.rfind("urn:ferd:crossindustrydocument:invoice:1p0", 0) == 0) {
        pr.family = "zugferd1";
        pr.filename = "ZUGFeRD-invoice.xml";
        pr.relationship = "Alternative";
        if (low.find(":extended") != std::string::npos) pr.level = "EXTENDED";
        else if (low.find(":comfort") != std::string::npos) pr.level = "COMFORT";
        else if (low.find(":basic") != std::string::npos) pr.level = "BASIC";
        else throw Error(err::EInvoiceProfile, "ZUGFeRD-1-Profil nicht erkannt", json::object({{"guideline", json::quote(id)}}));
        return pr;
    }
    pr.family = "factur-x";
    pr.filename = "factur-x.xml";
    pr.relationship = "Alternative";
    if (low.find("urn:zugferd.de:2p0:") != std::string::npos) {
        // ZUGFeRD 2.0 (2019, abgelöst durch 2.1/Factur-X 1.0): eigener XMP-Namensraum und Dateiname
        pr.family = "zugferd2";
        pr.filename = "zugferd-invoice.xml";
        if (low.find(":minimum") != std::string::npos) { pr.level = "MINIMUM"; pr.relationship = "Data"; }
        else if (low.find(":basicwl") != std::string::npos) { pr.level = "BASIC WL"; pr.relationship = "Data"; }
        else if (low.find(":basic") != std::string::npos) pr.level = "BASIC";
        else if (low.find(":extended") != std::string::npos) pr.level = "EXTENDED";
        else throw Error(err::EInvoiceProfile, "ZUGFeRD-2.0-Profil nicht erkannt", json::object({{"guideline", json::quote(id)}}));
    } else if (low.find("xrechnung") != std::string::npos) {
        pr.level = "XRECHNUNG";
        pr.filename = "xrechnung.xml";
    } else if (low.find("factur-x.eu:1p0:minimum") != std::string::npos) {
        pr.level = "MINIMUM";
        pr.relationship = "Data";
    } else if (low.find("factur-x.eu:1p0:basicwl") != std::string::npos) {
        pr.level = "BASIC WL";
        pr.relationship = "Data";
    } else if (low.find("factur-x.eu:1p0:basic") != std::string::npos) {
        pr.level = "BASIC";
    } else if (low.find("extended") != std::string::npos) {
        pr.level = "EXTENDED";
    } else if (low == "urn:cen.eu:en16931:2017" || low.rfind("urn:cen.eu:en16931:2017#compliant#", 0) == 0 ||
               low.rfind("urn:cen.eu:en16931:2017#conformant#", 0) == 0) {
        pr.level = "EN 16931";
    } else {
        throw Error(err::EInvoiceProfile, "Profil nicht erkannt: " + id, json::object({{"guideline", json::quote(id)}}));
    }
    return pr;
}

XmpIds read_xmp_ids(const Document& doc) {
    XmpIds ids;
    const Object cat = doc.catalog();
    const Object md = doc.resolve(cat.get("Metadata") ? *cat.get("Metadata") : Object::null());
    if (!md.is(Object::Type::Stream)) return ids;
    std::string xmp;
    try { xmp = doc.decode(md); } catch (const Error&) { return ids; }
    xml::init();
    auto value = [&](const char* nsCond, const char* name) {
        const std::string cond = std::string("local-name()='") + name + "' and (" + nsCond + ")";
        try {
            return trim(xml::xpath_first(xmp, "string((//*[" + cond + "] | //@*[" + cond + "])[1])", "", false));
        } catch (const Error&) {
            return std::string{};
        }
    };
    const char* pdfa = "namespace-uri()='http://www.aiim.org/pdfa/ns/id/'";
    const char* inv = "namespace-uri()='urn:factur-x:pdfa:CrossIndustryDocument:invoice:1p0#' or "
                      "namespace-uri()='urn:zugferd:pdfa:CrossIndustryDocument:invoice:2p0#' or "
                      "namespace-uri()='urn:ferd:pdfa:CrossIndustryDocument:invoice:1p0#'";
    ids.pdfaPart = value(pdfa, "part");
    ids.pdfaConformance = value(pdfa, "conformance");
    ids.invoiceFile = value(inv, "DocumentFileName");
    ids.invoiceLevel = value(inv, "ConformanceLevel");
    ids.invoiceVersion = value(inv, "Version");
    return ids;
}

// ---- PDF/A-3 -----------------------------------------------------------------------------------------
namespace {

struct Meta {
    std::string title, author, subject, keywords, creator, producer, created, modified;
};

std::string xmp_packet(const Meta& m, const Profile* pr) {
    std::string x;
    x += "<?xpacket begin=\"\xEF\xBB\xBF\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>\n";
    x += "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n";
    x += "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n";
    x += "<rdf:Description rdf:about=\"\" xmlns:pdfaid=\"http://www.aiim.org/pdfa/ns/id/\">"
         "<pdfaid:part>3</pdfaid:part><pdfaid:conformance>B</pdfaid:conformance></rdf:Description>\n";
    x += "<rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
         "<dc:format>application/pdf</dc:format>";
    if (!m.title.empty())
        x += "<dc:title><rdf:Alt><rdf:li xml:lang=\"x-default\">" + xml_escape(m.title) + "</rdf:li></rdf:Alt></dc:title>";
    if (!m.author.empty()) x += "<dc:creator><rdf:Seq><rdf:li>" + xml_escape(m.author) + "</rdf:li></rdf:Seq></dc:creator>";
    if (!m.subject.empty())
        x += "<dc:description><rdf:Alt><rdf:li xml:lang=\"x-default\">" + xml_escape(m.subject) +
             "</rdf:li></rdf:Alt></dc:description>";
    x += "</rdf:Description>\n";
    x += "<rdf:Description rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\">";
    if (!m.creator.empty()) x += "<xmp:CreatorTool>" + xml_escape(m.creator) + "</xmp:CreatorTool>";
    x += "<xmp:CreateDate>" + m.created + "</xmp:CreateDate><xmp:ModifyDate>" + m.modified +
         "</xmp:ModifyDate><xmp:MetadataDate>" + m.modified + "</xmp:MetadataDate></rdf:Description>\n";
    x += "<rdf:Description rdf:about=\"\" xmlns:pdf=\"http://ns.adobe.com/pdf/1.3/\">";
    x += "<pdf:Producer>" + xml_escape(m.producer) + "</pdf:Producer>";
    if (!m.keywords.empty()) x += "<pdf:Keywords>" + xml_escape(m.keywords) + "</pdf:Keywords>";
    x += "</rdf:Description>\n";
    if (pr) {
        const bool z1 = pr->family == "zugferd1", z2 = pr->family == "zugferd2";
        const std::string ns = z1   ? "urn:ferd:pdfa:CrossIndustryDocument:invoice:1p0#"
                               : z2 ? "urn:zugferd:pdfa:CrossIndustryDocument:invoice:2p0#"
                                    : "urn:factur-x:pdfa:CrossIndustryDocument:invoice:1p0#";
        const std::string pre = z1 || z2 ? "zf" : "fx";
        x += "<rdf:Description rdf:about=\"\" xmlns:" + pre + "=\"" + ns + "\">";
        x += "<" + pre + ":DocumentType>INVOICE</" + pre + ":DocumentType>";
        x += "<" + pre + ":DocumentFileName>" + xml_escape(pr->filename) + "</" + pre + ":DocumentFileName>";
        x += "<" + pre + ":Version>1.0</" + pre + ":Version>";
        x += "<" + pre + ":ConformanceLevel>" + xml_escape(pr->level) + "</" + pre + ":ConformanceLevel>";
        x += "</rdf:Description>\n";
        x += "<rdf:Description rdf:about=\"\" xmlns:pdfaExtension=\"http://www.aiim.org/pdfa/ns/extension/\" "
             "xmlns:pdfaSchema=\"http://www.aiim.org/pdfa/ns/schema#\" "
             "xmlns:pdfaProperty=\"http://www.aiim.org/pdfa/ns/property#\">\n"
             "<pdfaExtension:schemas><rdf:Bag><rdf:li rdf:parseType=\"Resource\">\n";
        x += std::string("<pdfaSchema:schema>") + (z1 || z2 ? "ZUGFeRD PDFA Extension Schema" : "Factur-X PDFA Extension Schema") +
             "</pdfaSchema:schema>\n";
        x += "<pdfaSchema:namespaceURI>" + ns + "</pdfaSchema:namespaceURI>\n";
        x += "<pdfaSchema:prefix>" + pre + "</pdfaSchema:prefix>\n";
        x += "<pdfaSchema:property><rdf:Seq>\n";
        const char* props[][2] = {{"DocumentFileName", "name of the embedded XML invoice file"},
                                  {"DocumentType", "INVOICE"},
                                  {"Version", "The actual version of the standard applying to the embedded XML document"},
                                  {"ConformanceLevel", "The conformance level of the embedded XML document"}};
        for (const auto& pp : props)
            x += std::string("<rdf:li rdf:parseType=\"Resource\"><pdfaProperty:name>") + pp[0] +
                 "</pdfaProperty:name><pdfaProperty:valueType>Text</pdfaProperty:valueType>"
                 "<pdfaProperty:category>external</pdfaProperty:category><pdfaProperty:description>" + pp[1] +
                 "</pdfaProperty:description></rdf:li>\n";
        x += "</rdf:Seq></pdfaSchema:property>\n</rdf:li></rdf:Bag></pdfaExtension:schemas>\n</rdf:Description>\n";
    }
    x += "</rdf:RDF>\n</x:xmpmeta>\n";
    x.append(20, ' ');  // etwas Platz für spätere Änderungen an Ort und Stelle
    x += "\n<?xpacket end=\"w\"?>";
    return x;
}

std::string info_text(const Document& doc, const Object& info, const char* key) {
    if (!info.is(Object::Type::Dict)) return {};
    const Object* v = info.get(key);
    if (!v) return {};
    const Object r = doc.resolve(*v);
    return r.is(Object::Type::String) ? text_to_utf8(r.s) : std::string{};
}

int icc_components(const std::string& icc) {
    if (icc.size() < 128) throw Error(err::InvalidParameter, "ICC-Profil zu kurz");
    const std::string cs = icc.substr(16, 4);
    if (cs == "RGB ") return 3;
    if (cs == "CMYK") return 4;
    if (cs == "GRAY") return 1;
    throw Error(err::InvalidParameter, "ICC-Profil mit nicht unterstütztem Farbraum: " + cs);
}

std::string id_bytes(const std::string& seed) {
    const std::string hex = sha256_hex(seed).substr(0, 32);
    std::string b;
    for (size_t k = 0; k + 1 < hex.size(); k += 2) b += static_cast<char>(std::stoi(hex.substr(k, 2), nullptr, 16));
    return b;
}

}  // namespace

namespace {
// Alle direkt (ohne Referenz) enthaltenen Dictionaries eines Objekts, das Objekt selbst eingeschlossen
void each_direct_dict(const Object& o, const std::function<void(const Object&)>& fn, int depth = 0) {
    if (depth > 32) return;
    if (o.is(Object::Type::Dict) || o.is(Object::Type::Stream)) {
        fn(o);
        for (const auto& kv : *o.dict) each_direct_dict(kv.second, fn, depth + 1);
    } else if (o.is(Object::Type::Array)) {
        for (const Object& x : *o.arr) each_direct_dict(x, fn, depth + 1);
    }
}
}  // namespace

std::vector<std::string> fonts_not_embedded(const Document& doc) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    std::vector<Object> fonts;
    for (const auto& [num, obj] : doc.reachable({}, doc.trailer())) {
        (void)num;
        each_direct_dict(obj, [&](const Object& d) {
            if (d.get("Type") && d.get("Type")->is_name("Font")) fonts.push_back(d);
        });
    }
    for (const Object& o : fonts) {
        const Object* st = o.get("Subtype");
        if (!st || !(st->is_name("Type1") || st->is_name("MMType1") || st->is_name("TrueType") ||
                     st->is_name("CIDFontType0") || st->is_name("CIDFontType2")))
            continue;
        const Object fd = doc.resolve(o.get("FontDescriptor") ? *o.get("FontDescriptor") : Object::null());
        const bool embedded = fd.is(Object::Type::Dict) && (fd.get("FontFile") || fd.get("FontFile2") || fd.get("FontFile3"));
        if (embedded) continue;
        const Object bf = doc.resolve(o.get("BaseFont") ? *o.get("BaseFont") : Object::null());
        const std::string name = bf.is(Object::Type::Name) ? bf.s : "(ohne Namen)";
        if (seen.insert(name).second) out.push_back(name);
    }
    return out;
}

// ===================================================================================== PDF/A-Prüfung
// Regeln der ISO 19005-2/-3 (Abschnittsnummern wie in den veraPDF-Regeln), soweit sie sich ohne Neuzeichnen
// prüfen lassen. Behebbar ist nur, was das Aussehen der Seiten nicht ändert; alles andere ist ein Befund,
// der die Umwandlung verhindert.
namespace {

using Type = Object::Type;

Object clone(const Object& o) {
    if (o.is(Type::Dict)) return Object::dictionary(*o.dict);
    if (o.is(Type::Array)) return Object::array(*o.arr);
    if (o.is(Type::Stream)) {
        Object s = Object::stream(*o.dict, std::string());
        s.data = o.data;
        return s;
    }
    return o;
}

bool is_dict(const Object& o) { return o.is(Type::Dict) || o.is(Type::Stream); }

// Kopf eines ICC-Profils prüfen (6.2.3, 6.2.4.2): Geräteklasse prtr/mntr, Farbraum GRAY/RGB/CMYK, Version ≤ 4
bool icc_usable(const std::string& icc, std::string* why) {
    auto no = [&](const std::string& w) { if (why) *why = w; return false; };
    if (icc.size() < 128) return no("zu kurz");
    const std::string cls = icc.substr(12, 4), cs = icc.substr(16, 4);
    if (cls != "prtr" && cls != "mntr") return no("Geräteklasse " + cls + " (PDF/A verlangt prtr oder mntr)");
    if (cs != "RGB " && cs != "CMYK" && cs != "GRAY") return no("Farbraum " + cs + " (PDF/A verlangt GRAY, RGB oder CMYK)");
    if (static_cast<unsigned char>(icc[8]) > 4) return no("Version " + std::to_string(static_cast<unsigned char>(icc[8])) + " (höchstens 4)");
    return true;
}

bool mime_ok(const std::string& m) {
    const size_t slash = m.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= m.size() || m.find('/', slash + 1) != std::string::npos)
        return false;
    for (char c : m)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '+' || c == '.' || c == '/'))
            return false;
    return true;
}

class Issues {
public:
    std::vector<PdfaIssue> problems, fixes;
    void problem(const char* code, const char* rule, const std::string& msg, int page = 0) {
        add(problems, code, rule, msg, page);
    }
    void fix(const char* code, const char* rule, const std::string& msg, int page = 0) { add(fixes, code, rule, msg, page); }

private:
    static void add(std::vector<PdfaIssue>& list, const char* code, const char* rule, const std::string& msg, int page) {
        for (PdfaIssue& i : list)
            if (i.code == code) {
                ++i.count;
                add_page(i, page);
                return;
            }
        PdfaIssue i;
        i.code = code;
        i.rule = rule;
        i.message = msg;
        i.count = 1;
        add_page(i, page);
        list.push_back(std::move(i));
    }
    static void add_page(PdfaIssue& i, int page) {
        if (page <= 0 || i.pages.size() >= 20) return;
        if (std::find(i.pages.begin(), i.pages.end(), page) == i.pages.end()) i.pages.push_back(page);
    }
};

// Standardfarbräume (DefaultRGB/-CMYK/-Gray) der aktuellen Ressourcen: machen Gerätefarben geräteunabhängig
struct Defaults {
    bool rgb = false, cmyk = false, gray = false;
    int mask() const { return (rgb ? 1 : 0) | (cmyk ? 2 : 0) | (gray ? 4 : 0); }
};

const std::set<std::string>& content_operators() {
    static const std::set<std::string> ops = {
        "b",  "B",  "b*", "B*", "BDC", "BI", "BMC", "BT", "BX", "c",  "cm", "CS", "cs", "d",  "d0", "d1", "Do", "DP",
        "EI", "EMC", "ET", "EX", "f",  "F",  "f*", "G",  "g",  "gs", "h",  "i",  "ID", "j",  "J",  "K",  "k",  "l",
        "m",  "M",  "MP", "n",  "q",  "Q",  "re", "RG", "rg", "ri", "s",  "S",  "SC", "sc", "SCN", "scn", "sh", "T*",
        "Tc", "Td", "TD", "Tf", "Tj", "TJ", "TL", "Tm", "Tr", "Ts", "Tw", "Tz", "v",  "w",  "W",  "W*", "y",  "'",  "\""};
    return ops;
}

bool intent_ok(const std::string& n) {
    return n == "RelativeColorimetric" || n == "AbsoluteColorimetric" || n == "Perceptual" || n == "Saturation";
}

bool blend_ok(const std::string& n) {
    static const std::set<std::string> bm = {"Normal",     "Compatible", "Multiply",   "Screen",     "Overlay",
                                             "Darken",     "Lighten",    "ColorDodge", "ColorBurn",  "HardLight",
                                             "SoftLight",  "Difference", "Exclusion",  "Hue",        "Saturation",
                                             "Color",      "Luminosity"};
    return bm.count(n) > 0;
}

class Conformance {
public:
    Conformance(const Document& doc, std::map<int, Object>& changes, const std::function<Object(Object)>& add,
                Object& cat, int catNum, int components, Issues& is)
        : doc_(doc), changes_(changes), add_(add), cat_(cat), catNum_(catNum), components_(components), is_(is) {}

    int annotationsFixed = 0;
    std::vector<Object> annotationFiles;  // Filespecs (Referenzen) aus Dateianhang-Anmerkungen
    std::set<int> associated;             // Filespecs, die über ein /AF-Array (Seite, Anmerkung, XObject) verknüpft sind

    void run() {
        streams_and_metadata();
        catalog();
        permissions();
        pages();
        acroform();
        optional_content();
        outlines();
        if (signed_)
            is_.problem("SIGNED", "6.4.3",
                        "Die PDF ist digital signiert; die Umwandlung würde die Signatur ungültig machen. "
                        "Die unsignierte Fassung umwandeln und danach signieren");
    }

    // Aktuelle Fassung eines Objekts (ersetzt oder aus der Datei)
    Object get(const Object& o) const {
        if (o.is(Type::Ref)) {
            auto it = changes_.find(o.ref.num);
            if (it != changes_.end()) return it->second;
        }
        return doc_.resolve(o);
    }
    Object getk(const Object& d, const char* k) const {
        const Object* v = is_dict(d) ? d.get(k) : nullptr;
        return v ? get(*v) : Object::null();
    }

    // Filespec mit eingebetteter Datei PDF/A-3-konform machen (6.8): F und UF, AFRelationship, MIME-Typ.
    // Liefert die Referenz (direkte Filespecs werden indirekt, damit /AF auf sie zeigen kann).
    Object filespec(const Object& in) {
        const Object fs = get(in);
        if (!fs.is(Type::Dict)) return in;
        const Object ef = getk(fs, "EF");
        if (!ef.is(Type::Dict)) return in;
        Object nfs = clone(fs);
        bool ch = false;
        const Object f = getk(fs, "F"), uf = getk(fs, "UF");
        if (!f.is(Type::String) || !uf.is(Type::String)) {
            const std::string name = uf.is(Type::String) ? uf.s : f.is(Type::String) ? f.s : std::string("Anhang");
            if (!f.is(Type::String)) nfs.set("F", Object::string(name));
            if (!uf.is(Type::String)) nfs.set("UF", Object::string(name));
            ch = true;
            is_.fix("ATTACHMENT_NAMES", "6.8", "Dateinamen von Anhängen ergänzt (F und UF)");
        }
        if (!getk(fs, "AFRelationship").is(Type::Name)) {
            nfs.set("AFRelationship", Object::name("Unspecified"));
            ch = true;
            is_.fix("ATTACHMENT_RELATIONSHIP", "6.8", "Beziehung von Anhängen zum Dokument ergänzt (AFRelationship Unspecified)");
        }
        for (const char* k : {"F", "UF"}) {
            const Object* s = ef.get(k);
            if (!s || !s->is(Type::Ref)) continue;
            const Object st = get(*s);
            if (!st.is(Type::Stream)) continue;
            const Object sub = getk(st, "Subtype");
            if (sub.is(Type::Name) && mime_ok(sub.s)) continue;
            Object ns = clone(st);
            ns.set("Subtype", Object::name("application/octet-stream"));
            changes_[s->ref.num] = ns;
            is_.fix("ATTACHMENT_MIME", "6.8", "Fehlenden MIME-Typ von Anhängen ergänzt (application/octet-stream)");
        }
        if (in.is(Type::Ref)) {
            if (ch) changes_[in.ref.num] = nfs;
            return in;
        }
        return add_(nfs);
    }

private:
    const Document& doc_;
    std::map<int, Object>& changes_;
    const std::function<Object(Object)>& add_;
    Object& cat_;
    int catNum_;
    int components_;
    Issues& is_;
    bool signed_ = false;
    std::set<std::pair<int, int>> seenForms_, seenImages_, seenCS_, seenShadings_, seenPatterns_, seenFonts_;
    std::set<int> seenGS_;

    void put(const Object& ref, const Object& v) { changes_[ref.ref.num] = v; }

    void collect_af(const Object& d) {
        const Object af = getk(d, "AF");
        if (!af.is(Type::Array)) return;
        for (const Object& x : *af.arr)
            if (x.is(Type::Ref)) associated.insert(x.ref.num);
    }

    // ---- Datei: Streams (Filter, externe Daten) und XMP-Metadaten außerhalb des Katalogs
    void streams_and_metadata() {
        static const std::set<std::string> generic = {"ASCIIHexDecode", "AHx", "ASCII85Decode", "A85", "LZWDecode",
                                                      "LZW",            "FlateDecode", "Fl",    "RunLengthDecode", "RL"};
        static const std::map<std::string, std::string> fullName = {
            {"AHx", "ASCIIHexDecode"}, {"A85", "ASCII85Decode"}, {"LZW", "LZWDecode"}, {"Fl", "FlateDecode"},
            {"RL", "RunLengthDecode"}, {"CCF", "CCITTFaxDecode"}, {"DCT", "DCTDecode"}};
        static const std::set<std::string> allowed = {"ASCIIHexDecode",  "ASCII85Decode",  "FlateDecode",
                                                      "RunLengthDecode", "CCITTFaxDecode", "JBIG2Decode",
                                                      "DCTDecode",       "JPXDecode",      "Crypt"};
        for (const auto& [num, orig] : doc_.reachable({}, doc_.trailer())) {
            const Object o = changes_.count(num) ? changes_[num] : orig;
            if (!is_dict(o)) continue;
            Object n = clone(o);
            bool ch = false;
            if (num != catNum_ && o.get("Metadata")) {
                n.erase("Metadata");
                ch = true;
                is_.fix("METADATA", "6.6.2", "XMP-Metadaten an Seiten, Bildern oder Schriften entfernt (die Dokument-Metadaten bleiben)");
            }
            if (o.is(Type::Stream)) {
                if (o.get("F") || o.get("FFilter") || o.get("FDecodeParms"))
                    is_.problem("EXTERNAL_STREAM", "6.1.7", "Daten liegen in einer externen Datei (Stream mit /F)");
                const Object filter = getk(o, "Filter");
                std::vector<std::string> names;
                if (filter.is(Type::Name)) names.push_back(filter.s);
                else if (filter.is(Type::Array))
                    for (const Object& x : *filter.arr) {
                        const Object f = get(x);
                        if (f.is(Type::Name)) names.push_back(f.s);
                    }
                bool lzw = false, rename = false, unknown = false;
                size_t last = 0;
                for (size_t k = 0; k < names.size(); ++k) {
                    if (names[k] == "LZWDecode" || names[k] == "LZW") { lzw = true; last = k; }
                    if (fullName.count(names[k])) rename = true;
                    const std::string full = fullName.count(names[k]) ? fullName.at(names[k]) : names[k];
                    if (!allowed.count(full) && full != "LZWDecode") unknown = true;
                    if (full == "Crypt") {
                        const Object parms = getk(o, "DecodeParms");
                        const Object p = parms.is(Type::Array) && k < parms.arr->size() ? get((*parms.arr)[k]) : parms;
                        if (!getk(p, "Name").is_name("Identity"))
                            is_.problem("STREAM_FILTER", "6.1.7", "Verschlüsselte Datenströme (Crypt-Filter)");
                    }
                }
                if (unknown) is_.problem("STREAM_FILTER", "6.1.7", "Unbekannter Kompressionsfilter");
                if (lzw && !unknown) {
                    bool ok = true;
                    for (size_t k = 0; k <= last; ++k) ok = ok && generic.count(names[k]);
                    if (ok) ok = relzw(o, n, names, last);
                    if (ok) {
                        ch = true;
                        is_.fix("STREAM_LZW", "6.1.7", "LZW-Komprimierung durch Flate ersetzt (Inhalt unverändert)");
                    } else {
                        is_.problem("STREAM_LZW", "6.1.7", "LZW-komprimierte Daten, die sich nicht umpacken lassen");
                    }
                } else if (rename && !unknown) {
                    Array full;
                    for (const std::string& f : names) full.push_back(Object::name(fullName.count(f) ? fullName.at(f) : f));
                    n.set("Filter", full.size() == 1 ? full[0] : Object::array(full));
                    ch = true;
                }
            }
            if (ch) changes_[num] = n;
        }
    }

    // Filter bis einschließlich des letzten LZW entpacken und als Flate neu packen; spätere Filter bleiben
    bool relzw(const Object& o, Object& n, const std::vector<std::string>& names, size_t last) {
        const Object parms = getk(o, "DecodeParms");
        Array headF, headP, tailF, tailP;
        bool tailHasParms = false;
        for (size_t k = 0; k < names.size(); ++k) {
            Object p = parms.is(Type::Array) ? (k < parms.arr->size() ? (*parms.arr)[k] : Object::null())
                                             : (names.size() == 1 ? parms : Object::null());
            if (k <= last) {
                headF.push_back(Object::name(names[k]));
                headP.push_back(p);
            } else {
                tailF.push_back(Object::name(names[k]));
                if (!p.is_null()) tailHasParms = true;
                tailP.push_back(p);
            }
        }
        Object tmp = clone(o);
        tmp.set("Filter", Object::array(headF));
        tmp.set("DecodeParms", Object::array(headP));
        std::string raw;
        try {
            raw = doc_.decode(tmp);
        } catch (const Error&) {
            return false;
        }
        n.data = std::make_shared<std::string>(deflate(raw));
        if (tailF.empty()) {
            n.set("Filter", Object::name("FlateDecode"));
            n.erase("DecodeParms");
        } else {
            Array f = {Object::name("FlateDecode")};
            f.insert(f.end(), tailF.begin(), tailF.end());
            n.set("Filter", Object::array(f));
            if (tailHasParms) {
                Array p = {Object::null()};
                p.insert(p.end(), tailP.begin(), tailP.end());
                n.set("DecodeParms", Object::array(p));
            } else {
                n.erase("DecodeParms");
            }
        }
        n.erase("DL");
        return true;
    }

    // ---- Katalog
    void catalog() {
        if (cat_.get("AA")) {
            cat_.erase("AA");
            is_.fix("DOCUMENT_ACTIONS", "6.5.2", "Dokumentaktionen (AA) entfernt");
        }
        if (const Object* oa = cat_.get("OpenAction")) {
            const Object a = get(*oa);
            if (a.is(Type::Dict)) {
                const int s = action_state(a, 0);
                if (s == 2) cat_.erase("OpenAction");
                else if (s == 1) cat_.set("OpenAction", without_next(a));
                if (s) is_.fix("ACTIONS", "6.5.1", "Unzulässige Aktionen entfernt (JavaScript, Programmstart, Multimedia u. Ä.)");
            }
        }
        if (const Object* nm = cat_.get("Names")) {
            const Object names = get(*nm);
            if (names.is(Type::Dict) && (names.get("JavaScript") || names.get("AlternatePresentations"))) {
                Object nn = clone(names);
                if (names.get("JavaScript")) {
                    nn.erase("JavaScript");
                    is_.fix("DOCUMENT_JAVASCRIPT", "6.5.1", "Dokument-JavaScript entfernt");
                }
                if (names.get("AlternatePresentations")) {
                    nn.erase("AlternatePresentations");
                    is_.fix("ALTERNATE_PRESENTATIONS", "6.10", "Bildschirmpräsentationen (AlternatePresentations) entfernt");
                }
                if (nm->is(Type::Ref)) put(*nm, nn);
                else cat_.set("Names", nn);
            }
        }
        if (cat_.get("Requirements")) {
            cat_.erase("Requirements");
            is_.fix("REQUIREMENTS", "6.11", "Anforderungen an das Anzeigeprogramm (Requirements) entfernt");
        }
        if (cat_.get("NeedsRendering")) {
            const Object nr = getk(cat_, "NeedsRendering");
            if (nr.is(Type::Bool) && nr.b)
                is_.problem("FORM_XFA_DYNAMIC", "6.4.2", "Dynamisches XFA-Formular: Die Seiten entstehen erst beim Anzeigen");
            cat_.erase("NeedsRendering");
        }
        cat_.erase("Version");  // Kopf ist 1.7
    }

    void permissions() {
        const Object perms = getk(cat_, "Perms");
        if (!perms.is(Type::Dict)) return;
        if (perms.get("DocMDP")) {
            signed_ = true;
            return;
        }
        cat_.erase("Perms");
        is_.fix("PERMISSIONS", "6.1.12", "Erweiterte Nutzungsrechte (Adobe Reader) entfernt; ihre Signatur wäre nach der Umwandlung ungültig");
    }

    // 0: zulässig; 1: zulässig, aber eine Folgeaktion (/Next) nicht; 2: unzulässig
    int action_state(const Object& a, int depth) const {
        if (!a.is(Type::Dict) || depth > 16) return 0;
        static const std::set<std::string> forbidden = {"Launch",      "Sound", "Movie",     "ResetForm",  "ImportData",
                                                        "Hide",        "SetOCGState", "Rendition", "Trans", "GoTo3DView",
                                                        "JavaScript", "SetState",    "NOP"};
        static const std::set<std::string> known = {"GoTo", "GoToR", "GoToE", "Thread", "URI", "Named", "SubmitForm"};
        const Object s = getk(a, "S");
        if (s.is(Type::Name)) {
            if (forbidden.count(s.s) || !known.count(s.s)) return 2;
            if (s.s == "Named") {
                const Object n = getk(a, "N");
                if (!n.is(Type::Name) ||
                    !(n.s == "NextPage" || n.s == "PrevPage" || n.s == "FirstPage" || n.s == "LastPage"))
                    return 2;
            }
        }
        const Object next = getk(a, "Next");
        if (next.is(Type::Dict)) return action_state(next, depth + 1) ? 1 : 0;
        if (next.is(Type::Array))
            for (const Object& x : *next.arr)
                if (action_state(get(x), depth + 1)) return 1;
        return 0;
    }
    static Object without_next(const Object& a) {
        Object n = clone(a);
        n.erase("Next");
        return n;
    }

    // ---- Seiten
    void pages() {
        std::set<int> seen;
        int no = 0;
        page_node(cat_.get("Pages") ? *cat_.get("Pages") : Object::null(), Object::null(), Object::null(), 0, seen, no);
    }

    void page_node(const Object& ref, Object res, Object media, int depth, std::set<int>& seen, int& no) {
        if (depth > 64) return;
        if (ref.is(Type::Ref) && !seen.insert(ref.ref.num).second) return;
        const Object node = get(ref);
        if (!node.is(Type::Dict)) return;
        if (node.get("Resources")) res = getk(node, "Resources");
        if (node.get("MediaBox")) media = getk(node, "MediaBox");
        const Object kids = getk(node, "Kids");
        if (kids.is(Type::Array)) {
            for (const Object& kid : *kids.arr) page_node(kid, res, media, depth + 1, seen, no);
            return;
        }
        page(ref, node, res, media, ++no);
    }

    void page(const Object& ref, const Object& node, const Object& res, const Object& media, int no) {
        Object pg = clone(node);
        bool changed = false;
        if (node.get("AA")) {
            pg.erase("AA");
            changed = true;
            is_.fix("PAGE_ACTIONS", "6.5.2", "Seitenaktionen (AA) entfernt", no);
        }
        if (node.get("PresSteps")) {
            pg.erase("PresSteps");
            changed = true;
            is_.fix("PRESENTATION_STEPS", "6.10", "Präsentationsschritte (PresSteps) entfernt", no);
        }
        if (media.is(Type::Array) && media.arr->size() == 4) {
            double v[4];
            bool ok = true;
            for (int k = 0; k < 4; ++k) {
                const Object x = get((*media.arr)[k]);
                ok = ok && x.is_number();
                v[k] = ok ? x.number() : 0;
            }
            const double w = std::fabs(v[2] - v[0]), h = std::fabs(v[3] - v[1]);
            if (ok && (w < 3 || h < 3 || w > 14400 || h > 14400))
                is_.problem("PAGE_SIZE", "6.1.13", "Seitengröße außerhalb von 3 bis 14 400 Punkt", no);
        }
        collect_af(node);
        const Defaults d = with_resources(Defaults{}, res);
        group(getk(node, "Group"), no, d);
        // Seiteninhalt
        std::string data;
        try {
            const Object c = getk(node, "Contents");
            if (c.is(Type::Stream)) data = doc_.decode(c);
            else if (c.is(Type::Array))
                for (const Object& x : *c.arr) {
                    const Object s = get(x);
                    if (s.is(Type::Stream)) data += doc_.decode(s) + "\n";
                }
        } catch (const Error&) {
            is_.problem("CONTENT_UNREADABLE", "6.2.2", "Seiteninhalt lässt sich nicht lesen", no);
        }
        scan(data, res, no, d, 0);
        annotations(node, pg, changed, no, d);
        if (changed && ref.is(Type::Ref)) put(ref, pg);
    }

    Defaults with_resources(Defaults d, const Object& res) const {
        const Object cs = getk(res, "ColorSpace");
        if (cs.is(Type::Dict)) {
            if (cs.get("DefaultRGB")) d.rgb = true;
            if (cs.get("DefaultCMYK")) d.cmyk = true;
            if (cs.get("DefaultGray")) d.gray = true;
        }
        return d;
    }

    Object resource(const Object& res, const char* kind, const Object& name) const {
        if (!name.is(Type::Name)) return Object::null();
        const Object dict = getk(res, kind);
        const Object* v = dict.is(Type::Dict) ? dict.get(name.s) : nullptr;
        return v ? *v : Object::null();
    }

    // ---- Farben (6.2.4.3): Gerätefarben nur passend zum Ausgabeprofil oder mit Standardfarbraum
    void use_rgb(int page, const Defaults& d) {
        if (components_ != 3 && !d.rgb)
            is_.problem("DEVICE_RGB", "6.2.4.3",
                        "RGB-Farben (DeviceRGB), aber das Ausgabeprofil ist kein RGB-Profil", page);
    }
    void use_cmyk(int page, const Defaults& d) {
        if (components_ != 4 && !d.cmyk)
            is_.problem("DEVICE_CMYK", "6.2.4.3",
                        "CMYK-Farben (DeviceCMYK) ohne CMYK-Ausgabeprofil; ein CMYK-ICC-Profil als Parameter icc übergeben",
                        page);
    }

    void colorspace(const Object& in, int page, const Defaults& d, int depth) {
        if (depth > 8) return;
        if (in.is(Type::Ref) && !seenCS_.insert({in.ref.num, d.mask() * 100000 + page % 100000}).second) return;
        const Object cs = get(in);
        if (cs.is(Type::Name)) {
            if (cs.s == "DeviceRGB" || cs.s == "RGB") use_rgb(page, d);
            else if (cs.s == "DeviceCMYK" || cs.s == "CMYK") use_cmyk(page, d);
            return;
        }
        if (!cs.is(Type::Array) || cs.arr->empty()) return;
        const Object fam = get((*cs.arr)[0]);
        if (!fam.is(Type::Name)) return;
        auto at = [&](size_t i) { return i < cs.arr->size() ? (*cs.arr)[i] : Object::null(); };
        const std::string& f = fam.s;
        if (f == "Indexed" || f == "I" || f == "Pattern") colorspace(at(1), page, d, depth + 1);
        else if (f == "Separation") colorspace(at(2), page, d, depth + 1);
        else if (f == "DeviceN") {
            colorspace(at(2), page, d, depth + 1);
            const Object attrs = get(at(4));
            if (attrs.is(Type::Dict)) {
                const Object col = getk(attrs, "Colorants");
                if (col.is(Type::Dict))
                    for (const auto& kv : *col.dict) colorspace(kv.second, page, d, depth + 1);
                const Object proc = getk(attrs, "Process");
                if (proc.is(Type::Dict) && proc.get("ColorSpace")) colorspace(*proc.get("ColorSpace"), page, d, depth + 1);
            }
        } else if (cs.arr->size() == 1) {
            colorspace(fam, page, d, depth + 1);
        }
    }

    void group(const Object& g, int page, const Defaults& d) {
        if (g.is(Type::Dict) && g.get("CS")) colorspace(*g.get("CS"), page, d, 0);
    }

    // ---- Inhaltsströme (6.2.2, 6.1.13, 6.2.6) mit allem, was sie benutzen
    void scan(const std::string& data, const Object& res, int page, const Defaults& d, int depth) {
        if (data.empty()) return;
        int q = 0;
        try {
            scan_content(data, [&](const std::string& op, const std::vector<Object>& ops) {
                const Object last = ops.empty() ? Object::null() : ops.back();
                if (op == "rg" || op == "RG") use_rgb(page, d);
                else if (op == "k" || op == "K") use_cmyk(page, d);
                else if (op == "cs" || op == "CS") {
                    if (last.is_name("DeviceRGB")) use_rgb(page, d);
                    else if (last.is_name("DeviceCMYK")) use_cmyk(page, d);
                    else if (last.is(Type::Name) && last.s != "DeviceGray" && last.s != "Pattern")
                        colorspace(resource(res, "ColorSpace", last), page, d, 0);
                } else if (op == "sh") shading(resource(res, "Shading", last), page, d);
                else if (op == "scn" || op == "SCN") {
                    if (last.is(Type::Name)) pattern(resource(res, "Pattern", last), page, d, res, depth);
                } else if (op == "Do") xobject(resource(res, "XObject", last), page, d, res, depth);
                else if (op == "gs") extgstate(resource(res, "ExtGState", last), page, d, depth);
                else if (op == "Tf") {
                    if (!ops.empty()) font(resource(res, "Font", ops[0]), page, d, res, depth);
                } else if (op == "BI") {
                    if (!ops.empty()) inline_image(ops[0], res, page, d);
                } else if (op == "q") {
                    if (++q == 29) is_.problem("NESTING", "6.1.13", "Grafikzustand mehr als 28-fach verschachtelt (q/Q)", page);
                } else if (op == "Q") {
                    if (q > 0) --q;
                } else if (op == "ri") {
                    if (!last.is(Type::Name) || !intent_ok(last.s))
                        is_.problem("RENDERING_INTENT", "6.2.6", "Unbekannte Farbwiedergabe (Rendering Intent)", page);
                } else if (!content_operators().count(op)) {
                    is_.problem("CONTENT_OPERATOR", "6.2.2",
                                "Unbekannter Operator im Seiteninhalt: " + op.substr(0, 24), page);
                }
            });
        } catch (const Error&) {
            is_.problem("CONTENT_UNREADABLE", "6.2.2", "Seiteninhalt lässt sich nicht lesen", page);
        }
    }

    void xobject(const Object& ref, int page, const Defaults& d, const Object& parentRes, int depth) {
        if (!ref.is(Type::Ref)) return;
        const Object x = get(ref);
        if (!x.is(Type::Stream)) return;
        const Object st = getk(x, "Subtype");
        if (st.is_name("Image")) image(ref, page, d);
        else if (st.is_name("PS")) is_.problem("POSTSCRIPT", "6.2.9", "PostScript-Objekte (PostScript-XObject)", page);
        else form(ref, page, d, parentRes, depth);
    }

    void image(const Object& ref, int page, const Defaults& d) {
        if (!ref.is(Type::Ref) || !seenImages_.insert({ref.ref.num, d.mask()}).second) return;
        const Object x = get(ref);
        if (!x.is(Type::Stream)) return;
        collect_af(x);
        Object n = clone(x);
        bool ch = false;
        if (x.get("Alternates")) {
            n.erase("Alternates");
            ch = true;
            is_.fix("IMAGE_ALTERNATES", "6.2.8", "Alternativbilder entfernt (das Hauptbild bleibt)", page);
        }
        if (x.get("OPI")) {
            n.erase("OPI");
            ch = true;
            is_.fix("OPI", "6.2.8", "OPI-Verweise auf hochaufgelöste Druckbilder entfernt", page);
        }
        const Object ip = getk(x, "Interpolate");
        if (ip.is(Type::Bool) && ip.b) {
            n.erase("Interpolate");
            ch = true;
            is_.fix("IMAGE_INTERPOLATE", "6.2.8", "Bildglättung (Interpolate) abgeschaltet", page);
        }
        const Object im = getk(x, "ImageMask");
        const bool mask = im.is(Type::Bool) && im.b;
        const Object bpc = getk(x, "BitsPerComponent");
        if (bpc.is_number()) {
            const double v = bpc.number();
            if (mask ? v != 1 : !(v == 1 || v == 2 || v == 4 || v == 8 || v == 16))
                is_.problem("IMAGE_BITS", "6.2.8", "Bild mit unzulässiger Farbtiefe (BitsPerComponent)", page);
        }
        const Object intent = getk(x, "Intent");
        if (intent.is(Type::Name) && !intent_ok(intent.s))
            is_.problem("RENDERING_INTENT", "6.2.6", "Unbekannte Farbwiedergabe (Rendering Intent)", page);
        if (ch) put(ref, n);
        if (!mask && x.get("ColorSpace")) colorspace(*x.get("ColorSpace"), page, d, 0);
        if (const Object* sm = x.get("SMask"); sm && sm->is(Type::Ref)) image(*sm, page, d);
        if (const Object* mk = x.get("Mask"); mk && mk->is(Type::Ref)) image(*mk, page, d);
    }

    void form(const Object& ref, int page, const Defaults& d, const Object& parentRes, int depth) {
        if (!ref.is(Type::Ref) || depth > 16) return;
        const Object x = get(ref);
        if (!x.is(Type::Stream)) return;
        const Object res = x.get("Resources") ? getk(x, "Resources") : parentRes;
        const Defaults dd = with_resources(d, res);
        if (!seenForms_.insert({ref.ref.num, dd.mask()}).second) return;
        collect_af(x);
        Object n = clone(x);
        bool ch = false;
        if (x.get("OPI")) {
            n.erase("OPI");
            ch = true;
            is_.fix("OPI", "6.2.9", "OPI-Verweise auf hochaufgelöste Druckbilder entfernt", page);
        }
        if (x.get("PS")) {
            n.erase("PS");
            ch = true;
            is_.fix("FORM_POSTSCRIPT", "6.2.9", "PostScript-Ersatzdaten in Formularobjekten entfernt", page);
        }
        if (x.get("Ref")) {
            n.erase("Ref");
            ch = true;
            is_.fix("REFERENCE_XOBJECT", "6.2.9", "Verweise auf Seiten anderer Dateien (Reference-XObject) entfernt; die eingebettete Vorschau bleibt", page);
        }
        if (getk(x, "Subtype2").is_name("PS"))
            is_.problem("POSTSCRIPT", "6.2.9", "PostScript-Objekte (PostScript-XObject)", page);
        if (ch) put(ref, n);
        group(getk(x, "Group"), page, dd);
        std::string data;
        try {
            data = doc_.decode(get(ref));
        } catch (const Error&) {
            is_.problem("CONTENT_UNREADABLE", "6.2.2", "Seiteninhalt lässt sich nicht lesen", page);
            return;
        }
        scan(data, res, page, dd, depth + 1);
    }

    void shading(const Object& in, int page, const Defaults& d) {
        if (in.is(Type::Ref) && !seenShadings_.insert({in.ref.num, d.mask()}).second) return;
        const Object s = get(in);
        if (is_dict(s) && s.get("ColorSpace")) colorspace(*s.get("ColorSpace"), page, d, 0);
    }

    void pattern(const Object& in, int page, const Defaults& d, const Object& parentRes, int depth) {
        if (depth > 16) return;
        if (in.is(Type::Ref) && !seenPatterns_.insert({in.ref.num, d.mask()}).second) return;
        const Object p = get(in);
        if (!is_dict(p)) return;
        const Object type = getk(p, "PatternType");
        if (type.is_number() && type.number() == 2) {
            if (p.get("Shading")) shading(*p.get("Shading"), page, d);
            if (p.get("ExtGState")) extgstate(*p.get("ExtGState"), page, d, depth);
            return;
        }
        if (!p.is(Type::Stream)) return;
        const Object res = p.get("Resources") ? getk(p, "Resources") : parentRes;
        const Defaults dd = with_resources(d, res);
        std::string data;
        try {
            data = doc_.decode(p);
        } catch (const Error&) {
            is_.problem("CONTENT_UNREADABLE", "6.2.2", "Seiteninhalt lässt sich nicht lesen", page);
            return;
        }
        scan(data, res, page, dd, depth + 1);
    }

    void font(const Object& in, int page, const Defaults& d, const Object& parentRes, int depth) {
        if (depth > 16) return;
        const Object f = get(in);
        if (!f.is(Type::Dict) || !getk(f, "Subtype").is_name("Type3")) return;
        if (in.is(Type::Ref) && !seenFonts_.insert({in.ref.num, d.mask()}).second) return;
        const Object res = f.get("Resources") ? getk(f, "Resources") : parentRes;
        const Defaults dd = with_resources(d, res);
        const Object procs = getk(f, "CharProcs");
        if (!procs.is(Type::Dict)) return;
        for (const auto& kv : *procs.dict) {
            const Object s = get(kv.second);
            if (!s.is(Type::Stream)) continue;
            std::string data;
            try {
                data = doc_.decode(s);
            } catch (const Error&) {
                is_.problem("CONTENT_UNREADABLE", "6.2.2", "Seiteninhalt lässt sich nicht lesen", page);
                continue;
            }
            scan(data, res, page, dd, depth + 1);
        }
    }

    void extgstate(const Object& in, int page, const Defaults& d, int depth) {
        if (in.is(Type::Ref) && !seenGS_.insert(in.ref.num).second) return;
        const Object g = get(in);
        if (!g.is(Type::Dict)) return;
        Object n = clone(g);
        bool ch = false;
        auto identity = [&](const char* k) {
            const Object v = getk(g, k);
            return v.is_name("Identity");
        };
        if (g.get("TR")) {
            if (identity("TR") && in.is(Type::Ref)) {
                n.erase("TR");
                ch = true;
                is_.fix("TRANSFER_IDENTITY", "6.2.5", "Wirkungslose Transferfunktionen (Identity) entfernt", page);
            } else {
                is_.problem("TRANSFER_FUNCTION", "6.2.5", "Transferfunktionen im Grafikzustand (TR)", page);
            }
        }
        if (g.get("TR2") && !getk(g, "TR2").is_name("Default")) {
            if (identity("TR2") && in.is(Type::Ref)) {
                n.erase("TR2");
                ch = true;
                is_.fix("TRANSFER_IDENTITY", "6.2.5", "Wirkungslose Transferfunktionen (Identity) entfernt", page);
            } else {
                is_.problem("TRANSFER_FUNCTION", "6.2.5", "Transferfunktionen im Grafikzustand (TR2)", page);
            }
        }
        if (g.get("HTP")) is_.problem("HALFTONE", "6.2.5", "Rasterangaben im Grafikzustand (HTP, HalftoneType, HalftoneName)", page);
        const Object ht = getk(g, "HT");
        if (is_dict(ht)) {
            const Object t = getk(ht, "HalftoneType");
            if ((t.is_number() && t.number() != 1 && t.number() != 5) || ht.get("HalftoneName"))
                is_.problem("HALFTONE", "6.2.5", "Rasterangaben im Grafikzustand (HTP, HalftoneType, HalftoneName)", page);
        }
        const Object bm = getk(g, "BM");
        bool bmBad = bm.is(Type::Name) && !blend_ok(bm.s);
        if (bm.is(Type::Array))
            for (const Object& x : *bm.arr) {
                const Object b = get(x);
                if (b.is(Type::Name) && !blend_ok(b.s)) bmBad = true;
            }
        if (bmBad) is_.problem("BLEND_MODE", "6.2.10", "Unbekannter Füllmodus (Blend Mode)", page);
        const Object ri = getk(g, "RI");
        if (ri.is(Type::Name) && !intent_ok(ri.s))
            is_.problem("RENDERING_INTENT", "6.2.6", "Unbekannte Farbwiedergabe (Rendering Intent)", page);
        if (ch) put(in, n);
        const Object sm = getk(g, "SMask");
        if (sm.is(Type::Dict) && sm.get("G")) form(*sm.get("G"), page, d, Object::null(), depth + 1);
    }

    void inline_image(const Object& dict, const Object& res, int page, const Defaults& d) {
        if (!dict.is(Type::Dict)) return;
        auto val = [&](const char* a, const char* b) {
            const Object* v = dict.get(a);
            if (!v) v = dict.get(b);
            return v ? *v : Object::null();
        };
        const Object im = val("IM", "ImageMask");
        const bool mask = im.is(Type::Bool) && im.b;
        const Object cs = val("CS", "ColorSpace");
        if (!mask) {
            if (cs.is(Type::Name)) {
                if (cs.s == "RGB" || cs.s == "DeviceRGB") use_rgb(page, d);
                else if (cs.s == "CMYK" || cs.s == "DeviceCMYK") use_cmyk(page, d);
                else if (cs.s != "G" && cs.s != "DeviceGray") colorspace(resource(res, "ColorSpace", cs), page, d, 0);
            } else if (cs.is(Type::Array)) {
                colorspace(cs, page, d, 0);
            }
        }
        static const std::set<std::string> ok = {"ASCIIHexDecode", "AHx", "ASCII85Decode", "A85", "FlateDecode",
                                                 "Fl", "RunLengthDecode", "RL", "CCITTFaxDecode", "CCF",
                                                 "DCTDecode", "DCT"};
        const Object f = val("F", "Filter");
        bool bad = f.is(Type::Name) && !ok.count(f.s);
        if (f.is(Type::Array))
            for (const Object& x : *f.arr)
                if (x.is(Type::Name) && !ok.count(x.s)) bad = true;
        if (bad) is_.problem("INLINE_IMAGE_FILTER", "6.1.10", "Eingebettetes Bild mit LZW- oder unbekannter Kompression", page);
        const Object ip = val("I", "Interpolate");
        if (ip.is(Type::Bool) && ip.b)
            is_.problem("INLINE_IMAGE_INTERPOLATE", "6.2.8", "Eingebettetes Bild mit Bildglättung (Interpolate)", page);
        const Object bpc = val("BPC", "BitsPerComponent");
        if (bpc.is_number()) {
            const double v = bpc.number();
            if (mask ? v != 1 : !(v == 1 || v == 2 || v == 4 || v == 8 || v == 16))
                is_.problem("IMAGE_BITS", "6.2.8", "Bild mit unzulässiger Farbtiefe (BitsPerComponent)", page);
        }
    }

    // ---- Anmerkungen (6.3, 6.4.1, 6.5)
    std::string field_type(const Object& a) const {
        Object cur = a;
        for (int i = 0; i < 32 && cur.is(Type::Dict); ++i) {
            const Object ft = getk(cur, "FT");
            if (ft.is(Type::Name)) return ft.s;
            const Object* p = cur.get("Parent");
            if (!p) break;
            cur = get(*p);
        }
        return {};
    }

    void annotations(const Object& node, Object& pg, bool& pageChanged, int no, const Defaults& d) {
        static const std::set<std::string> allowedTypes = {
            "Text",     "Link",      "FreeText",  "Line",  "Square",         "Circle",     "Polygon",
            "PolyLine", "Highlight", "Underline", "Squiggly", "StrikeOut",   "Stamp",      "Caret",
            "Ink",      "Popup",     "FileAttachment", "Widget", "PrinterMark", "TrapNet", "Watermark", "Redact"};
        const Object* aref = node.get("Annots");
        if (!aref) return;
        const Object arr = get(*aref);
        if (!arr.is(Type::Array)) return;
        Array out;
        bool arrChanged = false;
        for (const Object& an : *arr.arr) {
            const Object a = get(an);
            if (!a.is(Type::Dict)) {
                out.push_back(an);
                continue;
            }
            const Object stObj = getk(a, "Subtype");
            const std::string st = stObj.is(Type::Name) ? stObj.s : std::string();
            if (!allowedTypes.count(st)) {
                is_.problem("ANNOTATION_TYPE", "6.3.1",
                            "Anmerkungen vom Typ " + (st.empty() ? std::string("(ohne Typ)") : st) +
                                " (Multimedia, 3D o. Ä.) sind in PDF/A nicht erlaubt",
                            no);
                out.push_back(an);
                continue;
            }
            Object na = clone(a);
            bool ch = false;
            // 6.3.2: Druck-Flag an, Ausblenden aus. Ausgeblendete Anmerkungen sind weder sichtbar noch gedruckt:
            // entfernen ändert das Aussehen nicht, sichtbar machen schon.
            const Object fl = getk(a, "F");
            const bool hasF = fl.is_number();
            const long long f = hasF ? static_cast<long long>(fl.number()) : 0;
            const long long nf = (f | 4) & ~static_cast<long long>(1 | 2 | 32 | 256);
            if (st != "Popup" && (f & 2)) {
                is_.fix("ANNOTATION_HIDDEN", "6.3.2", "Ausgeblendete Anmerkungen entfernt (sie waren weder sichtbar noch gedruckt)", no);
                arrChanged = true;
                continue;
            }
            if ((st != "Popup" && (!hasF || nf != f)) || (st == "Popup" && hasF && nf != f)) {
                na.set("F", Object::integer(nf));
                ch = true;
                ++annotationsFixed;
                is_.fix("ANNOTATION_FLAGS", "6.3.2", "Anmerkungen druckbar gemacht (Druck-Flag gesetzt)", no);
            }
            // Aktionen
            if (st == "Widget") {
                if (a.get("A") || a.get("AA")) {
                    na.erase("A");
                    na.erase("AA");
                    ch = true;
                    is_.fix("WIDGET_ACTIONS", "6.4.1", "Aktionen an Formularfeldern und Schaltflächen entfernt", no);
                }
            } else {
                if (const Object* ac = a.get("A")) {
                    const Object act = get(*ac);
                    const int s = action_state(act, 0);
                    if (s == 2) na.erase("A");
                    else if (s == 1) na.set("A", without_next(act));
                    if (s) {
                        ch = true;
                        is_.fix("ACTIONS", "6.5.1", "Unzulässige Aktionen entfernt (JavaScript, Programmstart, Multimedia u. Ä.)", no);
                    }
                }
                const Object aa = getk(a, "AA");
                bool bad = false;
                if (aa.is(Type::Dict))
                    for (const auto& kv : *aa.dict) bad = bad || action_state(get(kv.second), 0) != 0;
                if (bad) {
                    na.erase("AA");
                    ch = true;
                    is_.fix("ACTIONS", "6.5.1", "Unzulässige Aktionen entfernt (JavaScript, Programmstart, Multimedia u. Ä.)", no);
                }
            }
            // 6.3.3: Erscheinungsbild
            bool zero = false;
            const Object rect = getk(a, "Rect");
            if (rect.is(Type::Array) && rect.arr->size() == 4) {
                const Object x1 = get((*rect.arr)[0]), y1 = get((*rect.arr)[1]), x2 = get((*rect.arr)[2]),
                             y2 = get((*rect.arr)[3]);
                zero = x1.is_number() && x2.is_number() && y1.is_number() && y2.is_number() &&
                       x1.number() == x2.number() && y1.number() == y2.number();
            }
            const Object* apRef = a.get("AP");
            const Object ap = apRef ? get(*apRef) : Object::null();
            const Object nApp = ap.is(Type::Dict) ? getk(ap, "N") : Object::null();
            if (nApp.is_null()) {
                if (st != "Popup" && st != "Link" && !zero)
                    is_.problem("APPEARANCE_MISSING", "6.3.3",
                                "Anmerkungen oder Formularfelder ohne Erscheinungsbild (Appearance Stream)", no);
            } else {
                if (ap.dict->size() > 1) {
                    const Object nap = Object::dictionary({{"N", *ap.get("N")}});
                    if (apRef->is(Type::Ref)) put(*apRef, nap);
                    else {
                        na.set("AP", nap);
                        ch = true;
                    }
                    is_.fix("APPEARANCE_STATES", "6.3.3", "Zusätzliche Erscheinungsbilder (Maus darüber, gedrückt) entfernt", no);
                }
                const bool btn = st == "Widget" && field_type(a) == "Btn";
                if (btn ? !nApp.is(Type::Dict) : !nApp.is(Type::Stream))
                    is_.problem("APPEARANCE_FORM", "6.3.3",
                                "Erscheinungsbild einer Anmerkung oder Schaltfläche hat nicht die von PDF/A verlangte Form", no);
                const Object* nRef = ap.get("N");
                if (nApp.is(Type::Stream)) form(*nRef, no, d, Object::null(), 1);
                else if (nApp.is(Type::Dict))
                    for (const auto& kv : *nApp.dict) form(kv.second, no, d, Object::null(), 1);
            }
            collect_af(a);
            if (st == "FileAttachment" && a.get("FS")) {
                const Object* fsIn = a.get("FS");
                const Object fsRef = filespec(*fsIn);
                if (!fsIn->is(Type::Ref) && fsRef.is(Type::Ref)) {
                    na.set("FS", fsRef);
                    ch = true;
                }
                if (fsRef.is(Type::Ref)) annotationFiles.push_back(fsRef);
            }
            if (ch) {
                if (an.is(Type::Ref)) put(an, na);
                else {
                    out.push_back(na);
                    arrChanged = true;
                    continue;
                }
            }
            out.push_back(an);
        }
        if (!arrChanged) return;
        if (aref->is(Type::Ref)) put(*aref, Object::array(out));
        else {
            pg.set("Annots", Object::array(out));
            pageChanged = true;
        }
    }

    // ---- Formular (6.4)
    void acroform() {
        const Object* afRef = cat_.get("AcroForm");
        if (!afRef) return;
        const Object af = get(*afRef);
        if (!af.is(Type::Dict)) return;
        Object n = clone(af);
        bool ch = false;
        const Object fields = getk(af, "Fields");
        const bool hasFields = fields.is(Type::Array) && !fields.arr->empty();
        if (af.get("XFA")) {
            if (hasFields) {
                n.erase("XFA");
                ch = true;
                is_.fix("FORM_XFA", "6.4.2", "XFA-Formulardaten entfernt; das Formular bleibt mit seinen AcroForm-Feldern erhalten");
            } else {
                is_.problem("FORM_XFA_ONLY", "6.4.2", "Reines XFA-Formular (Adobe LiveCycle) ohne AcroForm-Felder");
            }
        }
        if (af.get("NeedAppearances")) {
            const Object v = getk(af, "NeedAppearances");
            if (v.is(Type::Bool) && v.b)
                is_.fix("FORM_NEED_APPEARANCES", "6.4.1",
                        "Formular: Felder werden mit ihrem gespeicherten Erscheinungsbild gezeigt (NeedAppearances aus)");
            n.erase("NeedAppearances");
            ch = true;
        }
        std::set<int> seen;
        std::function<void(const Object&, int)> walk = [&](const Object& ref, int depth) {
            if (depth > 32) return;
            if (ref.is(Type::Ref) && !seen.insert(ref.ref.num).second) return;
            const Object fd = get(ref);
            if (!fd.is(Type::Dict)) return;
            if (field_type(fd) == "Sig" && fd.get("V")) signed_ = true;
            if (fd.get("A") || fd.get("AA")) {
                if (ref.is(Type::Ref)) {
                    Object nf = clone(fd);
                    nf.erase("A");
                    nf.erase("AA");
                    put(ref, nf);
                    is_.fix("FIELD_ACTIONS", "6.4.1", "Aktionen an Formularfeldern entfernt (Berechnen, Prüfen, Formatieren)");
                } else {
                    is_.problem("FIELD_ACTIONS", "6.4.1", "Aktionen an Formularfeldern, die sich nicht entfernen lassen");
                }
            }
            const Object kids = getk(fd, "Kids");
            if (kids.is(Type::Array))
                for (const Object& k : *kids.arr) walk(k, depth + 1);
        };
        if (fields.is(Type::Array))
            for (const Object& f : *fields.arr) walk(f, 0);
        if (!ch) return;
        if (afRef->is(Type::Ref)) put(*afRef, n);
        else cat_.set("AcroForm", n);
    }

    // ---- Optionale Inhalte (6.9): Name je Konfiguration, kein AS, vollständige Reihenfolge
    void optional_content() {
        const Object* ocRef = cat_.get("OCProperties");
        if (!ocRef) return;
        const Object oc = get(*ocRef);
        if (!oc.is(Type::Dict)) return;
        std::vector<Object> ocgs;
        const Object all = getk(oc, "OCGs");
        if (all.is(Type::Array))
            for (const Object& x : *all.arr)
                if (x.is(Type::Ref)) ocgs.push_back(x);
        std::set<std::string> names;
        int count = 0;
        bool any = false;
        std::function<void(const Object&, std::set<int>&, int)> collect = [&](const Object& o, std::set<int>& in, int depth) {
            if (depth > 16) return;
            if (o.is(Type::Ref)) {
                const Object r = get(o);
                if (r.is(Type::Array)) collect(r, in, depth + 1);
                else in.insert(o.ref.num);
            } else if (o.is(Type::Array)) {
                for (const Object& x : *o.arr) collect(x, in, depth + 1);
            }
        };
        auto fixcfg = [&](const Object& c, bool& changed) {
            const Object cfg = get(c);
            if (!cfg.is(Type::Dict)) return cfg;
            Object n = clone(cfg);
            const Object nm = getk(cfg, "Name");
            std::string s = nm.is(Type::String) ? nm.s : std::string();
            if (s.empty() || names.count(s)) {
                std::string base = count == 0 ? "Standard" : "Konfiguration " + std::to_string(count + 1);
                while (names.count(base)) base += "+";
                s = base;
                n.set("Name", Object::string(s));
                changed = true;
            }
            names.insert(s);
            ++count;
            if (cfg.get("AS")) {
                n.erase("AS");
                changed = true;
            }
            const Object order = getk(cfg, "Order");
            if (order.is(Type::Array)) {
                std::set<int> in;
                collect(order, in, 0);
                Array no = *order.arr;
                bool added = false;
                for (const Object& g : ocgs)
                    if (!in.count(g.ref.num)) {
                        no.push_back(g);
                        added = true;
                    }
                if (added) {
                    n.set("Order", Object::array(no));
                    changed = true;
                }
            }
            return n;
        };
        Object noc = clone(oc);
        bool ch = false;
        if (const Object* dRef = oc.get("D")) {
            bool c = false;
            const Object nd = fixcfg(*dRef, c);
            if (c) {
                any = true;
                if (dRef->is(Type::Ref)) put(*dRef, nd);
                else {
                    noc.set("D", nd);
                    ch = true;
                }
            }
        } else {
            noc.set("D", Object::dictionary({{"Name", Object::string("Standard")}}));
            names.insert("Standard");
            ++count;
            ch = any = true;
        }
        if (const Object* cfRef = oc.get("Configs")) {
            const Object cf = get(*cfRef);
            if (cf.is(Type::Array)) {
                Array na = *cf.arr;
                bool arrChanged = false;
                for (Object& x : na) {
                    bool c = false;
                    const Object nc = fixcfg(x, c);
                    if (!c) continue;
                    any = true;
                    if (x.is(Type::Ref)) put(x, nc);
                    else {
                        x = nc;
                        arrChanged = true;
                    }
                }
                if (arrChanged) {
                    if (cfRef->is(Type::Ref)) put(*cfRef, Object::array(na));
                    else {
                        noc.set("Configs", Object::array(na));
                        ch = true;
                    }
                }
            }
        }
        if (ch) {
            if (ocRef->is(Type::Ref)) put(*ocRef, noc);
            else cat_.set("OCProperties", noc);
        }
        if (any)
            is_.fix("OPTIONAL_CONTENT", "6.9", "Ebenen-Konfiguration ergänzt (Name, vollständige Reihenfolge, keine automatische Umschaltung)");
    }

    // ---- Lesezeichen (6.5.1)
    void outlines() {
        const Object ol = getk(cat_, "Outlines");
        if (!ol.is(Type::Dict) || !ol.get("First")) return;
        std::set<int> seen;
        std::function<void(Object, int)> walk = [&](Object ref, int depth) {
            while (ref.is(Type::Ref) && depth < 64) {
                if (!seen.insert(ref.ref.num).second) return;
                const Object it = get(ref);
                if (!it.is(Type::Dict)) return;
                if (const Object* a = it.get("A")) {
                    const Object act = get(*a);
                    const int s = action_state(act, 0);
                    if (s) {
                        Object n = clone(it);
                        if (s == 2) n.erase("A");
                        else n.set("A", without_next(act));
                        put(ref, n);
                        is_.fix("OUTLINE_ACTIONS", "6.5.1", "Unzulässige Aktionen in Lesezeichen entfernt");
                    }
                }
                if (const Object* f = it.get("First")) walk(*f, depth + 1);
                const Object* nx = it.get("Next");
                if (!nx) return;
                ref = *nx;
            }
        };
        walk(*ol.get("First"), 0);
    }
};

}  // namespace

std::string issues_json(const std::vector<PdfaIssue>& issues) {
    std::vector<std::string> items;
    for (const PdfaIssue& i : issues) {
        std::vector<std::string> pages;
        for (int p : i.pages) pages.push_back(json::number(p));
        items.push_back(json::object({{"code", json::quote(i.code)},
                                      {"rule", json::quote(i.rule)},
                                      {"message", json::quote(i.message)},
                                      {"count", json::number(i.count)},
                                      {"pages", json::array(pages)}}));
    }
    return json::array(items);
}

namespace {

// Ausgabeprofil: Parameter icc, sonst das PDF/A- bzw. PDF/X-Profil der Vorlage, sonst das eingebaute sRGB
struct Intent {
    std::string icc;
    Object reuse;       // Referenz auf das Profil der Vorlage
    std::string ident;  // OutputConditionIdentifier (Bytes)
    std::string source;
};

Intent choose_intent(const Document& doc, const Object& cat, const PdfaOptions& o) {
    Intent in;
    if (!o.icc.empty()) {
        std::string why;
        if (!icc_usable(o.icc, &why)) throw Error(err::InvalidParameter, "ICC-Profil für PDF/A ungeeignet: " + why);
        in.icc = o.icc;
        in.ident = "Custom";
        in.source = "parameter";
        return in;
    }
    const Object ois = doc.resolve(cat.get("OutputIntents") ? *cat.get("OutputIntents") : Object::null());
    if (ois.is(Type::Array))
        for (int pass = 0; pass < 2 && in.icc.empty(); ++pass)
            for (const Object& e : *ois.arr) {
                const Object oi = doc.resolve(e);
                if (!oi.is(Type::Dict)) continue;
                const bool pdfa = oi.get("S") && doc.resolve(*oi.get("S")).is_name("GTS_PDFA1");
                if (pdfa != (pass == 0)) continue;
                const Object* dp = oi.get("DestOutputProfile");
                if (!dp || !dp->is(Type::Ref) || oi.get("DestOutputProfileRef")) continue;
                std::string bytes;
                try {
                    const Object st = doc.resolve(*dp);
                    if (!st.is(Type::Stream)) continue;
                    bytes = doc.decode(st);
                } catch (const Error&) {
                    continue;
                }
                if (!icc_usable(bytes, nullptr)) continue;
                in.icc = bytes;
                in.reuse = *dp;
                in.source = "pdf";
                const Object id = doc.resolve(oi.get("OutputConditionIdentifier") ? *oi.get("OutputConditionIdentifier")
                                                                                 : Object::null());
                in.ident = id.is(Type::String) && !id.s.empty() ? id.s : std::string("Custom");
                break;
            }
    if (in.icc.empty()) {
        in.icc = srgb_icc();
        in.ident = "sRGB IEC61966-2.1";
        in.source = "builtin";
    }
    return in;
}

std::string filespec_name(const Object& fs) {
    const Object* uf = fs.is(Type::Dict) ? (fs.get("UF") ? fs.get("UF") : fs.get("F")) : nullptr;
    return uf && uf->is(Type::String) ? text_to_utf8(uf->s) : std::string();
}

PdfaResult build(const std::string& pdfBytes, const std::string& xmlText, const PdfaOptions& o, PdfaReport* report) {
    PdfaResult res;
    const Document doc = Document::parse(pdfBytes);
    if (!doc.trailer().get("Root") || !doc.catalog().is(Type::Dict)) throw Error(err::PdfParseError, "PDF ohne Katalog");
    res.pages = doc.page_count();
    const std::vector<std::string> missingFonts = fonts_not_embedded(doc);
    Profile prof;
    const bool withXml = !trim(xmlText).empty();
    if (withXml) {
        prof = detect_profile(xmlText);
        if (!o.level.empty()) {
            const std::string l = upper(trim(o.level));
            static const std::map<std::string, std::string> fx = {
                {"MINIMUM", "MINIMUM"}, {"BASIC WL", "BASIC WL"}, {"BASICWL", "BASIC WL"}, {"BASIC", "BASIC"},
                {"EN 16931", "EN 16931"}, {"EN16931", "EN 16931"}, {"COMFORT", "EN 16931"}, {"EXTENDED", "EXTENDED"},
                {"XRECHNUNG", "XRECHNUNG"}};
            if (prof.family == "zugferd2") {
                auto it = fx.find(l);
                if (it == fx.end() || it->second == "EN 16931" || it->second == "XRECHNUNG")
                    throw Error(err::InvalidParameter, "ZUGFeRD 2.0: Profil MINIMUM, BASIC WL, BASIC oder EXTENDED");
                prof.level = it->second;
                prof.relationship = (prof.level == "MINIMUM" || prof.level == "BASIC WL") ? "Data" : "Alternative";
            } else if (prof.family == "zugferd1") {
                if (l != "BASIC" && l != "COMFORT" && l != "EXTENDED")
                    throw Error(err::InvalidParameter, "ZUGFeRD 1: Profil BASIC, COMFORT oder EXTENDED");
                prof.level = l;
            } else {
                auto it = fx.find(l);
                if (it == fx.end()) throw Error(err::InvalidParameter, "Unbekanntes Profil: " + o.level);
                prof.level = it->second;
                prof.filename = prof.level == "XRECHNUNG" ? "xrechnung.xml" : "factur-x.xml";
                prof.relationship = (prof.level == "MINIMUM" || prof.level == "BASIC WL") ? "Data" : "Alternative";
            }
        }
        if (!o.filename.empty()) prof.filename = o.filename;
        if (!o.relationship.empty()) prof.relationship = o.relationship;
        res.profile = prof;
    }

    std::map<int, Object> changes;
    int next = doc.max_object_number() + 1;
    const std::function<Object(Object)> add = [&](Object obj) {
        const int n = next++;
        changes[n] = std::move(obj);
        return Object::reference({n, 0});
    };

    // Katalog
    const Object* rootRef = doc.trailer().get("Root");
    Object cat = clone(doc.catalog());
    int catNum = rootRef && rootRef->is(Type::Ref) ? rootRef->ref.num : -1;

    // Ausgabeprofil und Prüfung der Vorlage (behebt, was sich ohne Neuzeichnen beheben lässt)
    const Intent intent = choose_intent(doc, cat, o);
    const int n = icc_components(intent.icc);
    Issues issues;
    Conformance conf(doc, changes, add, cat, catNum, n, issues);
    conf.run();
    res.annotationsFixed = conf.annotationsFixed;

    // Metadaten (Info ↔ XMP gleich)
    const Object info = doc.info();
    Meta m;
    m.title = !o.title.empty() ? o.title : info_text(doc, info, "Title");
    m.author = !o.author.empty() ? o.author : info_text(doc, info, "Author");
    m.subject = !o.subject.empty() ? o.subject : info_text(doc, info, "Subject");
    m.keywords = !o.keywords.empty() ? o.keywords : info_text(doc, info, "Keywords");
    m.creator = info_text(doc, info, "Creator");
    const std::string origProducer = info_text(doc, info, "Producer");
    m.producer = origProducer.empty() ? o.producer : origProducer + "; " + o.producer;
    const std::string now = o.now.empty() ? now_iso() : o.now;
    std::string created;
    if (info.is(Type::Dict) && info.get("CreationDate")) {
        const Object c = doc.resolve(*info.get("CreationDate"));
        if (c.is(Type::String)) created = date_to_iso(c.s);
    }
    // Ohne Zeitzone im Original: wie "jetzt" behandeln, damit Info und XMP eindeutig gleich sind
    if (created.size() == 19) created += now.size() > 19 ? now.substr(19) : "";
    m.created = created.empty() ? now : created;
    m.modified = now;

    Object newInfo = Object::dictionary();
    auto put = [&](const char* k, const std::string& v) {
        if (!v.empty()) newInfo.set(k, Object::string(utf8_to_text(v)));
    };
    put("Title", m.title);
    put("Author", m.author);
    put("Subject", m.subject);
    put("Keywords", m.keywords);
    put("Creator", m.creator);
    put("Producer", m.producer);
    newInfo.set("CreationDate", Object::string(iso_to_pdf_date(m.created)));
    newInfo.set("ModDate", Object::string(iso_to_pdf_date(m.modified)));
    Object infoRef;
    if (const Object* ir = doc.trailer().get("Info"); ir && ir->is(Type::Ref)) {
        changes[ir->ref.num] = newInfo;
        infoRef = *ir;
    } else {
        infoRef = add(newInfo);
    }

    const std::string xmp = xmp_packet(m, withXml ? &prof : nullptr);
    cat.set("Metadata", add(Object::stream({{"Type", Object::name("Metadata")}, {"Subtype", Object::name("XML")}}, xmp)));

    // OutputIntent (6.2.3: alle Einträge mit Profil zeigen auf dasselbe Objekt)
    Object iccRef;
    Array intents;
    if (intent.reuse.is(Type::Ref)) {
        iccRef = intent.reuse;
        const Object st = conf.get(iccRef);
        const Object nn = conf.getk(st, "N");
        if (!nn.is_number() || nn.number() != n) {
            Object s2 = clone(st);
            s2.set("N", Object::integer(n));
            changes[iccRef.ref.num] = s2;
        }
    } else {
        iccRef = add(Object::stream({{"N", Object::integer(n)}, {"Filter", Object::name("FlateDecode")}}, deflate(intent.icc)));
    }
    intents.push_back(Object::dictionary({
        {"Type", Object::name("OutputIntent")}, {"S", Object::name("GTS_PDFA1")},
        {"OutputConditionIdentifier", Object::string(intent.ident)}, {"Info", Object::string(intent.ident)},
        {"RegistryName", Object::string("http://www.color.org")}, {"DestOutputProfile", iccRef}}));
    if (intent.reuse.is(Type::Ref)) {
        const Object old = conf.getk(cat, "OutputIntents");
        if (old.is(Type::Array))
            for (const Object& e : *old.arr) {  // z. B. PDF/X-Kennung mit demselben Profil behalten
                const Object oi = conf.get(e);
                if (!oi.is(Type::Dict) || conf.getk(oi, "S").is_name("GTS_PDFA1") || oi.get("DestOutputProfileRef")) continue;
                const Object* dp = oi.get("DestOutputProfile");
                if (dp && !(dp->is(Type::Ref) && dp->ref.num == iccRef.ref.num)) continue;
                intents.push_back(e);
            }
    }
    cat.set("OutputIntents", Object::array(intents));

    // Anhänge (6.8): vorhandene vervollständigen und mit dem Dokument verknüpfen, Rechnungsdaten anhängen
    Object names = conf.get(cat.get("Names") ? *cat.get("Names") : Object::null());
    names = names.is(Type::Dict) ? clone(names) : Object::dictionary();
    std::vector<std::pair<std::string, Object>> entries;
    bool treeChanged = false;
    if (const Object* old = names.get("EmbeddedFiles")) {
        std::set<int> seenNodes;
        std::function<void(const Object&, int)> walk = [&](const Object& nodeObj, int depth) {
            if (depth > 32) return;
            if (nodeObj.is(Type::Ref) && !seenNodes.insert(nodeObj.ref.num).second) return;
            const Object node = conf.get(nodeObj);
            const Object arr = conf.getk(node, "Names");
            if (arr.is(Type::Array))
                for (size_t k = 0; k + 1 < arr.arr->size(); k += 2) {
                    const Object key = conf.get((*arr.arr)[k]);
                    if (!key.is(Type::String)) continue;
                    const Object& val = (*arr.arr)[k + 1];
                    const Object r = conf.filespec(val);
                    if (!(val.is(Type::Ref) && r.is(Type::Ref) && val.ref.num == r.ref.num)) treeChanged = true;
                    entries.emplace_back(key.s, r);
                }
            const Object kids = conf.getk(node, "Kids");
            if (kids.is(Type::Array))
                for (const Object& kid : *kids.arr) walk(kid, depth + 1);
        };
        walk(*old, 0);
    }
    Array af;
    std::set<int> inAF;
    bool afChanged = false;
    if (const Object* old = cat.get("AF")) {
        const Object a = conf.get(*old);
        if (a.is(Type::Array))
            for (const Object& x : *a.arr) {
                const Object r = conf.filespec(x);
                if (!(x.is(Type::Ref) && r.is(Type::Ref) && x.ref.num == r.ref.num)) afChanged = true;
                af.push_back(r);
            }
    }
    if (withXml) {  // gleichnamige Rechnungsdaten werden ersetzt
        Array keep;
        for (const Object& x : af) {
            if (filespec_name(conf.get(x)) == prof.filename) continue;
            keep.push_back(x);
        }
        if (keep.size() != af.size()) afChanged = true;
        af = keep;
        const size_t before = entries.size();
        entries.erase(std::remove_if(entries.begin(), entries.end(),
                                     [&](const auto& e) { return text_to_utf8(e.first) == prof.filename; }),
                      entries.end());
        if (entries.size() != before) treeChanged = true;
    }
    for (const Object& x : af)
        if (x.is(Type::Ref)) inAF.insert(x.ref.num);
    auto associate = [&](const Object& r) {
        if (!r.is(Type::Ref) || inAF.count(r.ref.num) || conf.associated.count(r.ref.num)) return;
        const Object fs = conf.get(r);
        if (!fs.is(Type::Dict) || !conf.getk(fs, "EF").is(Type::Dict)) return;
        af.push_back(r);
        inAF.insert(r.ref.num);
        afChanged = true;
        issues.fix("ATTACHMENT_ASSOCIATION", "6.8", "Anhänge mit dem Dokument verknüpft (/AF)");
    };
    for (const auto& e : entries) associate(e.second);
    for (const Object& r : conf.annotationFiles) associate(r);

    if (withXml) {
        const std::string pdfNow = iso_to_pdf_date(now);
        const Object ef = add(Object::stream(
            {{"Type", Object::name("EmbeddedFile")}, {"Subtype", Object::name("text/xml")},
             {"Params", Object::dictionary({{"Size", Object::integer(static_cast<long long>(xmlText.size()))},
                                            {"ModDate", Object::string(pdfNow)},
                                            {"CreationDate", Object::string(pdfNow)}})},
             {"Filter", Object::name("FlateDecode")}},
            deflate(xmlText)));
        const std::string desc = !o.description.empty()
                                     ? o.description
                                     : (prof.family == "factur-x" ? "Factur-X/ZUGFeRD-Rechnung " : "ZUGFeRD-Rechnung ") + prof.level;
        const Object fs = add(Object::dictionary(
            {{"Type", Object::name("Filespec")}, {"F", Object::string(utf8_to_text(prof.filename))},
             {"UF", Object::string(utf8_to_text(prof.filename))}, {"Desc", Object::string(utf8_to_text(desc))},
             {"AFRelationship", Object::name(prof.relationship)},
             {"EF", Object::dictionary({{"F", ef}, {"UF", ef}})}}));
        af.push_back(fs);
        afChanged = true;
        entries.emplace_back(utf8_to_text(prof.filename), fs);
        treeChanged = true;
    }
    if (afChanged) cat.set("AF", Object::array(af));
    if (treeChanged) {
        // Namensbaum /EmbeddedFiles (flach, sortiert)
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Array flat;
        for (const auto& [k, v] : entries) {
            flat.push_back(Object::string(k));
            flat.push_back(v);
        }
        names.set("EmbeddedFiles", add(Object::dictionary({{"Names", Object::array(flat)}})));
        cat.set("Names", add(names));
    }
    if (!o.lang.empty()) cat.set("Lang", Object::string(utf8_to_text(o.lang)));

    // /CIDSet und /CharSet sind in PDF/A-2/3 freiwillig, müssen aber vollständig sein, wenn vorhanden.
    // Teilmengen-Schriften vieler Erzeuger haben unvollständige Angaben → entfernen statt nachrechnen.
    for (const auto& [num, obj] : doc.reachable(changes, Object::dictionary({{"Root", *rootRef}}))) {
        if (!obj.is(Type::Dict) || !obj.get("Type") || !obj.get("Type")->is_name("FontDescriptor")) continue;
        if (!obj.get("CIDSet") && !obj.get("CharSet")) continue;
        Object fd = changes.count(num) ? clone(changes[num]) : clone(obj);
        fd.erase("CIDSet");
        fd.erase("CharSet");
        changes[num] = fd;
        ++res.fontSetsRemoved;
        issues.fix("FONT_CHARSET", "6.2.11.4.2", "Unvollständige Zeichensatzangaben an Schriften entfernt (CIDSet, CharSet)");
    }
    res.fixes = issues.fixes;

    if (report) {
        report->fontsNotEmbedded = missingFonts;
        report->problems = issues.problems;
        report->fixes = issues.fixes;
        report->outputIntent = text_to_utf8(intent.ident);
        report->outputIntentSource = intent.source;
        report->outputComponents = n;
        report->pages = res.pages;
        return res;
    }
    if (!missingFonts.empty()) {
        std::vector<std::string> fontNames;
        std::string list;
        for (const std::string& f : missingFonts) {
            fontNames.push_back(json::quote(f));
            if (list.size() < 200) list += (list.empty() ? "" : ", ") + f;
        }
        throw Error(err::PdfFontsNotEmbedded, "PDF/A nicht möglich: Schriften sind nicht eingebettet (" + list + ")",
                    json::object({{"fonts", json::array(fontNames)}, {"problems", issues_json(issues.problems)}}));
    }
    if (!issues.problems.empty()) {
        const size_t more = issues.problems.size() - 1;
        throw Error(err::PdfaNotPossible,
                    "PDF/A nicht möglich: " + issues.problems.front().message +
                        (more ? " (und " + std::to_string(more) + (more == 1 ? " weiterer Befund)" : " weitere Befunde)") : ""),
                    json::object({{"problems", issues_json(issues.problems)}}));
    }

    Object catRef;
    if (catNum >= 0) {
        changes[catNum] = cat;
        catRef = *rootRef;
    } else {
        catRef = add(cat);
    }

    // Dokument-ID: erster Teil bleibt, zweiter neu
    std::string id1, id2 = id_bytes(pdfBytes.substr(0, std::min<size_t>(pdfBytes.size(), 1 << 20)) + now + xmlText);
    if (const Object* id = doc.trailer().get("ID")) {
        const Object a = doc.resolve(*id);
        if (a.is(Type::Array) && !a.arr->empty() && (*a.arr)[0].is(Type::String) && !(*a.arr)[0].s.empty())
            id1 = (*a.arr)[0].s;
    }
    if (id1.empty()) id1 = id_bytes(pdfBytes.substr(0, std::min<size_t>(pdfBytes.size(), 1 << 20)));
    Object trailer = Object::dictionary({{"Root", catRef}, {"Info", infoRef},
                                         {"ID", Object::array({Object::string(id1, true), Object::string(id2, true)})}});
    res.pdf = doc.write(changes, trailer, "1.7");
    return res;
}

}  // namespace

PdfaResult make_pdfa3(const std::string& pdfBytes, const std::string& xmlText, const PdfaOptions& o) {
    return build(pdfBytes, xmlText, o, nullptr);
}

PdfaReport check_pdfa3(const std::string& pdfBytes, const PdfaOptions& o) {
    PdfaReport r;
    build(pdfBytes, "", o, &r);
    return r;
}

// Bytes als Text: UTF-8 (BOM entfernt), UTF-16 mit BOM, sonst ISO-8859-1
std::string bytes_to_text(const std::string& b) {
    if (b.size() >= 3 && b.compare(0, 3, "\xEF\xBB\xBF") == 0) return b.substr(3);
    if (b.size() >= 2 && (b.compare(0, 2, "\xFE\xFF") == 0 || b.compare(0, 2, "\xFF\xFE") == 0)) {
        const bool be = b[0] == '\xFE';
        std::u16string u;
        for (size_t k = 2; k + 1 < b.size(); k += 2) {
            const unsigned char x = b[k], y = b[k + 1];
            u += static_cast<char16_t>(be ? (x << 8 | y) : (y << 8 | x));
        }
        return utf::utf16_to_utf8(u);
    }
    if (utf::is_valid_utf8(b)) return b;
    std::string out;
    for (unsigned char c : b) {
        if (c < 0x80) out += static_cast<char>(c);
        else { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    }
    return out;
}


std::string invoice_xml(const Document& doc) {
    const std::vector<Attachment> list = attachments(doc);
    const XmpIds ids = read_xmp_ids(doc);
    std::vector<std::string> wanted;
    if (!ids.invoiceFile.empty()) wanted.push_back(utf::to_lower_ascii(ids.invoiceFile));
    for (const char* n : {"factur-x.xml", "xrechnung.xml", "zugferd-invoice.xml"}) wanted.push_back(n);
    auto embedded = [](const Attachment& a) { return a.stream.is(Object::Type::Stream); };
    for (const std::string& w : wanted)
        for (const Attachment& a : list)
            if (embedded(a) && (utf::to_lower_ascii(a.filename) == w || utf::to_lower_ascii(a.name) == w))
                return bytes_to_text(doc.decode(a.stream));
    for (const Attachment& a : list) {
        if (!embedded(a)) continue;
        const std::string fn = utf::to_lower_ascii(a.filename.empty() ? a.name : a.filename);
        const bool xmlish = a.mimeType.find("xml") != std::string::npos ||
                            (fn.size() > 4 && fn.compare(fn.size() - 4, 4, ".xml") == 0);
        if (!xmlish) continue;
        const std::string text = bytes_to_text(doc.decode(a.stream));
        try {
            const Profile pr = detect_profile(text);
            (void)pr;
            return text;
        } catch (const Error& e) {
            // UBL ist eine Rechnung, wird aber nicht eingebettet erzeugt – beim Lesen trotzdem liefern
            if (e.num == err::EInvoiceProfile.num && e.detail.find("\"root\"") != std::string::npos &&
                (e.detail.find("\"Invoice\"") != std::string::npos || e.detail.find("\"CreditNote\"") != std::string::npos))
                return text;
            if (e.num == err::EInvoiceProfile.num && e.detail.find("\"guideline\"") != std::string::npos)
                return text;  // CII mit unbekanntem Profil: trotzdem eine Rechnung
        }
    }
    return {};
}

}  // namespace gfm::pdf
