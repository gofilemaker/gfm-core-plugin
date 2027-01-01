# Workflow-Pack „PDF-Werkzeuge“

Zehn fertige Funktionen für PDFs: zusammenfügen, teilen, archivieren, Text lesen, prüfen, stempeln, mit Wasserzeichen oder Kennwort versehen und Formulare ausfüllen. Das Pack zeigt auch, wie gFM Core, BaseElements und MBS in einem Ablauf zusammenarbeiten. Es ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made PDF functions for FileMaker: merge, split, build an invoice bundle, archive as PDF/A, extract text, inspect, watermark, stamp, fill in forms and protect with a password. Three need only the gFM Core plug-in, three add the free BaseElements plug-in, four need the MBS plug-in with a DynaPDF licence. Open the English library `gFM-Workflow-Pack-pdf-tools-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19, `ExtractText` ab 22; geprüft mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| BaseElements | für `Merge`, `Split` und `InvoicePack`, ab 5.0.0, kostenlos |
| MBS | für `Watermark`, `Stamp`, `FillForm` und `Protect`, ab 10.5, mit Lizenz und DynaPDF Lite; das Festschreiben von Formularen braucht DynaPDF Pro |

Sie brauchen nur die Plugins der Workflows, die Sie verwenden. Fehlt eines, sagt das der Workflow beim Aufruf. Die übrigen laufen trotzdem.

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-pdf-tools-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **PDF-Werkzeuge**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## DynaPDF starten

Die vier MBS-Workflows erwarten, dass Ihre Lösung DynaPDF beim Öffnen einmal startet, am besten im Startscript:

```
MBS ( "DynaPDF.Initialize" ; "/Pfad/zu/dynapdf.dylib" ; "Ihr Lizenzschlüssel" )
```

Die Bibliothek liegt dem Download des MBS-Plugins bei. Ohne Lizenzschlüssel arbeitet DynaPDF im Demomodus und druckt seinen Namen auf jede Seite. Der Schlüssel gehört in Ihre Lösung, nicht in einen Workflow.

## Die Workflows

| Aufruf `GFM ( "Custom.PDF.…" ; … )` | Plugin | Ergebnis |
|---|---|---|
| `Merge` ; Pfade ; *Dateiname* ; *erste PDF* | BaseElements | eine PDF aus allen, Seitenzahl nachgezählt |
| `Split` ; PDF ; Ordner ; *Bereiche* ; *alle n Seiten* ; *Name* | BaseElements | einzelne Dateien nach Bereichen wie `1-3,5,7-` oder gleichmäßig |
| `InvoicePack` ; Rechnung ; *weitere Pfade* ; *Dateiname* ; *Sprache* | BaseElements | Rechnung, Lieferschein und AGB als eine PDF/A; eine ZUGFeRD-Rechnung bleibt ZUGFeRD-Rechnung |
| `Archive` ; PDF ; Ordner ; *Dateiname* ; *Sprache* | – | legt die PDF als PDF/A ab und liefert die Prüfsumme |
| `ExtractText` ; PDF | – | Text als JSON; meldet, wenn Texterkennung nötig ist |
| `Inspect` ; PDF | – | Seiten, Größe, Version, PDF/A, Anhänge, E-Rechnung, Kennwortschutz |
| `Watermark` ; PDF ; *Text* ; *Dateiname* ; *Deckkraft* ; *Farbe* | MBS | Text schräg über jeder Seite |
| `Stamp` ; PDF ; *Belegnummer* ; *Kürzel* ; *Dateiname* ; *Datum* ; *Überschrift* ; *x* ; *y* ; *Seite* | MBS | Eingangsstempel, Lage in Millimetern von oben links |
| `FillForm` ; PDF ; Werte ; *festschreiben* ; *Dateiname* | MBS | ausgefülltes Formular; unbekannte Felder werden genannt |
| `Protect` ; PDF ; Sperrkennwort ; *Kennwort zum Öffnen* ; *Dateiname* ; *Drucken* ; *Kopieren* ; *Ändern* | MBS | mit AES-256 verschlüsselte PDF |

*Kursiv* = darf fehlen. **PDF** ist ein Container oder ein Pfad. **Pfade** sind native Pfade, einer je Zeile, z. B. `/Users/anna/Belege/agb.pdf`. Aus einem FileMaker-Pfad macht `ConvertFromFileMakerPath ( … ; PosixPath )` einen nativen.

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene PDFs. Im Studio unter **Testen** die Datei wählen und **Probelauf** klicken. Der Probelauf schreibt keine Dateien.

| Datei | Passt zu |
|---|---|
| `rechnung.pdf` | allen Workflows; eine ZUGFeRD-Rechnung |
| `lieferschein.pdf`, `agb.pdf` | `Merge`, `InvoicePack`, `Split` |
| `formular.pdf` | `FillForm` |
| `scan.pdf` | `ExtractText`; eine Seite ohne Text |

## Gut zu wissen

- **E-Rechnungen:** Die empfangene Datei immer unverändert aufbewahren und Stempel oder Wasserzeichen nur auf eine Kopie setzen.
- **PDF/A:** Nach `Stamp`, `Watermark` und `FillForm` steht die Kennzeichnung als PDF/A noch in der Datei, geprüft ist sie dann nicht mehr. Für das Archiv zuerst stempeln, danach mit einem PDF/A-Prüfer kontrollieren.
- **Geschützte PDFs** verändert oder liest kein Workflow. `Inspect` meldet nur, dass sie geschützt sind.
- **Kennwörter** sind immer Parameter. Sie stehen weder im Workflow noch im Ablaufprotokoll. Die Sperren für Drucken, Kopieren und Ändern beachten nicht alle PDF-Programme; wirklich verschlossen ist die Datei nur mit einem Kennwort zum Öffnen.
- **Texterkennung** enthält das Pack nicht. `ExtractText` sagt nur, dass sie nötig ist.
- **BaseElements** nennt seine Funktionen im deutschen FileMaker anders als im englischen. Die Workflows probieren beide Namen; deutsches und englisches FileMaker sind geprüft.

Geprüft mit gFM Core 0.20.1 und BaseElements 5.0.0 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch. Unter Windows 10 geprüft mit gFM Core 0.20.2 in FileMaker Pro 21.1.3, Deutsch und Englisch. `Watermark`, `Stamp`, `FillForm` und `Protect` liefen unter macOS nur in FileMaker 26 mit MBS 14.4, unter Windows mit MBS 14.3, jeweils mit DynaPDF im Demomodus und noch nicht mit Lizenz. Unter Linux ist das Pack noch nicht getestet.
