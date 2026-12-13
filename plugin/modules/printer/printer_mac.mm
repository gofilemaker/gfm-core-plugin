// gFM Core – Modul Drucker (macOS, PrintCore)
//
// Ersetzt MBS Printer.PrinterCount / Printer.PrinterName / Printer.SetDefaultPrinter. Die Namen
// sind die in macOS angezeigten Druckernamen (wie im Druckdialog); die CUPS-Warteschlange ist
// zusätzlich über die Art "id" oder "json" abrufbar und wird von Printer.SetDefault ebenfalls
// angenommen.
#import <ApplicationServices/ApplicationServices.h>
#import <Foundation/Foundation.h>

#include "core/fmx.h"

namespace gfm {
namespace {

struct PrinterInfo {
    std::string name;  // Anzeigename
    std::string id;    // CUPS-Warteschlange
    bool isDefault = false;
};

std::string cf_utf8(CFStringRef s) {
    if (!s) return {};
    const char* u = [(__bridge NSString*)s UTF8String];
    return u ? std::string(u) : std::string();
}

// Ruft fn für jeden lokal bekannten Drucker auf; liefert false, wenn fn abbricht.
template <typename Fn>
void each_printer(Fn&& fn) {
    CFArrayRef list = nullptr;
    const OSStatus st = PMServerCreatePrinterList(kPMServerLocal, &list);
    if (st != noErr) throw Error(err::PrinterError, "Druckerliste nicht verfügbar", json::object({{"status", json::number(st)}}));
    if (!list) return;
    const CFIndex n = CFArrayGetCount(list);
    for (CFIndex i = 0; i < n; ++i) {
        PMPrinter p = (PMPrinter)CFArrayGetValueAtIndex(list, i);
        if (!p) continue;
        if (!fn(p)) break;
    }
    CFRelease(list);
}

std::vector<PrinterInfo> printers() {
    std::vector<PrinterInfo> out;
    each_printer([&](PMPrinter p) {
        out.push_back({cf_utf8(PMPrinterGetName(p)), cf_utf8(PMPrinterGetID(p)), PMPrinterIsDefault(p) != 0});
        return true;
    });
    return out;
}

// GFM ( "Printer.List" { ; art } )   art: name (Vorgabe) | id | json
void printer_list(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.text(0, "name"));
    const auto list = printers();
    if (kind == "json") {
        std::vector<std::string> items;
        for (const auto& p : list)
            items.push_back(json::object({{"name", json::quote(p.name)}, {"id", json::quote(p.id)},
                                          {"default", json::boolean(p.isDefault)}}));
        set_text(ctx.result, json::array(items));
        return;
    }
    if (!(kind.empty() || kind == "name" || kind == "id"))
        throw Error(err::InvalidParameter, "art muss name, id oder json sein");
    std::string out;
    for (const auto& p : list) out += (out.empty() ? "" : "\r") + (kind == "id" ? p.id : p.name);
    set_text(ctx.result, out);
}

// GFM ( "Printer.Default" { ; art } )   art: name (Vorgabe) | id
void printer_default(Context& ctx) {
    const std::string kind = utf::to_lower_ascii(ctx.args.text(0, "name"));
    if (!(kind.empty() || kind == "name" || kind == "id"))
        throw Error(err::InvalidParameter, "art muss name oder id sein");
    for (const auto& p : printers())
        if (p.isDefault) {
            set_text(ctx.result, kind == "id" ? p.id : p.name);
            return;
        }
    set_text(ctx.result, "");
}

// GFM ( "Printer.SetDefault" ; drucker )   Anzeigename oder Warteschlange → "" bei Erfolg
// Ändert den Standarddrucker des angemeldeten Benutzers (wie Systemeinstellungen > Drucker).
void printer_set_default(Context& ctx) {
    const std::string wanted = ctx.args.required(0, "drucker");
    bool found = false;
    OSStatus st = noErr;
    each_printer([&](PMPrinter p) {
        if (cf_utf8(PMPrinterGetName(p)) == wanted || cf_utf8(PMPrinterGetID(p)) == wanted) {
            found = true;
            if (!PMPrinterIsDefault(p)) st = PMPrinterSetDefault(p);
            return false;
        }
        return true;
    });
    if (!found) {
        std::vector<std::string> names;
        for (const auto& p : printers()) names.push_back(json::quote(p.name));
        throw Error(err::PrinterNotFound, "Drucker nicht gefunden: " + wanted,
                    json::object({{"printer", json::quote(wanted)}, {"available", json::array(names)}}));
    }
    if (st != noErr)
        throw Error(err::PrinterError, "Standarddrucker konnte nicht gesetzt werden",
                    json::object({{"printer", json::quote(wanted)}, {"status", json::number(st)}}));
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
