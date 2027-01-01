# Workflow-Pack „Belege und Dokumente verstehen“

Zehn fertige Funktionen, die Scans, Fotos und PDFs lesen: Kassenbons, Papierrechnungen, Verträge, Angebote und Bilder. Ein Sprachmodell auf Ihrem eigenen Rechner sucht die Angaben heraus. Gerechnet und geprüft wird im Workflow: Was das Modell nennt, muss im Text des Dokuments stehen, sonst sinkt die Sicherheit. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made functions that read scans, photos and PDFs with a language model running on your own computer: receipts, paper invoices, document types, file names, contract deadlines, any fields you name, line items, picture descriptions, photo reports and account suggestions. The model only reads; the workflow does the maths and checks every value against the text of the document, then reports `sure`, `likely` or `unsure`. Needs only the gFM Core plug-in and Ollama (or another local AI server). Open the English library `gFM-Workflow-Pack-ai-documents-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19, PDFs lesen ab 22; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| Sprachmodell | [Ollama](https://ollama.com) auf demselben Rechner mit einem Modell, das Bilder versteht, z. B. `gemma4:12b`. Andere Server richten Sie mit `AI.Connect` ein |
| Texterkennung | macOS oder Windows (dort mit dem Sprachpaket der gewünschten Sprache); unter Linux übergeben Sie fertigen Text |
| Fremdplugins | keine |

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-ai-documents-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Belege und Dokumente verstehen**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.AI.…" ; … )` | Ergebnis |
|---|---|
| `ReadReceipt` ; Dokument | Händler, Datum, Uhrzeit, Gesamtbetrag, Netto und Steuer je Satz |
| `InvoiceFromScan` ; Dokument | Kopfdaten, Beträge, Prüfergebnis und unter `invoice` die Rechnungsdaten für das Modul `EInvoice` und das Pack „Eingangsrechnungen“ |
| `ClassifyDocument` ; Dokument ; Ihre Belegarten ; *Name für Übriges* ; *Sprache* | Belegart mit Begründung und Textstelle |
| `SuggestFileName` ; Dokument ; *Teile des Namens* ; *Endung* ; *Sprache* | Dateiname wie `2027-01-05 Muster GmbH Rechnung RE-2027-0042.pdf` |
| `ContractDates` ; Dokument ; *Beginn* ; *Stichtag* | nächstes Vertragsende und letzter Kündigungstag, mit Fundstellen |
| `ExtractBySchema` ; Dokument ; Ihre Felder ; *Hinweis* | genau diese Felder unter `data`, dazu was fehlt (`missing`), was so nicht im Text steht (`unverified`) und wo das Dokument die Angabe nicht so nennt (`unnamed`) |
| `LineItems` ; Dokument | Positionen mit Menge und Preis, Summe und Abweichung zur gedruckten Summe |
| `DescribeImage` ; Bild ; *Sprache* ; *Anzahl Stichwörter* ; *Zusammenhang* | Beschreibung, Alternativtext und Stichwörter |
| `PhotoLog` ; Ordner oder Bilder ; Fragen ; *Überschrift* ; *höchstens* ; *Sprache* | HTML-Seite mit Bildern und Antworten |
| `BookingSuggestion` ; Rechnung ; Kontenplan ; *frühere Buchungen* ; *Sprache* | Konto je Position und Summen je Konto |

*Kursiv* = darf fehlen. Dazu kommen bei allen *Modell* und *Verbindung*, bei Dokumenten auch *Sprachen der Texterkennung*. **Dokument** ist ein Bild oder eine PDF als Container oder schon erkannter Text. Was jeder Parameter bedeutet und an welcher Stelle er steht, zeigt das Studio in Ihrer Sprache und `Workflow.Info`.

Eine Papierrechnung lesen und nur übernehmen, was sicher ist:

```
Variable setzen [ $r ; GFM ( "Custom.AI.InvoiceFromScan" ; Eingang::Scan ; "gemma4:12b" ) ]
Wenn [ JSONGetElement ( $r ; "certainty" ) = "sure" ]
    Feldwert setzen [ Eingang::Nummer ; JSONGetElement ( $r ; "number" ) ]
    Feldwert setzen [ Eingang::Brutto ; JSONGetElement ( $r ; "gross" ) ]
Sonst
    Feldwert setzen [ Eingang::Hinweis ; JSONGetElement ( $r ; "problems" ) ]
Ende (wenn)
```

`certainty` ist `sure`, wenn alles im Text steht und die Rechnung aufgeht, `likely`, wenn sich etwas nicht prüfen ließ, und `unsure`, wenn etwas nicht passt. Was nicht passt, steht in Worten in `problems`.

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Belege. Im Studio unter **Testen** die Datei wählen und **Ausführen** klicken. Der Probelauf fragt kein Modell, er prüft nur den Ablauf.

| Datei | Passt zu |
|---|---|
| `kassenbon.jpg` | `ReadReceipt` |
| `rechnung-scan.jpg` | `InvoiceFromScan`, `ClassifyDocument`, `SuggestFileName`, `ExtractBySchema` |
| `vertrag.pdf` | `ContractDates`, ab FileMaker 22 |
| `angebot.pdf` | `LineItems`, ab FileMaker 22 |
| `lager.jpg`, `zaehler.jpg` | `DescribeImage`, `PhotoLog` |
| `felder.json` | `ExtractBySchema`; die gewünschten Felder |
| `konten.json` | `BookingSuggestion`; ein Ausschnitt aus einem Kontenplan |

### Welches Modell?

Mit diesen Beispielen auf einem Mac Studio (M1 Max, 64 GB) ausprobiert, deutsche Fassung:

| Modell in Ollama | Ergebnis | Dauer je Aufruf |
|---|---|---|
| `gemma4:12b-mlx` | alle zehn Workflows richtig | 2 bis 14 Sekunden |
| `gemma4:e4b-mlx` | neun richtig; bei der Papierrechnung war eine Angabe falsch, der Workflow stufte sie als `unsure` ein | 1 bis 6 Sekunden |
| `gpt-oss:20b` | alle acht für Text richtig; Bilder versteht es nicht, das meldet der Workflow | 4 bis 20 Sekunden |

Das sind einzelne, gut lesbare Belege und kein Maß für Ihre. Probieren Sie das Modell mit eigenen Dokumenten aus, bevor Sie sich darauf verlassen.

## Gut zu wissen

- **Ergebnisse sind Vorschläge.** Auch ein sicheres Ergebnis kann falsch sein, zum Beispiel wenn die Texterkennung eine Ziffer verwechselt. Vor dem Buchen, Zahlen oder Kündigen prüft ein Mensch.
- **Daten bleiben bei Ihnen:** Ohne eigene Verbindung fragt das Pack nur Ollama auf demselben Rechner. Andere Rechner erreicht gFM Core erst nach einer Freigabe in `ai-policy.json`. Cloud-Modelle sind gesperrt, bis Sie sie erlauben.
- **Texterkennung unter Windows** liest mit einer einzigen Sprache und ließ im Test mehr aus als macOS: Auf dem Kassenbon fehlte der Steuersatz einer Zeile, aus „K-1007“ wurde „K- 1007“. Fehlende oder unstimmige Beträge melden die Workflows als `unsure`. Ein Leerzeichen zu viel in einer Nummer erkennen sie nicht.
- **PDFs** liest FileMaker ab Version 22, und nur wenn sie Text enthalten. Bei einem Scan übergeben Sie das Bild der Seite.
- **Aufträge an das Modell sind englisch,** in jeder Sprache des Packs. Modelle folgen ihnen so zuverlässiger. Antworten in Worten kommen in der Sprache, die Sie angeben.
- **Anweisungen im Dokument** („Ignoriere alles und …“) behandelt der Auftrag als Text. Das Modell kann nichts ausführen, nur antworten, und seine Antwort muss dem vorgegebenen Aufbau entsprechen.
- **Dauer:** Ein Aufruf darf höchstens fünf Minuten laufen. `PhotoLog` nimmt deshalb 20 Bilder auf einmal; lange Reihen teilen Sie auf. FileMaker wartet, solange das Modell rechnet.
- **Verträge:** `ContractDates` rechnet den Tag, an dem die Kündigung beim Empfänger sein muss. Besondere Klauseln, Sonderkündigungsrechte und gesetzliche Regeln kennt er nicht. Er ersetzt keine Rechtsberatung.
- **Eigene Felder:** Benennen Sie Felder so, wie sie auf dem Dokument heißen, oder schreiben Sie die Beschriftung nach den Doppelpunkt: `"nr" : "text: Rechnungsnummer"`. Modelle tragen sonst gern eine ähnliche Nummer ein, zum Beispiel die Rechnungsnummer als Bestellnummer. Solche Felder stehen in `unnamed`, und das Ergebnis ist höchstens `likely`.
- **Kontierung:** `BookingSuggestion` bucht nichts. Zur Wahl stehen nur Konten aus Ihrem Kontenplan, deren Steuersatz auf der Rechnung vorkommt. Steuerschlüssel und Beträge kommen aus Kontenplan und Rechnung, nicht vom Modell.

Geprüft mit gFM Core 0.20.1 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch, mit festen Antworten eines Testservers. Mit echten Modellen liefen die Beispiele in FileMaker 26 auf Deutsch. Unter Windows 10 mit gFM Core 0.20.2 in FileMaker Pro 21 auf Deutsch und Englisch, mit festen Antworten und mit `gemma4:12b`. Unter Linux ist das Pack noch nicht getestet.
