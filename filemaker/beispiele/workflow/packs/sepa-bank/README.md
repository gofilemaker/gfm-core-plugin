# Workflow-Pack „Zahlungen und Bank“

Zehn fertige Funktionen rund ums Konto: Kontoauszüge einlesen und offenen Posten zuordnen, Überweisungen und Lastschriften als SEPA-Datei schreiben, Bankverbindungen prüfen, die Liquidität vorausrechnen, GiroCodes erzeugen und lesen. Was nicht stimmt, steht mit Grund in der Liste, der Rest läuft weiter. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made payment functions for FileMaker: read camt and MT940 bank statements, match payments to open invoices, write SEPA credit transfer and direct debit files with pre-checks, validate IBANs in a table, convert old German account numbers, forecast cash, create and read GiroCodes. Only `FetchStatement` needs the free BaseElements plug-in. Nothing is sent to a bank: you upload the files yourself. Open the English library `gFM-Workflow-Pack-sepa-bank-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19, `ReadGiroCode` ab 19.5; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows 10 |
| BaseElements | nur für `FetchStatement`, ab 5.0.0, kostenlos |

Fehlt BaseElements, sagt das der Workflow beim Aufruf. Die übrigen laufen trotzdem.

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-sepa-bank-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Zahlungen und Bank**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben, `ImportStatement` vor `FetchStatement`.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.…" ; … )` | Ergebnis |
|---|---|
| `Bank.ImportStatement` ; Kontoauszug | alle Umsätze in `entries`, nach Datum sortiert; `ok` sagt, ob die Salden aufgehen, `key` ist die Kennung je Umsatz |
| `Bank.MatchInvoices` ; Umsätze ; offene Posten ; *Skonto in Prozent* | `payments` mit Treffer, Punktzahl und Grund; gezählt in `matched`, `check` und `none` |
| `Bank.FetchStatement` ; Ordner auf dem Server ; Benutzer ; Passwort ; Zielordner ; *bekannte Dateien* ; *Endung* ; *Fingerabdruck* ; … | je neuer Datei Name, Pfad und eingelesener Auszug |
| `Bank.CashForecast` ; Kontostand ; *Forderungen* ; *Verbindlichkeiten* ; *feste Kosten* ; *Wochen* ; *Verzug in Tagen* ; *Kreditrahmen* ; … | `weeks` mit Ein- und Ausgängen, dazu `lowest`, `lowestOn` und `overdrawnOn` |
| `SEPA.TransferRun` ; Zahlungen ; Ihr Konto ; *Datum* ; *Pfad* ; *ersetzen* ; *Version* ; … | SEPA-Überweisungsdatei (pain.001); Aussortiertes in `rejected`, mögliche Doppelzahlungen in `twice` |
| `SEPA.DebitRun` ; Lastschriften ; Ihr Konto mit Gläubiger-ID ; *Datum* ; *Pfad* ; *ersetzen* ; *Vorlagefrist* ; *CORE oder B2B* ; … | SEPA-Lastschriftdatei (pain.008); Aussortiertes in `rejected` |
| `SEPA.CheckMasterData` ; Tabelle ; Feldnamen ; *höchstens* ; *überspringen* | `problems` mit Grund, `shared` mit mehrfachen IBANs, `missingBics` mit Vorschlägen |
| `SEPA.ConvertOldAccounts` ; Konten ; *Land* | IBAN je Konto, oder der Grund, warum es nicht geht |
| `Payment.GiroCode` ; Empfänger ; IBAN ; Betrag ; *Verwendungszweck* ; *Größe in mm* ; *dpi* ; *BIC* | QR-Code als Bild im Container |
| `Payment.ReadGiroCode` ; Bild | Empfänger, IBAN, Betrag und Verwendungszweck einzeln |

*Kursiv* = darf fehlen. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Kontoauszug einlesen und zuordnen:

```
Variable setzen [ $auszug ; GFM ( "Custom.Bank.ImportStatement" ; Kontoauszug::Datei ) ]
Variable setzen [ $treffer ; GFM ( "Custom.Bank.MatchInvoices" ; $auszug ; $offenePosten ; 3 ) ]
```

Überweisungen schreiben:

```
Variable setzen [ $konto ; JSONSetElement ( "{}" ; [ "name" ; "Muster GmbH" ; JSONString ] ; [ "iban" ; "DE89370400440532013000" ; JSONString ] ) ]
Variable setzen [ $lauf ; GFM ( "Custom.SEPA.TransferRun" ; $zahlungen ; $konto ; "" ; "/Users/erika/Documents/Überweisungen.xml" ) ]
Wenn [ JSONGetElement ( $lauf ; "rejected[0]" ) ≠ "" ]   // Zahlungen mit Grund zum Nacharbeiten
```

Meldet ein Workflow einen Fehler, steht er als `gfmError` im Ergebnis, mit Grund im Klartext.

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Daten für jeden Workflow:

| Datei | für |
|---|---|
| `kontoauszug-camt053.xml`, `kontoauszug-mt940.sta` | `ImportStatement` |
| `offene-posten.json` | `MatchInvoices`, zusammen mit dem camt-Auszug |
| `zahlungen.json`, `lastschriften.json` | `TransferRun`, `DebitRun` |
| `konten.json` | `ConvertOldAccounts` |
| `vorschau.json` | `CashForecast` |
| `girocode.png` | `ReadGiroCode` |

Der **Probelauf** im Studio schreibt keine Dateien und lädt nichts vom Server.

## Gut zu wissen

- **Keine Zahlung geht von selbst hinaus.** `TransferRun` und `DebitRun` schreiben nur die Datei. Hochladen und freigeben Sie im Banking Ihrer Bank. Prüfen Sie dort Anzahl und Summe.
- **Ohne Pfad** steht die XML im Ergebnis, es entsteht keine Datei. Eine vorhandene Datei überschreibt der Workflow nur mit **ersetzen**.
- **Ausführungsdatum:** Wochenenden und die Bankfeiertage (Neujahr, Karfreitag, Ostermontag, 1. Mai, 25. und 26. Dezember) überspringt der Workflow. `moved` sagt, ob das Datum verschoben wurde.
- **Lastschriften:** Ein Mandat erlischt nach 36 Monaten ohne Einzug. Dafür braucht der Workflow den letzten Einzug in `lastUsed`. Die Vorlagefrist Ihrer Bank steht in Ihrem Vertrag.
- **Ältere Bankprogramme** lesen manchmal nur die Vorgänger: Version `03` für Überweisungen, `02` für Lastschriften.
- **Umsätze nicht doppelt buchen:** Speichern Sie `key` mit jedem Umsatz. Derselbe Umsatz bekommt beim nächsten Einlesen dieselbe Kennung.
- **Zuordnung prüfen:** `matched` heißt, dass Nummer und Betrag zusammenpassen, auch mit dem erlaubten Skonto. `check` ist ein Vorschlag, den sich jemand ansehen sollte.
- **BIC-Vorschläge und Banknamen** gibt es nur für deutsche Konten, und nur, wenn die Bankleitzahlendatei der Bundesbank als `bankleitzahlen.txt` im Einstellungsordner von gFM Core liegt. Wo der ist, steht in der Online-Dokumentation bei `IBAN.Check`.
- **`CheckMasterData`** liest bis zu 4.000 Datensätze je Aufruf. `next` nennt den Beginn der nächsten Portion. Geändert wird nichts.
- **SFTP:** Ohne Fingerabdruck prüft `FetchStatement` nicht, ob es wirklich der richtige Server ist. Wie Sie ihn ermitteln, steht in der Anleitung zu [„Web und Schnittstellen“](../web-api/README.md).

Geprüft mit gFM Core 0.20.3 und BaseElements 5.0.0 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch. Unter Windows 10 in FileMaker Pro 21 ebenfalls alle zehn Sprachen. Die SEPA-Dateien sind gegen die XML-Schemas geprüft, aber bei keiner Bank eingereicht. Der Abruf per SFTP lief gegen einen eigenen OpenSSH-Server. Die Kontoauszüge sind erfunden; Auszüge Ihrer Bank können abweichen. Unter Linux ist das Pack noch nicht getestet.
