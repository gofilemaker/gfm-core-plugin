# AGENTS.md – KI-Beispieldatei von gFM Core

Hinweise für KI-Entwicklungsagenten, die mit dieser Beispieldatei arbeiten oder lokale KI nach ihrem Muster in eine andere FileMaker-Lösung einbauen. Für Menschen: [README.md](README.md). Funktionsreferenz: [`docs/referenz/de/AI.md`](../../../docs/referenz/de/AI.md).

## Feste Regeln

1. **Nur lokale KI.** Ziele sind Ollama oder der Schall AI Local Connector auf diesem Rechner bzw. im eigenen Netz. Keine Cloud-Anbieter eintragen, `allowCloudModels` nicht setzen, `ai-policy.json` nicht aufweiten, um Ziele im Internet zu erreichen.
2. **Kein Schlüssel in der Datei.** Der Connector-Schlüssel steht nur in `$$AI_API_KEY`, gesetzt allein durch „API-Schlüssel eingeben“. Nie in Felder, Scriptschritte, Kommentare, Protokolle oder Testdaten schreiben.
3. **Script-Werkzeuge nur mit Freigabe.** Ein Script darf nur Werkzeug sein, wenn es dafür gebaut ist (Parameter `{job, callId, name, arguments}`, Antwort mit `AI.ToolResult`, auch bei Fehlern) und vorher mit `GFM ( "AI.AllowScripts" ; … )` freigegeben wird. Die Argumente kommen vom Modell: prüfen wie Benutzereingaben, keine Löschungen oder Versand über Werkzeuge.
4. **Nur erfundene Daten.** Notizen, Prompts und Bilder sind synthetisch. Keine echten Personen, Firmen oder Geschäftsdaten.
5. **`.fmp12` nie als Binärdatei bearbeiten.** Änderungen nur mit dem `filemaker`-CLI (ADK) oder in FileMaker Pro. Scripts testen mit `adk script run`.

## Aufbau

**Tabellen:** `Einstellung` (ein Datensatz; globale Felder `*_global` für die Bedienung), `Notiz` (Titel, Inhalt, `Embedding` als JSON-Text vom Plugin, `EmbeddingNativ` als Container von „Einbettung in Ergebnismenge einfügen“, `Aehnlichkeit`), `Anfrage` (Protokoll jedes Aufrufs: `Art`, `Weg` = `plugin` oder `nativ`, `Modell`, `Prompt`, `Antwort`, `Ergebnis`, `Fehler`, `Auftrag`, `Nummer`, `Status`, `Dauer_ms`). Jede Tabelle hat `ID` und die Felder `recCreate…`/`recModify…`.

**Scriptordner:** *Einrichtung*, *Plugin GFM AI*, *Nativ FileMaker*, *Hilfsscripts*, *Trigger*. Das Script „Hinweise“ steht oben und wird nie ausgeführt.

**Layouts:** Bedienung auf **KI Beispiel**, **Notizen** und **Anfragen**, im Thema **gFM Core**. Neue Objekte bekommen dessen Stile (`gFM Karte`, `gFM Abschnitt`, `gFM Beschriftung`, `gFM Primär` für Plugin-Aufrufe, `gFM Nativ` für native Schritte, `gFM Sekundär`, `gFM Ausgabe`) statt lokaler Formatierung. Die Scripts arbeiten auf `_Kontext <Tabelle>` im Ordner *Entwicklung*. Einstellungen lesen sie mit `AI_Einstellung ( "Feld" )` (ExecuteSQL), damit sie aus jedem Kontext laufen.

**Custom Functions:** `AI_*` (Verbindungsname, Ergebnis, Fehlercode und Fehlertext, Einstellung, erstes passendes Modell, Auftragsstatus), `Werkzeug_*` (das Werkzeug `Werkzeug_NotizenSuchen` und seine Definitionen für den nativen Weg und für das Plugin).

## Konventionen

- **Kopfkommentar** in jedem Script: `Purpose:`, `Context:`, `Parameters:`, `Returns:`. Danach Allow User Abort aus, Fehlerprotokoll an.
- **Parameter** sind JSON-Objekte, ohne Angaben `{}`. **Ergebnis** ist immer `AI_Ergebnis ( errorCode ; message ; data )`.
- **Nach jedem `GFM`-Aufruf:** `If [ not IsEmpty ( AI_Fehlercode ( $x ) ) ]` → „Fehler anzeigen ( ergebnis ; schritt ; anfrage )“ und mit `AI_FehlerErgebnis` beenden. Plugin-Fehler haben die Nummern 14001–14099.
- **Nach jedem nativen KI-Schritt** `Get ( LastError )` und `Get ( LastErrorDetail )` in einem `Let` sichern und protokollieren.
- **Eigene Fehlernummern der Datei:** 10 = Angabe fehlt, 11 = abgebrochen, 12 = nicht erreichbar, 13 = in dieser FileMaker-Version nicht freigegeben (agentischer Modus vor FileMaker 26).
- **Hintergrundaufträge:** `AI.Start` mit `onDone` = „Auftrag beendet ( job ; state )“, Fortschritt über den Trigger „Trigger OnTimer Auftrag abfragen“ (Wrapper mit `$$SCRIPT_TRIGGERS_OFF`). Fertige Aufträge mit `AI.Release` freigeben.
- **Erweitertes Zugriffsrecht `fmplugin`** bleibt für *[Voller Zugriff]* aktiviert. Ohne es lehnt FileMaker `onDone` und Script-Werkzeuge mit Fehler 825 ab, zu sehen nur in `gfm-core.log`.
- **Werkzeuge im nativen Schritt** im OpenAI-Format (`Werkzeug_DefinitionenNativ`), freigegeben ab FileMaker 26. FileMaker liest den Werkzeugaufruf aus `name` und `parameters`, die nur der Connector ergänzt: Den agentischen Modus mit Werkzeugen gegen den Connector testen, nicht gegen Ollama direkt.

## Testen

```bash
"$HOME/Library/Application Support/ADK/bin/adk" script run --file gFM_Core_AI_Beispiel "Beispieldaten anlegen" --parameter '{}'
```

Danach „Status prüfen“ und „Modelle anzeigen“, dann die Scripts der Ordner *Plugin GFM AI* und *Nativ FileMaker*. Lange Aufrufe dauern länger als die 60 Sekunden, die `adk script run` wartet. Ihr Ergebnis steht dann in `Anfrage`.

Für den Connector ohne Desktop-App gibt es im Connector-Projekt das Beispiel `local_api_fixture` (Wegwerfschlüssel nur im Speicher). So lässt sich der ganze Ablauf ohne Dialog fahren:

```bash
ADK="$HOME/Library/Application Support/ADK/bin/adk"
"$ADK" script run --file gFM_Core_AI_Beispiel "Einstellungen setzen ( einstellungen )" --parameter '{"verbindungsart":"connector","url":"http://127.0.0.1:57210"}'
"$ADK" script run --file gFM_Core_AI_Beispiel "API-Schlüssel eingeben" --parameter "$(cat schluessel.json)"   # {"apiKey":"sac_lk_…"} aus der Ausgabe des Fixtures
"$ADK" script run --file gFM_Core_AI_Beispiel "Natives KI-Konto konfigurieren" --parameter '{}'
```

Den Schlüssel nie direkt in die Befehlszeile oder in eine versionierte Datei schreiben. „API-Schlüssel eingeben“ ohne `apiKey` öffnet einen Dialog und wartet auf die Bedienung. Zum Schluss mit „Einstellungen setzen“ (`{"verbindungsart":"ollama","url":"","modell":"","modellBild":"","modellEmbedding":""}`) und „Beispieldaten anlegen“ den Auslieferungszustand herstellen.
