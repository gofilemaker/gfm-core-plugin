// gFM Core – Modul Zahlungsverkehr: IBAN/BIC/Gläubiger-ID, SEPA-Dateien, Kontoauszüge, Prüfziffern
//
// Ersetzt in gFM die Custom Functions CheckIBAN/MakeIBAN, das SEPA-XML aus Textbausteinen (pain.001/.008) und das
// Lesen von camt-Dateien über BE_XPath. Alles ohne Netz; die Bankleitzahlendatei der Bundesbank (optional) liegt im
// Einstellungsordner als bankleitzahlen.txt. Formate und Schlüssel: docs/ZAHLUNGSVERKEHR.md.
#include <filesystem>
#include <mutex>

#include "biz/iban.h"
#include "biz/payment.h"
#include "biz_io.h"
#include "core/fmx.h"

namespace gfm {
namespace {

namespace fs = std::filesystem;

// Bankleitzahlendatei einmal laden (beim ersten IBAN.Check), danach nur, wenn sie sich ändert
void ensure_bank_directory() {
    static std::mutex mu;
    static fs::file_time_type loadedTime{};
    static std::string loadedPath;
    std::lock_guard<std::mutex> lock(mu);
    const std::string dir = config_dir_path();
    if (dir.empty()) return;
    std::error_code ec;
    for (const char* name : {"bankleitzahlen.txt", "blz.txt"}) {
        const fs::path p = fs::u8path(dir) / name;
        if (!fs::is_regular_file(p, ec)) continue;
        const auto t = fs::last_write_time(p, ec);
        if (p.u8string() == loadedPath && t == loadedTime) return;
        biz::load_bank_directory(p.u8string());
        loadedPath = p.u8string();
        loadedTime = t;
        return;
    }
}

std::string iban_json(const biz::IbanInfo& i) {
    std::vector<std::pair<std::string, std::string>> m = {
        {"valid", json::boolean(i.valid)},
        {"error", json::quote(i.error)},
        {"iban", json::quote(i.iban)},
        {"formatted", json::quote(i.formatted)},
        {"country", json::quote(i.country)},
        {"checkDigits", json::quote(i.checkDigits)},
        {"bban", json::quote(i.bban)},
        {"bankCode", json::quote(i.bankCode)},
        {"branchCode", json::quote(i.branchCode)},
        {"account", json::quote(i.account)},
        {"expectedLength", json::number(i.expectedLength)},
        {"sepa", json::boolean(i.sepa)}};
    biz::BankInfo b;
    if (i.valid && i.country == "DE" && biz::find_bank(i.bankCode, b))
        m.emplace_back("bank", json::object({{"name", json::quote(b.name)},
                                             {"shortName", json::quote(b.shortName)},
                                             {"postcode", json::quote(b.postcode)},
                                             {"city", json::quote(b.city)},
                                             {"bic", json::quote(b.bic)},
                                             {"deleted", json::boolean(b.deleted)},
                                             {"successor", json::quote(b.successor)}}));
    return json::object(m);
}

// GFM ( "IBAN.Check" ; iban { ; ausgabe } )   ausgabe: json (Vorgabe), valid (1/0), formatted, electronic
void iban_check(Context& ctx) {
    ensure_bank_directory();
    const biz::IbanInfo i = biz::check_iban(ctx.args.text(0));
    const std::string out = utf::to_lower_ascii(ctx.args.text(1, "json"));
    if (out == "valid" || out == "gültig") return set_number(ctx.result, i.valid ? 1 : 0);
    if (out == "formatted" || out == "papier") return set_text(ctx.result, i.valid ? i.formatted : "");
    if (out == "electronic" || out == "elektronisch") return set_text(ctx.result, i.valid ? i.iban : "");
    if (out != "json") throw Error(err::InvalidParameter, "ausgabe: json, valid, formatted oder electronic");
    set_text(ctx.result, iban_json(i));
}

// GFM ( "IBAN.Create" ; land ; bankleitzahl ; konto )   → IBAN (elektronisch); DE: BLZ 8 + Konto 10 Stellen
void iban_create(Context& ctx) {
    std::string country = ctx.args.required(0, "land");
    for (char& c : country) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    auto clean = [](std::string s) {
        std::string r;
        for (char c : s)
            if (std::isalnum(static_cast<unsigned char>(c))) r += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return r;
    };
    const std::string bank = clean(ctx.args.text(1)), account = clean(ctx.args.text(2));
    if (account.empty()) throw Error(err::MissingParameter, "Parameter fehlt: konto");
    auto pad = [](const std::string& s, size_t n) { return s.size() >= n ? s : std::string(n - s.size(), '0') + s; };
    std::string bban;
    if (country == "DE") bban = pad(bank, 8) + pad(account, 10);
    else if (country == "AT") bban = pad(bank, 5) + pad(account, 11);
    else if (country == "CH" || country == "LI") bban = pad(bank, 5) + pad(account, 12);
    else bban = bank + account;
    const std::string iban = country + biz::iban_check_digits(country, bban) + bban;
    const biz::IbanInfo i = biz::check_iban(iban);
    if (!i.valid)
        throw Error(err::InvalidParameter, "IBAN nicht bildbar (" + i.error + ")",
                    json::object({{"iban", json::quote(iban)}, {"error", json::quote(i.error)}}));
    set_text(ctx.result, i.iban);
}

// GFM ( "Payment.Validate" ; art ; wert )   art: bic, creditorId, leitwegId, rf, qrReference, iban → 1/0
void payment_validate(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.required(0, "art"));
    const std::string v = ctx.args.text(1);
    bool ok;
    if (kind == "bic") ok = biz::check_bic(v);
    else if (kind == "creditorid" || kind == "gläubiger-id" || kind == "glaeubigerid") ok = biz::check_creditor_id(v);
    else if (kind == "leitwegid" || kind == "leitweg-id") ok = biz::check_leitweg_id(v);
    else if (kind == "rf") ok = biz::check_rf_reference(v);
    else if (kind == "qrreference" || kind == "qrr") ok = biz::check_qr_reference(v);
    else if (kind == "iban") ok = biz::check_iban(v).valid;
    else throw Error(err::InvalidParameter, "art: bic, creditorId, leitwegId, rf, qrReference oder iban");
    set_number(ctx.result, ok ? 1 : 0);
}

// GFM ( "Payment.RFReference" ; basis )   → RF-Gläubigerreferenz (ISO 11649)
void payment_rf(Context& ctx) { set_text(ctx.result, biz::rf_reference(ctx.args.required(0, "basis"))); }

// GFM ( "SEPA.CreditTransfer" ; daten { ; optionen ; ziel } )  → pain.001 (Text, Container oder Datei)
void sepa_ct(Context& ctx) {
    const json::Value data = bizio::json_arg(ctx, 0, "daten", true);
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    const std::string xml = biz::sepa_credit_transfer(data, opt.is(json::Value::Type::Object) ? &opt : nullptr);
    bizio::output(ctx, xml, xml, ctx.args.text(2));
}

// GFM ( "SEPA.DirectDebit" ; daten { ; optionen ; ziel } )  → pain.008
void sepa_dd(Context& ctx) {
    const json::Value data = bizio::json_arg(ctx, 0, "daten", true);
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    const std::string xml = biz::sepa_direct_debit(data, opt.is(json::Value::Type::Object) ? &opt : nullptr);
    bizio::output(ctx, xml, xml, ctx.args.text(2));
}

// GFM ( "Bank.ReadStatement" ; auszug { ; optionen } )  auszug: Text, Container oder Pfad (camt.05x, MT940/942) → JSON
void bank_read(Context& ctx) {
    const bizio::Input in = bizio::load(ctx, 0, "auszug");
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    set_text(ctx.result, biz::read_bank_statement(in.bytes, opt.is(json::Value::Type::Object) ? &opt : nullptr));
}

}  // namespace

void register_payment_module() {
    const std::string all = "mac,win,linux";
    register_function({"IBAN.Check", "IBAN.Check ( iban { ; ausgabe } )",
                       "IBAN prüfen (Länge, Aufbau, Prüfziffer; Bank aus der Bundesbank-Datei) → JSON, 1/0 oder Schreibweise",
                       1, 2, all, true, iban_check});
    register_function({"IBAN.Create", "IBAN.Create ( land ; bankleitzahl ; konto )", "IBAN aus Bankleitzahl und Konto bilden",
                       3, 3, all, true, iban_create});
    register_function({"Payment.Validate", "Payment.Validate ( art ; wert )",
                       "BIC, Gläubiger-ID, Leitweg-ID, RF- oder QR-Referenz prüfen → 1/0", 2, 2, all, true, payment_validate});
    register_function({"Payment.RFReference", "Payment.RFReference ( basis )", "RF-Gläubigerreferenz (ISO 11649) bilden", 1, 1,
                       all, true, payment_rf});
    register_function({"SEPA.CreditTransfer", "SEPA.CreditTransfer ( daten { ; optionen ; ziel } )",
                       "SEPA-Überweisungsdatei pain.001.001.09/.03 aus JSON", 1, 3, all, true, sepa_ct});
    register_function({"SEPA.DirectDebit", "SEPA.DirectDebit ( daten { ; optionen ; ziel } )",
                       "SEPA-Lastschriftdatei pain.008.001.08/.02 aus JSON", 1, 3, all, true, sepa_dd});
    register_function({"Bank.ReadStatement", "Bank.ReadStatement ( auszug { ; optionen } )",
                       "Kontoauszug camt.052/053/054 oder MT940/942 → JSON", 1, 2, all, true, bank_read});
}

}  // namespace gfm
