# Workflow-Pack „Termine und Fristen“

Zehn fertige Funktionen rund um Datum und Zeit: Fristen auf Arbeitstage legen, Liefertermine zusagen, Serien bilden, Urlaub und Arbeitszeit rechnen, Konflikte finden und Termine an Kalender geben. Die Feiertage für Deutschland, Österreich und die Schweiz sind eingebaut. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made date functions for FileMaker: move deadlines to working days, promise delivery dates, build recurring dates, count vacation days, draw a year calendar, find overlapping bookings, add up working time with breaks, write ICS files, look up school holidays and save events to the macOS Calendar. Public holidays for Germany, Austria and Switzerland are built in. Eight need only the gFM Core plug-in; school holidays also need the free BaseElements plug-in. Open the English library `gFM-Workflow-Pack-dates-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| BaseElements | nur für `SchoolHolidays`, ab 5.0.0, kostenlos |
| macOS | nur für `MacCalendar` |

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-dates-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Termine und Fristen**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.Date.…" ; … )` | Ergebnis |
|---|---|
| `Deadline` ; Beginn ; Dauer ; *Einheit* ; *verschieben* ; *Region* ; *Arbeitstage* | Ende der Frist auf einem Arbeitstag, mit Begründung, falls verschoben |
| `DeliveryDate` ; Bestellzeit ; *Annahmeschluss* ; *Bearbeitung* ; *Versand* ; *Region Lager* ; *Region Empfänger* ; … | Liefertag, Versandtag und Beginn der Bearbeitung |
| `Series` ; Beginn ; *Einheit* ; *jede wievielte* ; *welche Tage* ; *bis* ; *höchstens* ; *an freien Tagen* ; *Region* ; … | Liste der Termine |
| `VacationDays` ; von ; bis ; *Arbeitstage* ; *Region* ; *halbe Tage* ; … | Urlaubstage, nach Jahren getrennt, und die Feiertage darin |
| `YearCalendar` ; Jahr ; *Region* ; *Format* ; *Überschrift* ; *Arbeitstage* | alle Tage als JSON oder als HTML-Seite zum Drucken |
| `Overlaps` ; Termine ; *Mindestabstand in Minuten* | jedes Paar, das sich je Person oder Raum überschneidet |
| `WorkTime` ; Zeiteinträge ; *Pausenregel* ; *Warnung ab Stunden* ; *Ruhezeit* | Stunden je Tag, Woche und insgesamt, mit Hinweisen |
| `ICSFile` ; Titel ; Beginn ; *Ende* ; *Ort* ; *Beschreibung* ; *Link* ; *ganztägig* ; *Erinnerung* ; *Zeitzone* ; *Wiederholung* ; … | Kalenderdatei als Container |
| `SchoolHolidays` ; Region ; *von* ; *bis* ; *Tag prüfen* ; *Sprache* ; *Dienst* | Schulferien und ob der Tag hineinfällt |
| `MacCalendar` ; Titel ; Beginn ; *Ende* ; *Kalender* ; *Kennung* ; *Ort* ; *Notizen* ; … | Kennung des Termins; mit ihr ändert der nächste Aufruf denselben Termin |

*Kursiv* = darf fehlen. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Datumswerte stehen im Ergebnis zweimal: lesbar als `2027-02-01` und als Zahl in `serial`. Die Zahl wird mit `GetAsDate` unabhängig von den Ländereinstellungen zum Datum:

```
Variable setzen [ $frist ; GFM ( "Custom.Date.Deadline" ; Rechnungen::Datum ; 1 ; "months" ; "next" ; "DE-NI" ) ]
Feldwert setzen [ Rechnungen::Fällig ; GetAsDate ( JSONGetElement ( $frist ; "serial" ) ) ]
```

## Ausprobieren

Fast alle Workflows brauchen nur ein paar Angaben. Für die beiden mit Listen liegen erfundene Daten im Ordner [`beispieldaten`](beispieldaten); den Inhalt im Studio unter **Testen** in das erste Feld einsetzen.

| Datei | Passt zu |
|---|---|
| `termine.json` | `Overlaps`; fünf Termine mit zwei Überschneidungen |
| `zeiten.json` | `WorkTime`; Zeiteinträge mit fehlender Pause, einem zu langen Tag und einer Nachtschicht |

## Gut zu wissen

- **Regionen der Feiertage:** `DE`, `AT` und `CH`, in Deutschland auch je Bundesland, z. B. `DE-BY`. Mit `DE` zählen nur die bundesweiten Feiertage, mit `CH` die, die in fast allen Kantonen gelten. Örtliche Feiertage sind nicht enthalten, zum Beispiel Mariä Himmelfahrt in Teilen Bayerns. `SchoolHolidays` verwendet eigene Kennungen nach ISO 3166-2 wie `DE-NI`, `AT-9` oder `CH-ZH`.
- **Arbeitstage** schreiben Sie als Ziffern, 1 für Montag bis 7 für Sonntag: `12345` ist Montag bis Freitag, `1234` eine Viertagewoche.
- **Monatsende:** Ein Monat ab dem 31. Januar endet am 28. oder 29. Februar.
- **Arbeitszeit:** Die voreingestellte Pausenregel sind 30 Minuten über 6 und 45 Minuten über 9 Stunden. Eine eigene Regel geben Sie als JSON an. Abgezogen wird nur, was an Pause fehlt, und nie so viel, dass die Zeit unter die Grenze fällt.
- **Kalenderdatei:** Wer eine ICS-Datei mit derselben Kennung und höherer Fassung öffnet, ändert den Termin. Manche Kalender legen ihn beim Öffnen von Hand trotzdem neu an.
- **Schulferien** kommen vom freien Dienst [OpenHolidays](https://www.openholidaysapi.org). Der Workflow sendet ihm Region, Zeitraum und Sprache, sonst nichts. Fällt der Dienst aus, sagt das die Meldung.
- **Mac-Kalender:** Beim ersten Aufruf fragt macOS, ob FileMaker auf Ihre Kalender zugreifen darf. Diese Frage beantworten Sie selbst; ohne Zugriff endet der Workflow mit einer Meldung.
- **Unter Windows** hat gFM Core keine Kalenderfunktionen. `MacCalendar` lässt sich dort importieren, aber nicht freigeben; „Import prüfen“ zeigt ihn als fehlerhaft und gibt die übrigen neun frei. Termine geben Sie dort mit `ICSFile` weiter.
- Fristen nach Gesetz oder Vertrag können eigene Regeln haben. Das Pack rechnet nach Ihren Angaben und ersetzt keine Beratung.

Geprüft mit gFM Core 0.20.1 und BaseElements 5.0.0 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch. Unter Windows 10 mit gFM Core 0.20.2 in FileMaker Pro 21 auf Deutsch und Englisch. Unter Linux ist das Pack noch nicht getestet.
