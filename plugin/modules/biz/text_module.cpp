// gFM Core – Modul Text und Datum: Formatieren, Vorlagen, CSV, Feiertage und Arbeitstage
//
// Unabhängig vom Gebietsschema der Datei (Zahlen exakt als Dezimalzahl, Daten als Datum). Ersetzt in gFM
// verschachtelte Substitute/Let-Formeln für Belegtexte und den CSV-Export über Textverkettung.
#include "biz/json_access.h"
#include "biz/text.h"
#include "biz_io.h"
#include "core/fmx.h"

namespace gfm {
namespace {

using biz::Decimal;

// GFM ( "Text.Format" ; wert ; muster { ; sprache } )
// Zahl → Zahlenmuster ("#,##0.00 €"), Datum/Zeitstempel → Datumsmuster ("dd.MM.yyyy", "EEEE, d. MMMM yyyy", "iso")
void text_format(Context& ctx) {
    const std::string pattern = ctx.args.required(1, "muster");
    const std::string lang = ctx.args.text(2, "de");
    const fmx::Data& d = ctx.args.data(0);
    const auto type = d.GetNativeType();
    const std::string text = ctx.args.text(0);
    if (text.empty()) return set_text(ctx.result, "");
    const bool datePattern = biz::is_date_pattern(pattern) || pattern == "iso" || pattern == "de" || pattern == "datev";
    if (type == fmx::Data::kDTDate || type == fmx::Data::kDTTimeStamp || (type != fmx::Data::kDTNumber && datePattern)) {
        datetime::Parts p;
        if (date_parts(d, text, p)) return set_text(ctx.result, biz::format_date(p, pattern, lang));
        if (type != fmx::Data::kDTText) throw Error(err::InvalidParameter, "wert: Datum nicht lesbar");
    }
    Decimal n;
    if (!bizio::number_arg(ctx, 0, n))
        throw Error(err::InvalidParameter, "wert ist weder Zahl noch Datum", json::object({{"wert", json::quote(text)}}));
    set_text(ctx.result, biz::format_number(n, pattern, lang));
}

// GFM ( "Text.Template" ; vorlage ; daten { ; optionen } )   optionen: {"escape":"html"|"xml", "strict":true, "language":"de"}
void text_template(Context& ctx) {
    const std::string tmpl = ctx.args.text(0);
    const json::Value data = bizio::json_arg(ctx, 1, "daten", false);
    const json::Value opt = bizio::json_arg(ctx, 2, "optionen", false);
    biz::TemplateOptions o;
    o.escape = utf::to_lower_ascii(biz::jstr(&opt, "escape"));
    o.strict = biz::jflag(&opt, "strict", false);
    const std::string lang = biz::jstr(&opt, "language");
    if (!lang.empty()) o.language = lang;
    set_text(ctx.result, biz::render_template(tmpl, data, o));
}

std::string line_end(const std::string& v) {
    const std::string l = utf::to_lower_ascii(v);
    if (l.empty() || l == "crlf") return "\r\n";
    if (l == "lf") return "\n";
    if (l == "cr") return "\r";
    return v;
}

// GFM ( "CSV.Write" ; zeilen { ; optionen ; ziel } )
// zeilen: JSON-Array aus Arrays oder Objekten. optionen: delimiter, quote, lineEnd (crlf/lf/cr), quoteAll,
// decimalSeparator, columns, header, headerNames, finalLineEnd, encoding (utf-8, utf-8-bom, windows-1252, iso-8859-1).
// ziel leer → Text; Dateiname → Container; Pfad → Datei.
void csv_write(Context& ctx) {
    const json::Value rows = bizio::json_arg(ctx, 0, "zeilen", true);
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    biz::CsvOptions o;
    if (opt.get("delimiter")) o.delimiter = biz::jstr(&opt, "delimiter") == "tab" ? "\t" : opt.get("delimiter")->text();
    if (opt.get("quote")) o.quote = opt.get("quote")->text();
    if (opt.get("lineEnd")) o.lineEnd = line_end(opt.get("lineEnd")->text());
    o.quoteAll = biz::jflag(&opt, "quoteAll", false);
    if (opt.get("decimalSeparator")) o.decimalSeparator = opt.get("decimalSeparator")->text();
    if (const json::Value* c = opt.get("columns"); c && c->is(json::Value::Type::Array))
        for (const auto& x : c->items) o.columns.push_back(x.text());
    o.header = biz::jflag(&opt, "header", false);
    if (const json::Value* h = opt.get("headerNames"); h && h->is(json::Value::Type::Array)) {
        for (const auto& x : h->items) o.headerNames.push_back(x.text());
        o.header = true;
    }
    o.finalLineEnd = biz::jflag(&opt, "finalLineEnd", true);
    const std::string csv = biz::write_csv(rows, o);
    const std::string enc = utf::to_lower_ascii(biz::jstr(&opt, "encoding"));
    std::string bytes = csv;
    if (enc == "utf-8-bom" || enc == "utf8-bom") bytes = "\xEF\xBB\xBF" + csv;
    else if (enc == "windows-1252" || enc == "cp1252" || enc == "ansi") bytes = biz::utf8_to_single_byte(csv, true, nullptr);
    else if (enc == "iso-8859-1" || enc == "latin1" || enc == "latin-1") bytes = biz::utf8_to_single_byte(csv, false, nullptr);
    else if (!enc.empty() && enc != "utf-8" && enc != "utf8")
        throw Error(err::InvalidParameter, "encoding: utf-8, utf-8-bom, windows-1252 oder iso-8859-1");
    bizio::output(ctx, bytes, csv, ctx.args.text(2));
}

std::string region_arg(Context& ctx, fmx::uint32 i) {
    std::string r = ctx.args.text(i, "DE");
    if (r.empty()) r = "DE";
    for (char& c : r) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}
std::string workdays_arg(Context& ctx, fmx::uint32 i) {
    std::string w = ctx.args.text(i, "12345");
    if (w.empty()) w = "12345";
    for (char c : w)
        if (c < '1' || c > '7') throw Error(err::InvalidParameter, "arbeitstage: Ziffern 1 (Montag) bis 7 (Sonntag), z. B. 12345");
    return w;
}

std::string iso(int y, int m, int d) {
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}

// GFM ( "Date.Holidays" ; jahr { ; region } )  → JSON [{"date":"2026-12-25","name":"1. Weihnachtstag"}, …]
void date_holidays(Context& ctx) {
    const long long year = ctx.args.integer(0, 0);
    if (year < 1900 || year > 2200) throw Error(err::InvalidParameter, "jahr: 1900 bis 2200");
    std::vector<std::string> items;
    for (const biz::Holiday& h : biz::holidays(static_cast<int>(year), region_arg(ctx, 1)))
        items.push_back(json::object({{"date", json::quote(iso(h.year, h.month, h.day))}, {"name", json::quote(h.name)}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Date.HolidayName" ; datum { ; region } )  → Name des Feiertags oder ""
void date_holiday_name(Context& ctx) {
    const datetime::Parts p = bizio::date_arg(ctx, 0, "datum");
    for (const biz::Holiday& h : biz::holidays(p.year, region_arg(ctx, 1)))
        if (h.month == p.month && h.day == p.day) return set_text(ctx.result, h.name);
    set_text(ctx.result, "");
}

// GFM ( "Date.IsWorkday" ; datum { ; region ; arbeitstage } )  → 1/0
void date_is_workday(Context& ctx) {
    const datetime::Parts p = bizio::date_arg(ctx, 0, "datum");
    set_number(ctx.result, biz::is_workday(p.year, p.month, p.day, region_arg(ctx, 1), workdays_arg(ctx, 2)) ? 1 : 0);
}

// GFM ( "Date.AddWorkdays" ; datum ; tage { ; region ; arbeitstage } )  → Datum
// tage > 0 vorwärts, < 0 rückwärts; 0 → das Datum selbst, wenn Arbeitstag, sonst der nächste Arbeitstag.
void date_add_workdays(Context& ctx) {
    const datetime::Parts p = bizio::date_arg(ctx, 0, "datum");
    const long long n = ctx.args.integer(1, 0);
    if (n > 100000 || n < -100000) throw Error(err::InvalidParameter, "tage: höchstens ±100000");
    const std::string region = region_arg(ctx, 2), wd = workdays_arg(ctx, 3);
    long long z = biz::days_from_civil(p.year, p.month, p.day);
    int y = p.year, m = p.month, d = p.day;
    auto workday = [&](long long day) {
        biz::civil_from_days(day, y, m, d);
        return biz::is_workday(y, m, d, region, wd);
    };
    if (n == 0) {
        int guard = 0;
        while (!workday(z) && ++guard < 400) ++z;
    } else {
        const int step = n > 0 ? 1 : -1;
        for (long long left = n > 0 ? n : -n; left > 0;) {
            z += step;
            if (workday(z)) --left;
        }
    }
    biz::civil_from_days(z, y, m, d);
    set_date(ctx.result, y, m, d);
}

// GFM ( "Date.Workdays" ; von ; bis { ; region ; arbeitstage } )  → Anzahl Arbeitstage von … bis (beide eingeschlossen)
void date_workdays(Context& ctx) {
    const datetime::Parts a = bizio::date_arg(ctx, 0, "von"), b = bizio::date_arg(ctx, 1, "bis");
    const std::string region = region_arg(ctx, 2), wd = workdays_arg(ctx, 3);
    long long za = biz::days_from_civil(a.year, a.month, a.day), zb = biz::days_from_civil(b.year, b.month, b.day);
    const bool neg = zb < za;
    if (neg) std::swap(za, zb);
    if (zb - za > 366LL * 200) throw Error(err::InvalidParameter, "Zeitraum zu lang (höchstens 200 Jahre)");
    long long count = 0;
    for (long long z = za; z <= zb; ++z) {
        int y, m, d;
        biz::civil_from_days(z, y, m, d);
        if (biz::is_workday(y, m, d, region, wd)) ++count;
    }
    set_number(ctx.result, neg ? -count : count);
}

}  // namespace

void register_text_module() {
    const std::string all = "mac,win,linux";
    register_function({"Text.Format", "Text.Format ( wert ; muster { ; sprache } )",
                       "Zahl oder Datum nach Muster formatieren (unabhängig vom Gebietsschema)", 2, 3, all, true, text_format});
    register_function({"Text.Template", "Text.Template ( vorlage ; daten { ; optionen } )",
                       "Textvorlage mit {{feld}}, {{#each}}, {{#if}} und Formatierung füllen", 2, 3, all, true, text_template});
    register_function({"CSV.Write", "CSV.Write ( zeilen { ; optionen ; ziel } )",
                       "CSV aus JSON (Text, Container oder Datei; UTF-8, Windows-1252, ISO-8859-1)", 1, 3, all, true, csv_write});
    register_function({"Date.Holidays", "Date.Holidays ( jahr { ; region } )",
                       "Gesetzliche Feiertage (DE, DE-BY …, AT, CH) als JSON", 1, 2, all, true, date_holidays});
    register_function({"Date.HolidayName", "Date.HolidayName ( datum { ; region } )", "Name des Feiertags oder leer", 1, 2,
                       all, true, date_holiday_name});
    register_function({"Date.IsWorkday", "Date.IsWorkday ( datum { ; region ; arbeitstage } )",
                       "Arbeitstag? (Wochentage und Feiertage) → 1/0", 1, 3, all, true, date_is_workday});
    register_function({"Date.AddWorkdays", "Date.AddWorkdays ( datum ; tage { ; region ; arbeitstage } )",
                       "Datum plus/minus Arbeitstage → Datum", 2, 4, all, true, date_add_workdays});
    register_function({"Date.Workdays", "Date.Workdays ( von ; bis { ; region ; arbeitstage } )",
                       "Anzahl Arbeitstage im Zeitraum (beide Tage eingeschlossen)", 2, 4, all, true, date_workdays});
}

}  // namespace gfm
