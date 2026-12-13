// gFM Core – PDF/A-3b und E-Rechnung (siehe pdfa.h)
#include "pdf/pdfa.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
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

PdfaResult make_pdfa3(const std::string& pdfBytes, const std::string& xmlText, const PdfaOptions& o) {
    PdfaResult res;
    const Document doc = Document::parse(pdfBytes);
    res.pages = doc.page_count();
    if (const std::vector<std::string> missing = fonts_not_embedded(doc); !missing.empty()) {
        std::vector<std::string> names;
        std::string list;
        for (const std::string& n : missing) {
            names.push_back(json::quote(n));
            if (list.size() < 200) list += (list.empty() ? "" : ", ") + n;
        }
        throw Error(err::PdfFontsNotEmbedded,
                    "PDF/A nicht möglich: Schriften sind nicht eingebettet (" + list + ")",
                    json::object({{"fonts", json::array(names)}}));
    }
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
    auto add = [&](Object obj) {
        const int n = next++;
        changes[n] = std::move(obj);
        return Object::reference({n, 0});
    };

    // Katalog
    const Object* rootRef = doc.trailer().get("Root");
    Object cat = doc.catalog();
    int catNum = rootRef && rootRef->is(Object::Type::Ref) ? rootRef->ref.num : -1;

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
    if (info.is(Object::Type::Dict) && info.get("CreationDate")) {
        const Object c = doc.resolve(*info.get("CreationDate"));
        if (c.is(Object::Type::String)) created = date_to_iso(c.s);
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
    if (const Object* ir = doc.trailer().get("Info"); ir && ir->is(Object::Type::Ref)) {
        changes[ir->ref.num] = newInfo;
        infoRef = *ir;
    } else {
        infoRef = add(newInfo);
    }

    const std::string xmp = xmp_packet(m, withXml ? &prof : nullptr);
    cat.set("Metadata", add(Object::stream({{"Type", Object::name("Metadata")}, {"Subtype", Object::name("XML")}}, xmp)));

    // OutputIntent
    const std::string icc = o.icc.empty() ? srgb_icc() : o.icc;
    const int n = icc_components(icc);
    const Object iccRef = add(Object::stream({{"N", Object::integer(n)}, {"Filter", Object::name("FlateDecode")}}, deflate(icc)));
    const std::string ident = o.icc.empty() ? "sRGB IEC61966-2.1" : "Custom";
    cat.set("OutputIntents", Object::array({Object::dictionary({
        {"Type", Object::name("OutputIntent")}, {"S", Object::name("GTS_PDFA1")},
        {"OutputConditionIdentifier", Object::string(ident)}, {"Info", Object::string(ident)},
        {"RegistryName", Object::string("http://www.color.org")}, {"DestOutputProfile", iccRef}})}));

    // Rechnungsdaten anhängen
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
        // /AF: vorhandene Einträge behalten, gleichnamige ersetzen
        Array af;
        if (const Object* old = cat.get("AF")) {
            const Object a = doc.resolve(*old);
            if (a.is(Object::Type::Array))
                for (const Object& x : *a.arr) {
                    const Object f = doc.resolve(x);
                    const Object* uf = f.get("UF") ? f.get("UF") : f.get("F");
                    if (uf && uf->is(Object::Type::String) && text_to_utf8(uf->s) == prof.filename) continue;
                    af.push_back(x);
                }
        }
        af.push_back(fs);
        cat.set("AF", Object::array(af));
        // Namensbaum /EmbeddedFiles (flach, sortiert)
        Object names = doc.resolve(cat.get("Names") ? *cat.get("Names") : Object::null());
        if (!names.is(Object::Type::Dict)) names = Object::dictionary();
        else names = Object::dictionary(*names.dict);
        std::vector<std::pair<std::string, Object>> entries;
        if (const Object* old = names.get("EmbeddedFiles")) {
            std::function<void(const Object&, int)> walk = [&](const Object& nodeObj, int depth) {
                if (depth > 32) return;
                const Object node = doc.resolve(nodeObj);
                const Object arr = doc.resolve(node.get("Names") ? *node.get("Names") : Object::null());
                if (arr.is(Object::Type::Array))
                    for (size_t k = 0; k + 1 < arr.arr->size(); k += 2) {
                        const Object key = doc.resolve((*arr.arr)[k]);
                        if (key.is(Object::Type::String) && text_to_utf8(key.s) != prof.filename)
                            entries.emplace_back(key.s, (*arr.arr)[k + 1]);
                    }
                const Object kids = doc.resolve(node.get("Kids") ? *node.get("Kids") : Object::null());
                if (kids.is(Object::Type::Array))
                    for (const Object& kid : *kids.arr) walk(kid, depth + 1);
            };
            walk(*old, 0);
        }
        entries.emplace_back(utf8_to_text(prof.filename), fs);
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Array flat;
        for (const auto& [k, v] : entries) {
            flat.push_back(Object::string(k));
            flat.push_back(v);
        }
        names.set("EmbeddedFiles", add(Object::dictionary({{"Names", Object::array(flat)}})));
        names.erase("JavaScript");
        cat.set("Names", add(names));
    } else if (const Object* nm = cat.get("Names")) {
        Object names = doc.resolve(*nm);
        if (names.is(Object::Type::Dict) && names.get("JavaScript")) {
            names = Object::dictionary(*names.dict);
            names.erase("JavaScript");
            cat.set("Names", add(names));
        }
    }

    // In PDF/A verboten bzw. überflüssig
    cat.erase("AA");
    cat.erase("Version");  // Kopf ist 1.7
    if (const Object* oa = cat.get("OpenAction")) {
        const Object a = doc.resolve(*oa);
        if (a.is(Object::Type::Dict) && a.get("S") && (a.get("S")->is_name("JavaScript") || a.get("S")->is_name("Launch")))
            cat.erase("OpenAction");
    }
    if (!o.lang.empty()) cat.set("Lang", Object::string(utf8_to_text(o.lang)));

    // Anmerkungen: Druck-Flag setzen, Ausblenden entfernen (PDF/A 6.3.2)
    std::set<int> seenPages;
    std::function<void(const Object&, int)> walkPages = [&](const Object& nodeObj, int depth) {
        if (depth > 64) return;
        if (nodeObj.is(Object::Type::Ref) && !seenPages.insert(nodeObj.ref.num).second) return;
        const Object node = doc.resolve(nodeObj);
        if (!node.is(Object::Type::Dict)) return;
        const Object kids = doc.resolve(node.get("Kids") ? *node.get("Kids") : Object::null());
        if (kids.is(Object::Type::Array)) {
            for (const Object& kid : *kids.arr) walkPages(kid, depth + 1);
            return;
        }
        const Object* annRef = node.get("Annots");
        if (!annRef) return;
        Object annots = doc.resolve(*annRef);
        if (!annots.is(Object::Type::Array)) return;
        bool arrayChanged = false;
        Array newArr = *annots.arr;
        for (Object& an : newArr) {
            Object a = an.is(Object::Type::Ref) ? (changes.count(an.ref.num) ? changes[an.ref.num] : doc.resolve(an)) : an;
            if (!a.is(Object::Type::Dict)) continue;
            const Object* st = a.get("Subtype");
            if (st && st->is_name("Popup")) continue;
            long long f = 0;
            if (const Object* fl = a.get("F"); fl && fl->is_number()) f = static_cast<long long>(fl->number());
            const long long nf = (f | 4) & ~static_cast<long long>(1 | 2 | 32);
            if (nf == f && a.get("F")) continue;
            a = Object::dictionary(*a.dict);
            a.set("F", Object::integer(nf));
            ++res.annotationsFixed;
            if (an.is(Object::Type::Ref)) changes[an.ref.num] = a;
            else { an = a; arrayChanged = true; }
        }
        if (arrayChanged) {
            if (annRef->is(Object::Type::Ref)) changes[annRef->ref.num] = Object::array(newArr);
            else if (nodeObj.is(Object::Type::Ref)) {
                Object page = changes.count(nodeObj.ref.num) ? changes[nodeObj.ref.num] : Object::dictionary(*node.dict);
                page.set("Annots", Object::array(newArr));
                changes[nodeObj.ref.num] = page;
            }
        }
    };
    walkPages(cat.get("Pages") ? *cat.get("Pages") : Object::null(), 0);

    // /CIDSet und /CharSet sind in PDF/A-2/3 freiwillig, müssen aber vollständig sein, wenn vorhanden.
    // Teilmengen-Schriften vieler Erzeuger haben unvollständige Angaben → entfernen statt nachrechnen.
    for (const auto& [num, obj] : doc.reachable(changes, Object::dictionary({{"Root", *rootRef}}))) {
        if (!obj.is(Object::Type::Dict) || !obj.get("Type") || !obj.get("Type")->is_name("FontDescriptor")) continue;
        if (!obj.get("CIDSet") && !obj.get("CharSet")) continue;
        Object fd = changes.count(num) ? changes[num] : Object::dictionary(*obj.dict);
        fd.erase("CIDSet");
        fd.erase("CharSet");
        changes[num] = fd;
        ++res.fontSetsRemoved;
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
        if (a.is(Object::Type::Array) && !a.arr->empty() && (*a.arr)[0].is(Object::Type::String) && !(*a.arr)[0].s.empty())
            id1 = (*a.arr)[0].s;
    }
    if (id1.empty()) id1 = id_bytes(pdfBytes.substr(0, std::min<size_t>(pdfBytes.size(), 1 << 20)));
    Object trailer = Object::dictionary({{"Root", catRef}, {"Info", infoRef},
                                         {"ID", Object::array({Object::string(id1, true), Object::string(id2, true)})}});
    res.pdf = doc.write(changes, trailer, "1.7");
    return res;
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
