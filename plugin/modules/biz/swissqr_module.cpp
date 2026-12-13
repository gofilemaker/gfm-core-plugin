// gFM Core – Modul Schweizer QR-Rechnung: Zahlteil mit Empfangsschein (PDF, SVG, Texte), Prüfen, Lesen,
// QR-Referenz, Rechnungsinformationen S1. Grundlage: Swiss Implementation Guidelines QR-bill 2.4.
// Daten (JSON) wie Barcode.SwissQR; Beschreibung: docs/ZAHLUNGSVERKEHR.md.
#include <cstdlib>

#include "barcode/barcode.h"
#include "biz/json_access.h"
#include "biz/payment.h"
#include "biz/swissqr.h"
#include "biz_io.h"
#include "core/fmx.h"
#include "image/image.h"

namespace gfm {

namespace {

const json::Value* opt_ptr(const json::Value& v) { return v.is(json::Value::Type::Object) ? &v : nullptr; }

biz::swissqr::Matrix qr_matrix(const std::string& payload) {
    barcode::Options o;
    o.type = "QRCODE";
    o.text = payload;
    o.option1 = 2;  // Fehlerkorrektur M (IG 4.1)
    const barcode::Modules m = barcode::modules(o);
    biz::swissqr::Matrix q;
    q.size = m.width;
    q.dark = m.dark;
    return q;
}

std::string with_pdf_extension(std::string name) {
    if (name.empty()) return "qr-rechnung.pdf";
    const std::string lower = utf::to_lower_ascii(name);
    if (lower.size() < 4 || lower.compare(lower.size() - 4, 4, ".pdf") != 0) name += ".pdf";
    return name;
}

// GFM ( "SwissQR.Bill" ; rechnung { ; optionen ; pdf } )  → PDF-Container (Vorgabe), SVG, Texte (JSON), Inhalt, PNG
void swissqr_bill(Context& ctx) {
    const json::Value bill = bizio::json_arg(ctx, 0, "rechnung", true);
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    bizio::swissqr_output(ctx, bill, opt_ptr(opt), 2);
}

// GFM ( "SwissQR.Check" ; rechnung )  → {"valid","errors":[{"field","message","hint"}],"warnings","payload"}
void swissqr_check(Context& ctx) {
    set_text(ctx.result, biz::swissqr::check_json(bizio::json_arg(ctx, 0, "rechnung", true)));
}

// GFM ( "SwissQR.Read" ; inhalt )  inhalt: Text des QR-Codes (z. B. vom Scanner) → JSON wie für SwissQR.Bill
void swissqr_read(Context& ctx) { set_text(ctx.result, biz::swissqr::read_json(bizio::load(ctx, 0, "inhalt").bytes)); }

// GFM ( "SwissQR.Reference" ; basis { ; ausgabe } )  → QR-Referenz (27 Ziffern); ausgabe "formatted" → in Gruppen
void swissqr_reference(Context& ctx) {
    const std::string r = biz::swissqr::qr_reference(ctx.args.required(0, "basis"));
    const std::string out = utf::to_lower_ascii(ctx.args.text(1));
    if (out == "formatted" || out == "papier") return set_text(ctx.result, biz::swissqr::format_reference("QRR", r));
    if (!out.empty() && out != "electronic" && out != "elektronisch")
        throw Error(err::InvalidParameter, "ausgabe: electronic (Vorgabe) oder formatted");
    set_text(ctx.result, r);
}

// GFM ( "SwissQR.BillInformation" ; daten )  JSON → "//S1/10/…"; "//S1/…" → JSON
void swissqr_bill_information(Context& ctx) {
    const std::string t = ctx.args.required(0, "daten");
    size_t a = 0;
    while (a < t.size() && (t[a] == ' ' || t[a] == '\r' || t[a] == '\n')) ++a;
    if (t.compare(a, 2, "//") == 0) return set_text(ctx.result, biz::swissqr::bill_information_json(t.substr(a)));
    set_text(ctx.result, biz::swissqr::bill_information(bizio::json_arg(ctx, 0, "daten", true)));
}

}  // namespace

void bizio::swissqr_output(Context& ctx, const json::Value& bill, const json::Value* opt, fmx::uint32 pdfIndex) {
    const std::string payload = biz::swissqr_payload(bill);
    std::string out = utf::to_lower_ascii(biz::jstr(opt, "output"));
    if (out.empty()) out = "pdf";
    const biz::swissqr::BillOptions bo = biz::swissqr::bill_options(opt);
    const std::string filename = biz::jstr(opt, "filename");
    if (out == "payload" || out == "text") return set_text(ctx.result, payload);
    if (out == "json" || out == "texts") return set_text(ctx.result, biz::swissqr::bill_texts_json(payload, bo));
    if (out == "svg") return set_text(ctx.result, biz::swissqr::bill_svg(payload, qr_matrix(payload), bo));
    if (out == "png") {
        // nur der Swiss QR Code mit Schweizerkreuz, 46 × 46 mm bei der eingetragenen Auflösung
        barcode::Options o;
        o.type = "QRCODE";
        o.text = payload;
        o.option1 = 2;
        const std::string scale = biz::jstr(opt, "scale");
        o.scale = scale.empty() ? 4 : std::atof(scale.c_str());
        if (o.scale <= 0 || o.scale > 50) throw Error(err::InvalidParameter, "scale: 0 < scale ≤ 50");
        image::Bitmap bmp = barcode::generate(o);
        biz::draw_swiss_cross(bmp);
        const std::vector<uint8_t> png = image::encode_png(bmp, bmp.width / (46.0 / 25.4));
        return set_image(ctx.result, "PNGf", png, bmp.width, bmp.height, filename.empty() ? "swissqr.png" : filename);
    }
    if (out != "pdf") throw Error(err::InvalidParameter, "output: pdf, svg, json, payload oder png");
    const biz::swissqr::Matrix qr = qr_matrix(payload);
    if (pdfIndex > 0 && ctx.args.size() > pdfIndex && !ctx.args.text(pdfIndex).empty()) {
        const bizio::Input in = bizio::load(ctx, pdfIndex, "pdf", {"PDF ", "FILE", "MAIN"});
        if (in.bytes.compare(0, 5, "%PDF-") != 0) throw Error(err::PdfNotAPdf, "Parameter pdf ist keine PDF");
        const std::string merged =
            biz::swissqr::add_bill_to_pdf(in.bytes, payload, qr, bo, biz::jstr(opt, "placement"));
        return set_file(ctx.result, "PDF ", merged, with_pdf_extension(filename.empty() ? in.filename : filename));
    }
    set_file(ctx.result, "PDF ", biz::swissqr::bill_pdf(payload, qr, bo), with_pdf_extension(filename));
}

void register_swissqr_module() {
    const std::string all = "mac,win,linux";
    register_function({"SwissQR.Bill", "SwissQR.Bill ( rechnung { ; optionen ; pdf } )",
                       "Schweizer QR-Rechnung: Zahlteil mit Empfangsschein als PDF (auch an eine PDF angehängt), SVG, "
                       "Texte fürs eigene Layout oder QR-Code",
                       1, 3, all, true, swissqr_bill});
    register_function({"SwissQR.Check", "SwissQR.Check ( rechnung )",
                       "QR-Rechnungsdaten prüfen → JSON mit Fehlern und Hinweisen (IG QR-bill 2.4)", 1, 1, all, true,
                       swissqr_check});
    register_function({"SwissQR.Read", "SwissQR.Read ( inhalt )",
                       "Inhalt eines Swiss QR Codes (z. B. vom Scanner) lesen und prüfen → JSON", 1, 1, all, true,
                       swissqr_read});
    register_function({"SwissQR.Reference", "SwissQR.Reference ( basis { ; ausgabe } )",
                       "QR-Referenz (27 Ziffern, Modulo 10 rekursiv) aus Kunden-/Rechnungsnummer bilden", 1, 2, all, true,
                       swissqr_reference});
    register_function({"SwissQR.BillInformation", "SwissQR.BillInformation ( daten )",
                       "Rechnungsinformationen nach S1 bilden (JSON → //S1/…) oder lesen (//S1/… → JSON)", 1, 1, all,
                       true, swissqr_bill_information});
}

}  // namespace gfm
