# AGENTS.md – E-Rechnungs-Beispieldatei von gFM Core

Hinweise für KI-Entwicklungsagenten, die mit dieser Beispieldatei arbeiten oder E-Rechnungen nach ihrem Muster in eine andere FileMaker-Lösung einbauen. Für Menschen: [README.md](README.md) und [EINVOICE-INTEGRATION.md](EINVOICE-INTEGRATION.md).

## Feste Regeln

1. **Beträge, Steuern und Gültigkeit kommen vom Plugin.** Summen rechnet `GFM ( "EInvoice.Complete" ; modell )`, die Prüfung macht `GFM ( "EInvoice.Check" ; … )`. Schreibe keine eigenen Steuer- oder Summenformeln, und lass keine KI über Beträge, Steuersätze oder „gültig/ungültig“ entscheiden. Ein Sprachmodell darf Befunde erklären und Korrekturen vorschlagen.
2. **Nur erfundene Daten.** Keine echten Firmen, Personen, IBANs oder Rechnungen in Datei, JSON oder Tests. Nichts an echte Systeme senden (kein Peppol-Netz, keine E-Mail).
3. **Ohne Netz und ohne Schlüssel lauffähig halten.** Jede Funktion außer „KI Assistent fragen“ muss ohne KI-Konto funktionieren.
4. **`.fmp12` nie als Binärdatei bearbeiten.** Änderungen nur mit dem `filemaker`-CLI (ADK) oder in FileMaker Pro. Scripts testen mit `adk script run`.
5. **Keine Zugangsdaten** in Dateien, Scripts oder Feldern. Das KI-Konto fragt „KI Konto einrichten“ im Dialog ab und speichert den Schlüssel nicht.

## Dateien

| Pfad | Zweck |
|---|---|
| `gFM_Core_ERechnung_Beispiel.fmp12` | die Datei; Konto `Admin` ohne Passwort |
| `daten/beispieldaten.json` | Stammdaten und Belege für „Beispieldaten anlegen“ |
| `zuordnungen/*.json` | Zuordnungsprofile, Schema `schemas/einvoice-mapping-profile.schema.json` |
| `tests/testfaelle.json` | Testfälle, Schema `schemas/einvoice-testcase.schema.json` |
| `musterrechnungen/` | KoSIT-Musterrechnungen (Apache 2.0), nicht verändern |
| `schemas/` | JSON-Schemata für Modell, Zuordnung, Profil, Prüfergebnis und Testfall |

## Aufbau der Datei

**Tabellen:** `Firma`, `Kunde`, `Rechnung`, `Position`, `Ausgabe` (erzeugte Dateien), `Eingang`, `EingangPosition`, `Zuordnung`, `Zuordnungsregel`, `Befund` (Prüfbefunde, Bezug `RE:<id>`, `EG:<id>` oder `ZU:<id>`), `Testfall` und `Einstellung` (ein Datensatz, globale Felder). Jede Tabelle hat `ID` und die Felder `recCreate…`/`recModify…`.

**Scriptordner:** *Hilfsscripts*, *Ausgang*, *Eingang*, *Zuordnung*, *Testcenter*, *Beispieldaten*, *KI-Werkzeuge (optional)*, *Trigger*, *Bedienung*.

**Layouts:** Die Bedienung liegt im Ordner *Bedienung*. Die Scripts arbeiten auf `_Kontext <Tabelle>` im Ordner *Entwicklung*; dorthin springt „Datensatz aufrufen“ mit `{"tabelle","id"}`.

**Custom Functions:** `EInv_*` sind Hilfsfunktionen (Ergebnis, Fehler, HTML, Zahlen und Datum). `KI_ERechnung_*` sind die KI-Werkzeuge, `KI_Werkzeugdefinitionen` liefert ihre Definitionen.

## Konventionen

- **Kopfkommentar** in jedem Script: `Purpose:`, `Context:`, `Parameters:`, `Returns:`.
- **Parameter** sind JSON-Objekte, auch ohne Angaben: dann `{}` übergeben. **Ergebnis** ist immer `EInv_Ergebnis ( errorCode ; message ; data )` = `{"errorCode", "message", "data"}`. Prüfe `errorCode`; 0 heißt gelungen, auch wenn eine Prüfung Befunde hat.
- **Nach jedem `GFM`-Aufruf:** `If [ not IsEmpty ( EInv_Fehlercode ( $x ) ) ] Exit Script [ EInv_FehlerErgebnis ( $x ; "Schritt" ) ]`.
- **Fehlercodes:**

  | Code | Bedeutung |
  |---|---|
  | 5001 | Parameter |
  | 5002 | nicht gefunden |
  | 5003 | Zuordnung |
  | 5004 | ungültig |
  | 5005 | Dublette |
  | 5006 | Profil nur Ansicht |
  | 5007 | Test fehlgeschlagen |
  | 5010 | KI |
  | 5900 | Plugin-Fehler ohne Nummer |
  | sonst | `gfmError.num` des Plugins bzw. FileMaker-Fehler |

- **Dialoge** nur in Scripts, deren Name mit `UI ` beginnt. Alle anderen müssen still laufen.
- **Trigger** abschalten mit `$$SCRIPT_TRIGGERS_OFF = 1`; vorher sichern und danach zurücksetzen.
- **Namen** folgen der universellen FileMaker-Baseline (ADK-Standards, kein Pack): Tabellen im Singular, Fremdschlüssel `ID_<Tabelle>`, Tabellenauftreten `<Kontext>_<Tabelle>`.

## Scripts aufrufen und prüfen

FileMaker Pro muss die Datei geöffnet haben.

```bash
adk script run --file gFM_Core_ERechnung_Beispiel --parameter '{}' "Alle Testfaelle ausfuehren"
```

```bash
adk script run --file gFM_Core_ERechnung_Beispiel --parameter '{"rechnungNummer":"RE-2026-1001"}' "Trockenlauf"
```

```bash
adk script run --file gFM_Core_ERechnung_Beispiel --parameter '{"rechnungNummer":"RE-2026-1002","format":"xrechnung-cii"}' "Modell bauen"
```

| Script | Parameter | ändert Daten? |
|---|---|---|
| Modell bauen | `{"rechnungId"\|"rechnungNummer", "format"?, "zuordnungId"?}` | nein |
| Rechnung pruefen | wie oben, `"schema"?`, `"modell"?` | Prüfergebnis an der Rechnung, Befunde |
| Trockenlauf | `{"rechnungNummer", "formate"?}` | nein (nur globales Feld) |
| E-Rechnung erzeugen | wie Modell bauen, `"pdf"?` | neuer Datensatz in Ausgabe |
| Alle Formate erzeugen | `{"rechnungNummer", "pdfFormate"?}` | Ausgaben |
| E-Rechnung empfangen | `{"pfad"}` oder `{"text","dateiname"}`, `"dubletteErlauben"?` | neuer Eingang mit Positionen |
| Ausgaben empfangen | `{"rechnungId"}` | Eingänge (Gegenprobe) |
| Zuordnung pruefen | `{"zuordnungId", "rechnungId"?, "format"?}` | nur Vorschau, Status und Befunde des Profils |
| Zuordnung importieren / exportieren | `{"json"\|"pfad"}` / `{"zuordnungId","pfad"?}` | Profil / nein |
| Alle Testfaelle ausfuehren | `{"gruppe"?}` | Ergebnisse in Testfall |
| Beispieldaten anlegen | `{"ordner"?}` | **ersetzt alle Daten** |

**Fertig heißt:** „Alle Testfaelle ausfuehren“ liefert `errorCode 0` mit 45 von 45, und „Trockenlauf“ für RE-2026-1001 meldet 12 von 12 Formaten gültig. Hast du Testfälle ergänzt, ändert sich die Zahl entsprechend.

## Erweitern

- **Neues Feld in die E-Rechnung:** Regel im Profil ergänzen (Layout *Zuordnung* oder JSON plus „Zuordnung importieren“). Den Modellpfad liefert `GFM ( "EInvoice.Explain" ; "BT-…" )`. Danach „Zuordnung pruefen“ und das Testcenter.
- **Neue Belegart:** Code in `typeCode` der Zuordnung, ggf. eigenes Profil und Einstellung, dazu ein Testfall der Gruppe „Eigene Belege“.
- **Neuer Testfall:** Eintrag in `tests/testfaelle.json` nach dem Schema, dann „Testfaelle importieren“.
- **In eine andere Lösung übertragen:** siehe [EINVOICE-INTEGRATION.md](EINVOICE-INTEGRATION.md#11-checkliste-für-die-eigene-lösung). Übernimm die Abläufe; die Regeltabelle ist optional.

## Stolperfallen

- **Gebietsschema:** Zahlen für JSON mit `JSONNumber` setzen, nicht mit `JSONRaw` – in einer deutschen Datei wird sonst `0,01` daraus. Ein leeres Feld als `JSONNumber` ergibt `0`. Leere IDs vorher abfangen.
- **`EInvoice.Map` braucht den Datensatzkontext.** Erst „Datensatz aufrufen“, dann `Map`.
- **`Check` mit `{"schema":true}`** prüft das XML-Schema nur, wenn keine Regelfehler vorliegen.
- **Formaterkennung:** `cii` wird beim Empfang als `zugferd-en16931` erkannt, `zugferd-xrechnung` als `xrechnung-cii` (die XML ist gleich).
- **MINIMUM und BASIC WL** haben keine Positionen. Beim Empfang meldet die EN-16931-Prüfung dazu Befunde; das ist bekannt und kein Fehler der Datei.
- **`filemaker`-CLI:** Ist die Datei in FileMaker Pro geöffnet, scheitert das Öffnen über den Pfad mit DBError 803 – vorher das Fenster schließen oder `fmnet://` nutzen. In Werten für `update:script` lehnt der Formel-Parser `//`-Kommentare innerhalb von `Let`/`Case` ab.
- **Leerer Parameter:** Ohne `--parameter` ist `Get ( ScriptParameter )` leer und kein JSON; `JSONGetElement` liefert dann einen Fehlertext statt eines leeren Werts. „Alle Testfaelle ausfuehren“ meldet so 5002 „Keine Testfälle gefunden.“ – immer mindestens `{}` übergeben.
- **ADK nach dem Öffnen:** Der erste Script-Aufruf nach dem Öffnen kann mit HTTP 408 enden, solange der Zugriffsdialog von FileMaker Pro offen ist; nach dem Erlauben erneut versuchen. Die Datei enthält absichtlich keine ADK-Komponenten (`ADK_probe` fehlt).
- **Gehostete Datei:** `EInv_DateiOrdner` liefert keinen lokalen Ordner – Pfade als Parameter übergeben.
