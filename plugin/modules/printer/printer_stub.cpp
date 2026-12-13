// gFM Core – Modul Drucker für Linux: ohne Druckerverwaltung (FileMaker Server druckt nicht).
// Printer.* gibt es unter macOS (printer_mac.mm) und Windows (printer_win.cpp, Block 10c); hier meldet der
// Dispatcher NOT_SUPPORTED_ON_PLATFORM.
#include "core/fmx.h"

namespace gfm {
void register_printer_module() {}
}  // namespace gfm
