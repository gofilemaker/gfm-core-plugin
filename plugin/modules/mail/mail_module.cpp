// gFM Core – Modul Mail: Brücke zur Mail Engine (engine/mail, Rust, ADR-0005/0006)
//
// Ersetzt Mailit (Versand, IMAP/POP3-Abruf, MIME). Die Engine liegt im Plugin-Bundle
// (macOS: Contents/Helpers/gfm-mail-engine; Windows/Linux: eingebettet und beim ersten Aufruf entpackt) und läuft als eigener Prozess; gFM Core spricht
// NDJSON mit ihr (Process-Modul). Ein Engine-Prozess bedient alle Aufrufe; stürzt er ab, startet
// der nächste Aufruf ihn neu.
//
// Schutz (Block 8): Die Engine liest ihre Richtlinie aus mail-policy.json im Einstellungsordner
// von gFM Core. Fehlt die Datei, gilt der Testmodus: Verbindungen nur zu localhost, Versand nur an
// Test-Domains. Für den Echtbetrieb trägt die Administration {"mode":"production"} ein.
//
// Kennwörter und Inhalte werden nie protokolliert; die Engine meldet auf stderr nur Operation,
// Dauer und Fehlercode, und diese Zeilen landen im gFM-Core-Protokoll.
#include "core/fmx.h"
#include "engine/engine_client.h"

namespace gfm {
namespace {

using json::Value;
using engine::merge;
using engine::object;
using engine::parse_object;
using engine::put;
using engine::string_value;

constexpr long long kDefaultTimeoutMs = 300000;  // 5 Minuten: große Abrufe; Netzwerk-Timeouts regelt die Engine

engine::Client& client() {
    static engine::Client c(engine::Spec{
        "Mail Engine", "gfm-mail-engine", "mail-policy.json", &err::MailEngine, &err::MailTimeout, &err::MailInternal,
        {&err::MailInvalidRequest, &err::MailConnect, &err::MailTls, &err::MailAuth, &err::MailProtocol, &err::MailPolicy,
         &err::MailNotFound, &err::MailTimeout, &err::MailParse, &err::MailRejected, &err::MailIo, &err::MailEngine,
         &err::MailInternal}});
    return c;
}

std::string run(const std::string& op, Value req, long long timeoutMs = kDefaultTimeoutMs) {
    return client().run(op, std::move(req), timeoutMs);
}

// Nummernliste: JSON-Array oder Text (Zeilen/Kommas) – die Engine nimmt beides.
Value list_value(const std::string& text) {
    if (!text.empty() && text.front() == '[') {
        Value v = json::parse(text);
        if (v.is(Value::Type::Array)) return v;
    }
    return string_value(text);
}

// ---- Parameter aus FileMaker ----------------------------------------------------------------------
Value with_account(Context& ctx, fmx::uint32 i) {
    Value req = object();
    put(req, "account", parse_object(ctx.args.text(i), "konto", true));
    return req;
}

void merge_options(Context& ctx, fmx::uint32 i, Value& req) {
    if (ctx.args.has(i)) merge(req, parse_object(ctx.args.text(i), "optionen", false));
}

// Rohnachricht (EML) aus Container, Pfad oder Text; setzt raw bzw. path. false, wenn der Parameter JSON ist.
bool eml_input(Context& ctx, fmx::uint32 i, Value& req) {
    const fmx::Data& d = ctx.args.data(i);
    if (d.GetNativeType() == fmx::Data::kDTBinary && !d.IsEmpty()) {
        const ContainerData c = read_container(d, "eml");
        const Stream* s = c.find("FILE");
        if (!s) s = c.find("MAIN");
        if (!s && !c.streams.empty()) s = &c.streams.front();
        if (!s || s->bytes.empty()) throw Error(err::InvalidParameter, "Container enthält keine Datei");
        put(req, "raw", string_value(base64_encode(std::string(s->bytes.begin(), s->bytes.end()))));
        return true;
    }
    const std::string t = ctx.args.text(i);
    if (!t.empty() && t.front() == '{') return false;
    if (t.empty()) throw Error(err::MissingParameter, "Nachricht fehlt");
    if (looks_like_path(t)) {  // auch Windows-Pfade (X:\…, \\Server\…), seit 0.14.6
        put(req, "path", string_value(native_path(ctx, t)));
        return true;
    }
    put(req, "raw", string_value(base64_encode(t)));
    return true;
}

// ---- Funktionen --------------------------------------------------------------------------------------
void mail_request(Context& ctx) {
    Value req = parse_object(ctx.args.required(0, "anfrage"), "anfrage", true);
    const Value* op = req.get("op");
    if (!op || op->text().empty()) throw Error(err::InvalidParameter, "anfrage.op fehlt");
    long long t = ctx.args.integer(1, kDefaultTimeoutMs);
    if (t <= 0) t = kDefaultTimeoutMs;
    set_text(ctx.result, client().result_of(client().call(std::move(req), t)));
}

void mail_request_async(Context& ctx) {
    Value req = parse_object(ctx.args.required(0, "anfrage"), "anfrage", true);
    const Value* op = req.get("op");
    if (!op || op->text().empty()) throw Error(err::InvalidParameter, "anfrage.op fehlt");
    std::string file = ctx.args.text(1);
    const std::string script = ctx.args.required(2, "script");
    if (file.empty()) file = current_file_name(ctx.env);
    set_text(ctx.result, client().start_async(std::move(req), file, script, ctx.env.SessionID()));
}

void mail_send(Context& ctx) {
    Value req = with_account(ctx, 0);
    if (!eml_input(ctx, 1, req)) put(req, "message", parse_object(ctx.args.text(1), "nachricht", true));
    merge_options(ctx, 2, req);
    set_text(ctx.result, run("smtp.send", std::move(req)));
}

void mail_build(Context& ctx) {
    Value req = object();
    put(req, "message", parse_object(ctx.args.required(0, "nachricht"), "nachricht", true));
    merge_options(ctx, 1, req);
    set_text(ctx.result, run("mime.build", std::move(req)));
}

void mail_parse(Context& ctx) {
    Value req = object();
    if (!eml_input(ctx, 0, req)) throw Error(err::InvalidParameter, "eml: Container, Pfad oder Nachrichtentext erwartet");
    merge_options(ctx, 1, req);
    set_text(ctx.result, run("mime.parse", std::move(req)));
}

void mail_validate(Context& ctx) {
    Value req = object();
    put(req, "address", string_value(ctx.args.text(0)));
    set_text(ctx.result, run("address.validate", std::move(req), 30000));
}

void mail_is_valid(Context& ctx) {
    Value req = object();
    put(req, "address", string_value(ctx.args.text(0)));
    const Value r = json::parse(run("address.validate", std::move(req), 30000));
    const Value* v = r.get("valid");
    set_number(ctx.result, v && v->b ? 1 : 0);
}

void mail_folders(Context& ctx) {
    Value req = with_account(ctx, 0);
    merge_options(ctx, 1, req);
    set_text(ctx.result, run("imap.folders", std::move(req)));
}

void mail_status(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    set_text(ctx.result, run("imap.status", std::move(req)));
}

void mail_list(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    merge_options(ctx, 2, req);
    set_text(ctx.result, run("imap.list", std::move(req)));
}

void mail_fetch(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    put(req, "uids", list_value(ctx.args.required(2, "uids")));
    merge_options(ctx, 3, req);
    set_text(ctx.result, run("imap.fetch", std::move(req)));
}

void mail_append(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.required(1, "ordner")));
    if (!eml_input(ctx, 2, req)) put(req, "message", parse_object(ctx.args.text(2), "nachricht", true));
    merge_options(ctx, 3, req);
    set_text(ctx.result, run("imap.append", std::move(req)));
}

void mail_set_flags(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    put(req, "uids", list_value(ctx.args.required(2, "uids")));
    put(req, "add", list_value(ctx.args.text(3)));
    put(req, "remove", list_value(ctx.args.text(4)));
    set_text(ctx.result, run("imap.flags", std::move(req)));
}

void mail_delete(Context& ctx) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    put(req, "uids", list_value(ctx.args.required(2, "uids")));
    merge_options(ctx, 3, req);
    set_text(ctx.result, run("imap.delete", std::move(req)));
}

void move_copy(Context& ctx, const char* op) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.text(1, "INBOX")));
    put(req, "uids", list_value(ctx.args.required(2, "uids")));
    put(req, "target", string_value(ctx.args.required(3, "ziel")));
    set_text(ctx.result, run(op, std::move(req)));
}
void mail_move(Context& ctx) { move_copy(ctx, "imap.move"); }
void mail_copy(Context& ctx) { move_copy(ctx, "imap.copy"); }

void folder_op(Context& ctx, const char* op) {
    Value req = with_account(ctx, 0);
    put(req, "folder", string_value(ctx.args.required(1, "ordner")));
    if (ctx.args.has(2)) put(req, "target", string_value(ctx.args.required(2, "neuerName")));
    set_text(ctx.result, run(op, std::move(req)));
}
void mail_create_folder(Context& ctx) { folder_op(ctx, "imap.createFolder"); }
void mail_delete_folder(Context& ctx) { folder_op(ctx, "imap.deleteFolder"); }
void mail_rename_folder(Context& ctx) { folder_op(ctx, "imap.renameFolder"); }

void mail_pop3_list(Context& ctx) {
    Value req = with_account(ctx, 0);
    set_text(ctx.result, run("pop3.list", std::move(req)));
}

void mail_pop3_fetch(Context& ctx) {
    Value req = with_account(ctx, 0);
    if (!ctx.args.text(1).empty()) put(req, "nums", list_value(ctx.args.text(1)));
    merge_options(ctx, 2, req);
    set_text(ctx.result, run("pop3.fetch", std::move(req)));
}

void mail_pop3_delete(Context& ctx) {
    Value req = with_account(ctx, 0);
    if (!ctx.args.text(1).empty()) put(req, "nums", list_value(ctx.args.text(1)));
    merge_options(ctx, 2, req);
    set_text(ctx.result, run("pop3.delete", std::move(req)));
}

void mail_close(Context& ctx) {
    Value req = object();
    if (!ctx.args.text(0).empty()) put(req, "account", parse_object(ctx.args.text(0), "konto", true));
    if (!client().running()) {  // läuft sie nicht, ist nichts offen
        set_text(ctx.result, "{\"closed\":0}");
        return;
    }
    set_text(ctx.result, run("imap.close", std::move(req), 30000));
}

void mail_engine(Context& ctx) { set_text(ctx.result, client().status_json()); }

void mail_engine_stop(Context& ctx) {
    mail_shutdown();
    set_text(ctx.result, "");
}

}  // namespace

void mail_on_idle() { client().on_idle(); }

void mail_shutdown() { client().shutdown(); }

void register_mail_module() {
    // Windows seit 0.14.5: Engine eingebettet, entpackt nach %LOCALAPPDATA%\gFM Core\engines\<Version>
    const std::string pl = "mac,win,linux";
    auto reg = [&](const char* name, const char* sig, const char* desc, int mn, int mx, bool server, Handler h) {
        register_function({name, sig, desc, mn, mx, pl, server, h});
    };
    reg("Mail.Send", "Mail.Send ( konto ; nachricht { ; optionen } )",
        "Sendet per SMTP; nachricht als JSON (from, to, cc, bcc, subject, text, html, attachments …) oder EML (Container/Pfad)",
        2, 3, true, mail_send);
    reg("Mail.Build", "Mail.Build ( nachricht { ; optionen } )", "Baut eine EML-Nachricht (raw als Base64 oder optionen.path)", 1, 2,
        true, mail_build);
    reg("Mail.Parse", "Mail.Parse ( eml { ; optionen } )",
        "Liest eine Nachricht (Container, Pfad oder Text); optionen.attachments: meta, base64, save (saveDir)", 1, 2, true, mail_parse);
    reg("Mail.ValidateAddress", "Mail.ValidateAddress ( adresse )", "Prüft die Schreibweise einer Adresse; JSON mit valid, address, reason",
        1, 1, true, mail_validate);
    reg("Mail.IsValidAddress", "Mail.IsValidAddress ( adresse )", "1, wenn die Adresse gültig geschrieben ist", 1, 1, true, mail_is_valid);
    reg("Mail.Folders", "Mail.Folders ( konto { ; optionen } )", "IMAP-Ordner mit Sonderrollen (optionen.status: Zähler)", 1, 2, true,
        mail_folders);
    reg("Mail.Status", "Mail.Status ( konto { ; ordner } )", "Zähler eines IMAP-Ordners (exists, unseen, uidNext …)", 1, 2, true,
        mail_status);
    reg("Mail.List", "Mail.List ( konto { ; ordner ; optionen } )",
        "Nachrichtenliste (neueste zuerst); optionen: since, before, unseen, from, subject, uidFrom, limit …", 1, 3, true, mail_list);
    reg("Mail.Fetch", "Mail.Fetch ( konto ; ordner ; uids { ; optionen } )",
        "Ruft Nachrichten ab (ohne sie als gelesen zu markieren); optionen: markSeen, attachments, saveDir, includeRaw", 3, 4, true,
        mail_fetch);
    reg("Mail.Append", "Mail.Append ( konto ; ordner ; nachricht { ; optionen } )",
        "Legt eine Nachricht in einem IMAP-Ordner ab (z. B. Gesendet); optionen: flags, date", 3, 4, true, mail_append);
    reg("Mail.SetFlags", "Mail.SetFlags ( konto ; ordner ; uids ; hinzufügen { ; entfernen } )",
        "Setzt/entfernt Markierungen (\\Seen, \\Flagged, \\Answered, eigene)", 4, 5, true, mail_set_flags);
    reg("Mail.Delete", "Mail.Delete ( konto ; ordner ; uids { ; optionen } )", "Löscht Nachrichten (optionen.expunge, Vorgabe 1)", 3, 4,
        true, mail_delete);
    reg("Mail.Move", "Mail.Move ( konto ; ordner ; uids ; ziel )", "Verschiebt Nachrichten in einen anderen Ordner", 4, 4, true, mail_move);
    reg("Mail.Copy", "Mail.Copy ( konto ; ordner ; uids ; ziel )", "Kopiert Nachrichten in einen anderen Ordner", 4, 4, true, mail_copy);
    reg("Mail.CreateFolder", "Mail.CreateFolder ( konto ; ordner )", "Legt einen IMAP-Ordner an", 2, 2, true, mail_create_folder);
    reg("Mail.DeleteFolder", "Mail.DeleteFolder ( konto ; ordner )", "Löscht einen IMAP-Ordner", 2, 2, true, mail_delete_folder);
    reg("Mail.RenameFolder", "Mail.RenameFolder ( konto ; ordner ; neuerName )", "Benennt einen IMAP-Ordner um", 3, 3, true,
        mail_rename_folder);
    reg("Mail.POP3List", "Mail.POP3List ( konto )", "POP3: Nummer, Größe und UIDL aller Nachrichten", 1, 1, true, mail_pop3_list);
    reg("Mail.POP3Fetch", "Mail.POP3Fetch ( konto ; nummern { ; optionen } )", "POP3: Nachrichten abrufen (optionen.uids statt Nummern)",
        2, 3, true, mail_pop3_fetch);
    reg("Mail.POP3Delete", "Mail.POP3Delete ( konto ; nummern { ; optionen } )", "POP3: Nachrichten löschen (wirkt beim Abmelden)", 2,
        3, true, mail_pop3_delete);
    reg("Mail.Close", "Mail.Close { ( konto ) }", "Schließt offen gehaltene IMAP-Verbindungen", 0, 1, true, mail_close);
    reg("Mail.Request", "Mail.Request ( anfrage { ; timeoutMs } )", "Beliebige Engine-Anfrage als JSON (op und Parameter)", 1, 2, true,
        mail_request);
    reg("Mail.RequestAsync", "Mail.RequestAsync ( anfrage ; datei ; script )",
        "Anfrage im Hintergrund; das Script erhält die Antwort als Parameter; Rückgabe: Anfrage-ID", 3, 3, false, mail_request_async);
    reg("Mail.Engine", "Mail.Engine", "Zustand der Mail Engine (läuft, Version, Richtlinie)", 0, 0, true, mail_engine);
    reg("Mail.EngineStop", "Mail.EngineStop", "Beendet die Mail Engine (startet beim nächsten Aufruf neu)", 0, 0, true, mail_engine_stop);
}

}  // namespace gfm
