// gFM Core – Unit-Tests der Komfortbefehle (Block 10b), eingebunden in unit_tests.cpp
// Nur synthetische Daten: Beispiel-IBANs der Spezifikationen, Test-Gläubiger-ID DE98ZZZ09999999999, erfundene Firmen.

namespace biztest {

using gfm::biz::Decimal;

const gfm::json::Value* at(const gfm::json::Value& v, const std::string& path) {
    const gfm::json::Value* cur = &v;
    size_t p = 0;
    while (cur && p <= path.size()) {
        size_t e = path.find('.', p);
        if (e == std::string::npos) e = path.size();
        const std::string key = path.substr(p, e - p);
        if (!key.empty() && key.find_first_not_of("0123456789") == std::string::npos && cur->is(gfm::json::Value::Type::Array)) {
            const size_t i = static_cast<size_t>(std::stoul(key));
            cur = i < cur->items.size() ? &cur->items[i] : nullptr;
        } else {
            cur = cur->get(key);
        }
        p = e + 1;
    }
    return cur;
}
std::string txt(const gfm::json::Value& v, const std::string& path) {
    const gfm::json::Value* x = at(v, path);
    return x ? x->text() : "<fehlt>";
}
Decimal dec(const char* s) { return Decimal::parse_or_throw(s, "test"); }
template <typename F>
bool throws_any(F f) {
    try {
        f();
    } catch (const gfm::Error&) {
        return true;
    }
    return false;
}
size_t count(const std::string& s, const std::string& what) {
    size_t n = 0;
    for (size_t p = 0; (p = s.find(what, p)) != std::string::npos; p += what.size()) ++n;
    return n;
}

}  // namespace biztest

void test_decimal() {
    using namespace biztest;
    Decimal d;
    CHECK(Decimal::parse("1234.5", d) && d.fixed(2) == "1234.50");
    CHECK(Decimal::parse("-0.005", d) && d.round(2).fixed(2) == "-0.01");  // kaufmännisch, weg von 0
    CHECK(dec("2.345").round(2).fixed(2) == "2.35");
    CHECK(dec("2.344").round(2).fixed(2) == "2.34");
    CHECK(dec("0.1") + dec("0.2") == dec("0.3"));
    CHECK((dec("286.5") * dec("0.19")).round(2) == dec("54.44"));
    CHECK(Decimal::divide(Decimal(1), Decimal(3), 4).fixed(4) == "0.3333");
    CHECK(Decimal::parse("10.000000000000000000", d) && d == Decimal(10));  // KoSIT-Beispiele mit 18 Nachkommastellen
    CHECK(Decimal::parse("1.5e2", d) && d == Decimal(150));
    CHECK(dec("12.500").trimmed().str() == "12.5");
    CHECK(!Decimal::parse("abc", d) && !Decimal::parse("", d) && !Decimal::parse("1.2.3", d));
    CHECK(throws_any([] { (void)Decimal::parse_or_throw("x", "f"); }));
}

void test_iban() {
    using namespace gfm::biz;
    const IbanInfo i = check_iban("de89 3704 0044 0532 0130 00");
    CHECK(i.valid && i.iban == "DE89370400440532013000" && i.formatted == "DE89 3704 0044 0532 0130 00");
    CHECK(i.country == "DE" && i.bankCode == "37040044" && i.account == "0532013000" && i.sepa);
    CHECK(check_iban("DE89370400440532013001").error == "CHECKSUM");
    CHECK(check_iban("DE8937040044053201300").error == "LENGTH");
    CHECK(check_iban("XX89370400440532013000").error == "COUNTRY_UNKNOWN");
    CHECK(check_iban("").error == "EMPTY");
    CHECK(check_iban("GB82WEST12345698765432").valid);
    CHECK(check_iban("CH9300762011623852957").valid);
    CHECK(check_iban("AT611904300234573201").valid);
    CHECK(iban_check_digits("DE", "370400440532013000") == "89");
    CHECK(check_bic("COBADEFFXXX") && check_bic("COBADEFF") && !check_bic("COBA") && !check_bic("COBADEF1XX"));
    CHECK(check_creditor_id("DE98ZZZ09999999999") && !check_creditor_id("DE97ZZZ09999999999"));
    CHECK(check_leitweg_id("04011000-1234512345-06") && check_leitweg_id("991-01234-38"));
    CHECK(!check_leitweg_id("04011000-1234512345-07") && !check_leitweg_id("x"));
    CHECK(rf_reference("539007547034") == "RF18539007547034");
    CHECK(check_rf_reference("RF18539007547034") && !check_rf_reference("RF18539007547035"));
    CHECK(check_qr_reference("210000000003139471430009017") && !check_qr_reference("210000000003139471430009018"));
}

void test_payment_payloads() {
    using namespace gfm::biz;
    using gfm::json::parse;
    CHECK(girocode_payload(parse(R"({"name":"Rotes Kreuz","iban":"DE89370400440532013000","amount":"12.5","text":"Spende"})")) ==
          "BCD\n002\n1\nSCT\n\nRotes Kreuz\nDE89370400440532013000\nEUR12.50\n\n\nSpende");
    CHECK(girocode_payload(parse(R"({"name":"Muster GmbH","iban":"DE89370400440532013000","bic":"COBADEFFXXX","amount":1,
                                    "purpose":"GDDS","reference":"RF18539007547034"})")) ==
          "BCD\n002\n1\nSCT\nCOBADEFFXXX\nMuster GmbH\nDE89370400440532013000\nEUR1.00\nGDDS\nRF18539007547034");
    // Referenz und Text zugleich, IBAN außerhalb SEPA, Betrag zu groß
    CHECK(throws_code([] { (void)girocode_payload(parse(R"({"name":"A","iban":"DE89370400440532013000","text":"x","reference":"RF18539007547034"})")); }, "SEPA_INVALID"));
    CHECK(throws_code([] { (void)girocode_payload(parse(R"({"name":"A","iban":"DE89370400440532013001"})")); }, "SEPA_INVALID"));
    CHECK(throws_code([] { (void)girocode_payload(parse(R"({"name":"A","iban":"DE89370400440532013000","amount":"1000000000"})")); }, "SEPA_INVALID"));

    const std::string swiss = swissqr_payload(parse(R"({"iban":"CH4431999123000889012","amount":"1949.75","currency":"CHF",
        "reference":"210000000003139471430009017","message":"Auftrag vom 15.06.2026",
        "creditor":{"name":"Robert Schneider AG","street":"Rue du Lac","buildingNumber":"1268","postcode":"2501","city":"Biel","country":"CH"},
        "debtor":{"name":"Pia-Maria Rutschmann-Schnyder","street":"Grosse Marktgasse","buildingNumber":"28","postcode":"9400","city":"Rorschach","country":"CH"}})"));
    CHECK(swiss.rfind("SPC\n0200\n1\nCH4431999123000889012\nS\nRobert Schneider AG\nRue du Lac\n1268\n2501\nBiel\nCH\n", 0) == 0);
    CHECK(swiss.find("\n1949.75\nCHF\nS\nPia-Maria Rutschmann-Schnyder\n") != std::string::npos);
    const std::string tail = "QRR\n210000000003139471430009017\nAuftrag vom 15.06.2026\nEPD";
    CHECK(swiss.size() > tail.size() && swiss.compare(swiss.size() - tail.size(), tail.size(), tail) == 0);
    CHECK(biztest::count(swiss, "\n") == 30);
    // QR-IBAN ohne QR-Referenz, normale IBAN mit QR-Referenz
    CHECK(throws_code([] { (void)swissqr_payload(parse(R"({"iban":"CH4431999123000889012","creditor":{"name":"A","postcode":"1","city":"B","country":"CH"}})")); }, "SEPA_INVALID"));
    CHECK(throws_code([] { (void)swissqr_payload(parse(R"({"iban":"CH9300762011623852957","reference":"210000000003139471430009017","creditor":{"name":"A","postcode":"1","city":"B","country":"CH"}})")); }, "SEPA_INVALID"));
    CHECK(sepa_text("Müller & Söhne – Straße", "epc") == "Mueller + Soehne - Strasse");
}

void test_sepa_files() {
    using namespace gfm::biz;
    using gfm::json::parse;
    const gfm::json::Value opt = parse(R"({"creationDateTime":"2026-12-10T10:00:00"})");
    const gfm::json::Value ct = parse(R"({"messageId":"TEST-1","initiatingParty":"Muster GmbH",
        "debtor":{"name":"Muster GmbH","iban":"DE89370400440532013000","bic":"COBADEFFXXX"},"executionDate":"2026-12-15",
        "payments":[{"amount":"100.00","creditor":{"name":"Lieferant AG","iban":"DE02120300000000202051"},"remittance":"Rechnung 4711","endToEndId":"R4711"},
                    {"amount":"0.10","creditor":{"name":"Zweiter Lieferant","iban":"AT611904300234573201"},"remittance":"Rest"}]})");
    const std::string x9 = sepa_credit_transfer(ct, &opt);
    CHECK(x9.find("urn:iso:std:iso:20022:tech:xsd:pain.001.001.09") != std::string::npos);
    CHECK(x9.find("<NbOfTxs>2</NbOfTxs>") != std::string::npos && x9.find("<CtrlSum>100.10</CtrlSum>") != std::string::npos);
    CHECK(x9.find("<ReqdExctnDt><Dt>2026-12-15</Dt></ReqdExctnDt>") != std::string::npos ||
          x9.find("<ReqdExctnDt>\n") != std::string::npos);
    CHECK(x9.find("<EndToEndId>R4711</EndToEndId>") != std::string::npos && x9.find("<EndToEndId>NOTPROVIDED</EndToEndId>") != std::string::npos);
    CHECK(x9.find("<CreDtTm>2026-12-10T10:00:00</CreDtTm>") != std::string::npos);
    CHECK(!biztest::throws_any([&] { (void)gfm::biz::xr::Doc::parse(x9, gfm::err::SepaInvalid); }));
    const gfm::json::Value opt3 = parse(R"({"version":"pain.001.001.03","creationDateTime":"2026-12-10T10:00:00","pretty":false})");
    const std::string x3 = sepa_credit_transfer(ct, &opt3);
    CHECK(x3.find("pain.001.001.03") != std::string::npos && x3.find("<ReqdExctnDt>2026-12-15</ReqdExctnDt>") != std::string::npos);
    CHECK(x3.find('\n') == x3.rfind('\n') || x3.find("\n<") == std::string::npos);  // pretty=false: keine Einrückung
    CHECK(throws_code([&] { (void)sepa_credit_transfer(parse(R"({"debtor":{"name":"A","iban":"DE89370400440532013000"},"payments":[{"amount":"-5","creditor":{"name":"B","iban":"DE02120300000000202051"}}]})"), &opt); }, "SEPA_INVALID"));
    CHECK(throws_code([&] { (void)sepa_credit_transfer(parse(R"({"debtor":{"name":"A","iban":"DE89370400440532013000"},"payments":[]})"), &opt); }, "SEPA_INVALID"));

    const gfm::json::Value dd = parse(R"({"messageId":"TEST-2","creditor":{"name":"Muster Verein","iban":"DE89370400440532013000","creditorId":"DE98ZZZ09999999999"},
        "collectionDate":"2026-12-20","sequenceType":"RCUR","localInstrument":"CORE",
        "debits":[{"amount":"49.90","mandateId":"M-001","mandateDate":"2025-01-15","debtor":{"name":"Kunde Eins","iban":"DE02120300000000202051"},"remittance":"Beitrag"}]})");
    const std::string d8 = sepa_direct_debit(dd, &opt);
    CHECK(d8.find("pain.008.001.08") != std::string::npos && d8.find("<SeqTp>RCUR</SeqTp>") != std::string::npos);
    CHECK(d8.find("<MndtId>M-001</MndtId>") != std::string::npos && d8.find("DE98ZZZ09999999999") != std::string::npos);
    CHECK(d8.find("<CtrlSum>49.90</CtrlSum>") != std::string::npos && d8.find("<Cd>CORE</Cd>") != std::string::npos);
    CHECK(!biztest::throws_any([&] { (void)gfm::biz::xr::Doc::parse(d8, gfm::err::SepaInvalid); }));
    CHECK(throws_code([&] { (void)sepa_direct_debit(parse(R"({"creditor":{"name":"A","iban":"DE89370400440532013000","creditorId":"DE97ZZZ09999999999"},"collectionDate":"2026-12-20","debits":[{"amount":"1","mandateId":"M","mandateDate":"2025-01-01","debtor":{"name":"B","iban":"DE02120300000000202051"}}]})"), &opt); }, "SEPA_INVALID"));
}

void test_bank_statements() {
    using namespace biztest;
    const std::string mt940 =
        ":20:STARTUMS\r\n:25:37040044/0532013000\r\n:28C:00001/001\r\n:60F:C261209EUR1000,00\r\n"
        ":61:2612101210D25,50NDDTNONREF\r\n:86:105?00SEPA-LASTSCHRIFT?20EREF+ABC?21SVWZ+Beitrag Dezember?32Muster Verein\r\n"
        ":61:2612101210C100,00NTRFNONREF\r\n:86:166?00GUTSCHRIFT?20SVWZ+Rechnung 4711?32Kunde GmbH\r\n:62F:C261210EUR1074,50\r\n-\r\n";
    const gfm::json::Value m = gfm::json::parse(gfm::biz::read_bank_statement(mt940, nullptr));
    CHECK(txt(m, "format") == "mt940" && txt(m, "statements.0.account.bankCode") == "37040044");
    CHECK(txt(m, "statements.0.entries.0.amount") == "-25.50" && txt(m, "statements.0.entries.0.creditDebit") == "DBIT");
    CHECK(txt(m, "statements.0.entries.0.endToEndId") == "ABC" && txt(m, "statements.0.entries.0.remittance") == "Beitrag Dezember");
    CHECK(txt(m, "statements.0.entries.1.counterparty.name") == "Kunde GmbH" && txt(m, "statements.0.balances.closing.amount") == "1074.50");
    const std::string camt =
        R"(<?xml version="1.0" encoding="UTF-8"?><Document xmlns="urn:iso:std:iso:20022:tech:xsd:camt.053.001.08"><BkToCstmrStmt>)"
        R"(<GrpHdr><MsgId>M1</MsgId><CreDtTm>2026-12-10T08:00:00</CreDtTm></GrpHdr><Stmt><Id>S1</Id><Acct><Id><IBAN>DE89370400440532013000</IBAN></Id>)"
        R"(<Ccy>EUR</Ccy></Acct><Ntry><Amt Ccy="EUR">25.50</Amt><CdtDbtInd>DBIT</CdtDbtInd><Sts><Cd>BOOK</Cd></Sts><BookgDt><Dt>2026-12-10</Dt></BookgDt>)"
        R"(<ValDt><Dt>2026-12-10</Dt></ValDt><NtryDtls><TxDtls><Refs><EndToEndId>ABC</EndToEndId></Refs><RltdPties><Cdtr><Pty><Nm>Muster Verein</Nm></Pty></Cdtr>)"
        R"(<CdtrAcct><Id><IBAN>DE02120300000000202051</IBAN></Id></CdtrAcct></RltdPties><RmtInf><Ustrd>Beitrag Dezember</Ustrd></RmtInf></TxDtls></NtryDtls>)"
        R"(</Ntry></Stmt></BkToCstmrStmt></Document>)";
    const gfm::json::Value c = gfm::json::parse(gfm::biz::read_bank_statement(camt, nullptr));
    CHECK(txt(c, "format") == "camt.053.001.08" && txt(c, "statements.0.account.iban") == "DE89370400440532013000");
    CHECK(txt(c, "statements.0.entries.0.amount") == "-25.50" && txt(c, "statements.0.entries.0.counterparty.iban") == "DE02120300000000202051");
    CHECK(throws_code([] { (void)gfm::biz::read_bank_statement("Hallo", nullptr); }, "BANK_STATEMENT_UNKNOWN_FORMAT"));
    CHECK(throws_code([] { (void)gfm::biz::read_bank_statement("<a><b></a>", nullptr); }, "BANK_STATEMENT_PARSE_ERROR"));
}

void test_text_format() {
    using namespace gfm::biz;
    using biztest::dec;
    CHECK(format_number(dec("1234.5"), "#,##0.00", "de") == "1.234,50");
    CHECK(format_number(dec("1234.5"), "#,##0.00", "en") == "1,234.50");
    CHECK(format_number(dec("-1234.5"), "#,##0.00 €", "de") == "-1.234,50 €");
    CHECK(format_number(dec("2.345"), "0.00", "de") == "2,35");
    CHECK(format_number(dec("0.19"), "0%", "de") == "19%");
    CHECK(format_number(dec("1234567.891"), "0.###", "iso") == "1234567.891");
    CHECK(format_number(dec("5"), "000", "de") == "005");
    gfm::datetime::Parts p;
    p.year = 2026;
    p.month = 12;
    p.day = 10;
    CHECK(format_date(p, "dd.MM.yyyy", "de") == "10.12.2026");
    CHECK(format_date(p, "EEEE, d. MMMM yyyy", "de") == "Donnerstag, 10. Dezember 2026");
    CHECK(format_date(p, "EEE d MMM yy", "en") == "Thu 10 Dec 26");
    CHECK(format_date(p, "iso", "de") == "2026-12-10" && format_date(p, "datev", "de") == "1012");
    CHECK(format_date(p, "'KW' ww", "de") == "KW 50");
    CHECK(is_date_pattern("dd.MM.yyyy") && !is_date_pattern("#,##0.00") && !is_date_pattern("'yyyy'"));
}

void test_text_template() {
    using namespace gfm::biz;
    using gfm::json::parse;
    TemplateOptions o;
    CHECK(render_template("Hallo {{name}}!", parse(R"({"name":"Welt"})"), o) == "Hallo Welt!");
    CHECK(render_template("{{kunde.name}}: {{betrag | #,##0.00}} €", parse(R"({"kunde":{"name":"Muster"},"betrag":1234.5})"), o) ==
          "Muster: 1.234,50 €");
    CHECK(render_template("{{#each p}}{{@number}}. {{name}}\n{{/each}}", parse(R"({"p":[{"name":"a"},{"name":"b"}]})"), o) ==
          "1. a\n2. b\n");
    CHECK(render_template("{{#if x}}ja{{else}}nein{{/if}}/{{#unless x}}u{{/unless}}", parse(R"({"x":false})"), o) == "nein/u");
    CHECK(render_template("A\n{{#if x}}\nB\n{{/if}}\nC", parse(R"({"x":true})"), o) == "A\nB\nC");  // Blockzeilen entfallen
    CHECK(render_template("{{#each l}}{{.}}{{#unless @last}}, {{/unless}}{{/each}}", parse(R"({"l":[1,2,3]})"), o) == "1, 2, 3");
    CHECK(render_template("{{! Kommentar }}{{fehlt}}x", parse("{}"), o) == "x");
    o.escape = "html";
    CHECK(render_template("{{x}}", parse(R"({"x":"<b>&\""})"), o) == "&lt;b&gt;&amp;&quot;");
    o.escape.clear();
    o.strict = true;
    CHECK(biztest::throws_any([&] { (void)render_template("{{fehlt}}", parse("{}"), o); }));
    CHECK(biztest::throws_any([&] { (void)render_template("{{#if x}}offen", parse("{}"), TemplateOptions{}); }));
}

void test_csv() {
    using namespace gfm::biz;
    using gfm::json::parse;
    CsvOptions o;
    CHECK(write_csv(parse(R"([["a","b;c"],["1","x\"y"]])"), o) == "a;\"b;c\"\r\n1;\"x\"\"y\"\r\n");
    o.header = true;
    o.decimalSeparator = ",";
    CHECK(write_csv(parse(R"([{"n":"A","b":1.5},{"n":"B","b":2}])"), o) == "n;b\r\nA;1,5\r\nB;2\r\n");
    o.columns = {"b", "n"};
    o.headerNames = {"Betrag", "Name"};
    o.lineEnd = "\n";
    o.finalLineEnd = false;
    CHECK(write_csv(parse(R"([{"n":"A","b":1.5}])"), o) == "Betrag;Name\n1,5;A");
    CsvOptions q;
    q.delimiter = "\t";
    q.quoteAll = true;
    CHECK(write_csv(parse(R"([["a","zwei\nZeilen"]])"), q) == "\"a\"\t\"zwei\nZeilen\"\r\n");
    size_t bad = 0;
    CHECK(utf8_to_single_byte("äöüß€", true, &bad) == "\xE4\xF6\xFC\xDF\x80" && bad == 0);
    CHECK(utf8_to_single_byte("a€", false, &bad) == "a?" && bad == 1);
}

void test_holidays() {
    using namespace gfm::biz;
    auto has = [](int y, const std::string& region, int m, int d) {
        for (const Holiday& h : holidays(y, region))
            if (h.month == m && h.day == d) return true;
        return false;
    };
    CHECK(holidays(2026, "DE").size() == 9);
    CHECK(has(2026, "DE", 4, 3) && has(2026, "DE", 4, 6) && has(2026, "DE", 5, 14) && has(2026, "DE", 5, 25));  // Ostern 5.4.
    CHECK(has(2026, "DE-BY", 6, 4) && has(2026, "DE-BY", 1, 6) && !has(2026, "DE", 6, 4));
    CHECK(has(2026, "DE-SN", 11, 18) && !has(2026, "DE-BY", 11, 18));  // Buß- und Bettag
    CHECK(has(2026, "DE-BE", 3, 8) && has(2026, "DE-TH", 9, 20));       // Frauentag, Weltkindertag
    CHECK(has(2026, "AT", 12, 8) && has(2026, "CH", 8, 1));
    CHECK(has(2027, "DE", 3, 26) && has(2027, "DE", 3, 29));             // Ostern 2027: 28.3.
    CHECK(!is_workday(2026, 12, 25, "DE") && is_workday(2026, 12, 10, "DE") && !is_workday(2026, 12, 12, "DE"));
    CHECK(is_workday(2026, 12, 12, "DE", "123456") && !is_workday(2026, 12, 10, "DE", "1235"));
    CHECK(days_from_civil(1970, 1, 1) == 0 && days_from_civil(2000, 3, 1) == 11017);
    int y = 0, m = 0, d = 0;
    civil_from_days(days_from_civil(2028, 2, 29) + 1, y, m, d);
    CHECK(y == 2028 && m == 3 && d == 1);
    CHECK(weekday(2026, 12, 10) == weekday(2026, 12, 3) && weekday(2026, 12, 10) != weekday(2026, 12, 11));
    CHECK(biztest::throws_any([] { (void)holidays(2026, "XX"); }));
}

namespace biztest {
const char* kInvoice = R"({"number":"RE-2026-0001","typeCode":"380","issueDate":"2026-12-10","dueDate":"2026-12-24","currency":"EUR",
 "buyerReference":"04011000-1234512345-06",
 "seller":{"name":"Muster GmbH","vatId":"DE123456789","electronicAddress":{"id":"rechnung@muster.example","scheme":"EM"},
   "contact":{"name":"Erika Muster","phone":"+49 30 123456","email":"erika@muster.example"},
   "address":{"street":"Hauptstraße 1","city":"Berlin","postcode":"10115","country":"DE"}},
 "buyer":{"name":"Stadt Beispiel","electronicAddress":{"id":"einkauf@stadt.example","scheme":"EM"},
   "address":{"street":"Rathausplatz 2","city":"Hamburg","postcode":"20095","country":"DE"}},
 "payment":{"meansCode":"58","accounts":[{"iban":"DE89370400440532013000","name":"Muster GmbH"}]},
 "paymentTerms":"Zahlbar bis 24.12.2026",
 "lines":[{"id":"1","name":"Beratung","quantity":"3","unit":"HUR","price":"95.50","taxCategory":"S","taxRate":"19"},
          {"id":"2","name":"Fachbuch","quantity":"2","unit":"H87","price":"24.95","taxCategory":"S","taxRate":"7"}]})";

size_t errors_of(const std::vector<gfm::biz::einv::Finding>& f, const std::string& rule = {}) {
    size_t n = 0;
    for (const auto& x : f)
        if (x.severity == "error" && (rule.empty() || x.rule == rule)) ++n;
    return n;
}
}  // namespace biztest

void test_einvoice() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    const gfm::json::Value inv = gfm::json::parse(kInvoice);
    gfm::biz::Problems pr;
    const gfm::json::Value full = e::complete(inv, pr);
    CHECK(txt(full, "lines.0.net") == "286.50" || txt(full, "lines.0.net") == "286.5");
    CHECK(txt(full, "taxes.0.amount") == "54.44" && txt(full, "taxes.1.amount") == "3.49");
    CHECK(txt(full, "totals.tax") == "57.93" && txt(full, "totals.payable") == "394.33");
    CHECK(errors_of(e::check(inv, "xrechnung-cii")) == 0 && errors_of(e::check(inv, "xrechnung-ubl")) == 0);
    gfm::json::Value noRef = inv;
    noRef.members.erase(std::remove_if(noRef.members.begin(), noRef.members.end(),
                                       [](const auto& kv) { return kv.first == "buyerReference"; }),
                        noRef.members.end());
    CHECK(errors_of(e::check(noRef, "xrechnung-cii"), "BR-DE-15") == 1);
    CHECK(errors_of(e::check(noRef, "zugferd-en16931")) == 0);  // Käuferreferenz nur für XRechnung Pflicht
    {   // payment ohne meansCode und ohne Konto: Create lässt BG-16 weg → in XRechnung BR-DE-1 wie bei KoSIT
        const auto ersetze = [](std::string t, const std::string& alt, const std::string& neu) {
            const size_t p = t.find(alt);
            if (p != std::string::npos) t.replace(p, alt.size(), neu);
            return t;
        };
        const std::string pay = R"("payment":{"meansCode":"58","accounts":[{"iban":"DE89370400440532013000","name":"Muster GmbH"}]})";
        CHECK(std::string(kInvoice).find(pay) != std::string::npos);
        const gfm::json::Value noMeans = gfm::json::parse(ersetze(kInvoice, R"("meansCode":"58",)", ""));
        // mit IBAN ergänzt die Normalisierung 58 (GFM-NORM-PAYMENT): kein Befund
        CHECK(errors_of(e::check(noMeans, "xrechnung-ubl")) == 0 && errors_of(e::check(noMeans, "zugferd-en16931")) == 0);
        const gfm::json::Value nurText = gfm::json::parse(ersetze(kInvoice, pay, R"("payment":{"remittanceInformation":"R1"})"));
        CHECK(errors_of(e::check(nurText, "xrechnung-cii"), "BR-DE-1") == 1 && errors_of(e::check(nurText, "zugferd-en16931")) == 0);
    }
    CHECK(throws_code([&] { (void)e::create(noRef, "xrechnung-cii", nullptr); }, "EINVOICE_INVALID"));
    CHECK(throws_code([&] { (void)e::create(inv, "gibtsnicht", nullptr); }, "EINVOICE_UNSUPPORTED_FORMAT"));
    // Peppol kennt keine E-Mail-Endpunkte (EAS-Liste ohne EM): Check meldet es, Create lehnt ab
    CHECK(errors_of(e::check(inv, "peppol"), "PEPPOL-EN16931-CL008") == 2);
    CHECK(throws_code([&] { (void)e::create(inv, "peppol", nullptr); }, "EINVOICE_INVALID"));
    std::string peppolText = kInvoice;
    for (const auto& [alt, neu] : {std::pair<std::string, std::string>{R"({"id":"rechnung@muster.example","scheme":"EM"})", R"({"id":"4000001000005","scheme":"0088"})"},
                                   {R"({"id":"einkauf@stadt.example","scheme":"EM"})", R"({"id":"04011000-1234512345-06","scheme":"0204"})"}})
        peppolText.replace(peppolText.find(alt), alt.size(), neu);
    const gfm::json::Value peppolInv = gfm::json::parse(peppolText);
    CHECK(errors_of(e::check(peppolInv, "peppol")) == 0);
    for (const char* fmt : {"xrechnung-cii", "xrechnung-ubl", "zugferd-en16931", "zugferd-extended", "peppol", "ebinterface"}) {
        std::string xml;
        const gfm::json::Value& src = std::string(fmt) == "peppol" ? peppolInv : inv;
        CHECK(!throws_any([&] { xml = e::create(src, fmt, nullptr); }));
        if (xml.empty()) continue;
        CHECK(!throws_any([&] { (void)gfm::biz::xr::Doc::parse(xml, gfm::err::EInvoiceParse); }));
        gfm::json::Value back;
        CHECK(!throws_any([&] { back = e::read(xml); }));
        CHECK(txt(back, "number") == "RE-2026-0001" && txt(back, "seller.name") == "Muster GmbH");
        CHECK(txt(back, "totals.payable") == "394.33" && at(back, "lines") && at(back, "lines")->items.size() == 2);
        CHECK(errors_of(e::check(back, fmt)) == 0);
    }
    CHECK(txt(e::read(e::create(inv, "xrechnung-ubl", nullptr)), "format") == "xrechnung-ubl");
    {   // ebInterface 6.1 nach Schema: Sprachcode zweistellig, PositionNumber als Ganzzahl, SEPA-Lastschrift, Steuerzeile am Abschlag
        std::string t = kInvoice;
        const std::string pay = R"("payment":{"meansCode":"58","accounts":[{"iban":"DE89370400440532013000","name":"Muster GmbH"}]})";
        t.replace(t.find(pay), pay.size(), R"("payment":{"meansCode":"59","directDebit":{"mandateId":"M-77","creditorId":"DE98ZZZ09999999999","debitedIban":"DE02120300000000202051"}},)"
                                             R"("allowances":[{"amount":"10.00","reason":"Treuerabatt","taxCategory":"S","taxRate":"19"}])");
        t.replace(t.find(R"({"id":"2",)"), 10, R"({"id":"A-2",)");
        const gfm::json::Value dd = gfm::json::parse(t);
        const std::string xml = e::create(dd, "ebinterface", nullptr);
        CHECK(xml.find(R"(Language="de")") != std::string::npos && xml.find("<PositionNumber>2</PositionNumber>") != std::string::npos);
        CHECK(xml.find("<SEPADirectDebit>") != std::string::npos && xml.find("<DirectDebit>") == std::string::npos);
        const gfm::json::Value back = e::read(xml);
        CHECK(txt(back, "payment.meansCode") == "59" && txt(back, "payment.directDebit.mandateId") == "M-77");
        CHECK(txt(back, "payment.directDebit.creditorId") == "DE98ZZZ09999999999" && txt(back, "payment.directDebit.debitedIban") == "DE02120300000000202051");
        CHECK(txt(back, "allowances.0.taxCategory") == "S" && dec(txt(back, "allowances.0.taxRate").c_str()) == dec("19"));
        // Einzelpreis mit 6 Nachkommastellen: exakt über die Preiseinheit, Platzhalter-BIC entfällt
        std::string t2 = kInvoice;
        t2.replace(t2.find(R"("price":"24.95")"), 15, R"("price":"0.011465","priceBaseQuantity":"1")");
        const std::string konto = R"("name":"Muster GmbH"}]})";
        t2.replace(t2.find(konto), konto.size(), R"("name":"Muster GmbH","bic":"[BIC]"}]})");
        const std::string x2 = e::create(gfm::json::parse(t2), "ebinterface", nullptr);
        CHECK(x2.find(R"(<UnitPrice BaseQuantity="100">1.1465</UnitPrice>)") != std::string::npos);
        CHECK(x2.find("[BIC]") == std::string::npos);
    }
    {   // Peppol: Rechnungsart und GLN-Prüfziffer
        std::string t = peppolText;
        t.replace(t.find(R"("typeCode":"380")"), 16, R"("typeCode":"389")");
        CHECK(errors_of(e::check(gfm::json::parse(t), "peppol"), "PEPPOL-EN16931-P0100") == 1);
        t = peppolText;
        t.replace(t.find("4000001000005"), 13, "4000001000006");
        CHECK(errors_of(e::check(gfm::json::parse(t), "peppol"), "PEPPOL-COMMON-R040") == 1);
        CHECK(errors_of(e::check(gfm::json::parse(t), "xrechnung-ubl"), "PEPPOL-COMMON-R040") == 0);
    }
    CHECK(throws_any([] { (void)e::read("<x/>"); }) && throws_any([] { (void)e::read("kein xml"); }));
    const std::string html = e::view_html(inv, nullptr);
    CHECK(html.find("RE-2026-0001") != std::string::npos && html.find("Content-Security-Policy") != std::string::npos);
    CHECK(html.find("394,33") != std::string::npos);
    CHECK(e::formats_list().find("xrechnung-cii") != std::string::npos);
}

// Eingaben, wie sie in FileMaker-Lösungen stehen: Klartext-Einheiten, Ländernamen, deutsche Zahlen und Daten
void test_einvoice_normalize() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    const char* raw = R"({"number":"RE-2026-0002","typeCode":"Rechnung","issueDate":"10.12.2026","dueDate":"24.12.2026","currency":"€",
 "buyerReference":"04011000-1234512345-06",
 "seller":{"name":"Muster GmbH","vatId":"de123456789","contact":{"name":"Erika Muster","phone":"+49 30 123456","email":"erika@muster.example"},
   "address":{"street":"Hauptstraße 1","city":"Berlin","postcode":"10115","country":"Deutschland"}},
 "buyer":{"name":"Stadt Beispiel","address":{"street":"Rathausplatz 2","city":"Wien","postcode":"1010","country":"Österreich"}},
 "payment":{"iban":"DE89 3704 0044 0532 0130 00","accountName":"Muster GmbH"},
 "defaults":{"taxRate":"19 %"},
 "lines":[{"id":1,"name":"Beratung","quantity":"3","unit":"Std.","price":"1.095,50 €"},
          {"id":2,"description":"Fachbuch\nmit Widmung","quantity":"2,5","unit":"Stk.","price":"24,95","taxRate":0.07},
          {"id":3,"name":"Anfahrt","quantity":1,"unit":"pauschal","price":"45"},
          {"id":4,"name":"Kabel","quantity":"12","unit":"lfd. m","price":"1,20","taxRate":"19"}]})";
    const gfm::json::Value inv = gfm::json::parse(raw);
    const std::vector<e::Finding> f = e::check(inv, "XRechnung");
    for (const auto& x : f)
        if (x.severity == "error") std::fprintf(stderr, "    Befund: %s %s %s\n", x.rule.c_str(), x.path.c_str(), x.message.c_str());
    CHECK(errors_of(f) == 0);
    auto has = [&](const std::string& rule, const std::string& path) {
        for (const auto& x : f)
            if (x.rule == rule && x.path == path && x.severity == "info") return true;
        return false;
    };
    CHECK(has("GFM-NORM-UNIT", "lines[0].unit") && has("GFM-NORM-UNIT", "lines[1].unit") && has("GFM-NORM-UNIT", "lines[2].unit"));
    CHECK(has("GFM-NORM-COUNTRY", "seller.address.country") && has("GFM-NORM-COUNTRY", "buyer.address.country"));
    CHECK(has("GFM-NORM-NUMBER", "lines[0].price") && has("GFM-NORM-TAX", "lines[1].taxRate"));
    CHECK(has("GFM-NORM-PAYMENT", "payment.meansCode") && has("GFM-NORM-ADDRESS", "seller.electronicAddress"));
    CHECK(has("GFM-NORM-ADDRESS", "buyer.electronicAddress") && has("GFM-NORM-NAME", "lines[1].name"));
    CHECK(has("GFM-NORM-TYPE", "typeCode") && has("GFM-NORM-CURRENCY", "currency"));
    gfm::biz::Problems pr;
    const gfm::json::Value c = e::complete(inv, pr);
    CHECK(pr.empty());
    auto same = [](const std::string& a, const char* b) {  // Zahlen ohne Rücksicht auf Nullen am Ende
        Decimal x;
        return Decimal::parse(a, x) && (x - dec(b)).is_zero();
    };
    CHECK(txt(c, "issueDate") == "2026-12-10" && txt(c, "dueDate") == "2026-12-24" && txt(c, "currency") == "EUR");
    CHECK(txt(c, "typeCode") == "380" && txt(c, "seller.vatId") == "DE123456789");
    CHECK(txt(c, "seller.address.country") == "DE" && txt(c, "buyer.address.country") == "AT");
    CHECK(txt(c, "lines.0.unit") == "HUR" && txt(c, "lines.1.unit") == "H87" && txt(c, "lines.2.unit") == "LS" && txt(c, "lines.3.unit") == "MTR");
    CHECK(same(txt(c, "lines.0.price"), "1095.50") && same(txt(c, "lines.1.quantity"), "2.5") && txt(c, "lines.1.taxRate") == "7");
    CHECK(txt(c, "lines.0.taxRate") == "19" && txt(c, "lines.0.taxCategory") == "S" && txt(c, "lines.1.name") == "Fachbuch");
    CHECK(txt(c, "lines.0.id") == "1" && at(c, "lines.0.id")->is(gfm::json::Value::Type::String));
    CHECK(txt(c, "payment.meansCode") == "58" && txt(c, "payment.accounts.0.iban") == "DE89370400440532013000");
    CHECK(txt(c, "payment.accounts.0.name") == "Muster GmbH" && !at(c, "payment.iban") && !at(c, "defaults"));
    CHECK(same(txt(c, "lines.0.net"), "3286.50"));
    // 19 %: 3286,50 + 45,00 + 14,40 = 3345,90 → 635,72; 7 %: 2,5 × 24,95 = 62,38 → 4,37
    CHECK(same(txt(c, "totals.net"), "3408.28") && same(txt(c, "totals.tax"), "640.09") && same(txt(c, "totals.payable"), "4048.37"));
    std::string xml;
    CHECK(!throws_any([&] { xml = e::create(inv, "xrechnung-cii", nullptr); }));
    const gfm::json::Value back = e::read(xml);
    CHECK(txt(back, "lines.0.unit") == "HUR" && txt(back, "buyer.electronicAddress.scheme") == "0204");
    CHECK(txt(back, "seller.electronicAddress.id") == "erika@muster.example" && txt(back, "seller.electronicAddress.scheme") == "EM");
    // empfangene Rechnungen: ohne Übersetzung geprüft
    const std::vector<e::Finding> raw2 = e::check(inv, "xrechnung-cii", false);
    CHECK(errors_of(raw2) > 0);
    // Einzelfälle
    auto norm = [&](const std::string& json) {
        gfm::json::Value v = gfm::json::parse(json);
        std::vector<e::Finding> nf;
        e::detail::normalize_into(v, "", nf);
        return v;
    };
    CHECK(txt(norm(R"({"lines":[{"unit":"ST"}]})"), "lines.0.unit") == "ST");      // Code „Blatt“ bleibt
    CHECK(txt(norm(R"({"lines":[{"unit":"h87"}]})"), "lines.0.unit") == "H87");
    CHECK(txt(norm(R"({"lines":[{"unit":"Kartons"}]})"), "lines.0.unit") == "Kartons");  // unbekannt: Warnung, bleibt
    CHECK(txt(norm(R"({"lines":[{"price":"1'234.50 CHF"}]})"), "lines.0.price") == "1234.5");
    CHECK(txt(norm(R"({"lines":[{"price":"1.234.567"}]})"), "lines.0.price") == "1234567");
    CHECK(txt(norm(R"({"lines":[{"price":"abc"}]})"), "lines.0.price") == "abc");       // Check meldet es
    CHECK(txt(norm(R"({"lines":[{"taxCategory":"Reverse Charge"}]})"), "lines.0.taxCategory") == "AE");
    CHECK(txt(norm(R"({"issueDate":"12/24/2026"})"), "issueDate") == "2026-12-24");
    CHECK(txt(norm(R"({"payment":{"meansCode":"Lastschrift"}})"), "payment.meansCode") == "59");
    CHECK(txt(norm(R"({"payment":{"meansCode":58}})"), "payment.meansCode") == "58");
    CHECK(txt(norm(R"({"seller":{"electronicAddress":"DE123456789"}})"), "seller.electronicAddress.scheme") == "9930");
    CHECK(txt(norm(R"({"seller":{"electronicAddress":"4000001000005"}})"), "seller.electronicAddress.scheme") == "0088");
    {   // Kleinunternehmer: Kategorie E, Satz 0, Befreiungsgrund
        const gfm::json::Value k = gfm::json::parse(R"({"number":"K-1","issueDate":"2026-12-10","dueDate":"2026-12-24","smallBusiness":true,
          "seller":{"name":"Klein","taxNumber":"12/345/67890","address":{"city":"Berlin","postcode":"10115","country":"DE"}},
          "buyer":{"name":"Kunde","address":{"city":"Bonn","postcode":"53111","country":"DE"}},
          "lines":[{"name":"Arbeit","quantity":"1","unit":"Std","price":"50"}]})");
        CHECK(errors_of(e::check(k, "zugferd-en16931")) == 0);
        gfm::biz::Problems kp;
        const gfm::json::Value kc = e::complete(k, kp);
        CHECK(txt(kc, "taxes.0.category") == "E" && same(txt(kc, "taxes.0.amount"), "0") && same(txt(kc, "totals.payable"), "50"));
        CHECK(txt(kc, "taxes.0.exemptionReason").find("19 UStG") != std::string::npos);
    }
    CHECK(throws_code([&] { (void)e::check(inv, "xrechnug"); }, "EINVOICE_UNSUPPORTED_FORMAT"));
}

// Katalog: Hinweise, BT-Nummern, Feldbezug aus _sources; Vorlagen bestehen die eigene Prüfung
void test_einvoice_catalog() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    for (const char* fmt : {"xrechnung-cii", "xrechnung-ubl", "zugferd-xrechnung", "peppol", "ubl", "cii", "zugferd-minimum",
                            "zugferd-basic-wl", "zugferd-basic", "zugferd-en16931", "zugferd-extended", "ebinterface"}) {
        for (bool optional : {false, true}) {
            const gfm::json::Value opt = gfm::json::parse(optional ? R"({"optional":true})" : "{}");
            const gfm::json::Value t = e::template_model(fmt, &opt);
            const auto f = e::check(t, fmt);
            for (const auto& x : f)
                if (x.severity != "info")
                    std::fprintf(stderr, "    Vorlage %s%s: %s %s %s\n", fmt, optional ? " (optional)" : "", x.severity.c_str(), x.rule.c_str(), x.path.c_str());
            CHECK(errors_of(f) == 0);
            std::string xml;
            CHECK(!throws_any([&] { xml = e::create(t, fmt, nullptr); }));
            if (!xml.empty()) CHECK(txt(e::read(xml), "number") == "RE-2026-0001");
        }
    }
    const gfm::json::Value emptyOpt = gfm::json::parse(R"({"values":"empty","help":true})");
    const gfm::json::Value empty = e::template_model("xrechnung", &emptyOpt);
    CHECK(txt(empty, "number") == "" && txt(empty, "typeCode") == "380" && txt(empty, "lines.0.unit") == "HUR");
    CHECK(txt(empty, "format") == "xrechnung-cii" && txt(empty, "_help.number") == "BT-1 Rechnungsnummer");
    const gfm::json::Value* help = at(empty, "_help");
    CHECK(help && help->get("lines[].price") && help->get("lines[].price")->text() == "BT-146 Nettopreis");
    const gfm::json::Value r = gfm::json::parse(e::explain_json("br-de-15"));
    CHECK(txt(r, "rule") == "BR-DE-15" && txt(r, "source") == "XRechnung" && txt(r, "hint").find("buyerReference") != std::string::npos);
    CHECK(txt(gfm::json::parse(e::explain_json("BR-AE-08")), "rule") == "BR-AE-08");
    const gfm::json::Value der = gfm::json::parse(e::explain_json("DE-R-002"));
    CHECK(txt(der, "source") == "Peppol (DE)" && txt(der, "hint").find("seller.contact") != std::string::npos);
    CHECK(txt(gfm::json::parse(e::explain_json("lines[3].unit")), "bt") == "BT-130");
    CHECK(txt(gfm::json::parse(e::explain_json("seller.address.country")), "bt") == "BT-40");
    const gfm::json::Value bt = gfm::json::parse(e::explain_json("bt-84"));
    CHECK(bt.is(gfm::json::Value::Type::Array) && bt.items.size() == 2);
    const gfm::json::Value all = gfm::json::parse(e::explain_json(""));
    CHECK(at(all, "rules") && at(all, "rules")->items.size() > 90 && at(all, "keys")->items.size() > 150);
    CHECK(throws_code([] { (void)e::explain_json("gibt-es-nicht"); }, "INVALID_PARAMETER"));
    // Befund mit Hinweis, BT und Feld aus _sources
    gfm::json::Value inv = gfm::json::parse(R"({"number":"R-1","issueDate":"2026-12-10","dueDate":"2026-12-24",
      "seller":{"name":"A","vatId":"DE123456789","address":{"city":"Berlin","postcode":"10115","country":"DE"}},
      "buyer":{"name":"B","address":{"city":"Bonn","postcode":"53111","country":"DE"}},
      "lines":[{"name":"X","quantity":1,"unit":"H87","taxRate":19}],
      "_sources":{"lines[].price":"Positionen::Einzelpreis","seller":"Firma::*"}})");
    const gfm::json::Value fj = gfm::json::parse(e::findings_json(e::check(inv, ""), &inv));
    bool seen = false;
    for (const auto& x : fj.items)
        if (txt(x, "rule") == "BR-26") {
            seen = true;
            CHECK(txt(x, "field") == "Positionen::Einzelpreis" && txt(x, "bt") == "BT-146" && txt(x, "label") == "Nettopreis");
            CHECK(txt(x, "hint").find("lines[].price") != std::string::npos);
        }
    CHECK(seen);
}

// Eingang: Unterpositionen (UBL SubInvoiceLine, CII ParentLineID), Detect, Receive, Anlagen, Ansicht
void test_einvoice_receive() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    // Rechnung mit Anlage (BG-24, Base64)
    std::string t = kInvoice;
    t.insert(t.rfind('}'), R"(,"attachments":[{"id":"A1","filename":"liste.txt","mimeType":"text/plain","description":"Stundenliste","content":"SGFsbG8gV2VsdA=="}])");
    const gfm::json::Value inv = gfm::json::parse(t);
    // UBL: Unterposition unter Position 1
    std::string ubl = e::create(inv, "xrechnung-ubl", nullptr);
    const std::string sub = R"(<cac:SubInvoiceLine><cbc:ID>1.1</cbc:ID><cbc:InvoicedQuantity unitCode="HUR">1</cbc:InvoicedQuantity>)"
                            R"(<cbc:LineExtensionAmount currencyID="EUR">95.50</cbc:LineExtensionAmount><cac:Item><cbc:Name>Vorbereitung</cbc:Name>)"
                            R"(<cac:ClassifiedTaxCategory><cbc:ID>S</cbc:ID><cbc:Percent>19</cbc:Percent><cac:TaxScheme><cbc:ID>VAT</cbc:ID></cac:TaxScheme>)"
                            R"(</cac:ClassifiedTaxCategory></cac:Item><cac:Price><cbc:PriceAmount currencyID="EUR">95.50</cbc:PriceAmount></cac:Price></cac:SubInvoiceLine>)";
    const size_t endPrice = ubl.find("</cac:Price>");
    CHECK(endPrice != std::string::npos);
    if (endPrice != std::string::npos) ubl.insert(endPrice + 12, sub);
    const gfm::json::Value u = e::read(ubl);
    CHECK(txt(u, "lines.0.subLines.0.name") == "Vorbereitung" && txt(u, "lines.0.subLines.0.id") == "1.1");
    CHECK(at(u, "lines") && at(u, "lines")->items.size() == 2 && txt(u, "totals.payable") == "394.33");
    CHECK(errors_of(e::check(u, "xrechnung-ubl", false)) == 0);
    const std::string html = e::view_html(u, nullptr);
    CHECK(html.find("Vorbereitung") != std::string::npos && html.find("class=\"sub\"") != std::string::npos);
    // CII (Factur-X EXTENDED): Position 2 als Unterposition von 1
    std::string cii = e::create(inv, "zugferd-extended", nullptr);
    const size_t l2 = cii.find("<ram:LineID>2</ram:LineID>");
    CHECK(l2 != std::string::npos);
    if (l2 != std::string::npos)
        cii.insert(l2 + 26, "<ram:ParentLineID>1</ram:ParentLineID><ram:LineStatusReasonCode>DETAIL</ram:LineStatusReasonCode>");
    const gfm::json::Value c = e::read(cii);
    CHECK(at(c, "lines") && at(c, "lines")->items.size() == 1 && txt(c, "lines.0.subLines.0.id") == "2");
    CHECK(txt(c, "lines.0.subLines.0.lineStatusReasonCode") == "DETAIL" && !at(c, "lines.0.subLines.0.parentLineId"));
    auto flag = [](const gfm::json::Value& v, const std::string& path) {
        const gfm::json::Value* x = at(v, path);
        return x && x->is(gfm::json::Value::Type::Bool) ? (x->b ? "true" : "false") : "<fehlt>";
    };
    // Erkennen
    CHECK(txt(gfm::json::parse(e::detect_json(ubl)), "format") == "xrechnung-ubl");
    const gfm::json::Value no = gfm::json::parse(e::detect_json("Hallo"));
    CHECK(std::string(flag(no, "isInvoice")) == "false" && txt(no, "container") == "other");
    CHECK(std::string(flag(gfm::json::parse(e::detect_json("<html/>")), "isInvoice")) == "false");
    // PDF/A-3 mit eingebetteter XRechnung (CII) → Receive
    const std::string xml = e::create(inv, "xrechnung-cii", nullptr);
    gfm::pdf::PdfaOptions o;
    o.now = "2026-12-10T12:00:00+01:00";
    o.level = "XRECHNUNG";
    const std::string pdf = gfm::pdf::make_pdfa3(pdftest::handmade(), xml, o).pdf;
    const gfm::json::Value d = gfm::json::parse(e::detect_json(pdf));
    CHECK(std::string(flag(d, "isInvoice")) == "true" && txt(d, "container") == "pdf" && txt(d, "format") == "xrechnung-cii");
    CHECK(txt(d, "number") == "RE-2026-0001" && txt(d, "attachments") == "1");
    const e::Incoming in = e::open_incoming(pdf);
    CHECK(in.files.size() == 1 && in.files[0].data == "Hallo Welt" && in.files[0].source == "invoice");
    CHECK(e::find_incoming_file(in, "1").filename == "liste.txt" && e::find_incoming_file(in, "liste.txt").id == "A1");
    CHECK(throws_code([&] { (void)e::find_incoming_file(in, "2"); }, "EINVOICE_ATTACHMENT_NOT_FOUND"));
    const gfm::json::Value r = gfm::json::parse(e::receive_json(in, nullptr));
    CHECK(std::string(flag(r, "check.valid")) == "true" && txt(r, "summary.payable") == "394.33" && txt(r, "summary.iban") == "DE89370400440532013000");
    CHECK(txt(r, "duplicateKey") == "DE123456789|RE-2026-0001|2026-12-10" && txt(r, "sha256").size() == 64);
    CHECK(txt(r, "attachments.0.sha256") == gfm::sha256_hex("Hallo Welt") && txt(r, "attachments.0.size") == "10");
    CHECK(!at(r, "invoice.attachments.0.content") && txt(r, "invoice.attachments.0.filename") == "liste.txt");
    CHECK(txt(r, "html").find("Keine Fehler gefunden") != std::string::npos);
    const gfm::json::Value noView = gfm::json::parse(R"({"view":false,"content":true})");
    const gfm::json::Value r2 = gfm::json::parse(e::receive_json(in, &noView));
    CHECK(!at(r2, "html") && txt(r2, "invoice.attachments.0.content") == "SGFsbG8gV2VsdA==");
    CHECK(throws_code([&] { (void)e::open_incoming(pdftest::handmade()); }, "EINVOICE_UNSUPPORTED_FORMAT"));
    // Ansicht mit Prüfbefunden und Bildvorschau (nur gültiges Base64)
    gfm::json::Value bad = inv;
    bad.members.erase(std::remove_if(bad.members.begin(), bad.members.end(), [](const auto& kv) { return kv.first == "buyerReference"; }),
                      bad.members.end());
    const gfm::json::Value vopt = gfm::json::parse(R"({"check":true,"format":"xrechnung"})");
    const std::string vh = e::view_html(bad, &vopt);
    CHECK(vh.find("BR-DE-15") != std::string::npos && vh.find("class=\"check bad\"") != std::string::npos);
    std::string img = kInvoice;
    img.insert(img.rfind('}'), R"(,"attachments":[{"id":"B","filename":"a.png","mimeType":"image/png","content":"iVBORw0KGgo="},)"
                               R"X({"id":"C","filename":"b.png","mimeType":"image/png","content":"x\" onerror=\"alert(1)"}])X");
    const std::string ih = e::view_html(gfm::json::parse(img), nullptr);
    CHECK(ih.find("data:image/png;base64,iVBORw0KGgo=") != std::string::npos && ih.find("onerror") == std::string::npos);
}

// PDF/A-3 mit eingebetteter Rechnung aus dem Modell → herauslesen → wieder das Modell (Kette wie EInvoice.PDF/Read)
void test_einvoice_pdf_roundtrip() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    const std::string xml = e::create(gfm::json::parse(kInvoice), "zugferd-en16931", nullptr);
    gfm::pdf::PdfaOptions o;
    o.now = "2026-12-10T12:00:00+01:00";
    const gfm::pdf::PdfaResult r = gfm::pdf::make_pdfa3(pdftest::handmade(), xml, o);
    CHECK(r.profile.level == "EN 16931");
    const gfm::pdf::Document d = gfm::pdf::Document::parse(r.pdf);
    const std::string again = gfm::pdf::invoice_xml(d);
    CHECK(again == xml);
    const gfm::json::Value back = e::read(gfm::pdf::bytes_to_text(again));
    CHECK(txt(back, "number") == "RE-2026-0001" && txt(back, "totals.payable") == "394.33");
}

// GiroCode/Swiss QR als Bild: Apple Vision liest den Inhalt unabhängig von Zint zurück (nur macOS)
void test_payment_qr_images() {
    using namespace gfm;
    const std::string giro = biz::girocode_payload(json::parse(R"({"name":"Rotes Kreuz","iban":"DE89370400440532013000","amount":"12.5","text":"Spende"})"));
    barcode::Options o;
    o.type = "QRCODE";
    o.text = giro;
    o.option1 = 2;
    o.scale = 4;
    image::Bitmap b = barcode::generate(o);
    CHECK(b.width > 100);
    const std::string swiss = biz::swissqr_payload(json::parse(R"({"iban":"CH4431999123000889012","amount":"1949.75",
        "reference":"210000000003139471430009017","creditor":{"name":"Robert Schneider AG","street":"Rue du Lac","buildingNumber":"1268","postcode":"2501","city":"Biel","country":"CH"}})"));
    o.text = swiss;
    image::Bitmap s = barcode::generate(o);
    const image::Bitmap plain = s;
    biz::draw_swiss_cross(s);
    CHECK(s.width == plain.width && s.rgba != plain.rgba);  // Kreuz gezeichnet
    if (!testprobe::kHasProbe) return;
    auto read = [](const image::Bitmap& bmp) {
        const auto found = testprobe::detect_barcodes(bmp);
        return found.empty() ? std::string("<nichts>") : found[0].second;
    };
    CHECK(read(b) == giro);
    CHECK(read(s) == swiss);  // trotz Schweizerkreuz lesbar (Fehlerkorrektur M)
}

// Bankleitzahlendatei: festes Satzformat der Bundesbank (168 Zeichen, ISO-8859-1). Erst synthetisch, dann – wenn
// vorhanden – die echte Datei aus _local/third_party/pruefkette/bundesbank/.
void test_bank_directory() {
    using namespace gfm::biz;
    auto satz = [](const std::string& blz, char merkmal, const std::string& name, const std::string& plz, const std::string& ort,
                   const std::string& bic, char loesch, const std::string& nachfolger) {
        auto pad = [](std::string v, size_t n) { v.resize(n, ' '); return v; };
        return blz + merkmal + pad(name, 58) + plz + pad(ort, 35) + pad(name.substr(0, 20), 27) + "00000" + pad(bic, 11) +
               "09" + "000001" + "U" + loesch + nachfolger + "\r\n";
    };
    const std::string tmp = (std::filesystem::temp_directory_path() / "gfm-blz-test.txt").string();
    {
        std::ofstream f(tmp, std::ios::binary);
        f << satz("99990000", '1', "Testbank M\xFCnchen", "80331", "M\xFCnchen", "", '0', "00000000")
          << satz("99990000", '2', "Testbank Filiale", "80333", "M\xFCnchen", "TESTDEM1XXX", '0', "00000000")
          << satz("99990001", '1', "Alte Testbank", "10115", "Berlin", "TESTDEB1XXX", '1', "99990000")
          << "kurze Zeile\r\n";
    }
    CHECK(load_bank_directory(tmp) == 2);
    BankInfo b;
    CHECK(find_bank("99990000", b) && b.name == "Testbank M\u00fcnchen" && b.city == "M\u00fcnchen" && b.postcode == "80331");
    CHECK(b.bic == "TESTDEM1XXX");  // BIC der Filiale, wenn die Hauptstelle keinen hat
    CHECK(find_bank("99990001", b) && b.deleted && b.successor == "99990000");
    CHECK(!find_bank("12345678", b));
    std::filesystem::remove(tmp);

    std::string root = __FILE__;
    const size_t cut = root.rfind("/plugin/tests/");
    root = cut == std::string::npos ? std::string(".") : root.substr(0, cut);
    const std::string echt = root + "/_local/third_party/pruefkette/bundesbank/blz-aktuell.txt";
    if (!std::filesystem::exists(echt)) return;
    CHECK(load_bank_directory(echt) > 3000);
    CHECK(find_bank("37040044", b) && b.name == "Commerzbank" && b.city == "K\u00f6ln" && b.bic == "COBADEFFXXX");
    CHECK(find_bank("70150000", b) && b.name == "Stadtsparkasse M\u00fcnchen" && b.bic == "SSKMDEMMXXX");
    CHECK(find_bank("10000000", b) && b.bic == "MARKDEF1100");
    CHECK(find_bank("10060198", b) && b.deleted && b.successor == "37060193");
}

// Schweizer QR-Rechnung: Referenz, S1, IG-2.4-Regeln, Lesen, Prüfen, Zahlteil (Texte, SVG, PDF mit Rücklesen)
void test_swissqr() {
    using namespace gfm::biz;
    using gfm::json::parse;
    namespace sq = gfm::biz::swissqr;
    using biztest::at;
    using biztest::txt;
    auto flag = [](const gfm::json::Value& v, const std::string& path) {
        const gfm::json::Value* x = at(v, path);
        return std::string(x && x->is(gfm::json::Value::Type::Bool) ? (x->b ? "true" : "false") : "<fehlt>");
    };
    // QR-Referenz und Schreibweisen
    CHECK(sq::qr_reference("21000000000313947143000901") == "210000000003139471430009017");
    CHECK(sq::qr_reference("2026 0042").size() == 27 && check_qr_reference(sq::qr_reference("2026 0042")));
    CHECK(sq::qr_reference("1").compare(0, 26, "00000000000000000000000001") == 0);
    CHECK(throws_code([] { (void)sq::qr_reference("RE-1"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { (void)sq::qr_reference("123456789012345678901234567"); }, "INVALID_PARAMETER"));
    CHECK(sq::format_reference("QRR", "210000000003139471430009017") == "21 00000 00003 13947 14300 09017");
    CHECK(sq::format_reference("SCOR", "RF18539007547034") == "RF18 5390 0754 7034");
    CHECK(sq::format_iban("CH4431999123000889012") == "CH44 3199 9123 0008 8901 2");
    CHECK(sq::format_amount("1949.75") == "1 949.75" && sq::format_amount("1234567.00") == "1 234 567.00" &&
          sq::format_amount("0.10") == "0.10" && sq::format_amount("").empty());

    // Rechnungsinformationen S1 (Beispiel der IG, Anhang D)
    const std::string s1 = sq::bill_information(parse(R"({"invoiceNumber":"10201409","invoiceDate":"2019-05-12",
        "customerReference":"140.000-53","vatNumber":"CHE-106.017.086 MWST","vatDate":"08.05.2018","vatRates":[{"rate":7.7}],
        "conditions":[{"discount":2,"days":10},{"discount":0,"days":30}]})"));
    CHECK(s1 == "//S1/10/10201409/11/190512/20/140.000-53/30/106017086/31/180508/32/7.7/40/2:10;0:30");
    const gfm::json::Value s1j = parse(sq::bill_information_json(s1));
    CHECK(txt(s1j, "invoiceDate") == "2019-05-12" && txt(s1j, "vatNumber") == "CHE-106.017.086" &&
          txt(s1j, "vatDate") == "2018-05-08" && txt(s1j, "conditions.0.discount") == "2" && txt(s1j, "conditions.1.days") == "30");
    CHECK(sq::bill_information(s1j) == s1);
    const std::string esc = sq::bill_information(parse(R"({"invoiceNumber":"RE/2026\\1","vatPeriod":{"start":"2018-10-01","end":"2019-01-31"},
        "vatRates":[{"rate":8,"amount":1000},{"rate":2.5,"amount":"51.80"}],"importTax":[{"rate":7.7,"amount":16.15}]})"));
    CHECK(esc == "//S1/10/RE\\/2026\\\\1/31/181001190131/32/8:1000;2.5:51.8/33/7.7:16.15");
    const gfm::json::Value escj = parse(sq::bill_information_json(esc));
    CHECK(txt(escj, "invoiceNumber") == "RE/2026\\1" && txt(escj, "vatPeriod.end") == "2019-01-31" &&
          txt(escj, "vatRates.1.amount") == "51.8" && txt(escj, "importTax.0.rate") == "7.7");
    CHECK(throws_code([] { (void)sq::bill_information_json("//S1/11/190512/10/1"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { (void)sq::bill_information_json("Rechnung 4711"); }, "INVALID_PARAMETER"));
    CHECK(throws_code([] { (void)sq::bill_information(parse(R"({"rechnungsnummer":"1"})")); }, "INVALID_PARAMETER"));
    CHECK(txt(parse(sq::bill_information_json("//S1/10/1/50/frei")), "other.50") == "frei");

    // Inhalt nach IG 2.4: Zeichensatz, PLZ ohne Landeskennzeichen, QR-IBAN nur CHF
    const std::string base = R"({"iban":"CH4431999123000889012","amount":"1949.75","currency":"CHF",
        "reference":"210000000003139471430009017","message":"Auftrag vom 15.06.2026",
        "creditor":{"name":"Robert Schneider AG","street":"Rue du Lac","buildingNumber":"1268","postcode":"2501","city":"Biel","country":"CH"},
        "debtor":{"name":"Pia-Maria Rutschmann-Schnyder","street":"Grosse Marktgasse","buildingNumber":"28","postcode":"9400","city":"Rorschach","country":"CH"}})";
    const std::string payload = swissqr_payload(parse(base));
    CHECK(swissqr_text("  \xE2\x80\x9E" "Gr\xC3\xBC" "sse\xE2\x80\x9C\t\xE2\x80\x93 Z\xC3\xBCrich\n ", nullptr) == "\"Gr\xC3\xBCsse\" - Z\xC3\xBCrich");
    std::string rejected;
    (void)swissqr_text("Danke \xF0\x9F\x98\x80 \xD0\x96", &rejected);
    CHECK(rejected == "\xF0\x9F\x98\x80 \xD0\x96");
    CHECK(swissqr_text("\xC8\x98tefan \xE2\x82\xAC", &rejected) == "\xC8\x98tefan \xE2\x82\xAC" && rejected.empty());
    {
        gfm::json::Value b = parse(base);
        b.members[4].second = parse("\"Zeile 1\\nZeile 2 \xF0\x9F\x98\x80\"");  // message mit Umbruch und Emoji
        CHECK(throws_code([&] { (void)swissqr_payload(b); }, "SEPA_INVALID"));
        const gfm::json::Value c = parse(sq::check_json(b));
        CHECK(flag(c, "valid") == "false" && txt(c, "errors.0.field") == "message" &&
              txt(c, "errors.0.hint").find("Emojis") != std::string::npos);
    }
    CHECK(swissqr_payload(parse(R"({"iban":"CH9300762011623852957","creditor":{"name":"A","postcode":"CH-8000","city":"Zürich","country":"CH"},
        "message":"Zeile 1\nZeile 2"})")).find("\nS\nA\n\n\n8000\nZ\xC3\xBCrich\nCH\n") != std::string::npos);
    CHECK(swissqr_payload(parse(R"({"iban":"CH9300762011623852957","creditor":{"name":"A","postcode":"1","city":"B","country":"CH"},
        "message":"Zeile 1\nZeile 2"})")).find("\nZeile 1 Zeile 2\nEPD") != std::string::npos);
    CHECK(throws_code([] { (void)swissqr_payload(parse(R"({"iban":"CH4431999123000889012","currency":"EUR","reference":"210000000003139471430009017",
        "creditor":{"name":"A","postcode":"1","city":"B","country":"CH"}})")); }, "SEPA_INVALID"));
    CHECK(swissqr_payload(parse(R"({"iban":"CH9300762011623852957","currency":"EUR","reference":"RF18539007547034",
        "creditor":{"name":"A","postcode":"1","city":"B","country":"CH"}})")).find("\nEUR\n") != std::string::npos);
    {
        const gfm::json::Value c = parse(sq::check_json(parse(R"({"iban":"CH4431999123000889012","currency":"EUR","reference":"210000000003139471430009017",
            "creditor":{"name":"A","street":"Bahnhofstrasse 1","postcode":"1","city":"B","country":"CH"}})")));
        CHECK(flag(c, "valid") == "false" && txt(c, "errors.0.hint").find("IG 2.4") != std::string::npos &&
              txt(c, "warnings.0.field") == "creditor.street");
        const gfm::json::Value ok = parse(sq::check_json(parse(base)));
        CHECK(flag(ok, "valid") == "true" && txt(ok, "payload") == payload);
    }

    // Lesen: gleiche Daten zurück, auch mit CR LF; Aufbaufehler werden gemeldet
    const gfm::json::Value r = parse(sq::read_json(payload));
    CHECK(flag(r, "valid") == "true" && txt(r, "creditor.city") == "Biel" && txt(r, "amount") == "1949.75" &&
          txt(r, "referenceType") == "QRR" && txt(r, "formatted.reference") == "21 00000 00003 13947 14300 09017" &&
          txt(r, "debtor.buildingNumber") == "28");
    CHECK(swissqr_payload(r) == payload);
    std::string crlf;
    for (char ch : payload) crlf += ch == '\n' ? std::string("\r\n") : std::string(1, ch);
    CHECK(flag(parse(sq::read_json(crlf + "\r\n")), "valid") == "true");
    std::string cr = payload;  // FileMaker-Textfeld: Absätze als CR
    for (char& ch : cr)
        if (ch == '\n') ch = '\r';
    CHECK(flag(parse(sq::read_json(cr)), "valid") == "true");
    CHECK(flag(parse(sq::read_json("BCD\n002\n1\nSCT")), "valid") == "false");
    {
        std::string bad = payload;
        bad.replace(bad.find("210000000003139471430009017"), 27, "210000000003139471430009018");
        const gfm::json::Value rb = parse(sq::read_json(bad));
        CHECK(flag(rb, "valid") == "false" && txt(rb, "problems.0.path") == "reference");
    }
    gfm::json::Value withInfo = parse(base);
    withInfo.members.emplace_back("billInformation", gfm::json::Value());
    withInfo.members.back().second = parse("\"" + s1 + "\"");
    const std::string payloadInfo = swissqr_payload(withInfo);
    CHECK(txt(parse(sq::read_json(payloadInfo)), "billInformationDetails.customerReference") == "140.000-53");

    // Zahlteil: Texte für ein eigenes Layout
    sq::BillOptions o;
    const gfm::json::Value t = parse(sq::bill_texts_json(payloadInfo, o));
    CHECK(txt(t, "paymentPart.account.text") == "CH44 3199 9123 0008 8901 2\rRobert Schneider AG\rRue du Lac 1268\r2501 Biel");
    CHECK(txt(t, "receipt.title") == "Empfangsschein" && txt(t, "paymentPart.amount.text") == "1 949.75" &&
          flag(t, "paymentPart.amount.blankField") == "false" && txt(t, "paymentPart.reference.heading") == "Referenz");
    CHECK(txt(t, "paymentPart.additionalInformation.text") == "Auftrag vom 15.06.2026\r" + s1);
    sq::BillOptions fr;
    fr.language = "fr";
    const std::string open = swissqr_payload(parse(R"({"iban":"CH9300762011623852957","creditor":{"name":"Muster AG","postcode":"9490","city":"Vaduz","country":"LI"}})"));
    const gfm::json::Value tf = parse(sq::bill_texts_json(open, fr));
    CHECK(txt(tf, "receipt.title") == "R\xC3\xA9" "c\xC3\xA9piss\xC3\xA9" && flag(tf, "receipt.amount.blankField") == "true" &&
          txt(tf, "paymentPart.payableBy.heading") == "Payable par (nom/adresse)" &&
          txt(tf, "paymentPart.account.text").find("\rLI-9490 Vaduz") != std::string::npos);
    CHECK(throws_code([] { const gfm::json::Value x = parse(R"({"language":"es"})"); (void)sq::bill_options(&x); }, "INVALID_PARAMETER"));

    // SVG und PDF; der Code im PDF wird unabhängig zurückgelesen (Apple Vision)
    auto matrix = [](const std::string& p) {
        gfm::barcode::Options q;
        q.type = "QRCODE";
        q.text = p;
        q.option1 = 2;
        const gfm::barcode::Modules m = gfm::barcode::modules(q);
        sq::Matrix x;
        x.size = m.width;
        x.dark = m.dark;
        return x;
    };
    const sq::Matrix mx = matrix(payloadInfo);
    CHECK(mx.size >= 21 && (mx.size - 17) % 4 == 0 && mx.dark.size() == static_cast<size_t>(mx.size) * mx.size);
    const std::string svg = sq::bill_svg(payloadInfo, mx, o);
    CHECK(svg.rfind("<svg", 0) == 0 && svg.find(">Zahlteil<") != std::string::npos &&
          svg.find(">Annahmestelle<") != std::string::npos && svg.find("\xE2\x9C\x82") != std::string::npos);
    const std::string pdfBill = sq::bill_pdf(payloadInfo, mx, o);
    {
        const gfm::pdf::Document doc = gfm::pdf::Document::parse(pdfBill);
        CHECK(doc.page_count() == 1);
        CHECK(detected(gfm::testprobe::cg_render(pdfBill, 1, 3), payloadInfo, "QR"));
    }
    sq::BillOptions strip;
    strip.format = "bill";
    strip.separator = "line";
    const std::string pdfStrip = sq::bill_pdf(open, matrix(open), strip);
    CHECK(pdfStrip.find("/MediaBox [0 0 595.276 297.638]") != std::string::npos);
    CHECK(detected(gfm::testprobe::cg_render(pdfStrip, 1, 3), open, "QR"));
    // Namen mit Latin Extended-A, lange Angaben: Satz ohne Abbruch, Code lesbar
    const std::string longPayload = swissqr_payload(parse(R"({"iban":"CH9300762011623852957","amount":"999999999.99",
        "creditor":{"name":"Łukasz Ćwikła Ștefan Őrs Genossenschaft für lange Firmennamen AG","street":"Strasse mit einem ausserordentlich langen Namen für den Test","buildingNumber":"123b","postcode":"8000","city":"Zürich","country":"CH"},
        "debtor":{"name":"Pia-Maria Rutschmann-Schnyder","street":"Grosse Marktgasse","buildingNumber":"28","postcode":"9400","city":"Rorschach","country":"CH"},
        "message":"Mitteilung mit sehr viel Text, damit der Zahlteil kleiner setzen muss: Rechnung 4711 vom 10.12.2026, Kundennummer 0815, Projekt X",
        "alternativeSchemes":["eBill/B/peter@example.com","XY/Weitere Angaben für ein anderes Verfahren"]})"));
    const std::string pdfLong = sq::bill_pdf(longPayload, matrix(longPayload), o);
    CHECK(pdfLong.find("/Differences") != std::string::npos && pdfLong.find("/Lslash") != std::string::npos);
    CHECK(detected(gfm::testprobe::cg_render(pdfLong, 1, 3), longPayload, "QR"));

    // An eine vorhandene PDF anhängen bzw. auf die letzte Seite setzen
    if (gfm::testprobe::kHasProbe) {
        const std::string invoice = gfm::testprobe::make_pdf({"Rechnung RE-2026-0042", "Seite 2"}, "Rechnung");
        const std::string appended = sq::add_bill_to_pdf(invoice, payloadInfo, mx, o, "append");
        CHECK(gfm::pdf::Document::parse(appended).page_count() == 3 && gfm::testprobe::cg_page_count(appended) == 3);
        CHECK(detected(gfm::testprobe::cg_render(appended, 3, 3), payloadInfo, "QR"));
        const std::string overlay = sq::add_bill_to_pdf(invoice, longPayload, matrix(longPayload), o, "overlay");
        CHECK(gfm::pdf::Document::parse(overlay).page_count() == 2 && gfm::testprobe::cg_page_count(overlay) == 2);
        CHECK(detected(gfm::testprobe::cg_render(overlay, 2, 3), longPayload, "QR"));
        CHECK(throws_code([&] { (void)sq::add_bill_to_pdf(pdfStrip, open, mx, o, "overlay"); }, "PDF_UNSUPPORTED"));
        CHECK(throws_code([&] { (void)sq::add_bill_to_pdf(invoice, open, mx, o, "unten"); }, "INVALID_PARAMETER"));
    }

    // E-Rechnung → QR-Rechnung
    const gfm::json::Value inv = parse(R"({"number":"RE-2026-0042","issueDate":"2026-12-10","dueDate":"2027-01-09","currency":"CHF",
        "seller":{"name":"Robert Schneider AG","vatId":"CHE-123.456.789 MWST","address":{"street":"Rue du Lac 1268","postcode":"2501","city":"Biel","country":"CH"}},
        "buyer":{"name":"Pia-Maria Rutschmann-Schnyder","address":{"street":"Grosse Marktgasse 28","postcode":"9400","city":"Rorschach","country":"CH"}},
        "orderReference":"B-77","delivery":{"date":"2026-12-08"},
        "payment":{"meansCode":"58","accounts":[{"iban":"CH44 3199 9123 0008 8901 2"}],"discountTerms":[{"days":10,"percent":2}]},
        "lines":[{"name":"Beratung","quantity":"10","unit":"HUR","price":"150","taxCategory":"S","taxRate":"8.1"}]})");
    const gfm::json::Value qb = gfm::biz::einv::swissqr_bill(inv, nullptr);
    CHECK(txt(qb, "creditor.street") == "Rue du Lac" && txt(qb, "creditor.buildingNumber") == "1268" &&
          txt(qb, "debtor.buildingNumber") == "28" && txt(qb, "amount") == "1621.50" &&
          txt(qb, "reference") == sq::qr_reference("20260042"));
    CHECK(txt(qb, "billInformation") == "//S1/10/RE-2026-0042/11/261210/20/B-77/30/123456789/31/261208/32/8.1/40/2:10;0:30");
    CHECK(swissqr_payload(qb).find("\nQRR\n") != std::string::npos);
    CHECK(txt(qb, "_notes.0").find("Hausnummer") != std::string::npos);
    {
        gfm::json::Value eur = inv;
        eur.members[3].second = parse("\"EUR\"");
        const gfm::json::Value o2 = parse(R"({"iban":"CH9300762011623852957","language":"fr"})");
        const gfm::json::Value qe = gfm::biz::einv::swissqr_bill(eur, &o2);
        CHECK(txt(qe, "reference") == "<fehlt>" && txt(qe, "message") == "Facture RE-2026-0042" && txt(qe, "currency") == "EUR");
        CHECK(swissqr_payload(qe).find("\nNON\n\nFacture RE-2026-0042\nEPD\n//S1/10/") != std::string::npos);
        gfm::json::Value credit = inv;
        credit.members.emplace_back("typeCode", parse("\"381\""));
        CHECK(throws_code([&] { (void)gfm::biz::einv::swissqr_bill(credit, nullptr); }, "INVALID_PARAMETER"));
        gfm::json::Value de = inv;
        at(de, "payment")->get("accounts");
        const gfm::json::Value o3 = parse(R"({"iban":"DE89370400440532013000"})");
        CHECK(throws_code([&] { (void)swissqr_payload(gfm::biz::einv::swissqr_bill(de, &o3)); }, "SEPA_INVALID"));
    }
}

// XML-Schema: eingebaute Schemata (alle Vorlagen schemagültig), deutsche Meldungen, eigene Schemata, Sicherheit
void test_xsd() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    namespace x = gfm::xml;
    using gfm::json::parse;
    auto flag = [](const gfm::json::Value& v, const std::string& path) {
        const gfm::json::Value* y = at(v, path);
        return std::string(y && y->is(gfm::json::Value::Type::Bool) ? (y->b ? "true" : "false") : "<fehlt>");
    };
    auto auto_src = [] { x::SchemaSource s; s.builtin = "auto"; return s; };
    CHECK(x::builtin_schema_name("ZUGFeRD") == "cii" && x::builtin_schema_name("Factur-X") == "cii" &&
          x::builtin_schema_name("xrechnung-ubl") == "ubl" && x::builtin_schema_name("") == "auto" &&
          x::builtin_schema_name("ebInterface 6.1") == "ebinterface" && x::builtin_schema_name("pdf").empty());

    // Alle Vorlagen ergeben schemagültige XML (automatisch erkanntes Schema)
    for (const char* fmt : {"xrechnung-cii", "xrechnung-ubl", "zugferd-xrechnung", "peppol", "zugferd-minimum",
                            "zugferd-basic-wl", "zugferd-basic", "zugferd-en16931", "zugferd-extended", "ebinterface"}) {
        for (bool optional : {false, true}) {
            const gfm::json::Value opt = parse(optional ? R"({"optional":true})" : "{}");
            const std::string xml = e::create(e::template_model(fmt, &opt), fmt, nullptr);
            const x::ValidationResult r = x::validate(xml, auto_src());
            if (!r.valid)
                for (const auto& is : r.errors) std::fprintf(stderr, "    XSD %s: %s %s\n", fmt, is.path.c_str(), is.detail.c_str());
            CHECK(r.valid && r.wellFormed && r.errors.empty());
            CHECK(r.schema == (std::string(fmt) == "ebinterface" ? "ebinterface"
                               : (std::string(fmt) == "xrechnung-ubl" || std::string(fmt) == "peppol") ? "ubl-invoice" : "cii"));
        }
    }
    {
        gfm::json::Value t = e::template_model("xrechnung-ubl", nullptr);
        t.members.emplace_back("precedingInvoices", parse(R"([{"number":"RE-2026-0000","date":"2026-11-30"}])"));
        for (auto& m : t.members)
            if (m.first == "typeCode") m.second = parse("\"381\"");
        const std::string cn = e::create(t, "xrechnung-ubl", nullptr);
        CHECK(x::detect_schema(cn) == "ubl-creditnote");
        CHECK(x::validate(cn, auto_src()).valid);
        x::SchemaSource ubl;
        ubl.builtin = "ubl";
        CHECK(x::validate(cn, ubl).schema == "ubl-creditnote");
    }

    // Fehler: Reihenfolge, fehlendes Pflichtelement, Datumsformat – mit Pfad, Zeile und deutscher Meldung
    const std::string cii = e::create(e::template_model("xrechnung-cii", nullptr), "xrechnung-cii", nullptr);
    {
        // D16B ist locker (TypeCode ist dort optional); unbekanntes Element, leeres Datum, falsches Attribut, Datumsformat
        std::string bad = cii;
        bad.replace(bad.find("<ram:TypeCode>380</ram:TypeCode>"), 32, "<ram:Typ>380</ram:Typ>");
        const gfm::json::Value r = parse(x::validation_json(x::validate(bad, auto_src())));
        CHECK(flag(r, "valid") == "false" && flag(r, "wellFormed") == "true" && txt(r, "schema") == "cii" &&
              txt(r, "errorCount") == "1");
        CHECK(txt(r, "errors.0.element") == "ram:Typ" &&
              txt(r, "errors.0.message").rfind("Element an dieser Stelle nicht erwartet. Erwartet wird eines von: ", 0) == 0 &&
              txt(r, "errors.0.message").find("ram:IssueDateTime") != std::string::npos &&
              txt(r, "errors.0.path") == "/rsm:CrossIndustryInvoice/rsm:ExchangedDocument/ram:Typ" && txt(r, "errors.0.line") == "13");
    }
    {
        std::string bad = cii;
        const size_t i = bad.find("<ram:IssueDateTime>");
        bad.replace(i, bad.find("</ram:IssueDateTime>") - i, "<ram:IssueDateTime>");
        const size_t a = bad.find("<ram:GrandTotalAmount>");
        bad.replace(a, std::string("<ram:GrandTotalAmount>").size(), "<ram:GrandTotalAmount waehrung=\"x\">");
        const size_t d = bad.find("</ram:GrandTotalAmount>");
        const size_t v = bad.rfind('>', d) + 1;
        bad.replace(v, d - v, "340,94");
        const x::ValidationResult r = x::validate(bad, auto_src());
        bool missing = false, attr = false, date = false;
        for (const auto& is : r.errors) {
            if (is.element == "ram:IssueDateTime" && is.message.rfind("Pflicht-Unterelement fehlt", 0) == 0 &&
                is.message.find("udt:DateTimeString") != std::string::npos)
                missing = true;
            if (is.attribute == "waehrung" && is.message == "Attribut waehrung ist hier nicht erlaubt") attr = true;
            if (is.element == "ram:GrandTotalAmount" && is.message.rfind("Wert '340,94' passt nicht zum Typ xs:decimal (Zahl mit Punkt", 0) == 0)
                date = true;
        }
        if (!(missing && attr && date))
            for (const auto& is : r.errors) std::fprintf(stderr, "    %s | %s | %s\n", is.element.c_str(), is.message.c_str(), is.detail.c_str());
        CHECK(!r.valid && missing && attr && date);
    }
    {
        const x::ValidationResult r = x::validate("<rsm:CrossIndustryInvoice xmlns:rsm=\"x\"><a></rsm:CrossIndustryInvoice>", auto_src());
        CHECK(!r.valid && !r.wellFormed && r.errors.size() == 1 && r.errors[0].message.rfind("XML nicht wohlgeformt", 0) == 0);
        CHECK(throws_code([&] { (void)x::validate("<Rechnung/>", auto_src()); }, "INVALID_PARAMETER"));
        x::SchemaSource ebi;
        ebi.builtin = "ebinterface";
        const x::ValidationResult w = x::validate(cii, ebi);
        CHECK(!w.valid && w.errors[0].message.rfind("Das Wurzelelement passt nicht", 0) == 0);
        x::SchemaSource unknown;
        unknown.builtin = "xsd";
        CHECK(throws_code([&] { (void)x::validate(cii, unknown); }, "INVALID_PARAMETER"));
    }

    // Eigenes Schema als Text: Aufzählung, Muster, Länge, Pflichtattribut
    const std::string xsd = R"(<?xml version="1.0"?>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" targetNamespace="urn:gfm:test" xmlns="urn:gfm:test" elementFormDefault="qualified">
  <xs:element name="Auftrag">
    <xs:complexType>
      <xs:sequence>
        <xs:element name="Art"><xs:simpleType><xs:restriction base="xs:string"><xs:enumeration value="A"/><xs:enumeration value="B"/></xs:restriction></xs:simpleType></xs:element>
        <xs:element name="Plz"><xs:simpleType><xs:restriction base="xs:string"><xs:pattern value="[0-9]{5}"/></xs:restriction></xs:simpleType></xs:element>
        <xs:element name="Name"><xs:simpleType><xs:restriction base="xs:string"><xs:maxLength value="5"/></xs:restriction></xs:simpleType></xs:element>
        <xs:element name="Betrag" type="xs:decimal"/>
      </xs:sequence>
      <xs:attribute name="nr" type="xs:string" use="required"/>
    </xs:complexType>
  </xs:element>
</xs:schema>)";
    x::SchemaSource own;
    own.text = xsd;
    CHECK(x::validate(R"(<Auftrag xmlns="urn:gfm:test" nr="1"><Art>A</Art><Plz>12345</Plz><Name>Erika</Name><Betrag>1.50</Betrag></Auftrag>)", own).valid);
    {
        const x::ValidationResult r =
            x::validate(R"(<t:Auftrag xmlns:t="urn:gfm:test"><t:Art>C</t:Art><t:Plz>1234</t:Plz><t:Name>Erika Muster</t:Name><t:Betrag>1,50</t:Betrag></t:Auftrag>)", own);
        CHECK(!r.valid && r.schema == "custom" && r.errors.size() == 5);
        CHECK(r.errors[0].element == "t:Auftrag" && r.errors[0].message == "Pflichtattribut nr fehlt");
        CHECK(r.errors[1].element == "t:Art" && r.errors[1].message == "Wert 'C' ist nicht erlaubt. Erlaubt: {'A', 'B'}");
        CHECK(r.errors[2].message == "Wert '1234' hat nicht die vorgeschriebene Form (Muster [0-9]{5})");
        CHECK(r.errors[3].message == "Wert zu lang: 12 Zeichen, erlaubt sind höchstens 5");
        CHECK(r.errors[4].message == "Wert '1,50' passt nicht zum Typ xs:decimal (Zahl mit Punkt als Dezimaltrenner, z. B. 1234.50)");
        CHECK(r.errors[4].path == "/t:Auftrag/t:Betrag");
        const x::ValidationResult one = x::validate(
            R"(<t:Auftrag xmlns:t="urn:gfm:test"><t:Art>C</t:Art><t:Plz>1234</t:Plz><t:Name>Erika Muster</t:Name><t:Betrag>1,50</t:Betrag></t:Auftrag>)", own, 2);
        const gfm::json::Value j = parse(x::validation_json(one));
        CHECK(txt(j, "errorCount") == "5" && flag(j, "truncated") == "true" && at(j, "errors")->items.size() == 2);
    }
    x::SchemaSource broken;
    broken.text = "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:element name=\"a\" type=\"xs:gibtsnicht\"/></xs:schema>";
    CHECK(throws_code([&] { (void)x::validate("<a/>", broken); }, "XML_SCHEMA_ERROR"));
    broken.text = "<xs:schema";
    CHECK(throws_code([&] { (void)x::validate("<a/>", broken); }, "XML_SCHEMA_ERROR"));

    // Eigenes Schema als Datei mit include/import relativ dazu; Verweise ins Netz und externe Entitäten nicht
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("gfm-xsd-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir / "teile");
    auto write = [&](const fs::path& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; };
    write(dir / "haupt.xsd", R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" xmlns:a="urn:gfm:adresse" targetNamespace="urn:gfm:brief" xmlns="urn:gfm:brief" elementFormDefault="qualified">
  <xs:import namespace="urn:gfm:adresse" schemaLocation="teile/adresse%20typen.xsd"/>
  <xs:include schemaLocation="./teile/../teile/text.xsd"/>
  <xs:element name="Brief"><xs:complexType><xs:sequence><xs:element ref="a:Ort"/><xs:element name="Text" type="TextTyp"/></xs:sequence></xs:complexType></xs:element>
</xs:schema>)");
    write(dir / "teile" / "adresse typen.xsd", R"(<!DOCTYPE xs:schema [ <!ENTITY ns "urn:gfm:adresse"> ]>
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" targetNamespace="&ns;" elementFormDefault="qualified">
  <xs:element name="Ort"><xs:simpleType><xs:restriction base="xs:string"><xs:minLength value="2"/></xs:restriction></xs:simpleType></xs:element>
</xs:schema>)");
    write(dir / "teile" / "text.xsd", R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" targetNamespace="urn:gfm:brief" elementFormDefault="qualified">
  <xs:simpleType name="TextTyp"><xs:restriction base="xs:string"><xs:maxLength value="10"/></xs:restriction></xs:simpleType>
</xs:schema>)");
    x::SchemaSource file;
    file.path = (dir / "haupt.xsd").string();
    CHECK(x::validate(R"(<Brief xmlns="urn:gfm:brief"><Ort xmlns="urn:gfm:adresse">Ulm</Ort><Text>Hallo</Text></Brief>)", file).valid);
    {
        const x::ValidationResult r = x::validate(R"(<Brief xmlns="urn:gfm:brief"><Ort xmlns="urn:gfm:adresse">U</Ort><Text>Hallo Welt!</Text></Brief>)", file);
        CHECK(!r.valid && r.errors.size() == 2 && r.errors[0].message == "Wert zu kurz: 1 Zeichen, nötig sind mindestens 2");
    }
    x::SchemaSource textWithRefs;
    textWithRefs.text = "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:import namespace=\"urn:gfm:brief\" schemaLocation=\"teile/text.xsd\"/></xs:schema>";
    CHECK(throws_code([&] { (void)x::validate("<a/>", textWithRefs); }, "XML_SCHEMA_ERROR"));
    textWithRefs.baseDir = dir.string();
    CHECK(!throws_any([&] { (void)x::validate("<a/>", textWithRefs); }));
    write(dir / "netz.xsd", R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:import namespace="urn:x" schemaLocation="http://127.0.0.1:9/x.xsd"/></xs:schema>)");
    x::SchemaSource net;
    net.path = (dir / "netz.xsd").string();
    CHECK(throws_code([&] { (void)x::validate("<a/>", net); }, "XML_SCHEMA_ERROR"));
    write(dir / "geheim.txt", "GEHEIM-4711");
    const std::string geheimUri = "file://" + (dir / "geheim.txt").string();
    x::SchemaSource xxe;
    xxe.text = "<!DOCTYPE xs:schema [ <!ENTITY g SYSTEM \"" + geheimUri + "\"> ]>"
               "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:annotation><xs:documentation>&g;</xs:documentation></xs:annotation>"
               "<xs:element name=\"a\"/></xs:schema>";
    try {
        (void)x::validate("<a/>", xxe);
        CHECK(false);
    } catch (const gfm::Error& err) {
        CHECK(err.code == "XML_SCHEMA_ERROR" && std::string(err.what()).find("externe Entit") != std::string::npos);
    }
    write(dir / "fehlt.xsd", R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:include schemaLocation="gibtsnicht.xsd"/></xs:schema>)");
    x::SchemaSource missing;
    missing.path = (dir / "fehlt.xsd").string();
    CHECK(throws_code([&] { (void)x::validate("<a/>", missing); }, "FILE_NOT_FOUND"));
    {
        // Instanz mit externer Entität: wird nicht geladen, der Inhalt taucht nirgends auf
        const std::string inst = "<!DOCTYPE t:Auftrag [ <!ENTITY g SYSTEM \"" + geheimUri + "\"> ]>"
                                 "<t:Auftrag xmlns:t=\"urn:gfm:test\" nr=\"1\"><t:Art>&g;</t:Art><t:Plz>12345</t:Plz><t:Name>a</t:Name><t:Betrag>1</t:Betrag></t:Auftrag>";
        const x::ValidationResult r = x::validate(inst, own);
        CHECK(!r.valid && r.errors.size() == 1 && r.errors[0].message.find("externe Entit") != std::string::npos);
        CHECK(x::validation_json(r).find("GEHEIM") == std::string::npos);
        // interne Entitäten werden eingesetzt und geprüft
        CHECK(x::validate("<!DOCTYPE t:Auftrag [ <!ENTITY art \"B\"> ]><t:Auftrag xmlns:t=\"urn:gfm:test\" nr=\"&art;\"><t:Art>&art;</t:Art>"
                          "<t:Plz>12345</t:Plz><t:Name>a</t:Name><t:Betrag>1</t:Betrag></t:Auftrag>", own).valid);
        // Verweis auf eine Entität aus einer (nicht geladenen) externen DTD
        const x::ValidationResult u = x::validate("<!DOCTYPE t:Auftrag SYSTEM \"auftrag.dtd\"><t:Auftrag xmlns:t=\"urn:gfm:test\" nr=\"1\">"
                                                  "<t:Art>&art;</t:Art><t:Plz>12345</t:Plz><t:Name>a</t:Name><t:Betrag>1</t:Betrag></t:Auftrag>", own);
        CHECK(!u.valid && u.errors.size() == 1 && u.errors[0].message.find("&art;") != std::string::npos);
    }
    std::error_code ec;
    fs::remove_all(dir, ec);

    // Empfang: Schemaprüfung gehört dazu (abschaltbar); Befund "XSD" mit Hinweis und Zeile
    const gfm::json::Value rec = parse(e::receive_json(e::open_incoming(cii), nullptr));
    CHECK(txt(rec, "check.schema") == "cii" && flag(rec, "check.schemaValid") == "true" && flag(rec, "check.valid") == "true");
    std::string bad = cii;
    bad.replace(bad.find("<ram:TypeCode>380</ram:TypeCode>"), 32, "<ram:TypeCode>380</ram:TypeCode><ram:Typ>1</ram:Typ>");
    const gfm::json::Value rb = parse(e::receive_json(e::open_incoming(bad), nullptr));
    CHECK(flag(rb, "check.schemaValid") == "false" && flag(rb, "check.valid") == "false" && txt(rb, "check.findings.0.rule") == "XSD" &&
          txt(rb, "check.findings.0.message").rfind("ram:Typ: Element an dieser Stelle nicht erwartet", 0) == 0 &&
          txt(rb, "check.findings.0.message").find("(Zeile 13)") != std::string::npos &&
          txt(rb, "check.findings.0.hint").find("Schema") != std::string::npos);
    const gfm::json::Value noSchema = parse(R"({"schema":false,"view":false})");
    const gfm::json::Value rn = parse(e::receive_json(e::open_incoming(bad), &noSchema));
    CHECK(txt(rn, "check.schemaValid") == "<fehlt>" && flag(rn, "check.valid") == "true");
    CHECK(e::schema_findings(cii).empty());
    std::string name;
    CHECK(e::schema_findings(bad, "zugferd", &name).size() == 1 && name == "cii");
}

// EInvoice.Map: Zuordnung mit Attrappe statt FileMaker (Felder, Formeln, feste Werte, SQL-Listen, Container, _sources)
struct FakeMapContext : gfm::biz::einv::MapContext {
    std::map<std::string, gfm::biz::einv::MapValue> values;
    std::vector<std::vector<gfm::biz::einv::MapValue>> rows;
    std::string lastSql, lastFile;
    std::vector<std::string> lastParams;
    bool evaluate(const std::string& expr, gfm::biz::einv::MapValue& out, std::string& error) override {
        using K = gfm::biz::einv::MapValue::Kind;
        if (expr.size() >= 2 && expr.front() == '"' && expr.back() == '"') {  // Textkonstante
            out = {};
            out.kind = K::Text;
            for (size_t i = 1; i + 1 < expr.size(); ++i) {
                if (expr[i] == '\\' && i + 2 < expr.size()) ++i;
                out.text += expr[i];
            }
            return true;
        }
        const auto it = values.find(expr);
        if (it == values.end()) {
            error = "FileMaker-Fehler 102 (Feld fehlt)";
            return false;
        }
        out = it->second;
        return true;
    }
    bool query(const std::string& file, const std::string& sql, const std::vector<std::string>& params,
               std::vector<std::vector<gfm::biz::einv::MapValue>>& out, std::string& error) override {
        lastSql = sql;
        lastFile = file;
        lastParams = params;
        if (sql.find("Fehler") != std::string::npos) {
            error = "FileMaker-SQL-Fehler 8310: FQL0002/(1:7): There is an error in the syntax of the query.";
            return false;
        }
        out = rows;
        return true;
    }
};

void test_einvoice_map() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    using gfm::json::parse;
    using K = e::MapValue::Kind;
    auto mv = [](K k, const std::string& t, const std::string& fn = "") {
        e::MapValue v;
        v.kind = k;
        v.text = t;
        v.filename = fn;
        return v;
    };
    FakeMapContext fm;
    fm.values["Rechnungen::Nummer"] = mv(K::Text, "RE-2026-0042");
    fm.values["Rechnungen::Datum"] = mv(K::Date, "2026-12-10");
    fm.values["Rechnungen::Datum + 14"] = mv(K::Date, "2026-12-24");
    fm.values["Kunden::Firma"] = mv(K::Text, "Muster GmbH");
    fm.values["Kunden::Ort"] = mv(K::Empty, "");
    fm.values["Kunden::PLZ"] = mv(K::Text, "01234");
    fm.values["Firma::IBAN"] = mv(K::Text, "DE02120300000000202051");
    fm.values["Rechnungen::Hinweis"] = mv(K::Text, "Zeile 1\rZeile 2");
    fm.values["Rechnungen::ID"] = mv(K::Number, "42");
    fm.values["Rechnungen::Anlage"] = mv(K::Binary, "JVBERi0=", "Stundenzettel.pdf");
    fm.rows = {{mv(K::Text, "Beratung"), mv(K::Number, "10"), mv(K::Number, "150.5"), mv(K::Number, "1")},
               {mv(K::Text, "Reise"), mv(K::Number, "1"), mv(K::Number, "-20"), mv(K::Number, "2")}};
    const gfm::json::Value mapping = parse(R"({
        "format": "xrechnung-cii",
        "fixed": {"currency": "EUR", "typeCode": "380", "payment.meansCode": "58", "seller": {"name": "Beispiel AG"}},
        "fields": {"number": "Rechnungen::Nummer", "issueDate": "Rechnungen::Datum", "dueDate": "Rechnungen::Datum + 14",
                   "buyer.name": "Kunden::Firma", "buyer.address.city": "Kunden::Ort", "buyer.address.postcode": "Kunden::PLZ",
                   "payment.accounts[0].iban": "Firma::IBAN", "notes[0]": "Rechnungen::Hinweis",
                   "attachments[0].content": "Rechnungen::Anlage", "attachments[0].id": "\"Anlage 1\"",
                   "lines[1].description": "\"Fahrtkosten pauschal\""},
        "lists": {"lines": {"sql": "SELECT Text, Menge, Preis, Pos FROM Positionen WHERE RechnungID = ? ORDER BY Pos",
                            "params": ["Rechnungen::ID"], "columns": ["name", "quantity", "price", ""],
                            "fixed": {"unit": "H87", "taxCategory": "S", "taxRate": 19}}}})");
    const gfm::json::Value m = e::map_model(mapping, fm, nullptr);
    CHECK(txt(m, "format") == "xrechnung-cii" && txt(m, "number") == "RE-2026-0042" && txt(m, "issueDate") == "2026-12-10" &&
          txt(m, "dueDate") == "2026-12-24" && txt(m, "seller.name") == "Beispiel AG" && txt(m, "currency") == "EUR");
    CHECK(txt(m, "buyer.address.city") == "<fehlt>" && txt(m, "buyer.address.postcode") == "01234" &&
          txt(m, "payment.accounts.0.iban") == "DE02120300000000202051" && txt(m, "notes.0") == "Zeile 1\nZeile 2");
    CHECK(txt(m, "attachments.0.content") == "JVBERi0=" && txt(m, "attachments.0.filename") == "Stundenzettel.pdf" &&
          txt(m, "attachments.0.mimeType") == "application/pdf" && txt(m, "attachments.0.id") == "Anlage 1");
    CHECK(at(m, "lines")->items.size() == 2 && txt(m, "lines.0.name") == "Beratung" && txt(m, "lines.0.price") == "150.5" &&
          at(m, "lines.0.price")->is(gfm::json::Value::Type::Number) && txt(m, "lines.1.unit") == "H87" &&
          txt(m, "lines.1.taxRate") == "19" && txt(m, "lines.1.description") == "Fahrtkosten pauschal" &&
          txt(m, "lines.0.Pos") == "<fehlt>");
    CHECK(fm.lastParams.size() == 1 && fm.lastParams[0] == "Rechnungen::ID" && fm.lastFile.empty());
    auto src = [&](const gfm::json::Value& model, const std::string& key) {
        const gfm::json::Value* so = model.get("_sources");
        const gfm::json::Value* v = so ? so->get(key) : nullptr;
        return v ? v->s : std::string("<fehlt>");
    };
    CHECK(src(m, "number") == "Rechnungen::Nummer" && src(m, "lines[].name") == "SQL lines: Text" &&
          src(m, "lines[].price") == "SQL lines: Preis" && src(m, "buyer.address.city") == "Kunden::Ort");
    // Befund nennt das FileMaker-Feld, aus dem der (leere) Wert kommen sollte
    const gfm::json::Value f = parse(e::findings_json(e::check(m, "xrechnung-cii"), &m));
    bool cityField = false;
    for (const auto& x : f.items)
        if (txt(x, "path") == "buyer.address.city" && txt(x, "field") == "Kunden::Ort") cityField = true;
    CHECK(cityField);
    // verschachtelt, wie JSONSetElement ( "{}" ; "fields.buyer.name" ; … ) es anlegt: gleiches Modell
    {
        const gfm::json::Value nested = parse(R"({"format":"xrechnung-cii",
            "fixed": {"currency":"EUR","typeCode":"380","payment":{"meansCode":"58"},"seller":{"name":"Beispiel AG"}},
            "fields": {"number":"Rechnungen::Nummer","issueDate":"Rechnungen::Datum","dueDate":"Rechnungen::Datum + 14",
                       "buyer":{"name":"Kunden::Firma","address":{"city":"Kunden::Ort","postcode":"Kunden::PLZ"}},
                       "payment":{"accounts":[{"iban":"Firma::IBAN"}]},"notes":["Rechnungen::Hinweis"],
                       "attachments":[{"content":"Rechnungen::Anlage","id":"\"Anlage 1\""}],
                       "lines":[{},{"description":"\"Fahrtkosten pauschal\""}]},
            "lists": {"lines": {"sql": "SELECT Text, Menge, Preis, Pos FROM Positionen WHERE RechnungID = ? ORDER BY Pos",
                                "params": ["Rechnungen::ID"], "columns": ["name", "quantity", "price", ""],
                                "fixed": {"unit": "H87", "taxCategory": "S", "taxRate": 19}}}})");
        fm.rows = {{mv(K::Text, "Beratung"), mv(K::Number, "10"), mv(K::Number, "150.5"), mv(K::Number, "1")},
                   {mv(K::Text, "Reise"), mv(K::Number, "1"), mv(K::Number, "-20"), mv(K::Number, "2")}};
        const gfm::json::Value mn = e::map_model(nested, fm, nullptr);
        CHECK(gfm::json::serialize(mn) == gfm::json::serialize(m));
    }
    // ohne _sources; leere Werte behalten
    const gfm::json::Value o = parse(R"({"sources":false,"keepEmpty":true})");
    const gfm::json::Value m2 = e::map_model(mapping, fm, &o);
    CHECK(txt(m2, "_sources") == "<fehlt>" && txt(m2, "buyer.address.city") == "");
    // Fehler: alle gesammelt, mit Pfad und Ausdruck
    try {
        (void)e::map_model(parse(R"({"fields":{"number":"Rechnungen::Nummr","buyer.name":"Kunden::Firma","issueDate":"Datum"},
                                     "lists":{"lines":{"sql":"SELECT Fehler","columns":["name"]}}})"), fm, nullptr);
        CHECK(false);
    } catch (const gfm::Error& err) {
        const gfm::json::Value d = parse(err.detail);
        CHECK(err.code == "EINVOICE_MAPPING" && at(d, "problems")->items.size() == 3 && txt(d, "problems.0.path") == "lines" &&
              txt(d, "problems.1.expression") == "Rechnungen::Nummr" && txt(d, "problems.1.message").find("102") != std::string::npos);
    }
    CHECK(throws_code([&] { (void)e::map_model(parse(R"({"felder":{}})"), fm, nullptr); }, "INVALID_PARAMETER"));
    CHECK(throws_code([&] { (void)e::map_model(parse(R"({"fields":{"lines[x].name":"\"a\""}})"), fm, nullptr); }, "INVALID_PARAMETER"));
    {
        fm.rows = {{mv(K::Text, "a"), mv(K::Text, "b")}};
        CHECK(throws_code([&] { (void)e::map_model(parse(R"({"lists":{"lines":{"sql":"SELECT a FROM t","columns":["name"]}}})"), fm, nullptr); },
                          "EINVOICE_MAPPING"));
        fm.rows = {{mv(K::Text, "Hinweis A")}, {mv(K::Text, "Hinweis B")}};
        const gfm::json::Value n = e::map_model(parse(R"({"lists":{"notes":{"sql":"SELECT Text FROM Hinweise","columns":["."]}}})"), fm, nullptr);
        CHECK(txt(n, "notes.1") == "Hinweis B" && src(n, "notes[]") == "SQL notes: Text");
    }

    // Gerüst aus der Vorlage: mit Textkonstanten ausgewertet ergibt es wieder ein prüfbares Modell
    for (const char* fmt : {"xrechnung-cii", "zugferd-en16931", "peppol", "ebinterface"}) {
        const gfm::json::Value sk = e::mapping_template(fmt, nullptr);
        CHECK(txt(sk, "fields.number") == "\"RE-2026-0001\"" && txt(sk, "lists.lines.sql").rfind("SELECT Position, Bezeichnung, Menge", 0) == 0 &&
              txt(sk, "lists.lines.params.0") == "Rechnungen::ID" && at(sk, "_help") != nullptr);
        const gfm::json::Value t = e::template_model(fmt, nullptr);
        FakeMapContext lit;
        std::vector<e::MapValue> row;
        for (const auto& c : at(sk, "lists.lines.columns")->items) {
            const gfm::json::Value* v = at(at(t, "lines")->items[0], c.s);
            row.push_back(mv(K::Text, v ? (v->is(gfm::json::Value::Type::String) ? v->s : gfm::json::serialize(*v)) : ""));
        }
        lit.rows = {row};
        const gfm::json::Value back = e::map_model(sk, lit, nullptr);
        const auto findings = e::check(back, fmt);
        for (const auto& x : findings)
            if (x.severity == "error") std::fprintf(stderr, "    Gerüst %s: %s %s %s\n", fmt, x.rule.c_str(), x.path.c_str(), x.message.c_str());
        CHECK(errors_of(findings) == 0);
    }
}

// ZUGFeRD 2.6 / Factur-X 1.10: EXTENDED-Preise mit Preisart, effektiver Nettopreis, negative Einzelpreise und die
// D16B-Schemaprüfung mit den 2.6-Lockerungen
void test_zugferd26() {
    using namespace biztest;
    namespace e = gfm::biz::einv;
    namespace x = gfm::xml;
    using gfm::json::parse;
    auto ersetze = [](std::string t, const std::string& alt, const std::string& neu) {
        const size_t p = t.find(alt);
        CHECK(p != std::string::npos);
        if (p != std::string::npos) t.replace(p, alt.size(), neu);
        return t;
    };
    auto zahl = [](const std::string& v, const char* a, const char* b) { return v == a || v == b; };
    auto anzahl = [](const std::vector<e::Finding>& f, const std::string& rule, const std::string& sev) {
        size_t n = 0;
        for (const auto& y : f) n += y.rule == rule && y.severity == sev;
        return n;
    };
    const std::string mitPreisarten = ersetze(kInvoice, R"("price":"95.50",)",
        R"("price":"95.50","effectivePrice":"90.00","priceVariants":[{"kind":"net","typeCode":"AAL","amount":"99.00"},)"
        R"({"kind":"gross","typeCode":"AAK","amount":"100.00","baseQuantity":"1"}],)");
    const gfm::json::Value inv = parse(mitPreisarten);
    CHECK(errors_of(e::check(inv, "zugferd-extended")) == 0);
    CHECK(anzahl(e::check(inv, "zugferd-en16931"), "GFM-FX-EXTENDED", "warning") == 2);

    // EXTENDED schreibt beides: maßgeblicher Nettopreis vor dem mit Preisart, effektiver Preis zuletzt
    const std::string xml = e::create(inv, "zugferd-extended", nullptr);
    CHECK(count(xml, "<ram:EffectiveNetProductTradePrice>") == 1 && count(xml, "<ram:TypeCode>AAL</ram:TypeCode>") == 1 &&
          count(xml, "<ram:TypeCode>AAK</ram:TypeCode>") == 1 && count(xml, "<ram:NetPriceProductTradePrice>") == 3);
    CHECK(xml.find("<ram:GrossPriceProductTradePrice>") < xml.find("<ram:NetPriceProductTradePrice>") &&
          xml.find("<ram:NetPriceProductTradePrice>") < xml.find("AAL") && xml.find("AAL") < xml.find("EffectiveNet"));
    const gfm::json::Value back = e::read(xml);
    CHECK(zahl(txt(back, "lines.0.price"), "95.50", "95.5") && zahl(txt(back, "lines.0.effectivePrice"), "90.00", "90"));
    CHECK(txt(back, "lines.0.grossPrice") == "<fehlt>");  // nur ein Bruttopreis mit Preisart, kein maßgeblicher
    CHECK(txt(back, "lines.0.priceVariants.0.kind") == "gross" && txt(back, "lines.0.priceVariants.0.typeCode") == "AAK" &&
          txt(back, "lines.0.priceVariants.1.kind") == "net" && txt(back, "lines.0.priceVariants.1.typeCode") == "AAL" &&
          zahl(txt(back, "lines.0.priceVariants.1.amount"), "99.00", "99"));
    CHECK(txt(back, "lines.1.priceVariants") == "<fehlt>");
    // andere Profile lassen beides weg
    const std::string en = e::create(inv, "zugferd-en16931", nullptr);
    CHECK(en.find("EffectiveNet") == std::string::npos && en.find("AAL") == std::string::npos);
    // Preisart außerhalb der Codeliste, zu viele Preise einer Art
    CHECK(errors_of(e::check(parse(ersetze(mitPreisarten, "AAL", "XYZ")), "zugferd-extended"), "GFM-FX-PRICETYPE") == 1);
    CHECK(throws_any([&] { (void)e::create(parse(ersetze(mitPreisarten, "AAL", "XYZ")), "zugferd-extended", nullptr); }));
    const std::string dreiNetto = ersetze(mitPreisarten, R"({"kind":"net","typeCode":"AAL","amount":"99.00"},)",
        R"({"kind":"net","typeCode":"AAL","amount":"99.00"},{"kind":"net","typeCode":"AAK","amount":"98.00"},)"
        R"({"kind":"net","typeCode":"AAK","amount":"97.00"},)");
    CHECK(errors_of(e::check(parse(dreiNetto), "zugferd-extended"), "GFM-FX-PRICETYPE") == 1);

    // Negative Einzelpreise: in EXTENDED erlaubt, sonst BR-27
    const gfm::json::Value neg = parse(ersetze(kInvoice, R"("price":"24.95")", R"("price":"-24.95")"));
    CHECK(errors_of(e::check(neg, "zugferd-extended"), "BR-27") == 0 && errors_of(e::check(neg, "zugferd-en16931"), "BR-27") == 1);
    CHECK(!throws_any([&] { (void)e::create(neg, "zugferd-extended", nullptr); }));

    // Schemaprüfung: D16B mit 2.6-Lockerungen für Factur-X, streng für XRechnung und mit schema "d16b"
    x::SchemaSource aut;
    aut.builtin = "auto";
    x::SchemaSource streng;
    streng.builtin = "d16b";
    const x::ValidationResult ra = x::validate(xml, aut);
    CHECK(ra.valid && ra.schema == "cii" && ra.notes.size() == 2);
    CHECK(!x::validate(xml, streng).valid);
    auto ohne_lieferung = [&](std::string t) {
        const size_t a = t.find("<ram:ApplicableHeaderTradeDelivery");
        const size_t ende = t.find("<ram:ApplicableHeaderTradeSettlement");
        CHECK(a != std::string::npos && ende != std::string::npos && a < ende);
        if (a != std::string::npos && ende != std::string::npos && a < ende) t.erase(a, ende - a);
        return t;
    };
    const std::string enOhne = ohne_lieferung(en);
    const x::ValidationResult re = x::validate(enOhne, aut);
    CHECK(re.valid && re.notes.size() == 1 && re.notes[0].find("ApplicableHeaderTradeDelivery") == 0);
    CHECK(gfm::xml::validation_json(re).find("\"notes\":[\"ApplicableHeaderTradeDelivery") != std::string::npos);
    CHECK(!x::validate(ohne_lieferung(e::create(parse(kInvoice), "xrechnung-cii", nullptr)), aut).valid);
    // Empfang: schemagültig, der Hinweis steht als info-Befund dabei
    const gfm::json::Value rec = parse(e::receive_json(e::open_incoming(enOhne), nullptr));
    const gfm::json::Value* sv = at(rec, "check.schemaValid");
    CHECK(sv && sv->is(gfm::json::Value::Type::Bool) && sv->b);
    const gfm::json::Value* fs = at(rec, "check.findings");
    CHECK(fs && gfm::json::serialize(*fs).find("ApplicableHeaderTradeDelivery") != std::string::npos);
}

void test_biz() {
    test_decimal();
    test_iban();
    test_payment_payloads();
    test_sepa_files();
    test_bank_statements();
    test_text_format();
    test_text_template();
    test_csv();
    test_holidays();
    test_einvoice();
    test_einvoice_normalize();
    test_einvoice_catalog();
    test_einvoice_pdf_roundtrip();
    test_einvoice_receive();
    test_swissqr();
    test_xsd();
    test_zugferd26();
    test_einvoice_map();
    test_payment_qr_images();
    test_bank_directory();
}
