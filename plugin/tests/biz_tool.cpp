// gFM Core – Prüfwerkzeug für die Komfortbefehle ohne FileMaker (Testkette tools/einvoice-pruefung.py u. a.)
//
//   gfm_biz_tool read <xml>                     E-Rechnung → Modell (JSON auf stdout)
//   gfm_biz_tool create <json> <format>         Modell → XML
//   gfm_biz_tool check <json> [format]          Prüfergebnis (JSON)
//   gfm_biz_tool complete <json>                Modell mit gerechneten Summen
//   gfm_biz_tool template <format> [optionen]   Vorlage des Modells (EInvoice.Template)
//   gfm_biz_tool view <json>                    HTML-Ansicht
//   gfm_biz_tool bank <datei>                   Kontoauszug → JSON
//   gfm_biz_tool sepa-ct|sepa-dd <json> [optionen-json]
//   gfm_biz_tool girocode|swissqr <json>        QR-Inhalt
// Fehler: {"gfmError":…} auf stdout, Exit-Code 2.
#include <fstream>
#include <iostream>
#include <sstream>

#include "biz/einvoice.h"
#include "xml/xsd.h"
#include "biz/payment.h"
#include "util/util.h"

using namespace gfm;

static std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw Error(err::FileNotFound, "Datei nicht gefunden: " + path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Aufruf: gfm_biz_tool <befehl> <datei> [format|optionen]\n";
        return 1;
    }
    const std::string cmd = argv[1];
    try {
        if (cmd == "template") {
            json::Value opts;
            if (argc > 3) opts = json::parse(argv[3]);
            std::cout << json::serialize(biz::einv::template_model(argv[2], argc > 3 ? &opts : nullptr)) << "\n";
            return 0;
        }
        const std::string input = slurp(argv[2]);
        const std::string arg = argc > 3 ? argv[3] : "";
        if (cmd == "xsd") {  // xsd <xml-datei> [schema: Name oder XSD-Datei]
            xml::SchemaSource src;
            if (arg.empty() || !xml::builtin_schema_name(arg).empty()) src.builtin = arg.empty() ? "auto" : arg;
            else src.path = arg;
            std::cout << xml::validation_json(xml::validate(input, src)) << "\n";
            return 0;
        }
        if (cmd == "read") {
            std::cout << json::serialize(biz::einv::read(input)) << "\n";
        } else if (cmd == "create") {
            json::Value opts;
            const bool hasOpts = argc > 4;
            if (hasOpts) opts = json::parse(argv[4]);
            std::cout << biz::einv::create(json::parse(input), arg, hasOpts ? &opts : nullptr);
        } else if (cmd == "check") {
            std::cout << biz::einv::findings_json(biz::einv::check(json::parse(input), arg)) << "\n";
        } else if (cmd == "complete") {
            biz::Problems p;
            const json::Value v = biz::einv::complete(json::parse(input), p);
            std::cout << json::serialize(v) << "\n";
            if (!p.empty()) std::cerr << p.json_array() << "\n";
        } else if (cmd == "view") {
            std::cout << biz::einv::view_html(json::parse(input), nullptr);
        } else if (cmd == "bank") {
            std::cout << biz::read_bank_statement(input, nullptr) << "\n";
        } else if (cmd == "sepa-ct" || cmd == "sepa-dd") {
            json::Value opts;
            if (!arg.empty()) opts = json::parse(arg);
            const json::Value data = json::parse(input);
            std::cout << (cmd == "sepa-ct" ? biz::sepa_credit_transfer(data, arg.empty() ? nullptr : &opts)
                                           : biz::sepa_direct_debit(data, arg.empty() ? nullptr : &opts));
        } else if (cmd == "girocode") {
            std::cout << biz::girocode_payload(json::parse(input)) << "\n";
        } else if (cmd == "swissqr") {
            std::cout << biz::swissqr_payload(json::parse(input)) << "\n";
        } else {
            std::cerr << "Unbekannter Befehl: " << cmd << "\n";
            return 1;
        }
    } catch (const Error& e) {
        std::cout << error_json(e, cmd) << "\n";
        return 2;
    }
    return 0;
}
