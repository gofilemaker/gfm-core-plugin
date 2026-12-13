// gFM Core – Formatieren, Vorlagen, CSV und Feiertage (ohne FileMaker-SDK)
//
// Alles unabhängig vom Gebietsschema der FileMaker-Datei: Zahlen kommen als Decimal, Daten als
// datetime::Parts. Die Sprache ("de", "de-CH", "de-AT", "en", "en-GB", "fr", "it", "iso") bestimmt nur
// Trennzeichen sowie Monats- und Wochentagsnamen.
#pragma once

#include <string>
#include <vector>

#include "biz/decimal.h"
#include "util/util.h"

namespace gfm::biz {

// ---- Zahlen ----
// Muster wie "#,##0.00", "0.00", "#,##0.00 €", "0.###", "0%": Komma = Tausendergruppen, Punkt = Dezimaltrenner,
// 0 = Pflichtstelle, # = wahlweise Stelle; alles andere wird übernommen. "%" multipliziert mit 100.
// Ausgabe mit den Trennzeichen der Sprache ("iso": Punkt, keine Gruppen). Wirft INVALID_PARAMETER.
std::string format_number(const Decimal& value, const std::string& pattern, const std::string& language);

// ---- Datum/Zeit ----
// Muster: yyyy yy MMMM MMM MM M dd d EEEE EEE HH H mm ss Q ww (ISO-Woche), Text in '…' wird übernommen.
// Kurzformen: "iso" (yyyy-MM-dd bzw. yyyy-MM-ddTHH:mm:ss), "de" (dd.MM.yyyy), "datev" (ddMM).
std::string format_date(const datetime::Parts& value, const std::string& pattern, const std::string& language);
// Enthält das Muster Datums-/Zeitzeichen (außerhalb von '…')?
bool is_date_pattern(const std::string& pattern);

// ---- Vorlagen ----
struct TemplateOptions {
    std::string escape;    // "", "html", "xml"
    bool strict = false;   // fehlender Wert = Fehler
    std::string language = "de";
};
// {{pfad}} {{pfad | muster}} {{#if pfad}}…{{else}}…{{/if}} {{#unless pfad}}…{{/unless}}
// {{#each pfad}}…{{@index}} {{@number}} {{@first}} {{@last}} {{.}}…{{/each}} {{! Kommentar }}
// Pfade wie "kunde.name", "positionen[0].preis"; die Suche geht von innen nach außen (each → oben).
// Block-Tags allein auf einer Zeile entfernen die ganze Zeile (Zeilenende \r, \n oder \r\n).
std::string render_template(const std::string& tmpl, const json::Value& data, const TemplateOptions& options);

// ---- CSV ----
struct CsvOptions {
    std::string delimiter = ";";
    std::string quote = "\"";
    std::string lineEnd = "\r\n";
    bool quoteAll = false;
    std::string decimalSeparator = ".";  // für JSON-Zahlen
    std::vector<std::string> columns;   // bei Objekten: Reihenfolge der Spalten (leer = Schlüssel der ersten Zeile)
    bool header = false;                 // Kopfzeile (Spaltennamen bzw. headerNames)
    std::vector<std::string> headerNames;
    bool finalLineEnd = true;
};
// zeilen: Array aus Arrays oder aus Objekten. Ergebnis UTF-8.
std::string write_csv(const json::Value& rows, const CsvOptions& options);
// UTF-8 → Windows-1252 bzw. ISO-8859-1; nicht darstellbare Zeichen werden "?" und gezählt.
std::string utf8_to_single_byte(const std::string& utf8, bool windows1252, size_t* unmappable);

// ---- Feiertage ----
struct Holiday {
    int year, month, day;
    std::string name;
};
// region: "DE" (bundesweit), "DE-BY" … (Bundesland nach ISO 3166-2), "AT", "CH". Wirft INVALID_PARAMETER.
std::vector<Holiday> holidays(int year, const std::string& region);
// Wochentag 1 = Montag … 7 = Sonntag
int weekday(int year, int month, int day);
// Tage seit 1970-01-01 bzw. zurück
long long days_from_civil(int y, int m, int d);
void civil_from_days(long long z, int& y, int& m, int& d);
// workdays: Zeichenkette aus Wochentagsziffern, Vorgabe "12345" (Mo–Fr)
bool is_workday(int year, int month, int day, const std::string& region, const std::string& workdays = "12345");

}  // namespace gfm::biz
