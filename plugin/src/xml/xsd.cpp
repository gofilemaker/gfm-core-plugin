// gFM Core – Prüfung gegen XML-Schema (siehe xsd.h)
#include "xml/xsd.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>

#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlIO.h>
#include <libxml/xmlerror.h>
#include <libxml/xmlschemas.h>
#include <zlib.h>

#include "util/util.h"

namespace gfm::xml {
namespace {

struct EmbeddedXsd {
    const char* path;
    size_t size;
    size_t zsize;
    const unsigned char* data;
};
#include "xml/xsd_data.inc"

// wie xml.cpp: keine Entitäts-Ersetzung, keine DTD, kein Netz, Meldungen am Kontext statt auf stderr
constexpr int kParseOptions = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
constexpr const char* kXsdNs = "http://www.w3.org/2001/XMLSchema";
constexpr const char* kScheme = "gfmxsd:/";
constexpr size_t kMaxSchemaFile = 16u * 1024 * 1024;
constexpr size_t kMaxSchemaFiles = 200;

#if LIBXML_VERSION >= 21200
using XmlErrorArg = const xmlError*;
#else
using XmlErrorArg = xmlErrorPtr;
#endif

struct FreeDoc { void operator()(xmlDoc* d) const { xmlFreeDoc(d); } };
struct FreeParser { void operator()(xmlParserCtxt* c) const { xmlFreeParserCtxt(c); } };
struct FreeXmlChar { void operator()(xmlChar* p) const { xmlFree(p); } };
using DocPtr = std::unique_ptr<xmlDoc, FreeDoc>;

std::string to_string(const xmlChar* s) { return s ? std::string(reinterpret_cast<const char*>(s)) : std::string(); }
std::string owned(xmlChar* s) {
    std::unique_ptr<xmlChar, FreeXmlChar> guard(s);
    return to_string(s);
}
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
std::string trim_message(const char* msg) {
    std::string m = msg ? msg : "";
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r' || m.back() == ' ')) m.pop_back();
    return m;
}

struct Builtin {
    const char* name;
    const char* main;
    const char* label;
};
const Builtin kBuiltins[] = {
    {"cii", "cii/CrossIndustryInvoice_100pD16B.xsd",
     "UN/CEFACT Cross Industry Invoice D16B (ZUGFeRD 2.x/Factur-X, XRechnung CII)"},
    {"ubl-invoice", "ubl/maindoc/UBL-Invoice-2.1.xsd", "OASIS UBL 2.1 Invoice (XRechnung UBL, Peppol BIS Billing)"},
    {"ubl-creditnote", "ubl/maindoc/UBL-CreditNote-2.1.xsd", "OASIS UBL 2.1 CreditNote (XRechnung UBL, Peppol BIS Billing)"},
    {"ebinterface", "ebinterface/6p1/Invoice.xsd", "ebInterface 6.1"},
};
const Builtin* find_builtin(const std::string& name) {
    for (const Builtin& b : kBuiltins)
        if (name == b.name) return &b;
    return nullptr;
}

bool embedded(const std::string& vpath, std::string& out) {
    for (const EmbeddedXsd& e : kEmbeddedXsd) {
        if (vpath != e.path) continue;
        out.assign(e.size, '\0');
        uLongf n = static_cast<uLongf>(e.size);
        if (uncompress(reinterpret_cast<Bytef*>(out.data()), &n, e.data, static_cast<uLong>(e.zsize)) != Z_OK || n != e.size)
            throw Error(err::Internal, "Eingebautes Schema beschädigt: " + vpath);
        return true;
    }
    return false;
}

std::filesystem::path to_fs_path(const std::string& utf8) {
#if defined(_WIN32)
    const std::u16string u = utf::utf8_to_utf16(utf8);
    return std::filesystem::path(std::wstring(u.begin(), u.end()));
#else
    return std::filesystem::path(utf8);
#endif
}

std::string read_schema_file(const std::string& path) {
    const std::filesystem::path p = to_fs_path(path);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec))
        throw Error(err::FileNotFound, "Schemadatei nicht gefunden: " + path, json::object({{"path", json::quote(path)}}));
    const std::uintmax_t size = std::filesystem::file_size(p, ec);
    if (ec || size > kMaxSchemaFile)
        throw Error(err::XmlSchemaError, "Schemadatei nicht lesbar oder größer als 16 MB: " + path,
                    json::object({{"path", json::quote(path)}}));
    std::ifstream in(p, std::ios::binary);
    std::string data(static_cast<size_t>(size), '\0');
    in.read(data.data(), static_cast<std::streamsize>(size));
    if (!in || static_cast<std::uintmax_t>(in.gcount()) != size)
        throw Error(err::IoError, "Schemadatei nicht lesbar: " + path, json::object({{"path", json::quote(path)}}));
    return data;
}

std::string percent_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

bool is_drive(const std::string& s) {
    return s.size() >= 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':' &&
           (s.size() == 2 || s[2] == '/' || s[2] == '\\');
}
// "http:", "urn:", "file:" … (nicht "C:")
std::string scheme_of(const std::string& s) {
    if (s.empty() || !std::isalpha(static_cast<unsigned char>(s[0])) || is_drive(s)) return "";
    for (size_t i = 1; i < s.size(); ++i) {
        const char c = s[i];
        if (c == ':') return utf::to_lower_ascii(s.substr(0, i));
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '+' && c != '-' && c != '.') return "";
    }
    return "";
}
bool is_absolute(const std::string& s) { return !s.empty() && (s[0] == '/' || s[0] == '\\' || is_drive(s)); }

// Ordner des Basispfads + relativer Verweis, "." und ".." aufgelöst, Trenner "/".
// virtualFs: eingebauter Satz – nicht über die Wurzel hinaus.
std::string resolve_path(const std::string& base, const std::string& ref, bool virtualFs) {
    std::string combined;
    if (is_absolute(ref)) {
        combined = ref;
    } else {
        const size_t slash = base.find_last_of("/\\");
        combined = (slash == std::string::npos ? std::string() : base.substr(0, slash + 1)) + ref;
    }
    std::string root;
    size_t pos = 0;
    if (combined.size() >= 2 && (combined[0] == '/' || combined[0] == '\\') && (combined[1] == '/' || combined[1] == '\\')) {
        root = "//";  // UNC
        pos = 2;
    } else if (is_drive(combined)) {
        root = combined.substr(0, 2) + "/";
        pos = 2;
    } else if (!combined.empty() && (combined[0] == '/' || combined[0] == '\\')) {
        root = "/";
        pos = 1;
    }
    std::vector<std::string> parts;
    std::string cur;
    auto flush = [&] {
        if (cur.empty() || cur == ".") {
        } else if (cur == "..") {
            if (parts.empty() || parts.back() == "..") {
                if (virtualFs || !root.empty()) throw Error(err::XmlSchemaError, "Verweis führt aus dem Schemaordner: " + ref);
                parts.push_back("..");
            } else {
                parts.pop_back();
            }
        } else {
            parts.push_back(cur);
        }
        cur.clear();
    };
    for (; pos < combined.size(); ++pos) {
        if (combined[pos] == '/' || combined[pos] == '\\') flush();
        else cur += combined[pos];
    }
    flush();
    std::string out = root;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? "/" : "") + parts[i];
    return out;
}

// ---- Schemasatz vorbereiten: lesen, Entitäten prüfen, DTD entfernen, Verweise umschreiben ----------------

struct Bundle {
    std::map<std::string, std::string> files;  // gfmxsd-Adresse → bereinigtes XSD
    std::string mainUri;
    uint64_t fingerprint = 1469598103934665603ull;  // FNV-1a über Pfade und Inhalte
};

void fnv(uint64_t& h, const std::string& s) {
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    h ^= 0xff;
    h *= 1099511628211ull;
}

DocPtr parse_schema_doc(const std::string& content, const std::string& name, int extra) {
    if (content.size() > static_cast<size_t>(INT_MAX)) throw Error(err::XmlSchemaError, "Schema zu groß: " + name);
    std::unique_ptr<xmlParserCtxt, FreeParser> ctxt(xmlNewParserCtxt());
    if (!ctxt) throw Error(err::OutOfMemory, "Kein Speicher für den XML-Parser");
    xmlDoc* doc = xmlCtxtReadMemory(ctxt.get(), content.data(), static_cast<int>(content.size()), "schema.xsd", nullptr,
                                    kParseOptions | extra);
    if (!doc) {
        const xmlError* e = xmlCtxtGetLastError(ctxt.get());
        const std::string msg = e ? trim_message(e->message) : "unbekannter Fehler";
        throw Error(err::XmlSchemaError, "Schema nicht lesbar (" + name + "): " + msg,
                    json::object({{"file", json::quote(name)}, {"line", json::number(e ? e->line : 0)}, {"libxml2", json::quote(msg)}}));
    }
    return DocPtr(doc);
}

void rewrite_locations(xmlNode* node, const std::function<std::string(const std::string&)>& map) {
    for (xmlNode* n = node; n; n = n->next) {
        if (n->type != XML_ELEMENT_NODE) continue;
        if (n->ns && n->ns->href && std::strcmp(reinterpret_cast<const char*>(n->ns->href), kXsdNs) == 0) {
            const char* local = reinterpret_cast<const char*>(n->name);
            if (!std::strcmp(local, "include") || !std::strcmp(local, "import") || !std::strcmp(local, "redefine") ||
                !std::strcmp(local, "override")) {
                const std::string loc = owned(xmlGetNoNsProp(n, BAD_CAST "schemaLocation"));
                if (!loc.empty()) xmlSetProp(n, BAD_CAST "schemaLocation", BAD_CAST map(loc).c_str());
            }
        }
        rewrite_locations(n->children, map);
    }
}

Bundle prepare(const std::string& mainPath, const std::string* mainText, bool virtualFs, bool allowRefs) {
    static std::atomic<unsigned long long> session{0};
    const std::string prefix = std::string(kScheme) + "s" + std::to_string(++session) + "/";
    Bundle b;
    std::map<std::string, size_t> index;
    std::deque<std::string> queue;
    index[mainPath] = 0;
    queue.push_back(mainPath);
    while (!queue.empty()) {
        const std::string path = queue.front();
        queue.pop_front();
        const size_t id = index[path];
        std::string content;
        if (id == 0 && mainText) {
            content = *mainText;
        } else if (virtualFs) {
            if (!embedded(path, content)) throw Error(err::Internal, "Eingebautes Schema unvollständig: " + path);
        } else {
            content = read_schema_file(path);
        }
        fnv(b.fingerprint, path);
        fnv(b.fingerprint, content);
        const std::string name = path.empty() ? std::string("Schema") : path;

        // 1. Durchgang ohne Entitäts-Ersetzung: externe Entitäten werden nie geladen, nur erkannt.
        DocPtr doc = parse_schema_doc(content, name, 0);
        if (xmlDtd* dtd = xmlGetIntSubset(doc.get())) {
            for (xmlNode* n = dtd->children; n; n = n->next) {
                if (n->type != XML_ENTITY_DECL) continue;
                const xmlEntity* ent = reinterpret_cast<const xmlEntity*>(n);
                if (ent->etype == XML_EXTERNAL_GENERAL_PARSED_ENTITY || ent->etype == XML_EXTERNAL_GENERAL_UNPARSED_ENTITY ||
                    ent->etype == XML_EXTERNAL_PARAMETER_ENTITY)
                    throw Error(err::XmlSchemaError,
                                "Schema " + name + " deklariert die externe Entität \"" + to_string(ent->name) +
                                    "\"; solche Schemata werden aus Sicherheitsgründen nicht geladen");
            }
            // 2. Durchgang: nur interne Entitäten vorhanden → einsetzen, danach die DTD entfernen.
            doc = parse_schema_doc(content, name, XML_PARSE_NOENT);
            if (xmlDtd* d2 = xmlGetIntSubset(doc.get())) {
                xmlUnlinkNode(reinterpret_cast<xmlNode*>(d2));
                xmlFreeDtd(d2);
            }
        }
        rewrite_locations(xmlDocGetRootElement(doc.get()), [&](const std::string& rawLoc) {
            const std::string loc = trim(rawLoc);
            std::string target;
            const std::string scheme = scheme_of(loc);
            if (scheme == "file" && !virtualFs) {
                std::string p = loc.substr(5);
                if (p.rfind("//localhost/", 0) == 0) p = p.substr(11);
                else if (p.rfind("//", 0) == 0) p = p.substr(2);
                p = percent_decode(p);
                if (p.size() >= 3 && p[0] == '/' && is_drive(p.substr(1))) p = p.substr(1);
                target = resolve_path("", p, false);
            } else if (!scheme.empty()) {
                throw Error(err::XmlSchemaError,
                            "Das Schema " + name + " verweist auf " + loc +
                                ". gFM Core lädt keine Schemata aus dem Netz: Datei bitte lokal ablegen und relativ angeben.",
                            json::object({{"file", json::quote(name)}, {"schemaLocation", json::quote(loc)}}));
            } else if (!allowRefs && id == 0) {
                throw Error(err::XmlSchemaError,
                            "Das Schema verweist auf " + loc +
                                ". Bei einem Schema als Text gibt es keinen Ordner für Verweise: Schema bitte als Datei (Pfad) übergeben.",
                            json::object({{"schemaLocation", json::quote(loc)}}));
            } else {
                if (!virtualFs && is_absolute(loc)) target = resolve_path("", loc, false);
                else target = resolve_path(path, percent_decode(loc), virtualFs);
            }
            auto it = index.find(target);
            if (it == index.end()) {
                if (index.size() >= kMaxSchemaFiles) throw Error(err::XmlSchemaError, "Mehr als 200 Schemadateien");
                it = index.emplace(target, index.size()).first;
                queue.push_back(target);
            }
            return prefix + std::to_string(it->second) + ".xsd";
        });
        xmlChar* mem = nullptr;
        int size = 0;
        xmlDocDumpMemoryEnc(doc.get(), &mem, &size, "UTF-8");
        if (!mem) throw Error(err::OutOfMemory, "Kein Speicher für das Schema");
        b.files[prefix + std::to_string(id) + ".xsd"] = std::string(reinterpret_cast<const char*>(mem), static_cast<size_t>(size));
        xmlFree(mem);
    }
    b.mainUri = prefix + "0.xsd";
    return b;
}

// ---- Lader: nur Adressen des aktuellen Satzes, sonst nichts -------------------------------------------------

#if LIBXML_VERSION >= 21400
xmlParserErrors bundle_loader(void* data, const char* url, const char*, xmlResourceType, xmlParserInputFlags,
                              xmlParserInput** out) {
    *out = nullptr;
    const Bundle* b = static_cast<const Bundle*>(data);
    const auto it = url ? b->files.find(url) : b->files.end();
    if (it == b->files.end()) return XML_IO_ENOENT;  // kein Netz, keine Dateien
    *out = xmlNewInputFromMemory(url, it->second.data(), it->second.size(), static_cast<xmlParserInputFlags>(0));
    return *out ? XML_ERR_OK : XML_ERR_NO_MEMORY;
}
#else
std::mutex gRegistryMutex;
std::map<std::string, std::shared_ptr<const std::string>> gRegistry;

struct Reader {
    std::shared_ptr<const std::string> data;
    size_t pos = 0;
};
int io_match(const char* uri) { return uri && std::strncmp(uri, kScheme, std::strlen(kScheme)) == 0; }
void* io_open(const char* uri) {
    std::lock_guard<std::mutex> lock(gRegistryMutex);
    const auto it = gRegistry.find(uri);
    if (it == gRegistry.end()) return nullptr;
    return new Reader{it->second, 0};
}
int io_read(void* ctx, char* buffer, int len) {
    Reader* r = static_cast<Reader*>(ctx);
    if (len <= 0) return 0;
    const size_t n = std::min(static_cast<size_t>(len), r->data->size() - r->pos);
    std::memcpy(buffer, r->data->data() + r->pos, n);
    r->pos += n;
    return static_cast<int>(n);
}
int io_close(void* ctx) {
    delete static_cast<Reader*>(ctx);
    return 0;
}
// Registriert die Adressen eines Satzes für die Dauer der Übersetzung.
struct Registration {
    std::vector<std::string> keys;
    explicit Registration(const Bundle& b) {
        static std::once_flag once;
        std::call_once(once, [] { xmlRegisterInputCallbacks(io_match, io_open, io_read, io_close); });
        std::lock_guard<std::mutex> lock(gRegistryMutex);
        for (const auto& f : b.files) {
            gRegistry[f.first] = std::make_shared<const std::string>(f.second);
            keys.push_back(f.first);
        }
    }
    ~Registration() {
        std::lock_guard<std::mutex> lock(gRegistryMutex);
        for (const auto& k : keys) gRegistry.erase(k);
    }
};
#endif

struct SchemaErrors {
    std::vector<std::string> messages;
    static void collect(void* user, XmlErrorArg e) {
        auto* self = static_cast<SchemaErrors*>(user);
        if (e && e->message && self->messages.size() < 20) self->messages.push_back(trim_message(e->message));
    }
};

std::shared_ptr<xmlSchema> compile(const Bundle& b) {
#if LIBXML_VERSION < 21400
    Registration reg(b);
#endif
    SchemaErrors errors;
    xmlSchemaParserCtxt* pc = xmlSchemaNewParserCtxt(b.mainUri.c_str());
    if (!pc) throw Error(err::OutOfMemory, "Kein Speicher für den Schema-Parser");
    xmlSchemaSetParserStructuredErrors(pc, SchemaErrors::collect, &errors);
#if LIBXML_VERSION >= 21400
    xmlSchemaSetResourceLoader(pc, bundle_loader, const_cast<Bundle*>(&b));
#endif
    xmlSchema* s = xmlSchemaParse(pc);
    xmlSchemaFreeParserCtxt(pc);
    if (!s) {
        std::vector<std::string> items;
        for (const auto& m : errors.messages) items.push_back(json::quote(m));
        throw Error(err::XmlSchemaError,
                    "Schema fehlerhaft: " + (errors.messages.empty() ? std::string("libxml2 meldet keinen Grund") : errors.messages[0]),
                    json::object({{"messages", json::array(items)}}));
    }
    return std::shared_ptr<xmlSchema>(s, xmlSchemaFree);
}

// Übersetzte Schemata: eingebaute dauerhaft, eigene die letzten acht (nach Inhalt).
std::mutex gCacheMutex;
std::map<std::string, std::shared_ptr<xmlSchema>> gBuiltinCache;
std::deque<std::pair<uint64_t, std::shared_ptr<xmlSchema>>> gCustomCache;

std::shared_ptr<xmlSchema> builtin_schema(const Builtin& bi) {
    {
        std::lock_guard<std::mutex> lock(gCacheMutex);
        const auto it = gBuiltinCache.find(bi.name);
        if (it != gBuiltinCache.end()) return it->second;
    }
    std::shared_ptr<xmlSchema> s = compile(prepare(bi.main, nullptr, true, true));
    std::lock_guard<std::mutex> lock(gCacheMutex);
    return gBuiltinCache.emplace(bi.name, s).first->second;
}

std::shared_ptr<xmlSchema> custom_schema(const SchemaSource& src) {
    Bundle b = !src.path.empty() ? prepare(resolve_path("", src.path, false), nullptr, false, true)
                                 : prepare(src.baseDir.empty() ? std::string() : resolve_path("", src.baseDir, false) + "/schema.xsd",
                                           &src.text, false, !src.baseDir.empty());
    {
        std::lock_guard<std::mutex> lock(gCacheMutex);
        for (const auto& c : gCustomCache)
            if (c.first == b.fingerprint) return c.second;
    }
    std::shared_ptr<xmlSchema> s = compile(b);
    std::lock_guard<std::mutex> lock(gCacheMutex);
    gCustomCache.emplace_back(b.fingerprint, s);
    if (gCustomCache.size() > 8) gCustomCache.pop_front();
    return s;
}

// ---- Meldungen ---------------------------------------------------------------------------------------------

std::string known_prefix(const std::string& ns) {
    static const std::pair<const char*, const char*> kNs[] = {
        {"urn:un:unece:uncefact:data:standard:CrossIndustryInvoice:100", "rsm"},
        {"urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:100", "ram"},
        {"urn:un:unece:uncefact:data:standard:UnqualifiedDataType:100", "udt"},
        {"urn:un:unece:uncefact:data:standard:QualifiedDataType:100", "qdt"},
        {"urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2", "cac"},
        {"urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2", "cbc"},
        {"urn:oasis:names:specification:ubl:schema:xsd:CommonExtensionComponents-2", "ext"},
        {"http://www.w3.org/2001/XMLSchema", "xs"},
    };
    for (const auto& p : kNs)
        if (ns == p.first) return p.second;
    return "";
}

// "{uri}name" → "präfix:name" (Präfix aus der Instanz, sonst ein übliches)
std::string qualify(const std::string& text, xmlDoc* doc, xmlNode* node) {
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        const size_t open = text.find('{', i);
        const size_t close = open == std::string::npos ? std::string::npos : text.find('}', open);
        if (open == std::string::npos || close == std::string::npos || close - open < 3 ||
            text.compare(open + 1, 1, "'") == 0) {
            out += text.substr(i);
            break;
        }
        out += text.substr(i, open - i);
        const std::string ns = text.substr(open + 1, close - open - 1);
        std::string prefix;
        bool found = false;
        if (doc && node) {
            xmlNode* scope = node->type == XML_ATTRIBUTE_NODE ? node->parent : node;
            if (scope && scope->type == XML_ELEMENT_NODE)
                if (xmlNs* x = xmlSearchNsByHref(doc, scope, BAD_CAST ns.c_str())) {
                    prefix = to_string(x->prefix);
                    found = true;
                }
        }
        if (!found) prefix = known_prefix(ns);
        if (!prefix.empty()) out += prefix + ":";
        i = close + 1;
    }
    return out;
}

// Wert zwischen dem n-ten Paar einfacher Anführungszeichen ab pos
std::string quoted(const std::string& s, size_t from, size_t* end = nullptr) {
    const size_t a = s.find('\'', from);
    if (a == std::string::npos) return "";
    const size_t b = s.find('\'', a + 1);
    if (b == std::string::npos) return "";
    if (end) *end = b + 1;
    return s.substr(a + 1, b - a - 1);
}
std::string after(const std::string& s, const std::string& marker) {
    const size_t p = s.find(marker);
    return p == std::string::npos ? std::string() : s.substr(p + marker.size());
}
std::string expected_list(const std::string& rest) {
    const size_t a = rest.find("( ");
    const size_t b = rest.rfind(" )");
    if (a == std::string::npos || b == std::string::npos || b <= a) return "";
    std::string list = rest.substr(a + 2, b - a - 2);
    if (list.size() > 400) list = list.substr(0, 400) + " …";
    return list;
}
std::string type_hint(const std::string& type) {
    if (type == "xs:decimal") return " (Zahl mit Punkt als Dezimaltrenner, z. B. 1234.50)";
    if (type == "xs:date") return " (Datum im Format JJJJ-MM-TT)";
    if (type == "xs:dateTime") return " (Zeitpunkt im Format JJJJ-MM-TTThh:mm:ss)";
    if (type == "xs:boolean") return " (true oder false)";
    if (type == "xs:integer" || type == "xs:int" || type == "xs:long" || type == "xs:positiveInteger" ||
        type == "xs:nonNegativeInteger")
        return " (ganze Zahl)";
    return "";
}

std::string german(const std::string& rest) {
    if (rest.find("This element is not expected.") != std::string::npos) {
        const std::string list = expected_list(rest);
        if (list.empty()) return "Element an dieser Stelle nicht erwartet (falsche Reihenfolge, doppelt oder nicht vorgesehen)";
        return std::string("Element an dieser Stelle nicht erwartet. Erwartet ") +
               (rest.find("one of") != std::string::npos ? "wird eines von: " : "wird: ") + list;
    }
    if (rest.find("Missing child element(s).") != std::string::npos) {
        const std::string list = expected_list(rest);
        if (list.empty()) return "Pflicht-Unterelement fehlt";
        return std::string("Pflicht-Unterelement fehlt") + (rest.find("one of") != std::string::npos ? ", eines von: " : ": ") + list;
    }
    if (rest.find("is not a valid value of the atomic type '") != std::string::npos) {
        const std::string value = quoted(rest, 0);
        const std::string type = quoted(after(rest, "atomic type"), 0);
        return "Wert '" + value + "' passt nicht zum Typ " + type + type_hint(type);
    }
    if (rest.find("is not a valid value of the") != std::string::npos) {
        const std::string value = quoted(rest, 0);
        std::string hint;
        auto all = [&](const char* chars) { return !value.empty() && value.find_first_not_of(chars) == std::string::npos; };
        if (all("-0123456789.,") && value.find(',') != std::string::npos) hint = " (Zahl mit Punkt als Dezimaltrenner, z. B. 1234.50)";
        else if (all("0123456789.") && std::count(value.begin(), value.end(), '.') == 2) hint = " (Datum im Format JJJJ-MM-TT)";
        return "Wert '" + value + "' ist für dieses Element nicht gültig" + hint;
    }
    if (rest.rfind("[facet '", 0) == 0) {
        const std::string facet = quoted(rest, 0);
        const std::string body = after(rest, "] ");
        if (facet == "enumeration") {
            std::string set = body.substr(std::min(body.size(), body.find('{') == std::string::npos ? body.size() : body.find('{')));
            if (!set.empty() && set.back() == '.') set.pop_back();
            if (set.size() > 400) set = set.substr(0, 400) + " …}";
            return "Wert '" + quoted(body, 0) + "' ist nicht erlaubt. Erlaubt: " + set;
        }
        if (facet == "pattern") {
            size_t e = 0;
            const std::string value = quoted(body, 0, &e);
            return "Wert '" + value + "' hat nicht die vorgeschriebene Form (Muster " + quoted(body, e) + ")";
        }
        size_t e = 0;
        const std::string v1 = quoted(body, 0, &e);
        const std::string v2 = quoted(body, e);
        if (facet == "maxLength") return "Wert zu lang: " + v1 + " Zeichen, erlaubt sind höchstens " + v2;
        if (facet == "minLength") return "Wert zu kurz: " + v1 + " Zeichen, nötig sind mindestens " + v2;
        if (facet == "length") return "Wert hat " + v1 + " Zeichen, vorgeschrieben sind genau " + v2;
        if (facet == "totalDigits") return "Wert '" + v1 + "' hat zu viele Stellen (höchstens " + v2 + ")";
        if (facet == "fractionDigits") return "Wert '" + v1 + "' hat zu viele Nachkommastellen (höchstens " + v2 + ")";
        if (facet == "minInclusive") return "Wert '" + v1 + "' ist zu klein (mindestens " + v2 + ")";
        if (facet == "maxInclusive") return "Wert '" + v1 + "' ist zu groß (höchstens " + v2 + ")";
        if (facet == "minExclusive") return "Wert '" + v1 + "' ist zu klein (größer als " + v2 + " nötig)";
        if (facet == "maxExclusive") return "Wert '" + v1 + "' ist zu groß (kleiner als " + v2 + " nötig)";
        return "Wert verletzt die Einschränkung " + facet;
    }
    if (rest.find("is required but missing") != std::string::npos) return "Pflichtattribut " + quoted(rest, 0) + " fehlt";
    if (rest.find("is not allowed.") != std::string::npos && rest.rfind("The attribute", 0) == 0)
        return "Attribut " + quoted(rest, 0) + " ist hier nicht erlaubt";
    if (rest.find("No matching global declaration available for the validation root") != std::string::npos)
        return "Das Wurzelelement passt nicht zu diesem Schema (anderes Format oder falscher Namensraum)";
    if (rest.find("Character content other than whitespace is not allowed") != std::string::npos)
        return "Hier ist kein Text erlaubt, nur Unterelemente";
    if (rest.find("Element content is not allowed, because the content type is a simple type") != std::string::npos)
        return "Hier sind keine Unterelemente erlaubt, nur ein Wert";
    if (rest.find("because the content type is empty") != std::string::npos) return "Dieses Element muss leer sein";
    return rest;
}

struct Collector {
    ValidationResult* r;
    xmlDoc* doc;
    size_t maxErrors;
    static void collect(void* user, XmlErrorArg e) {
        auto* self = static_cast<Collector*>(user);
        if (!e) return;
        const bool warning = e->level == XML_ERR_WARNING;
        if (!warning) ++self->r->errorCount;
        std::vector<SchemaIssue>& list = warning ? self->r->warnings : self->r->errors;
        if (list.size() >= self->maxErrors) return;
        SchemaIssue is;
        is.level = warning ? "warning" : "error";
        is.detail = trim_message(e->message);
        xmlNode* node = static_cast<xmlNode*>(e->node);
        is.line = e->line;
        if (node) {
            if (is.line <= 0) is.line = static_cast<int>(xmlGetLineNo(node));
            is.path = owned(xmlGetNodePath(node));
        }
        std::string rest = is.detail;
        if (rest.rfind("Element '", 0) == 0) {
            size_t end = 0;
            is.element = qualify(quoted(rest, 0, &end), self->doc, node);
            if (rest.compare(end, 13, ", attribute '") == 0) is.attribute = qualify(quoted(rest, end, &end), self->doc, node);
            if (rest.compare(end, 2, ": ") == 0) rest = rest.substr(end + 2);
        }
        is.message = qualify(german(rest), self->doc, node);
        list.push_back(std::move(is));
    }
};

// Erster nicht aufgelöster Entitätsverweis im Baum (auch in Attributwerten); libxml2 prüft solche Bäume nicht.
const xmlNode* first_entity_ref(const xmlNode* n) {
    for (; n; n = n->next) {
        if (n->type == XML_ENTITY_REF_NODE) return n;
        if (n->type == XML_ELEMENT_NODE) {
            for (const xmlAttr* a = n->properties; a; a = a->next)
                if (const xmlNode* r = first_entity_ref(a->children)) return r;
        }
        if (const xmlNode* r = first_entity_ref(n->children)) return r;
    }
    return nullptr;
}

std::string root_key(xmlDoc* doc) {
    xmlNode* root = xmlDocGetRootElement(doc);
    if (!root) return "";
    return (root->ns ? to_string(root->ns->href) : std::string()) + "|" + to_string(root->name);
}

// ---------------------------------------------------------------- ZUGFeRD 2.6 (CII D25A-1) gegen D16B
// ZUGFeRD 2.6/Factur-X 1.10 beruht auf CII D25A-1 und lockert, was D16B noch vorschreibt. Damit eine gültige
// 2.6-Rechnung an der eingebauten D16B-Prüfung nicht scheitert, werden nur diese Stellen angeglichen; der Rest
// wird unverändert nach D16B geprüft. Zeilennummern der Befunde bleiben die der Eingabe.
const char* kRamNs = "urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:100";

bool is_ram(const xmlNode* n, const char* local) {
    return n && n->type == XML_ELEMENT_NODE && n->ns && n->ns->href &&
           std::strcmp(reinterpret_cast<const char*>(n->ns->href), kRamNs) == 0 &&
           std::strcmp(reinterpret_cast<const char*>(n->name), local) == 0;
}
std::vector<xmlNode*> ram_children(xmlNode* parent, const char* local) {
    std::vector<xmlNode*> out;
    for (xmlNode* c = parent ? parent->children : nullptr; c; c = c->next)
        if (is_ram(c, local)) out.push_back(c);
    return out;
}
xmlNode* ram_child(xmlNode* parent, const char* local) {
    for (xmlNode* c = parent ? parent->children : nullptr; c; c = c->next)
        if (is_ram(c, local)) return c;
    return nullptr;
}
xmlNode* local_child(xmlNode* parent, const char* local) {
    for (xmlNode* c = parent ? parent->children : nullptr; c; c = c->next)
        if (c->type == XML_ELEMENT_NODE && std::strcmp(reinterpret_cast<const char*>(c->name), local) == 0) return c;
    return nullptr;
}

// BT-24 einer CII-Rechnung: Factur-X/ZUGFeRD oder reines EN 16931 (gleiche Kennung wie das Profil EN 16931),
// nicht XRechnung (deren Prüfung bleibt streng D16B)
bool facturx_guideline(xmlDoc* doc) {
    xmlNode* ctx = local_child(xmlDocGetRootElement(doc), "ExchangedDocumentContext");
    xmlNode* id = local_child(local_child(ctx, "GuidelineSpecifiedDocumentContextParameter"), "ID");
    if (!id) return false;
    const std::string v = utf::to_lower_ascii(trim(owned(xmlNodeGetContent(id))));
    if (v.find("xrechnung") != std::string::npos) return false;
    return v.find("factur-x.eu") != std::string::npos || v.find("zugferd") != std::string::npos ||
           v.rfind("urn:cen.eu:en16931:2017", 0) == 0;
}

void zugferd26_relax(xmlDoc* doc, std::vector<std::string>& notes) {
    xmlNode* tx = local_child(xmlDocGetRootElement(doc), "SupplyChainTradeTransaction");
    if (!tx) return;
    auto note = [&](const std::string& s) {
        if (std::find(notes.begin(), notes.end(), s) == notes.end()) notes.push_back(s);
    };
    auto drop = [](xmlNode* n) {
        xmlUnlinkNode(n);
        xmlFreeNode(n);
    };
    auto empty_ram = [&](xmlNode* sibling, xmlNode* parent, const char* local) {
        xmlNs* ns = xmlSearchNsByHref(doc, parent, reinterpret_cast<const xmlChar*>(kRamNs));
        if (!ns) return false;
        xmlNode* n = xmlNewDocNode(doc, ns, reinterpret_cast<const xmlChar*>(local), nullptr);
        if (!n) return false;
        if (sibling) xmlAddPrevSibling(sibling, n);
        else xmlAddChild(parent, n);
        return true;
    };
    if (!ram_child(tx, "ApplicableHeaderTradeDelivery") &&
        empty_ram(ram_child(tx, "ApplicableHeaderTradeSettlement"), tx, "ApplicableHeaderTradeDelivery"))
        note("ApplicableHeaderTradeDelivery fehlt: ab ZUGFeRD 2.6 erlaubt, für die D16B-Prüfung leer ergänzt");
    for (xmlNode* li : ram_children(tx, "IncludedSupplyChainTradeLineItem")) {
        if (xmlNode* agr = ram_child(li, "SpecifiedLineTradeAgreement")) {
            for (const char* group : {"GrossPriceProductTradePrice", "NetPriceProductTradePrice"}) {
                const std::vector<xmlNode*> prices = ram_children(agr, group);
                if (prices.size() < 2) continue;
                xmlNode* keep = prices.front();
                for (xmlNode* p : prices)
                    if (!ram_child(p, "TypeCode")) { keep = p; break; }
                for (xmlNode* p : prices)
                    if (p != keep) drop(p);
                note(std::string(group) + " mehrfach (Preise mit Preisart, ZUGFeRD 2.6 EXTENDED): D16B prüft nur den maßgeblichen");
            }
            for (xmlNode* e : ram_children(agr, "EffectiveNetProductTradePrice")) {
                drop(e);
                note("EffectiveNetProductTradePrice (ZUGFeRD 2.6 EXTENDED) ist in D16B unbekannt und wurde nicht geprüft");
            }
        }
        if (xmlNode* st = ram_child(li, "SpecifiedLineTradeSettlement")) {
            const std::vector<xmlNode*> refs = ram_children(st, "InvoiceReferencedDocument");
            for (size_t i = 1; i < refs.size(); ++i) drop(refs[i]);
            if (refs.size() > 1)
                note("Mehrere InvoiceReferencedDocument in einer Position (ZUGFeRD 2.6 EXTENDED): D16B prüft nur den ersten");
        } else if (empty_ram(ram_child(li, "IncludedSubordinateTradeLineItem"), li, "SpecifiedLineTradeSettlement")) {
            note("SpecifiedLineTradeSettlement fehlt in einer Position: in ZUGFeRD 2.6 EXTENDED erlaubt, für die D16B-Prüfung leer ergänzt");
        }
    }
    // GrandTotalAmount kennt D16B nur in den Summen, 2.6 EXTENDED auch in Steuer- und Preisangaben (inklusive USt)
    std::vector<xmlNode*> totals;
    std::function<void(xmlNode*)> walk = [&](xmlNode* n) {
        for (xmlNode* c = n->children; c; c = c->next) {
            if (c->type != XML_ELEMENT_NODE) continue;
            if (is_ram(c, "GrandTotalAmount") && !is_ram(n, "SpecifiedTradeSettlementHeaderMonetarySummation")) totals.push_back(c);
            else walk(c);
        }
    };
    walk(tx);
    for (xmlNode* n : totals) drop(n);
    if (!totals.empty())
        note("GrandTotalAmount in Steuer- oder Preisangaben (ZUGFeRD 2.6 EXTENDED, Preise inklusive USt) ist in D16B unbekannt und wurde nicht geprüft");
}

std::string detect_from_doc(xmlDoc* doc) {
    const std::string k = root_key(doc);
    if (k == "urn:un:unece:uncefact:data:standard:CrossIndustryInvoice:100|CrossIndustryInvoice") return "cii";
    if (k == "urn:oasis:names:specification:ubl:schema:xsd:Invoice-2|Invoice") return "ubl-invoice";
    if (k == "urn:oasis:names:specification:ubl:schema:xsd:CreditNote-2|CreditNote") return "ubl-creditnote";
    if (k == "http://www.ebinterface.at/schema/6p1/|Invoice") return "ebinterface";
    return "";
}

}  // namespace

std::string builtin_schema_name(const std::string& name) {
    std::string n;
    for (char c : utf::to_lower_ascii(trim(name)))
        if (c != ' ' && c != '_') n += c;
    if (n.empty() || n == "auto") return "auto";
    if (n == "cii" || n == "ciid16b" || n == "d16b" || n == "zugferd" || n == "factur-x" || n == "facturx" ||
        n == "xrechnung-cii" || n == "xrechnungcii")
        return "cii";
    if (n == "ubl" || n == "ubl2.1" || n == "ubl21" || n == "xrechnung-ubl" || n == "xrechnungubl" || n == "peppol") return "ubl";
    if (n == "ubl-invoice" || n == "ublinvoice") return "ubl-invoice";
    if (n == "ubl-creditnote" || n == "ublcreditnote") return "ubl-creditnote";
    if (n == "ebinterface" || n == "ebinterface6.1" || n == "ebinterface-6.1") return "ebinterface";
    return "";
}

std::string detect_schema(const std::string& xml) {
    if (xml.empty() || xml.size() > static_cast<size_t>(INT_MAX)) return "";
    std::unique_ptr<xmlParserCtxt, FreeParser> ctxt(xmlNewParserCtxt());
    if (!ctxt) return "";
    DocPtr doc(xmlCtxtReadMemory(ctxt.get(), xml.data(), static_cast<int>(xml.size()), "gfm.xml", "UTF-8", kParseOptions));
    return doc ? detect_from_doc(doc.get()) : std::string();
}

ValidationResult validate(const std::string& xml, const SchemaSource& schema, size_t maxErrors) {
    if (xml.empty()) throw Error(err::MissingParameter, "Kein XML übergeben");
    if (xml.size() > static_cast<size_t>(INT_MAX)) throw Error(err::InvalidParameter, "XML zu groß");
    ValidationResult r;
    if (maxErrors == 0) maxErrors = 1;

    // Schema bestimmen (vor dem Lesen der Instanz nur, wenn es nicht vom Wurzelelement abhängt)
    std::string name;
    const bool custom = !schema.path.empty() || !schema.text.empty();
    if (!custom) {
        name = builtin_schema_name(schema.builtin);
        if (name.empty())
            throw Error(err::InvalidParameter,
                        "Schema unbekannt: \"" + schema.builtin + "\" (eingebaut: cii, ubl, ubl-invoice, ubl-creditnote, ebinterface, auto)");
    }

    std::unique_ptr<xmlParserCtxt, FreeParser> ctxt(xmlNewParserCtxt());
    if (!ctxt) throw Error(err::OutOfMemory, "Kein Speicher für den XML-Parser");
    DocPtr doc(xmlCtxtReadMemory(ctxt.get(), xml.data(), static_cast<int>(xml.size()), "gfm.xml", "UTF-8", kParseOptions));
    if (!doc) {
        const xmlError* e = xmlCtxtGetLastError(ctxt.get());
        SchemaIssue is;
        is.level = "error";
        is.line = e ? e->line : 0;
        is.detail = e ? trim_message(e->message) : "unbekannter Fehler";
        is.message = "XML nicht wohlgeformt: " + is.detail;
        r.wellFormed = false;
        r.valid = false;
        r.errorCount = 1;
        r.errors.push_back(is);
        r.schema = custom ? "custom" : name;
        return r;
    }

    // Entitäten der Instanz: externe werden nie geladen (Befund statt Prüfung), interne eingesetzt.
    auto refuse = [&](const std::string& message, int line) {
        SchemaIssue is;
        is.level = "error";
        is.line = line;
        is.message = message;
        r.errors.push_back(is);
        r.errorCount = 1;
        r.valid = false;
        r.schema = custom ? "custom" : name;
        return r;
    };
    if (xmlDtd* dtd = xmlGetIntSubset(doc.get())) {
        bool any = false;
        for (xmlNode* n = dtd->children; n; n = n->next) {
            if (n->type != XML_ENTITY_DECL) continue;
            const xmlEntity* ent = reinterpret_cast<const xmlEntity*>(n);
            if (ent->etype == XML_EXTERNAL_GENERAL_PARSED_ENTITY || ent->etype == XML_EXTERNAL_GENERAL_UNPARSED_ENTITY ||
                ent->etype == XML_EXTERNAL_PARAMETER_ENTITY)
                return refuse("Die XML deklariert die externe Entität \"" + to_string(ent->name) +
                                  "\"; externe Entitäten werden aus Sicherheitsgründen nicht geladen und nicht geprüft",
                              static_cast<int>(xmlGetLineNo(reinterpret_cast<xmlNode*>(dtd))));
            any = true;
        }
        if (any) {
            ctxt.reset(xmlNewParserCtxt());
            if (!ctxt) throw Error(err::OutOfMemory, "Kein Speicher für den XML-Parser");
            doc.reset(xmlCtxtReadMemory(ctxt.get(), xml.data(), static_cast<int>(xml.size()), "gfm.xml", "UTF-8",
                                        kParseOptions | XML_PARSE_NOENT));
            if (!doc) throw Error(err::XmlParseError, "XML mit Entitäten nicht lesbar");
        }
    }
    if (const xmlNode* ref = first_entity_ref(doc->children))
        return refuse("Die Entität &" + to_string(ref->name) + "; ist nicht deklariert (eine externe DTD wird nicht geladen)",
                      static_cast<int>(xmlGetLineNo(const_cast<xmlNode*>(ref->parent ? ref->parent : ref))));

    std::shared_ptr<xmlSchema> compiled;
    if (custom) {
        r.schema = "custom";
        const std::string p = !schema.path.empty() ? schema.path : std::string();
        const size_t slash = p.find_last_of("/\\");
        r.schemaLabel = p.empty() ? "eigenes Schema" : "eigenes Schema " + (slash == std::string::npos ? p : p.substr(slash + 1));
        compiled = custom_schema(schema);
    } else {
        if (name == "auto" || name == "ubl") {
            const std::string detected = detect_from_doc(doc.get());
            if (name == "ubl" && detected != "ubl-invoice" && detected != "ubl-creditnote") {
                name = "ubl-invoice";  // das Schema meldet dann das falsche Wurzelelement
            } else if (detected.empty()) {
                const std::string k = root_key(doc.get());
                throw Error(err::InvalidParameter,
                            "Kein eingebautes Schema für dieses Wurzelelement (" + k.substr(k.find('|') + 1) +
                                "). Bitte schema angeben: cii, ubl, ebinterface oder eine XSD-Datei.",
                            json::object({{"rootNamespace", json::quote(k.substr(0, k.find('|')))},
                                          {"root", json::quote(k.substr(k.find('|') + 1))}}));
            } else {
                name = detected;
            }
        }
        const Builtin* bi = find_builtin(name);
        if (!bi) throw Error(err::Internal, "Eingebautes Schema fehlt: " + name);
        r.schema = bi->name;
        r.schemaLabel = bi->label;
        compiled = builtin_schema(*bi);
        std::string asked;
        for (char c : utf::to_lower_ascii(trim(schema.builtin)))
            if (c != ' ' && c != '_') asked += c;
        if (name == "cii" && asked != "d16b" && asked != "ciid16b" && facturx_guideline(doc.get()))
            zugferd26_relax(doc.get(), r.notes);
    }

    xmlSchemaValidCtxt* vc = xmlSchemaNewValidCtxt(compiled.get());
    if (!vc) throw Error(err::OutOfMemory, "Kein Speicher für die Schemaprüfung");
    Collector col{&r, doc.get(), maxErrors};
    xmlSchemaSetValidStructuredErrors(vc, Collector::collect, &col);
    const int rc = xmlSchemaValidateDoc(vc, doc.get());
    xmlSchemaFreeValidCtxt(vc);
    if (rc < 0) throw Error(err::XmlSchemaError, "Interner Fehler der Schemaprüfung (libxml2)");
    r.valid = rc == 0 && r.errorCount == 0;
    return r;
}

std::string validation_json(const ValidationResult& r) {
    auto issues = [](const std::vector<SchemaIssue>& list) {
        std::vector<std::string> items;
        for (const SchemaIssue& is : list) {
            std::vector<std::pair<std::string, std::string>> m = {{"line", json::number(is.line)},
                                                                  {"path", json::quote(is.path)},
                                                                  {"element", json::quote(is.element)}};
            if (!is.attribute.empty()) m.emplace_back("attribute", json::quote(is.attribute));
            m.emplace_back("message", json::quote(is.message));
            m.emplace_back("detail", json::quote(is.detail));
            items.push_back(json::object(m));
        }
        return json::array(items);
    };
    return json::object({{"valid", json::boolean(r.valid)},
                         {"wellFormed", json::boolean(r.wellFormed)},
                         {"schema", json::quote(r.schema)},
                         {"schemaLabel", json::quote(r.schemaLabel)},
                         {"errorCount", json::number(static_cast<long long>(r.errorCount))},
                         {"truncated", json::boolean(r.errorCount > r.errors.size())},
                         {"errors", issues(r.errors)},
                         {"warnings", issues(r.warnings)},
                         {"notes", json::array([&] {
                              std::vector<std::string> n;
                              for (const std::string& s : r.notes) n.push_back(json::quote(s));
                              return n;
                          }())}});
}

}  // namespace gfm::xml
