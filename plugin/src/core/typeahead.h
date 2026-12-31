#pragma once
// Einzelfunktionen für FileMakers Vorschlagsliste (seit 0.15.1).
//
// Jede Funktion ist zusätzlich als eigene Plugin-Funktion angemeldet: „PDF.CheckPDFA“ als
// GFM_PDF_CheckPDFA ( pdf { ; icc } ). Tippt man im Formelfenster „CheckPDF“ oder „EInv“, bietet
// FileMaker sie an. GFM_PDF_CheckPDFA ( x ) wirkt genau wie GFM ( "PDF.CheckPDFA" ; x ).
//
// Gespeicherte Formeln finden eine Plugin-Funktion über ihre Nummer wieder. Darum hat jede Funktion
// eine feste Nummer aus function_numbers.inc: nie ändern, nie neu vergeben, Einträge entfernter
// Funktionen stehen lassen. Neue Funktionen trägt `python3 -I tools/funktionsnummern.py ergaenzen` ein;
// die Build-Skripte prüfen die Tabelle mit `… pruefen`.
// SDK-frei, damit die Unit-Tests es prüfen können.
#include <cstddef>
#include <string>

namespace gfm::typeahead {

struct Number {
    const char* name;  // "Modul.Funktion"
    short id;          // FileMaker-Funktionsnummer, 1001 bis 32767
};

const Number* numbers();
std::size_t number_count();

// Funktionen, die es nicht auf jedem Betriebssystem gibt (function_platforms.inc, ebenfalls aus
// tools/funktionsnummern.py). So lässt sich „gibt es hier nicht“ von „gibt es gar nicht“ unterscheiden, auch wenn
// ein Modul auf dieser Plattform nichts anmeldet.
struct Elsewhere {
    const char* name;       // "Modul.Funktion"
    const char* platforms;  // "mac" oder "mac,win"
};
const Elsewhere* elsewhere_table();
std::size_t elsewhere_count();
const Elsewhere* elsewhere(const std::string& name);  // Groß-/Kleinschreibung egal; nullptr = nicht in der Tabelle

// Feste Nummer einer Funktion, 0 wenn sie (noch) keine hat.
short number_of(const std::string& name);

// "PDF.CheckPDFA" → "GFM_PDF_CheckPDFA"
std::string alias_name(const std::string& name);

// Musteraufruf für das Formelfenster aus der Signatur der Referenz:
// "PDF.CheckPDFA ( pdf { ; icc } )" → "GFM_PDF_CheckPDFA ( pdf { ; icc } )",
// "Core.Version" → "GFM_Core_Version", "Calendar.Access { ( anfordern ) }" → "GFM_Calendar_Access { ( anfordern ) }".
std::string prototype(const std::string& name, const std::string& signature);

// Suchwörter für die Vorschlagsliste: GFM, Modul, Funktion, deren Wortteile (CheckPDFA → Check, PDFA)
// und der volle Name, mit Leerzeichen getrennt.
std::string words(const std::string& name);

}  // namespace gfm::typeahead
