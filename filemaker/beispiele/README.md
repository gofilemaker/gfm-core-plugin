# E-Rechnungen mit gFM Core – Beispieldatei

`gFM_Core_ERechnung_Beispiel.fmp12` ist eine kleine FileMaker-Anwendung für E-Rechnungen und gleichzeitig eine Referenz, wie man E-Rechnungen mit dem Plugin **gFM Core** in die eigene Lösung einbaut.

- **Senden:** Rechnungen, Gutschriften, Rechnungskorrekturen und Abrechnungsgutschriften in allen 12 Formaten des Plugins erzeugen, dazu ZUGFeRD und XRechnung als PDF/A-3. Vorher wird geprüft, und das Ergebnis steht lesbar da.
- **Empfangen:** E-Rechnungen als XML oder PDF einlesen und prüfen. Dubletten werden erkannt, Kopf und Positionen mit „Feldwert setzen“ übernommen, und die Rechnung erscheint lesbar im Web Viewer.
- **Zuordnung:** Für jeden Wert der E-Rechnung zeigt eine Liste, woher er kommt (Feld, Formel, fester Wert oder SQL). Daraus setzt `EInvoice.Map` das JSON zusammen. Profile lassen sich als JSON importieren und exportieren. Ein vollständiges Profil für **gFM-Business** liegt bei.
- **Testcenter:** 45 Testfälle (positiv, negativ, amtliche Musterrechnungen, Roundtrips) laufen auf Knopfdruck.
- **Für Entwickler und KI-Agenten:** Scripts mit Kopfkommentar, einheitliche Ergebnisse und Fehlercodes, JSON-Schemata, [EINVOICE-INTEGRATION.md](EINVOICE-INTEGRATION.md) und [AGENTS.md](AGENTS.md).

Alles läuft lokal, **ohne KI, ohne Schlüssel und ohne Internet**. Alle Daten sind erfunden. Nichts wird versendet.

> *English summary:* A FileMaker sample solution for e-invoicing with the gFM Core plug-in (0.14.8 or later). It creates, validates, receives and displays e-invoices in every format the plug-in supports (XRechnung, ZUGFeRD/Factur-X incl. PDF/A-3, Peppol BIS, UBL, CII, ebInterface). It shows a field mapping that builds the invoice JSON, and ships with a test center, JSON Schemas and an integration guide. The UI and docs are in German.

![Start](screenshots/01-start.jpg)

## Voraussetzungen

| | |
|---|---|
| gFM Core | **0.14.8 oder neuer** (macOS, Windows; Download: [Releases](https://github.com/gofilemaker/gfm-core-plugin/releases)) |
| FileMaker Pro | getestet mit **26.1.2 auf macOS**. Mindestens 19.6.1 ist nötig (Transaktionen, `While`); das ist nicht getestet. |
| KI-Werkzeuge (optional) | „KI-Konto konfigurieren“ ab 21.0, „Antwort von Modell generieren“ ab 22.0, `GetToolDefinitions` ab 26.1.2 |
| Konto | `Admin` ohne Passwort (Beispieldatei). Für den eigenen Einsatz ein Passwort vergeben. |

## Schnellstart

1. gFM Core installieren und FileMaker Pro neu starten.
2. `gFM_Core_ERechnung_Beispiel.fmp12` öffnen. Die Datei enthält schon Beispieldaten. Mit **Start → Beispieldaten neu anlegen** wird alles neu aufgebaut: Firma, 4 Kunden, 6 Belege, 5 Zuordnungsprofile, 45 Testfälle.
3. **Rechnungen** → einen Beleg wählen → **Prüfen**, dann **E-Rechnung erzeugen** oder **Alle Formate**.
4. **Eingang** → **E-Rechnung empfangen …** → eine XML- oder PDF-Datei wählen, etwa eine selbst erzeugte Ausgabe. **KoSIT-Muster empfangen** liest die Dateien aus `musterrechnungen/` ein.
5. **Testcenter** → **Alle Tests ausführen**. Erwartet: 45 von 45 bestanden.

Die Ordner `daten/`, `zuordnungen/`, `tests/` und `musterrechnungen/` müssen neben der Datei liegen. Die Scripts finden sie über den Pfad der Datei.

## Die Bereiche

| Bereich | Was er zeigt | Bild |
|---|---|---|
| Start | Ablauf, Einstellungen (Standardformat, Profile je Belegart), Beispieldaten neu anlegen | [01](screenshots/01-start.jpg) |
| Rechnungen | Liste und Beleg mit Positionen. Reiter: Vorschau (`EInvoice.View`), Prüfung, Ausgaben, Trockenlauf, Modell (JSON) | [02](screenshots/02-rechnungen.jpg) [03](screenshots/03-rechnung-beleg.jpg) [04](screenshots/04-rechnung-vorschau.jpg) [05](screenshots/05-rechnung-pruefung.jpg) [06](screenshots/06-rechnung-ausgaben.jpg) [07](screenshots/07-rechnung-trockenlauf.jpg) [08](screenshots/08-rechnung-modell-json.jpg) |
| Eingang | empfangene Rechnungen: Ansicht mit Befunden, übernommene Daten, Dublettenschlüssel | [09](screenshots/09-eingang-liste.jpg) [10](screenshots/10-eingang-ansicht.jpg) [11](screenshots/11-eingang-daten.jpg) |
| Zuordnung | Profile und ihre Regeln (Modellpfad ← Feld, Formel, fest oder SQL). Dazu die Vorschau je Regel, das JSON für `EInvoice.Map` und die Prüfung der Pflichtangaben | [12](screenshots/12-zuordnung-regeln.jpg) [13](screenshots/13-zuordnung-json-vorschau.jpg) [14](screenshots/14-zuordnung-pruefung.jpg) |
| Testcenter | Testfälle mit Soll und Ist | [15](screenshots/15-testcenter.jpg) |
| So binden Sie es ein | der Integrationsablauf mit den echten Plugin-Aufrufen | [16](screenshots/16-so-binden-sie-es-ein.jpg) |
| KI-Werkzeuge | optional: Custom Functions als Werkzeuge, `GetToolDefinitions`, lokaler Test ohne KI | [17](screenshots/17-ki-werkzeuge.jpg) |
| Kunden, Firma | Stammdaten mit BT-Nummern an den Feldern | [18](screenshots/18-kunden.jpg) [19](screenshots/19-firma.jpg) |

## Belegarten in den Beispieldaten

| Nummer | Belegart | Code | Besonderheit |
|---|---|---|---|
| RE-2026-1001 | Rechnung | 380 | Firmenkunde, drei Positionen, Skonto |
| RE-2026-1002 | Rechnung | 380 | Behörde mit Leitweg-ID (XRechnung), Anlage `Stundennachweis.csv` |
| RE-2026-1003 | Rechnung | 380 | Kunde in Österreich, Reverse Charge (AE) |
| GS-2026-0001 | Gutschrift | 381 | bezieht sich auf RE-2026-1001 |
| RK-2026-0001 | Rechnungskorrektur | 384 | korrigiert RE-2026-1001 (Vorrechnung BG-3) |
| AG-2026-0001 | Abrechnungsgutschrift | 389 | Gutschriftsverfahren nach § 14 Abs. 2 Satz 2 UStG; Verkäufer ist der Partner. Hat ein eigenes Profil mit getauschten Rollen. |

## Was im Ordner liegt

| Pfad | Inhalt |
|---|---|
| `gFM_Core_ERechnung_Beispiel.fmp12` | die Beispieldatei: 12 Tabellen, 35 Scripts in 9 Ordnern (zuerst „Lies mich – Hinweise zur Beispieldatei“), 25 Layouts, 33 Custom Functions |
| [`EINVOICE-INTEGRATION.md`](EINVOICE-INTEGRATION.md) | Anleitung für die eigene Lösung: Abläufe, Zuordnung, Fehlerbehandlung, Code |
| [`AGENTS.md`](AGENTS.md) | Arbeitsregeln für KI-Entwicklungsagenten |
| `daten/beispieldaten.json` | Firma, Kunden, Belege und Positionen (erfunden) |
| `zuordnungen/*.json` | fünf Zuordnungsprofile, siehe unten |
| `tests/testfaelle.json` | 45 Testfälle des Testcenters |
| `musterrechnungen/` | 7 Rechnungen aus der XRechnung Test Suite der KoSIT (Apache 2.0, siehe [HERKUNFT.md](musterrechnungen/HERKUNFT.md)) |
| `schemas/` | JSON-Schemata (Draft 2020-12) für Modell, Zuordnung, Profil, Prüfergebnis und Testfall |
| `screenshots/` | Bilder aller Bereiche (FileMaker Pro 26.1.2, macOS) |

### Zuordnungsprofile

| Datei | Richtung | Inhalt |
|---|---|---|
| `standard.json` | Ausgang | Rechnung, Gutschrift und Rechnungskorrektur dieser Datei (60 Regeln) |
| `abrechnungsgutschrift.json` | Ausgang | Abrechnungsgutschrift: der Partner ist Verkäufer, die eigene Firma Käufer (54 Regeln) |
| `gfm-business-ausgang.json` | Ausgang, nur Ansicht | so ordnet gFM-Business seine Felder zu: Tabellen, Felder, Positionsschleife (53 Regeln) |
| `gfm-business-eingang.json` | Eingang, nur Ansicht | so übernimmt gFM-Business eine empfangene E-Rechnung (31 Regeln) |
| `eingang-diese-datei.json` | Eingang | was das Script „E-Rechnung empfangen“ in dieser Datei übernimmt (42 Regeln) |

Profile mit „nur Ansicht“ verweisen auf Felder einer anderen Datei. Die Beispieldatei zeigt sie an und prüft, ob alle Pflichtangaben abgedeckt sind, wertet sie aber nicht aus.

### JSON-Schemata

| Schema | beschreibt | geprüft gegen |
|---|---|---|
| [`einvoice-model.schema.json`](schemas/einvoice-model.schema.json) | Rechnungsmodell von `EInvoice.Map`, `Template`, `Read` | drei Modelle aus `EInvoice.Map` (Rechnung, Rechnung mit Anlage, Abrechnungsgutschrift) |
| [`einvoice-mapping.schema.json`](schemas/einvoice-mapping.schema.json) | Zuordnung für `EInvoice.Map` (`fixed`, `fields`, `lists`) | Zuordnungen aus `EInv_ZuordnungAusRegeln`, Testfall N-13 |
| [`einvoice-mapping-profile.schema.json`](schemas/einvoice-mapping-profile.schema.json) | Austauschformat der Profile (Import/Export) | alle Dateien in `zuordnungen/` |
| [`check-result.schema.json`](schemas/check-result.schema.json) | Ergebnis von `EInvoice.Check` (Befunde mit Regel, Schwere, Pfad, BT, Feld, Hinweis) | Prüfung gültig (XRechnung) und ungültig (Peppol mit 389) |
| [`einvoice-testcase.schema.json`](schemas/einvoice-testcase.schema.json) | `tests/testfaelle.json` | die 45 Testfälle |

Die Schemata prüfen Aufbau und Typen. Ob eine Rechnung gültig ist, entscheidet `EInvoice.Check`.

## Getestet

Mit FileMaker Pro 26.1.2 und gFM Core 0.14.8 auf macOS (13.12.2026):

- **Testcenter:** 45 von 45 bestanden, in etwa 0,7 s. Davon 12 Roundtrips (Vorlage → Prüfen → Erzeugen → Empfangen) in allen Formaten, 10 eigene Belege, 15 Negativtests, 7 KoSIT-Musterrechnungen und 1 Regelerklärung.
- **Alle Formate:** RE-2026-1001 und RE-2026-1002 ergeben je 14 Ausgaben, 12 XML und 2 PDF/A-3. Alle sind gültig.
- **Abrechnungsgutschrift:** AG-2026-0001 ergibt 13 Ausgaben. Peppol lehnt sie wie erwartet ab (PEPPOL-EN16931-P0100: 389 nur mit Self-Billing).
- **Trockenlauf:** RE-2026-1001 ist in 12 von 12 Formaten gültig. Dabei wird nichts gespeichert.
- **Gegenprobe:** „Ausgaben empfangen“ liest alle 14 Ausgaben von RE-2026-1001 wieder ein. 12 sind gültig, 2 haben Befunde beim Empfang (MINIMUM, BASIC WL, siehe Grenzen). Die Dublette wird erkannt.
- **Zuordnung prüfen:** Das Standardprofil ergibt für XRechnung (CII) 0 Fehler und 0 Warnungen.
- **Windows:** nicht getestet.

## Grenzen und bekannte Abweichungen

- **ebInterface** schreibt Rechnungskorrektur (384) und Abrechnungsgutschrift (389) als 380. Das Format kennt diese Arten nicht.
- **Formaterkennung beim Empfang:** `cii` wird als `zugferd-en16931` erkannt, `zugferd-xrechnung` als `xrechnung-cii`. Die XML ist jeweils identisch. Die Testfälle erwarten genau das.
- **Peppol BIS Billing** kennt keine 389. Außerdem verlangt es Peppol-Kennungen statt E-Mail-Adressen (`EM`); das Profil nimmt dafür die USt-IdNr. mit Schema 9930 bzw. 9914.
- **„Abrechnungsgutschrift“** steht nicht in der Übersetzungstabelle des Plugins. Die Zuordnung setzt dafür selbst `389`, Rechnung, Gutschrift und Korrektur übersetzt das Plugin.
- **Unbekannte Einheiten oder Währungen** meldet `EInvoice.Check` derzeit nicht als Fehler.
- **MINIMUM und BASIC WL** enthalten keine Positionen. Beim Empfang prüft `EInvoice.Receive` sie trotzdem gegen EN 16931 und meldet deshalb 5 bzw. 2–3 Befunde. Das ist beim Plugin als offene Frage notiert.
- **Gehostete Dateien:** `EInv_DateiOrdner` liefert für eine gehostete Datei keinen lokalen Ordner. Pfade dann als Parameter übergeben.
- **KI-Werkzeuge:** Getestet ist nur, dass `GetToolDefinitions` die Definitionen erzeugt und die Werkzeuge lokal ohne KI laufen. Der Aufruf eines Sprachmodells ist nicht getestet, weil kein Schlüssel vorlag. Ob jeder Anbietername (`openai`, `anthropic`) so geschrieben wird, wie FileMaker ihn erwartet, ist nicht geprüft.
- **Fensteranpassung:** Die Option „beim ersten Fenster öffnen“ ist nicht gesetzt. „UI Bereich oeffnen“ passt das Fenster beim ersten Aufruf an.
- Die amtliche Prüfung bleibt der KoSIT-Validator. `EInvoice.Check` ist die schnelle Vorprüfung im Plugin.

## Lizenz

Die Beispieldatei, die JSON-Dateien und die Doku stehen unter der Lizenz des gFM-Core-Projekts. Die Musterrechnungen in `musterrechnungen/` stammen unverändert von der KoSIT und stehen unter Apache 2.0. Firmen, Personen, Adressen, IBANs und Rechnungen in den Beispieldaten sind erfunden.
