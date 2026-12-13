// gFM Core – Barcodes mit Zint (SDK-unabhängig, ohne FileMaker testbar)
//
// Ersetzt MBS Barcode.Generate/Barcode.SetOptions. MBS baut ebenfalls auf Zint auf; Parameter und
// Bedeutung folgen MBS (Typname oder Zint-Nummer, Breite, Höhe, Drehung, Skalierung, Transparenz,
// Klartext, Kodierung, Option 1–3 aus SetOptions).
#pragma once
#include <string>
#include <vector>

#include "image/image.h"

namespace gfm::barcode {

struct Options {
    std::string type;               // "QRCODE", "EAN13", "CODE128", … oder Zint-Nummer ("58")
    std::string text;               // UTF-8
    int width = 0, height = 0;      // wie MBS: Mindestbreite in Modulen / Balkenhöhe in X-Einheiten (0 = Zint)
    int rotation = 0;               // 0, 90, 180, 270
    double scale = 0;               // 0 = Zint-Vorgabe (1)
    int transparent = 0;            // 0 schwarz/weiß, 1 schwarz/transparent, 2 weiß/schwarz, 3 weiß/transparent
    int showText = -1;              // -1 = Zint-Vorgabe (Klartext an), 0 aus, 1 an
    std::string encoding = "UTF-8"; // UTF-8, ISO-8859-1/Latin1, Windows/ANSI (cp1252), Hex, Base64
    int option1 = 0, option2 = 0, option3 = 0;  // wie MBS Barcode.SetOptions (z. B. QR: Fehlerkorrektur 1–4)
};

// Zint-Nummer zu einem Namen (ohne "BARCODE_", Unterstriche und Groß-/Kleinschreibung egal) oder
// einer Zahl. Wirft BARCODE_UNKNOWN_TYPE.
int symbology_id(const std::string& name);
// Alle Namen (aktuelle zuerst, Altnamen mit Markierung "(alt)").
std::vector<std::string> type_names(bool includeLegacy);
std::string zint_version();

// Text in die Bytes der gewünschten Kodierung (wie MBS-Parameter Encoding).
std::string encode_text(const std::string& utf8, const std::string& encoding);

image::Bitmap generate(const Options& o);

// Module eines 2D-Codes ohne Ruhezone (Zeile für Zeile, 1 = dunkel), z. B. für Vektorausgabe in PDF/SVG
struct Modules {
    int width = 0, height = 0;
    std::vector<unsigned char> dark;
};
Modules modules(Options o);

}  // namespace gfm::barcode
