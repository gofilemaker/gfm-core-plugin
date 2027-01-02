// gFM Core – SDK-unabhängige Hilfsfunktionen (ohne FileMaker testbar)
#pragma once

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "gfm/errors.h"

namespace gfm {

// ---- Fehler -------------------------------------------------------------------
// Wird von Modulfunktionen geworfen und vom Dispatcher in Fehler-JSON umgewandelt.
class Error : public std::runtime_error {
public:
    Error(const err::Code& c, const std::string& message, std::string detailJson = {})
        : std::runtime_error(message), code(c.code), num(c.num), detail(std::move(detailJson)) {}
    std::string code;
    int num;
    std::string detail;  // gültiges JSON-Objekt oder leer
};

// {"gfmError":{"code":…,"num":…,"message":…,"function":…,"detail":{…}}}
std::string error_json(const Error& e, const std::string& function);

// ---- UTF-8 / UTF-16 -----------------------------------------------------------
namespace utf {
// Ungültige Folgen werden durch U+FFFD ersetzt; *valid meldet, ob die Eingabe gültig war.
std::string utf16_to_utf8(const std::u16string& s, bool* valid = nullptr);
std::u16string utf8_to_utf16(const std::string& s, bool* valid = nullptr);
bool is_valid_utf8(const std::string& s);
std::string to_lower_ascii(std::string s);
// Zusammengesetzte Form (NFC), wie FileMaker Text vergleicht. Nur auf macOS (CoreFoundation): APFS/HFS+
// liefern Namen oft zerlegt (NFD) und finden sie in jeder Form wieder. Windows (NTFS) und Linux vergleichen
// Dateinamen Byte für Byte; dort bleibt der Name unverändert, sonst fände File.Exists ihn nicht wieder.
// Ungültiges UTF-8 wird unverändert zurückgegeben.
std::string to_nfc(const std::string& utf8);
}  // namespace utf

// ---- JSON (nur Schreiben) ---------------------------------------------------------
namespace json {
std::string quote(const std::string& utf8);                 // "…" mit Escapes
std::string number(long long n);
std::string boolean(bool b);
// Baut ein Objekt aus bereits kodierten Werten: {"k":<raw>,…}
std::string object(const std::vector<std::pair<std::string, std::string>>& rawMembers);
std::string array(const std::vector<std::string>& rawItems);

// ---- JSON lesen (RFC 8259; Tiefe höchstens 128) ----
struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool b = false;
    double n = 0;
    std::string s;    // String: Inhalt (UTF-8); Number: Text wie im JSON
    std::vector<Value> items;
    std::vector<std::pair<std::string, Value>> members;
    bool is(Type t) const { return type == t; }
    const Value* get(const std::string& key) const;  // nullptr, wenn kein Objekt oder Schlüssel fehlt
    // Text eines Strings bzw. einer Zahl; sonst fallback
    std::string text(const std::string& fallback = {}) const;
    long long integer(long long fallback) const;     // Zahl oder Zahl als Text
};
// Wirft Error(InvalidParameter) mit Position bei ungültigem JSON.
Value parse(const std::string& text);
std::string serialize(const Value& v);
}  // namespace json

// ---- SHA-256 ------------------------------------------------------------------------
class Sha256 {
public:
    Sha256();
    void update(const void* data, size_t len);
    std::string hex_digest();  // Kleinbuchstaben; beendet die Berechnung
private:
    void transform(const uint8_t* block);
    uint32_t state_[8];
    uint64_t bitlen_;
    uint8_t buffer_[64];
    size_t buflen_;
    bool finished_;
};
std::string sha256_hex(const std::string& data);

// ---- Base64 (RFC 4648) ------------------------------------------------------------------
std::string base64_encode(const std::string& bytes);
// Akzeptiert auch die URL-Variante (-_), Leerraum und fehlendes Padding; wirft InvalidParameter.
std::string base64_decode(const std::string& text);

// ---- FileMaker-SQL ----------------------------------------------------------------------
namespace sql {
// "Name" – wirft SqlInvalidIdentifier bei leerem Namen, Steuerzeichen oder Anführungszeichen.
std::string quote_identifier(const std::string& name);
std::string build_insert(const std::string& table, const std::vector<std::string>& fields);
std::string build_update(const std::string& table, const std::vector<std::string>& fields,
                         const std::string& keyField);
std::string build_delete(const std::string& table, const std::string& keyField);
std::string build_count(const std::string& table, const std::string& keyField);
// Anzahl der zu verarbeitenden Argumente bei Feld/Wert-Paaren ab Index firstPair. Ein leerer Feldname
// als letztes Argument wird wie bei MBS ignoriert ("…; $wert; \"\" )"); "…; $wert; )" lässt FileMaker
// selbst schon weg (gemessen 09.12.2026). Ein Feldname ohne Wert bleibt ein Fehler (ungerade Anzahl).
size_t pair_argument_count(size_t total, size_t firstPair, bool lastIsEmpty);
// Liest das Ergebnis von SELECT COUNT(*) (Ziffern, ggf. mit Leerraum); wirft SqlError bei anderem Inhalt.
uint64_t parse_count(const std::string& text);
// Zeichen für Spalten-/Zeilentrenner: leer → Standard, sonst erstes UTF-16-Zeichen.
uint16_t separator(const std::string& utf8, uint16_t fallback);
// Textwerte mit Zeichen über U+FFFF (Emojis) durch ? ersetzen: FileMaker bis 20 meldet dafür einen Syntaxfehler, nimmt sie aber
// als Parameter an (gemessen 02.01.2027). values: Stelle des ? in der neuen Anweisung und der Wert ohne SQL-Anführungszeichen.
struct WideLiterals {
    std::string sql;
    std::vector<std::pair<size_t, std::string>> values;
};
WideLiterals bind_wide_literals(const std::string& sql);
}  // namespace sql

// ---- FileMaker-Zahlen ------------------------------------------------------------------
// Text einer FileMaker-Zahl (Gebietsschema der Datei: ",44", "-,5", "1234,5", "0.44") als JSON-Zahl
// ("0.44", "-0.5", "1234.5"); leer, wenn der Text keine Zahl ist.
std::string fm_number_to_json(const std::string& text);

// Zerlegt eine Gleitkommazahl in die Dezimalzahl mantissa / 10^scale, gerundet auf höchstens 15 gültige
// Ziffern und ohne nachgestellte Nullen (320.3 → 3203 und 1, 2.5 → 25 und 1, 1e6 → 1000000 und 0). So kommt
// eine Zahl ohne die binären Nachkommastellen eines double nach FileMaker (seit 0.14.7). false bei NaN,
// unendlich oder wenn mantissa nicht in int64 bzw. scale nicht in 0…18 passt.
bool decimal_parts(double value, long long& mantissa, int& scale);

// ---- Datum/Zeit als Text (Kalender, Kontakte) ------------------------------------------
namespace datetime {
struct Parts {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    bool hasTime = false;
    bool hasOffset = false;  // "Z" oder ±hh:mm angegeben; sonst Ortszeit
    int offsetMinutes = 0;
};
// Liest ISO 8601 ("2026-12-09", "2026-12-09 10:30[:00]", "2026-12-09T10:30:00Z", "…+01:00"),
// deutsche ("09.12.2026 10:30") und US-Schreibweise ("12/9/2026 10:30"). false bei ungültigem Datum.
bool parse(const std::string& text, Parts& out);
// "YYYY-MM-DD" bzw. "YYYY-MM-DD HH:MM:SS" (ohne Zeitzone)
std::string format(const Parts& p);
}  // namespace datetime

// ---- FileMaker-Formeltext ---------------------------------------------------------------
// Text als FileMaker-Stringliteral: "…" mit \" und \\ maskiert.
std::string fm_string_literal(const std::string& utf8);

// Erkennt FileMaker-Pfade (file:, filemac:, filewin:, image:, imagemac:, imagewin:, movie: …).
bool is_filemaker_path(const std::string& path);

// Sieht der Text wie ein Dateipfad aus (FileMaker-Pfad, POSIX "/…", Windows "X:\…", "X:/…" oder
// "\\Server\…") und nicht wie Inhalt? Einzeilig, höchstens 4096 Zeichen.
bool looks_like_path(const std::string& text);

// FileMaker liefert Pfade auch ohne Präfix: Get ( DesktopPath ) ergibt "/Macintosh HD/Users/…/",
// unter Windows "/C:/Users/…/". Gibt das passende Präfix ("filemac:" bzw. "filewin:") zurück,
// wenn path so ein Pfad ist, sonst "".
//   - "/X:/…" (Laufwerksbuchstabe) ist immer ein Windows-FileMaker-Pfad.
//   - "/Name/…" ist ein macOS-FileMaker-Pfad, wenn is_mac_volume("Name") zutrifft. Der Aufrufer
//     prüft dort, dass "/Name" im Wurzelverzeichnis fehlt und ein Volume "Name" existiert;
//     echte POSIX-Pfade wie "/Users/…" oder "/Volumes/…" bleiben so unverändert.
std::string unprefixed_filemaker_path_prefix(const std::string& path,
                                             const std::function<bool(const std::string&)>& is_mac_volume);

}  // namespace gfm
