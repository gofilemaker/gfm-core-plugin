// gFM Core – AppKit-Objekte, die das Entladen des Plugins überleben können (macOS, nur Objective-C++)
//
// FileMaker entlädt das Image des Plugins beim Austausch im laufenden Betrieb (Install Plug-In File) und beim
// Beenden. Fenster des Plugins können das überleben: Andere Plugins und Systemdienste behalten sie. MBS merkt sich
// zum Beispiel das zuletzt geschlossene Fenster (NSWindowWillCloseNotification, Zeiger _windowWillClose) bis zum
// nächsten Schließen irgendeines Fensters. Gibt der Halter das Fenster später frei, baut AppKit dessen Ansichten ab
// und fasst dabei alles an, was sie aufbewahren. Zeigt davon etwas in das entladene Image, stürzt FileMaker ab.
// (Absturz 16.12. beim Beenden und 19.12. beim nächsten Austausch: SIGSEGV in -[NSWindow dealloc] →
// NSButtonCell bezelConfigurationInView; die Fehleradresse war die Konstante @"\033" – keyEquivalent des
// Abbrechen-Knopfs im Fortschrittsfenster – der zuvor ausgetauschten Version.)
//
// Regeln für jedes Fenster des Plugins:
//   1. Zeichenketten, die AppKit behält (Titel, keyEquivalent, Kennungen, representedObject, UTIs), entstehen
//      zur Laufzeit: heap_string() oder aus std::string. Ein @"…" liegt im Image, und seine Kopie ist derselbe
//      Zeiger. tools/pruefe-cfstrings.py lässt den Bau scheitern, wenn neue Konstanten dazukommen.
//   2. Keine eigenen Klassen in der Ansichtshierarchie; Ziele (target) und Delegates werden vor dem Entladen gelöst.
//   3. track_window() meldet das Fenster an, retire_window() baut es ab: Unteransichten entfernen, Ziele und
//      Delegate lösen, ausblenden – ohne close, denn das gäbe das Fenster an die Beobachter anderer Plugins.
//      ui_shutdown() baut alle noch lebenden Fenster ab, bevor FileMaker das Image entlädt.
//   4. Versionen bis 0.17.1 hielten sich nicht daran. ui_startup() hält deren verwaiste Fenster nach dem Austausch
//      für immer fest (adopt_orphaned_windows), damit sie nie freigegeben und abgebaut werden – sonst stürzte der
//      Austausch vom veröffentlichten 0.15.1 auf eine neue Version beim nächsten Schließen eines Fensters ab.
#pragma once

#import <AppKit/AppKit.h>

namespace gfm::mac {

// Neue Zeichenkette auf dem Heap (oder als Tagged Pointer) – nie ein Zeiger in das Image.
NSString* heap_string(const char* s);

// Meldet ein Fenster des Plugins an (schwache Referenz), damit ui_shutdown() es abbauen kann.
void track_window(NSWindow* w);

// Baut ein Fenster ab (siehe Regel 3) und meldet es ab. Danach darf es beliebig lange weiterleben.
void retire_window(NSWindow* w);

// Baut alle noch angemeldeten Fenster ab; liefert ihre Anzahl. Für ui_shutdown().
int retire_all_windows();

// Hält verwaiste Fenster einer zuvor entladenen gFM-Core-Version für immer fest (erkannt am Aufbau); liefert ihre
// Anzahl. Für ui_startup(): Versionen vor dieser Korrektur (bis 0.17.1) schlossen das Fortschrittsfenster beim
// Shutdown mit close, und MBS gibt es erst beim nächsten Schließen irgendeines Fensters frei – nach dem Entladen.
int adopt_orphaned_windows();

}  // namespace gfm::mac
