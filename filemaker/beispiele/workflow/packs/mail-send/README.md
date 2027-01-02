# Workflow-Pack „E-Mail versenden“

Zehn fertige Funktionen für ausgehende E-Mails: aus Vorlagen, als Serie, mit Logo, als Termineinladung, als Entwurf, mit Ablage unter „Gesendet“, mit großen Dateien als Link oder mit geschützter PDF. Dazu eine Kontoprüfung und eine bereinigte Empfängerliste. Adressen und Anhänge werden geprüft, bevor etwas hinausgeht. Das Pack ist kostenlos und offen: Jeden Schritt können Sie im Workflow Studio ansehen und ändern.

> *English summary:* Ten ready-made e-mail functions for FileMaker: send from templates, mail merge with a log, branded HTML mail with logo, calendar invitations, drafts in the mailbox, filing under “Sent”, large files as links, password-protected PDFs, an account check and a recipient list cleaner. `LargeAttachment` needs the free BaseElements plug-in, `ProtectedPDF` needs the MBS plug-in with DynaPDF. Open the English library `gFM-Workflow-Pack-mail-send-en.json` with **Import …** in the gFM Workflow Studio 1.1, check what the workflows may do and choose **Import and release**. Names, IDs and steps are the same in all ten languages; only titles, descriptions, default texts and messages are translated.

## Voraussetzungen

| | |
|---|---|
| gFM Core | 0.20.0 oder neuer |
| FileMaker Pro | ab 19; getestet mit 19, 20, 21, 22 und 26 unter macOS und 21 unter Windows 10 |
| Mailkonto | SMTP zum Versenden; IMAP für `SendAndArchive`, `Draft` und `TestAccount` |
| BaseElements | nur für `LargeAttachment`, ab 5.0.0, kostenlos |
| MBS | nur für `ProtectedPDF`, ab 10.5, mit Lizenz und DynaPDF Lite |

Fehlt ein Plugin, sagt das der Workflow beim Aufruf. Die übrigen laufen trotzdem.

## Einspielen

1. Im gFM Workflow Studio ab Version 1.1 auf **Importieren …** klicken und die Datei Ihrer Sprache wählen, z. B. `gFM-Workflow-Pack-mail-send-de.json`.
2. Die Seite **Import prüfen** zeigt die Workflows, die Voraussetzungen und alles, was die Workflows zusammen dürfen. Ein Klick auf einen Workflow zeigt seine Schritte.
3. **Importieren und freigeben**, oder **Nur importieren** und später freigeben. Die Workflows liegen danach in der Bibliothek im Ordner **E-Mail versenden**.

Ohne Studio, direkt in Ihrer Lösung (Tabelle `gFM_Workflow` nötig, siehe [Beispieldatei](https://github.com/gofilemaker/gfm-core-plugin/blob/main/filemaker/beispiele/workflow/README.md)): `GFM ( "Workflow.Import" ; $json ; "solution" )`. Danach jeden Workflow mit `Workflow.Release` freigeben.

**Neue Fassung:** genauso einspielen. Unveränderte Workflows ersetzt das Studio. Selbst geänderte lässt es stehen, bis Sie in der Spalte **Aktion** „ersetzen“ oder „als Kopie“ wählen. Bis zur Freigabe läuft die alte Fassung weiter.

## Die Workflows

| Aufruf `GFM ( "Custom.Mail.…" ; … )` | Ergebnis |
|---|---|
| `SendTemplate` ; SMTP-Konto ; Absender ; Empfänger ; Betreff ; Text ; *Werte* ; *Anhänge* ; *Container* ; … | Nachrichten-ID, fertiger Betreff und Empfänger |
| `SendAndArchive` ; SMTP-Konto ; Nachricht ; *IMAP-Konto* ; *Postfachordner* ; *Ordner für die EML-Datei* | wie oben, dazu Ordner im Postfach und Pfad der EML-Datei |
| `Serial` ; SMTP-Konto ; Absender ; Empfängerliste ; Betreff ; Text ; *Anhänge* ; *Container* ; *schon versendet* ; … | `sent`, `failed`, `skipped`, `open` und ein Protokoll je Empfänger |
| `Draft` ; IMAP-Konto ; Absender ; Empfänger ; Betreff ; Text ; *Werte* ; *Anhänge* ; … | Entwurf im Postfach, mit Ordner und UID |
| `Invitation` ; SMTP-Konto ; Absender ; Teilnehmer ; Titel ; Beginn ; *Ende* ; *Ort* ; *Beschreibung* ; … | Nachrichten-ID und `uid`, die Kennung des Termins |
| `CleanRecipients` ; Adressen ; *gesperrte* | `text` mit den gültigen Adressen, `rejected` mit Grund |
| `LargeAttachment` ; SMTP-Konto ; Absender ; Empfänger ; Betreff ; Text ; Dateien ; Ordner auf dem Server ; Benutzer ; Passwort ; Web-Adresse ; *Grenze in MB* ; … | Nachrichten-ID, angehängte Dateien und Links |
| `Branded` ; SMTP-Konto ; Absender ; Empfänger ; Betreff ; Text ; *Logo* ; *Signatur* ; *Werte* ; *Schaltfläche* ; … | gestaltete Mail mit Textfassung |
| `ProtectedPDF` ; SMTP-Konto ; Absender ; Empfänger ; PDF ; Betreff ; *Text* ; *Kennwort* ; … | `password`, zum Mitteilen auf einem zweiten Weg |
| `TestAccount` ; SMTP-Konto ; eigene Adresse ; *IMAP-Konto* ; *Testmail senden* | je Prüfung ein Ergebnis mit Rat |

*Kursiv* = darf fehlen. Was jeder Parameter bedeutet, steht in Ihrer Sprache im Studio und in `Workflow.Info`.

Konto anlegen und eine Mail aus einer Vorlage senden:

```
Variable setzen [ $smtp ; JSONSetElement ( "{}" ; [ "host" ; "smtp.example.com" ; JSONString ] ; [ "security" ; "starttls" ; JSONString ] ; [ "user" ; Konto::Benutzer ; JSONString ] ; [ "password" ; Konto::Passwort ; JSONString ] ) ]
Variable setzen [ $daten ; JSONSetElement ( "{}" ; [ "name" ; Kunden::Name ; JSONString ] ; [ "offen" ; Kunden::Offen ; JSONNumber ] ) ]
Variable setzen [ $ergebnis ; GFM ( "Custom.Mail.SendTemplate" ; $smtp ; "Erika Muster <erika@muster.example>" ; Kunden::EMail ; "Ihr Konto" ; Vorlagen::Text ; $daten ) ]
```

Die Vorlage schreibt Platzhalter in doppelte geschweifte Klammern, z. B. `{{name}}` oder `{{offen | #,##0.00}}`. Alle Formate und Bedingungen stehen in der Online-Dokumentation bei `Text.Template`.

## Ausprobieren

Beginnen Sie mit `TestAccount`: Es prüft Ihr Konto, schickt auf Wunsch eine Testmail an Sie selbst und erklärt Fehler. `CleanRecipients` geht ohne Konto. Der **Probelauf** im Studio versendet nichts, legt nichts ins Postfach und lädt nichts hoch.

Im Ordner [`beispieldaten`](beispieldaten) liegen erfundene Daten: `vorlage.txt` mit `werte.json` für `SendTemplate`, `empfaenger.json` für `Serial`, `verteiler.txt` für `CleanRecipients`, `logo.png` für `Branded` und `vertrag.pdf` für `ProtectedPDF`. Die Adressen gibt es nicht. Setzen Sie zum Testen Ihre eigene ein.

## Gut zu wissen

- **Erst prüfen, dann senden:** Eine falsche Adresse, eine fehlende Datei oder ein Platzhalter ohne Wert stoppt den Workflow, bevor etwas hinausgeht.
- **Serienmail:** `Serial` versendet höchstens 500 Mails je Aufruf und hört nach höchstens 280 Sekunden auf. Übergeben Sie `done` beim nächsten Aufruf wieder, dann bekommt niemand die Mail doppelt. Die Mengengrenzen Ihres Anbieters gelten trotzdem.
- **Werbung per E-Mail** braucht in vielen Ländern eine Einwilligung. Abgemeldete Adressen übergeben Sie `CleanRecipients` als gesperrt.
- **Einladung ändern oder absagen:** dieselbe `uid` verwenden und `revision` um 1 erhöhen. Speichern Sie deshalb `uid` mit dem Termin.
- **Große Anhänge:** Wer den Link kennt, kann die Datei laden. Der Name ist lang und zufällig, aber kein Kennwort. Löschen Sie die Dateien auf dem Server selbst, der Workflow tut es nicht.
- **Geschützte PDF:** Das Kennwort steht im Ergebnis, nie in der Mail. Steht es doch im Text, bricht der Workflow ab. Teilen Sie es z. B. am Telefon mit. Ohne DynaPDF-Lizenz druckt DynaPDF einen Hinweis in die PDF.
- **Kennwörter und Token** übergeben Sie als Parameter. Sie gelangen weder in den Workflow noch in Meldungen oder das Ablaufprotokoll.
- **Microsoft 365 und Google** nehmen das normale Kennwort meist nicht an. Nötig ist ein App-Passwort oder ein OAuth2-Token, siehe Online-Dokumentation bei `Mail.Send`.

Geprüft mit gFM Core 0.20.3, BaseElements 5.0.0 und MBS 14.4 unter macOS: in FileMaker Pro 26.1.2 alle zehn Sprachen, in 19, 20, 21 und 22 Deutsch und Englisch, dort ohne `ProtectedPDF`. Unter Windows 10 in FileMaker Pro 21 mit MBS 14.3 auf Deutsch und Englisch. Alle Mails gingen an einen Testserver auf demselben Rechner, große Anhänge per SFTP an einen eigenen OpenSSH-Server. Einladungen und gestaltete Mails sind nach den Regeln der Formate geprüft, aber nicht in Outlook, Gmail oder Apple Mail angesehen. DynaPDF lief im Demomodus. Unter Linux ist das Pack noch nicht getestet.
