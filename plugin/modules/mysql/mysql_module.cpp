// gFM Core – Modul MySQL: Brücke zur SQL Engine (engine/sql, Rust, Block 9)
//
// Ersetzt MBS SQL.* für den MySQL-Abgleich von gFM-Business (ts.Sync_SQL_Tabellenanlage,
// ts.Sync_SQL_Insert). Die Engine liegt im Plugin-Bundle (macOS: Contents/Helpers/gfm-sql-engine),
// hält die Verbindungen offen und spricht MySQL/MariaDB direkt – ohne Client-Bibliothek
// (libmySQL), ohne ODBC-Treiber.
//
// Zuordnung MBS → gFM Core:
//   SQL.NewConnection + SQL.SetClient + SQL.Connect   → MySQL.Connect ( "server@datenbank" ; benutzer ; kennwort )
//   SQL.NewCommand + SQL.Execute + SQL.FreeCommand    → MySQL.Execute ( nummer ; sql { ; parameter } )
//   SQL.Commit                                        → MySQL.Commit ( nummer ) (bei Autocommit wirkungslos)
//   SQL.FreeConnection                                → MySQL.Close ( nummer )
//   SQL.SetConnectionOption "MYSQL.LIBS"              → entfällt
//
// Schutz (Block 9): Richtlinie sql-policy.json im Einstellungsordner. Fehlt sie, gilt der Testmodus:
// Verbindungen nur zu localhost. Außerhalb von localhost verlangt die Engine immer TLS mit
// Zertifikatsprüfung, sofern die Richtlinie nichts anderes erlaubt (allowPlaintext, allowInsecureTls).
// Kennwörter, SQL-Text und Werte werden nie protokolliert.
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

constexpr long long kDefaultTimeoutMs = 330000;  // Lesezeit der Engine (300 s) plus Reserve
constexpr long long kConnectTimeoutMs = 150000;

engine::Client& client() {
    static engine::Client c(engine::Spec{
        "SQL Engine", "gfm-sql-engine", "sql-policy.json", &err::MysqlEngine, &err::MysqlTimeout, &err::MysqlInternal,
        {&err::MysqlInvalidRequest, &err::MysqlConnect, &err::MysqlTls, &err::MysqlAuth, &err::MysqlServer, &err::MysqlPolicy,
         &err::MysqlUnknownHandle, &err::MysqlTimeout, &err::MysqlConnectionLost, &err::MysqlIo, &err::MysqlEngine,
         &err::MysqlInternal}});
    return c;
}

Value handle_value(Context& ctx, fmx::uint32 i) {
    const std::string t = ctx.args.required(i, "nummer");
    const long long h = ctx.args.integer(i, 0);
    if (h <= 0) throw Error(err::InvalidParameter, "nummer muss eine Verbindungsnummer aus MySQL.Connect sein",
                            json::object({{"nummer", json::quote(t)}}));
    return engine::number_value(h);
}

// Parameter: JSON-Array (für ?) bzw. -Objekt (für :name) oder ein einzelner Wert.
// Ein einzelner FileMaker-Zahlwert bleibt eine Zahl (wichtig z. B. für LIMIT ?).
bool params_value(Context& ctx, fmx::uint32 i, Value& out) {
    if (!ctx.args.has(i)) return false;
    const std::string t = ctx.args.text(i);
    if (t.empty()) return false;
    if (t.front() == '[' || t.front() == '{') {
        out = json::parse(t);
        return true;
    }
    Value one;
    one.type = Value::Type::String;
    one.s = t;
    if (ctx.args.data(i).GetNativeType() == fmx::Data::kDTNumber) {
        // FileMaker liefert die Zahl im Gebietsschema der Datei (",44"); als JSON-Zahl weitergeben
        const std::string n = fm_number_to_json(t);
        if (!n.empty()) one = json::parse(n);
    }
    out.type = Value::Type::Array;
    out.items = {one};
    return true;
}

long long timeout_of(const Value& opts) {
    const Value* t = opts.get("timeoutMs");
    const long long v = t ? t->integer(kDefaultTimeoutMs) : kDefaultTimeoutMs;
    return v > 0 ? v : kDefaultTimeoutMs;
}

// ---- Funktionen --------------------------------------------------------------------------------------
void mysql_connect(Context& ctx) {
    const std::string v = ctx.args.required(0, "verbindung");
    Value conn = object();
    if (v.front() == '{')
        conn = parse_object(v, "verbindung", true);
    else
        put(conn, "dsn", string_value(v));  // MBS-Schreibweise "server@datenbank"
    if (!ctx.args.text(1).empty()) put(conn, "user", string_value(ctx.args.text(1)));
    if (ctx.args.has(2)) put(conn, "password", string_value(ctx.args.text(2)));
    if (ctx.args.has(3)) merge(conn, parse_object(ctx.args.text(3), "optionen", false));
    Value req = object();
    put(req, "connection", conn);
    const Value r = json::parse(client().run("mysql.connect", std::move(req), kConnectTimeoutMs));
    const Value* h = r.get("handle");
    set_number(ctx.result, h ? h->integer(0) : 0);
}

void statement(Context& ctx, const char* op) {
    Value req = object();
    put(req, "handle", handle_value(ctx, 0));
    put(req, "sql", string_value(ctx.args.required(1, "sql")));
    Value params;
    if (params_value(ctx, 2, params)) put(req, "params", params);
    const Value opts = ctx.args.has(3) ? parse_object(ctx.args.text(3), "optionen", false) : object();
    merge(req, opts);
    const std::string res = client().run(op, std::move(req), timeout_of(opts));
    // format "text": direkt den Text liefern (wie ExecuteSQL)
    const Value* f = opts.get("format");
    if (f && f->text() == "text") {
        const Value r = json::parse(res);
        const Value* t = r.get("text");
        set_text(ctx.result, t ? t->text() : std::string());
        return;
    }
    set_text(ctx.result, res);
}
void mysql_execute(Context& ctx) { statement(ctx, "mysql.execute"); }
void mysql_query(Context& ctx) { statement(ctx, "mysql.query"); }

void mysql_execute_batch(Context& ctx) {
    Value req = object();
    put(req, "handle", handle_value(ctx, 0));
    put(req, "sql", string_value(ctx.args.required(1, "sql")));
    Value rows = json::parse(ctx.args.required(2, "zeilen"));
    if (!rows.is(Value::Type::Array)) throw Error(err::InvalidParameter, "zeilen muss ein JSON-Array von Parameterzeilen sein");
    put(req, "batch", rows);
    const Value opts = ctx.args.has(3) ? parse_object(ctx.args.text(3), "optionen", false) : object();
    merge(req, opts);
    set_text(ctx.result, client().run("mysql.execute", std::move(req), timeout_of(opts)));
}

void simple(Context& ctx, const char* op) {
    Value req = object();
    put(req, "handle", handle_value(ctx, 0));
    set_text(ctx.result, client().run(op, std::move(req), kDefaultTimeoutMs));
}
void mysql_begin(Context& ctx) { simple(ctx, "mysql.begin"); }
void mysql_commit(Context& ctx) { simple(ctx, "mysql.commit"); }
void mysql_rollback(Context& ctx) { simple(ctx, "mysql.rollback"); }
void mysql_ping(Context& ctx) { simple(ctx, "mysql.ping"); }

void mysql_close(Context& ctx) {
    if (!client().running()) {  // läuft sie nicht, ist nichts offen
        set_text(ctx.result, "{\"closed\":0}");
        return;
    }
    Value req = object();
    if (!ctx.args.text(0).empty())
        put(req, "handle", handle_value(ctx, 0));
    else
        put(req, "all", json::parse("true"));
    set_text(ctx.result, client().run("mysql.close", std::move(req), 30000));
}

void mysql_connections(Context& ctx) {
    if (!client().running()) {
        set_text(ctx.result, "[]");
        return;
    }
    const Value r = json::parse(client().run("mysql.list", object(), 30000));
    const Value* c = r.get("connections");
    set_text(ctx.result, c ? json::serialize(*c) : "[]");
}

void mysql_request(Context& ctx) {
    Value req = parse_object(ctx.args.required(0, "anfrage"), "anfrage", true);
    const Value* op = req.get("op");
    if (!op || op->text().empty()) throw Error(err::InvalidParameter, "anfrage.op fehlt");
    long long t = ctx.args.integer(1, kDefaultTimeoutMs);
    if (t <= 0) t = kDefaultTimeoutMs;
    set_text(ctx.result, client().result_of(client().call(std::move(req), t)));
}

void mysql_request_async(Context& ctx) {
    Value req = parse_object(ctx.args.required(0, "anfrage"), "anfrage", true);
    const Value* op = req.get("op");
    if (!op || op->text().empty()) throw Error(err::InvalidParameter, "anfrage.op fehlt");
    std::string file = ctx.args.text(1);
    const std::string script = ctx.args.required(2, "script");
    if (file.empty()) file = current_file_name(ctx.env);
    set_text(ctx.result, client().start_async(std::move(req), file, script, ctx.env.SessionID()));
}

void mysql_engine(Context& ctx) { set_text(ctx.result, client().status_json()); }

void mysql_engine_stop(Context& ctx) {
    client().shutdown();
    set_text(ctx.result, "");
}

}  // namespace

void mysql_on_idle() { client().on_idle(); }

void mysql_shutdown() { client().shutdown(); }

void register_mysql_module() {
    const std::string pl = "mac,linux";
    auto reg = [&](const char* name, const char* sig, const char* desc, int mn, int mx, bool server, Handler h) {
        register_function({name, sig, desc, mn, mx, pl, server, h});
    };
    reg("MySQL.Connect", "MySQL.Connect ( verbindung { ; benutzer ; kennwort ; optionen } )",
        "Öffnet eine MySQL/MariaDB-Verbindung; verbindung als \"server[:port]@datenbank\" oder JSON (host, port, database, "
        "user, password, tls, caFile …); Rückgabe: Verbindungsnummer",
        1, 4, true, mysql_connect);
    reg("MySQL.Execute", "MySQL.Execute ( nummer ; sql { ; parameter ; optionen } )",
        "Führt SQL aus (ohne Parameter auch mehrere Anweisungen); parameter als JSON-Array für ? bzw. Objekt für :name; "
        "Rückgabe JSON mit affectedRows, lastInsertId, warnings",
        2, 4, true, mysql_execute);
    reg("MySQL.ExecuteBatch", "MySQL.ExecuteBatch ( nummer ; sql ; zeilen { ; optionen } )",
        "Eine Anweisung für viele Parameterzeilen (JSON-Array von Arrays), standardmäßig in einer Transaktion", 3, 4, true,
        mysql_execute_batch);
    reg("MySQL.Query", "MySQL.Query ( nummer ; sql { ; parameter ; optionen } )",
        "Abfrage; Rückgabe JSON (columns, rows); optionen.format: rows, objects oder text (wie ExecuteSQL), maxRows, "
        "columnSeparator, rowSeparator",
        2, 4, true, mysql_query);
    reg("MySQL.Begin", "MySQL.Begin ( nummer )", "Startet eine Transaktion", 1, 1, true, mysql_begin);
    reg("MySQL.Commit", "MySQL.Commit ( nummer )", "Bestätigt die Transaktion (bei Autocommit wirkungslos)", 1, 1, true,
        mysql_commit);
    reg("MySQL.Rollback", "MySQL.Rollback ( nummer )", "Verwirft die Transaktion", 1, 1, true, mysql_rollback);
    reg("MySQL.Ping", "MySQL.Ping ( nummer )", "Prüft, ob die Verbindung noch besteht", 1, 1, true, mysql_ping);
    reg("MySQL.Close", "MySQL.Close { ( nummer ) }", "Schließt eine Verbindung (ohne Nummer: alle)", 0, 1, true, mysql_close);
    reg("MySQL.Connections", "MySQL.Connections", "Offene Verbindungen (ohne Kennwörter) als JSON-Array", 0, 0, true,
        mysql_connections);
    reg("MySQL.Request", "MySQL.Request ( anfrage { ; timeoutMs } )", "Beliebige Engine-Anfrage als JSON (op und Parameter)", 1,
        2, true, mysql_request);
    reg("MySQL.RequestAsync", "MySQL.RequestAsync ( anfrage ; datei ; script )",
        "Anfrage im Hintergrund; das Script erhält die Antwort als Parameter; Rückgabe: Anfrage-ID", 3, 3, false,
        mysql_request_async);
    reg("MySQL.Engine", "MySQL.Engine", "Zustand der SQL Engine (läuft, Version, Richtlinie)", 0, 0, true, mysql_engine);
    reg("MySQL.EngineStop", "MySQL.EngineStop", "Beendet die SQL Engine und schließt alle Verbindungen", 0, 0, true,
        mysql_engine_stop);
}

}  // namespace gfm
