// gFM Core – XML-Kern (libxml2, XPath 1.0), ohne FileMaker-SDK, damit er ohne FileMaker testbar ist.
//
// Sicherheit: Eingaben kommen oft von außen (E-Rechnungen). Externe Entitäten und DTDs werden nie
// geladen, kein Netzzugriff (XML_PARSE_NONET), keine Entitäts-Ersetzung im Baum; die Grenzen von
// libxml2 gegen Entitäts-Explosion bleiben aktiv (kein XML_PARSE_HUGE). Globale libxml2-Einstellungen
// werden nicht verändert, weil andere Plugins im selben Prozess libxml2 ebenfalls nutzen können.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace gfm::xml {

// Einmal beim Laden des Plugins aufrufen (xmlInitParser). Nie xmlCleanupParser: andere Plugins.
void init();

// Namensraumliste wie bei BE_XPath: "präfix=uri präfix2=uri2". Getrennt wird an Leerraum (auch ¶)
// und zusätzlich an "|" (gFM schreibt die Listen so; "|" kommt in URIs nicht unmaskiert vor).
// "xmlns:" vor dem Präfix und Anführungszeichen um die URI werden toleriert.
// Wirft INVALID_PARAMETER bei einem Eintrag ohne "=" oder mit leerem Präfix/URI.
std::vector<std::pair<std::string, std::string>> parse_namespaces(const std::string& list);

// Erster Treffer wie BE_XPath ( xml ; xpath { ; namespaces ; asText } ):
//   - Element:   sein gesamter Text (auch der von Kindelementen, ohne Kommentare) wie BE_XPath
//   - Attribut:  sein Wert;  Text-/CDATA-/Kommentarknoten: ihr Inhalt
//   - Zahl/Text/Wahrheitswert (count(), string() …): als Text, wie libxml2 ihn formt
//   - keine Treffer: ""
// innerXml = true (gFM-Core-Erweiterung): Inhalt des ersten Treffers als XML, ohne dessen eigenes Tag.
// BE_XPath kennt das nicht; sein asText ändert am Ergebnis nichts (Vergleich 09.12.2026).
// Fehler: XML_PARSE_ERROR (XML nicht wohlgeformt), XML_XPATH_ERROR (Ausdruck, unbekanntes Präfix).
std::string xpath_first(const std::string& xml, const std::string& expression,
                        const std::string& namespaces, bool innerXml);

// Alle Treffer als Liste von Werten (Regeln wie xpath_first je Treffer).
std::vector<std::string> xpath_all(const std::string& xml, const std::string& expression,
                                   const std::string& namespaces);

// Eingerückt neu ausgeben (zwei Leerzeichen, UTF-8, mit XML-Deklaration, Zeilenende "\n").
std::string format(const std::string& xml);

}  // namespace gfm::xml
