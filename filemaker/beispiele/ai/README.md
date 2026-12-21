# Lokale KI mit gFM Core – Beispieldatei

`gFM_Core_AI_Beispiel.fmp12` zeigt auf einer Seite zwei Wege zu lokalen KI-Modellen, nebeneinander und mit denselben Daten:

- **Plugin-Modul AI:** `GFM ( "AI.…" ; … )` spricht direkt mit **Ollama** oder mit der lokalen API des **Schall AI Local Connector**. Dazu gehören Chat, strukturierte JSON-Ausgabe, Bildanalyse, Embeddings, semantische Suche, Script-Werkzeuge sowie Hintergrundaufträge mit Streaming, Fortschritt, Stapeln und Abbruch.
- **Native KI-Scriptschritte von FileMaker:** „KI-Konto konfigurieren“, „Antwort von Modell generieren“ (auch gestreamt und, ab FileMaker 26, agentisch mit Werkzeug), „Einbettung in Ergebnismenge einfügen“ und „Semantische Suche durchführen“. Als Anbieter dient Ollama oder der Connector, eingetragen als **benutzerdefinierter, OpenAI-kompatibler Anbieter**.

Alles bleibt auf dem eigenen Rechner bzw. im eigenen Netz. Es gibt **keine Cloud-Weiterleitung**, Cloud-Modelle werden abgewiesen. Alle Daten sind erfunden.

> *English summary:* A small FileMaker file that calls local AI models in two ways side by side: through the free, open-source **AI** module of the gFM Core plug-in (chat, JSON output, vision, embeddings, semantic search, script tools, background jobs with streaming, batches and cancel), and through FileMaker's own AI script steps with Ollama or the Schall AI Local Connector configured as a custom, OpenAI-compatible provider. Everything stays local; cloud models are refused. UI and docs are in German.

## Voraussetzungen

| | |
|---|---|
| gFM Core | **0.18.0 oder neuer** mit der AI Engine (`gfm-ai-engine`). Das Modul AI ist kostenlos und braucht keine Lizenz. |
| FileMaker Pro | Plugin-Teil ab 19 (getestet wird mit 26.1.2). Native Schritte: „KI-Konto konfigurieren“, Embeddings und semantische Suche ab **21.0**, „Antwort von Modell generieren“ ab **22.0**, im agentischen Modus mit Werkzeugen ab **26** |
| KI-Rechner | **Ollama** (`http://127.0.0.1:11434`) oder der **Schall AI Local Connector** mit eingeschalteter lokaler API (`http://127.0.0.1:57210`, Schlüssel `sac_lk_…`) |
| Modelle | ein Sprachmodell (für Werkzeuge mit der Fähigkeit *tools*, z. B. `gemma4`, `qwen4`), für Bilder ein Modell mit *vision*, für Embeddings ein Embedding-Modell (z. B. `embeddinggemma`) |
| Konto | `Admin` ohne Passwort (Beispieldatei). Für den eigenen Einsatz ein Passwort vergeben. |

## Schnellstart

1. gFM Core installieren und FileMaker Pro neu starten.
2. `gFM_Core_AI_Beispiel.fmp12` öffnen und **Beispieldaten anlegen** klicken. Das legt sechs erfundene Notizen an, dazu einen Beispiel-Prompt, ein JSON-Schema und ein kleines Testbild.
3. **Verbindung** wählen:
   - `ollama`: keine weiteren Angaben nötig.
   - `connector`: **API-Schlüssel eingeben**. Den Schlüssel legt man im Connector unter *Lokale API* an. Er gilt nur für die laufende Sitzung (`$$AI_API_KEY`) und wird nirgends gespeichert.
4. **Status prüfen**, dann **Modelle anzeigen**. Das zweite Script trägt in leere Modellfelder das erste passende lokale Modell ein.
5. Plugin-Teil ausprobieren: **Chat senden**, **JSON erzeugen**, **Bild analysieren**, **Embeddings berechnen** → **Semantisch suchen**, **Antwort streamen**, **Chat mit Werkzeug**, **Stapel parallel**.
6. Nativer Teil: erst **KI-Konto konfigurieren**, dann **Antwort generieren**, **Antwort streamen**, **Agent mit Werkzeug** (ab FileMaker 26 und nur mit dem Connector, siehe unten), **Embeddings einfügen** → **Semantisch suchen**.

Jeder Aufruf landet im Layout **Anfragen**: Art, Weg (Plugin oder nativ), Modell, Antwort oder Fehler, Dauer.

## Was die Scripts zeigen

| Ordner | Script | Aufruf |
|---|---|---|
| Einrichtung | Verbindung herstellen | `AI.Connect` aus den Einstellungen; das Ergebnis enthält `nativeEndpoint` für den nativen Weg |
| | API-Schlüssel eingeben | Schlüssel nur in `$$AI_API_KEY` |
| | Natives KI-Konto konfigurieren | „KI-Konto konfigurieren“: Anbieter *Benutzerdefiniert*, Endpunkt `…/v1/` |
| | Beispieldaten anlegen | setzt die Datei zurück |
| | Einstellungen setzen ( einstellungen ) | setzt Verbindungsart, Adresse, Konto und Modelle aus einem JSON-Objekt, für automatische Läufe mit `adk script run` |
| Plugin GFM AI | Status prüfen | `AI.Status`, `AI.Hosts`, `AI.Engine` |
| | Modelle anzeigen | `AI.Models` mit `details` (Fähigkeiten, Kontextlänge, geladen, Cloud) |
| | Chat senden | `AI.Chat` mit Systemanweisung |
| | JSON erzeugen | `AI.JSON` mit JSON-Schema, geprüft, mit Korrekturrunde |
| | Bild analysieren | `AI.Vision` (Container wird verkleinert) |
| | Embeddings berechnen / Semantisch suchen | `AI.Embed` und `AI.Similarity` |
| | Antwort streamen | `AI.Start` + `AI.Job` (OnTimer) + `onDone` |
| | Chat mit Werkzeug starten | `AI.AllowScripts` + Script-Werkzeug + `AI.ToolResult` |
| | Stapel parallel starten | `AI.StartBatch` mit `parallel: 3` |
| | Auftrag abbrechen | `AI.Cancel` |
| Nativ FileMaker | Nativ Antwort generieren / streamen | „Antwort von Modell generieren“, auch mit *Streamen* |
| | Nativ Agent mit Werkzeug | agentischer Modus mit der Custom Function `Werkzeug_NotizenSuchen` als Werkzeug; andere Werkzeugdefinitionen im Parameter `werkzeuge` |
| | Nativ Embeddings einfügen / semantisch suchen | „Einbettung in Ergebnismenge einfügen“, „Semantische Suche durchführen“ |

Alle Scripts haben einen Kopfkommentar (`Purpose`, `Context`, `Parameters`, `Returns`). Parameter sind JSON-Objekte, ohne Angaben `{}`. Das Ergebnis ist immer `AI_Ergebnis ( errorCode ; message ; data )` = `{"errorCode","message","data"}`. Bei Plugin-Fehlern ist `errorCode` die Nummer aus `gfmError` (14001–14099), bei nativen Schritten `Get ( LastError )`.

## Der Connector als KI-Anbieter in FileMaker

Die lokale API des Connectors (`local_api_v1`) ist OpenAI-kompatibel. Sie bietet `/v1/models`, `/v1/chat/completions` (auch gestreamt und mit Werkzeugaufrufen), `/v1/responses` und `/v1/embeddings`. Damit funktioniert sie direkt in „KI-Konto konfigurieren“:

```
KI-Konto konfigurieren [ Kontoname: "lokal" ; Modellanbieter: Benutzerdefiniert ;
    Endpunkt: "http://127.0.0.1:57210/v1/" ; API-Schlüssel: $$AI_API_KEY ]
```

Für Ollama lautet der Endpunkt `http://127.0.0.1:11434/v1/`. FileMaker verlangt einen nicht leeren Schlüssel, Ollama prüft ihn aber nicht; die Datei setzt dafür `"ollama"`.

Agentische Werkzeugrunden („Antwort von Modell generieren“ mit *Agentischer Modus*) führt FileMaker selbst aus. Freigegeben ist der agentische Modus ab FileMaker 26; unter älteren Versionen beendet sich „Nativ Agent mit Werkzeug“ mit Fehler 13 und einem Hinweis. Der Connector reicht dabei nur die Werkzeugdefinitionen und Werkzeugaufrufe weiter und ruft selbst nichts auf. FileMaker Pro 26.1.2 liest den Werkzeugaufruf des Modells aus den Feldern `name` und `parameters` der Antwort. Der Connector ergänzt sie, Ollama `/v1/` liefert sie nicht. Mit Ollama direkt endet „Nativ Agent mit Werkzeug“ deshalb mit FileMaker-Fehler 882, und die Datei weist auf den Connector hin. Antworten ohne Werkzeuge und Streaming laufen auch mit Ollama direkt.

## Sicherheit

- **Netzwerkrichtlinie:** Ohne `ai-policy.json` erreicht die AI Engine nur diesen Rechner (Loopback). KI-Rechner im eigenen Netz brauchen `"mode": "lan"`, alle anderen einen Eintrag in `allowHosts`. Alternativ erreicht man sie über den Connector, der seine gekoppelten Rechner selbst verwaltet.
- **Keine Cloud:** Modelle mit Cloud-Kennung (`…-cloud`, `:cloud`) lehnen Plugin und Connector ab (`AI_POLICY`).
- **Script-Werkzeuge:** Ein Modell darf nur Scripts aufrufen, die vorher mit `GFM ( "AI.AllowScripts" ; … )` ausdrücklich freigegeben wurden. Das Script bekommt `{job, callId, name, arguments}` und antwortet mit `AI.ToolResult`.
- **Schlüssel:** Der Connector-Schlüssel steht nur in einer globalen Variable. Er kommt nicht in Felder, Scripts oder Protokolle.
- **Erweitertes Zugriffsrecht `fmplugin`:** `onDone` und Script-Werkzeuge starten Scripts aus dem Plugin heraus. Dafür ist `fmplugin` in der Beispieldatei für *[Voller Zugriff]* aktiviert. Wer die Scripts in eine eigene Lösung übernimmt, aktiviert es dort für die Berechtigungen, die sie brauchen. Sonst lehnt FileMaker die Rückrufe mit Fehler 825 ab (vermerkt in `gfm-core.log`).
- **FileMaker Server:** Die Plugin-Aufrufe laufen auch serverseitig. `onDone` und Script-Werkzeuge sind dort gesperrt (`NotSupportedOnServer`), weil sie Scripts im Client starten. Auf dem Server fragt man stattdessen mit `AI.Job` bzw. `AI.Wait` ab.

## Inhalt der Datei

| | |
|---|---|
| Tabellen | `Einstellung` (ein Datensatz, globale Felder für die Bedienung), `Notiz` (Titel, Inhalt, Embedding als JSON, natives Embedding als Container, Ähnlichkeit), `Anfrage` (Protokoll) |
| Layouts | **KI Beispiel** (Start), **Notizen**, **Anfragen**; die Scripts arbeiten auf `_Kontext <Tabelle>` (Ordner *Entwicklung*) |
| Thema | **gFM Core** (Farben von gofilemaker.de) mit eigenen Stilen `gFM …` für Karten, Abschnitte, Beschriftungen und Schaltflächen; Standardthema der Datei, neue Layouts bekommen es automatisch |
| Custom Functions | `AI_*` (Ergebnis, Fehler, Einstellung, erstes passendes Modell), `Werkzeug_*` (Werkzeug und seine Definitionen für Plugin und nativen Weg) |

Die Funktionsreferenz des Moduls steht in [`docs/referenz/de/AI.md`](../../../docs/referenz/de/AI.md).
