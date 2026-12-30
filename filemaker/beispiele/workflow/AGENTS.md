# AGENTS.md – gFM Workflow Studio

Hinweise für KI-Entwicklungsagenten, die Workflows schreiben, das Studio ändern oder das Modul in eine andere FileMaker-Lösung einbauen. Für Menschen: [README.md](README.md). Referenz auf Englisch: `docs/gFM-Core-Function-Reference-en.md` im Repository `gofilemaker/gfm-core-plugin`, sonst die [Dokumentation](https://gofilemaker.de/plugins/gfm-core/dokumentation/).

## Feste Regeln

1. **Nichts freigeben, was niemand gesehen hat.** Workflows aus einem Import oder mit `agent.generatedBy` brauchen zur Freigabe die Prüfsumme aus `Workflow.Preview`. Diese Prüfsumme holt der Agent nicht, um selbst freizugeben, sondern zeigt den Ablauf und die Wirkungen dem Menschen und wartet auf dessen Entscheidung.
2. **`agent.generatedBy` setzen,** wenn ein Agent die Definition geschrieben hat. Danach richtet sich die Freigabestufe.
3. **Wirkungen ehrlich angeben.** Bei Fremdplugins gehört in `effects`, was deren Dokumentation sagt. Ist es unklar, die Angabe weglassen: Dann verlangt die Freigabe ausdrücklich `undeclared`.
4. **Erst prüfen, dann testen, dann freigeben:** `Workflow.Validate` → `Workflow.Test` → Mensch → `Workflow.Release`. Im Test `allowEffects` nur auf Wunsch des Menschen setzen.
5. **Keine Geheimnisse in Definitionen.** Kennwörter und Schlüssel kommen als Parameter herein, nie als fester Wert.
6. **`.fmp12` nie als Binärdatei bearbeiten.** Änderungen nur in FileMaker Pro oder mit dem `filemaker`-CLI (ADK) an einer Kopie.

## Eine Definition schreiben

```json
{
  "format": "gfm-workflow", "schemaVersion": "1.0",
  "name": "Custom.Text.Initials", "title": "Initials", "version": "1.0.0",
  "description": "Returns the initials of a first and last name.",
  "parameters": [ {"name": "first", "type": "text"}, {"name": "last", "type": "text"} ],
  "steps": [ {"id": "initials", "calculate": "Upper ( Left ( {params.first} ; 1 ) & Left ( {params.last} ; 1 ) )", "type": "text"} ],
  "return": {"value": {"ref": "steps.initials"}, "type": "text"}
}
```

- `GFM ( "Workflow.Schema" )` liefert das JSON-Schema, `GFM ( "Workflow.Functions" ; "filemaker" )` die erlaubten Funktionen eines Anbieters mit Signatur und Wirkung.
- `GFM ( "Workflow.Plugins" )` sagt, was auf diesem Rechner installiert ist. Nur MBS nennt seine Funktionen selbst; bei allen anderen Plugins kommt der Name aus deren Dokumentation.
- Einen `call` einer Formel vorziehen, wenn beides geht: Argumente behalten ihren Typ, und die Fehlermeldung nennt den Schritt.
- `GFM ( "Workflow.ToolSchema" ; "Custom.Text.Initials" ; "mcp" )` beschreibt einen Workflow als Werkzeug. Der Aufruf läuft danach über `GFM ( "Workflow.Execute" ; name ; parameterAlsJSON )`.

## Aufbau der Datei

**Tabellen:** `Studio` (ein Datensatz, globale Felder für die Bedienung), `gFM_Workflow` (Ablage der Datei, vom Plugin gelesen und geschrieben), `Zeile` (feste Zeilen; ihre Felder lesen aus JSON in globalen Variablen und füllen so alle Listen).

**Zustand:** `$$WFS_DEF` ist die Definition im Editor, `$$WFS_ENTWURF` der Griff des Entwurfs im Plugin. Jede Änderung geht durch `Workflow.AddStep`, `Workflow.UpdateStep` usw., danach lädt „wfs.Editor laden ( felder )“ die Listen neu. Das Studio rechnet nichts selbst nach, was das Plugin schon weiß.

**Texte:** Layouts zeigen `<<$$WFS_T_…>>`. „wfs.Texte laden“ setzt diese Variablen aus `wfs_Texte_de` usw. gFM Core meldet Fehler auf Deutsch; `wfs_Meldung ( fehler )` übersetzt sie über den Code.
