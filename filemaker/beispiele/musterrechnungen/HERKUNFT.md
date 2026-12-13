# Musterrechnungen: Herkunft und Lizenz

Die XML-Dateien in diesem Ordner stammen unverändert aus der **XRechnung Test Suite** der Koordinierungsstelle für IT-Standards (KoSIT), Ausgabe vom 31.08.2026 (kompatibel mit XRechnung 3.0), Ordner `instances/standard`:

- Quelle: <https://github.com/itplr-kosit/xrechnung-testsuite>
- Lizenz: Apache License 2.0, Text in [LICENSE](LICENSE)

| Datei | Inhalt laut Test Suite | Art |
|---|---|---|
| `01.01a-INVOICE_ubl.xml` | Standardrechnung, 2 Positionen, Zahlungsart 58 | 380, UBL |
| `01.01a-INVOICE_uncefact.xml` | dieselbe Rechnung in CII | 380, CII |
| `01.15a-INVOICE_ubl.xml` | 4 Positionen, Bestell-, Vertrags- und Projektreferenz, Anlage als Binärobjekt | 380, UBL |
| `01.17a-INVOICE_uncefact.xml` | 2 Positionen, Rundungsbetrag | 380, CII |
| `01.18a-INVOICE_uncefact.xml` | Rechnungskorrektur mit Bezug auf die vorherige Rechnung | 384, CII |
| `01.20a-INVOICE_ubl.xml` | Abrechnungsgutschrift (Gutschriftsverfahren), Menge < 0 | 389, UBL |
| `01.21a-INVOICE_uncefact.xml` | Reverse Charge (Steuerkategorie AE) | 380, CII |

Die Testfälle M-01 … M-07 in [`../tests/testfaelle.json`](../tests/testfaelle.json) verweisen auf diese Dateien. Das Script „Testfaelle importieren“ liest sie mit in die Tabelle Testfall, und das Testcenter empfängt sie mit `EInvoice.Receive`. Erwartet wird eine gültige Rechnung mit dem genannten Format und der genannten Rechnungsart.
