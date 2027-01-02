// gFM Core – Modul SQL: FileMaker-SQL inkl. INSERT/UPDATE/DELETE über ExecuteFileSQL
//
// Ersetzt MBS FM.InsertRecord / FM.UpdateRecord(s) / FM.DeleteRecord(s) / FM.ExecuteSQL /
// FM.ExecuteFileSQL. Parameterfolge und Trefferregeln entsprechen MBS (Golden Master:
// docs/tests/sql-mbs-vergleich.md): Update/Delete verlangen genau einen Treffer, UpdateAll/DeleteAll
// ändern alle; kein Treffer ist ein Fehler (nichts geändert) – außer bei DeleteAll, das dann 0
// liefert, weil MBS FM.DeleteRecords ohne Treffer "OK" zurückgibt.
// Werte werden immer als ?-Parameter gebunden (Typ bleibt erhalten, keine SQL-Injection über Inhalte).
// Die Trefferzahl wird vor dem Schreiben gezählt; zwischen Zählen und Schreiben kann ein anderer
// Benutzer Datensätze ändern (wie bei MBS).
#include "core/fmx.h"

#include <cctype>
#include <deque>
#include <map>

namespace gfm {
namespace {

// ---- Schemaänderung im Leerlauf (SQL.ExecuteOnIdle) ---------------------------------------
// Ersetzt MBS FM.ExecuteSQLOnIdle: ALTER TABLE
// läuft nicht während einer Berechnung; FileMaker führt es aus, sobald es im Leerlauf ist oder ein Script
// pausiert (gFM pausiert danach 0,1 s). Eigene Freigabe: Diese Funktion nimmt nur ALTER, CREATE und DROP an
// – Daten ändert SQL.Execute; FileMaker selbst verlangt für Schemaänderungen volle Zugriffsrechte.
struct IdleSql {
    std::string file;
    std::string sql;
};
std::mutex g_idleMutex;
std::deque<IdleSql> g_idleQueue;
long long g_idleLastError = 0;
std::map<fmx::ptrtype, long long> g_sessionLastError;  // nur FileMaker Server: je Sitzung, dort laufen mehrere gleichzeitig

std::string first_keyword(const std::string& sql) {
    size_t i = 0;
    while (i < sql.size() && std::isspace(static_cast<unsigned char>(sql[i]))) ++i;
    std::string kw;
    while (i < sql.size() && std::isalpha(static_cast<unsigned char>(sql[i])))
        kw += static_cast<char>(std::toupper(static_cast<unsigned char>(sql[i++])));
    return kw;
}

std::string file_or_current(Context& ctx, fmx::uint32 index) {
    std::string file = ctx.args.text(index);
    if (file.empty()) file = current_file_name(ctx.env);
    if (file.empty()) throw Error(err::InvalidParameter, "Dateiname nicht bestimmbar");
    return file;
}

constexpr fmx::errcode kSyntaxError = 8310;

// Führt eine Anweisung aus; params enthält die zu bindenden Werte. Gibt das Ergebnis als Text zurück.
// Bei einem Fehler steht im Ergebnis von FileMaker meist die Meldung der SQL-Engine
// ("FQL0007/(1:24): The column named …"); sie geht in message und detail.fmMessage.
fmx::DataUniquePtr execute(Context& ctx, const std::string& file, const std::string& sqlText,
                           const fmx::DataVect& params, uint16_t colSep, uint16_t rowSep) {
    fmx::TextUniquePtr expr, fileName;
    assign_utf8(*expr, sqlText);
    assign_utf8(*fileName, file);
    fmx::DataUniquePtr out;
    const fmx::errcode e = file_sql_text(ctx.env, *expr, *fileName, params, *out, colSep, rowSep);
    if (const sql::WideLiterals wide = e == kSyntaxError ? sql::bind_wide_literals(sqlText) : sql::WideLiterals{}; !wide.values.empty()) {
        fmx::DataVectUniquePtr all;
        fmx::uint32 own = 0;
        for (size_t i = 0, w = 0; i < params.Size() + wide.values.size(); ++i) {
            if (w < wide.values.size() && wide.values[w].first == i) {
                fmx::DataUniquePtr text;
                set_text(*text, wide.values[w++].second);
                all->PushBack(*text);
            } else if (own < params.Size()) {
                all->PushBack(params.At(own++));
            }
        }
        fmx::TextUniquePtr bound;
        assign_utf8(*bound, wide.sql);
        fmx::DataUniquePtr again;
        if (file_sql_text(ctx.env, *bound, *fileName, *all, *again, colSep, rowSep) == 0) return again;
    }
    if (e != 0) {
        const std::string engine = to_utf8(out->GetAsText());
        std::vector<std::pair<std::string, std::string>> detail{
            {"fmError", json::number(e)}, {"file", json::quote(file)}, {"sql", json::quote(sqlText)}};
        if (!engine.empty()) detail.emplace_back("fmMessage", json::quote(engine));
        throw Error(err::SqlError,
                    "FileMaker-SQL-Fehler " + std::to_string(e) + (engine.empty() ? "" : ": " + engine),
                    json::object(detail));
    }
    return out;
}

// Feld/Wert-Paare ab Index first einsammeln; ein leeres letztes Argument wird ignoriert.
void collect_pairs(Context& ctx, fmx::uint32 first, std::vector<std::string>& fields, fmx::DataVect& params) {
    const fmx::uint32 total = ctx.args.size();
    const fmx::uint32 n = static_cast<fmx::uint32>(
        sql::pair_argument_count(total, first, total > first && ctx.args.text(total - 1).empty()));
    if ((n - first) % 2 != 0)
        throw Error(err::SqlParameterCount, "Feldnamen und Werte müssen paarweise angegeben werden");
    if (n == first) throw Error(err::SqlParameterCount, "Kein Feld angegeben");
    for (fmx::uint32 i = first; i + 1 < n; i += 2) {
        fields.push_back(ctx.args.required(i, "feld"));
        params.PushBack(ctx.args.data(i + 1));
    }
}

// Anzahl der Datensätze mit schlüsselfeld = schlüsselwert.
uint64_t count_matches(Context& ctx, const std::string& file, const std::string& table,
                       const std::string& keyField, const fmx::Data& keyValue) {
    fmx::DataVectUniquePtr params;
    params->PushBack(keyValue);
    fmx::DataUniquePtr out = execute(ctx, file, sql::build_count(table, keyField), *params, u',', u'\r');
    return sql::parse_count(to_utf8(out->GetAsText()));
}

// Prüft die erwartete Trefferzahl wie MBS (Golden Master 09.12.2026): mehrere Treffer sind ein Fehler,
// wenn genau ein Datensatz erwartet wird; kein Treffer ist ein Fehler außer bei FM.DeleteRecords
// (MBS liefert dort "OK"). Gibt die Trefferzahl zurück.
uint64_t check_matches(Context& ctx, const std::string& file, const std::string& table,
                       const std::string& keyField, bool exactlyOne, bool noneIsError = true) {
    const uint64_t n = count_matches(ctx, file, table, keyField, ctx.args.data(3));
    const std::string where = json::object({{"table", json::quote(table)}, {"keyField", json::quote(keyField)},
                                            {"keyValue", json::quote(ctx.args.text(3))},
                                            {"matches", json::number(static_cast<long long>(n))}});
    if (n == 0 && noneIsError) throw Error(err::SqlNoRecord, "Kein Datensatz mit diesem Schlüsselwert", where);
    if (exactlyOne && n > 1)
        throw Error(err::SqlNotUnique, "Schlüsselwert ist nicht eindeutig – nichts geändert", where);
    return n;
}

// GFM ( "SQL.Execute" ; datei ; sql { ; spaltentrenner ; zeilentrenner ; param1 ; … } )
void sql_execute(Context& ctx) {
    const std::string file = file_or_current(ctx, 0);
    const std::string sqlText = ctx.args.required(1, "sql");
    const uint16_t colSep = sql::separator(ctx.args.text(2), u',');
    const uint16_t rowSep = sql::separator(ctx.args.text(3), u'\r');
    fmx::DataVectUniquePtr params;
    for (fmx::uint32 i = 4; i < ctx.args.size(); ++i) params->PushBack(ctx.args.data(i));
    fmx::DataUniquePtr out = execute(ctx, file, sqlText, *params, colSep, rowSep);
    ctx.result.SetAsText(out->GetAsText(), out->GetLocale());
}

// GFM ( "SQL.Insert" ; datei ; tabelle ; feld1 ; wert1 { ; feld2 ; wert2 … } )
void sql_insert(Context& ctx) {
    const std::string file = file_or_current(ctx, 0);
    const std::string table = ctx.args.required(1, "tabelle");
    std::vector<std::string> fields;
    fmx::DataVectUniquePtr params;
    collect_pairs(ctx, 2, fields, *params);
    execute(ctx, file, sql::build_insert(table, fields), *params, u',', u'\r');
}

// GFM ( "SQL.Update[All]" ; datei ; tabelle ; schlüsselfeld ; schlüsselwert ; feld1 ; wert1 { ; … } )
void update(Context& ctx, bool exactlyOne) {
    const std::string file = file_or_current(ctx, 0);
    const std::string table = ctx.args.required(1, "tabelle");
    const std::string keyField = ctx.args.required(2, "schlüsselfeld");
    std::vector<std::string> fields;
    fmx::DataVectUniquePtr params;
    collect_pairs(ctx, 4, fields, *params);
    const std::string sqlText = sql::build_update(table, fields, keyField);  // prüft die Bezeichner vorab
    const uint64_t n = check_matches(ctx, file, table, keyField, exactlyOne);
    params->PushBack(ctx.args.data(3));  // Schlüsselwert für WHERE
    execute(ctx, file, sqlText, *params, u',', u'\r');
    set_number(ctx.result, static_cast<long long>(n));
}
void sql_update(Context& ctx) { update(ctx, true); }
void sql_update_all(Context& ctx) { update(ctx, false); }

// GFM ( "SQL.Delete[All]" ; datei ; tabelle ; schlüsselfeld ; schlüsselwert )
void remove(Context& ctx, bool exactlyOne) {
    const std::string file = file_or_current(ctx, 0);
    const std::string table = ctx.args.required(1, "tabelle");
    const std::string keyField = ctx.args.required(2, "schlüsselfeld");
    if (ctx.args.text(3).empty())
        throw Error(err::MissingParameter, "Schlüsselwert fehlt – Löschen ohne Bedingung ist nicht erlaubt");
    const std::string sqlText = sql::build_delete(table, keyField);
    // SQL.DeleteAll ohne Treffer: 0, kein Fehler (wie FM.DeleteRecords)
    const uint64_t n = check_matches(ctx, file, table, keyField, exactlyOne, exactlyOne);
    if (n > 0) {
        fmx::DataVectUniquePtr params;
        params->PushBack(ctx.args.data(3));
        execute(ctx, file, sqlText, *params, u',', u'\r');
    }
    set_number(ctx.result, static_cast<long long>(n));
}
void sql_delete(Context& ctx) { remove(ctx, true); }
void sql_delete_all(Context& ctx) { remove(ctx, false); }

fmx::errcode run_idle_sql(const fmx::ExprEnv& env, const IdleSql& job) {
    fmx::TextUniquePtr expr, fileName;
    assign_utf8(*expr, job.sql);
    assign_utf8(*fileName, job.file);
    fmx::DataVectUniquePtr params;
    fmx::DataUniquePtr out;
    const fmx::errcode e = file_sql_text(env, *expr, *fileName, *params, *out, 9, 13);
    write_log(e == 0 ? "info" : "error", "SQL.ExecuteOnIdle " + job.file + " Fehler " + std::to_string(e) + ": " + job.sql +
                                             (e == 0 ? "" : " – " + to_utf8(out->GetAsText())));
    return e;
}

// GFM ( "SQL.ExecuteOnIdle" ; datei ; sql )   datei leer = aktuelle Datei; nur ALTER/CREATE/DROP
//   Stellt die Anweisung in die Warteschlange und liefert "" (MBS: "OK"). Das Ergebnis der Ausführung meldet
//   SQL.LastIdleError (0 = ausgeführt, sonst FileMaker-Fehlernummer, z. B. 8309).
//   FileMaker Server: Im Leerlauf gehört dort keine Sitzung zum Aufruf (Fehler 5, gemessen 31.12.2026), dafür läuft die
//   Schemaänderung während der Berechnung. Sie wird deshalb sofort ausgeführt; die Meldewege bleiben gleich.
void sql_execute_on_idle(Context& ctx) {
    const std::string file = file_or_current(ctx, 0);
    const std::string sqlText = ctx.args.required(1, "sql");
    const std::string kw = first_keyword(sqlText);
    if (kw != "ALTER" && kw != "CREATE" && kw != "DROP")
        throw Error(err::InvalidParameter,
                    "SQL.ExecuteOnIdle nimmt nur Schemaänderungen an (ALTER, CREATE, DROP); Daten ändert SQL.Execute",
                    json::object({{"keyword", json::quote(kw)}}));
    if (!has_user_interface()) {
        const fmx::errcode e = run_idle_sql(ctx.env, {file, sqlText});
        std::lock_guard<std::mutex> l(g_idleMutex);
        g_sessionLastError[ctx.env.SessionID()] = static_cast<long long>(e);
        set_text(ctx.result, "");
        return;
    }
    std::lock_guard<std::mutex> l(g_idleMutex);
    if (g_idleQueue.size() >= 100) throw Error(err::InvalidParameter, "Warteschlange voll (100 Anweisungen)");
    g_idleQueue.push_back({file, sqlText});
    set_text(ctx.result, "");
}

// GFM ( "SQL.LastIdleError" )   Fehlernummer der zuletzt im Leerlauf ausgeführten Anweisung (0 = OK)
void sql_last_idle_error(Context& ctx) {
    std::lock_guard<std::mutex> l(g_idleMutex);
    if (has_user_interface()) {
        set_number(ctx.result, g_idleLastError);
        return;
    }
    const auto it = g_sessionLastError.find(ctx.env.SessionID());
    set_number(ctx.result, it == g_sessionLastError.end() ? 0 : it->second);
}

}  // namespace

void sql_release_session(fmx::ptrtype session) {
    std::lock_guard<std::mutex> l(g_idleMutex);
    g_sessionLastError.erase(session);
}

// Aus kFMXT_Idle: höchstens eine Anweisung je Aufruf, nur wenn FileMaker frei ist oder ein Script pausiert.
void sql_on_idle(int level) {
    if (level != kFMXT_UserIdle && level != kFMXT_UserNotIdle && level != kFMXT_ScriptPaused) return;
    IdleSql job;
    {
        std::lock_guard<std::mutex> l(g_idleMutex);
        if (g_idleQueue.empty()) return;
        job = std::move(g_idleQueue.front());
        g_idleQueue.pop_front();
    }
    // Eine selbst angelegte Umgebung kennt keine Datei (Fehler 100, gemessen 10.12.); FMX_SetToCurrentEnv
    // setzt sie auf die aktuelle Sitzung, danach findet ExecuteFileSQL jede geöffnete Datei per Name.
    fmx::ExprEnvUniquePtr env;
    if (gFMX_ExternCallPtr && gFMX_ExternCallPtr->cCurrentEnv) FMX_SetToCurrentEnv(env.get());
    const fmx::errcode e = run_idle_sql(*env, job);
    std::lock_guard<std::mutex> l(g_idleMutex);
    g_idleLastError = static_cast<long long>(e);
}

void register_sql_module() {
    const std::string all = "mac,win,linux";
    register_function({"SQL.ExecuteOnIdle", "SQL.ExecuteOnIdle ( datei ; sql )",
                       "Schemaänderung (ALTER/CREATE/DROP) ausführen, sobald FileMaker frei ist oder das Script pausiert",
                       2, 2, "mac,win,linux", true, sql_execute_on_idle});
    register_function({"SQL.LastIdleError", "SQL.LastIdleError", "Fehlernummer der zuletzt im Leerlauf ausgeführten Anweisung (0 = OK)",
                       0, 0, "mac,win,linux", true, sql_last_idle_error});
    register_function({"SQL.Execute", "SQL.Execute ( datei ; sql { ; spaltentrenner ; zeilentrenner ; parameter1 ; … } )",
                       "FileMaker-SQL inkl. INSERT/UPDATE/DELETE mit ?-Parametern", 2, -1, all, true, sql_execute});
    register_function({"SQL.Insert", "SQL.Insert ( datei ; tabelle ; feld1 ; wert1 { ; feld2 ; wert2 … } )",
                       "Neuen Datensatz anlegen (Ersatz für MBS FM.InsertRecord)", 4, -1, all, true, sql_insert});
    register_function({"SQL.Update", "SQL.Update ( datei ; tabelle ; schlüsselfeld ; schlüsselwert ; feld1 ; wert1 { ; … } )",
                       "Genau einen Datensatz ändern, sonst Fehler (Ersatz für MBS FM.UpdateRecord); Ergebnis 1",
                       6, -1, all, true, sql_update});
    register_function({"SQL.UpdateAll", "SQL.UpdateAll ( datei ; tabelle ; schlüsselfeld ; schlüsselwert ; feld1 ; wert1 { ; … } )",
                       "Alle Datensätze mit dem Schlüsselwert ändern (Ersatz für MBS FM.UpdateRecords); Ergebnis: Anzahl",
                       6, -1, all, true, sql_update_all});
    register_function({"SQL.Delete", "SQL.Delete ( datei ; tabelle ; schlüsselfeld ; schlüsselwert )",
                       "Genau einen Datensatz löschen, sonst Fehler (Ersatz für MBS FM.DeleteRecord); Ergebnis 1",
                       4, 4, all, true, sql_delete});
    register_function({"SQL.DeleteAll", "SQL.DeleteAll ( datei ; tabelle ; schlüsselfeld ; schlüsselwert )",
                       "Alle Datensätze mit dem Schlüsselwert löschen (Ersatz für MBS FM.DeleteRecords); Ergebnis: Anzahl, ohne Treffer 0",
                       4, 4, all, true, sql_delete_all});
}

}  // namespace gfm
