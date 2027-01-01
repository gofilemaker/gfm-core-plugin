# Workflow-Pack „Web und Schnittstellen“

Zehn fertige Funktionen für Webdienste und Server: JSON abrufen und senden, Seiten sammeln, Zugangstoken holen, Anfragen signieren, Dateien per SFTP übertragen, Links prüfen, Feeds lesen und Nachrichten an Teams oder Slack senden. Fehler kommen als Klartext statt als Nummer. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made web functions for FileMaker: call REST services with retry and readable errors, collect paged results, fetch OAuth tokens, sign requests with HMAC, transfer files by SFTP with checksum verification, check links, read feeds and post to Teams, Slack and others. Nine need the free BaseElements plug-in, one needs the MBS plug-in. Open the English library `gFM-Workflow-Pack-web-api-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows |
| BaseElements | für alle außer `DownloadSFTPFolder`, ab 5.0.0, kostenlos |
| MBS | nur für `DownloadSFTPFolder`, ab 10.5, mit Lizenz |

Sie brauchen nur die Plugins der Workflows, die Sie verwenden. Fehlt eines, sagt das der Workflow beim Aufruf. Die übrigen laufen trotzdem.

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-web-api-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **Web und Schnittstellen**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben, `GetJSON` und `PostJSON` zuerst.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.Web.…" ; … )` | Ergebnis |
|---|---|
| `GetJSON` ; Adresse ; *Kopfzeilen* ; *Versuche* ; *Sekunden* ; *http erlauben* | geprüfte Antwort als JSON; wiederholt bei einer Störung nach kurzer Pause |
| `PostJSON` ; Adresse ; JSON ; *Kopfzeilen* ; *Methode* ; *Sekunden* ; *http erlauben* | Antwort als JSON; POST, PUT oder PATCH, auch als Formular |
| `AllPages` ; Adresse ; *Pfad zur Liste* ; *Pfad zur nächsten Seite* ; *Parameter* ; *erste Nummer* ; *Kopfzeilen* ; *höchstens* ; … | alle Treffer in einer Liste |
| `OAuthToken` ; Adresse ; Kennung ; Geheimnis ; *Rechte* ; *Basic* ; *weitere Felder* ; … | `token`, fertige Kopfzeile in `header`, Ablauf in `validUntil` und `serial` |
| `SignedRequest` ; Adresse ; JSON ; Schlüssel ; *Kopfzeilen* ; *Vorlage* ; *Verfahren* ; *Schreibweise* ; *Methode* ; … | Antwort auf die mit HMAC unterschriebene Anfrage |
| `UploadSFTP` ; Datei ; Ordner auf dem Server ; Benutzer ; Passwort ; *Name* ; *Fingerabdruck* ; *ersetzen* ; … | Name, Größe und Prüfsumme, nachdem die Datei zur Kontrolle zurückgelesen wurde |
| `DownloadSFTPFolder` ; Ordner auf dem Server ; Benutzer ; Passwort ; Zielordner ; *bekannte Dateien* ; *Endung* ; *Fingerabdruck* ; … | Liste der neu geladenen Dateien |
| `CheckLinks` ; Adressen ; *Sekunden* | je Adresse: erreichbar, umgeleitet, gesperrt oder tot |
| `ReadFeed` ; Adresse ; *höchstens* ; *Sekunden* ; *http erlauben* | Titel, Datum, Link und Kurztext je Meldung |
| `NotifyChat` ; Webhook ; Text ; *Titel* ; *Link* ; *Beschriftung* ; *Dienst* | Bestätigung |

*Kursiv* = darf fehlen. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Anmelden und Daten holen:

```
Variable setzen [ $t ; GFM ( "Custom.Web.OAuthToken" ; "https://login.example.com/oauth/token" ; $kennung ; $geheimnis ) ]
Variable setzen [ $kopf ; JSONSetElement ( "{}" ; "Authorization" ; JSONGetElement ( $t ; "header" ) ; JSONString ) ]
Variable setzen [ $artikel ; GFM ( "Custom.Web.AllPages" ; "https://api.example.com/v1/artikel" ; "data" ; "links.next" ; "" ; "" ; $kopf ) ]
```

Meldet ein Workflow einen Fehler, steht er als `gfmError` im Ergebnis, mit Grund und der Meldung des Servers, z. B. „api.example.com: Der Server lehnt die Angaben ab. (HTTP 422) – Feld PLZ fehlt“.

## Ausprobieren

`CheckLinks` und `ReadFeed` gehen sofort, mit Ihrer eigenen Website. Für die übrigen brauchen Sie die Zugangsdaten des Dienstes. Der **Probelauf** im Studio sendet nichts und lädt nichts hoch.

Im Ordner [`beispieldaten`](beispieldaten) liegt `feed.xml`, ein erfundener Feed zum Ablegen auf einem eigenen Webserver.

## Gut zu wissen

- **Zertifikate werden geprüft.** BaseElements und MBS tun das von sich aus nicht; die Workflows schalten es ein. Adressen ohne `https://` lehnen sie ab. Ausnahmen sind Server auf demselben Rechner und **http erlauben** für Testserver.
- **SFTP-Server wiedererkennen:** Ohne Fingerabdruck prüft der Workflow nicht, ob es wirklich Ihr Server ist. Den Fingerabdruck zeigt im Terminal `ssh-keyscan server.example.com | ssh-keygen -lf - -E md5`. Nehmen Sie die Zeile mit `ECDSA`, ohne `MD5:` und ohne Doppelpunkte, und vergleichen Sie ihn mit der Angabe Ihres Anbieters.
- **SFTP-Pfade** beginnen ganz oben auf dem Server: `sftp://server.example.com/home/muster/eingang/`. Mit `/~/` beginnt der Pfad im Ordner des Benutzers: `sftp://server.example.com/~/eingang/`.
- **Senden ohne Wiederholung:** `PostJSON`, `SignedRequest` und `NotifyChat` versuchen es nur einmal, damit nichts doppelt ankommt. Nach einer Zeitüberschreitung sagt die Meldung, dass unklar ist, ob die Daten angekommen sind.
- **Kennwörter, Token und Schlüssel** übergeben Sie als Parameter. Sie gelangen weder in den Workflow noch in Meldungen oder das Ablaufprotokoll.
- **Umleitungen:** `GetJSON` und `PostJSON` folgen ihnen nicht, damit Ihre Anmeldung nicht an einen fremden Server geht. Die neue Adresse steht in der Meldung. `AllPages` bleibt aus demselben Grund auf dem Server der ersten Seite.
- **Teams:** Adressen aus „Workflows“ (Power Automate) und die älteren Webhooks erkennt `NotifyChat` an der Adresse. Bei einer eigenen Adresse den Dienst angeben.
- **BaseElements im deutschen FileMaker** hat andere Funktionsnamen als im englischen. Die Workflows kennen beide, deshalb steht mancher Aufruf zweimal im Ablauf.
- Das Pack braucht MBS und BaseElements nicht gleichzeitig und lädt keine weitere Software nach.

Geprüft mit gFM Core 0.20.1 und BaseElements 5.0.0 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch, gegen eigene Testserver. Unter Windows 10 mit gFM Core 0.20.2 in FileMaker Pro 21 auf Deutsch und Englisch. `DownloadSFTPFolder` lief unter macOS nur in FileMaker 26 mit MBS 14.4, unter Windows mit MBS 14.3. SFTP ist gegen einen OpenSSH-Server geprüft, `NotifyChat` nur gegen die dokumentierten Formate der Dienste, nicht gegen die Dienste selbst. Unter Linux ist das Pack noch nicht getestet.
