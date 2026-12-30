# gFM Workflow Studio – Beispieldatei

`gFM_Workflow_Studio.fmp12` ist eine Oberfläche für das Modul **Workflow** von gFM Core. Damit bauen Sie eigene Funktionen aus FileMaker-Funktionen, Funktionen von gFM Core und Funktionen installierter Fremdplugins wie MBS oder BaseElements. Sie testen sie Schritt für Schritt, geben sie frei und rufen sie danach auf wie jede andere:

```
GFM ( "Custom.Text.FileName" ; Belege::Titel ; "pdf" )
```

Die Datei ist kostenlos, ohne Passwort und in zehn Sprachen bedienbar: Deutsch, Englisch, Niederländisch, Französisch, Spanisch, Italienisch, Portugiesisch, Polnisch, Tschechisch und Türkisch. Sie braucht keine KI, keine Cloud und keine Lizenz. Fremdplugins bringt sie nicht mit; wer sie nutzen will, braucht sie installiert, aktiviert und lizenziert.

> *English summary:* A free FileMaker file for the **Workflow** module of the gFM Core plug-in. Build your own functions from FileMaker functions, gFM Core functions and any installed third-party plug-in, run them step by step in a dry run, release them, and call them like any other function. The user interface comes in ten languages and follows the language of FileMaker; you can switch it at the bottom left. No AI, no cloud, no license, no password; all scripts are open.

![Bibliothek](screenshots/01-bibliothek.jpg)

## Voraussetzungen

| | |
|---|---|
| gFM Core | **0.20.0 oder neuer** |
| FileMaker Pro | ab 19, geprüft mit 26.1.2 |
| Fremdplugins | keine; zwei Beispiele nutzen BaseElements bzw. MBS und melden sonst, was fehlt |
| Konto | `Admin` ohne Passwort. Für den eigenen Einsatz ein Passwort vergeben. |

## Schnellstart

1. gFM Core installieren und FileMaker Pro neu starten.
2. `gFM_Workflow_Studio.fmp12` öffnen. Beim ersten Öffnen legt die Datei acht Beispiele in der Sprache von FileMaker an. Eine andere Sprache wählen Sie unten links.
3. In der **Bibliothek** auf ein Beispiel klicken und im **Editor** ansehen.
4. **Testen**: Werte eintragen und **Probelauf** klicken. Darunter steht jeder Schritt mit Wert, Dauer und Fehler. Schritte, die etwas verändern, laufen nur mit Haken.
5. **Freigeben**: Das Studio zeigt, was der Workflow darf. Danach funktioniert der Aufruf mit `GFM ( "Custom.…" ; … )`.
6. **Neuer Workflow** für die erste eigene Funktion.

| Bereich | Wofür |
|---|---|
| Bibliothek | suchen, öffnen, freigeben, sichern, importieren, exportieren, löschen; nach Ablage filtern |
| Editor | Name, Beschreibung, Eingabeparameter, Schritte, Ergebnis; Schritte verschieben und entfernen |
| Schritt | Funktion aus der Liste wählen oder von Hand eintragen, Argumente mit Parametern und früheren Ergebnissen verbinden, Bedingung, Verhalten bei Fehlern |
| Testen | Probelauf oder echter Aufruf, Ergebnis jedes Schritts |
| JSON | Definition ansehen, bearbeiten, prüfen und übernehmen; Werkzeugbeschreibung für MCP, OpenAI und Anthropic |
| Plugins | installierte Plugins mit Version und Zustand; ein fremdes Plugin für Workflows beschreiben |
| So geht es | die wichtigsten Handgriffe auf einer Seite |
| Info | Versionen und Links zu gofilemaker.de, zur Dokumentation des Plugins und des Studios |

![Editor](screenshots/02-editor.jpg)

![Arbeitsschritt](screenshots/03-schritt.jpg)

![Probelauf](screenshots/04-testen.jpg)

![Info-Dialog](screenshots/05-info.jpg)

## Die Beispiele

Die Definitionen liegen auch einzeln in [`workflows/`](workflows). Sie lassen sich mit `Workflow.Import` oder im Studio importieren.

| Workflow | Zeigt |
|---|---|
| `Custom.Text.FileName` | nur FileMaker-Funktionen, Vorgabewerte, eigener Abbruch |
| `Custom.Date.DueDate` | nur gFM Core: Arbeitstage und Datumsformat |
| `Custom.IBAN.Format` | Verzweigung und eigener Fehler |
| `Custom.List.GrossAmounts` | Wiederholung über eine Liste |
| `Custom.Document.Fingerprint` | Container, Dateiname und Prüfsumme als JSON |
| `Custom.Document.ArchiveName` | verschachtelter Workflow |
| `Custom.System.Versions` | FileMaker, gFM Core und BaseElements in einem Ablauf |
| `Custom.Vendor.MBSVersion` | Aufruf des MBS-Plugins |

## In die eigene Lösung übernehmen

- **Nur die fertigen Funktionen:** im Studio **Exportieren** und in Ihrer Lösung mit `GFM ( "Workflow.Import" ; $json ; "solution" )` einlesen. Importe kommen als Entwurf an und laufen erst, wenn jemand sie geprüft und freigegeben hat. Für die Ablage in der Datei braucht Ihre Lösung nur die Tabelle `gFM_Workflow` mit `WorkflowID`, `Name`, `Record` (Text) und `Revision` (Zahl).
- **Für alle Lösungen dieses Benutzers:** Ablage **Eigene**. Dann ist keine Tabelle nötig.
- **Auch die Oberfläche:** Tabellen, eigene Funktionen (`wfs_…`), Scripts (`wfs.…`) und Layouts sind offen und lassen sich importieren.

## Sicherheit

- Ein Workflow läuft erst nach der Freigabe und nur mit den Wirkungen, die dabei genannt wurden. Änderungen brauchen eine neue Freigabe.
- Der Inhalt eines Parameters wird nie als Formel ausgeführt.
- Der Probelauf führt nichts aus, was schreibt, sendet oder löscht, solange Sie es nicht ausdrücklich ankreuzen. Zurücknehmen lässt sich ein echter Schreibvorgang nicht.
- Obergrenzen für alle Workflows eines Rechners setzt `workflow-policy.json` im Einstellungsordner von gFM Core.

Die vollständige Beschreibung mit JSON-Format, allen Funktionen und den technischen Grenzen steht in der [Dokumentation zu gFM Core](https://gofilemaker.de/plugins/gfm-core/dokumentation/), Schritt für Schritt im Kapitel [„gFM Workflow Studio“](https://gofilemaker.de/plugins/gfm-core/dokumentation/praxis/workflow-studio/). Beide Seiten öffnen Sie auch im Studio unter **Info**.
