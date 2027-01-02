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
| FileMaker Pro | ab 19, geprüft mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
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
| Bibliothek | suchen, öffnen, freigeben, sichern, importieren, exportieren, löschen; nach Ablage filtern; mehrere Entwürfe zusammen freigeben |
| Ordner | links in der Bibliothek: eigene Ordner anlegen, umbenennen, umsortieren und einzeln sichern; Workflows mit der Maus hineinziehen |
| Marktplatz | Workflow-Packs aus dem Internet ansehen, installieren und aktualisieren |
| Import prüfen | zeigt vor dem Import jeden Workflow mit seinen Schritten, was er ändert, was er braucht und was er darf; danach alle zusammen freigeben oder nur importieren |
| Editor | Name, Beschreibung, Eingabeparameter, Schritte, Ergebnis; Schritte verschieben und entfernen |
| Schritt | Funktion aus der Liste wählen oder von Hand eintragen, Argumente mit Parametern und früheren Ergebnissen verbinden, Bedingung, Verhalten bei Fehlern |
| Testen | Probelauf oder echter Aufruf, Ergebnis jedes Schritts |
| JSON | Definition ansehen, bearbeiten, prüfen und übernehmen; Werkzeugbeschreibung für MCP, OpenAI und Anthropic |
| Plugins | installierte Plugins mit Version und Zustand; ein fremdes Plugin für Workflows beschreiben |
| So geht es | die wichtigsten Handgriffe auf einer Seite |
| Info | Versionen und Links zu gofilemaker.de, zur Dokumentation des Plugins und des Studios |

## Ordner

Die Leiste links zeigt in der Bibliothek Ihre Ordner. Die Beispiele liegen in einem eigenen Ordner, und jedes Workflow-Pack bekommt beim Import automatisch einen.

- **Einsortieren:** Zeile mit der Maus auf einen Ordner ziehen. Mehrere Workflows kreuzen Sie vorher an und ziehen sie zusammen. Ohne Ziehen geht es über das Ordnersymbol der Zeile oder **In Ordner legen …**.
- **Ordner anlegen:** mit **+** neben „Ordner“. Reihenfolge ändern: den Ordner nach oben oder unten ziehen.
- **Umbenennen, sichern, auflösen:** über die drei Punkte, die neben einem Ordner erscheinen, wenn die Maus darauf steht. Beim Auflösen bleiben die Workflows erhalten.
- **Neue Fassung eines Packs:** Sie landet wieder im Ordner des Packs, auch wenn Sie ihn umbenannt haben. Was Sie selbst woanders einsortiert haben, bleibt dort.

Ordner sind nur eine Ansicht dieser Datei. Name, Inhalt und Freigabe der Workflows ändern sich dadurch nicht. **Ganze Bibliothek sichern** nimmt die Ordner mit, und der Import stellt sie wieder her.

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

## Workflow-Packs

Packs sind fertige Sammlungen von Workflows. Am einfachsten installieren Sie sie im Studio:

1. Links **Marktplatz** öffnen. Das Studio lädt dann die Liste der Packs in Ihrer Sprache.
2. Ein Pack anklicken. Sie sehen die enthaltenen Workflows und was noch fehlt, zum Beispiel ein Plugin.
3. **Installieren** klicken. Das Studio lädt das Pack, prüft die Prüfsumme und zeigt jeden Workflow mit seinen Schritten.
4. **Importieren und freigeben** klicken. Vorher wird nichts gespeichert.

![Marktplatz](screenshots/07-marktplatz.jpg)

Gibt es später eine neue Fassung, steht auf der Karte **Aktualisieren**. Das Studio fragt nur nach, wenn Sie den Marktplatz öffnen, und überträgt dabei keine Angaben zu Ihren Workflows.

Ohne Internet geht es mit einer Datei: Die Packs liegen im Ordner [`packs/`](packs). Im Studio auf **Importieren …** klicken, die Datei Ihrer Sprache wählen, prüfen und freigeben.

| Pack | Inhalt |
|---|---|
| [E-Rechnung ausstellen](packs/einvoice-out/README.md) | zehn Workflows vom Datensatz bis zum Versand: prüfen, als XRechnung oder ZUGFeRD ausstellen, gutschreiben, mailen, ins Portal laden |
| [Eingangsrechnungen](packs/einvoice-in/README.md) | zehn Workflows vom Posteingang bis zum Zahlungsvorschlag: annehmen, ansehen, auf Dubletten, Bankverbindung und Bestellung prüfen, CSV für die Buchhaltung |
| [PDF-Werkzeuge](packs/pdf-tools/README.md) | zehn Workflows für PDFs: zusammenfügen, teilen, archivieren, Text lesen, stempeln, Wasserzeichen, Kennwort, Formulare; ein Teil braucht BaseElements oder MBS mit DynaPDF |
| [Web und Schnittstellen](packs/web-api/README.md) | zehn Workflows für Webdienste und Server: JSON abrufen und senden, anmelden, signieren, SFTP, Links prüfen, Feeds lesen, Nachrichten an Teams und Slack; braucht BaseElements, einer MBS |
| [Termine und Fristen](packs/dates/README.md) | zehn Workflows rund ums Datum: Fristen, Liefertermine, Serien, Urlaub, Arbeitszeit, Jahreskalender, Kalenderdateien; nur die Schulferien brauchen BaseElements |
| [Belege und Dokumente verstehen](packs/ai-documents/README.md) | zehn Workflows mit einem Sprachmodell auf dem eigenen Rechner: Kassenbons, Papierrechnungen, Verträge, Angebote und Bilder lesen und nachrechnen |
| [Zahlungen und Bank](packs/sepa-bank/README.md) | zehn Workflows rund ums Konto: Kontoauszüge lesen und zuordnen, SEPA-Überweisungen und -Lastschriften schreiben, Bankverbindungen prüfen, Liquidität vorausrechnen, GiroCodes; nur das Abholen vom Server braucht BaseElements |
| [E-Mail versenden](packs/mail-send/README.md) | zehn Workflows für ausgehende Mails: Vorlagen, Serienmail, Logo, Termineinladung, Entwurf, Ablage unter „Gesendet“, große Dateien als Link, geschützte PDF; einer braucht BaseElements, einer MBS mit DynaPDF |
| [Import und Export](packs/data-exchange/README.md) | zehn Workflows für den Datenaustausch: CSV, Excel, JSON, XML und MySQL lesen, schreiben, vergleichen und abgleichen; zwei brauchen BaseElements, zwei gFM Core 0.20.3 |

Jedes Pack kommt in einen eigenen Ordner der Bibliothek. Eine neue Fassung spielen Sie genauso ein. Was Sie selbst geändert haben, bleibt stehen, bis Sie „ersetzen“ oder „als Kopie“ wählen. Das gilt ab Studio 1.1.

![Import prüfen](screenshots/06-import.jpg)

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
