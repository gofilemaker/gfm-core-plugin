# Workflow-Pack „Eingangsrechnungen“

Zehn fertige Funktionen vom Posteingang bis zum Zahlungsvorschlag: Rechnungen aus Mail, Ordner oder Container annehmen, ansehen, auf Dubletten, Bankverbindung und Bestellung prüfen und als CSV für die Buchhaltung ausgeben. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made functions for incoming invoices with the gFM Core plug-in: fetch them from a mailbox or folder, read e-invoices (XRechnung, ZUGFeRD, UBL), check for duplicates, changed bank details and differences from the order, export CSV for bookkeeping and propose the payment date with cash discount. Open the English library `gFM-Workflow-Pack-einvoice-in-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19, geprüft mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| Fremdplugins | keine |

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-einvoice-in-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Eingangsrechnungen**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben, `Receive` zuerst.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.Invoice.…" ; … )` | Ergebnis |
|---|---|
| `Receive` ; Datei | immer dasselbe JSON: Art der Datei, Lieferant, Nummer, Datum, Beträge, Prüfergebnis und unter `invoice` die Rechnungsdaten |
| `FromMailbox` ; IMAP-Konto ; Ordner ; *erledigt nach* ; *Postfach* ; *höchstens* ; *auch gewöhnliche PDFs* | legt Rechnungen aus ungelesenen Mails ab und verschiebt die Mails; Mails ohne Rechnung bleiben, wie sie sind |
| `FromFolder` ; Ordner ; *erledigt nach* ; *höchstens* | nimmt neue PDF- und XML-Dateien auf, die älteste zuerst, und verschiebt sie danach |
| `DuplicateCheck` ; Rechnung ; Tabelle ; Felder ; *ausgenommen* | sichere Dubletten und ähnliche Rechnungen mit abweichender Nummer |
| `BankDetailsCheck` ; Rechnung ; Tabelle ; Felder ; *Lieferant* | warnt, wenn die IBAN der Rechnung nicht zu den hinterlegten passt |
| `View` ; Rechnung ; *Ordner* ; *Sprache* | HTML-Seite mit Prüfhinweisen für den Web Viewer |
| `Attachments` ; Datei ; Ordner | schreibt alle Anlagen einer E-Rechnung in den Ordner; vorhandene Dateien bleiben |
| `ToBookkeeping` ; Rechnungen ; *Konten* ; *Spalten* ; *Datei* ; *Zeichensatz* | CSV mit einer Zeile je Rechnung und Steuersatz |
| `CompareOrder` ; Rechnung ; Bestellung ; *Toleranz in %* ; *Teillieferung* | jede Abweichung in Worten: zu viel, zu wenig, teurer, billiger, nicht bestellt |
| `PaymentProposal` ; Rechnung ; *Region* ; *Vorlauf* ; *Zahlungsziel* ; *Stichtag* | Zahldatum auf einem Arbeitstag vor der Frist, Betrag und Ersparnis durch Skonto |

*Kursiv* = darf fehlen. **Rechnung** ist das Ergebnis von `Receive`, das JSON des Moduls `EInvoice` oder eine E-Rechnung als XML, PDF oder Pfad. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Ein typischer Ablauf in einem Script:

```
Variable setzen [ $r ; GFM ( "Custom.Invoice.Receive" ; Eingang::Datei ) ]
Variable setzen [ $doppelt ; GFM ( "Custom.Invoice.DuplicateCheck" ; $r ; "Eingang" ; $felder ; Eingang::ID ) ]
Variable setzen [ $konto ; GFM ( "Custom.Invoice.BankDetailsCheck" ; $r ; "Lieferantenkonten" ; $kontofelder ) ]
Variable setzen [ $zahlung ; GFM ( "Custom.Invoice.PaymentProposal" ; $r ; "DE-BY" ) ]
```

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Rechnungen. Im Studio unter **Testen** die Datei wählen oder den Inhalt in das Feld einsetzen und **Probelauf** klicken. Der Probelauf schreibt und verschiebt nichts.

| Datei | Passt zu |
|---|---|
| `rechnung-zugferd.pdf`, `rechnung-xrechnung.xml` | allen Workflows, die eine Rechnung nehmen; die ZUGFeRD-Rechnung enthält auch Anlagen und Skonto |
| `quittung.pdf` | `Receive`; eine gewöhnliche PDF ohne Rechnungsdaten |
| `bestellung.json` | `CompareOrder` |
| `konten.json`, `spalten.json` | `ToBookkeeping`; Konten und Spalten an Ihre Buchhaltung anpassen |
| `felder.json` | Muster für `DuplicateCheck` und `BankDetailsCheck`; die Feldnamen Ihrer Tabellen eintragen |

## Gut zu wissen

- **Nur E-Rechnungen werden gelesen.** Aus einer gewöhnlichen PDF holt `Receive` keine Beträge. Der Workflow meldet sie als `pdf`, damit Sie sie von Hand erfassen.
- **CSV:** `ToBookkeeping` schreibt eine frei einstellbare CSV, kein DATEV-Format. Konten und Steuerschlüssel legen Sie selbst fest.
- **Warnung heißt nicht Betrug:** `BankDetailsCheck` vergleicht nur. Bei einer Abweichung den Lieferanten unter einer bekannten Nummer anrufen, nicht unter der auf der Rechnung.
- **E-Mail:** Ohne `mail-policy.json` erreicht gFM Core nur Testserver auf demselben Rechner. Die Freischaltung steht im Kapitel Mail der [Dokumentation](https://gofilemaker.de/plugins/gfm-core/dokumentation/).
- **Kennwörter** stehen im IMAP-Konto, das Sie als Parameter übergeben. Sie gelangen weder in den Workflow noch in das Ablaufprotokoll.
- **Sprache:** `View` gibt es auf Deutsch und Englisch. Erklärungen zu einzelnen Prüfregeln kommen aus gFM Core und sind in allen Sprachen deutsch.
- Das Pack prüft Form und Rechenweg, nicht die steuerliche Richtigkeit. Es ersetzt keine Beratung.

Geprüft mit gFM Core 0.20.1 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch. Unter Windows 10 geprüft mit gFM Core 0.20.2 in FileMaker Pro 21.1.3, Deutsch und Englisch. Unter Linux und mit echten Mailanbietern ist das Pack noch nicht getestet.
