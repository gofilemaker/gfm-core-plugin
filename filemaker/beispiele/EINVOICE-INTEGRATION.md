# E-Rechnungen in die eigene FileMaker-Lösung einbauen

Diese Anleitung zeigt am Beispiel von `gFM_Core_ERechnung_Beispiel.fmp12`, wie Sie E-Rechnungen mit **gFM Core ab 0.14.8** senden und empfangen. Jeder Aufruf unten steht so in den Scripts der Beispieldatei. Ordner und Scriptnamen sind jeweils angegeben, damit Sie dort nachlesen können.

## Inhalt

1. [Wer macht was](#1-wer-macht-was)
2. [Plugin prüfen](#2-plugin-prüfen)
3. [Senden in vier Schritten](#3-senden-in-vier-schritten)
4. [Die Zuordnung](#4-die-zuordnung)
5. [Belegarten: Rechnung, Gutschrift, Korrektur, Abrechnungsgutschrift](#5-belegarten)
6. [Empfangen in drei Schritten](#6-empfangen-in-drei-schritten)
7. [Fehlerbehandlung](#7-fehlerbehandlung)
8. [Trockenlauf und Testcenter](#8-trockenlauf-und-testcenter)
9. [Das gFM-Business-Profil](#9-das-gfm-business-profil)
10. [KI-Werkzeuge (optional)](#10-ki-werkzeuge-optional)
11. [Checkliste für die eigene Lösung](#11-checkliste-für-die-eigene-lösung)

## 1. Wer macht was

| Das Plugin (`GFM ( "EInvoice.…" )`) | Ihre Lösung |
|---|---|
| rechnet Positionsbeträge, Steuern und Summen (`Complete`) | sagt einmal, wo welcher Wert steht (Zuordnung) |
| prüft nach EN 16931, XRechnung, Peppol, Factur-X und XML-Schema (`Check`) | zeigt die Befunde an und lässt den Anwender korrigieren |
| schreibt XML und PDF/A-3 (`Create`, `PDF`) | druckt die sichtbare Rechnung als PDF und legt die Datei ab |
| liest, prüft und zeigt empfangene Rechnungen (`Receive`, `View`) | übernimmt die Werte mit „Feldwert setzen“ in die eigenen Tabellen |

**Grundsatz:** Beträge, Steuern und die Gültigkeit kommen immer vom Plugin. Rechnen Sie sie nicht in FileMaker-Formeln nach, und lassen Sie sie nie von einer KI bestimmen. Die Beispieldatei schreibt die Summen mit `EInvoice.Complete` zurück (Script „Rechnung aktualisieren“). Keine Formel in der Datei rechnet Steuern.

## 2. Plugin prüfen

```
GFM ( "Core.Version" )          // "0.14.8" oder neuer
GFM ( "EInvoice.Formats" )      // die 12 Formate, eines je Zeile
```

Die zwölf Formate: `xrechnung-cii`, `xrechnung-ubl`, `peppol`, `ubl`, `cii`, `zugferd-minimum`, `zugferd-basic-wl`, `zugferd-basic`, `zugferd-en16931`, `zugferd-extended`, `zugferd-xrechnung`, `ebinterface`. Als PDF/A-3 gibt es die CII-Formate (ZUGFeRD/Factur-X und XRechnung CII).

## 3. Senden in vier Schritten

Script **„E-Rechnung erzeugen“** (Ordner *Ausgang*). Parameter: `{"rechnungId": 13, "format": "xrechnung-cii", "pdf": false}`.

```
# ── 1. Zuordnen ── (Unterscript „Modell bauen“)
Set Variable [ $zuordnung ; EInv_ZuordnungAusRegeln ( $zuordnungId ) ]            // Regeln → JSON
Set Variable [ $zuordnung ; JSONSetElement ( $zuordnung ; "format" ; $format ; JSONString ) ]
Set Variable [ $modell ; GFM ( "EInvoice.Map" ; $zuordnung ) ]                      // im Kontext der Rechnung!
If [ not IsEmpty ( EInv_Fehlercode ( $modell ) ) ]
    Exit Script [ EInv_FehlerErgebnis ( $modell ; "EInvoice.Map" ) ]
End If

# ── 2. Prüfen ── vor dem Erzeugen; ein Befund der Schwere error verhindert das Schreiben
Set Variable [ $pruefung ; GFM ( "EInvoice.Check" ; $modell ; $format ) ]
Set Variable [ $gueltig ; JSONGetElement ( $pruefung ; "valid" ) = 1 ]

# ── 3. Erzeugen ── XML …
Set Variable [ $datei ; GFM ( "EInvoice.Create" ; $modell ; $format ; "" ; $basis & ".xml" ) ]
# … oder PDF/A-3: zuerst die sichtbare Rechnung drucken (Script „Rechnungs-PDF drucken“), dann einbetten
Set Variable [ $datei ; GFM ( "EInvoice.PDF" ; $druckpfad ; $modell ; $format ; "{\"language\":\"de-DE\"}" ; $basis & ".pdf" ) ]

# Gegenprobe: die fertige Datei prüfen, wie ein Empfänger sie sieht (mit XML-Schema)
Set Variable [ $pruefung ; GFM ( "EInvoice.Check" ; $datei ; $format ) ]

# ── 4. Ablegen ── Datei, Prüfergebnis und SHA-256 in der Tabelle Ausgabe
Set Field [ Ausgabe::Datei ; $datei ]
Set Field [ Ausgabe::SHA256 ; HexEncode ( CryptDigest ( Ausgabe::Datei ; "SHA256" ) ) ]
Set Field [ Ausgabe::Pruefung_JSON ; $pruefung ]
```

Hinweise:

- **`EInvoice.Map` wertet die Ausdrücke im Kontext des aktuellen Datensatzes aus.** Rufen Sie es also auf einem Layout der Rechnungstabelle auf. Die Beispieldatei springt dafür mit „Datensatz aufrufen“ auf `_Kontext Rechnung`.
- **Formeln in der Zuordnung sehen die Variablen des Scripts.** Das Standardprofil wählt z. B. die elektronische Adresse abhängig von `$format` (bei Peppol die USt-IdNr. mit Schema 9930).
- **Klartext ist erlaubt.** `EInvoice.Check` und `Create` übersetzen eindeutige Eingaben, z. B. „Std“ → `HUR`, „SEPA-Überweisung“ → `58`, „Gutschrift“ → `381`, „Deutschland“ → `DE`. Jede Übersetzung erscheint als Befund der Schwere `info`. Ihre Wertelisten dürfen also deutsche Texte enthalten.
- **Summen fehlen im Modell absichtlich.** `Check` und `Create` rechnen sie mit `Complete` selbst. Übergeben Sie eigene Summen, prüft `Check` sie (z. B. Regel `BR-CO-15`).
- **Auch abgelehnte Versuche ablegen.** „E-Rechnung erzeugen“ legt eine Ausgabe ohne Datei, aber mit den Befunden an und endet mit Fehler 5004. So sieht der Anwender, warum es nicht ging.

## 4. Die Zuordnung

Die Zuordnung sagt einmal, wo in Ihrer Lösung welcher Wert steht. Das Plugin liefert dafür ein Gerüst mit jedem Schlüssel des Formats:

```
GFM ( "EInvoice.Template" ; "xrechnung-cii" ; "{\"mapping\":true}" )
```

Unverändert ausgewertet ergibt das Gerüst ein gültiges Beispielmodell. Danach ersetzen Sie die Textkonstanten Schritt für Schritt durch Ihre Felder. In der Beispieldatei legt das Script **„Zuordnung aus Geruest anlegen“** daraus ein Profil an.

### Aufbau (siehe [`schemas/einvoice-mapping.schema.json`](schemas/einvoice-mapping.schema.json))

```json
{
  "format": "xrechnung-cii",
  "fixed":  { "currency": "EUR" },
  "fields": {
    "number": "Rechnung::Nummer",
    "issueDate": "Rechnung::Datum",
    "typeCode": "Case ( Rechnung::Belegart = \"Abrechnungsgutschrift\" ; \"389\" ; Rechnung::Belegart )",
    "buyer": { "name": "Rechnung_Kunde::Name", "address": { "city": "Rechnung_Kunde::Ort" } },
    "payment": { "accounts": [ { "iban": "Rechnung_Firma::IBAN" } ] }
  },
  "lists": {
    "lines": {
      "sql": "SELECT \"Pos\", \"Bezeichnung\", \"Menge\", \"Einheit\", \"Einzelpreis\", \"Steuersatz\", \"Steuerkategorie\" FROM \"Position\" WHERE \"ID_Rechnung\" = ? ORDER BY \"Pos\"",
      "params": [ "Rechnung::ID" ],
      "columns": [ "id", "name", "quantity", "unit", "price", "taxRate", "taxCategory" ]
    }
  }
}
```

- `fields`: Modellpfad → FileMaker-Ausdruck (Feld, Formel, Custom Function). Die Pfade dürfen flach (`"buyer.name"`) oder verschachtelt geschrieben sein.
- `fixed`: feste Werte.
- `lists`: Listen per `ExecuteSQL`. `columns` nennt je Spalte den Schlüssel im Listeneintrag.
- Datum wird `JJJJ-MM-TT`, Zahlen werden JSON-Zahlen, unabhängig vom Gebietsschema. Leere Werte entfallen, damit `Check` „fehlt“ meldet.
- Fehler (Feld fehlt, Formel ergibt „?“, SQL-Fehler) sammelt `Map` alle und meldet sie als `EINVOICE_MAPPING` mit `detail.problems`.

### Herkunft im Prüfergebnis

`Map` legt `_sources` ins Modell: Modellpfad → Ausdruck. `Check` gibt bei jedem Befund das zugehörige Feld als `field` aus. Die Meldung kann also sagen, welches Feld in Ihrer Lösung zu füllen ist:

```json
{ "rule": "BR-DE-15", "severity": "error", "path": "buyerReference", "bt": "BT-10",
  "message": "…", "hint": "Leitweg-ID des Auftraggebers in buyerReference eintragen",
  "field": "If ( IsEmpty ( Rechnung_Kunde::LeitwegID ) ; Rechnung_Kunde::Kundennummer ; Rechnung_Kunde::LeitwegID )" }
```

### Zuordnung als Tabelle

Die Beispieldatei speichert die Zuordnung als Regeln in der Tabelle `Zuordnungsregel`: Modellpfad, Art (Feld, Formel, Fest, SQL-Liste, Spalte), Ausdruck, Parameter, Kommentar und Aktiv. Die Custom Function `EInv_ZuordnungAusRegeln ( zuordnungId )` setzt daraus das JSON zusammen. Das ist bequem für Anwender, aber nicht nötig: Die Zuordnung kann genauso in einer Custom Function, einem Textfeld oder einer Variablen liegen.

Profile werden als JSON ausgetauscht ([`schemas/einvoice-mapping-profile.schema.json`](schemas/einvoice-mapping-profile.schema.json), Scripts „Zuordnung exportieren“ und „Zuordnung importieren“). „Zuordnung pruefen“ zeigt je Regel den ausgewerteten Wert, prüft die Pflichtangaben des Formats und baut eine Vorschau mit einer Beispielrechnung. Dabei ändert es keine Rechnung.

## 5. Belegarten

| Belegart | Code (BT-3) | Was zusätzlich nötig ist |
|---|---|---|
| Rechnung | 380 | – |
| Gutschrift | 381 | Beträge positiv. Bezug auf die Rechnung in `precedingInvoices` (BG-3). |
| Rechnungskorrektur | 384 | Vorrechnung in `precedingInvoices` (Nummer und Datum) |
| Abrechnungsgutschrift (Gutschriftsverfahren, § 14 Abs. 2 Satz 2 UStG) | 389 | **Rollen getauscht:** Verkäufer (BG-4) ist der Partner, Käufer (BG-7) die eigene Firma. Dafür gibt es ein eigenes Profil. |

Das Plugin übersetzt „Rechnung“, „Gutschrift“ und „Rechnungskorrektur“ selbst. „Abrechnungsgutschrift“ kennt es nicht, deshalb setzt das Profil dafür `389`. Welches Profil gilt, entscheidet „Modell bauen“ nach der Belegart (Einstellung `ID_Zuordnung_Abrechnung`).

Formatgrenzen:

- **Peppol BIS Billing** erlaubt keine 389 (Regel `PEPPOL-EN16931-P0100`). `Check` meldet das, `Create` lehnt ab.
- **ebInterface** schreibt 384 und 389 als 380.

## 6. Empfangen in drei Schritten

Script **„E-Rechnung empfangen“** (Ordner *Eingang*). Parameter: `{"pfad": "…"}` oder `{"text": "<xml…>", "dateiname": "…"}`.

```
# ── 1. Empfangen ── ein Aufruf: Format, Modell, Kurzfassung, Prüfung mit Schema, Anlagen, Prüfsummen, Ansicht
Set Variable [ $datei ; GFM ( "File.Read" ; $pfad ; "container" ) ]
Set Variable [ $e ; GFM ( "EInvoice.Receive" ; $datei ; "{\"view\":true,\"language\":\"de\"}" ) ]

# ── 2. Prüfen ── Dublette? Der Schlüssel (Verkäufer|Nummer|Datum) ist für XML und PDF derselben Rechnung gleich
Set Variable [ $schluessel ; JSONGetElement ( $e ; "duplicateKey" ) ]
Set Variable [ $dublette ; ExecuteSQL ( "SELECT \"ID\" FROM \"Eingang\" WHERE \"Dublettenschluessel\" = ? FETCH FIRST 1 ROWS ONLY" ; "" ; "" ; $schluessel ) ]

# ── 3. Übernehmen ── ausdrücklich Feld für Feld, in einer Transaktion (alles oder nichts)
Open Transaction
    Set Field [ Eingang::Nummer ; JSONGetElement ( $e ; "summary.number" ) ]
    Set Field [ Eingang::Zahlbetrag ; EInv_Zahl ( JSONGetElement ( $e ; "summary.payable" ) ) ]
    Set Field [ Eingang::Gueltig ; If ( JSONGetElement ( $e ; "check.valid" ) = 1 ; 1 ; 0 ) ]
    Set Field [ Eingang::Ansicht_HTML ; JSONGetElement ( $e ; "html" ) ]
    # … Positionen: ein Datensatz je invoice.lines[i]
Commit Transaction
```

- **`summary`** ist flach und passt direkt zu „Feldwert setzen“: `number`, `issueDate`, `seller`, `sellerVatId`, `net`, `tax`, `gross`, `payable`, `iban` …
- **Zahlen und Datum** aus dem JSON mit `EInv_Zahl` und `EInv_Datum` setzen. Sie sind unabhängig vom Gebietsschema; `JSONGetElement` liefert Text mit Punkt.
- **Anzeige** im Web Viewer: `"data:text/html;base64," & Base64EncodeRFC ( 4648 ; Eingang::Ansicht_HTML )`. Die Seite hat keine Skripte und eine Content-Security-Policy.
- **Welche Werte wohin gehen**, zeigt das Profil „Eingang dieser Datei“ auf dem Layout *Zuordnung*.
- **Prüfen ohne Übersetzen.** Empfangene Rechnungen werden so geprüft, wie sie sind (`normalize` ist aus). Ein Befund heißt also: Die Datei des Lieferanten ist fehlerhaft.
- **Gegenprobe beim Empfänger.** „Ausgaben empfangen“ liest die selbst erzeugten Dateien wieder ein. So sieht man, was ein Empfänger daraus macht.

Ergebnis von `Receive` und `Check`: [`schemas/check-result.schema.json`](schemas/check-result.schema.json), Modell: [`schemas/einvoice-model.schema.json`](schemas/einvoice-model.schema.json).

## 7. Fehlerbehandlung

**Plugin-Fehler** kommen als JSON statt als „?“: `{"gfmError":{"code":"EINVOICE_INVALID","num":…,"message":"…","detail":{…}}}`. Nach jedem Aufruf genügt:

```
If [ not IsEmpty ( EInv_Fehlercode ( $ergebnis ) ) ]          // "" = kein Fehler
    Exit Script [ EInv_FehlerErgebnis ( $ergebnis ; "EInvoice.Create" ) ]
End If
```

**Befunde sind keine Fehler.** `EInvoice.Check` liefert immer ein Ergebnis. Ob die Rechnung gültig ist, steht in `valid`, die Einzelheiten in `findings`. Eine ungültige Rechnung bricht die Scripts deshalb nicht ab; erst der Versuch, sie zu erzeugen, endet mit 5004.

**Jedes Script gibt dasselbe Format zurück** (Custom Function `EInv_Ergebnis`):

```json
{ "errorCode": 0, "message": "XRechnung (CII) erzeugt: RE-2026-1001_xrechnung-cii.xml", "data": { … } }
```

Aufrufer prüfen nur `errorCode`. Unterscripts gibt man so weiter:

```
Perform Script [ "Modell bauen" ; Parameter: $p ]
Set Variable [ $r ; Get ( ScriptResult ) ]
If [ JSONGetElement ( $r ; "errorCode" ) ≠ 0 ]
    Exit Script [ $r ]
End If
```

| Code | Bedeutung |
|---|---|
| 0 | gelungen (auch wenn die Prüfung Befunde hat) |
| 5001 | Parameter fehlt oder ist falsch |
| 5002 | Datensatz oder Datei nicht gefunden |
| 5003 | Zuordnung fehlerhaft (Regeln nicht lesbar) |
| 5004 | Rechnung für das Format nicht gültig; Befunde in `data.pruefung` |
| 5005 | Dublette, nichts übernommen |
| 5006 | Profil „nur Ansicht“, nur die Abdeckung wurde geprüft |
| 5007 | Testfall fehlgeschlagen |
| 5010 | KI: abgebrochen, kein Konto oder keine Frage |
| 5900 | Plugin-Fehler ohne Nummer |
| sonst | `gfmError.num` des Plugins bzw. FileMaker-Fehler |

**Nur Scripts mit „UI “ am Anfang zeigen Dialoge.** Alle anderen laufen still und sind damit auch per Server, Data API und KI-Agent aufrufbar. „UI Ausfuehren“ ruft ein Script auf, zeigt dessen Meldung in der Statuszeile und bei Fehlern einen Dialog.

**Transaktionen.** „E-Rechnung empfangen“ übernimmt Kopf, Positionen und Befunde in einer Transaktion. Scheitert etwas, bleibt nichts halb gespeichert. Dafür ist FileMaker 19.6.1 nötig.

## 8. Trockenlauf und Testcenter

- **Trockenlauf** (Script „Trockenlauf“): baut, rechnet und prüft eine Rechnung in allen Formaten, jeweils mit XML-Schema. Kein Datensatz wird geändert; nur das globale Feld mit der HTML-Übersicht wird geschrieben. Gut vor dem ersten echten Versand.
- **Testcenter** (Ordner *Testcenter*): „Testfaelle importieren“ liest [`tests/testfaelle.json`](tests/testfaelle.json), „Alle Testfaelle ausfuehren“ führt die 45 Fälle aus und vergleicht mit dem Soll. Die Arten sind `roundtrip`, `check`, `create`, `pdf`, `receive`, `duplicate`, `map` und `explain`; Schema: [`schemas/einvoice-testcase.schema.json`](schemas/einvoice-testcase.schema.json). Negativtests verändern das Modell mit `patch`, etwa `{"op":"delete","path":"buyerReference"}` → erwartet `BR-DE-15`.

Eigene Testfälle: einen Eintrag in `testfaelle.json` ergänzen und neu einlesen.

## 9. Das gFM-Business-Profil

`zuordnungen/gfm-business-ausgang.json` und `gfm-business-eingang.json` zeigen, wie gFM-Business seine echten Tabellen und Felder zuordnet. Die Positionen baut gFM-Business in einer Schleife, weil Rabatte und Zuschläge als ERP-Beträge übernommen werden. Die Profile sind „nur Ansicht“: Die Beispieldatei zeigt sie und prüft, ob alle Pflichtangaben abgedeckt sind. Als Vorlage für eine eigene Lösung mit ähnlichem Aufbau: importieren, Feldnamen ersetzen und „nur Ansicht“ abschalten.

## 10. KI-Werkzeuge (optional)

Die Datei funktioniert vollständig ohne KI. Für KI-Agenten gibt es sechs Custom Functions als Werkzeuge. Alle lesen nur und ändern nichts. Was sie über Rechnungen sagen, kommt aus den Daten der Datei bzw. vom Plugin:

| Werkzeug | Aufgabe |
|---|---|
| `KI_ERechnung_Status ( rechnungsnummer )` | Stand einer Ausgangsrechnung: Summen (vom Plugin gerechnet), letzte Prüfung, Ausgaben |
| `KI_ERechnung_Pruefen ( rechnungsnummer ; format )` | `EInvoice.Check` auf dem Modell, Befunde ohne `info` |
| `KI_ERechnung_Regel ( regel )` | `EInvoice.Explain` für eine Regel, einen Schlüssel oder eine BT-Nummer |
| `KI_ERechnung_Quelle ( modellpfad )` | woher ein Wert in der Standardzuordnung kommt |
| `KI_ERechnung_Eingang ( rechnungsnummer )` | empfangene Rechnungen mit Prüfergebnis und Dublettenhinweis |
| `KI_ERechnung_Formate` | die Formate mit Namen und PDF-Fähigkeit |

`KI_Werkzeugdefinitionen ( anbieter )` erzeugt mit `GetToolDefinitions` (ab FileMaker 26.1.2) die Definitionen für „Antwort von Modell generieren“. Auf dem Layout *KI-Werkzeuge* lässt sich jedes Werkzeug ohne KI aufrufen. Ein Sprachmodell erklärt Befunde und schlägt Korrekturen vor. Ob eine Rechnung gültig ist, wie hoch Beträge und Steuern sind, entscheidet immer das Plugin.

## 11. Checkliste für die eigene Lösung

- [ ] gFM Core ab 0.14.8 auf allen Clients und, falls Scripts dort laufen, auf dem Server
- [ ] Zuordnung aus dem Gerüst (`EInvoice.Template … {"mapping":true}`) mit den eigenen Feldern; `Check` meldet 0 Fehler für die gewünschten Formate
- [ ] je Belegart das richtige Profil (bei Abrechnungsgutschriften Rollen getauscht)
- [ ] Summen mit `EInvoice.Complete` zurückschreiben, keine eigenen Steuerformeln
- [ ] vor dem Erzeugen prüfen und die Befunde mit `field` und `hint` anzeigen
- [ ] PDF/A-3: sichtbare Rechnung drucken, dann `EInvoice.PDF`
- [ ] Ausgaben mit Prüfergebnis und SHA-256 ablegen (GoBD)
- [ ] Eingang: `Receive` → Dublettenschlüssel → Übernahme in einer Transaktion → Ansicht im Web Viewer
- [ ] Fehler aus `gfmError` an einer Stelle behandeln; einheitliches Script-Ergebnis
- [ ] Testfälle für die eigenen Belegarten; vor dem ersten Versand Trockenlauf und Prüfung mit dem KoSIT-Validator
