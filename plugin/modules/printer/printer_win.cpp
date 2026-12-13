// gFM Core – Modul Drucker für Windows (Block 10c, Druckerverwaltung/winspool)
//
// Gleiche Aufrufe wie printer_mac.mm (Ersatz für MBS Printer.PrinterCount/PrinterName/SetDefaultPrinter).
// Unter Windows ist der Druckername zugleich die Kennung: lokale Drucker heißen wie in „Drucker & Scanner“,
// verbundene Netzwerkdrucker „\\Server\Freigabe“. Die Art "id" liefert deshalb denselben Namen; Printer.SetDefault
// nimmt außerdem den Freigabenamen an. Der Standarddrucker gilt für den angemeldeten Benutzer
// (SetDefaultPrinter); ist „Windows verwaltet Standarddrucker“ eingeschaltet, schaltet Windows das ab.
// Druckernamen vergleicht Windows ohne Rücksicht auf Groß-/Kleinschreibung; hier ebenso.
//
// Aufzählung mit PRINTER_INFO_4: liest nur die Registrierung und fragt keine Druckserver – ein nicht erreichbarer
// Server hält FileMaker so nicht auf. Freigabenamen (Stufe 2, nur lokale Drucker) erst, wenn Printer.SetDefault
// einen Namen nicht findet.
//
// Status: gebaut, nicht bestätigt – gilt erst nach dem Test auf Windows (docs/tests/plattformtest.md).
#include "util/win.h"

#include <winspool.h>

#include <vector>

#include "core/fmx.h"

namespace gfm {
namespace {

struct PrinterInfo {
    std::string name;  // Druckername (lokal oder \\Server\Freigabe)
    bool isDefault = false;
};

bool same_name(const std::string& a, const std::string& b) {
    const std::wstring wa = win::wide(a), wb = win::wide(b);
    return CompareStringOrdinal(wa.c_str(), -1, wb.c_str(), -1, TRUE) == CSTR_EQUAL;
}

// EnumPrinters mit Wiederholung, falls zwischen Größenabfrage und Abruf ein Drucker hinzukommt
std::vector<BYTE> enum_printers(DWORD flags, DWORD level, DWORD& count) {
    std::vector<BYTE> buf;
    DWORD need = 0;
    for (int attempt = 0; attempt < 5; ++attempt) {
        count = 0;
        if (EnumPrintersW(flags, nullptr, level, buf.empty() ? nullptr : buf.data(), static_cast<DWORD>(buf.size()), &need, &count))
            return buf;
        const DWORD e = GetLastError();
        if (e != ERROR_INSUFFICIENT_BUFFER || need == 0)
            throw Error(err::PrinterError, "Druckerliste nicht verfügbar",
                        json::object({{"system", json::quote(win::hresult_text(HRESULT_FROM_WIN32(e)))}}));
        buf.assign(need, 0);
    }
    throw Error(err::PrinterError, "Druckerliste nicht verfügbar (ändert sich laufend)");
}

std::string default_printer_name() {
    DWORD n = 0;
    GetDefaultPrinterW(nullptr, &n);
    if (n == 0) return {};
    std::vector<wchar_t> buf(n + 1);
    if (!GetDefaultPrinterW(buf.data(), &n)) return {};
    return win::narrow(buf.data());
}

std::vector<PrinterInfo> printers() {
    DWORD count = 0;
    const std::vector<BYTE> buf = enum_printers(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, 4, count);
    std::vector<PrinterInfo> out;
    const std::string def = default_printer_name();
    const auto* p = reinterpret_cast<const PRINTER_INFO_4W*>(buf.data());
    for (DWORD i = 0; i < count && !buf.empty(); ++i) {
        PrinterInfo info;
        info.name = win::narrow(p[i].pPrinterName);
        info.isDefault = !def.empty() && same_name(info.name, def);
        out.push_back(info);
    }
    return out;
}

// Druckername zu einem Freigabenamen dieses Rechners (Stufe 2, nur lokale Drucker)
std::string printer_for_share(const std::string& share) {
    DWORD count = 0;
    const std::vector<BYTE> buf = enum_printers(PRINTER_ENUM_LOCAL, 2, count);
    const auto* p = reinterpret_cast<const PRINTER_INFO_2W*>(buf.data());
    for (DWORD i = 0; i < count && !buf.empty(); ++i)
        if ((p[i].Attributes & PRINTER_ATTRIBUTE_SHARED) && p[i].pShareName && same_name(win::narrow(p[i].pShareName), share))
            return win::narrow(p[i].pPrinterName);
    return {};
}

// GFM ( "Printer.List" { ; art } )   art: name (Vorgabe) | id | json
void printer_list(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.text(0, "name"));
    const auto list = printers();
    if (kind == "json") {
        std::vector<std::string> items;
        for (const auto& p : list)
            items.push_back(json::object({{"name", json::quote(p.name)}, {"id", json::quote(p.name)},
                                          {"default", json::boolean(p.isDefault)}}));
        set_text(ctx.result, json::array(items));
        return;
    }
    if (!(kind.empty() || kind == "name" || kind == "id"))
        throw Error(err::InvalidParameter, "art muss name, id oder json sein");
    std::string out;
    for (const auto& p : list) out += (out.empty() ? "" : "\r") + p.name;
    set_text(ctx.result, out);
}

// GFM ( "Printer.Default" { ; art } )   art: name (Vorgabe) | id
void printer_default(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.text(0, "name"));
    if (!(kind.empty() || kind == "name" || kind == "id"))
        throw Error(err::InvalidParameter, "art muss name oder id sein");
    set_text(ctx.result, default_printer_name());
}

// GFM ( "Printer.SetDefault" ; drucker )   Name oder Freigabename → "" bei Erfolg
void printer_set_default(Context& ctx) {
    const std::string wanted = ctx.args.required(0, "drucker");
    const auto list = printers();
    const PrinterInfo* hit = nullptr;
    for (const auto& p : list)
        if (same_name(p.name, wanted)) hit = &p;
    if (!hit) {
        const std::string byShare = printer_for_share(wanted);
        for (const auto& p : list)
            if (!byShare.empty() && same_name(p.name, byShare)) hit = &p;
    }
    if (!hit) {
        std::vector<std::string> names;
        for (const auto& p : list) names.push_back(json::quote(p.name));
        throw Error(err::PrinterNotFound, "Drucker nicht gefunden: " + wanted,
                    json::object({{"printer", json::quote(wanted)}, {"available", json::array(names)}}));
    }
    if (!hit->isDefault && !SetDefaultPrinterW(win::wide(hit->name).c_str()))
        throw Error(err::PrinterError, "Standarddrucker konnte nicht gesetzt werden",
                    json::object({{"printer", json::quote(wanted)},
                                  {"system", json::quote(win::hresult_text(HRESULT_FROM_WIN32(GetLastError())))}}));
    set_text(ctx.result, "");
}

}  // namespace

void register_printer_module() {
    register_function({"Printer.List", "Printer.List ( { art } )", "Drucker (name | id | json)", 0, 1, "mac,win", false,
                       printer_list});
    register_function({"Printer.Default", "Printer.Default ( { art } )", "Standarddrucker (name | id)", 0, 1, "mac,win",
                       false, printer_default});
    register_function({"Printer.SetDefault", "Printer.SetDefault ( drucker )", "Standarddrucker setzen", 1, 1, "mac,win",
                       false, printer_set_default});
}

}  // namespace gfm
