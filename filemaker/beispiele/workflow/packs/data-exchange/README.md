# Workflow-Pack „Import und Export“

Zehn fertige Funktionen für den Datenaustausch: CSV und Excel lesen und schreiben, JSON in Tabellen übernehmen, Tabellen als JSON ausgeben, XML umsetzen und umformen, zwei Datenstände vergleichen und MySQL abgleichen. Excel muss dafür nicht installiert sein. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made data exchange functions for FileMaker: read and write CSV and Excel files, insert or update records from JSON, export tables as JSON, map and transform XML, compare two sets of data and sync from MySQL or MariaDB. Excel does not have to be installed. `ExportExcel` and `TransformXML` need the free BaseElements plug-in; `UpsertJSON` and `SyncMySQL` need gFM Core 0.20.3. The CSV defaults (semicolon, decimal comma) suit a German Excel: pass `,` and `.` for an English one. Open the English library `gFM-Workflow-Pack-data-exchange-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer, für `UpsertJSON` und `SyncMySQL` **0.20.3** |
| FileMaker Pro | ab 19, `ExportExcel` ab 19.5; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows 10 |
| BaseElements | nur für `ExportExcel` und `TransformXML`, ab 5.0.0, kostenlos |
| MySQL oder MariaDB | nur für `SyncMySQL`; läuft unter macOS und Linux, nicht unter Windows |

Fehlt etwas, sagt das der Workflow beim Aufruf. Die übrigen laufen trotzdem.

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-data-exchange-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Import und Export**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben, `UpsertJSON` vor `SyncMySQL`.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.Data.…" ; … )` | Ergebnis |
|---|---|
| `ReadCSV` ; CSV ; *Zahlenspalten* ; *Datumsspalten* ; *Dezimaltrenner* ; *Datumsfolge* ; *Trennzeichen* ; *Kopfzeile* ; *Zeichensatz* | Zeilen in `rows`; Werte, die keine Zahl oder kein Datum sind, in `problems` |
| `ExportCSV` ; Liste oder Abfrage ; *Spalten* ; *Name* ; *Trennzeichen* ; *Dezimaltrenner* ; *Datumsform* ; *Zeichensatz* ; *entschärfen* | CSV-Datei im Container |
| `ImportExcel` ; Excel-Datei ; *Blatt* ; *Kopfzeile* | Zeilen in `rows`, alle Blattnamen in `sheets` |
| `ExportExcel` ; Liste oder Abfrage ; *Spalten* ; *Name* ; *Blattname* | Excel-Datei im Container |
| `TableToJSON` ; Tabelle ; *Felder* ; *Bedingung* ; *Wert* ; *zweiter Wert* ; *Sortierung* ; *höchstens* ; *überspringen* | Zeilen in `rows`, Gesamtzahl in `total`, nächste Portion in `next` |
| `UpsertJSON` ; Liste ; Tabelle ; Schlüsselfeld ; *Zuordnung* ; *nur Vorschau* | `inserted`, `updated`, `unchanged`, `failed`, `open` und `problems` mit Grund |
| `XMLToJSON` ; XML ; Zuordnung ; *Zahlen* ; *Präfixe* | JSON nach Ihrer Zuordnung |
| `TransformXML` ; XML ; Stylesheet ; *Schema* | umgeformtes XML oder Text |
| `CompareSets` ; alte Liste ; neue Liste ; Schlüsselfeld ; *nicht vergleichen* | `added`, `changed` mit altem und neuem Wert, `removed` |
| `SyncMySQL` ; server@datenbank ; Benutzer ; Passwort ; Abfrage ; Tabelle ; Schlüsselfeld ; *Zuordnung* ; *Werte* ; *Verbindung* ; *nur Vorschau* | wie `UpsertJSON`, dazu `read` und `more` |

*Kursiv* = darf fehlen. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Excel-Datei einlesen und in eine Tabelle übernehmen:

```
Variable setzen [ $excel ; GFM ( "Custom.Data.ImportExcel" ; $pfad ; "Artikel" ) ]
Variable setzen [ $zeilen ; JSONGetElement ( $excel ; "rows" ) ]
Variable setzen [ $probe ; GFM ( "Custom.Data.UpsertJSON" ; $zeilen ; "Artikel" ; "Nummer" ; "nr=Nummer¶name=Bezeichnung¶preis=Preis" ; True ) ]
# Zahlen in $probe ansehen, dann dasselbe ohne das letzte „True“
```

Abfrage als Excel-Datei:

```
Feldwert setzen [ Export::Datei ; GFM ( "Custom.Data.ExportExcel" ; "SELECT Nummer, Datum, Betrag FROM Rechnungen" ; "Nummer¶Datum¶Betrag" ; "Rechnungen" ) ]
```

Meldet ein Workflow einen Fehler, steht er als `gfmError` im Ergebnis, mit Grund im Klartext.

## Ausprobieren

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Daten:

| Datei | für |
|---|---|
| `kunden.csv` | `ReadCSV`: alter Windows-Zeichensatz, Zeilenwechsel in einem Wert, eine falsche Zahl und ein unmögliches Datum |
| `artikel.xlsx` | `ImportExcel` |
| `artikel-alt.json`, `artikel-neu.json` | `CompareSets` |
| `bestellung.xml`, `bestellung.xslt`, `auftrag.xsd` | `XMLToJSON` und `TransformXML` |

Der **Probelauf** im Studio ändert keine Datensätze.

## Gut zu wissen

- **`UpsertJSON` schreibt in Ihre Tabelle.** Rufen Sie es zuerst mit **nur Vorschau** auf. Gelöscht wird nie. Weil der Workflow den Befehl `SQL.Execute` nutzt, der alles darf, zeigt **Import prüfen** auch „löschen“ an.
- **Die Änderungen laufen über SQL:** Scripttrigger greifen dabei nicht. Zeilen, die FileMaker ablehnt, etwa wegen einer Feldprüfung, stehen mit Grund in `problems`. Der Rest wird geschrieben. Es gibt kein Zurücknehmen für alle zusammen.
- **Große Mengen:** Listen bis 50.000 Zeilen, geschrieben werden je Aufruf bis zu 9.000. Der Rest steht als Zahl in `open`; rufen Sie den Workflow dann noch einmal mit derselben Liste auf. `SyncMySQL` holt je Aufruf bis zu 9.000 Zeilen und meldet mit `more`, dass es mehr gibt.
- **Ein einzelnes JSON-Objekt** als einzige Angabe liest die Workflow Engine als benannte Parameter. Übergeben Sie das ganze Ergebnis eines anderen Workflows, hängen Sie deshalb eine leere Angabe an: `GFM ( "Custom.Data.ExportCSV" ; $ergebnis ; "" )`.
- **CSV in Excel öffnen:** Die Vorgaben (Semikolon, Komma, UTF-8 mit Kennung) passen zu einem deutschen Excel. Für ein englisches nehmen Sie `,` und `.`. Texte, die mit `=` beginnen, rechnet Excel als Formel. Das ist bei fremden Daten ein Risiko. Mit **entschärfen** passiert das nicht.
- **CSV in UTF-16** („Unicode-Text“ aus Excel) liest `ReadCSV` nicht und sagt das. Speichern Sie die Datei als „CSV UTF-8“.
- **Excel lesen:** nur `.xlsx`. Die alten `.xls`-Dateien und geschützte Mappen gehen nicht. Bei Formeln zählt das zuletzt gespeicherte Ergebnis.
- **`TransformXML`** lehnt Stylesheets ab, die andere Dateien lesen oder schreiben wollen. Beide XML-Workflows lehnen Dateien mit einer DOCTYPE-Angabe ab, weil sie fremde Dateien nachladen kann.
- **MySQL:** Nur Abfragen mit SELECT oder WITH sind erlaubt. Ein Benutzer mit reinen Leserechten ist trotzdem die bessere Wahl. Für Server außerhalb Ihres Netzes `{"tls":"verify"}` als **Verbindung** angeben.

Geprüft mit gFM Core 0.20.3 und BaseElements 5.0.0 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch, `SyncMySQL` gegen einen MySQL-Server auf demselben Rechner. Unter Windows 10 in FileMaker Pro 21 auf Deutsch und Englisch; `SyncMySQL` meldet dort, dass es unter Windows nicht läuft. Die geschriebenen Excel-Dateien sind mit einem eigenen Prüfprogramm nachgelesen, aber nicht in Excel geöffnet. Unter Linux ist das Pack noch nicht getestet.
