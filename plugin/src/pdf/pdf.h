// gFM Core – PDF-Kern: Lesen (klassische und Stream-Querverweise, Objekt-Streams, Flate mit Prädiktoren,
// ASCIIHex, ASCII85), Anhänge auflisten/auspacken, vollständig neu schreiben. Ohne FileMaker-SDK und
// ohne Fremdbibliothek außer zlib, damit er auf allen Plattformen und ohne FileMaker testbar ist.
//
// Sicherheit: PDFs kommen von außen (E-Rechnungen von Lieferanten). Jeder Zugriff ist längengeprüft,
// Verschachtelung und Referenzketten sind begrenzt, entpackte Daten haben eine Obergrenze (kMaxDecoded).
// Verschlüsselte Dateien werden abgelehnt (PDF/A und damit ZUGFeRD verbieten Verschlüsselung).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gfm::pdf {

constexpr size_t kMaxDecoded = 256u * 1024 * 1024;  // Obergrenze für einen entpackten Stream
constexpr int kMaxDepth = 64;                         // Verschachtelung von Arrays/Dictionaries

struct Ref {
    int num = 0;
    int gen = 0;
    bool operator<(const Ref& o) const { return num != o.num ? num < o.num : gen < o.gen; }
    bool operator==(const Ref& o) const { return num == o.num && gen == o.gen; }
};

struct Object;
using Array = std::vector<Object>;
using Dict = std::vector<std::pair<std::string, Object>>;  // Reihenfolge bleibt erhalten

struct Object {
    enum class Type { Null, Bool, Int, Real, String, Name, Array, Dict, Ref, Stream };
    Type type = Type::Null;
    bool b = false;
    long long i = 0;
    double r = 0;
    std::string s;               // String-Bytes bzw. Name (ohne "/", #xx aufgelöst)
    bool hex = false;            // String war <…> geschrieben (nur zum Zurückschreiben)
    std::shared_ptr<Array> arr;  // Array
    std::shared_ptr<Dict> dict;  // Dict und Stream
    std::shared_ptr<std::string> data;  // Stream: Rohdaten wie in der Datei (noch gefiltert)
    Ref ref;

    static Object null() { return {}; }
    static Object boolean(bool v);
    static Object integer(long long v);
    static Object real(double v);
    static Object string(std::string bytes, bool hexForm = false);
    static Object name(std::string n);
    static Object array(Array a = {});
    static Object dictionary(Dict d = {});
    static Object reference(Ref r);
    static Object stream(Dict d, std::string raw);

    bool is(Type t) const { return type == t; }
    bool is_null() const { return type == Type::Null; }
    bool is_number() const { return type == Type::Int || type == Type::Real; }
    double number() const { return type == Type::Int ? static_cast<double>(i) : r; }
    bool is_name(const char* n) const { return type == Type::Name && s == n; }

    // Dict/Stream-Zugriff (ohne Auflösen von Referenzen)
    const Object* get(const std::string& key) const;
    void set(const std::string& key, Object value);  // ersetzt oder hängt an
    void erase(const std::string& key);
};

// Text-String (PDFDocEncoding, UTF-16BE mit BOM, UTF-8 mit BOM) → UTF-8
std::string text_to_utf8(const std::string& bytes);
// UTF-8 → Text-String (PDFDocEncoding, wenn möglich, sonst UTF-16BE mit BOM)
std::string utf8_to_text(const std::string& utf8);

struct XrefEntry {
    int type = 0;        // 0 frei, 1 in der Datei, 2 in einem Objekt-Stream
    uint64_t offset = 0; // Typ 1: Byte-Position; Typ 2: Nummer des Objekt-Streams
    int gen = 0;         // Typ 1: Generation; Typ 2: Index im Objekt-Stream
};

class Document {
public:
    // Wirft PDF_NOT_A_PDF, PDF_PARSE_ERROR, PDF_ENCRYPTED.
    static Document parse(std::string bytes);

    const std::string& header_version() const { return version_; }  // "1.4" aus "%PDF-1.4"
    const Object& trailer() const { return trailer_; }
    bool repaired() const { return repaired_; }  // Querverweise waren defekt, Objekte gesucht

    // Referenzen auflösen (Kette begrenzt); fehlendes Objekt → Null
    Object resolve(const Object& o) const;
    Object object(Ref r) const;
    Object catalog() const;
    Object info() const;   // Dict oder Null

    // Stream entpacken (alle Filter); wirft PDF_UNSUPPORTED/PDF_TOO_LARGE
    std::string decode(const Object& stream) const;

    int page_count() const;
    std::set<int> object_numbers() const;
    // Von Root/Info des Trailers erreichbare Objekte (ersetzte/neue aus `changes` berücksichtigt);
    // Objekt- und Querverweis-Streams zählen nicht dazu.
    std::map<int, Object> reachable(const std::map<int, Object>& changes, const Object& trailer) const;
    int max_object_number() const;

    // Vollständig neu schreiben: nur von Trailer/Root erreichbare Objekte (Objekt-Streams werden aufgelöst),
    // ersetzte/neue Objekte aus `changes` (Generation 0 bei neuen), Kopf %PDF-<version>.
    // newTrailer: Root/Info/ID werden daraus genommen (Size berechnet).
    std::string write(const std::map<int, Object>& changes, const Object& newTrailer,
                      const std::string& version = "1.7") const;

private:
    std::string bytes_;
    std::string version_;
    Object trailer_;
    std::map<int, XrefEntry> xref_;
    bool repaired_ = false;
    mutable std::map<int, Object> cache_;
    mutable std::map<int, std::pair<std::string, std::vector<std::pair<int, size_t>>>> objstm_;

    void read_xref();
    void read_xref_at(uint64_t offset, std::set<uint64_t>& seen, int depth);
    void repair();
    Object load(int num) const;
    Object load_from_objstm(int stmNum, int index, int num) const;
};

// Ein Objekt als PDF-Text (für Tests und den Schreiber)
std::string serialize(const Object& o);

// ---- Anhänge (Dateien im Dokument) ------------------------------------------------------------------
struct Attachment {
    std::string name;          // Schlüssel im Namensbaum bzw. /UF, /F
    std::string filename;      // /UF bzw. /F des Filespec
    std::string description;   // /Desc
    std::string mimeType;      // /Subtype des EmbeddedFile-Streams (z. B. text/xml)
    std::string relationship;  // /AFRelationship (Alternative, Data, Source …)
    std::string modDate;       // /Params /ModDate als ISO 8601, wenn lesbar
    long long size = -1;       // /Params /Size, sonst Länge der entpackten Daten
    bool inNameTree = false;   // im /Names /EmbeddedFiles-Baum (sonst nur /AF bzw. Seitenanmerkung)
    bool inAF = false;         // im /AF-Array des Katalogs
    Object stream;             // EmbeddedFile-Stream (aufgelöst)
};

// Reihenfolge: Namensbaum (sortiert wie in der Datei), dann /AF-Einträge, die dort fehlen,
// dann Dateianhang-Anmerkungen der Seiten.
std::vector<Attachment> attachments(const Document& doc);

// PDF-Datum "D:20261209153000+01'00'" → "2026-12-09T15:30:00+01:00" ("" wenn nicht lesbar)
std::string date_to_iso(const std::string& pdfDate);

// ---- Inhaltsströme ------------------------------------------------------------------------------------
// Zerlegt einen (entpackten) Inhaltsstrom: fn(operator, operanden) je Operator. Inline-Bilder kommen als
// Operator "BI" mit ihrem Dictionary als einzigem Operanden (Bilddaten werden übersprungen).
// Wirft PDF_PARSE_ERROR bei einem Strom, der sich nicht zerlegen lässt.
void scan_content(const std::string& data,
                  const std::function<void(const std::string& op, const std::vector<Object>& operands)>& fn);

// ---- Flate --------------------------------------------------------------------------------------------
std::string inflate(const std::string& in, size_t limit = kMaxDecoded);
std::string deflate(const std::string& in);

}  // namespace gfm::pdf
