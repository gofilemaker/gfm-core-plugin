// gFM Core – Modul Bild: Barcodes (Zint), Bilder bearbeiten, Texterkennung
//
// Ersetzt MBS Barcode.Generate/SetOptions, GMImage.* (NewFromContainer, Scale, Rotate, Composite,
// SetType, GetWidth, WriteToPNGContainer, Destroy), Container.Export und OCR.* (Tesseract).
// Zustandslos: Container hinein, Container heraus – es gibt keine Bildnummern und nichts freizugeben.
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "barcode/barcode.h"
#include "biz/json_access.h"
#include "biz/payment.h"
#include "core/fmx.h"
#include "image/image.h"
#include "../biz/biz_io.h"

namespace gfm {
namespace {

namespace fs = std::filesystem;

constexpr double kDpi = 72;  // wie GraphicsMagick/MBS beim PNG ohne Auflösungsangabe

std::string with_extension(std::string name, const std::string& ext) {
    if (name.empty()) return "image." + ext;
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name.erase(dot);
    return name + "." + ext;
}

struct Loaded {
    ContainerData raw;
    image::Decoded img;
};

Loaded load(const Context& ctx, fmx::uint32 index, const char* name) {
    Loaded l;
    l.raw = read_container(ctx.args.data(index), name);
    const Stream* s = l.raw.best_image();
    if (!s) throw Error(err::ImageNotAnImage, std::string("Container enthält kein Bild: ") + name);
    l.img = image::decode(s->bytes.data(), s->bytes.size());
    return l;
}

void put_png(Context& ctx, const image::Bitmap& bmp, const std::string& filename, double dpi = kDpi) {
    const std::vector<uint8_t> png = image::encode(bmp, "png", 90, dpi);
    set_image(ctx.result, "PNGf", png, bmp.width, bmp.height, filename);
}

std::string out_name(const Context& ctx, fmx::uint32 index, const Loaded& l) {
    const std::string n = ctx.args.text(index);
    return n.empty() ? with_extension(l.raw.filename, "png") : n;
}

// GFM ( "Barcode.Generate" ; typ ; text { ; breite ; höhe ; drehung ; skalierung ; transparent ;
//       klartext ; kodierung ; option1 ; option2 ; option3 ; dateiname } )   → PNG-Container
void barcode_generate(Context& ctx) {
    barcode::Options o;
    o.type = ctx.args.required(0, "typ");
    o.text = ctx.args.text(1);
    if (o.text.empty()) throw Error(err::MissingParameter, "Parameter fehlt: text");
    o.width = static_cast<int>(ctx.args.integer(2, 0));
    o.height = static_cast<int>(ctx.args.integer(3, 0));
    o.rotation = static_cast<int>(ctx.args.integer(4, 0));
    o.scale = ctx.args.real(5, 0);
    o.transparent = static_cast<int>(ctx.args.integer(6, 0));
    o.showText = ctx.args.text(7).empty() ? -1 : static_cast<int>(ctx.args.integer(7, 1));
    const std::string enc = ctx.args.text(8);
    if (!enc.empty()) o.encoding = enc;
    o.option1 = static_cast<int>(ctx.args.integer(9, 0));
    o.option2 = static_cast<int>(ctx.args.integer(10, 0));
    o.option3 = static_cast<int>(ctx.args.integer(11, 0));
    const std::string name = ctx.args.text(12, "barcode.png");
    put_png(ctx, barcode::generate(o), name.empty() ? "barcode.png" : name);
}

// Zahlungs-QR-Code aus dem Inhalt: Fehlerkorrektur (L/M/Q/H, Vorgabe M wie EPC069-12 und Swiss QR IG),
// Modulgröße "scale" (Vorgabe 4), Ausgabe "png" (Container) oder "text" (nur der Inhalt)
void payment_qr(Context& ctx, const std::string& payload, const json::Value* opt, bool swissCross, const char* defaultName) {
    const std::string out = utf::to_lower_ascii(biz::jstr(opt, "output"));
    if (out == "text") return set_text(ctx.result, payload);
    if (!out.empty() && out != "png") throw Error(err::InvalidParameter, "output: png oder text");
    barcode::Options o;
    o.type = "QRCODE";
    o.text = payload;
    const std::string ecc = utf::to_lower_ascii(biz::jstr(opt, "ecc"));
    o.option1 = ecc.empty() || ecc == "m" ? 2 : ecc == "l" ? 1 : ecc == "q" ? 3 : ecc == "h" ? 4 : 0;
    if (o.option1 == 0) throw Error(err::InvalidParameter, "ecc: L, M, Q oder H");
    if (swissCross && o.option1 != 2) throw Error(err::InvalidParameter, "Swiss QR verlangt Fehlerkorrektur M");
    const std::string scale = biz::jstr(opt, "scale");
    o.scale = scale.empty() ? 4 : std::atof(scale.c_str());
    if (o.scale <= 0 || o.scale > 50) throw Error(err::InvalidParameter, "scale: 0 < scale ≤ 50");
    image::Bitmap bmp = barcode::generate(o);
    if (swissCross) biz::draw_swiss_cross(bmp);
    const std::string name = biz::jstr(opt, "filename");
    put_png(ctx, bmp, name.empty() ? defaultName : name);
}

// GFM ( "Barcode.GiroCode" ; empfänger ; iban ; betrag ; verwendungszweck { ; optionen } )  → PNG-Container
// optionen: bic, reference (RF/strukturiert statt Verwendungszweck), purpose (Zweck-Code, z. B. GDDS), info, version
// (002/001), ecc, scale, output (png/text), filename. Ein Verwendungszweck, der eine gültige RF-Referenz ist, wird als
// Referenz geschrieben (EPC069-12: entweder Referenz oder Text).
void barcode_girocode(Context& ctx) {
    const json::Value opt = bizio::json_arg(ctx, 4, "optionen", false);
    std::vector<std::pair<std::string, std::string>> m = {{"name", json::quote(ctx.args.text(0))},
                                                          {"iban", json::quote(ctx.args.text(1))}};
    biz::Decimal amount;
    if (bizio::number_arg(ctx, 2, amount)) m.emplace_back("amount", json::quote(amount.str()));
    std::string text = ctx.args.text(3), reference = biz::jstr(&opt, "reference");
    std::string compact;
    for (char c : text)
        if (c != ' ') compact += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (reference.empty() && compact.rfind("RF", 0) == 0 && biz::check_rf_reference(compact)) {
        reference = compact;
        text.clear();
    }
    m.emplace_back("text", json::quote(text));
    m.emplace_back("reference", json::quote(reference));
    for (const char* k : {"bic", "purpose", "info", "version"}) m.emplace_back(k, json::quote(biz::jstr(&opt, k)));
    const std::string payload = biz::girocode_payload(json::parse(json::object(m)));
    payment_qr(ctx, payload, opt.is(json::Value::Type::Object) ? &opt : nullptr, false, "girocode.png");
}

// GFM ( "Barcode.SwissQR" ; rechnung { ; optionen } )  → PNG-Container mit Schweizerkreuz (Swiss QR IG 2.4)
void barcode_swissqr(Context& ctx) {
    const json::Value bill = bizio::json_arg(ctx, 0, "rechnung", true);
    const json::Value opt = bizio::json_arg(ctx, 1, "optionen", false);
    payment_qr(ctx, biz::swissqr_payload(bill), opt.is(json::Value::Type::Object) ? &opt : nullptr, true, "swissqr.png");
}

// GFM ( "Barcode.Types" { ; mitAltnamen } )   → Liste (¶)
void barcode_types(Context& ctx) {
    std::string out;
    for (const auto& n : barcode::type_names(ctx.args.integer(0, 0) != 0)) out += (out.empty() ? "" : "\r") + n;
    set_text(ctx.result, out);
}

// GFM ( "Barcode.Version" )   → Zint-Version
void barcode_version(Context& ctx) { set_text(ctx.result, barcode::zint_version()); }

// GFM ( "Image.Info" ; bild )   → {"width","height","dpiX","dpiY","stream","filename","streams":[…]}
void image_info(Context& ctx) {
    const Loaded l = load(ctx, 0, "bild");
    std::vector<std::string> streams;
    for (const auto& s : l.raw.streams) streams.push_back(json::quote(s.type));
    set_text(ctx.result, json::object({{"width", json::number(l.img.bitmap.width)},
                                       {"height", json::number(l.img.bitmap.height)},
                                       {"dpiX", json::number(static_cast<long long>(l.img.dpiX + 0.5))},
                                       {"dpiY", json::number(static_cast<long long>(l.img.dpiY + 0.5))},
                                       {"alpha", json::boolean(!l.img.bitmap.opaque())},
                                       {"stream", json::quote(l.raw.best_image()->type)},
                                       {"filename", json::quote(l.raw.filename)},
                                       {"streams", json::array(streams)}}));
}

// GFM ( "Image.Scale" ; bild ; geometrie { ; dateiname } )   geometrie wie GMImage.Scale ("20%", "120x80", …)
void image_scale(Context& ctx) {
    const Loaded l = load(ctx, 0, "bild");
    const auto [w, h] = image::geometry_size(l.img.bitmap.width, l.img.bitmap.height, ctx.args.required(1, "geometrie"));
    put_png(ctx, image::scale(l.img.bitmap, w, h), out_name(ctx, 2, l), l.img.dpiX);
}

// GFM ( "Image.Rotate" ; bild ; grad { ; dateiname } )   im Uhrzeigersinn, Vielfache von 90
void image_rotate(Context& ctx) {
    const Loaded l = load(ctx, 0, "bild");
    const int deg = static_cast<int>(ctx.args.integer(1, 0));
    put_png(ctx, image::rotate(l.img.bitmap, deg), out_name(ctx, 2, l), l.img.dpiX);
}

// GFM ( "Image.Composite" ; bild ; overlay { ; gravity ; operator ; dateiname } )
//   gravity wie GMImage.Composite (Zahl oder "CenterGravity"); operator nur 1/"Over" (Vorgabe).
void image_composite(Context& ctx) {
    Loaded base = load(ctx, 0, "bild");
    const Loaded over = load(ctx, 1, "overlay");
    const int gravity = image::gravity_from(ctx.args.text(2, "1"));
    const std::string op = utf::to_lower_ascii(ctx.args.text(3, "1"));
    if (!(op.empty() || op == "1" || op == "over" || op == "overcompositeop"))
        throw Error(err::InvalidParameter, "Nur der Operator Over (1) wird unterstützt",
                    json::object({{"operator", json::quote(ctx.args.text(3))}}));
    const auto [x, y] = image::gravity_offset(gravity, base.img.bitmap.width, base.img.bitmap.height,
                                               over.img.bitmap.width, over.img.bitmap.height);
    image::composite_over(base.img.bitmap, over.img.bitmap, x, y);
    put_png(ctx, base.img.bitmap, out_name(ctx, 4, base), base.img.dpiX);
}

std::string normalize_format(const std::string& f) {
    std::string t = utf::to_lower_ascii(f);
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t == "jpg" || t == "jpeg") return "jpeg";
    if (t == "png" || t == "pngf") return "png";
    return t;
}

// GFM ( "Image.Convert" ; bild ; format { ; dateiname ; qualität } )   format png | jpeg; qualität 0–100 (90)
// Liegt das Bild schon im Zielformat vor, bleiben die Bytes unverändert.
void image_convert(Context& ctx) {
    const std::string fmt = normalize_format(ctx.args.required(1, "format"));
    if (fmt != "png" && fmt != "jpeg") throw Error(err::InvalidParameter, "Format muss png oder jpeg sein");
    const ContainerData raw = read_container(ctx.args.data(0), "bild");
    const char* type = fmt == "png" ? "PNGf" : "JPEG";
    std::string name = ctx.args.text(2);
    if (name.empty()) name = with_extension(raw.filename, fmt == "png" ? "png" : "jpg");
    const Stream* same = raw.find(type);
    const Stream* best = raw.best_image();
    if (same && best == same && !same->bytes.empty()) {
        const image::Decoded d = image::decode(same->bytes.data(), same->bytes.size());
        set_image(ctx.result, type, same->bytes, d.bitmap.width, d.bitmap.height, name);
        return;
    }
    if (!best) throw Error(err::ImageNotAnImage, "Container enthält kein Bild: bild");
    const image::Decoded d = image::decode(best->bytes.data(), best->bytes.size());
    const int q = static_cast<int>(ctx.args.integer(3, 90));
    set_image(ctx.result, type, image::encode(d.bitmap, fmt, q, d.dpiX), d.bitmap.width, d.bitmap.height, name);
}

// GFM ( "Image.Save" ; bild ; pfad { ; format ; qualität } )   → "" bei Erfolg
//   format: "JPEG"/"PNGf"/… wie MBS Container.Export (vorhandener Strom wird unverändert geschrieben),
//   png/jpeg wandeln bei Bedarf um; leer = nach Dateiendung, sonst Bild unverändert.
void image_save(Context& ctx) {
    const ContainerData raw = read_container(ctx.args.data(0), "bild");
    const std::string path = native_path(ctx, ctx.args.required(1, "pfad"));
    std::string fmtArg = ctx.args.text(2);
    std::string fmt = normalize_format(fmtArg);
    if (fmt.empty()) {
        const std::string ext = utf::to_lower_ascii(fs::path(path).extension().string());
        fmt = ext == ".jpg" || ext == ".jpeg" ? "jpeg" : ext == ".png" ? "png" : "";
    }
    std::vector<uint8_t> bytes;
    const Stream* direct = nullptr;
    if (fmt == "jpeg") direct = raw.find("JPEG");
    else if (fmt == "png") direct = raw.find("PNGf");
    else if (fmtArg.size() == 4) direct = raw.find(fmtArg.c_str());  // z. B. "PDF " oder "FILE"
    else if (fmt.empty()) direct = raw.best_image() ? raw.best_image() : raw.find("FILE");
    if (direct && !direct->bytes.empty()) {
        bytes = direct->bytes;
    } else if (fmt == "png" || fmt == "jpeg") {
        const Stream* best = raw.best_image();
        if (!best) throw Error(err::ImageNotAnImage, "Container enthält kein Bild: bild");
        const image::Decoded d = image::decode(best->bytes.data(), best->bytes.size());
        bytes = image::encode(d.bitmap, fmt, static_cast<int>(ctx.args.integer(3, 90)), d.dpiX);
    } else {
        throw Error(err::InvalidParameter, "Container enthält keinen Strom " + fmtArg,
                    json::object({{"format", json::quote(fmtArg)}}));
    }
    std::ofstream f(fs::path(path), std::ios::binary | std::ios::trunc);
    if (!f) throw Error(err::IoError, "Datei kann nicht geschrieben werden", json::object({{"path", json::quote(path)}}));
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!f) throw Error(err::IoError, "Schreiben fehlgeschlagen", json::object({{"path", json::quote(path)}}));
    set_text(ctx.result, "");
}

// GFM ( "OCR.Text" ; bild { ; sprachen ; modus } )   sprachen "deu", "eng+deu", "de-DE" …; modus accurate | fast
void ocr_text(Context& ctx) {
    const Loaded l = load(ctx, 0, "bild");
    const std::string mode = utf::to_lower_ascii(ctx.args.text(2, "accurate"));
    if (!(mode.empty() || mode == "accurate" || mode == "fast"))
        throw Error(err::InvalidParameter, "modus muss accurate oder fast sein");
    set_text(ctx.result, image::ocr_text(l.img.bitmap, ctx.args.text(1, "deu"), mode == "fast"));
}

}  // namespace

void register_image_module() {
    const std::string mac_win = "mac,win";  // Bilder lesen/schreiben: macOS ImageIO, Windows WIC (Block 10c)
    register_function({"Barcode.Generate",
                       "Barcode.Generate ( typ ; text { ; breite ; höhe ; drehung ; skalierung ; transparent ; klartext ; "
                       "kodierung ; option1 ; option2 ; option3 ; dateiname } )",
                       "Barcode als PNG (Zint, Parameter wie MBS)", 2, 13, "mac,win,linux", true, barcode_generate});
    register_function({"Barcode.GiroCode", "Barcode.GiroCode ( empfänger ; iban ; betrag ; verwendungszweck { ; optionen } )",
                       "EPC-QR-Code (GiroCode) nach EPC069-12 als PNG, Inhalt geprüft", 3, 5, "mac,win,linux", true,
                       barcode_girocode});
    register_function({"Barcode.SwissQR", "Barcode.SwissQR ( rechnung { ; optionen } )",
                       "QR-Code der Schweizer QR-Rechnung mit Schweizerkreuz als PNG", 1, 2, "mac,win,linux", true,
                       barcode_swissqr});
    register_function({"Barcode.Types", "Barcode.Types ( { mitAltnamen } )", "Barcode-Typen (Zint-Namen)", 0, 1,
                       "mac,win,linux", true, barcode_types});
    register_function({"Barcode.Version", "Barcode.Version", "Version der Barcode-Bibliothek Zint", 0, 0,
                       "mac,win,linux", true, barcode_version});
    register_function({"Image.Info", "Image.Info ( bild )", "Breite, Höhe, Auflösung, Ströme als JSON", 1, 1, mac_win, true,
                       image_info});
    register_function({"Image.Scale", "Image.Scale ( bild ; geometrie { ; dateiname } )",
                       "Skalieren wie GMImage.Scale (\"20%\", \"120x80\" …) → PNG", 2, 3, mac_win, true, image_scale});
    register_function({"Image.Rotate", "Image.Rotate ( bild ; grad { ; dateiname } )",
                       "Drehen um Vielfache von 90° im Uhrzeigersinn → PNG", 2, 3, mac_win, true, image_rotate});
    register_function({"Image.Composite", "Image.Composite ( bild ; overlay { ; gravity ; operator ; dateiname } )",
                       "Bild überlagern wie GMImage.Composite (Over) → PNG", 2, 5, mac_win, true, image_composite});
    register_function({"Image.Convert", "Image.Convert ( bild ; format { ; dateiname ; qualität } )",
                       "In PNG oder JPEG umwandeln", 2, 4, mac_win, true, image_convert});
    register_function({"Image.Save", "Image.Save ( bild ; pfad { ; format ; qualität } )",
                       "Bild als Datei schreiben (wie Container.Export, auf Wunsch umgewandelt)", 2, 4, mac_win, true, image_save});
    register_function({"OCR.Text", "OCR.Text ( bild { ; sprachen ; modus } )",
                       "Texterkennung (macOS: Vision, wie GetLiveText; Windows: Windows.Media.Ocr)", 1, 3, mac_win, true, ocr_text});
}

}  // namespace gfm
