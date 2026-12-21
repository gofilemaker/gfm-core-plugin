// gFM Core – Modul Scanner (macOS: ImageCaptureCore, ImageKit), Block 9
//
// Ersetzt in gFM-Business MBS ImageCapture.*, IKDeviceBrowserPanel.* (Scannerauswahl) und
// IKScannerDevicePanel.* (Scanfenster mit Auslöser-Script). Statt eines nicht modalen Fensters mit
// Trigger arbeitet gFM Core modal: die Funktion kehrt mit der Liste der gescannten Dateien zurück,
// das aufrufende Script läuft danach einfach weiter.
//
//   Scan.Devices       Scanner (USB, Netzwerk/Bonjour, freigegeben) als JSON
//   Scan.SelectDevice  Auswahlfenster (IKDeviceBrowserView), merkt sich die Wahl für die Sitzung
//   Scan.Panel         Apple-Scanfenster (IKScannerDeviceView) mit Vorschau und Einstellungen
//   Scan.Acquire       Scan ohne Fenster mit Optionen (Quelle, Auflösung, Farbe, Format, Duplex)
// Scan.ImportFolder (Scan-Ordner) liegt plattformneutral im Modul File.
//
// Ereignisse von ImageCaptureCore kommen auf dem Hauptthread; während eines Scans dreht die Funktion
// die Ereignisschleife im Modus NSModalPanelRunLoopMode (wie ein modaler Dialog), damit FileMaker-
// eigene Zeitgeber nicht dazwischenlaufen.
//
// Fenster, Geräte und ihre Einstellungen können das Entladen des Plugins überleben (modules/ui/mac_lifetime.h): Titel,
// keyEquivalent und UTIs entstehen darum zur Laufzeit, und nach dem modalen Lauf baut retire_window() das Fenster ab.
#import <AppKit/AppKit.h>
#import <ImageCaptureCore/ImageCaptureCore.h>
#import <Quartz/Quartz.h>

#include "core/fmx.h"
#include "core/settings.h"
#include "../ui/mac_lifetime.h"

#include <algorithm>
#include <cstdlib>
#include <functional>

// ================================================================== Objective-C-Teil
@interface GFMScanHub : NSObject <ICDeviceBrowserDelegate, ICScannerDeviceDelegate>
@property(nonatomic, strong) ICDeviceBrowser* browser;
@property(nonatomic, strong) NSMutableArray<ICScannerDevice*>* scanners;
@property(nonatomic) BOOL localEnumerated;
@property(nonatomic, strong) ICScannerDevice* active;  // Gerät des laufenden Auftrags
@property(nonatomic) BOOL sessionOpened, sessionClosed, unitSelected, scanCompleted, removed;
@property(nonatomic, strong) NSError* sessionError;
@property(nonatomic, strong) NSError* unitError;
@property(nonatomic, strong) NSError* scanError;
@property(nonatomic, strong) NSError* deviceError;
@property(nonatomic, strong) NSMutableArray<NSURL*>* scanned;
- (void)resetJob:(ICScannerDevice*)device;
@end

@implementation GFMScanHub
- (instancetype)init {
    if ((self = [super init])) {
        _scanners = [NSMutableArray array];
        _scanned = [NSMutableArray array];
    }
    return self;
}
- (void)resetJob:(ICScannerDevice*)device {
    self.active = device;
    self.sessionOpened = self.sessionClosed = self.unitSelected = self.scanCompleted = self.removed = NO;
    self.sessionError = self.unitError = self.scanError = self.deviceError = nil;
    [self.scanned removeAllObjects];
}
- (void)deviceBrowser:(ICDeviceBrowser*)browser didAddDevice:(ICDevice*)device moreComing:(BOOL)moreComing {
    (void)browser, (void)moreComing;
    if ([device isKindOfClass:[ICScannerDevice class]] && ![self.scanners containsObject:(ICScannerDevice*)device])
        [self.scanners addObject:(ICScannerDevice*)device];
}
- (void)deviceBrowser:(ICDeviceBrowser*)browser didRemoveDevice:(ICDevice*)device moreGoing:(BOOL)moreGoing {
    (void)browser, (void)moreGoing;
    if (device == self.active) self.removed = YES;
    if ([device isKindOfClass:[ICScannerDevice class]]) [self.scanners removeObject:(ICScannerDevice*)device];
}
- (void)deviceBrowserDidEnumerateLocalDevices:(ICDeviceBrowser*)browser {
    (void)browser;
    self.localEnumerated = YES;
}
- (void)didRemoveDevice:(ICDevice*)device {
    if (device == self.active) self.removed = YES;
}
- (void)device:(ICDevice*)device didOpenSessionWithError:(NSError*)error {
    (void)device;
    self.sessionOpened = YES;
    self.sessionError = error;
}
- (void)device:(ICDevice*)device didCloseSessionWithError:(NSError*)error {
    (void)device, (void)error;
    self.sessionClosed = YES;
}
- (void)device:(ICDevice*)device didEncounterError:(NSError*)error {
    (void)device;
    self.deviceError = error;
}
- (void)scannerDevice:(ICScannerDevice*)scanner didSelectFunctionalUnit:(ICScannerFunctionalUnit*)unit error:(NSError*)error {
    (void)scanner, (void)unit;
    self.unitSelected = YES;
    self.unitError = error;
}
- (void)scannerDevice:(ICScannerDevice*)scanner didScanToURL:(NSURL*)url {
    (void)scanner;
    if (url) [self.scanned addObject:url];
}
- (void)scannerDevice:(ICScannerDevice*)scanner didCompleteScanWithError:(NSError*)error {
    (void)scanner;
    self.scanCompleted = YES;
    self.scanError = error;
}
@end

// Fenster: Scannerauswahl
@interface GFMDevicePicker : NSObject <IKDeviceBrowserViewDelegate, NSWindowDelegate>
@property(nonatomic, strong) ICDevice* selected;
@property(nonatomic, strong) NSButton* okButton;
@property(nonatomic) BOOL accepted;
- (void)choose:(id)sender;
- (void)cancel:(id)sender;
@end

@implementation GFMDevicePicker
- (void)deviceBrowserView:(IKDeviceBrowserView*)view selectionDidChange:(ICDevice*)device {
    (void)view;
    self.selected = [device isKindOfClass:[ICScannerDevice class]] ? device : nil;
    self.okButton.enabled = self.selected != nil;
}
- (void)deviceBrowserView:(IKDeviceBrowserView*)view didEncounterError:(NSError*)error {
    (void)view, (void)error;
}
- (void)choose:(id)sender {
    (void)sender;
    if (!self.selected) return;
    self.accepted = YES;
    [NSApp stopModal];
}
- (void)cancel:(id)sender {
    (void)sender;
    [NSApp stopModal];
}
- (BOOL)windowShouldClose:(NSWindow*)window {
    (void)window;
    [NSApp stopModal];
    return YES;
}
@end

// Fenster: Apple-Scanansicht
@interface GFMScanPanelController : NSObject <IKScannerDeviceViewDelegate, NSWindowDelegate>
@property(nonatomic, strong) NSMutableArray<NSURL*>* scanned;
@property(nonatomic, strong) NSError* lastError;
- (void)done:(id)sender;
@end

@implementation GFMScanPanelController
- (instancetype)init {
    if ((self = [super init])) _scanned = [NSMutableArray array];
    return self;
}
- (void)scannerDeviceView:(IKScannerDeviceView*)view didScanToURL:(NSURL*)url error:(NSError*)error {
    (void)view;
    if (url) [self.scanned addObject:url];
    if (error) self.lastError = error;
}
- (void)scannerDeviceView:(IKScannerDeviceView*)view didEncounterError:(NSError*)error {
    (void)view;
    self.lastError = error;
}
- (void)done:(id)sender {
    (void)sender;
    [NSApp stopModal];
}
- (BOOL)windowShouldClose:(NSWindow*)window {
    (void)window;
    [NSApp stopModal];
    return YES;
}
@end

// ================================================================== C++-Teil
namespace gfm {
namespace {

using json::Value;

using mac::heap_string;

NSString* ns(const std::string& utf8) {
    NSString* s = [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
    return s ? s : [NSString string];
}

std::string utf8(NSString* s) {
    const char* c = s.UTF8String;
    return c ? std::string(c) : std::string();
}

void require_main_thread(const Context& ctx) {
    if (![NSThread isMainThread])
        throw Error(err::NotSupportedOnPlatform, ctx.function + " geht nur auf dem Hauptthread von FileMaker Pro");
}

const Value* member(const Value& v, const char* key) {
    const Value* x = v.get(key);
    return x && !x->is(Value::Type::Null) ? x : nullptr;
}

std::string opt_text(const Value& o, const char* key, const std::string& fallback = {}) {
    const Value* x = member(o, key);
    return x ? x->text(fallback) : fallback;
}

long long opt_int(const Value& o, const char* key, long long fallback) {
    const Value* x = member(o, key);
    return x ? x->integer(fallback) : fallback;
}

bool opt_flag(const Value& o, const char* key, bool fallback) {
    const Value* x = member(o, key);
    if (!x) return fallback;
    if (x->is(Value::Type::Bool)) return x->b;
    if (x->is(Value::Type::Number)) return x->n != 0;
    const std::string t = utf::to_lower_ascii(x->text());
    return t == "1" || t == "true" || t == "ja" || t == "yes" || t == "wahr";
}

Value options_arg(const Context& ctx, fmx::uint32 i) {
    const std::string text = ctx.args.text(i);
    if (text.empty()) {
        Value v;
        v.type = Value::Type::Object;
        return v;
    }
    Value v = json::parse(text);
    if (!v.is(Value::Type::Object)) throw Error(err::InvalidParameter, "optionen muss ein JSON-Objekt sein");
    return v;
}

std::string error_detail(NSError* e) {
    if (!e) return {};
    return json::object({{"domain", json::quote(utf8(e.domain))},
                         {"code", json::number(static_cast<long long>(e.code))},
                         {"system", json::quote(utf8(e.localizedDescription))}});
}

// Dreht die Ereignisschleife, bis done() zutrifft oder die Zeit abläuft.
bool spin_until(const std::function<bool()>& done, double seconds) {
    NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while (!done()) {
        if (deadline.timeIntervalSinceNow <= 0) return false;
        @autoreleasepool {
            [[NSRunLoop currentRunLoop] runMode:NSModalPanelRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
    }
    return true;
}

GFMScanHub* g_hub = nil;
bool g_busy = false;

std::string& remembered_device() {
    static std::string s;
    return s;
}

GFMScanHub* hub() {
    if (g_hub) return g_hub;
    g_hub = [[GFMScanHub alloc] init];
    ICDeviceBrowser* b = [[ICDeviceBrowser alloc] init];
    b.delegate = g_hub;
    b.browsedDeviceTypeMask = static_cast<ICDeviceTypeMask>(ICDeviceTypeMaskScanner | ICDeviceLocationTypeMaskLocal |
                                                            ICDeviceLocationTypeMaskShared | ICDeviceLocationTypeMaskBonjour);
    g_hub.browser = b;
    [b start];
    return g_hub;
}

struct BusyGuard {
    BusyGuard() {
        if (g_busy) throw Error(err::ScanBusy, "Es läuft bereits ein Scan oder ein Scannerfenster");
        g_busy = true;
    }
    ~BusyGuard() { g_busy = false; }
};

std::string transport_name(NSString* t) {
    if ([t isEqualToString:ICTransportTypeUSB]) return "usb";
    if ([t isEqualToString:ICTransportTypeTCPIP]) return "network";
    if ([t isEqualToString:ICTransportTypeBluetooth]) return "bluetooth";
    return utf8(t);
}

std::string device_names(GFMScanHub* h) {
    std::vector<std::string> names;
    for (ICScannerDevice* d in h.scanners) names.push_back(json::quote(utf8(d.name)));
    return json::array(names);
}

// Gerät nach Name oder UUID; ohne Angabe die gemerkte Auswahl, sonst den einzigen Scanner.
ICScannerDevice* find_scanner(const std::string& requested, double waitSeconds) {
    GFMScanHub* h = hub();
    const std::string want = requested.empty() ? remembered_device() : requested;
    if (!want.empty()) {
        NSString* w = ns(want);
        ICScannerDevice* found = nil;
        spin_until(
            [&] {
                for (ICScannerDevice* d in h.scanners)
                    if ([d.name isEqualToString:w] || [d.UUIDString isEqualToString:w]) found = d;
                return found != nil;
            },
            waitSeconds);
        if (!found)
            throw Error(err::ScanNoDevice, "Scanner nicht gefunden: " + want,
                        json::object({{"device", json::quote(want)}, {"devices", device_names(h)}}));
        return found;
    }
    spin_until([&] { return h.localEnumerated && h.scanners.count > 0; }, waitSeconds);
    if (h.scanners.count == 1) return h.scanners.firstObject;
    if (h.scanners.count == 0) throw Error(err::ScanNoDevice, "Kein Scanner gefunden", json::object({{"devices", "[]"}}));
    throw Error(err::ScanNoDevice, "Mehrere Scanner gefunden – optionen.device angeben oder Scan.SelectDevice aufrufen",
                json::object({{"devices", device_names(h)}}));
}

const char* unit_name(ICScannerFunctionalUnitType t) {
    switch (t) {
        case ICScannerFunctionalUnitTypeFlatbed: return "flatbed";
        case ICScannerFunctionalUnitTypeDocumentFeeder: return "feeder";
        case ICScannerFunctionalUnitTypePositiveTransparency: return "positive";
        case ICScannerFunctionalUnitTypeNegativeTransparency: return "negative";
    }
    return "unknown";
}

std::string units_json(ICScannerDevice* d) {
    std::vector<std::string> u;
    for (NSNumber* n in d.availableFunctionalUnitTypes)
        u.push_back(json::quote(unit_name(static_cast<ICScannerFunctionalUnitType>(n.unsignedIntegerValue))));
    return json::array(u);
}

// ---- Dateien ----
NSURL* unique_url(NSURL* folder, NSString* base, NSString* ext) {
    NSFileManager* fm = [NSFileManager defaultManager];
    NSURL* u = [folder URLByAppendingPathComponent:[base stringByAppendingPathExtension:ext]];
    for (int i = 2; [fm fileExistsAtPath:u.path] && i < 10000; ++i)
        u = [folder URLByAppendingPathComponent:[[NSString stringWithFormat:@"%@ (%d)", base, i] stringByAppendingPathExtension:ext]];
    return u;
}

NSURL* scan_folder(Context& ctx, const Value& o) {
    NSFileManager* fm = [NSFileManager defaultManager];
    NSURL* folder = nil;
    const std::string given = opt_text(o, "folder");
    if (!given.empty()) {
        folder = [NSURL fileURLWithPath:ns(native_path(ctx, given)) isDirectory:YES];
    } else {
        NSString* stamp = [[NSUUID UUID].UUIDString substringToIndex:8];
        folder = [[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES]
            URLByAppendingPathComponent:[NSString stringWithFormat:@"gFM Core/Scan/%@", stamp]
                            isDirectory:YES];
    }
    NSError* e = nil;
    if (![fm createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:&e])
        throw Error(err::IoError, "Scan-Ordner nicht anlegbar: " + utf8(e.localizedDescription),
                    json::object({{"path", json::quote(utf8(folder.path))}}));
    return folder;
}

// Wandelt Seiten in PDF und fügt sie auf Wunsch zu einer Datei zusammen; liefert die Ergebnisdateien.
NSArray<NSURL*>* to_pdf(NSArray<NSURL*>* pages, NSURL* folder, NSString* name, bool combine) {
    if (pages.count == 0) return pages;
    NSFileManager* fm = [NSFileManager defaultManager];
    NSMutableArray<NSURL*>* out = [NSMutableArray array];
    PDFDocument* all = combine ? [[PDFDocument alloc] init] : nil;
    NSMutableArray<NSURL*>* consumed = [NSMutableArray array];
    for (NSURL* u in pages) {
        PDFDocument* doc = nil;
        if ([u.pathExtension.lowercaseString isEqualToString:@"pdf"]) {
            doc = [[PDFDocument alloc] initWithURL:u];
        } else {
            NSImage* img = [[NSImage alloc] initWithContentsOfURL:u];
            PDFPage* p = img ? [[PDFPage alloc] initWithImage:img] : nil;
            if (p) {
                doc = [[PDFDocument alloc] init];
                [doc insertPage:p atIndex:0];
            }
        }
        if (!doc) throw Error(err::ScanFailed, "Gescannte Seite nicht lesbar", json::object({{"path", json::quote(utf8(u.path))}}));
        if (combine) {
            for (NSUInteger i = 0; i < doc.pageCount; ++i) [all insertPage:[[doc pageAtIndex:i] copy] atIndex:all.pageCount];
            [consumed addObject:u];
        } else if ([u.pathExtension.lowercaseString isEqualToString:@"pdf"]) {
            [out addObject:u];
        } else {
            NSURL* target = unique_url(folder, u.URLByDeletingPathExtension.lastPathComponent, @"pdf");
            if (![doc writeToURL:target]) throw Error(err::ScanFailed, "PDF nicht schreibbar", json::object({{"path", json::quote(utf8(target.path))}}));
            [fm removeItemAtURL:u error:nil];
            [out addObject:target];
        }
    }
    if (combine) {
        NSURL* target = unique_url(folder, name, @"pdf");
        if (![all writeToURL:target]) throw Error(err::ScanFailed, "PDF nicht schreibbar", json::object({{"path", json::quote(utf8(target.path))}}));
        for (NSURL* u in consumed)
            if (![u isEqual:target]) [fm removeItemAtURL:u error:nil];
        [out addObject:target];
    }
    return out;
}

std::string files_json(Context& ctx, NSArray<NSURL*>* files) {
    std::vector<std::string> items;
    for (NSURL* u in files) {
        NSDictionary* a = [[NSFileManager defaultManager] attributesOfItemAtPath:u.path error:nil];
        const std::string path = utf8(u.path);
        items.push_back(json::object({{"name", json::quote(utf8(u.lastPathComponent))},
                                      {"path", json::quote(path)},
                                      {"fileMakerPath", json::quote(filemaker_path(ctx, path))},
                                      {"size", json::number(static_cast<long long>([a fileSize]))}}));
    }
    return json::array(items);
}

// UTI des Zielformats; das Gerät behält es (documentUTI), darum zur Laufzeit erzeugt.
NSString* uti_for(const std::string& format) {
    if (format == "pdf") return heap_string("com.adobe.pdf");
    if (format == "jpg" || format == "jpeg") return heap_string("public.jpeg");
    if (format == "png") return heap_string("public.png");
    if (format == "tif" || format == "tiff") return heap_string("public.tiff");
    throw Error(err::InvalidParameter, "format: pdf, jpg, png oder tiff", json::object({{"format", json::quote(format)}}));
}

// ================================================================== Funktionen
// GFM ( "Scan.Devices" { ; wartezeit } ) – wartezeit in ms (Vorgabe: 2000 beim ersten Aufruf, sonst 0)
void scan_devices(Context& ctx) {
    require_main_thread(ctx);
    const bool first = g_hub == nil;
    GFMScanHub* h = hub();
    const long long waitMs = ctx.args.integer(0, first ? 2000 : 0);
    // Lokale Geräte meldet ImageCaptureCore sofort, Netzwerkscanner (Bonjour) erst nach und nach.
    if (waitMs > 0) spin_until([] { return false; }, static_cast<double>(std::min<long long>(waitMs, 60000)) / 1000.0);
    std::vector<std::string> items;
    for (ICScannerDevice* d in h.scanners)
        items.push_back(json::object({{"name", json::quote(utf8(d.name))},
                                      {"id", json::quote(utf8(d.UUIDString))},
                                      {"transport", json::quote(transport_name(d.transportType))},
                                      {"selected", json::boolean(utf8(d.name) == remembered_device())}}));
    set_text(ctx.result, json::array(items));
}

// GFM ( "Scan.SelectDevice" { ; titel } ) → Name des gewählten Scanners, leer bei Abbruch
void scan_select_device(Context& ctx) {
    require_main_thread(ctx);
    BusyGuard busy;
    hub();
    const std::string title = ctx.args.text(0, i18n::text("scan.pick.title"));  // Vorgabe in der Sprache der Plugin-Fenster
    const CGFloat w = 460, h = 380;
    NSPanel* panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    panel.title = ns(title);
    panel.releasedWhenClosed = NO;
    mac::track_window(panel);
    GFMDevicePicker* picker = [[GFMDevicePicker alloc] init];
    panel.delegate = picker;

    IKDeviceBrowserView* view = [[IKDeviceBrowserView alloc] initWithFrame:NSMakeRect(0, 52, w, h - 52)];
    view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    view.displaysLocalCameras = NO;
    view.displaysNetworkCameras = NO;
    view.displaysLocalScanners = YES;
    view.displaysNetworkScanners = YES;
    view.mode = IKDeviceBrowserViewDisplayModeTable;
    view.delegate = picker;

    NSButton* ok = [NSButton buttonWithTitle:ns(i18n::text("scan.choose")) target:picker action:@selector(choose:)];
    ok.frame = NSMakeRect(w - 130, 12, 110, 30);
    ok.autoresizingMask = NSViewMinXMargin | NSViewMaxYMargin;
    ok.keyEquivalent = heap_string("\r");
    ok.enabled = NO;
    picker.okButton = ok;
    NSButton* cancel = [NSButton buttonWithTitle:ns(i18n::text("cancel")) target:picker action:@selector(cancel:)];
    cancel.frame = NSMakeRect(w - 250, 12, 110, 30);
    cancel.autoresizingMask = NSViewMinXMargin | NSViewMaxYMargin;
    cancel.keyEquivalent = heap_string("\033");

    [panel.contentView addSubview:view];
    [panel.contentView addSubview:ok];
    [panel.contentView addSubview:cancel];
    [panel center];
    [NSApp runModalForWindow:panel];
    view.delegate = nil;
    mac::retire_window(panel);
    picker.okButton = nil;
    if (!picker.accepted || !picker.selected) {
        set_text(ctx.result, "");
        return;
    }
    remembered_device() = utf8(picker.selected.name);
    set_text(ctx.result, remembered_device());
}

// Schließt die Sitzung des Auftrags in jedem Fall.
struct SessionCloser {
    GFMScanHub* h;
    ICScannerDevice* d;
    ~SessionCloser() {
        if (d.hasOpenSession) {
            h.sessionClosed = NO;
            [d requestCloseSession];
            spin_until([this] { return h.sessionClosed || h.removed; }, 5);
        }
        d.delegate = nil;
        h.active = nil;
    }
};

// GFM ( "Scan.Acquire" { ; optionen } )
//   optionen: device, source (auto|flatbed|feeder), duplex, resolution (dpi), colorMode (color|gray|bw),
//             paper (max|a4|a5|letter|legal), format (pdf|jpg|png|tiff), combine (PDF zusammenfügen),
//             folder, name, timeoutSeconds
//   → {"files":[{name,path,fileMakerPath,size}],"pages","device","source","resolution","format","ms"}
void scan_acquire(Context& ctx) {
    require_main_thread(ctx);
    const Value o = options_arg(ctx, 0);
    const std::string source = utf::to_lower_ascii(opt_text(o, "source", "auto"));
    const std::string color = utf::to_lower_ascii(opt_text(o, "colorMode", "color"));
    const std::string paper = utf::to_lower_ascii(opt_text(o, "paper", "max"));
    std::string format = utf::to_lower_ascii(opt_text(o, "format", "pdf"));
    NSString* uti = uti_for(format);
    const long long dpi = opt_int(o, "resolution", 300);
    const bool duplex = opt_flag(o, "duplex", false);
    const bool combine = opt_flag(o, "combine", true);
    const double timeout = static_cast<double>(std::max(10LL, std::min(3600LL, opt_int(o, "timeoutSeconds", 300))));
    NSString* name = ns(opt_text(o, "name", "Scan"));
    if (source != "auto" && source != "flatbed" && source != "feeder")
        throw Error(err::InvalidParameter, "source: auto, flatbed oder feeder");
    if (color != "color" && color != "gray" && color != "bw") throw Error(err::InvalidParameter, "colorMode: color, gray oder bw");
    if (dpi < 50 || dpi > 2400) throw Error(err::InvalidParameter, "resolution: 50 bis 2400 dpi");

    BusyGuard busy;
    const auto t0 = [NSDate date];
    GFMScanHub* h = hub();
    ICScannerDevice* d = find_scanner(opt_text(o, "device"), 5);
    NSURL* folder = scan_folder(ctx, o);
    [h resetJob:d];
    d.delegate = h;
    SessionCloser closer{h, d};

    [d requestOpenSession];
    if (!spin_until([&] { return h.sessionOpened || h.removed; }, 30))
        throw Error(err::ScanFailed, "Scanner antwortet nicht (Sitzung)", json::object({{"device", json::quote(utf8(d.name))}}));
    if (h.sessionError || !d.hasOpenSession)
        throw Error(err::ScanBusy, "Scanner nicht verfügbar (von einem anderen Programm belegt?)", error_detail(h.sessionError));
    spin_until([&] { return h.unitSelected || d.selectedFunctionalUnit != nil; }, 10);

    // Vorlage wählen
    NSArray<NSNumber*>* avail = d.availableFunctionalUnitTypes;
    auto has = [&](ICScannerFunctionalUnitType t) {
        for (NSNumber* n in avail)
            if (n.unsignedIntegerValue == static_cast<NSUInteger>(t)) return true;
        return false;
    };
    ICScannerFunctionalUnitType want = d.selectedFunctionalUnit ? d.selectedFunctionalUnit.type : ICScannerFunctionalUnitTypeFlatbed;
    if (source == "flatbed") want = ICScannerFunctionalUnitTypeFlatbed;
    if (source == "feeder") want = ICScannerFunctionalUnitTypeDocumentFeeder;
    if (source == "auto" && !d.selectedFunctionalUnit && avail.count) want = static_cast<ICScannerFunctionalUnitType>(avail.firstObject.unsignedIntegerValue);
    if (!has(want))
        throw Error(err::InvalidParameter, std::string("Der Scanner hat keine Vorlage ") + unit_name(want),
                    json::object({{"units", units_json(d)}}));
    if (!d.selectedFunctionalUnit || d.selectedFunctionalUnit.type != want) {
        h.unitSelected = NO;
        h.unitError = nil;
        [d requestSelectFunctionalUnit:want];
        if (!spin_until([&] { return h.unitSelected || h.removed; }, 15) || h.unitError)
            throw Error(err::ScanFailed, std::string("Vorlage nicht wählbar: ") + unit_name(want), error_detail(h.unitError));
    }
    ICScannerFunctionalUnit* u = d.selectedFunctionalUnit;
    if (!u) throw Error(err::ScanFailed, "Scanner meldet keine Vorlage");

    // Einstellungen
    if (u.supportedResolutions.count) {
        __block NSUInteger best = u.resolution;
        __block long long bestDiff = -1;
        [u.supportedResolutions enumerateIndexesUsingBlock:^(NSUInteger r, BOOL*) {
          const long long diff = std::llabs(static_cast<long long>(r) - dpi);
          if (bestDiff < 0 || diff < bestDiff) bestDiff = diff, best = r;
        }];
        u.resolution = best;
    }
    if (color == "bw") {
        u.pixelDataType = ICScannerPixelDataTypeBW;
        u.bitDepth = ICScannerBitDepth1Bit;
    } else {
        u.pixelDataType = color == "gray" ? ICScannerPixelDataTypeGray : ICScannerPixelDataTypeRGB;
        u.bitDepth = ICScannerBitDepth8Bits;
    }
    struct Paper {
        const char* name;
        double wIn, hIn;
        ICScannerDocumentType type;
    };
    static const Paper papers[] = {{"a4", 8.268, 11.693, ICScannerDocumentTypeA4},
                                   {"a5", 5.827, 8.268, ICScannerDocumentTypeA5},
                                   {"letter", 8.5, 11.0, ICScannerDocumentTypeUSLetter},
                                   {"legal", 8.5, 14.0, ICScannerDocumentTypeUSLegal}};
    const Paper* pp = nullptr;
    for (const Paper& p : papers)
        if (paper == p.name) pp = &p;
    if (!pp && paper != "max" && !paper.empty()) throw Error(err::InvalidParameter, "paper: max, a4, a5, letter oder legal");
    if (u.type == ICScannerFunctionalUnitTypeDocumentFeeder) {
        ICScannerFunctionalUnitDocumentFeeder* f = (ICScannerFunctionalUnitDocumentFeeder*)u;
        if (pp && [f.supportedDocumentTypes containsIndex:pp->type]) f.documentType = pp->type;
        if (duplex && !f.supportsDuplexScanning) throw Error(err::InvalidParameter, "Der Einzug scannt nicht beidseitig");
        if (f.supportsDuplexScanning) f.duplexScanningEnabled = duplex;
    } else {
        if (duplex) throw Error(err::InvalidParameter, "duplex geht nur mit dem Einzug (source = feeder)");
        u.measurementUnit = ICScannerMeasurementUnitInches;
        const NSSize size = u.physicalSize;
        const double sw = pp ? std::min<double>(size.width, pp->wIn) : size.width;
        const double sh = pp ? std::min<double>(size.height, pp->hIn) : size.height;
        if (sw > 0 && sh > 0) u.scanArea = NSMakeRect(0, 0, sw, sh);
    }
    d.transferMode = ICScannerTransferModeFileBased;
    d.downloadsDirectory = folder;
    d.documentName = name;
    d.documentUTI = uti;

    // Scannen
    [h.scanned removeAllObjects];
    h.scanCompleted = NO;
    h.scanError = nil;
    [d requestScan];
    if (!spin_until([&] { return h.scanCompleted || h.removed; }, timeout)) {
        [d cancelScan];
        spin_until([&] { return h.scanCompleted || h.removed; }, 10);
        throw Error(err::ScanFailed, "Zeitüberschreitung beim Scannen", json::object({{"timeoutSeconds", json::number(static_cast<long long>(timeout))}}));
    }
    if (h.removed) throw Error(err::ScanFailed, "Scanner wurde getrennt");
    if (h.scanError) throw Error(err::ScanFailed, "Scan fehlgeschlagen: " + utf8(h.scanError.localizedDescription), error_detail(h.scanError));
    NSArray<NSURL*>* pages = [h.scanned copy];
    if (pages.count == 0) throw Error(err::ScanFailed, "Der Scanner hat keine Seite geliefert (Einzug leer?)");
    NSArray<NSURL*>* files = format == "pdf" ? to_pdf(pages, folder, name, combine) : pages;
    const long long ms = static_cast<long long>(-t0.timeIntervalSinceNow * 1000);
    set_text(ctx.result, json::object({{"files", files_json(ctx, files)},
                                       {"pages", json::number(static_cast<long long>(pages.count))},
                                       {"device", json::quote(utf8(d.name))},
                                       {"source", json::quote(unit_name(u.type))},
                                       {"resolution", json::number(static_cast<long long>(u.resolution))},
                                       {"format", json::quote(format)},
                                       {"folder", json::quote(utf8(folder.path))},
                                       {"ms", json::number(ms)}}));
}

// GFM ( "Scan.Panel" { ; optionen } ) – Apple-Scanfenster; Rückgabe wie Scan.Acquire (files), leer gescannt = []
//   optionen: device, title, folder, name, mode (simple|advanced), format (pdf → Seiten zu einer PDF zusammenfügen)
void scan_panel(Context& ctx) {
    require_main_thread(ctx);
    const Value o = options_arg(ctx, 0);
    const std::string mode = utf::to_lower_ascii(opt_text(o, "mode", "simple"));
    const std::string format = utf::to_lower_ascii(opt_text(o, "format"));
    if (!format.empty() && format != "pdf") throw Error(err::InvalidParameter, "format: leer (wie gescannt) oder pdf");
    NSString* name = ns(opt_text(o, "name", "Scan"));
    BusyGuard busy;
    ICScannerDevice* d = find_scanner(opt_text(o, "device"), 5);
    NSURL* folder = scan_folder(ctx, o);

    const CGFloat w = 760, h = 560;
    NSPanel* panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    panel.title = ns(opt_text(o, "title", i18n::text("scan.title")));
    panel.releasedWhenClosed = NO;
    mac::track_window(panel);
    GFMScanPanelController* ctl = [[GFMScanPanelController alloc] init];
    panel.delegate = ctl;
    IKScannerDeviceView* view = [[IKScannerDeviceView alloc] initWithFrame:NSMakeRect(0, 52, w, h - 52)];
    view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    view.delegate = ctl;
    view.transferMode = IKScannerDeviceViewTransferModeFileBased;
    view.hasDisplayModeSimple = YES;
    view.hasDisplayModeAdvanced = YES;
    view.mode = mode == "advanced" ? IKScannerDeviceViewDisplayModeAdvanced : IKScannerDeviceViewDisplayModeSimple;
    view.displaysDownloadsDirectoryControl = NO;
    view.displaysPostProcessApplicationControl = NO;
    view.downloadsDirectory = folder;
    view.documentName = name;
    view.scannerDevice = d;  // assign: d bleibt über die Geräteliste erhalten
    NSButton* done = [NSButton buttonWithTitle:ns(i18n::text("done")) target:ctl action:@selector(done:)];
    done.frame = NSMakeRect(w - 130, 12, 110, 30);
    done.autoresizingMask = NSViewMinXMargin | NSViewMaxYMargin;
    done.keyEquivalent = heap_string("\033");
    [panel.contentView addSubview:view];
    [panel.contentView addSubview:done];
    [panel center];
    [NSApp runModalForWindow:panel];
    view.scannerDevice = nil;
    view.delegate = nil;
    mac::retire_window(panel);
    NSArray<NSURL*>* files = [ctl.scanned copy];
    if (format == "pdf") files = to_pdf(files, folder, name, true);
    set_text(ctx.result, json::object({{"files", files_json(ctx, files)},
                                       {"device", json::quote(utf8(d.name))},
                                       {"folder", json::quote(utf8(folder.path))},
                                       {"error", json::quote(ctl.lastError ? utf8(ctl.lastError.localizedDescription) : std::string())}}));
}

// Objective-C-Ausnahmen (NSException) aus EventKit/Contacts/ImageCaptureCore als gFM-Fehler melden,
// statt sie bis FileMaker durchzureichen.
template <void (*F)(Context&)>
void guarded(Context& ctx) {
    std::string reason;
    @try {
        F(ctx);
        return;
    } @catch (NSException* e) {
        reason = utf8(e.name) + ": " + utf8(e.reason);
    }
    throw Error(err::Internal, "macOS meldet eine Ausnahme: " + reason);
}

}  // namespace

void scan_shutdown() {
    if (!g_hub) return;
    @autoreleasepool {
        g_hub.browser.delegate = nil;
        [g_hub.browser stop];
        for (ICScannerDevice* d in g_hub.scanners) {
            if (d.hasOpenSession) [d requestCloseSession];
            d.delegate = nil;
        }
        g_hub = nil;
    }
}

void register_scan_module() {
    auto reg = [](const char* name, const char* sig, const char* desc, int mn, int mx, Handler h) {
        register_function({name, sig, desc, mn, mx, "mac,win", false, h});
    };
    reg("Scan.Devices", "Scan.Devices { ( wartezeit ) }",
        "Scanner (USB, Netzwerk, freigegeben) als JSON-Array (name, id, transport, selected); wartezeit in ms", 0, 1, guarded<scan_devices>);
    reg("Scan.SelectDevice", "Scan.SelectDevice { ( titel ) }",
        "Fenster zur Scannerauswahl; liefert den Namen (leer bei Abbruch) und merkt ihn für Scan.Acquire/Scan.Panel", 0, 1,
        guarded<scan_select_device>);
    reg("Scan.Panel", "Scan.Panel { ( optionen ) }",
        "Apple-Scanfenster mit Vorschau (optionen: device, title, folder, name, mode, format); liefert die Dateien als JSON",
        0, 1, guarded<scan_panel>);
    reg("Scan.Acquire", "Scan.Acquire { ( optionen ) }",
        "Scannt ohne Fenster (optionen: device, source, duplex, resolution, colorMode, paper, format, combine, folder, name, "
        "timeoutSeconds); liefert die Dateien als JSON",
        0, 1, guarded<scan_acquire>);
}

}  // namespace gfm
