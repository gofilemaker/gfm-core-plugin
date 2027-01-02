// gFM Core – Unit-Tests der SDK-unabhängigen Hilfsfunktionen (laufen ohne FileMaker)
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "ai/ai_util.h"
#include "barcode/barcode.h"
#include "util/archive.h"
#include "biz/decimal.h"
#include "biz/einvoice.h"
#include "biz/iban.h"
#include "biz/payment.h"
#include "biz/swissqr.h"
#include "biz/text.h"
#include "biz/xml_reader.h"
#include "core/settings.h"
#include "core/typeahead.h"
#include "image/image.h"
#if !defined(GFM_NO_LICENSE)  // ohne Lizenzserver übersetzt (GFM_OHNE_LIZENZ=1): keine Lizenztests
#include "license/claims.h"
#include "license/evaluate.h"
#include "license/jws.h"
#include "license/hostid.h"
#include "license/protocol.h"
#include "license/device_key.h"
#include "license/manage.h"
#include "license/routing.h"
#include "license/sales.h"
#include "license/secret_store.h"
#endif
#include "pdf/image_pdf.h"
#include "pdf/pdf.h"
#include "pdf/pdfa.h"
#include "process/process.h"
#include "util/util.h"
#include "workflow/workflow.h"
#include "xml/xml.h"
#include "xml/xsd.h"

namespace gfm::testprobe {
#if defined(__APPLE__)  // media_probe_mac.mm (Apple Vision liest die Codes unabhängig von Zint)
constexpr bool kHasProbe = true;
std::vector<std::pair<std::string, std::string>> detect_barcodes(const gfm::image::Bitmap& bmp);
gfm::image::Bitmap render_text(const std::string& text, int width, int height, double size);
std::string make_pdf(const std::vector<std::string>& pages, const std::string& title);
int cg_page_count(const std::string& pdf);
gfm::image::Bitmap cg_render(const std::string& pdf, int page, double scale);
std::vector<std::pair<std::string, std::string>> cg_attachments(const std::string& pdf);
#else  // Windows/Linux: noch kein unabhängiger Leser – Lesbarkeit wird dort nicht geprüft
constexpr bool kHasProbe = false;
inline std::vector<std::pair<std::string, std::string>> detect_barcodes(const gfm::image::Bitmap&) { return {}; }
inline gfm::image::Bitmap render_text(const std::string&, int w, int h, double) { return gfm::image::Bitmap(w, h); }
inline std::string make_pdf(const std::vector<std::string>&, const std::string&) { return {}; }
inline int cg_page_count(const std::string&) { return -1; }
inline gfm::image::Bitmap cg_render(const std::string&, int, double) { return gfm::image::Bitmap(1, 1); }
inline std::vector<std::pair<std::string, std::string>> cg_attachments(const std::string&) { return {}; }
#endif
}  // namespace gfm::testprobe

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const char* expr, const char* file, int line) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("FEHLER %s:%d: %s\n", file, line, expr);
    }
}
#define CHECK(x) check((x), #x, __FILE__, __LINE__)
#define CHECK_EQ(a, b) check((a) == (b), #a " == " #b, __FILE__, __LINE__)

template <typename F>
bool throws_code(F f, const char* code) {
    try {
        f();
    } catch (const gfm::Error& e) {
        return e.code == code;
    }
    return false;
}

void test_utf() {
    using namespace gfm::utf;
    const std::string s = "Grüße 🙂 ẞ";
    bool valid = false;
    const std::u16string u = utf8_to_utf16(s, &valid);
    CHECK(valid);
    CHECK_EQ(u.size(), size_t(10));  // Emoji = Surrogatpaar
    CHECK_EQ(utf16_to_utf8(u), s);
    CHECK(is_valid_utf8(s));
    CHECK(!is_valid_utf8(std::string("\xC3\x28", 2)));      // ungültige Folgebyte
    CHECK(!is_valid_utf8(std::string("\xC0\xAF", 2)));      // überlange Kodierung
    CHECK(!is_valid_utf8(std::string("\xED\xA0\x80", 3)));  // Surrogat in UTF-8
    std::u16string lone;
    lone += char16_t(0xD800);
    bool v2 = true;
    CHECK_EQ(utf16_to_utf8(lone, &v2), std::string("\xEF\xBF\xBD"));
    CHECK(!v2);
    CHECK_EQ(to_lower_ascii("SQL.Execute"), std::string("sql.execute"));
    // Zeilenenden bleiben byte-exakt
    CHECK_EQ(utf16_to_utf8(utf8_to_utf16("a\r\nb\rc\n")), std::string("a\r\nb\rc\n"));
    // NFC: ASCII und bereits zusammengesetzter Text bleiben gleich
    CHECK_EQ(to_nfc("Rechnung_2026.pdf"), std::string("Rechnung_2026.pdf"));
    CHECK_EQ(to_nfc(s), s);
    CHECK_EQ(to_nfc(std::string("\xC3\x28", 2)), std::string("\xC3\x28", 2));  // ungültig: unverändert
#if defined(__APPLE__)
    // "Grüße" zerlegt (u + U+0308) wie von HFS+ geliefert → zusammengesetzt
    CHECK_EQ(to_nfc("Gru\xCC\x88\xC3\x9F" "e"), std::string("Gr\xC3\xBC\xC3\x9F" "e"));
    CHECK_EQ(to_nfc("A\xCC\x88rzte/O\xCC\x88l"), std::string("\xC3\x84rzte/\xC3\x96l"));
#endif
}

void test_fm_number() {
    CHECK_EQ(gfm::fm_number_to_json(",44"), std::string("0.44"));
    CHECK_EQ(gfm::fm_number_to_json("-,44"), std::string("-0.44"));
    CHECK_EQ(gfm::fm_number_to_json("1234,5"), std::string("1234.5"));
    CHECK_EQ(gfm::fm_number_to_json("0.44"), std::string("0.44"));
    CHECK_EQ(gfm::fm_number_to_json(".5"), std::string("0.5"));
    CHECK_EQ(gfm::fm_number_to_json("42"), std::string("42"));
    CHECK_EQ(gfm::fm_number_to_json("-0"), std::string("-0"));
    CHECK_EQ(gfm::fm_number_to_json("12345678901234567890,123456789"), std::string("12345678901234567890.123456789"));
    CHECK_EQ(gfm::fm_number_to_json("7,"), std::string("7"));
    CHECK(gfm::fm_number_to_json("").empty());
    CHECK(gfm::fm_number_to_json("1.234,5").empty());
    CHECK(gfm::fm_number_to_json("abc").empty());
    CHECK(gfm::fm_number_to_json("-").empty());
    CHECK(gfm::fm_number_to_json("0x10").empty());

    // decimal_parts (set_real, seit 0.14.7): Progress.End lieferte 320,30000000000001137 statt 320,3
    long long m = -1;
    int s = -1;
    auto dp = [&](double v, long long wm, int ws) {
        m = -1, s = -1;
        CHECK(gfm::decimal_parts(v, m, s));
        CHECK_EQ(m, wm);
        CHECK_EQ(s, ws);
    };
    dp(320.3, 3203, 1);
    dp(static_cast<double>(3203) / 10, 3203, 1);
    dp(2.5, 25, 1);
    dp(0.1 + 0.2, 3, 1);  // 0.30000000000000004
    dp(-0.1, -1, 1);
    dp(0.0, 0, 0);
    dp(-0.0, 0, 0);
    dp(7.0, 7, 0);
    dp(1e6, 1000000, 0);
    dp(1234567.0, 1234567, 0);
    dp(0.000123, 123, 6);
    dp(123456789012345.6, 123456789012346LL, 0);  // auf 15 Ziffern gerundet
    dp(9.2e18, 9200000000000000000LL, 0);
    CHECK(!gfm::decimal_parts(1e20, m, s));   // passt nicht in int64
    CHECK(!gfm::decimal_parts(1e-20, m, s));  // mehr als 18 Nachkommastellen
    CHECK(!gfm::decimal_parts(std::numeric_limits<double>::quiet_NaN(), m, s));
    CHECK(!gfm::decimal_parts(std::numeric_limits<double>::infinity(), m, s));
    for (int zehntel = 0; zehntel <= 36000; ++zehntel) {  // jede Dauer bis eine Stunde, wie Progress.End rundet
        const double secs = static_cast<double>(zehntel) / 10;
        long long mm = 0;
        int ss = 0;
        if (!gfm::decimal_parts(static_cast<double>(static_cast<long long>(secs * 10 + 0.5)) / 10, mm, ss) ||
            (ss == 0 ? mm * 10 : (ss == 1 ? mm : -1)) != zehntel) {
            CHECK(false);
            break;
        }
    }
}

void test_datetime() {
    using gfm::datetime::Parts;
    Parts p;
    CHECK(gfm::datetime::parse("2026-12-09", p) && !p.hasTime && p.year == 2026 && p.month == 12 && p.day == 9);
    CHECK(gfm::datetime::parse("2026-12-09 08:05", p) && p.hasTime && p.hour == 8 && p.minute == 5 && p.second == 0);
    CHECK(gfm::datetime::parse("2026-12-09T08:05:03Z", p) && p.hasOffset && p.offsetMinutes == 0 && p.second == 3);
    CHECK(gfm::datetime::parse("2026-12-09T08:05:03.250+01:30", p) && p.hasOffset && p.offsetMinutes == 90);
    CHECK(gfm::datetime::parse("2026-12-09 08:05:03-05:00", p) && p.offsetMinutes == -300);
    CHECK(gfm::datetime::parse("09.12.2026 23:59:59", p) && p.day == 9 && p.month == 12 && p.hour == 23);
    CHECK(gfm::datetime::parse("12/9/2026 7:30", p) && p.month == 12 && p.day == 9 && p.hour == 7);
    CHECK(gfm::datetime::parse(" 2024-02-29 \r", p) && p.day == 29);
    CHECK(!gfm::datetime::parse("2026-02-29", p));
    CHECK(!gfm::datetime::parse("2026-13-01", p));
    CHECK(!gfm::datetime::parse("2026-12-09 24:00", p));
    CHECK(!gfm::datetime::parse("2026-12-09 10:5", p));
    CHECK(!gfm::datetime::parse("09.12.26", p));
    CHECK(!gfm::datetime::parse("morgen", p));
    CHECK(!gfm::datetime::parse("2026-12-09 10:00 Uhr", p));
    CHECK(!gfm::datetime::parse("", p));
    Parts q;
    q.year = 2026, q.month = 1, q.day = 2;
    CHECK_EQ(gfm::datetime::format(q), std::string("2026-01-02"));
    q.hasTime = true, q.hour = 3, q.minute = 4, q.second = 5;
    CHECK_EQ(gfm::datetime::format(q), std::string("2026-01-02 03:04:05"));
}

void test_json() {
    using namespace gfm::json;
    CHECK_EQ(quote("a\"b\\c"), std::string("\"a\\\"b\\\\c\""));
    CHECK_EQ(quote("x\ny\t\x01"), std::string("\"x\\ny\\t\\u0001\""));
    CHECK_EQ(quote("Ä"), std::string("\"Ä\""));
    CHECK_EQ(object({{"a", number(1)}, {"b", boolean(false)}}), std::string("{\"a\":1,\"b\":false}"));
    CHECK_EQ(array({quote("x"), number(-2)}), std::string("[\"x\",-2]"));
}

void test_json_read() {
    using namespace gfm::json;
    const Value v = parse(" {\"a\":[1,-2.5e3,true,null,\"x\\u00e4\\ud83d\\ude42\\n\"],\"b\":{\"c\":\"\"},\"d\":\"7\"} ");
    CHECK(v.is(Value::Type::Object));
    const Value* a = v.get("a");
    CHECK(a && a->items.size() == 5);
    if (a && a->items.size() == 5) {
        CHECK_EQ(a->items[0].integer(0), 1LL);
        CHECK_EQ(a->items[1].s, std::string("-2.5e3"));
        CHECK(a->items[1].n == -2500.0);
        CHECK(a->items[2].is(Value::Type::Bool) && a->items[2].b);
        CHECK(a->items[3].is(Value::Type::Null));
        CHECK_EQ(a->items[4].s, std::string("x\xC3\xA4\xF0\x9F\x99\x82\n"));
    }
    CHECK(v.get("b") && v.get("b")->get("c") && v.get("b")->get("c")->s.empty());
    CHECK_EQ(v.get("d")->integer(0), 7LL);
    CHECK(v.get("fehlt") == nullptr);
    CHECK_EQ(serialize(v), std::string("{\"a\":[1,-2.5e3,true,null,\"x\xC3\xA4\xF0\x9F\x99\x82\\n\"],\"b\":{\"c\":\"\"},\"d\":\"7\"}"));
    for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "01", "\"a", "\"\\x\"", "[1] x", "tru", "{\"a\":1,}", "\"\x01\""})
        CHECK(throws_code([&] { parse(bad); }, "INVALID_PARAMETER"));
    std::string deep(200, '[');
    CHECK(throws_code([&] { parse(deep); }, "INVALID_PARAMETER"));
    // Base64
    CHECK_EQ(gfm::base64_encode(""), std::string(""));
    CHECK_EQ(gfm::base64_encode("f"), std::string("Zg=="));
    CHECK_EQ(gfm::base64_encode("fo"), std::string("Zm8="));
    CHECK_EQ(gfm::base64_encode("foobar"), std::string("Zm9vYmFy"));
    std::string all;
    for (int i = 0; i < 256; ++i) all += static_cast<char>(i);
    CHECK_EQ(gfm::base64_decode(gfm::base64_encode(all)), all);
    CHECK_EQ(gfm::base64_decode("Zm9v\r\nYmE"), std::string("fooba"));
    CHECK_EQ(gfm::base64_decode("-_8"), gfm::base64_decode("+/8="));
    CHECK(throws_code([] { gfm::base64_decode("Zm9v!"); }, "INVALID_PARAMETER"));
}

#if !defined(_WIN32)
void test_process() {
    using gfm::proc::Process;
    using gfm::proc::StartOptions;
    // 10 MB NDJSON durch /bin/cat: Schreiben und Lesen gleichzeitig, byte-exakt
    {
        StartOptions o;
        o.program = "/bin/cat";
        auto p = Process::start(o);
        std::string sent;
        for (int i = 0; sent.size() < 10u * 1024u * 1024u; ++i)
            sent += "{\"id\":" + std::to_string(i) + ",\"text\":\"Grüße 🙂 \\r\\n\",\"bin\":\"\x01\xff\"}\n";
        size_t off = 0;
        std::string got;
        while (off < sent.size()) {
            const size_t n = std::min<size_t>(1u << 20, sent.size() - off);
            p->write(sent.substr(off, n));
            off += n;
            got += p->read(0, false);
        }
        p->close_input();
        CHECK(p->wait(20000));
        CHECK(p->wait_eof(5000));
        got += p->read(0, false);
        CHECK_EQ(got.size(), sent.size());
        CHECK(got == sent);
        CHECK_EQ(p->exit_code(), 0);
        CHECK_EQ(p->bytes_written(), static_cast<uint64_t>(sent.size()));
        std::printf("   Process: %zu Bytes NDJSON byte-exakt durch /bin/cat\n", got.size());
    }
    // Zeilen, UTF-8 an Lesegrenzen, stderr, Exit-Code, Umgebung, Arbeitsordner
    {
        StartOptions o;
        o.program = "/bin/sh";
        o.args = {"-c", "printf 'eins\\nzwei\\r\\n\\303'; sleep 0.3; printf '\\274drei'; echo fehler >&2; "
                        "printf \"$GFM_X|\"; pwd; exit 7"};
        o.env = {{"GFM_X", "wert=1"}};
        o.cwd = "/tmp";
        auto p = Process::start(o);
        CHECK(p->wait(5000));
        CHECK(p->wait_eof(2000));
        std::string line;
        CHECK(p->read_line(line) && line == "eins");
        CHECK(p->read_line(line) && line == "zwei\r");
        const std::string rest = p->read(0, true);
        CHECK_EQ(rest.substr(0, 6), std::string("\xC3\xBC" "drei"));
        CHECK(rest.find("wert=1|") != std::string::npos);
        CHECK(rest.find("/tmp") != std::string::npos || rest.find("/private/tmp") != std::string::npos);
        CHECK_EQ(p->read_error(0, true), std::string("fehler\n"));
        CHECK_EQ(p->exit_code(), 7);
        CHECK(!p->running());
        CHECK(throws_code([&] { p->write("x"); }, "PROCESS_INPUT_CLOSED"));
    }
    // Angeschnittenes UTF-8: utf8Whole hält das unvollständige Zeichen zurück
    {
        StartOptions o;
        o.program = "/bin/sh";
        o.args = {"-c", "printf 'a\\303'; sleep 0.5; printf '\\244b'"};
        auto p = Process::start(o);
        std::string first;
        for (int i = 0; i < 40 && first.empty(); ++i) {
            p->wait(10);
            first = p->read(0, true);
        }
        CHECK_EQ(first, std::string("a"));
        CHECK(p->wait(5000));
        p->wait_eof(2000);
        CHECK_EQ(p->read(0, true), std::string("\xC3\xA4" "b"));
    }
    // Terminate beendet auch Kindprozesse der Gruppe; Signal → 128 + n
    {
        StartOptions o;
        o.program = "/bin/sh";
        o.args = {"-c", "sleep 30 & sleep 30; wait"};
        auto p = Process::start(o);
        CHECK(!p->wait(200));
        CHECK(p->running());
        p->terminate(false, 2000);
        CHECK(!p->running());
        CHECK_EQ(p->exit_code(), 128 + 15);
        CHECK(p->wait_eof(3000));  // auch das Enkel-sleep hält die Pipe nicht mehr offen
    }
    // Kind liest nicht und endet: Schreiben führt nicht zu SIGPIPE im Test-/FileMaker-Prozess
    {
        StartOptions o;
        o.program = "/usr/bin/true";
        auto p = Process::start(o);
        CHECK(p->wait(5000));
        try {
            p->write(std::string(1 << 20, 'x'));
        } catch (const gfm::Error&) {
        }
        p->close_input();
        CHECK_EQ(p->exit_code(), 0);
    }
    // Fehler beim Start
    {
        StartOptions o;
        o.program = "/gibt/es/nicht";
        CHECK(throws_code([&] { Process::start(o); }, "FILE_NOT_FOUND"));
        o.program = "bin/cat";
        CHECK(throws_code([&] { Process::start(o); }, "INVALID_PARAMETER"));
        o.program = "/etc/hosts";
        CHECK(throws_code([&] { Process::start(o); }, "ACCESS_DENIED"));
        o.program = "/bin/cat";
        o.env = {{"A=B", "x"}};
        CHECK(throws_code([&] { Process::start(o); }, "INVALID_PARAMETER"));
    }
    // clearEnv: nur übergebene Variablen (plus PATH)
    {
        StartOptions o;
        o.program = "/usr/bin/env";
        o.clearEnv = true;
        o.env = {{"NUR", "das"}};
        auto p = Process::start(o);
        CHECK(p->wait(5000));
        p->wait_eof(2000);
        CHECK_EQ(p->read(0, true), std::string("PATH=/usr/bin:/bin\nNUR=das\n"));
    }
}
#endif

void test_error_json() {
    gfm::Error e(gfm::err::FileNotFound, "Nicht gefunden", "{\"path\":\"/x\"}");
    CHECK_EQ(gfm::error_json(e, "File.Move"),
             std::string("{\"gfmError\":{\"code\":\"FILE_NOT_FOUND\",\"num\":2001,\"message\":\"Nicht gefunden\","
                         "\"function\":\"File.Move\",\"detail\":{\"path\":\"/x\"}}}"));
    gfm::Error e2(gfm::err::Internal, "x");
    CHECK(gfm::error_json(e2, "").find("\"detail\"") == std::string::npos);
}

void test_sha256() {
    CHECK_EQ(gfm::sha256_hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    CHECK_EQ(gfm::sha256_hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK_EQ(gfm::sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
             std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    // Blockgrenzen: 55, 56, 63, 64, 65 Byte und 1 Mio. 'a' in Stücken
    gfm::Sha256 h;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) h.update(chunk.data(), chunk.size());
    CHECK_EQ(h.hex_digest(), std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    for (size_t n : {55u, 56u, 63u, 64u, 65u}) {
        const std::string s(n, 'x');
        gfm::Sha256 a;
        for (char c : s) a.update(&c, 1);
        CHECK_EQ(a.hex_digest(), gfm::sha256_hex(s));
    }
}

void test_sql() {
    using namespace gfm::sql;
    CHECK_EQ(quote_identifier("Artikel Nr"), std::string("\"Artikel Nr\""));
    CHECK(throws_code([] { quote_identifier(""); }, "SQL_INVALID_IDENTIFIER"));
    CHECK(throws_code([] { quote_identifier("a\"b"); }, "SQL_INVALID_IDENTIFIER"));
    CHECK_EQ(build_insert("OpenAI_CHAT", {"botResponse", "Zeit"}),
             std::string("INSERT INTO \"OpenAI_CHAT\" (\"botResponse\",\"Zeit\") VALUES (?,?)"));
    CHECK_EQ(build_update("Rechnungen", {"Status"}, "ID"),
             std::string("UPDATE \"Rechnungen\" SET \"Status\"=? WHERE \"ID\"=?"));
    CHECK_EQ(build_delete("AP_Stücklistenpositionen", "_fk_Auftrag_ID"),
             std::string("DELETE FROM \"AP_Stücklistenpositionen\" WHERE \"_fk_Auftrag_ID\"=?"));
    CHECK(throws_code([] { build_insert("T", {}); }, "SQL_PARAMETER_COUNT"));
    CHECK_EQ(build_count("SQL_Ziel", "Straße Nr"),
             std::string("SELECT COUNT(*) FROM \"SQL_Ziel\" WHERE \"Straße Nr\"=?"));
    // Insert: Paare ab Index 2; "…; $wert; )" liefert ein leeres 5. Argument, das entfällt
    CHECK_EQ(pair_argument_count(4, 2, false), size_t(4));
    CHECK_EQ(pair_argument_count(5, 2, true), size_t(4));
    CHECK_EQ(pair_argument_count(5, 2, false), size_t(5));   // Feldname ohne Wert bleibt ungerade
    CHECK_EQ(pair_argument_count(6, 2, true), size_t(6));    // gerade: leerer Wert ist ein echter Wert
    CHECK_EQ(pair_argument_count(2, 2, true), size_t(2));
    CHECK_EQ(parse_count("0"), uint64_t(0));
    CHECK_EQ(parse_count(" 12\r"), uint64_t(12));
    CHECK(throws_code([] { parse_count(""); }, "SQL_ERROR"));
    // Emojis als Parameter: Stelle zählt vorhandene ? mit, ? und Emoji in Namen oder anderen Texten bleiben
    const auto w = bind_wide_literals("UPDATE \"T😀?\" SET a = 'O''Neill 😀', b = ?, c = 'x?', d = '😀' WHERE e = 'ß€'");
    CHECK_EQ(w.sql, std::string("UPDATE \"T😀?\" SET a = ?, b = ?, c = 'x?', d = ? WHERE e = 'ß€'"));
    CHECK_EQ(w.values.size(), size_t(2));
    CHECK(w.values.size() == 2 && w.values[0] == std::make_pair(size_t(0), std::string("O'Neill 😀")) && w.values[1] == std::make_pair(size_t(2), std::string("😀")));
    CHECK(bind_wide_literals("SELECT 'ä''x' FROM T").values.empty());
    CHECK_EQ(bind_wide_literals("SELECT '😀 FROM T").sql, std::string("SELECT '😀 FROM T"));
    CHECK(bind_wide_literals("SELECT '😀 FROM T").values.empty());
    CHECK(throws_code([] { parse_count("?"); }, "SQL_ERROR"));
    CHECK(throws_code([] { parse_count("1,5"); }, "SQL_ERROR"));
    CHECK_EQ(separator("", u','), uint16_t(','));
    CHECK_EQ(separator("\t", u','), uint16_t('\t'));
    CHECK_EQ(separator("¶", u','), uint16_t(0x00B6));
}

void test_filemaker_text() {
    CHECK_EQ(gfm::fm_string_literal("a\"b\\c"), std::string("\"a\\\"b\\\\c\""));
    CHECK(gfm::is_filemaker_path("filemac:/Macintosh HD/Users/x/a.txt"));
    CHECK(gfm::is_filemaker_path("FILEWIN:/C:/x.txt"));
    CHECK(gfm::is_filemaker_path("file:Rechnung.pdf"));
    CHECK(!gfm::is_filemaker_path("/Users/x/a.txt"));
    CHECK(!gfm::is_filemaker_path("C:\\x.txt"));
    // Pfad oder Inhalt? (Mail.Parse/Send/Append, Biz-Funktionen) – Windows-Pfade seit 0.14.6
    CHECK(gfm::looks_like_path("C:\\Users\\x\\Documents\\mail\\1.eml"));
    CHECK(gfm::looks_like_path("d:/mail/1.eml"));
    CHECK(gfm::looks_like_path("\\\\server\\share\\1.eml"));
    CHECK(gfm::looks_like_path("/Users/x/1.eml"));
    CHECK(gfm::looks_like_path("filewin:/C:/x/1.eml"));
    CHECK(!gfm::looks_like_path("From: a@test.local\r\nSubject: x\r\n\r\nText"));
    CHECK(!gfm::looks_like_path("C:x.eml"));
    CHECK(!gfm::looks_like_path("1:\\x"));
    CHECK(!gfm::looks_like_path(""));
    // Pfade ohne Präfix, wie Get ( DesktopPath ) sie liefert
    const auto vol = [](const std::string& n) { return n == "Macintosh HD" || n == "Backup"; };
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Macintosh HD/Users/x/Desktop/", vol), std::string("filemac:"));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Backup/Archiv/a.pdf", vol), std::string("filemac:"));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Macintosh HD", vol), std::string("filemac:"));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Users/x/a.txt", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Volumes/Backup/a.pdf", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/C:/Users/x/", vol), std::string("filewin:"));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/d:", vol), std::string("filewin:"));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/C:x", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("//Server/Freigabe/a.pdf", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("relativ/a.txt", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/", vol), std::string(""));
    CHECK_EQ(gfm::unprefixed_filemaker_path_prefix("/Macintosh HD/x", nullptr), std::string(""));
}

}  // namespace

// Ausschnitt im Stil einer XRechnung (UBL), synthetische Werte
const char* kUbl =
    "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n"
    "<Invoice xmlns=\"urn:oasis:names:specification:ubl:schema:xsd:Invoice-2\"\n"
    "  xmlns:cac=\"urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2\"\n"
    "  xmlns:cbc=\"urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2\">\n"
    "  <cbc:ID>RE-2026-0001</cbc:ID>\n"
    "  <cbc:IssueDate>2026-12-09</cbc:IssueDate>\n"
    "  <cbc:Note><![CDATA[Grüße & <Dank>]]></cbc:Note>\n"
    "  <cac:AccountingSupplierParty><cac:Party><cac:PostalAddress>\n"
    "    <cbc:StreetName>Hauptstraße 5</cbc:StreetName><cbc:CityName>Köln</cbc:CityName>\n"
    "  </cac:PostalAddress></cac:Party></cac:AccountingSupplierParty>\n"
    "  <cac:InvoiceLine><cbc:ID>1</cbc:ID><cbc:LineExtensionAmount currencyID=\"EUR\">100.00</cbc:LineExtensionAmount></cac:InvoiceLine>\n"
    "  <cac:InvoiceLine><cbc:ID>2</cbc:ID><cbc:LineExtensionAmount currencyID=\"EUR\">19.50</cbc:LineExtensionAmount></cac:InvoiceLine>\n"
    "  <cbc:Mixed>vor<cbc:X>innen</cbc:X>nach &amp; fertig</cbc:Mixed>\n"
    "</Invoice>\n";
const std::string kNs =
    "cbc=urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2 "
    "cac=urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2";

void test_xml() {
    using namespace gfm::xml;
    init();
    // Namensraumliste
    CHECK_EQ(parse_namespaces("").size(), size_t(0));
    CHECK_EQ(parse_namespaces("a=urn:x b=urn:y").size(), size_t(2));
    CHECK_EQ(parse_namespaces("a=urn:x|b=urn:y")[1].second, std::string("urn:y"));
    CHECK_EQ(parse_namespaces(" a=urn:x\r\nb=urn:y ")[1].first, std::string("b"));
    CHECK_EQ(parse_namespaces("xmlns:a=\"urn:x\"")[0].first, std::string("a"));
    CHECK_EQ(parse_namespaces("xmlns:a=\"urn:x\"")[0].second, std::string("urn:x"));
    CHECK(throws_code([] { parse_namespaces("urn:x"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { parse_namespaces("=urn:x"); }, "INVALID_PARAMETER"));

    // local-name()-Pfade wie in gFM
    CHECK_EQ(xpath_first(kUbl, "/*[local-name()='Invoice']/*[local-name()='ID']", "", false), std::string("RE-2026-0001"));
    CHECK_EQ(xpath_first(kUbl, "/*[local-name()='Invoice']/*[local-name()='AccountingSupplierParty']/*[local-name()='Party']"
                               "/*[local-name()='PostalAddress']/*[local-name()='StreetName']", "", false),
             std::string("Hauptstraße 5"));  // Deklaration ISO-8859-1 wird ignoriert, Text ist UTF-8
    // Präfixe über die Namensraumliste, "|"-getrennt wie in gFM
    const std::string nsPipe =
        "cbc=urn:oasis:names:specification:ubl:schema:xsd:CommonBasicComponents-2|"
        "cac=urn:oasis:names:specification:ubl:schema:xsd:CommonAggregateComponents-2";
    CHECK_EQ(xpath_first(kUbl, "//cac:InvoiceLine[2]/cbc:LineExtensionAmount", nsPipe, false), std::string("19.50"));
    CHECK_EQ(xpath_first(kUbl, "//cac:InvoiceLine[2]/cbc:LineExtensionAmount/@currencyID", kNs, false), std::string("EUR"));
    // erster Treffer, leere Treffermenge, Skalare
    CHECK_EQ(xpath_first(kUbl, "//cbc:LineExtensionAmount", kNs, false), std::string("100.00"));
    CHECK_EQ(xpath_first(kUbl, "//cbc:GibtsNicht", kNs, false), std::string(""));
    CHECK_EQ(xpath_first(kUbl, "count(//cac:InvoiceLine)", kNs, false), std::string("2"));
    CHECK_EQ(xpath_first(kUbl, "sum(//cbc:LineExtensionAmount)", kNs, false), std::string("119.5"));
    CHECK_EQ(xpath_first(kUbl, "string(//cbc:IssueDate)", kNs, false), std::string("2026-12-09"));
    CHECK_EQ(xpath_first(kUbl, "count(//cbc:GibtsNicht) = 0", kNs, false), std::string("true"));
    // CDATA, Entitäten, gemischter Inhalt, Text-Knoten
    CHECK_EQ(xpath_first(kUbl, "//cbc:Note", kNs, false), std::string("Grüße & <Dank>"));
    CHECK_EQ(xpath_first(kUbl, "//cbc:Mixed", kNs, false), std::string("vorinnennach & fertig"));  // wie BE
    CHECK_EQ(xpath_first(kUbl, "//cac:InvoiceLine[1]", kNs, false), std::string("1100.00"));
    CHECK_EQ(xpath_first(kUbl, "//cbc:Mixed/text()[2]", kNs, false), std::string("nach & fertig"));
    // innerXml (gFM-Core-Erweiterung, asText = "xml")
    CHECK_EQ(xpath_first(kUbl, "//cac:InvoiceLine[1]", kNs, true),
             std::string("<cbc:ID>1</cbc:ID><cbc:LineExtensionAmount currencyID=\"EUR\">100.00</cbc:LineExtensionAmount>"));
    CHECK_EQ(xpath_first(kUbl, "//cbc:Mixed", kNs, true), std::string("vor<cbc:X>innen</cbc:X>nach &amp; fertig"));
    // alle Treffer
    const auto all = xpath_all(kUbl, "//cac:InvoiceLine/cbc:ID", kNs);
    CHECK_EQ(all.size(), size_t(2));
    CHECK(all.size() == 2 && all[1] == "2");
    CHECK_EQ(xpath_all(kUbl, "//cbc:GibtsNicht", kNs).size(), size_t(0));
    // Fehler
    CHECK(throws_code([] { xpath_first("<a><b></a>", "/a", "", false); }, "XML_PARSE_ERROR"));
    CHECK(throws_code([] { xpath_first("", "/a", "", false); }, "XML_PARSE_ERROR"));
    CHECK(throws_code([] { xpath_first("<a/>", "/a[", "", false); }, "XML_XPATH_ERROR"));
    CHECK(throws_code([] { xpath_first("<a/>", "/x:a", "", false); }, "XML_XPATH_ERROR"));
    CHECK(throws_code([] { xpath_first("<a/>", "", "", false); }, "MISSING_PARAMETER"));
    // Byte-Order-Mark am Anfang
    CHECK_EQ(xpath_first("\xEF\xBB\xBF<a>1</a>", "/a", "", false), std::string("1"));
    // Sicherheit: externe Entität (XXE) wird nicht geladen
    const std::string xxe = "<?xml version=\"1.0\"?><!DOCTYPE a [<!ENTITY e SYSTEM \"file:///etc/hosts\">]><a>&e;</a>";
    bool leaked = false;
    try { leaked = xpath_first(xxe, "/a", "", false).find("localhost") != std::string::npos; } catch (const gfm::Error&) {}
    CHECK(!leaked);
    // Sicherheit: Entitäts-Explosion ("billion laughs") wird abgewiesen oder bleibt klein
    std::string bomb = "<?xml version=\"1.0\"?><!DOCTYPE a [<!ENTITY l0 \"hahahahahahahahahaha\">";
    for (int k = 1; k <= 10; ++k)
        bomb += "<!ENTITY l" + std::to_string(k) + " \"" + std::string("&l") + std::to_string(k - 1) + ";&l" +
                std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";&l" +
                std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";&l" +
                std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";&l" + std::to_string(k - 1) + ";\">";
    bomb += "]><a>&l10;</a>";
    size_t bombSize = 0;
    try { bombSize = xpath_first(bomb, "/a", "", false).size(); } catch (const gfm::Error&) {}
    CHECK(bombSize < 10u * 1024u * 1024u);
    // Format
    CHECK_EQ(format("<a><b>1</b><c x=\"y\"/></a>"),
             std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<a>\n  <b>1</b>\n  <c x=\"y\"/>\n</a>"));
    CHECK(throws_code([] { format("<a>"); }, "XML_PARSE_ERROR"));
}

// ---------------------------------------------------------------- Block 6: Bild, Barcode, OCR
using gfm::image::Bitmap;

bool px_is(const Bitmap& b, int x, int y, int r, int g, int bl, int a) {
    const uint8_t* p = b.px(x, y);
    return p[0] == r && p[1] == g && p[2] == bl && p[3] == a;
}

bool same_pixels(const Bitmap& a, const Bitmap& b, int tolerance = 0) {
    if (a.width != b.width || a.height != b.height) return false;
    for (size_t i = 0; i < a.rgba.size(); ++i)
        if (std::abs(int(a.rgba[i]) - int(b.rgba[i])) > tolerance) return false;
    return true;
}

void test_image_geometry() {
    using gfm::image::geometry_size;
    using P = std::pair<int, int>;
    CHECK(geometry_size(200, 100, "50%") == P(100, 50));
    CHECK(geometry_size(200, 100, "50%x25%") == P(100, 25));
    CHECK(geometry_size(200, 100, "33,3%") == P(67, 33));
    CHECK(geometry_size(200, 100, "120x80") == P(120, 60));
    CHECK(geometry_size(200, 100, "120x80!") == P(120, 80));
    CHECK(geometry_size(200, 100, "120") == P(120, 60));
    CHECK(geometry_size(200, 100, "120x") == P(120, 60));
    CHECK(geometry_size(200, 100, "x50") == P(100, 50));
    CHECK(geometry_size(200, 100, "400x400>") == P(200, 100));
    CHECK(geometry_size(200, 100, "100x100>") == P(100, 50));
    CHECK(geometry_size(200, 100, "400x400<") == P(400, 200));
    CHECK(geometry_size(200, 100, "100x100<") == P(200, 100));
    CHECK(geometry_size(3, 3, "1%") == P(1, 1));  // mindestens 1×1
    CHECK(throws_code([] { geometry_size(200, 100, ""); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { geometry_size(200, 100, "abc"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { geometry_size(200, 100, "50000x"); }, "IMAGE_TOO_LARGE"));
}

void test_image_ops() {
    using namespace gfm::image;
    // Flächenmittel: 3 → 2 Pixel
    Bitmap row(3, 1, 0, 0, 0);
    row.px(1, 0)[0] = 255;
    const Bitmap s = scale(row, 2, 1);
    CHECK(px_is(s, 0, 0, 85, 0, 0, 255));
    CHECK(px_is(s, 1, 0, 85, 0, 0, 255));
    // Alpha vormultipliziert: Rot + transparent → Rot halbtransparent (nicht dunkelrot); abgeschnitten wie GM
    Bitmap ra(2, 1, 255, 0, 0, 255);
    ra.px(1, 0)[0] = 0;
    ra.px(1, 0)[3] = 0;
    CHECK(px_is(scale(ra, 1, 1), 0, 0, 255, 0, 0, 127));
    // Mittelwert wird abgeschnitten (GraphicsMagick ScaleImage): (10 + 11) / 2 = 10,5 → 10; exakte Werte bleiben
    Bitmap tr(2, 1, 10, 200, 0);
    tr.px(1, 0)[0] = 11;
    CHECK(px_is(scale(tr, 1, 1), 0, 0, 10, 200, 0, 255));
    // Vergrößern verdoppelt die Pixel
    const Bitmap up = scale(ra, 4, 2);
    CHECK(px_is(up, 1, 1, 255, 0, 0, 255) && up.px(2, 0)[3] == 0);

    // Drehen im Uhrzeigersinn
    Bitmap ab(2, 1, 10, 0, 0);
    ab.px(1, 0)[0] = 20;
    const Bitmap r90 = rotate(ab, 90), r180 = rotate(ab, 180), r270 = rotate(ab, -90);
    CHECK(r90.width == 1 && r90.height == 2 && r90.px(0, 0)[0] == 10 && r90.px(0, 1)[0] == 20);
    CHECK(r180.px(0, 0)[0] == 20 && r180.px(1, 0)[0] == 10);
    CHECK(r270.px(0, 0)[0] == 20 && r270.px(0, 1)[0] == 10);
    CHECK(same_pixels(rotate(ab, 360), ab));
    CHECK(throws_code([&] { rotate(ab, 45); }, "INVALID_PARAMETER"));

    // Gravity und Überlagern
    CHECK_EQ(gravity_from("CenterGravity"), 5);
    CHECK_EQ(gravity_from("center"), 5);
    CHECK_EQ(gravity_from("5"), 5);
    CHECK_EQ(gravity_from("SouthEast"), 9);
    CHECK_EQ(gravity_from(""), 1);
    CHECK(throws_code([] { gravity_from("mitte"); }, "INVALID_PARAMETER"));
    CHECK(gravity_offset(5, 100, 50, 20, 10) == std::make_pair(40, 20));
    CHECK(gravity_offset(9, 100, 50, 20, 10) == std::make_pair(80, 40));
    CHECK(gravity_offset(1, 100, 50, 20, 10) == std::make_pair(0, 0));
    Bitmap base(3, 3);
    const Bitmap dot(1, 1, 0, 0, 0, 128);
    const auto [ox, oy] = gravity_offset(5, 3, 3, 1, 1);
    composite_over(base, dot, ox, oy);
    CHECK(px_is(base, 1, 1, 127, 127, 127, 255));
    CHECK(px_is(base, 0, 0, 255, 255, 255, 255));
    composite_over(base, Bitmap(5, 5, 0, 0, 0), -1, -1);  // ragt über den Rand: wird beschnitten
    CHECK(px_is(base, 2, 2, 0, 0, 0, 255));
}

void test_header_dpi() {
    using namespace gfm::image;
    double x = 0, y = 0;
    auto near = [&](double want) { return std::fabs(x - want) < 0.05 && std::fabs(y - want) < 0.05; };
    // PNG: pHYs 150 dpi; ohne pHYs keine Angabe
    std::vector<uint8_t> png = encode_png(Bitmap(4, 3), 150);
    CHECK(header_dpi(png.data(), png.size(), x, y) == HeaderDpi::Found && near(150));
    png = encode_png(Bitmap(4, 3), 0);
    CHECK(header_dpi(png.data(), png.size(), x, y) == HeaderDpi::None);
    // JPEG-Köpfe von Hand (Bilddaten braucht header_dpi nicht)
    auto jfif = [](uint8_t units, uint16_t d) {
        return std::vector<uint8_t>{0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, units,
                                    uint8_t(d >> 8), uint8_t(d), uint8_t(d >> 8), uint8_t(d), 0, 0};
    };
    std::vector<uint8_t> j = jfif(1, 300);
    CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::Found && near(300));
    j = jfif(2, 118);
    CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::Found && near(299.72));
    j = jfif(0, 300);  // nur Seitenverhältnis
    CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::None);
    // JFIF ohne Einheit + EXIF (so schreibt ImageIO): Motorola-Byteordnung, Zoll
    auto exif = [](bool le, uint32_t res, uint16_t unit) {
        std::vector<uint8_t> t;
        auto p16 = [&](uint32_t v) { le ? t.insert(t.end(), {uint8_t(v), uint8_t(v >> 8)}) : t.insert(t.end(), {uint8_t(v >> 8), uint8_t(v)}); };
        auto p32 = [&](uint32_t v) { le ? (p16(v & 0xFFFF), p16(v >> 16)) : (p16(v >> 16), p16(v & 0xFFFF)); };
        t.insert(t.end(), {uint8_t(le ? 'I' : 'M'), uint8_t(le ? 'I' : 'M')});
        p16(42), p32(8), p16(3);
        p16(0x011A), p16(5), p32(1), p32(50);
        p16(0x011B), p16(5), p32(1), p32(58);
        p16(0x0128), p16(3), p32(1), p16(unit), p16(0);
        p32(0), p32(res), p32(1), p32(res), p32(1);
        std::vector<uint8_t> app = {0xFF, 0xE1, 0, 0, 'E', 'x', 'i', 'f', 0, 0};
        const size_t len = 2 + 6 + t.size();
        app[2] = uint8_t(len >> 8), app[3] = uint8_t(len);
        app.insert(app.end(), t.begin(), t.end());
        return app;
    };
    for (const auto& [le, res, unit, want] : {std::tuple<bool, uint32_t, uint16_t, double>{false, 300, 2, 300},
                                              {true, 300, 2, 300}, {true, 118, 3, 299.72}}) {
        j = jfif(0, 1);
        const std::vector<uint8_t> e = exif(le, res, unit);
        j.insert(j.end(), e.begin(), e.end());
        CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::Found && near(want));
    }
    j = jfif(0, 1);
    const std::vector<uint8_t> ohne = exif(false, 300, 1);  // Einheit 1 = keine
    j.insert(j.end(), ohne.begin(), ohne.end());
    CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::None);
    j.resize(j.size() - 30);  // abgeschnitten: kein Absturz, keine Angabe
    CHECK(header_dpi(j.data(), j.size(), x, y) == HeaderDpi::None);
    // BMP: 3780 Pixel/m ≈ 96 dpi; 0 = keine Angabe
    std::vector<uint8_t> bmp(54, 0);
    bmp[0] = 'B', bmp[1] = 'M', bmp[14] = 40;
    bmp[38] = 0xC4, bmp[39] = 0x0E, bmp[42] = 0xC4, bmp[43] = 0x0E;
    CHECK(header_dpi(bmp.data(), bmp.size(), x, y) == HeaderDpi::Found && std::fabs(x - 96.012) < 0.01);
    bmp[38] = bmp[39] = 0;
    CHECK(header_dpi(bmp.data(), bmp.size(), x, y) == HeaderDpi::None);
    // TIFF: Struktur wie EXIF (ohne „Exif\0\0“)
    {
        std::vector<uint8_t> e = exif(true, 200, 2);
        const std::vector<uint8_t> tif(e.begin() + 10, e.end());
        CHECK(header_dpi(tif.data(), tif.size(), x, y) == HeaderDpi::Found && near(200));
    }
    const uint8_t gif[] = {'G', 'I', 'F', '8', '9', 'a', 1, 0};
    CHECK(header_dpi(gif, sizeof gif, x, y) == HeaderDpi::NotApplicable);
    // Gegenprobe mit echten Dateien der Plattform: header_dpi liest, was der Dekoder meldet
    if (codecs_available()) {
        for (const char* fmt : {"jpeg", "png"}) {
            const std::vector<uint8_t> f = encode(Bitmap(16, 8, 90, 120, 150), fmt, 90, 300);
            CHECK(header_dpi(f.data(), f.size(), x, y) == HeaderDpi::Found && near(300));
            CHECK(std::fabs(decode(f.data(), f.size()).dpiX - 300) < 0.05);
        }
    }
}

void test_image_codec() {
    using namespace gfm::image;
    if (!codecs_available()) return;
    Bitmap b(5, 3, 10, 200, 30, 255);
    b.px(4, 2)[3] = 0;
    b.px(2, 1)[0] = 250;
    b.px(2, 1)[3] = 77;  // halbtransparent: muss verlustfrei bleiben
    const std::vector<uint8_t> png = encode(b, "png", 90, 144);
    CHECK(png.size() > 8 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
    const Decoded d = decode(png.data(), png.size());
    CHECK(same_pixels(d.bitmap, b));
    CHECK(int(d.dpiX + 0.5) == 144);
    // Deckend → RGB ohne Alphakanal, ebenfalls exakt
    const Bitmap o(4, 4, 1, 2, 3);
    const std::vector<uint8_t> png2 = encode(o, "png");
    CHECK(same_pixels(decode(png2.data(), png2.size()).bitmap, o));
    // JPEG: verlustbehaftet, Transparenz auf Weiß
    const std::vector<uint8_t> jpg = encode(Bitmap(16, 16, 200, 100, 50), "jpeg", 95);
    CHECK(jpg.size() > 2 && jpg[0] == 0xFF && jpg[1] == 0xD8);
    CHECK(same_pixels(decode(jpg.data(), jpg.size()).bitmap, Bitmap(16, 16, 200, 100, 50), 6));
    const std::vector<uint8_t> jt = encode(Bitmap(8, 8, 0, 0, 0, 0), "jpg");
    CHECK(same_pixels(decode(jt.data(), jt.size()).bitmap, Bitmap(8, 8), 3));
    CHECK(throws_code([] { encode(Bitmap(1, 1), "gif"); }, "INVALID_PARAMETER"));
    const uint8_t junk[] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(throws_code([&] { decode(junk, sizeof junk); }, "IMAGE_DECODE_ERROR"));
}

bool detected(const Bitmap& b, const std::string& payload, const char* symbologyPart = "") {
    if (!gfm::testprobe::kHasProbe) return true;
    for (const auto& [sym, text] : gfm::testprobe::detect_barcodes(b))
        if (text == payload && sym.find(symbologyPart) != std::string::npos) return true;
    std::printf("   erkannt:");
    for (const auto& [sym, text] : gfm::testprobe::detect_barcodes(b)) std::printf(" [%s] %s;", sym.c_str(), text.c_str());
    std::printf(" erwartet: %s\n", payload.c_str());
    return false;
}

void test_barcode() {
    using namespace gfm::barcode;
    CHECK_EQ(zint_version(), std::string("2.16.0"));
    CHECK_EQ(symbology_id("QRCODE"), 58);
    CHECK_EQ(symbology_id("qr_code"), 58);
    CHECK_EQ(symbology_id("BARCODE_CODE128"), 20);
    CHECK_EQ(symbology_id("EANX"), 13);   // Zint-Altname
    CHECK_EQ(symbology_id("EAN13"), 13);  // wie MBS: Längen-Automatik (nicht Zints strenger Typ 15)
    CHECK_EQ(symbology_id("ean-8"), 13);
    CHECK_EQ(symbology_id("15"), 15);
    CHECK_EQ(symbology_id("HIBC128"), 98);
    CHECK_EQ(symbology_id(" 71 "), 71);
    CHECK(throws_code([] { symbology_id("GIROCODE"); }, "BARCODE_UNKNOWN_TYPE"));
    CHECK(throws_code([] { symbology_id("999"); }, "BARCODE_UNKNOWN_TYPE"));
    const auto cur = type_names(false), all = type_names(true);
    CHECK(std::find(cur.begin(), cur.end(), "QRCODE") != cur.end());
    CHECK(std::find(cur.begin(), cur.end(), "EANX") == cur.end());
    CHECK(std::find(all.begin(), all.end(), "EANX (alt)") != all.end());

    CHECK_EQ(encode_text("Grüße €", "ISO-8859-1"), std::string("Gr\xFC\xDF" "e ?"));
    CHECK_EQ(encode_text("Grüße €", "Windows-1252"), std::string("Gr\xFC\xDF" "e \x80"));
    CHECK_EQ(encode_text("48 65 6c", "Hex"), std::string("Hel"));
    CHECK_EQ(encode_text("SGVsbG8=", "base64"), std::string("Hello"));
    CHECK_EQ(encode_text("Grüße", ""), std::string("Grüße"));
    CHECK(throws_code([] { encode_text("x", "EBCDIC"); }, "INVALID_PARAMETER"));

    // Lesbarkeit unabhängig von Zint prüfen (Apple Vision)
    Options q;
    q.type = "QRCODE";
    q.text = "BCD\n002\n1\nSCT\n\nTestempfänger GmbH\nDE02120300000000202051\nEUR12.34\n\n\nRE-2026-0001";
    q.option1 = 2;  // EPC: Fehlerkorrektur M
    q.scale = 4;
    const Bitmap qr = generate(q);
    CHECK(qr.width == qr.height && qr.width > 100);
    CHECK(detected(qr, q.text, "QR"));
    Options u = q;
    u.text = "Grüße aus Köln – 5 €";
    CHECK(detected(generate(u), u.text, "QR"));

    Options e;
    e.type = "EAN13";
    e.text = "400638133393";
    e.scale = 3;
    CHECK(detected(generate(e), "4006381333931", "EAN13"));
    e.type = "EANX";  // Altname wie in MBS-Aufrufen
    CHECK(detected(generate(e), "4006381333931", "EAN13"));

    Options e6 = e;  // 6-stellige Belegnummer mit "EAN13": EAN-8 wie bei MBS
    e6.text = "100001";
    CHECK(detected(generate(e6), "01000016", "EAN8"));
    Options pdf;
    pdf.type = "PDF417";
    // ASCII: Umlaute gehen wie bei MBS als UTF-8-Bytes ohne ECI hinein; Leser deuten sie oft als Latin-1.
    pdf.text = "RE-2026-0042 Lieferschein";
    pdf.scale = 3;
    CHECK(detected(generate(pdf), pdf.text, "PDF417"));

    Options c;
    c.type = "CODE128";
    c.text = "gFM-12345";
    c.scale = 3;
    const Bitmap c128 = generate(c);
    CHECK(detected(c128, "gFM-12345", "128"));
    Options d;
    d.type = "DATAMATRIX";
    d.text = "Lieferschein 4711";
    d.scale = 5;
    CHECK(detected(generate(d), "Lieferschein 4711", "DataMatrix"));

    // Fehlerkorrektur L ergibt bei langem Text ein kleineres Symbol als H
    Options lo = q, hi = q;
    lo.text = hi.text = std::string(120, 'A') + "0123456789";
    lo.option1 = 1;
    hi.option1 = 4;
    CHECK(generate(lo).width < generate(hi).width);
    // Skalierung, Drehung, feste Größe, Klartext, Transparenz
    Options s1 = c, s2 = c;
    s1.scale = 1;
    s2.scale = 2;
    CHECK_EQ(generate(s2).width, 2 * generate(s1).width);
    Options r = c;
    r.rotation = 90;
    const Bitmap rot = generate(r);
    CHECK(rot.width == c128.height && rot.height == c128.width);
    // Breite/Höhe wie MBS: Symbolbreite in Modulen (× 2 × Skalierung Pixel), Balkenhöhe in X-Einheiten
    Options fx = c;
    fx.scale = 1;
    fx.width = 300;
    fx.height = 100;
    const Bitmap fixed = generate(fx);
    CHECK_EQ(fixed.width, 600);
    CHECK_EQ(fixed.height, 216);  // 2 × 100 Balken + 16 Klartext
    Options qf = q;
    qf.scale = 1;
    qf.width = qf.height = 1000;  // 2D-Codes bestimmen ihre Größe selbst
    CHECK_EQ(generate(qf).width, generate([&] { Options x = q; x.scale = 1; return x; }()).width);
    Options nt = c;
    nt.showText = 0;
    CHECK(generate(nt).height < c128.height);
    Options tr = c;
    tr.transparent = 1;
    const Bitmap trb = generate(tr);
    // Ohne Ruhezone ist Pixel (0,0) der erste Strich; bei Zint-Skalierung 3 (6 px je Modul) beginnt die erste Lücke bei x = 12 (Startzeichen 2-1-1-…)
    CHECK(px_is(trb, 0, 0, 0, 0, 0, 255) && trb.px(12, 0)[3] == 0 && !trb.opaque());
    CHECK(c128.opaque() && px_is(c128, 0, 0, 0, 0, 0, 255) && px_is(c128, 12, 0, 255, 255, 255, 255));
    Options inv = c;
    inv.transparent = 2;
    const Bitmap invb = generate(inv);
    CHECK(px_is(invb, 0, 0, 255, 255, 255, 255) && px_is(invb, 12, 0, 0, 0, 0, 255));
    Options inv3 = c;
    inv3.transparent = 3;
    const Bitmap inv3b = generate(inv3);
    CHECK(px_is(inv3b, 0, 0, 255, 255, 255, 255) && inv3b.px(12, 0)[3] == 0);

    Options bad = e;
    bad.text = "abc";
    CHECK(throws_code([&] { generate(bad); }, "BARCODE_ERROR"));
    Options empty = c;
    empty.text.clear();
    CHECK(throws_code([&] { generate(empty); }, "MISSING_PARAMETER"));
    Options br = c;
    br.rotation = 45;
    CHECK(throws_code([&] { generate(br); }, "INVALID_PARAMETER"));
}

void test_ocr() {
    using namespace gfm::image;
    CHECK(ocr_languages("deu+eng") == std::vector<std::string>({"de-DE", "en-US"}));
    CHECK(ocr_languages("") == std::vector<std::string>({"de-DE"}));
    CHECK(ocr_languages("de-DE, DEU") == std::vector<std::string>({"de-DE"}));
    if (!codecs_available()) return;
    const Bitmap page = gfm::testprobe::render_text("Rechnung Nr. 2026-0042\nGesamtbetrag 1.234,56 EUR", 900, 200, 32);
    const std::string text = ocr_text(page, "deu", false);
    CHECK(text.find("Rechnung") != std::string::npos);
    CHECK(text.find("1.234,56") != std::string::npos);
    CHECK(text.find('\r') != std::string::npos);  // zwei Zeilen
    if (text.find("Rechnung") == std::string::npos) std::printf("   OCR: %s\n", text.c_str());
    CHECK(throws_code([&] { ocr_text(page, "tlh", false); }, "OCR_ERROR"));
}


// ============================================================================ PDF
namespace pdftest {
using namespace gfm::pdf;

std::string cii(const std::string& guideline) {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<rsm:CrossIndustryInvoice xmlns:rsm=\"urn:un:unece:uncefact:data:standard:CrossIndustryInvoice:100\" "
           "xmlns:ram=\"urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:100\">"
           "<rsm:ExchangedDocumentContext><ram:GuidelineSpecifiedDocumentContextParameter><ram:ID>" + guideline +
           "</ram:ID></ram:GuidelineSpecifiedDocumentContextParameter></rsm:ExchangedDocumentContext>"
           "<rsm:ExchangedDocument><ram:ID>TEST-0001</ram:ID><ram:TypeCode>380</ram:TypeCode></rsm:ExchangedDocument>"
           "</rsm:CrossIndustryInvoice>\n";
}

// Klassisches Mini-PDF von Hand (eine Seite, Inhalt unkomprimiert)
std::string handmade(const std::string& extraTrailer = "") {
    std::vector<std::string> objs = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R /Annots [<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] >>] >>",
        "<< /Length 23 >>\nstream\n0 0 1 rg 10 10 50 50 re f\nendstream",
        "<< /Title (Test \\(Klammern\\) \\344) /Producer <FEFF00670046004D> /CreationDate (D:20261209101500+01'00') >>"};
    std::string out = "%PDF-1.4\n";
    std::vector<size_t> off;
    for (size_t k = 0; k < objs.size(); ++k) {
        off.push_back(out.size());
        out += std::to_string(k + 1) + " 0 obj\n" + objs[k] + "\nendobj\n";
    }
    const size_t x = out.size();
    out += "xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n";
    char line[32];
    for (size_t o : off) { std::snprintf(line, sizeof line, "%010zu 00000 n \n", o); out += line; }
    out += "trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root 1 0 R /Info 5 0 R" + extraTrailer +
           " >>\nstartxref\n" + std::to_string(x) + "\n%%EOF\n";
    return out;
}

// PDF 1.5 mit Objekt-Stream und Querverweis-Stream (PNG-Prädiktor "Up"), wie moderne Erzeuger sie schreiben
std::string with_xref_stream() {
    const std::vector<std::string> inner = {"<< /Type /Catalog /Pages 2 0 R >>",
                                            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
                                            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 300] /Contents 4 0 R >>"};
    std::string head, body;
    for (size_t k = 0; k < inner.size(); ++k) {
        head += std::to_string(k + 1) + " " + std::to_string(body.size()) + " ";
        body += inner[k] + "\n";
    }
    const std::string objstm = deflate(head + body);
    std::string out = "%PDF-1.5\n%\xE2\xE3\xCF\xD3\n";
    const size_t o4 = out.size();
    const std::string content = "1 0 0 rg 20 20 100 100 re f";
    out += "4 0 obj\n<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content + "\nendstream\nendobj\n";
    const size_t o5 = out.size();
    out += "5 0 obj\n<< /Type /ObjStm /N 3 /First " + std::to_string(head.size()) + " /Filter /FlateDecode /Length " +
           std::to_string(objstm.size()) + " >>\nstream\n" + objstm + "\nendstream\nendobj\n";
    const size_t o6 = out.size();
    // Zeilen: Typ (1 Byte), Feld 2 (2 Byte), Feld 3 (1 Byte)
    std::vector<std::array<unsigned, 3>> rows = {{0, 0, 255}, {2, 5, 0}, {2, 5, 1}, {2, 5, 2},
                                                 {1, static_cast<unsigned>(o4), 0}, {1, static_cast<unsigned>(o5), 0},
                                                 {1, static_cast<unsigned>(o6), 0}};
    std::string raw;
    std::array<unsigned char, 4> prev{};
    for (const auto& r : rows) {
        const std::array<unsigned char, 4> cur = {static_cast<unsigned char>(r[0]), static_cast<unsigned char>(r[1] >> 8),
                                                  static_cast<unsigned char>(r[1] & 0xFF), static_cast<unsigned char>(r[2])};
        raw += '\x02';
        for (int k = 0; k < 4; ++k) raw += static_cast<char>(static_cast<unsigned char>(cur[k] - prev[k]));
        prev = cur;
    }
    const std::string xs = deflate(raw);
    out += "6 0 obj\n<< /Type /XRef /Size 7 /W [1 2 1] /Root 1 0 R /Filter /FlateDecode /DecodeParms << /Predictor 12 /Columns 4 >> /Length " +
           std::to_string(xs.size()) + " >>\nstream\n" + xs + "\nendstream\nendobj\nstartxref\n" + std::to_string(o6) + "\n%%EOF\n";
    return out;
}

// PDF aus Objekttexten (Nummern ab 1, Katalog = 1) mit stimmenden Querverweisen
std::string from_objects(const std::vector<std::string>& objs) {
    std::string out = "%PDF-1.7\n%\xE2\xE3\xCF\xD3\n";
    std::vector<size_t> off;
    for (size_t k = 0; k < objs.size(); ++k) {
        off.push_back(out.size());
        out += std::to_string(k + 1) + " 0 obj\n" + objs[k] + "\nendobj\n";
    }
    const size_t x = out.size();
    out += "xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n";
    char line[32];
    for (size_t o : off) { std::snprintf(line, sizeof line, "%010zu 00000 n \n", o); out += line; }
    out += "trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root 1 0 R >>\nstartxref\n" + std::to_string(x) +
           "\n%%EOF\n";
    return out;
}

std::string stream_obj(const std::string& dict, const std::string& data) {
    return "<< " + dict + " /Length " + std::to_string(data.size()) + " >>\nstream\n" + data + "\nendstream";
}

// Eine Seite (Objekte 1–4), weitere Objekte ab Nummer 5
std::string mini(const std::string& catExtra, const std::string& pageExtra, const std::string& content,
                 const std::vector<std::string>& more = {}, const std::string& contentDict = "") {
    std::vector<std::string> objs = {
        "<< /Type /Catalog /Pages 2 0 R " + catExtra + " >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R " + pageExtra + " >>",
        stream_obj(contentDict, content)};
    objs.insert(objs.end(), more.begin(), more.end());
    return from_objects(objs);
}

// ICC-Kopf genügt für die Prüfung (Geräteklasse, Farbraum, Version)
std::string fake_icc(const char* cls, const char* cs) {
    std::string h(132, '\0');
    h[8] = 2;
    h.replace(12, 4, cls);
    h.replace(16, 4, cs);
    h.replace(36, 4, "acsp");
    return h;
}

}  // namespace pdftest

void test_pdf_basics() {
    using namespace gfm::pdf;
    using namespace pdftest;
    // Texte und Datumsangaben
    CHECK(text_to_utf8("Gr\xFC\xDF" "e \xA0") == "Grüße €");
    CHECK(text_to_utf8(std::string("\xFE\xFF\x00\x67\x00\x46\x00\x4D", 8)) == "gFM");
    CHECK(utf8_to_text("Grüße €") == "Gr\xFC\xDF" "e \xA0");
    CHECK(text_to_utf8(utf8_to_text("請求書 №1")) == "請求書 №1");
    CHECK(utf8_to_text("請求書").compare(0, 2, "\xFE\xFF") == 0);
    CHECK(date_to_iso("D:20261209153000+01'00'") == "2026-12-09T15:30:00+01:00");
    CHECK(date_to_iso("D:20261209153000Z") == "2026-12-09T15:30:00Z");
    CHECK(date_to_iso("D:2026") == "2026-01-01T00:00:00");
    CHECK(date_to_iso("Montag") == "");
    CHECK(iso_to_pdf_date("2026-12-09T15:30:00+01:00") == "D:20261209153000+01'00'");
    CHECK(iso_to_pdf_date("2026-12-09T15:30:00Z") == "D:20261209153000Z");
    CHECK(date_to_iso(iso_to_pdf_date("2026-07-01T08:05:09-04:30")) == "2026-07-01T08:05:09-04:30");
    // Filter mit bekannten Beispielen (ASCII85 aus Python base64.a85encode, LZW aus PDF 32000 Abschnitt 7.4.4.2)
    {
        const Object a85 = Object::stream({{"Filter", Object::name("ASCII85Decode")}}, "87cURD]i,\"Ebo7~>");
        const Object hex = Object::stream({{"Filter", Object::name("AHx")}}, "48 61 6c6C6f>");
        const Object lzw = Object::stream({{"Filter", Object::name("LZWDecode")}},
                                          std::string("\x80\x0B\x60\x50\x22\x0C\x0C\x85\x01", 9));
        const Object rl = Object::stream({{"Filter", Object::name("RunLengthDecode")}}, std::string("\x02" "abc\xFE" "x\x80", 7));
        const Object chain = Object::stream({{"Filter", Object::array({Object::name("AHx"), Object::name("Fl")})}}, [] {
            const std::string z = deflate("Kette");
            std::string h;
            for (unsigned char c : z) { char b[3]; std::snprintf(b, sizeof b, "%02x", c); h += b; }
            return h + ">";
        }());
        const Document d = Document::parse(handmade());
        CHECK(d.decode(a85) == "Hello World");
        CHECK(d.decode(hex) == "Hallo");
        CHECK(d.decode(lzw) == "-----A---B");
        CHECK(d.decode(rl) == "abcxxx");
        CHECK(d.decode(chain) == "Kette");
        CHECK(throws_code([&] { d.decode(Object::stream({{"Filter", Object::name("JBIG2Decode")}}, "x")); }, "PDF_UNSUPPORTED"));
        CHECK(inflate(deflate(std::string(100000, 'a'))) == std::string(100000, 'a'));
        CHECK(throws_code([] { inflate(deflate(std::string(5000, 'a')), 1000); }, "PDF_TOO_LARGE"));
    }
    // Handgeschriebenes PDF
    const Document d = Document::parse(handmade());
    CHECK(d.header_version() == "1.4");
    CHECK(!d.repaired());
    CHECK(d.page_count() == 1);
    CHECK(d.catalog().get("Type") && d.catalog().get("Type")->is_name("Catalog"));
    const Object info = d.info();
    CHECK(info.get("Title") && text_to_utf8(info.get("Title")->s) == "Test (Klammern) ä");
    CHECK(info.get("Producer") && text_to_utf8(info.get("Producer")->s) == "gFM");
    CHECK(serialize(Object::name("A b#")) == "/A#20b#23");
    CHECK(serialize(Object::string("a(b)\\")) == "(a\\(b\\)\\\\)");
    CHECK(serialize(Object::string("\x01\xFF")) == "<01FF>");
    CHECK(serialize(Object::real(-0.0000001)) == "0");
    CHECK(serialize(Object::real(12.5)) == "12.5");
    // Schreiben und wieder lesen
    const std::string w = d.write({}, d.trailer());
    const Document d2 = Document::parse(w);
    CHECK(d2.page_count() == 1 && !d2.repaired() && d2.header_version() == "1.7");
    CHECK(text_to_utf8(d2.info().get("Title")->s) == "Test (Klammern) ä");
    CHECK(gfm::testprobe::cg_page_count(w) == (gfm::testprobe::kHasProbe ? 1 : -1));
    // Querverweis-Stream und Objekt-Stream
    const std::string xs = with_xref_stream();
    const Document d3 = Document::parse(xs);
    CHECK(!d3.repaired());
    CHECK(d3.page_count() == 1);
    CHECK(d3.catalog().get("Pages") && d3.catalog().get("Pages")->is(Object::Type::Ref));
    const std::string w3 = d3.write({}, d3.trailer());
    CHECK(w3.find("ObjStm") == std::string::npos && w3.find("/XRef") == std::string::npos);
    CHECK(Document::parse(w3).page_count() == 1);
    if (gfm::testprobe::kHasProbe) {
        CHECK(gfm::testprobe::cg_page_count(xs) == 1);  // Apple liest die Vorlage auch
        CHECK(same_pixels(gfm::testprobe::cg_render(xs, 1, 1), gfm::testprobe::cg_render(w3, 1, 1)));
    }
    // Defekter Querverweis → Reparatur
    std::string broken = handmade();
    broken.replace(broken.rfind("startxref\n") + 10, 3, "999");
    const Document d4 = Document::parse(broken);
    CHECK(d4.repaired() && d4.page_count() == 1);
    std::string shifted = handmade();
    shifted.insert(9, "% eingefügt, alle Offsets falsch\n");
    const Document d5 = Document::parse(shifted);
    CHECK(d5.page_count() == 1);
    // Ablehnungen
    CHECK(throws_code([] { Document::parse("Hallo"); }, "PDF_NOT_A_PDF"));
    CHECK(throws_code([] { Document::parse(""); }, "PDF_NOT_A_PDF"));
    CHECK(throws_code([] { Document::parse(handmade(" /Encrypt << /Filter /Standard >>")); }, "PDF_ENCRYPTED"));
    CHECK(throws_code([] { Document::parse("%PDF-1.4\nnichts\n%%EOF"); }, "PDF_PARSE_ERROR"));
    // Verschachtelungsbombe
    CHECK(throws_code([] { Document::parse("%PDF-1.4\n1 0 obj\n" + std::string(5000, '[') + "\nendobj\ntrailer << /Root 1 0 R >>\n%%EOF"); },
                      "PDF_PARSE_ERROR"));
}

void test_pdf_profiles_and_icc() {
    using namespace gfm::pdf;
    using namespace pdftest;
    struct Case { const char* id; const char* level; const char* file; const char* rel; const char* family; };
    const Case cases[] = {
        {"urn:factur-x.eu:1p0:minimum", "MINIMUM", "factur-x.xml", "Data", "factur-x"},
        {"urn:factur-x.eu:1p0:basicwl", "BASIC WL", "factur-x.xml", "Data", "factur-x"},
        {"urn:cen.eu:en16931:2017#compliant#urn:factur-x.eu:1p0:basic", "BASIC", "factur-x.xml", "Alternative", "factur-x"},
        {"urn:cen.eu:en16931:2017", "EN 16931", "factur-x.xml", "Alternative", "factur-x"},
        {"urn:cen.eu:en16931:2017#conformant#urn:factur-x.eu:1p0:extended", "EXTENDED", "factur-x.xml", "Alternative", "factur-x"},
        {"urn:cen.eu:en16931:2017#compliant#urn:xeinkauf.de:kosit:xrechnung_3.0", "XRECHNUNG", "xrechnung.xml", "Alternative", "factur-x"},
        {"urn:cen.eu:en16931:2017#compliant#urn:zugferd.de:2p0:basic", "BASIC", "zugferd-invoice.xml", "Alternative", "zugferd2"},
        {"urn:zugferd.de:2p0:minimum", "MINIMUM", "zugferd-invoice.xml", "Data", "zugferd2"},
    };
    for (const Case& c : cases) {
        const Profile p = detect_profile(cii(c.id));
        CHECK(p.level == c.level && p.filename == c.file && p.relationship == c.rel && p.family == c.family);
        if (p.level != c.level) std::printf("   Profil %s → %s\n", c.id, p.level.c_str());
    }
    const std::string z1 =
        "<rsm:CrossIndustryDocument xmlns:rsm=\"urn:ferd:CrossIndustryDocument:invoice:1p0\" "
        "xmlns:ram=\"urn:un:unece:uncefact:data:standard:ReusableAggregateBusinessInformationEntity:12\">"
        "<rsm:SpecifiedExchangedDocumentContext><ram:GuidelineSpecifiedDocumentContextParameter>"
        "<ram:ID>urn:ferd:CrossIndustryDocument:invoice:1p0:basic</ram:ID></ram:GuidelineSpecifiedDocumentContextParameter>"
        "</rsm:SpecifiedExchangedDocumentContext></rsm:CrossIndustryDocument>";
    const Profile p1 = detect_profile(z1);
    CHECK(p1.family == "zugferd1" && p1.level == "BASIC" && p1.filename == "ZUGFeRD-invoice.xml");
    CHECK(throws_code([] { detect_profile("<Invoice xmlns=\"urn:oasis:names:specification:ubl:schema:xsd:Invoice-2\"/>"); },
                      "EINVOICE_UNKNOWN_PROFILE"));
    CHECK(throws_code([] { detect_profile(cii("urn:irgendwas")); }, "EINVOICE_UNKNOWN_PROFILE"));
    CHECK(throws_code([] { detect_profile("<a>"); }, "XML_PARSE_ERROR"));
    // ICC: Kopf und Größe stimmen
    const std::string icc = srgb_icc();
    auto be = [&](size_t o) {
        return static_cast<uint32_t>(static_cast<unsigned char>(icc[o]) << 24 | static_cast<unsigned char>(icc[o + 1]) << 16 |
                                     static_cast<unsigned char>(icc[o + 2]) << 8 | static_cast<unsigned char>(icc[o + 3]));
    };
    CHECK(be(0) == icc.size());
    CHECK(icc.compare(36, 4, "acsp") == 0 && icc.compare(16, 4, "RGB ") == 0 && icc.compare(12, 4, "mntr") == 0);
    CHECK(be(128) == 9);  // Tags: desc, cprt, wtpt, rXYZ, gXYZ, bXYZ, rTRC, gTRC, bTRC
    bool inside = true;
    for (uint32_t k = 0; k < be(128); ++k) inside = inside && be(132 + 12 * k + 4) + be(132 + 12 * k + 8) <= icc.size();
    CHECK(inside);
}

void test_pdf_einvoice() {
    using namespace gfm::pdf;
    using namespace pdftest;
    const std::string xml = cii("urn:cen.eu:en16931:2017");
    PdfaOptions o;
    o.now = "2026-12-09T12:00:00+01:00";
    o.lang = "de-DE";
    // Handgeschriebene Vorlage
    const PdfaResult r = make_pdfa3(handmade(), xml, o);
    CHECK(r.profile.level == "EN 16931" && r.pages == 1);
    CHECK(r.annotationsFixed == 1);
    const Document d = Document::parse(r.pdf);
    CHECK(!d.repaired());
    const std::vector<Attachment> att = attachments(d);
    CHECK(att.size() == 1);
    if (!att.empty()) {
        CHECK(att[0].name == "factur-x.xml" && att[0].filename == "factur-x.xml");
        CHECK(att[0].mimeType == "text/xml" && att[0].relationship == "Alternative");
        CHECK(att[0].inNameTree && att[0].inAF);
        CHECK(att[0].size == static_cast<long long>(xml.size()) && att[0].modDate == "2026-12-09T12:00:00+01:00");
        CHECK(d.decode(att[0].stream) == xml);
    }
    const XmpIds ids = read_xmp_ids(d);
    CHECK(ids.pdfaPart == "3" && ids.pdfaConformance == "B");
    CHECK(ids.invoiceFile == "factur-x.xml" && ids.invoiceLevel == "EN 16931" && ids.invoiceVersion == "1.0");
    const Object info = d.info();
    CHECK(text_to_utf8(info.get("Title")->s) == "Test (Klammern) ä");
    CHECK(text_to_utf8(info.get("Producer")->s) == "gFM; gFM Core");
    CHECK(info.get("ModDate")->s == "D:20261209120000+01'00'");
    CHECK(info.get("CreationDate")->s == "D:20261209101500+01'00'");
    const Object cat = d.catalog();
    CHECK(cat.get("Lang") && cat.get("Lang")->s == "de-DE");
    CHECK(cat.get("OutputIntents") && d.resolve(*cat.get("OutputIntents")).arr->size() == 1);
    CHECK(d.trailer().get("ID") && d.trailer().get("ID")->arr->size() == 2);
    // Zweiter Lauf auf dem Ergebnis: Anhang wird ersetzt, nicht verdoppelt
    const PdfaResult r2 = make_pdfa3(r.pdf, cii("urn:cen.eu:en16931:2017#compliant#urn:xeinkauf.de:kosit:xrechnung_3.0"), o);
    const std::vector<Attachment> att2 = attachments(Document::parse(r2.pdf));
    CHECK(att2.size() == 2);  // factur-x.xml bleibt (anderer Name), xrechnung.xml kommt hinzu
    const PdfaResult r3 = make_pdfa3(r.pdf, xml, o);
    CHECK(attachments(Document::parse(r3.pdf)).size() == 1);
    // Profil überschreiben, ungültiges Profil
    PdfaOptions o2 = o;
    o2.level = "basic wl";
    CHECK(make_pdfa3(handmade(), xml, o2).profile.relationship == "Data");
    o2.level = "GOLD";
    CHECK(throws_code([&] { make_pdfa3(handmade(), xml, o2); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { make_pdfa3(handmade(), "<Invoice/>", o); }, "EINVOICE_UNKNOWN_PROFILE"));
    // Nicht eingebettete Schrift → klare Ablehnung; unvollständiges /CIDSet → entfernt
    {
        std::string withFont = handmade();
        const std::string page = "/Contents 4 0 R";
        withFont.replace(withFont.find(page), page.size(),
                         "/Contents 4 0 R /Resources << /Font << /F1 << /Type /Font /Subtype /Type1 /BaseFont /Helvetica >> >> >>");
        withFont.replace(withFont.find("startxref\n") + 10, 3, "999");  // Offsets stimmen nicht mehr → Reparatur
        CHECK(fonts_not_embedded(Document::parse(withFont)) == std::vector<std::string>({"Helvetica"}));
        CHECK(throws_code([&] { make_pdfa3(withFont, xml, o); }, "PDF_FONTS_NOT_EMBEDDED"));
        std::string withSet = handmade();
        withSet.replace(withSet.find(page), page.size(),
                        "/Contents 4 0 R /Resources << /Font << /F1 6 0 R >> >>");
        withSet.replace(withSet.find("xref\n"), 0,
                        "6 0 obj\n<< /Type /Font /Subtype /TrueType /BaseFont /ABCDEF+Test /FontDescriptor 7 0 R >>\nendobj\n"
                        "7 0 obj\n<< /Type /FontDescriptor /FontName /ABCDEF+Test /FontFile2 4 0 R /CIDSet 4 0 R /CharSet (/a/b) >>\nendobj\n");
        withSet.replace(withSet.find("startxref\n") + 10, 3, "999");
        CHECK(fonts_not_embedded(Document::parse(withSet)).empty());
        const PdfaResult rs = make_pdfa3(withSet, xml, o);
        CHECK(rs.fontSetsRemoved == 1);
        const Document ds = Document::parse(rs.pdf);
        bool clean = true;
        for (int n : ds.object_numbers()) {
            const Object x = ds.object({n, 0});
            if (x.get("CIDSet") || x.get("CharSet")) clean = false;
        }
        CHECK(clean);
    }
    // Ohne XML: nur PDF/A
    const PdfaResult plain = make_pdfa3(handmade(), "", o);
    CHECK(attachments(Document::parse(plain.pdf)).empty());
    CHECK(read_xmp_ids(Document::parse(plain.pdf)).pdfaPart == "3");
    // Quartz-PDF (wie FileMaker Pro auf dem Mac): Darstellung bleibt pixelgleich, Apple findet den Anhang
    if (gfm::testprobe::kHasProbe) {
        const std::string q = gfm::testprobe::make_pdf({"Rechnung 2026-0042\nMusterfirma GmbH · Teststraße 1\nSumme: 1.234,56 €",
                                                        "Seite 2\nZahlbar innerhalb 14 Tagen"},
                                                       "Rechnung 2026-0042");
        const Document qd = Document::parse(q);
        CHECK(qd.page_count() == 2);
        const PdfaResult qr = make_pdfa3(q, xml, o);
        CHECK(gfm::testprobe::cg_page_count(qr.pdf) == 2);
        CHECK(same_pixels(gfm::testprobe::cg_render(q, 1, 1.5), gfm::testprobe::cg_render(qr.pdf, 1, 1.5)));
        CHECK(same_pixels(gfm::testprobe::cg_render(q, 2, 1.5), gfm::testprobe::cg_render(qr.pdf, 2, 1.5)));
        const auto cga = gfm::testprobe::cg_attachments(qr.pdf);
        CHECK(cga.size() == 1 && cga[0].first == "factur-x.xml" && cga[0].second == xml);
        CHECK(text_to_utf8(Document::parse(qr.pdf).info().get("Title")->s) == "Rechnung 2026-0042");
    }
}

// PDF/A-Prüfung fremder PDFs: Befunde, sichere Korrekturen, Ausgabeprofil der Vorlage (seit 0.15.1)
void test_pdfa_conformance() {
    using namespace gfm::pdf;
    using namespace pdftest;
    PdfaOptions o;
    o.now = "2026-12-17T12:00:00+01:00";
    auto codes = [](const std::vector<PdfaIssue>& v) {
        std::set<std::string> c;
        for (const PdfaIssue& i : v) c.insert(i.code);
        return c;
    };
    auto has = [&](const std::vector<PdfaIssue>& v, const char* c) { return codes(v).count(c) > 0; };
    // Saubere Vorlage: möglich, nur das Druck-Flag der Link-Anmerkung wird gesetzt
    {
        const PdfaReport r = check_pdfa3(handmade(), o);
        CHECK(r.possible() && r.problems.empty() && r.pages == 1);
        CHECK(codes(r.fixes) == std::set<std::string>({"ANNOTATION_FLAGS"}));
        CHECK(r.outputIntentSource == "builtin" && r.outputComponents == 3 && r.outputIntent == "sRGB IEC61966-2.1");
        CHECK(make_pdfa3(handmade(), "", o).fixes.size() == 1);
        CHECK(issues_json(r.fixes).find("\"code\":\"ANNOTATION_FLAGS\"") != std::string::npos);
    }
    // CMYK ohne CMYK-Profil: abgelehnt (mit Seite); mit CMYK-Profil möglich; ungeeignetes Profil
    {
        const std::string cmyk = mini("", "", "0 0 0 1 k 10 10 50 50 re f");
        const PdfaReport r = check_pdfa3(cmyk, o);
        CHECK(!r.possible() && has(r.problems, "DEVICE_CMYK"));
        CHECK(!r.problems.empty() && r.problems[0].pages == std::vector<int>({1}));
        CHECK(throws_code([&] { make_pdfa3(cmyk, "", o); }, "PDF_PDFA_NOT_POSSIBLE"));
        PdfaOptions oc = o;
        oc.icc = fake_icc("prtr", "CMYK");
        CHECK(check_pdfa3(cmyk, oc).possible() && check_pdfa3(cmyk, oc).outputIntentSource == "parameter");
        CHECK(has(check_pdfa3(handmade(), oc).problems, "DEVICE_RGB"));  // 0 0 1 rg mit CMYK-Profil
        oc.icc = fake_icc("scnr", "RGB ");
        CHECK(throws_code([&] { check_pdfa3(cmyk, oc); }, "INVALID_PARAMETER"));
    }
    // Nur benutzte Farbräume zählen; Sonderfarbe mit CMYK-Ersatz; Bild; Inline-Bild mit "EI" in den Daten
    {
        const std::string res = "/Resources << /ColorSpace << /CS0 [/Separation /Gold /DeviceCMYK 5 0 R] >> >>";
        const std::string fn = "<< /FunctionType 2 /Domain [0 1] /C0 [0 0 0 0] /C1 [0 0.2 1 0] /N 1 >>";
        CHECK(check_pdfa3(mini("", res, "0 g 10 10 50 50 re f", {fn}), o).possible());
        CHECK(has(check_pdfa3(mini("", res, "/CS0 cs 1 scn 10 10 50 50 re f", {fn}), o).problems, "DEVICE_CMYK"));
        const std::string img = mini("", "/Resources << /XObject << /Im1 5 0 R >> >>", "q 50 0 0 50 0 0 cm /Im1 Do Q",
                                     {stream_obj("/Type /XObject /Subtype /Image /Width 1 /Height 1 /ColorSpace /DeviceCMYK "
                                                 "/BitsPerComponent 8 /Interpolate true /Alternates []",
                                                 std::string(4, '\0'))});
        const PdfaReport ri = check_pdfa3(img, o);
        CHECK(has(ri.problems, "DEVICE_CMYK") && has(ri.fixes, "IMAGE_INTERPOLATE") && has(ri.fixes, "IMAGE_ALTERNATES"));
        const std::string inl = mini("", "", "q BI /W 8 /H 1 /CS /G /BPC 8 ID a EI \x80\x81\x82 EI Q 0 0 0 1 k");
        CHECK(codes(check_pdfa3(inl, o).problems) == std::set<std::string>({"DEVICE_CMYK"}));
        CHECK(has(check_pdfa3(mini("", "", "10 10 m 20 20 l S foo"), o).problems, "CONTENT_OPERATOR"));
        CHECK(has(check_pdfa3(mini("", "", "BI /W 1 /H 1 /CS /RGB /BPC 8 /F /LZW ID abc EI"), o).problems,
                  "INLINE_IMAGE_FILTER"));
    }
    // Formular: Feld mit JavaScript und Erscheinungsbild wird bereinigt; ohne Erscheinungsbild und signiert abgelehnt
    {
        const std::string form = mini(
            "/AcroForm << /Fields [5 0 R] /NeedAppearances true /XFA 7 0 R >>", "/Annots [5 0 R]", "",
            {"<< /Type /Annot /Subtype /Widget /FT /Tx /T (Name) /Rect [10 10 100 30] /F 4 /AP << /N 6 0 R /D 6 0 R >> "
             "/AA << /K << /S /JavaScript /JS (1) >> >> /A << /S /JavaScript /JS (app.alert\\(1\\)) >> >>",
             stream_obj("/Type /XObject /Subtype /Form /BBox [0 0 90 20]", "0 g 0 0 90 20 re f"), stream_obj("", "<xdp/>")});
        const PdfaReport r = check_pdfa3(form, o);
        CHECK(r.possible());
        for (const char* c : {"WIDGET_ACTIONS", "FORM_NEED_APPEARANCES", "FORM_XFA", "APPEARANCE_STATES"}) CHECK(has(r.fixes, c));
        const std::string out = make_pdfa3(form, "", o).pdf;
        CHECK(out.find("JavaScript") == std::string::npos && out.find("/XFA") == std::string::npos &&
              out.find("NeedAppearances") == std::string::npos);
        CHECK(check_pdfa3(out, o).fixes.empty());  // zweiter Lauf: nichts mehr zu tun
        const std::string noAp = mini("/AcroForm << /Fields [5 0 R] >>", "/Annots [5 0 R]", "",
                                      {"<< /Type /Annot /Subtype /Widget /FT /Tx /T (Name) /Rect [10 10 100 30] /F 4 >>"});
        CHECK(has(check_pdfa3(noAp, o).problems, "APPEARANCE_MISSING"));
        const std::string sig = mini("/AcroForm << /Fields [5 0 R] /SigFlags 3 >>", "/Annots [5 0 R]", "",
                                     {"<< /Type /Annot /Subtype /Widget /FT /Sig /T (Sig) /Rect [0 0 0 0] /F 4 /V 6 0 R >>",
                                      "<< /Type /Sig /Filter /Adobe.PPKLite /Contents <00> /ByteRange [0 1 2 3] >>"});
        CHECK(has(check_pdfa3(sig, o).problems, "SIGNED"));
        try {
            make_pdfa3(sig, "", o);
            CHECK(false);
        } catch (const gfm::Error& e) {
            CHECK(e.code == "PDF_PDFA_NOT_POSSIBLE");
            CHECK(e.detail.find("\"SIGNED\"") != std::string::npos);
        }
        CHECK(has(check_pdfa3(mini("/AcroForm << /Fields [] /XFA 5 0 R >>", "", "", {stream_obj("", "<xdp/>")}), o).problems,
                  "FORM_XFA_ONLY"));
    }
    // Aktionen: JavaScript und Programmstart weg, Web-Link bleibt (ohne JavaScript-Folgeaktion)
    {
        const std::string act = mini(
            "/OpenAction << /S /JavaScript /JS (x) >> /AA << /WC << /S /JavaScript /JS (y) >> >> /Names << /JavaScript 7 0 R >>",
            "/AA << /O << /S /JavaScript /JS (z) >> >> /Annots [5 0 R 6 0 R]", "",
            {"<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] /F 4 /A << /S /Launch /F (calc.exe) >> >>",
             "<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] /F 4 /A << /S /URI /URI (https://example.org) "
             "/Next << /S /JavaScript /JS (n) >> >> >>",
             "<< /Names [(a) << /S /JavaScript /JS (w) >>] >>"});
        const PdfaReport r = check_pdfa3(act, o);
        CHECK(r.possible());
        for (const char* c : {"ACTIONS", "DOCUMENT_ACTIONS", "DOCUMENT_JAVASCRIPT", "PAGE_ACTIONS"}) CHECK(has(r.fixes, c));
        const std::string out = make_pdfa3(act, "", o).pdf;
        CHECK(out.find("JavaScript") == std::string::npos && out.find("Launch") == std::string::npos);
        CHECK(out.find("example.org") != std::string::npos);
    }
    // Ausgeblendete Anmerkung entfällt, Multimedia-Anmerkung verhindert PDF/A
    {
        const PdfaResult r = make_pdfa3(
            mini("", "/Annots [5 0 R]", "", {"<< /Type /Annot /Subtype /Square /Rect [0 0 10 10] /F 2 >>"}), "", o);
        CHECK(has(r.fixes, "ANNOTATION_HIDDEN") && r.pdf.find("/Square") == std::string::npos);
        CHECK(has(check_pdfa3(mini("", "/Annots [5 0 R]", "", {"<< /Type /Annot /Subtype /Movie /Rect [0 0 10 10] /F 4 >>"}), o)
                      .problems,
                  "ANNOTATION_TYPE"));
    }
    // Ebenen: Name ergänzt, AS entfernt, Reihenfolge vollständig
    {
        const PdfaResult r = make_pdfa3(mini("/OCProperties << /OCGs [5 0 R 6 0 R] /D << /Order [5 0 R] /AS [] >> >>", "", "",
                                             {"<< /Type /OCG /Name (A) >>", "<< /Type /OCG /Name (B) >>"}),
                                        "", o);
        CHECK(has(r.fixes, "OPTIONAL_CONTENT"));
        const Document d = Document::parse(r.pdf);
        const Object ocp = d.resolve(*d.catalog().get("OCProperties"));
        const Object dd = d.resolve(*ocp.get("D"));
        CHECK(dd.get("Name") && !dd.get("AS") && d.resolve(*dd.get("Order")).arr->size() == 2);
    }
    // Anhang der Vorlage ohne Beziehung, MIME-Typ und Verknüpfung; dazu die Rechnungsdaten
    {
        const std::string att = mini("/Names << /EmbeddedFiles << /Names [(notiz.txt) 5 0 R] >> >>", "", "",
                                     {"<< /Type /Filespec /F (notiz.txt) /EF << /F 6 0 R >> >>",
                                      stream_obj("/Type /EmbeddedFile", "Hallo")});
        const PdfaResult r = make_pdfa3(att, cii("urn:cen.eu:en16931:2017"), o);
        for (const char* c : {"ATTACHMENT_NAMES", "ATTACHMENT_RELATIONSHIP", "ATTACHMENT_MIME", "ATTACHMENT_ASSOCIATION"})
            CHECK(has(r.fixes, c));
        const std::vector<Attachment> a = attachments(Document::parse(r.pdf));
        CHECK(a.size() == 2);
        for (const Attachment& x : a) {
            CHECK(x.inAF && x.inNameTree);
            if (x.filename == "notiz.txt")
                CHECK(x.relationship == "Unspecified" && x.mimeType == "application/octet-stream");
        }
    }
    // LZW-Inhalt wird zu Flate, Seiten-Metadaten entfallen, Transferfunktionen; ungültige Zahl zählt als Operator
    {
        const std::string lzwContent("\x80\x0C\x04\x10\x21\x88\x80\xE4\x67\x10\x0C\x60\x90\x21\xAC\x32\x04\x72\x32\x88\x0C\xD0\x10",
                                     23);  // "0 0 1 rg 10 10 50 50 re f"
        CHECK(has(check_pdfa3(mini("", "", "-----A---B"), o).problems, "CONTENT_OPERATOR"));
        const PdfaResult r = make_pdfa3(mini("", "/Metadata 5 0 R", lzwContent,
                                             {stream_obj("/Type /Metadata /Subtype /XML", "<x:xmpmeta xmlns:x='adobe:ns:meta/'/>")},
                                             "/Filter /LZWDecode"),
                                        "", o);
        CHECK(has(r.fixes, "STREAM_LZW") && has(r.fixes, "METADATA"));
        const Document d = Document::parse(r.pdf);
        const Object pages = d.resolve(*d.catalog().get("Pages"));
        const Object page = d.resolve((*d.resolve(*pages.get("Kids")).arr)[0]);
        const Object content = d.resolve(*page.get("Contents"));
        CHECK(content.get("Filter") && content.get("Filter")->is_name("FlateDecode") && d.decode(content) == "0 0 1 rg 10 10 50 50 re f");
        CHECK(!page.get("Metadata"));
        const PdfaReport t = check_pdfa3(
            mini("", "/Resources << /ExtGState << /GS1 5 0 R /GS2 6 0 R >> >>", "/GS1 gs /GS2 gs",
                 {"<< /Type /ExtGState /TR /Identity >>", "<< /Type /ExtGState /TR 7 0 R >>",
                  "<< /FunctionType 2 /Domain [0 1] /C0 [0] /C1 [1] /N 1 >>"}),
            o);
        CHECK(has(t.fixes, "TRANSFER_IDENTITY") && codes(t.problems) == std::set<std::string>({"TRANSFER_FUNCTION"}));
    }
    // Ausgabeprofil der Vorlage (PDF/X mit CMYK-Profil) wird übernommen; PDF/X-Kennung bleibt mit demselben Profil
    {
        const std::string x =
            mini("/OutputIntents [<< /Type /OutputIntent /S /GTS_PDFX /OutputConditionIdentifier (FOGRA39) "
                 "/DestOutputProfile 5 0 R >>]",
                 "", "0 0 0 1 k 10 10 50 50 re f", {stream_obj("/N 4", fake_icc("prtr", "CMYK"))});
        const PdfaReport r = check_pdfa3(x, o);
        CHECK(r.possible() && r.outputIntentSource == "pdf" && r.outputComponents == 4 && r.outputIntent == "FOGRA39");
        const Document d = Document::parse(make_pdfa3(x, "", o).pdf);
        const Object ois = d.resolve(*d.catalog().get("OutputIntents"));
        CHECK(ois.is(Object::Type::Array) && ois.arr->size() == 2);
        if (ois.is(Object::Type::Array) && ois.arr->size() == 2) {
            const Object a = d.resolve((*ois.arr)[0]), b = d.resolve((*ois.arr)[1]);
            CHECK(a.get("S")->is_name("GTS_PDFA1") && b.get("S")->is_name("GTS_PDFX"));
            CHECK(a.get("DestOutputProfile")->ref.num == b.get("DestOutputProfile")->ref.num);
        }
    }
    // Schriften fehlen: weiterhin PDF_FONTS_NOT_EMBEDDED, Detail nennt auch die übrigen Befunde
    {
        const std::string f = mini("", "/Resources << /Font << /F1 << /Type /Font /Subtype /Type1 /BaseFont /Helvetica >> >> >>",
                                   "BT /F1 12 Tf 0 0 0 1 k (x) Tj ET");
        try {
            make_pdfa3(f, "", o);
            CHECK(false);
        } catch (const gfm::Error& e) {
            CHECK(e.code == "PDF_FONTS_NOT_EMBEDDED");
            CHECK(e.detail.find("DEVICE_CMYK") != std::string::npos);
        }
        const PdfaReport r = check_pdfa3(f, o);
        CHECK(!r.possible() && r.fontsNotEmbedded == std::vector<std::string>({"Helvetica"}));
    }
}

// Zufällig beschädigte PDFs: nie abstürzen, nur gfm::Error (deterministischer Zufall)
// Bilder → PDF (Scan unter Windows): je Bild eine Seite, Größe aus dpi; eigener Leser und Apple lesen es
void test_image_pdf() {
    using namespace gfm::pdf;
    using gfm::image::Bitmap;
    Bitmap color(300, 200, 255, 0, 0);  // links rot, rechts blau
    for (int y = 0; y < 200; ++y)
        for (int x = 150; x < 300; ++x) { uint8_t* q = color.px(x, y); q[0] = 0; q[2] = 255; }
    Bitmap bw(200, 100);  // weiß mit schwarzem Quadrat
    for (int y = 20; y < 80; ++y)
        for (int x = 20; x < 80; ++x) { uint8_t* q = bw.px(x, y); q[0] = q[1] = q[2] = 0; }
    Bitmap gray(100, 100, 128, 128, 128);
    std::vector<ImagePage> pages;
    auto add = [&](const Bitmap& b, double dpi) {
        ImagePage p;
        p.width = b.width; p.height = b.height; p.rgba = b.rgba; p.dpiX = p.dpiY = dpi;
        pages.push_back(p);
    };
    add(color, 150);
    add(bw, 100);
    add(gray, 72);
    if (gfm::image::codecs_available()) {
        const std::vector<uint8_t> j = gfm::image::encode(color, "jpeg", 90, 300);
        ImagePage p;
        p.jpeg.assign(reinterpret_cast<const char*>(j.data()), j.size());
        p.dpiX = p.dpiY = 300;
        int w = 0, h = 0, c = 0;
        CHECK(jpeg_info(p.jpeg, w, h, c) && w == 300 && h == 200 && c == 3);
        pages.push_back(p);
    }
    const std::string pdf = images_to_pdf(pages, "gFM Core Test (Scan)");
    const Document doc = Document::parse(pdf);
    CHECK(doc.page_count() == static_cast<int>(pages.size()));
    CHECK(pdf.find("/MediaBox [0 0 144.00 96.00]") != std::string::npos);   // 300 × 200 px bei 150 dpi
    CHECK(pdf.find("/BitsPerComponent 1") != std::string::npos);            // Schwarz-Weiß als 1 Bit
    CHECK(pdf.find("/DeviceGray /BitsPerComponent 8") != std::string::npos); // Grau als 8 Bit
    CHECK(pdf.find("/MediaBox [0 0 72.00 48.00]") != std::string::npos || !gfm::image::codecs_available());  // JPEG 300 dpi
    if (gfm::testprobe::kHasProbe) {
        CHECK(gfm::testprobe::cg_page_count(pdf) == static_cast<int>(pages.size()));
        const Bitmap r1 = gfm::testprobe::cg_render(pdf, 1, 150.0 / 72.0);
        CHECK(r1.width == 300 && r1.height == 200);
        const uint8_t* l = r1.px(40, 100);
        const uint8_t* r = r1.px(260, 100);
        CHECK(l[0] > 200 && l[2] < 60 && r[0] < 60 && r[2] > 200);
        const Bitmap r2 = gfm::testprobe::cg_render(pdf, 2, 1.0);
        CHECK(r2.width == 144 && r2.px(36, 36)[0] < 40 && r2.px(130, 60)[0] > 215);  // 200 px bei 100 dpi = 144 pt
    }
    CHECK(throws_code([] { images_to_pdf({}, "x"); }, "INVALID_PARAMETER"));
    ImagePage broken;
    broken.jpeg = "kein jpeg";
    CHECK(throws_code([&] { images_to_pdf({broken}, "x"); }, "INVALID_PARAMETER"));
}

void test_pdf_fuzz() {
    using namespace gfm::pdf;
    std::vector<std::string> seeds = {pdftest::handmade(), pdftest::with_xref_stream()};
    if (gfm::testprobe::kHasProbe) seeds.push_back(gfm::testprobe::make_pdf({"Fuzz äöü €"}, "Fuzz"));
    seeds.push_back(make_pdfa3(seeds[0], pdftest::cii("urn:cen.eu:en16931:2017"), PdfaOptions{}).pdf);
    uint32_t state = 12345;
    auto rnd = [&](uint32_t n) { state = state * 1664525u + 1013904223u; return n ? (state >> 8) % n : 0; };
    int foreign = 0, parsed = 0;
    for (int it = 0; it < 3000; ++it) {
        std::string s = seeds[rnd(static_cast<uint32_t>(seeds.size()))];
        const uint32_t kind = rnd(4);
        if (kind == 0) s.resize(rnd(static_cast<uint32_t>(s.size())));
        else if (kind == 1)
            for (uint32_t k = 0, n = 1 + rnd(8); k < n; ++k) s[rnd(static_cast<uint32_t>(s.size()))] = static_cast<char>(rnd(256));
        else if (kind == 2) {
            static const char* tokens[] = {"<<", ">>", "[", "]", "(", ")", "R", "obj", "endobj", "stream", "endstream",
                                           "/Length 99999", "-1", "0 0 R", "xref", "trailer", "%%EOF", "/Filter /FlateDecode"};
            s.insert(rnd(static_cast<uint32_t>(s.size())), std::string(" ") + tokens[rnd(18)] + " ");
        } else {
            const uint32_t a = rnd(static_cast<uint32_t>(s.size())), b = rnd(static_cast<uint32_t>(s.size()));
            s.erase(std::min(a, b), std::max(a, b) - std::min(a, b) > 64 ? 64 : std::max(a, b) - std::min(a, b));
        }
        try {
            const Document d = Document::parse(s);
            ++parsed;
            d.page_count();
            for (const Attachment& a : attachments(d))
                if (a.stream.is(Object::Type::Stream)) d.decode(a.stream);
            read_xmp_ids(d);
            make_pdfa3(s, "", PdfaOptions{});
            check_pdfa3(s, PdfaOptions{});
        } catch (const gfm::Error&) {
        } catch (const std::exception& e) {
            ++foreign;
            std::printf("   Fuzz %d: fremde Ausnahme %s\n", it, e.what());
        }
    }
    CHECK(foreign == 0);
    CHECK(parsed > 300);  // ein guter Teil bleibt lesbar (Reparatur)
    std::printf("   PDF-Fuzz: 3000 Varianten, %d lesbar\n", parsed);
}

#include "biz_tests.inc"
#include "ai_tests.inc"
#include "workflow_tests.inc"
#if !defined(GFM_NO_LICENSE)
#include "license_tests.inc"
#endif

// Einstellungen und Texte des Einstellungsdialogs (seit 0.15.0)
void test_typeahead() {
    namespace ta = gfm::typeahead;
    // Feste Nummern: Stichproben, die sich nie ändern dürfen (gespeicherte Formeln hängen daran)
    CHECK_EQ(ta::number_of("Archive.Extract"), short(1001));
    CHECK_EQ(ta::number_of("Core.Version"), short(1039));
    CHECK_EQ(ta::number_of("EInvoice.Create"), short(1053));
    CHECK_EQ(ta::number_of("PDF.CheckPDFA"), short(1143));
    CHECK_EQ(ta::number_of("XML.XPathAll"), short(1211));
    CHECK_EQ(ta::number_of("Gibt.EsNicht"), short(0));
    // Tabelle: Namen und Nummern eindeutig, Nummern im erlaubten Bereich, ohne Lizenzmodul keine License.*
    std::map<std::string, int> names;
    std::map<int, int> ids;
    bool range_ok = true, license_free = true;
    for (std::size_t i = 0; i < ta::number_count(); ++i) {
        const auto& n = ta::numbers()[i];
        ++names[n.name];
        ++ids[n.id];
        if (n.id < 1001) range_ok = false;
        if (std::string(n.name).rfind("License.", 0) == 0) license_free = false;
    }
    CHECK_EQ(names.size(), ta::number_count());
    CHECK_EQ(ids.size(), ta::number_count());
    CHECK(range_ok);
#if defined(GFM_NO_LICENSE)
    CHECK(license_free);
#else
    CHECK(!license_free);
#endif
    // Funktionen, die es nicht überall gibt (NOT_SUPPORTED_ON_PLATFORM statt UNKNOWN_FUNCTION)
    CHECK_EQ(std::string(ta::elsewhere("Calendar.Access")->platforms), std::string("mac"));
    CHECK_EQ(std::string(ta::elsewhere("printer.LIST")->name), std::string("Printer.List"));
    CHECK_EQ(std::string(ta::elsewhere("Printer.List")->platforms), std::string("mac,win"));
    CHECK(ta::elsewhere("SQL.Execute") == nullptr);
    CHECK(ta::elsewhere("Gibt.EsNicht") == nullptr);
    CHECK(ta::elsewhere("") == nullptr);
    bool elsewhere_ok = true;
    for (std::size_t i = 0; i < ta::elsewhere_count(); ++i)
        if (ta::number_of(ta::elsewhere_table()[i].name) == 0) elsewhere_ok = false;
    CHECK(elsewhere_ok);
    // Name, Musteraufruf und Suchwörter
    CHECK_EQ(ta::alias_name("PDF.CheckPDFA"), std::string("GFM_PDF_CheckPDFA"));
    CHECK_EQ(ta::prototype("PDF.CheckPDFA", "PDF.CheckPDFA ( pdf { ; icc } )"), std::string("GFM_PDF_CheckPDFA ( pdf { ; icc } )"));
    CHECK_EQ(ta::prototype("Core.Version", "Core.Version"), std::string("GFM_Core_Version"));
    CHECK_EQ(ta::prototype("Calendar.Access", "Calendar.Access { ( anfordern ) }"),
             std::string("GFM_Calendar_Access { ( anfordern ) }"));
    CHECK_EQ(ta::prototype("Text.Format", "etwas anderes"), std::string("GFM_Text_Format"));
    CHECK_EQ(ta::words("PDF.CheckPDFA"), std::string("GFM PDF CheckPDFA Check PDFA PDF.CheckPDFA"));
    CHECK_EQ(ta::words("EInvoice.Create"), std::string("GFM EInvoice Create EInvoice.Create"));
    CHECK_EQ(ta::words("HTTP.GetHTTPHeader"), std::string("GFM HTTP GetHTTPHeader Get Header HTTP.GetHTTPHeader"));
}

void test_settings() {
    namespace st = gfm::settings;
    // Sprache aus der Windows-LANGID, die FileMaker in kFMXT_GetString übergibt
    CHECK_EQ(st::language_from_langid(0x0407), std::string("de"));  // Deutsch (Deutschland)
    CHECK_EQ(st::language_from_langid(0x0807), std::string("de"));  // Deutsch (Schweiz)
    CHECK_EQ(st::language_from_langid(0x0409), std::string("en"));
    CHECK_EQ(st::language_from_langid(0x040C), std::string("fr"));
    CHECK_EQ(st::language_from_langid(0x0C0A), std::string("es"));
    CHECK_EQ(st::language_from_langid(0x0410), std::string("it"));
    CHECK_EQ(st::language_from_langid(0x0413), std::string("nl"));
    CHECK_EQ(st::language_from_langid(0x0816), std::string("pt"));
    CHECK_EQ(st::language_from_langid(0x0415), std::string("pl"));
    CHECK_EQ(st::language_from_langid(0x0405), std::string("cs"));
    CHECK_EQ(st::language_from_langid(0x041F), std::string("tr"));
    CHECK_EQ(st::language_from_langid(0x0411), std::string(""));    // Japanisch: keine Plugin-Sprache
    CHECK_EQ(st::language_from_langid(0), std::string(""));
    // Wahl der Sprache
    CHECK_EQ(st::resolve_language("fr", "de", "de"), std::string("fr"));  // feste Einstellung gewinnt
    CHECK_EQ(st::resolve_language("auto", "de", "en"), std::string("de"));
    CHECK_EQ(st::resolve_language("auto", "en", "pl"), std::string("pl"));  // FileMaker gibt es nicht auf Polnisch
    CHECK_EQ(st::resolve_language("auto", "en", "cs"), std::string("cs"));
    CHECK_EQ(st::resolve_language("auto", "en", "tr"), std::string("tr"));
    CHECK_EQ(st::resolve_language("auto", "en", "fr"), std::string("en"));  // FileMaker bewusst englisch
    CHECK_EQ(st::resolve_language("auto", "", "nl"), std::string("nl"));
    CHECK_EQ(st::resolve_language("auto", "", "ja"), std::string("en"));
    CHECK_EQ(st::resolve_language("auto", "", ""), std::string("en"));
    CHECK_EQ(st::languages().size(), static_cast<size_t>(10));
    // Protokollstufen
    CHECK(st::log_allows("error", "error"));
    CHECK(!st::log_allows("warn", "error"));
    CHECK(st::log_allows("warn", "info"));
    CHECK(!st::log_allows("debug", "info"));
    CHECK(st::log_allows("debug", "debug"));
    CHECK(!st::log_allows("error", "off"));
    CHECK(st::log_allows("trace", "off"));  // Diagnose schreibt immer
    CHECK_EQ(st::log_rank("bogus"), -1);
    // settings.json lesen: ungültige Werte → Vorgabe
    {
        const st::Values v = st::from_json(R"({"language":"FR","logLevel":"warn","logMaxMB":50,"progressDelayMs":0,"x":1})");
        CHECK_EQ(v.language, std::string("fr"));
        CHECK_EQ(v.logLevel, std::string("warn"));
        CHECK_EQ(v.logMaxMB, 50);
        CHECK_EQ(v.progressDelayMs, 0);
        const st::Values w = st::from_json(R"({"language":"ja","logLevel":"loud","logMaxMB":0,"progressDelayMs":70000})");
        CHECK_EQ(w.language, std::string("auto"));
        CHECK_EQ(w.logLevel, std::string("debug"));
        CHECK_EQ(w.logMaxMB, 10);
        CHECK_EQ(w.progressDelayMs, 500);
        const st::Values r = st::from_json(st::to_json(v));
        CHECK(r.language == v.language && r.logLevel == v.logLevel && r.logMaxMB == v.logMaxMB &&
              r.progressDelayMs == v.progressDelayMs);
        CHECK_EQ(st::from_json("kaputt").logLevel, std::string("debug"));
    }
#if !defined(_WIN32)
    // set() speichert in einem Testordner (HOME umgebogen), Engine-Ordner aufräumen
    {
        namespace fs = std::filesystem;
        const char* oldHome = std::getenv("HOME");
        const std::string saved = oldHome ? oldHome : "";
        const fs::path home = fs::temp_directory_path() / ("gfm-settings-test-" + std::to_string(std::rand()));
        fs::create_directories(home);
        setenv("HOME", home.c_str(), 1);
#if !defined(__APPLE__)
        const char* oldXdg = std::getenv("XDG_CONFIG_HOME");
        const std::string savedXdg = oldXdg ? oldXdg : "";
        unsetenv("XDG_CONFIG_HOME");
#endif
        st::reload();
        CHECK_EQ(st::get().logLevel, std::string("debug"));
        st::set("LogLevel", "warn");
        st::set("progressDelayMs", "250,0");
        st::set("language", "cs");
        auto rejected = [](const char* n, const char* v) {
            try {
                st::set(n, v);
            } catch (const gfm::Error& e) {
                return e.code == "INVALID_PARAMETER";
            }
            return false;
        };
        CHECK(rejected("logLevel", "laut"));
        CHECK(rejected("language", "ja"));
        CHECK(rejected("logMaxMB", "0"));
        CHECK(rejected("progressDelayMs", "-1"));
        CHECK(rejected("farbe", "blau"));
        st::reload();
        const st::Values v = st::get();
        CHECK_EQ(v.logLevel, std::string("warn"));
        CHECK_EQ(v.progressDelayMs, 250);
        CHECK_EQ(v.language, std::string("cs"));
        CHECK_EQ(st::ui_language(), std::string("cs"));
        CHECK(fs::exists(fs::u8path(st::settings_path())));
        st::set("trace", "1");
        CHECK(st::trace());
        st::set("trace", "off");
        CHECK(!st::trace());
        // Engines: <config>/engines/<Version>
        const fs::path eng = fs::u8path(st::config_dir()) / "engines";
        for (const char* ver : {"0.14.7", "0.14.8", "0.15.0"}) {
            fs::create_directories(eng / ver);
            std::ofstream(eng / ver / "gfm-mail-engine") << std::string(1000, 'x');
        }
        const auto folders = st::engine_folders("0.15.0");
        CHECK_EQ(folders.size(), static_cast<size_t>(3));
        int current = 0;
        for (const auto& f : folders) current += f.current ? 1 : 0;
        CHECK_EQ(current, 1);
        CHECK_EQ(st::delete_old_engine_folders("0.15.0"), 2);
        CHECK(fs::exists(eng / "0.15.0"));
        CHECK(!fs::exists(eng / "0.14.7"));
        // freigegebene Programme
        std::ofstream(fs::u8path(st::allowlist_path())) << R"({"programs":[{"path":"/usr/bin/true","sha256":"ab"},{"path":"/bin/echo"}]})";
        CHECK_EQ(st::allowed_programs().size(), static_cast<size_t>(2));
        std::error_code ec;
        fs::remove_all(home, ec);
        setenv("HOME", saved.c_str(), 1);
#if !defined(__APPLE__)
        if (!savedXdg.empty()) setenv("XDG_CONFIG_HOME", savedXdg.c_str(), 1);
#endif
        st::reload();
    }
    // Ohne HOME (FileMaker Server unter Linux startet seine Dienste so): Heimatordner aus der Benutzerdatenbank
    {
        const char* oldHome = std::getenv("HOME");
        const std::string saved = oldHome ? oldHome : "";
#if !defined(__APPLE__)
        const char* oldXdg = std::getenv("XDG_CONFIG_HOME");
        const std::string savedXdg = oldXdg ? oldXdg : "";
        unsetenv("XDG_CONFIG_HOME");
#endif
        unsetenv("HOME");
        CHECK(!st::config_dir().empty());
        CHECK(!st::log_dir().empty());
        // Heimatordner nicht vorhanden → Ersatzordner neben dem Programm (hier: neben gfm_unit_tests), angelegt mit 0700
        namespace fs = std::filesystem;
        const std::string fb = st::fallback_config_dir();
        std::error_code fec;
        CHECK(!fb.empty());
        CHECK(!fs::exists(fs::u8path(fb)));
        setenv("HOME", "/gfm-gibt-es-nicht", 1);
        CHECK_EQ(st::config_dir(), fb);
        CHECK(fs::is_directory(fs::u8path(fb)));
        CHECK((fs::status(fs::u8path(fb), fec).permissions() & fs::perms::all) == fs::perms::owner_all);
#if defined(__APPLE__)
        CHECK_EQ(st::log_dir(), (fs::u8path(fb) / "Logs").u8string());
#else
        CHECK_EQ(st::log_dir(), (fs::u8path(fb) / "logs").u8string());
#endif
        // ein vorhandener Ersatzordner bleibt, auch wenn der Heimatordner wieder nutzbar ist
        if (!saved.empty()) {
            setenv("HOME", saved.c_str(), 1);
            CHECK_EQ(st::config_dir(), fb);
            fs::remove_all(fs::u8path(fb), fec);
            CHECK(st::config_dir() != fb);
            CHECK(!fs::exists(fs::u8path(fb)));
        }
        fs::remove_all(fs::u8path(fb), fec);
        if (!saved.empty()) setenv("HOME", saved.c_str(), 1);
#if !defined(__APPLE__)
        if (!savedXdg.empty()) setenv("XDG_CONFIG_HOME", savedXdg.c_str(), 1);
#endif
    }
#endif
    // Texte: jeder Schlüssel in jeder Sprache
    int missing = 0;
    for (const std::string& k : gfm::i18n::keys())
        for (const std::string& l : st::languages())
            if (!gfm::i18n::complete(l, k)) {
                ++missing;
                std::printf("   fehlt: %s/%s\n", l.c_str(), k.c_str());
            }
    CHECK_EQ(missing, 0);
    CHECK(gfm::i18n::keys().size() > 50);
    CHECK_EQ(gfm::i18n::text("de", "cancel"), std::string("Abbrechen"));
    CHECK_EQ(gfm::i18n::text("en", "cancel"), std::string("Cancel"));
    CHECK_EQ(gfm::i18n::text("xx", "cancel"), std::string("Cancel"));        // unbekannte Sprache → Englisch
    CHECK_EQ(gfm::i18n::text("de", "gibt.es.nicht"), std::string("gibt.es.nicht"));
    CHECK_EQ(gfm::i18n::language_name("cs"), std::string("\xC4\x8C" "e\xC5\xA1tina"));
    CHECK_EQ(gfm::i18n::site_url("de", ""), std::string("https://gofilemaker.de/plugins/gfm-core/"));
    CHECK_EQ(gfm::i18n::site_url("fr", "dokumentation/"), std::string("https://gofilemaker.de/fr/plugins/gfm-core/dokumentation/"));
    // Platzhalter %1/%2 bleiben in allen Übersetzungen erhalten
    for (const char* k : {"info.functions.value", "engines.old", "engines.confirm", "set.language.auto", "engines.current", "allow.count"})
        for (const std::string& l : st::languages()) {
            const std::string de = gfm::i18n::text("de", k), t = gfm::i18n::text(l, k);
            for (const char* ph : {"%1", "%2"})
                if ((de.find(ph) != std::string::npos) != (t.find(ph) != std::string::npos)) {
                    std::printf("   Platzhalter %s fehlt: %s/%s\n", ph, l.c_str(), k);
                    CHECK(false);
                }
        }
}

void test_archive_paths() {
    using gfm::archive::safe_relative;
    CHECK_EQ(safe_relative("a/./b/"), std::string("a/b"));
    CHECK_EQ(safe_relative("bin\\tool"), std::string("bin/tool"));
    CHECK_EQ(safe_relative("./"), std::string(""));
    for (const char* bad : {"/etc/passwd", "../x", "a/../../x", "C:/x", "a/\x01b"}) {
        bool thrown = false;
        try {
            safe_relative(bad);
        } catch (const gfm::Error& e) {
            thrown = e.code == "ARCHIVE_UNSAFE_PATH";
        }
        CHECK(thrown);
    }
}

int main(int argc, char** argv) {
    // Hilfsmodus für tools/archiv-pruefung.py: Archiv entpacken → JSON {format, files, folders, links, bytes} oder Fehler
    //   gfm_unit_tests --entpacken <archiv> <zielordner>
    if (argc == 4 && std::string(argv[1]) == "--entpacken") {
        FILE* f = std::fopen(argv[2], "rb");
        if (!f) return 2;
        std::vector<uint8_t> data;
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) data.insert(data.end(), buf, buf + n);
        std::fclose(f);
        try {
            const gfm::archive::Result r = gfm::archive::extract(data.data(), data.size(), argv[3]);
            std::printf("{\"format\":\"%s\",\"files\":%zu,\"folders\":%zu,\"links\":%zu,\"bytes\":%llu}\n", r.format.c_str(),
                        r.files, r.folders, r.links, static_cast<unsigned long long>(r.bytes));
            return 0;
        } catch (const gfm::Error& e) {
            std::printf("%s\n", gfm::error_json(e, "Archive.Extract").c_str());
            return 1;
        }
    }
    // Hilfsmodus für tools/bild-vergleich.py: Text als PNG zeichnen (Testvorlage für die Texterkennung)
    //   gfm_unit_tests --textbild <text mit \n> <breite> <höhe> <schriftgröße> <ausgabe.png>
    if (argc == 7 && std::string(argv[1]) == "--textbild") {
        std::string text = argv[2];
        for (size_t p = 0; (p = text.find("\\n", p)) != std::string::npos;) text.replace(p, 2, "\n");
        const Bitmap b = gfm::testprobe::render_text(text, std::atoi(argv[3]), std::atoi(argv[4]), std::atof(argv[5]));
        const std::vector<uint8_t> png = gfm::image::encode(b, "png", 90, 300);
        FILE* f = std::fopen(argv[6], "wb");
        if (!f) return 2;
        std::fwrite(png.data(), 1, png.size(), f);
        std::fclose(f);
        return 0;
    }
    // Hilfsmodus: QR-Rechnung zur Sichtprüfung → <präfix>.pdf, <präfix>.svg, <präfix>.png (Quartz-Rendering)
    //   gfm_unit_tests --swissqr <rechnung.json> <präfix> [optionen-json]
    if ((argc == 4 || argc == 5) && std::string(argv[1]) == "--swissqr") {
        try {
            std::ifstream in(argv[2], std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const gfm::json::Value opt = argc == 5 ? gfm::json::parse(argv[4]) : gfm::json::Value();
            const std::string payload = gfm::biz::swissqr_payload(gfm::json::parse(text));
            const auto o = gfm::biz::swissqr::bill_options(opt.is(gfm::json::Value::Type::Object) ? &opt : nullptr);
            gfm::barcode::Options q;
            q.type = "QRCODE";
            q.text = payload;
            q.option1 = 2;
            const gfm::barcode::Modules m = gfm::barcode::modules(q);
            gfm::biz::swissqr::Matrix mx;
            mx.size = m.width;
            mx.dark = m.dark;
            const std::string prefix = argv[3];
            const std::string pdf = gfm::biz::swissqr::bill_pdf(payload, mx, o);
            std::ofstream(prefix + ".pdf", std::ios::binary) << pdf;
            std::ofstream(prefix + ".svg", std::ios::binary) << gfm::biz::swissqr::bill_svg(payload, mx, o);
            const std::vector<uint8_t> png = gfm::image::encode_png(gfm::testprobe::cg_render(pdf, 1, 3), 216);
            std::ofstream(prefix + ".png", std::ios::binary).write(reinterpret_cast<const char*>(png.data()), png.size());
            std::printf("%s\n", gfm::biz::swissqr::read_json(payload).c_str());
            return 0;
        } catch (const gfm::Error& e) {
            std::printf("%s\n", gfm::error_json(e, "SwissQR.Bill").c_str());
            return 1;
        }
    }
    // Hilfsmodus: Barcodes in einem PNG lesen (Apple Vision) → JSON-Liste [[Symbologie, Inhalt], …]
    if (argc == 3 && std::string(argv[1]) == "--lesen") {
        FILE* f = std::fopen(argv[2], "rb");
        if (!f) return 2;
        std::vector<uint8_t> data;
        for (int ch; (ch = std::fgetc(f)) != EOF;) data.push_back(static_cast<uint8_t>(ch));
        std::fclose(f);
        std::vector<std::string> items;
        try {
            for (const auto& [sym, text] : gfm::testprobe::detect_barcodes(gfm::image::decode(data.data(), data.size()).bitmap))
                items.push_back(gfm::json::array({gfm::json::quote(sym), gfm::json::quote(text)}));
        } catch (const gfm::Error& e) {
            std::printf("{\"fehler\":%s}\n", gfm::json::quote(e.what()).c_str());
            return 1;
        }
        std::printf("%s\n", gfm::json::array(items).c_str());
        return 0;
    }
    // Hilfsmodi für tools/pdf-pruefung.py
    //   --pdf-erzeugen <ausgabe.pdf> <titel> <seite1> [<seite2> …]   (Quartz, wie FileMaker Pro auf dem Mac)
    //   --pdfa <eingabe.pdf> <xml-datei|-> <ausgabe.pdf> [profil]      → JSON mit Profil
    //   --pdf-anhaenge <eingabe.pdf>                                   → JSON (unsere Bibliothek und Apple CGPDF)
    if (argc >= 4 && std::string(argv[1]) == "--pdf-erzeugen") {
        std::vector<std::string> pages;
        for (int k = 4; k < argc; ++k) {
            std::string p = argv[k];
            for (size_t q = 0; (q = p.find("\\n", q)) != std::string::npos;) p.replace(q, 2, "\n");
            pages.push_back(p);
        }
        if (pages.empty()) pages.push_back("Leer");
        const std::string pdf = gfm::testprobe::make_pdf(pages, argv[3]);
        FILE* f = std::fopen(argv[2], "wb");
        if (!f || pdf.empty()) return 2;
        std::fwrite(pdf.data(), 1, pdf.size(), f);
        std::fclose(f);
        return 0;
    }
    auto slurp = [](const char* path, std::string& out) {
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        char buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
        std::fclose(f);
        return true;
    };
    if ((argc == 5 || argc == 6) && std::string(argv[1]) == "--pdfa") {
        std::string pdf, xml;
        if (!slurp(argv[2], pdf) || (std::string(argv[3]) != "-" && !slurp(argv[3], xml))) return 2;
        try {
            gfm::pdf::PdfaOptions o;
            if (argc == 6) o.level = argv[5];
            o.producer = std::string("gFM Core ") + "Test";
            const gfm::pdf::PdfaResult r = gfm::pdf::make_pdfa3(pdf, xml, o);
            FILE* f = std::fopen(argv[4], "wb");
            if (!f) return 2;
            std::fwrite(r.pdf.data(), 1, r.pdf.size(), f);
            std::fclose(f);
            std::printf("%s\n", gfm::json::object({{"level", gfm::json::quote(r.profile.level)},
                                                   {"file", gfm::json::quote(r.profile.filename)},
                                                   {"family", gfm::json::quote(r.profile.family)},
                                                   {"pages", gfm::json::number(r.pages)},
                                                   {"annotationsFixed", gfm::json::number(r.annotationsFixed)},
                                                   {"fixes", gfm::pdf::issues_json(r.fixes)}}).c_str());
        } catch (const gfm::Error& e) {
            std::printf("%s\n", gfm::error_json(e, "pdfa").c_str());
            return 1;
        }
        return 0;
    }
    // --pdfa-pruefen <eingabe.pdf> [icc]  → JSON wie PDF.CheckPDFA
    if ((argc == 3 || argc == 4) && std::string(argv[1]) == "--pdfa-pruefen") {
        std::string pdf;
        gfm::pdf::PdfaOptions o;
        if (!slurp(argv[2], pdf) || (argc == 4 && !slurp(argv[3], o.icc))) return 2;
        try {
            const gfm::pdf::PdfaReport r = gfm::pdf::check_pdfa3(pdf, o);
            std::vector<std::string> fonts;
            for (const std::string& f : r.fontsNotEmbedded) fonts.push_back(gfm::json::quote(f));
            std::printf("%s\n", gfm::json::object({{"possible", gfm::json::boolean(r.possible())},
                                                   {"outputIntent", gfm::json::quote(r.outputIntent)},
                                                   {"outputIntentSource", gfm::json::quote(r.outputIntentSource)},
                                                   {"fontsNotEmbedded", gfm::json::array(fonts)},
                                                   {"problems", gfm::pdf::issues_json(r.problems)},
                                                   {"fixes", gfm::pdf::issues_json(r.fixes)}}).c_str());
        } catch (const gfm::Error& e) {
            std::printf("%s\n", gfm::error_json(e, "pdfa").c_str());
            return 1;
        }
        return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--pdf-anhaenge") {
        std::string pdf;
        if (!slurp(argv[2], pdf)) return 2;
        std::vector<std::string> ours, apple;
        try {
            const gfm::pdf::Document d = gfm::pdf::Document::parse(pdf);
            for (const gfm::pdf::Attachment& a : gfm::pdf::attachments(d)) {
                const std::string data = a.stream.is(gfm::pdf::Object::Type::Stream) ? d.decode(a.stream) : std::string{};
                ours.push_back(gfm::json::object({{"name", gfm::json::quote(a.name)}, {"filename", gfm::json::quote(a.filename)},
                                                  {"mimeType", gfm::json::quote(a.mimeType)},
                                                  {"relationship", gfm::json::quote(a.relationship)},
                                                  {"description", gfm::json::quote(a.description)},
                                                  {"size", gfm::json::number(static_cast<long long>(data.size()))},
                                                  {"sha256", gfm::json::quote(gfm::sha256_hex(data))}}));
            }
            const gfm::pdf::XmpIds ids = gfm::pdf::read_xmp_ids(d);
            for (const auto& [name, data] : gfm::testprobe::cg_attachments(pdf))
                apple.push_back(gfm::json::object({{"name", gfm::json::quote(name)},
                                                   {"size", gfm::json::number(static_cast<long long>(data.size()))},
                                                   {"sha256", gfm::json::quote(gfm::sha256_hex(data))}}));
            std::printf("%s\n", gfm::json::object({{"version", gfm::json::quote(d.header_version())},
                                                   {"pages", gfm::json::number(d.page_count())},
                                                   {"applePages", gfm::json::number(gfm::testprobe::cg_page_count(pdf))},
                                                   {"repaired", gfm::json::boolean(d.repaired())},
                                                   {"pdfa", gfm::json::quote(ids.pdfaPart + ids.pdfaConformance)},
                                                   {"invoiceFile", gfm::json::quote(ids.invoiceFile)},
                                                   {"invoiceLevel", gfm::json::quote(ids.invoiceLevel)},
                                                   {"attachments", gfm::json::array(ours)},
                                                   {"apple", gfm::json::array(apple)}}).c_str());
        } catch (const gfm::Error& e) {
            std::printf("%s\n", gfm::error_json(e, "anhaenge").c_str());
            return 1;
        }
        return 0;
    }
    test_utf();
    test_archive_paths();
    test_json();
    test_error_json();
    test_json_read();
#if !defined(_WIN32)
    test_process();
#endif
    test_sha256();
    test_datetime();
    test_fm_number();
    test_sql();
    test_xml();
    test_filemaker_text();
    test_image_geometry();
    test_image_ops();
    test_image_codec();
    test_header_dpi();
    test_barcode();
    test_ocr();
    test_pdf_basics();
    test_pdf_profiles_and_icc();
    test_pdf_einvoice();
    test_pdfa_conformance();
    test_pdf_fuzz();
    test_image_pdf();
    test_biz();
    test_settings();
    test_typeahead();
    test_ai();
    test_workflow();
#if !defined(GFM_NO_LICENSE)
    test_license();
#endif
    std::printf("%d Prüfungen bestanden, %d fehlgeschlagen\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
