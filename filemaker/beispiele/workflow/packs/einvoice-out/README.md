# Workflow-Pack „E-Rechnung ausstellen“

Zehn fertige Funktionen vom Datensatz bis zum Versand: Rechnung prüfen, als XML oder PDF mit eingebetteten Daten ausstellen, gutschreiben, mailen und ins Portal laden. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made functions for issuing e-invoices (XRechnung, ZUGFeRD, UBL) with the gFM Core plug-in, from the record to sending. Open the English library `gFM-Workflow-Pack-einvoice-out-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19, geprüft mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| BaseElements | nur für `Custom.EInvoice.UploadPortal`, ab 5.0.0, kostenlos |

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-einvoice-out-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **E-Rechnung ausstellen**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben, `Report` zuerst.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.EInvoice.…" ; … )` | Ergebnis |
|---|---|
| `Report` ; Rechnung ; *Format* | Befund als JSON: `valid`, `errors`, `text` mit jedem Mangel in Worten, Regel und Lösung |
| `FromRecord` ; Zuordnung ; *Format* | fertige XML aus dem aktuellen Datensatz |
| `HybridPDF` ; PDF ; Rechnung ; *Format* ; *Dateiname* | ZUGFeRD-PDF (PDF/A-3) als Container |
| `ByRecipient` ; Rechnung ; *Wunschformat* | JSON mit `format`, `reason` und `xml`; mit Leitweg-ID immer XRechnung |
| `Correction` ; Rechnung ; Nummer ; Datum ; *Positionen* ; *Grund* ; *Format* | XML der Gutschrift, ganz oder für einzelne Positionen |
| `WithAttachments` ; Rechnung ; Pfade ; *Format* ; *Höchstgröße in MB* | XML mit eingebetteten Dateien (PDF, PNG, JPEG, CSV, XLSX, ODS) |
| `Batch` ; Rechnungen ; Ordner ; *Format* | je Rechnung eine XML-Datei und ein CSV-Protokoll; vorhandene Dateien bleiben unberührt |
| `SendByMail` ; PDF ; Rechnung ; An ; Von ; SMTP-Konto ; *Betreff* ; *Text* ; *IMAP-Konto* ; *Ordner* ; *Format* | sendet die PDF mit eingebetteter E-Rechnung und legt die Nachricht auf Wunsch ab |
| `CustomerCheck` ; Kunde ; *eigenes Land* | was in den Stammdaten für E-Rechnungen fehlt |
| `UploadPortal` ; XML ; Adresse ; Benutzer ; Passwort ; *Dateiname* ; *Fingerabdruck* | lädt die XML per SFTP oder FTPS hoch |

*Kursiv* = darf fehlen. **Rechnung** ist immer das JSON des Moduls `EInvoice` oder eine fertige E-Rechnung als XML, PDF oder Pfad. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Rechnungen. Den Inhalt von `rechnung.json` im Studio unter **Testen** in das Feld `invoice` einsetzen und **Probelauf** klicken. Der Probelauf sendet und schreibt nichts.

| Datei | Passt zu |
|---|---|
| `rechnung.json`, `rechnung.pdf` | `Report`, `HybridPDF`, `ByRecipient`, `Correction`, `WithAttachments`, `SendByMail` |
| `rechnung-behoerde.json` | dieselben, als XRechnung mit Leitweg-ID |
| `rechnungen.json` | `Batch`; eine der Rechnungen ist absichtlich unvollständig |
| `zuordnung.json` | Muster für `FromRecord`; Tabellen und Felder an Ihre Lösung anpassen |
| `kunde.json` | `CustomerCheck` |
| `stundenzettel.csv` | `WithAttachments` |

## Gut zu wissen

- **PDF:** Die Schriften müssen eingebettet sein. „Als PDF sichern“ in FileMaker unter macOS erfüllt das.
- **E-Mail:** Ohne `mail-policy.json` sendet gFM Core nur an Testserver auf demselben Rechner. Die Freischaltung steht im Kapitel Mail der [Dokumentation](https://gofilemaker.de/plugins/gfm-core/dokumentation/).
- **Passwörter** sind immer Parameter. Sie stehen weder im Workflow noch im Ablaufprotokoll.
- **SFTP-Fingerabdruck:** Ohne ihn prüft der Upload nicht, ob es der richtige Server ist. Gebraucht wird der MD5-Fingerabdruck des ECDSA-Schlüssels, 32 Zeichen ohne Doppelpunkte. Ihn nennt der Betreiber des Servers; dort liefert ihn `ssh-keygen -E md5 -lf /etc/ssh/ssh_host_ecdsa_key.pub`.
- **Wirkungen:** `FromRecord` meldet „Wirkung nicht angegeben“, weil Ihre Zuordnung beliebige Formeln und SQL-Abfragen enthalten kann. Verwenden Sie nur eigene Zuordnungen.
- **Sprache:** Erklärungen zu einzelnen Regeln kommen aus gFM Core und sind in allen Sprachen deutsch.
- Das Pack prüft Form und Rechenweg, nicht die steuerliche Richtigkeit. Es ersetzt keine Beratung.

Geprüft mit gFM Core 0.20.1 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch. Unter Windows 10 geprüft mit gFM Core 0.20.2 in FileMaker Pro 21.1.3, Deutsch und Englisch. Unter Linux und mit echten Mail- und Portalanbietern ist das Pack noch nicht getestet.
