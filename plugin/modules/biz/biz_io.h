// gFM Core – Ein- und Ausgabe der Komfortbefehle (Text, Container, Pfad, JSON, Datum, Zahl)
#pragma once

#include <initializer_list>
#include <string>

#include "biz/decimal.h"
#include "core/fmx.h"

namespace gfm::bizio {

struct Input {
    std::string bytes;
    std::string filename;  // aus dem Container bzw. dem Pfad; leer bei Text
    bool fromText = false;
    std::string nativePath;  // gesetzt, wenn aus einer Datei gelesen (für relative Verweise, z. B. XSD-Includes)
};

// Parameter als Inhalt: Container (erster passender Strom), Pfad (FileMaker- oder nativer Pfad zu einer vorhandenen
// Datei) oder der Text selbst. Wirft MISSING_PARAMETER bei leerem Wert.
Input load(Context& ctx, fmx::uint32 i, const char* name, std::initializer_list<const char*> streamTypes = {"FILE", "MAIN"});

// Liest eine Datei (höchstens 512 MB). Wirft FILE_NOT_FOUND, ACCESS_DENIED, IO_ERROR.
std::string read_file(const std::string& nativePath);
// Schreibt eine Datei (ersetzt sie). Wirft ACCESS_DENIED, IO_ERROR.
void write_file(const std::string& nativePath, const std::string& bytes);

// Ergebnis ausgeben: ziel leer → Text; ziel ist ein Pfad (enthält / oder \ oder ist ein FileMaker-Pfad) → Datei
// schreiben, Ergebnis ist der Pfad; sonst Dateiname → Container (Strom type, z. B. "FILE").
// textForFileMaker: Inhalt für die Textausgabe (z. B. ohne BOM, als UTF-8).
void output(Context& ctx, const std::string& bytes, const std::string& textForFileMaker, const std::string& target,
            const char* type = "FILE");

// JSON-Parameter (Text). Leer und optional → Null-Wert. Wirft INVALID_PARAMETER mit Position.
json::Value json_arg(Context& ctx, fmx::uint32 i, const char* name, bool required);

// Zahl eines Parameters (FileMaker-Zahl im Gebietsschema der Datei oder Text mit Punkt/Komma). false, wenn leer.
bool number_arg(Context& ctx, fmx::uint32 i, biz::Decimal& out);

// Datum eines Parameters (FileMaker-Datum/-Zeitstempel oder Text). Wirft INVALID_PARAMETER, wenn nicht lesbar.
datetime::Parts date_arg(Context& ctx, fmx::uint32 i, const char* name);

// Schweizer QR-Rechnung ausgeben (SwissQR.Bill, EInvoice.SwissQR; modules/biz/swissqr_module.cpp).
// pdfIndex: Parameter mit einer vorhandenen PDF (0 = keiner).
void swissqr_output(Context& ctx, const json::Value& bill, const json::Value* options, fmx::uint32 pdfIndex);

}  // namespace gfm::bizio
