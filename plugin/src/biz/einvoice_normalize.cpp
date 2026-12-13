// gFM Core – E-Rechnung: Eingabedaten so nehmen, wie sie in FileMaker-Lösungen stehen (siehe einvoice.h)
//
// Läuft vor dem Rechnen (complete, check, create) und übersetzt, was eindeutig ist:
//   Einheiten aus Klartext ("Stk." → H87, "Std" → HUR, "pauschal" → LS), Ländernamen ("Deutschland" → DE),
//   Währungen ("€" → EUR), Zahlen mit Tausenderpunkt oder Währungszeichen ("1.234,56 €" → 1234.56), Steuersätze
//   als Bruch (0,19 → 19), Datumswerte ("10.12.2026" → 2026-12-10), Steuerkategorien und Zahlungsarten aus Worten
//   ("Reverse Charge" → AE, "Überweisung" → 58), Rechnungsarten ("Gutschrift" → 381), elektronische Adressen als
//   Text ("rechnung@firma.de" → {id, scheme: EM}).
// Dazu Kurzformen für FileMaker-Entwickler: "defaults" (Einheit/Steuersatz/-kategorie für alle Positionen),
//   "smallBusiness" (Kleinunternehmer § 19 UStG), payment.iban/bic/accountName (erstes Konto), Positionsname aus
//   der Beschreibung, bei XRechnung die elektronische Adresse aus der Kontakt-E-Mail bzw. der Leitweg-ID.
// Jede Übersetzung, die nicht nur Schreibweise ist, steht als Befund mit Schwere "info" im Ergebnis von Check.
#include <algorithm>
#include <cctype>
#include <map>

#include "biz/einvoice.h"
#include "biz/einvoice_model.h"
#include "biz/iban.h"

namespace gfm::biz::einv {
namespace detail {

namespace {

using namespace m;

void info(std::vector<Finding>& f, const std::string& rule, const std::string& path, const std::string& msg) {
    f.push_back({rule, "info", path, msg});
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    auto space = [&](size_t i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    };
    while (a < b && space(a)) ++a;
    while (b > a && space(b - 1)) --b;
    return s.substr(a, b - a);
}

std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) s.replace(p, from.size(), to);
    return s;
}

// Schlüssel für Wörterbücher: Kleinbuchstaben (auch Ä/Ö/Ü), ohne Punkte, einfache Leerzeichen
std::string key_of(const std::string& in) {
    std::string s = utf::to_lower_ascii(trim(in));
    s = replace_all(s, "\xC3\x84", "\xC3\xA4");  // Ä → ä
    s = replace_all(s, "\xC3\x96", "\xC3\xB6");  // Ö → ö
    s = replace_all(s, "\xC3\x9C", "\xC3\xBC");  // Ü → ü
    s = replace_all(s, "\xC2\xA0", " ");
    std::string out;
    for (char c : s) {
        if (c == '.') continue;
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

bool all_upper_alnum(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
}

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}

// ---------------------------------------------------------------- Wörterbücher
const std::map<std::string, std::pair<const char*, const char*>>& units() {
    // Klartext → UN/ECE Rec 20 (bzw. Rec 21 mit X), Bezeichnung für die Meldung
    static const std::map<std::string, std::pair<const char*, const char*>> m = [] {
        std::map<std::string, std::pair<const char*, const char*>> t;
        auto add = [&](std::initializer_list<const char*> names, const char* code, const char* label) {
            for (const char* n : names) t[n] = {code, label};
        };
        add({"stück", "stueck", "stk", "st", "stck", "pcs", "pc", "piece", "pieces", "teil", "teile", "ea", "each"},
            "H87", "Stück");
        add({"einheit", "einheiten", "unit", "units", "eh"}, "C62", "Einheit");
        add({"std", "stunde", "stunden", "h", "hr", "hrs", "hour", "hours", "std(n)"}, "HUR", "Stunde");
        add({"min", "minute", "minuten", "minutes"}, "MIN", "Minute");
        add({"tag", "tage", "tg", "d", "day", "days", "arbeitstag", "arbeitstage", "at", "pt", "personentag", "personentage"},
            "DAY", "Tag");
        add({"woche", "wochen", "wo", "week", "weeks"}, "WEE", "Woche");
        add({"monat", "monate", "mon", "mt", "month", "months", "monatlich"}, "MON", "Monat");
        add({"jahr", "jahre", "jhr", "year", "years", "jährlich", "jaehrlich"}, "ANN", "Jahr");
        add({"kg", "kilo", "kilogramm", "kilogram"}, "KGM", "Kilogramm");
        add({"g", "gr", "gramm", "gram"}, "GRM", "Gramm");
        add({"t", "to", "tonne", "tonnen", "ton"}, "TNE", "Tonne");
        add({"m", "meter", "lfm", "lfdm", "lfd m", "laufmeter", "laufende meter", "metre"}, "MTR", "Meter");
        add({"km", "kilometer"}, "KMT", "Kilometer");
        add({"cm", "zentimeter"}, "CMT", "Zentimeter");
        add({"mm", "millimeter"}, "MMT", "Millimeter");
        add({"m²", "m2", "qm", "quadratmeter", "sqm"}, "MTK", "Quadratmeter");
        add({"m³", "m3", "cbm", "kubikmeter", "cubic meter"}, "MTQ", "Kubikmeter");
        add({"l", "ltr", "liter", "litre"}, "LTR", "Liter");
        add({"ml", "milliliter"}, "MLT", "Milliliter");
        add({"kwh", "kilowattstunde", "kilowattstunden"}, "KWH", "Kilowattstunde");
        add({"psch", "pausch", "pauschal", "pauschale", "pschl", "lump sum", "lumpsum", "ls"}, "LS", "Pauschale");
        add({"paar", "pr", "pair", "pairs"}, "PR", "Paar");
        add({"satz", "set", "sets", "sätze", "saetze"}, "SET", "Satz");
        add({"%", "prozent", "percent"}, "P1", "Prozent");
        return t;
    }();
    return m;
}

const std::map<std::string, const char*>& countries() {
    static const std::map<std::string, const char*> m = {
        {"deutschland", "DE"}, {"germany", "DE"}, {"brd", "DE"}, {"bundesrepublik deutschland", "DE"}, {"d", "DE"}, {"deu", "DE"},
        {"österreich", "AT"}, {"oesterreich", "AT"}, {"austria", "AT"}, {"a", "AT"}, {"aut", "AT"},
        {"schweiz", "CH"}, {"switzerland", "CH"}, {"suisse", "CH"}, {"svizzera", "CH"}, {"che", "CH"},
        {"liechtenstein", "LI"}, {"fl", "LI"},
        {"frankreich", "FR"}, {"france", "FR"}, {"italien", "IT"}, {"italy", "IT"}, {"italia", "IT"},
        {"niederlande", "NL"}, {"netherlands", "NL"}, {"holland", "NL"}, {"nederland", "NL"},
        {"belgien", "BE"}, {"belgium", "BE"}, {"belgique", "BE"}, {"luxemburg", "LU"}, {"luxembourg", "LU"},
        {"dänemark", "DK"}, {"daenemark", "DK"}, {"denmark", "DK"}, {"polen", "PL"}, {"poland", "PL"}, {"polska", "PL"},
        {"tschechien", "CZ"}, {"tschechische republik", "CZ"}, {"czechia", "CZ"}, {"czech republic", "CZ"},
        {"slowakei", "SK"}, {"slovakia", "SK"}, {"slowenien", "SI"}, {"slovenia", "SI"}, {"ungarn", "HU"}, {"hungary", "HU"},
        {"spanien", "ES"}, {"spain", "ES"}, {"españa", "ES"}, {"portugal", "PT"}, {"schweden", "SE"}, {"sweden", "SE"},
        {"finnland", "FI"}, {"finland", "FI"}, {"norwegen", "NO"}, {"norway", "NO"}, {"island", "IS"}, {"iceland", "IS"},
        {"irland", "IE"}, {"ireland", "IE"}, {"großbritannien", "GB"}, {"grossbritannien", "GB"}, {"vereinigtes königreich", "GB"},
        {"united kingdom", "GB"}, {"uk", "GB"}, {"england", "GB"}, {"griechenland", "GR"}, {"greece", "GR"},
        {"kroatien", "HR"}, {"croatia", "HR"}, {"rumänien", "RO"}, {"rumaenien", "RO"}, {"romania", "RO"},
        {"bulgarien", "BG"}, {"bulgaria", "BG"}, {"estland", "EE"}, {"estonia", "EE"}, {"lettland", "LV"}, {"latvia", "LV"},
        {"litauen", "LT"}, {"lithuania", "LT"}, {"malta", "MT"}, {"zypern", "CY"}, {"cyprus", "CY"},
        {"türkei", "TR"}, {"tuerkei", "TR"}, {"turkey", "TR"}, {"usa", "US"}, {"vereinigte staaten", "US"},
        {"united states", "US"}, {"kanada", "CA"}, {"canada", "CA"}, {"china", "CN"}, {"japan", "JP"},
    };
    return m;
}

const std::map<std::string, const char*>& currencies() {
    static const std::map<std::string, const char*> m = {
        {"€", "EUR"}, {"euro", "EUR"}, {"eur", "EUR"}, {"chf", "CHF"}, {"sfr", "CHF"}, {"fr", "CHF"}, {"franken", "CHF"},
        {"$", "USD"}, {"us$", "USD"}, {"dollar", "USD"}, {"£", "GBP"}, {"pfund", "GBP"}, {"pound", "GBP"},
    };
    return m;
}

const std::map<std::string, const char*>& tax_categories() {
    static const std::map<std::string, const char*> m = {
        {"standard", "S"}, {"normal", "S"}, {"regelsteuersatz", "S"}, {"voll", "S"}, {"ermäßigt", "S"}, {"ermaessigt", "S"},
        {"reduced", "S"}, {"steuerpflichtig", "S"},
        {"steuerfrei", "E"}, {"befreit", "E"}, {"exempt", "E"}, {"steuerbefreit", "E"},
        {"reverse charge", "AE"}, {"reverse-charge", "AE"}, {"§13b", "AE"}, {"§ 13b", "AE"}, {"13b", "AE"},
        {"steuerschuldnerschaft des leistungsempfängers", "AE"},
        {"innergemeinschaftlich", "K"}, {"innergemeinschaftliche lieferung", "K"}, {"igl", "K"}, {"ig-lieferung", "K"},
        {"intra-community", "K"}, {"intra community", "K"},
        {"ausfuhr", "G"}, {"export", "G"}, {"drittland", "G"}, {"ausfuhrlieferung", "G"},
        {"nicht steuerbar", "O"}, {"nicht-steuerbar", "O"}, {"not subject to vat", "O"}, {"outside scope", "O"},
        {"nullsatz", "Z"}, {"zero rated", "Z"}, {"zero-rated", "Z"},
    };
    return m;
}

const std::map<std::string, std::pair<const char*, const char*>>& payment_means() {
    static const std::map<std::string, std::pair<const char*, const char*>> m = {
        {"überweisung", {"58", "SEPA-Überweisung"}}, {"ueberweisung", {"58", "SEPA-Überweisung"}},
        {"sepa-überweisung", {"58", "SEPA-Überweisung"}}, {"sepa überweisung", {"58", "SEPA-Überweisung"}},
        {"bank transfer", {"58", "SEPA-Überweisung"}}, {"credit transfer", {"58", "SEPA-Überweisung"}},
        {"sepa credit transfer", {"58", "SEPA-Überweisung"}},
        {"lastschrift", {"59", "SEPA-Lastschrift"}}, {"sepa-lastschrift", {"59", "SEPA-Lastschrift"}},
        {"sepa lastschrift", {"59", "SEPA-Lastschrift"}}, {"bankeinzug", {"59", "SEPA-Lastschrift"}},
        {"direct debit", {"59", "SEPA-Lastschrift"}}, {"sepa direct debit", {"59", "SEPA-Lastschrift"}},
        {"bar", {"10", "Barzahlung"}}, {"barzahlung", {"10", "Barzahlung"}}, {"cash", {"10", "Barzahlung"}},
        {"kreditkarte", {"54", "Kreditkarte"}}, {"credit card", {"54", "Kreditkarte"}}, {"karte", {"48", "Kartenzahlung"}},
        {"ec-karte", {"55", "Debitkarte"}}, {"girocard", {"55", "Debitkarte"}}, {"debitkarte", {"55", "Debitkarte"}},
        {"paypal", {"68", "Online-Zahlungsdienst"}}, {"online", {"68", "Online-Zahlungsdienst"}},
        {"scheck", {"20", "Scheck"}}, {"cheque", {"20", "Scheck"}}, {"verrechnung", {"97", "Verrechnung"}},
        {"aufrechnung", {"97", "Verrechnung"}},
    };
    return m;
}

const std::map<std::string, std::pair<const char*, const char*>>& type_codes() {
    static const std::map<std::string, std::pair<const char*, const char*>> m = {
        {"rechnung", {"380", "Rechnung"}}, {"invoice", {"380", "Rechnung"}}, {"handelsrechnung", {"380", "Rechnung"}},
        {"gutschrift", {"381", "Gutschrift (Rechnungskorrektur); Gutschriftsverfahren nach § 14 Abs. 2 UStG ist 389"}},
        {"credit note", {"381", "Gutschrift"}}, {"rechnungskorrektur", {"384", "Korrigierte Rechnung"}},
        {"korrektur", {"384", "Korrigierte Rechnung"}}, {"korrigierte rechnung", {"384", "Korrigierte Rechnung"}},
        {"stornorechnung", {"384", "Korrigierte Rechnung"}}, {"teilrechnung", {"326", "Teilrechnung"}},
        {"abschlagsrechnung", {"326", "Teilrechnung"}}, {"selbstfakturierung", {"389", "Gutschriftsverfahren"}},
        {"gutschriftsverfahren", {"389", "Gutschriftsverfahren"}},
    };
    return m;
}

// ---------------------------------------------------------------- Werte
V* child(V& o, const char* key) {
    V* v = member(o, key);
    return v && v->is(T::Object) ? v : nullptr;
}
V* child_array(V& o, const char* key) {
    V* v = member(o, key);
    return v && v->is(T::Array) ? v : nullptr;
}
std::string text_of(const V* v) {
    if (!v) return {};
    if (v->is(T::String) || v->is(T::Number)) return trim(v->s);
    return {};
}

// Zahl aus Text mit Tausendertrennern, Währungs- oder Prozentzeichen; false, wenn nicht lesbar.
// cosmetic: es wurde mehr getan als Leerzeichen entfernen und Dezimalkomma lesen.
bool parse_number_text(const std::string& in, std::string& out, bool& cosmetic) {
    std::string s = replace_all(replace_all(in, "\xC2\xA0", " "), "\xE2\x80\xAF", " ");  // NBSP, schmales NBSP
    for (const char* sym : {"\xE2\x82\xAC", "EUR", "eur", "CHF", "Fr.", "%", "$", "\xC2\xA3"}) s = replace_all(s, sym, "");
    std::string t, bare;
    for (char c : in)
        if (c != ' ') bare += c == ',' ? '.' : c;
    for (char c : s)
        if (c != ' ' && c != '\t' && c != '\'') t += c;  // 1'234.50 (Schweiz)
    if (t.empty()) return false;
    const size_t dots = std::count(t.begin(), t.end(), '.'), commas = std::count(t.begin(), t.end(), ',');
    if (dots && commas) {
        const char dec = t.rfind('.') > t.rfind(',') ? '.' : ',';
        t.erase(std::remove(t.begin(), t.end(), dec == '.' ? ',' : '.'), t.end());
        std::replace(t.begin(), t.end(), ',', '.');
    } else if (dots > 1) {
        t.erase(std::remove(t.begin(), t.end(), '.'), t.end());
    } else if (commas > 1) {
        t.erase(std::remove(t.begin(), t.end(), ','), t.end());
    } else {
        std::replace(t.begin(), t.end(), ',', '.');
    }
    Decimal d;
    if (!Decimal::parse(t, d)) return false;
    out = t;
    cosmetic = t != bare;
    return true;
}

// Ersetzt eine Zahl als Text durch eine JSON-Zahl; meldet nur, was über die Schreibweise hinausgeht
void number_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return;
    const std::string orig = trim(v->s);
    if (orig.empty()) return;
    std::string t;
    bool cosmetic = false;
    if (!parse_number_text(orig, t, cosmetic)) return;  // check() meldet ungültige Zahlen
    Decimal d;
    Decimal::parse(t, d);
    *v = num(d);
    if (cosmetic) info(f, "GFM-NORM-NUMBER", path, "Zahl „" + orig + "“ als " + d.str() + " gelesen");
}

// Steuersatz als Bruch (0,19) → Prozent (19), wenn das Ergebnis ein üblicher Satz ist
void rate_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    number_at(o, key, path, f);
    V* v = member(o, key);
    if (!v) return;
    Decimal r;
    if (!Decimal::parse(text_of(v), r) || r.sign() <= 0 || r >= Decimal(1)) return;
    const Decimal pct = r * Decimal(100);
    static const char* known[] = {"19", "7", "16", "5", "20", "10", "13", "8.1", "2.6", "3.8", "7.7", "2.5", "3.7",
                                  "21", "22", "23", "24", "25", "27", "6", "9", "12", "15", "17", "18"};
    for (const char* k : known) {
        Decimal kd;
        Decimal::parse(k, kd);
        if ((pct - kd).abs() < Decimal::raw(1, 6)) {
            *v = num(kd);
            info(f, "GFM-NORM-TAX", path, "Steuersatz " + r.trimmed().str() + " als " + kd.str() + " % gelesen");
            return;
        }
    }
}

void date_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return;
    const std::string orig = trim(v->s);
    if (orig.empty()) return;
    datetime::Parts p;
    if (orig.size() == 10 && orig[4] == '-' && datetime::parse(orig, p)) return;  // schon ISO
    if (!datetime::parse(orig, p)) return;  // check() meldet
    p.hasTime = false;
    const std::string iso = datetime::format(p);
    v->s = iso;
    if (orig.find('/') != std::string::npos)
        info(f, "GFM-NORM-DATE", path, "Datum „" + orig + "“ in US-Schreibweise (Monat/Tag/Jahr) als " + iso + " gelesen");
}

void unit_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return;
    const std::string orig = trim(v->s);
    if (orig.empty()) return;
    // Zwei- und dreistellige Großbuchstaben-Codes (H87, C62, XPP) bleiben, wie sie sind
    if (all_upper_alnum(orig) && orig.size() >= 2 && orig.size() <= 3 && orig != "STK" && orig != "STD" && orig != "STG") {
        if (orig == "ST")
            info(f, "GFM-UNIT-ST", path, "ST ist der Code für Blatt (sheet) – für Stück ist der Code H87");
        return;
    }
    const auto it = units().find(key_of(orig));
    if (it != units().end()) {
        v->s = it->second.first;
        info(f, "GFM-NORM-UNIT", path, "Einheit „" + orig + "“ als " + it->second.first + " (" + it->second.second + ") gelesen");
        return;
    }
    const std::string up = upper(orig);
    if (all_upper_alnum(up) && up.size() >= 2 && up.size() <= 3) {
        v->s = up;  // h87 → H87
        return;
    }
    f.push_back({"GFM-UNIT-TEXT", "warning", path,
                 "Einheit „" + orig + "“ ist kein Code nach UN/ECE Rec 20/21 – z. B. H87 Stück, HUR Stunde, DAY Tag, "
                 "KGM Kilogramm, MTR Meter, LS Pauschale"});
}

void country_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return;
    const std::string orig = trim(v->s);
    if (orig.empty()) return;
    const std::string k = key_of(orig);
    const auto it = countries().find(k);
    if (it != countries().end() && !(orig.size() == 2 && all_upper_alnum(orig))) {
        v->s = it->second;
        info(f, "GFM-NORM-COUNTRY", path, "Land „" + orig + "“ als " + it->second + " gelesen");
        return;
    }
    if (orig.size() == 2) v->s = upper(orig);
}

void currency_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return;
    const std::string orig = trim(v->s);
    if (orig.empty()) return;
    const auto it = currencies().find(key_of(orig));
    if (it != currencies().end() && orig != it->second) {
        v->s = it->second;
        if (upper(orig) != it->second) info(f, "GFM-NORM-CURRENCY", path, "Währung „" + orig + "“ als " + it->second + " gelesen");
        return;
    }
    if (orig.size() == 3) v->s = upper(orig);
}

// Rückgabe true, wenn Kleinunternehmer erkannt wurde
bool category_at(V& o, const char* key, const std::string& path, std::vector<Finding>& f) {
    V* v = member(o, key);
    if (!v || !v->is(T::String)) return false;
    const std::string orig = trim(v->s);
    if (orig.empty()) return false;
    const std::string k = key_of(orig);
    if (k == "kleinunternehmer" || k == "§19" || k == "§ 19" || k == "§ 19 ustg" || k == "§19 ustg" || k == "19 ustg") {
        v->s = "E";
        info(f, "GFM-NORM-TAX", path, "„" + orig + "“ als Kategorie E (steuerbefreit, Kleinunternehmer § 19 UStG) gelesen");
        return true;
    }
    const auto it = tax_categories().find(k);
    if (it != tax_categories().end()) {
        v->s = it->second;
        info(f, "GFM-NORM-TAX", path, "Steuerkategorie „" + orig + "“ als " + it->second + " gelesen");
        return false;
    }
    const std::string up = upper(orig);
    if (up.size() <= 2) v->s = up;
    return false;
}

// Elektronische Adresse: Schema aus der Form erkennen
std::string scheme_for(const std::string& id) {
    if (id.find('@') != std::string::npos) return "EM";
    if (!id.empty() && std::isdigit(static_cast<unsigned char>(id[0])) && id.find('-') != std::string::npos && check_leitweg_id(id))
        return "0204";
    if (id.size() == 11 && (id.compare(0, 2, "DE") == 0 || id.compare(0, 2, "de") == 0) &&
        std::all_of(id.begin() + 2, id.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return "9930";
    if (id.size() == 13 && std::all_of(id.begin(), id.end(), [](char c) { return c >= '0' && c <= '9'; })) return "0088";
    return {};
}

void electronic_address(V& party, const std::string& path, std::vector<Finding>& f) {
    V* ea = member(party, "electronicAddress");
    if (!ea) return;
    if (ea->is(T::String)) {
        const std::string id = trim(ea->s);
        if (id.empty()) return;
        V o = obj();
        set_str(o, "id", id);
        const std::string sc = scheme_for(id);
        if (!sc.empty()) {
            set_str(o, "scheme", sc);
            info(f, "GFM-NORM-ADDRESS", path + ".electronicAddress", "Elektronische Adresse „" + id + "“ mit Schema " + sc + " gelesen");
        }
        *ea = o;
        return;
    }
    if (ea->is(T::Object) && !jstr(ea, "id").empty() && jstr(ea, "scheme").empty()) {
        const std::string sc = scheme_for(jstr(ea, "id"));
        if (!sc.empty()) {
            set_str(*ea, "scheme", sc);
            info(f, "GFM-NORM-ADDRESS", path + ".electronicAddress.scheme", "Schema " + sc + " aus der Form der Adresse ergänzt");
        }
    }
}

std::string idx(const std::string& base, size_t i) { return base + "[" + std::to_string(i) + "]"; }

void allowance_list(V& owner, const char* kind, const std::string& base, std::vector<Finding>& f, bool& small) {
    V* list = child_array(owner, kind);
    if (!list) return;
    for (size_t k = 0; k < list->items.size(); ++k) {
        V& a = list->items[k];
        if (!a.is(T::Object)) continue;
        const std::string p = (base.empty() ? std::string(kind) : base + "." + kind) + "[" + std::to_string(k) + "]";
        for (const char* key : {"amount", "baseAmount", "percent"}) number_at(a, key, p + "." + key, f);
        rate_at(a, "taxRate", p + ".taxRate", f);
        small |= category_at(a, "taxCategory", p + ".taxCategory", f);
    }
}

}  // namespace

void normalize_into(V& inv, const std::string& formatIn, std::vector<Finding>& f) {
    if (!inv.is(T::Object)) return;
    const std::string format = formatIn.empty() ? jstr(&inv, "format") : formatIn;
    const bool xr = format == "xrechnung" || format == "xrechnung-cii" || format == "xrechnung-ubl" || format == "zugferd-xrechnung";
    bool small = jflag(&inv, "smallBusiness", false);

    // Kopf
    if (V* t = member(inv, "typeCode"); t && t->is(T::String)) {
        const std::string orig = trim(t->s);
        const auto it = type_codes().find(key_of(orig));
        if (it != type_codes().end()) {
            t->s = it->second.first;
            info(f, "GFM-NORM-TYPE", "typeCode", "Rechnungsart „" + orig + "“ als " + it->second.first + " (" + it->second.second + ") gelesen");
        }
    } else if (t && t->is(T::Number)) {
        *t = str(t->s);
    }
    for (const char* k : {"issueDate", "dueDate", "taxPointDate"}) date_at(inv, k, k, f);
    currency_at(inv, "currency", "currency", f);
    currency_at(inv, "taxCurrency", "taxCurrency", f);
    for (const char* k : {"delivery", "period"})
        if (V* o = child(inv, k))
            for (const char* d : {"date", "start", "end"}) date_at(*o, d, std::string(k) + "." + d, f);
    if (V* del = child(inv, "delivery"))
        if (V* a = child(*del, "address")) country_at(*a, "country", "delivery.address.country", f);
    if (V* pre = child_array(inv, "precedingInvoices"))
        for (size_t i = 0; i < pre->items.size(); ++i)
            if (pre->items[i].is(T::Object)) date_at(pre->items[i], "date", idx("precedingInvoices", i) + ".date", f);

    // Beteiligte
    for (const char* party : {"seller", "buyer", "payee", "taxRepresentative"}) {
        V* p = child(inv, party);
        if (!p) continue;
        if (V* a = child(*p, "address")) country_at(*a, "country", std::string(party) + ".address.country", f);
        // Ländercode groß ("de123…" → "DE123…"); Leerzeichen bleiben, sie sind erlaubt
        if (V* vat = member(*p, "vatId"); vat && vat->is(T::String) && vat->s.size() >= 2) {
            vat->s = trim(vat->s);
            vat->s.replace(0, 2, upper(vat->s.substr(0, 2)));
        }
        electronic_address(*p, party, f);
    }

    // Vorgaben für Positionen
    V defaults = obj();
    if (V* d = child(inv, "defaults")) {
        defaults = *d;
        rate_at(defaults, "taxRate", "defaults.taxRate", f);
        small |= category_at(defaults, "taxCategory", "defaults.taxCategory", f);
        unit_at(defaults, "unit", "defaults.unit", f);
        inv.members.erase(std::remove_if(inv.members.begin(), inv.members.end(),
                                         [](const auto& mbr) { return mbr.first == "defaults"; }),
                          inv.members.end());
    }

    // Positionen
    if (V* lines = child_array(inv, "lines")) {
        for (size_t i = 0; i < lines->items.size(); ++i) {
            V& l = lines->items[i];
            if (!l.is(T::Object)) continue;
            const std::string p = idx("lines", i);
            if (V* id = member(l, "id"); id && id->is(T::Number)) *id = str(id->s);
            for (const char* key : {"unit", "taxRate", "taxCategory"})
                if (jstr(&l, key).empty() && !jstr(&defaults, key).empty()) set(l, key, *defaults.get(key));
            if (small && jstr(&l, "taxCategory").empty() && jstr(&l, "taxRate").empty()) {
                set_str(l, "taxCategory", "E");
                set_dec(l, "taxRate", Decimal());
            }
            for (const char* key : {"quantity", "price", "grossPrice", "priceDiscount", "priceBaseQuantity", "net", "effectivePrice"})
                number_at(l, key, p + "." + key, f);
            if (V* pv = member(l, "priceVariants"); pv && pv->is(T::Array))
                for (size_t k = 0; k < pv->items.size(); ++k) {
                    V& v = pv->items[k];
                    if (!v.is(T::Object)) continue;
                    const std::string vp = p + ".priceVariants[" + std::to_string(k) + "]";
                    for (const char* key : {"amount", "baseQuantity"}) number_at(v, key, vp + "." + key, f);
                    unit_at(v, "baseUnit", vp + ".baseUnit", f);
                }
            rate_at(l, "taxRate", p + ".taxRate", f);
            small |= category_at(l, "taxCategory", p + ".taxCategory", f);
            unit_at(l, "unit", p + ".unit", f);
            unit_at(l, "priceBaseUnit", p + ".priceBaseUnit", f);
            country_at(l, "originCountry", p + ".originCountry", f);
            if (V* per = child(l, "period"))
                for (const char* d : {"start", "end"}) date_at(*per, d, p + ".period." + d, f);
            allowance_list(l, "allowances", p, f, small);
            allowance_list(l, "charges", p, f, small);
            if (jstr(&l, "name").empty() && !jstr(&l, "description").empty()) {
                std::string name = jstr(&l, "description");
                const size_t br = name.find_first_of("\r\n");
                if (br != std::string::npos) name = trim(name.substr(0, br));
                set_str(l, "name", name);
                info(f, "GFM-NORM-NAME", p + ".name", "Artikelname aus der Beschreibung übernommen");
            }
        }
    }
    allowance_list(inv, "allowances", "", f, small);
    allowance_list(inv, "charges", "", f, small);
    if (V* taxes = child_array(inv, "taxes"))
        for (size_t i = 0; i < taxes->items.size(); ++i) {
            V& t = taxes->items[i];
            if (!t.is(T::Object)) continue;
            for (const char* key : {"base", "amount"}) number_at(t, key, idx("taxes", i) + "." + key, f);
            rate_at(t, "rate", idx("taxes", i) + ".rate", f);
            small |= category_at(t, "category", idx("taxes", i) + ".category", f);
        }
    if (V* totals = child(inv, "totals"))
        for (auto& mbr : totals->members) {
            const std::string key = mbr.first;
            number_at(*totals, key.c_str(), "totals." + key, f);
        }
    if (V* third = child_array(inv, "thirdPartyPayments"))
        for (size_t i = 0; i < third->items.size(); ++i)
            if (third->items[i].is(T::Object)) number_at(third->items[i], "amount", idx("thirdPartyPayments", i) + ".amount", f);

    // Zahlung
    if (V* pay = child(inv, "payment")) {
        // Kurzform: payment.iban / bic / accountName → erstes Konto
        if (!jstr(pay, "iban").empty()) {
            V acc = obj();
            set_str(acc, "iban", jstr(pay, "iban"));
            if (!jstr(pay, "bic").empty()) set_str(acc, "bic", jstr(pay, "bic"));
            if (!jstr(pay, "accountName").empty()) set_str(acc, "name", jstr(pay, "accountName"));
            V* accounts = child_array(*pay, "accounts");
            if (!accounts) {
                set(*pay, "accounts", arr());
                accounts = child_array(*pay, "accounts");
                if (!accounts) { pay->members.emplace_back("accounts", arr()); accounts = &pay->members.back().second; }
            }
            accounts->items.insert(accounts->items.begin(), acc);
            pay->members.erase(std::remove_if(pay->members.begin(), pay->members.end(),
                                              [](const auto& mbr) {
                                                  return mbr.first == "iban" || mbr.first == "bic" || mbr.first == "accountName";
                                              }),
                               pay->members.end());
        }
        auto clean_iban = [](V& o, const char* key) {
            if (V* v = member(o, key); v && v->is(T::String)) v->s = upper(replace_all(replace_all(trim(v->s), " ", ""), "\xC2\xA0", ""));
        };
        if (V* accounts = child_array(*pay, "accounts"))
            for (V& a : accounts->items)
                if (a.is(T::Object)) { clean_iban(a, "iban"); clean_iban(a, "bic"); }
        if (V* dd = child(*pay, "directDebit")) clean_iban(*dd, "debitedIban");
        if (V* mc = member(*pay, "meansCode"); mc && (mc->is(T::String) || mc->is(T::Number))) {
            const std::string orig = trim(mc->s);
            const auto it = payment_means().find(key_of(orig));
            if (it != payment_means().end()) {
                *mc = str(it->second.first);
                info(f, "GFM-NORM-PAYMENT", "payment.meansCode", "Zahlungsart „" + orig + "“ als " + it->second.first + " (" + it->second.second + ") gelesen");
            } else if (mc->is(T::Number)) {
                *mc = str(orig);
            }
        }
        if (jstr(pay, "meansCode").empty()) {
            if (!jstr(child(*pay, "directDebit"), "mandateId").empty()) {
                set_str(*pay, "meansCode", "59");
                info(f, "GFM-NORM-PAYMENT", "payment.meansCode", "Zahlungsart 59 (SEPA-Lastschrift) aus der Mandatsreferenz ergänzt");
            } else if (const V* acc = jarr(pay, "accounts"); acc && !acc->items.empty() && !jstr(&acc->items[0], "iban").empty()) {
                set_str(*pay, "meansCode", "58");
                info(f, "GFM-NORM-PAYMENT", "payment.meansCode", "Zahlungsart 58 (SEPA-Überweisung) aus der IBAN ergänzt");
            }
        }
        if (V* dt = child_array(*pay, "discountTerms"))
            for (size_t i = 0; i < dt->items.size(); ++i) {
                V& x = dt->items[i];
                if (!x.is(T::Object)) continue;
                const std::string p = idx("payment.discountTerms", i);
                for (const char* key : {"days", "percent", "baseAmount", "amount"}) number_at(x, key, p + "." + key, f);
                date_at(x, "date", p + ".date", f);
            }
    }

    // XRechnung: elektronische Adressen (BT-34/BT-49) sind Pflicht – aus E-Mail bzw. Leitweg-ID ergänzen
    if (xr) {
        for (const char* party : {"seller", "buyer"}) {
            V* p = child(inv, party);
            if (!p || !jstr(jobj(p, "electronicAddress"), "id").empty()) continue;
            std::string id, scheme, from;
            if (std::string(party) == "buyer") {
                const std::string br = jstr(&inv, "buyerReference");
                if (scheme_for(br) == "0204") { id = br; scheme = "0204"; from = "der Leitweg-ID (Käuferreferenz)"; }
            }
            const std::string mail = jstr(jobj(p, "contact"), "email");
            if (id.empty() && !mail.empty()) { id = mail; scheme = "EM"; from = "der Kontakt-E-Mail"; }
            if (id.empty()) continue;
            V ea = obj();
            set_str(ea, "id", id);
            set_str(ea, "scheme", scheme);
            set(*p, "electronicAddress", ea);
            info(f, "GFM-NORM-ADDRESS", std::string(party) + ".electronicAddress", "Elektronische Adresse aus " + from + " ergänzt");
        }
    }
    if (small && !jflag(&inv, "smallBusiness", false)) set(inv, "smallBusiness", boolean(true));
}

}  // namespace detail
}  // namespace gfm::biz::einv
