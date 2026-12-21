// gFM Core – Modul UI für macOS: Dialog.* (Dateiauswahl) und Progress.* (Fortschrittsfenster)
//
// Dialog.* ersetzt MBS FileDialog.* und BE_FileSelectDialog/BE_FileSaveDialog (Parameterfolge wie BE).
// Progress.* ersetzt MBS ProgressDialog.* eins zu eins, damit die Umstellung mechanisch geht.
//
// Alles läuft auf dem Hauptthread. Ohne Benutzeroberfläche (Server) sind Progress.* wirkungslos,
// Dialog.* melden NOT_SUPPORTED_ON_SERVER (Dispatcher). Wird eine Funktion nicht auf dem Hauptthread
// gerufen, tut Progress.* nichts und Dialog.* meldet einen Fehler – nie dispatch_sync (Verklemmung).
//
// Das Fortschrittsfenster ist ein schwebendes Panel, das FileMaker den Fokus nicht nimmt. Während
// eines Scripts zeichnet es bei jedem Aufruf neu; Progress.Update und Progress.Cancelled verarbeiten
// nur Ereignisse für das Panel (Klick auf „Abbrechen“) und stellen alle anderen in ihrer Reihenfolge
// zurück in die Warteschlange, damit FileMaker sie nach dem Script wie gewohnt bekommt.
//
// Ereignisse werden in einem eigenen Run-Loop-Modus geholt: In NSDefaultRunLoopMode könnten Timer und
// Quellen von FileMaker mitten im Plugin-Aufruf feuern (Wiedereintritt in FileMaker während eines
// Scriptschritts). Zur Diagnose lässt sich der Modus ohne Neubau umstellen:
//   defaults write de.gfm.core ProgressRunLoopMode -string tracking   (oder default, private)
//
// Austausch im laufenden Betrieb (Install Plug-In File): FileMaker ruft Shutdown und entlädt dann das
// alte Image. Was AppKit oder CoreFoundation prozessweit aufbewahren (Einstellungskennungen, Namen von
// Run-Loop-Modi, Titel und keyEquivalent von Knöpfen), darf daher nie auf eine Konstante im Image zeigen –
// ein @"…" liegt im Image, und seine Kopie ist derselbe Zeiger. Solche Strings entstehen mit heap_string().
// Fenster können das Entladen überleben (MBS behält das zuletzt geschlossene Fenster); ui_shutdown() baut
// darum alle Fenster des Plugins ab, ohne sie zu schließen, und ui_startup() hält verwaiste Fenster älterer
// Versionen für immer fest. Regeln und Hintergrund: mac_lifetime.h.
// (Absturz 10.12. in CFPreferences nach drei Austauschen; Absturz 16.12./19.12. in -[NSWindow dealloc]
// am keyEquivalent @"\033" des Abbrechen-Knopfs, nachgestellt mit tools/installer-testdatei.py.)
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

#include <initializer_list>

#include "core/fmx.h"
#include "image/image.h"
#include "mac_lifetime.h"
#include "progress_run.h"

// ================================================================== Lebensdauer (mac_lifetime.h)
namespace gfm::mac {
namespace {

// Fenster des Plugins, schwach gehalten: Was AppKit schon freigegeben hat, fällt von selbst heraus.
NSHashTable<NSWindow*>* tracked() {
    static NSHashTable<NSWindow*>* t = [NSHashTable weakObjectsHashTable];
    return t;
}

// Löst die Ziele aller Bedienelemente: Ziele sind Objekte eigener Klassen, die mit dem Image verschwinden.
void detach_targets(NSView* v) {
    for (NSView* sub in v.subviews) detach_targets(sub);
    if ([v isKindOfClass:[NSControl class]]) {
        NSControl* c = (NSControl*)v;
        c.target = nil;
        c.action = nullptr;
    }
}

}  // namespace

NSString* heap_string(const char* s) { return [[NSString alloc] initWithUTF8String:s]; }

void track_window(NSWindow* w) {
    if (w) [tracked() addObject:w];
}

void retire_window(NSWindow* w) {
    if (!w) return;
    [tracked() removeObject:w];
    w.delegate = nil;
    [w orderOut:nil];
    // Unteransichten jetzt abbauen, solange das Image geladen ist: AppKit liest dabei keyEquivalent & Co.
    // Kein close – NSWindowWillCloseNotification gäbe das Fenster an fremde Beobachter (MBS), die es behalten.
    NSView* content = w.contentView;
    if (!content) return;
    detach_targets(content);
    for (NSView* sub in [content.subviews copy]) [sub removeFromSuperview];
}

int retire_all_windows() {
    NSArray<NSWindow*>* all = tracked().allObjects;
    for (NSWindow* w in all) retire_window(w);
    return static_cast<int>(all.count);
}

namespace {

// Die direkten Unteransichten der Inhaltsansicht haben genau diese Klassen (in dieser Reihenfolge).
bool layout_is(NSView* content, std::initializer_list<Class> classes) {
    NSArray<NSView*>* subs = content.subviews;
    if (subs.count != classes.size()) return false;
    NSUInteger i = 0;
    for (Class c : classes)
        if (!c || ![subs[i++] isKindOfClass:c]) return false;
    return true;
}

// Aufbau der Fenster, die Versionen vor dieser Korrektur hinterlassen konnten. Gelesen werden nur Fensterklasse,
// Sichtbarkeit und die Klassen der obersten Ansichten – nie Titel, keyEquivalent oder tiefere Ansichten: die zeigen
// womöglich in das entladene Image (im Einstellungsdialog sogar die Klasse der Reiteransichten).
bool looks_like_old_gfm_window(NSWindow* w) {
    NSView* c = w.contentView;
    if (!c) return false;
    if (![w isKindOfClass:[NSPanel class]]) return layout_is(c, {[NSTabView class], [NSButton class]});  // Info/Einstellungen
    if (layout_is(c, {[NSTextField class], [NSProgressIndicator class], [NSTextField class], [NSButton class]}))
        return true;  // Fortschrittsfenster
    if (layout_is(c, {NSClassFromString(heap_string("IKDeviceBrowserView")), [NSButton class], [NSButton class]}))
        return true;  // Scannerauswahl
    return layout_is(c, {NSClassFromString(heap_string("IKScannerDeviceView")), [NSButton class]});  // Scanfenster
}

}  // namespace

int adopt_orphaned_windows() {
    int n = 0;
    for (NSWindow* w in NSApp.windows) {
        if (w.visible || [tracked() containsObject:w] || !looks_like_old_gfm_window(w)) continue;
        // Absichtlich nie freigegeben: Wer das Fenster noch hält (MBS bis zum nächsten Schließen eines Fensters),
        // darf es loslassen, ohne dass AppKit die Ansichten mit Zeigern ins entladene Image abbaut.
        CFRetain((__bridge CFTypeRef)w);
        ++n;
    }
    return n;
}

}  // namespace gfm::mac

namespace gfm {
namespace {

// ================================================================== Hilfen
NSString* ns(const std::string& utf8) {
    NSString* s = [[NSString alloc] initWithBytes:utf8.data() length:utf8.size() encoding:NSUTF8StringEncoding];
    return s ? s : [NSString string];
}

// String auf dem Heap für alles, was das System über den Aufruf hinaus aufbewahrt (siehe Kopfkommentar).
using mac::heap_string;

std::string utf8(NSString* s) {
    const char* c = s.UTF8String;
    return c ? std::string(c) : std::string();
}

void require_main_thread(const Context& ctx) {
    if (![NSThread isMainThread])
        throw Error(err::NotSupportedOnPlatform, ctx.function + " geht nur auf dem Hauptthread von FileMaker Pro");
}

// Leerer Text → kein Startordner; FileMaker-Pfade werden umgewandelt.
NSURL* start_folder(const Context& ctx, const std::string& path) {
    if (path.empty()) return nil;
    return [NSURL fileURLWithPath:ns(native_path(ctx, path)) isDirectory:YES];
}

// "pdf xml", "pdf;xml", "*.pdf, *.xml" → @[@"pdf", @"xml"]; leer → nil (alle Dateien)
NSArray<NSString*>* file_types(const std::string& list) {
    NSMutableArray<NSString*>* out = [NSMutableArray array];
    std::string cur;
    auto flush = [&] {
        size_t b = 0;
        while (b < cur.size() && (cur[b] == '*' || cur[b] == '.')) ++b;
        if (b < cur.size()) [out addObject:ns(cur.substr(b))];
        cur.clear();
    };
    for (char c : list) {
        if (c == ' ' || c == ';' || c == ',' || c == '|' || c == '\r' || c == '\n' || c == '\t') flush();
        else cur.push_back(c);
    }
    flush();
    return out.count ? out : nil;
}

std::string result_path(const Context& ctx, NSURL* url, const std::string& format, bool directory) {
    // NFC wie File.List: Namen von HFS+-Volumes oder aus Archiven kommen sonst zerlegt (NFD) zurück.
    std::string p = utf8(url.path.precomposedStringWithCanonicalMapping);
    if (format == "filemaker") return filemaker_path(ctx, directory && (p.empty() || p.back() != '/') ? p + "/" : p);
    return p;
}

std::string check_format(const Context& ctx, fmx::uint32 index) {
    const std::string f = utf::to_lower_ascii(ctx.args.text(index, "native"));
    if (f != "native" && f != "filemaker") throw Error(err::InvalidParameter, "format muss \"native\" oder \"filemaker\" sein");
    return f;
}

// ================================================================== Dialog.*
// GFM ( "Dialog.OpenFile" { ; titel ; startordner ; dateitypen ; mehrfach ; format } )
// Ergebnis: Pfad (bei mehrfach = 1 Pfade, getrennt durch ¶); Abbrechen → "".
void dialog_open_file(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 4);
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.canChooseFiles = YES;
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = ctx.args.integer(3, 0) != 0;
        panel.resolvesAliases = YES;
        const std::string title = ctx.args.text(0);
        if (!title.empty()) { panel.message = ns(title); panel.title = ns(title); }
        if (NSURL* dir = start_folder(ctx, ctx.args.text(1))) panel.directoryURL = dir;
        if (NSArray* types = file_types(ctx.args.text(2))) panel.allowedFileTypes = types;
        if ([panel runModal] != NSModalResponseOK) { set_text(ctx.result, ""); return; }
        std::string out;
        for (NSURL* url in panel.URLs) out += (out.empty() ? "" : "\r") + result_path(ctx, url, format, false);
        set_text(ctx.result, out);
    }
}

// GFM ( "Dialog.SaveFile" { ; titel ; dateiname ; startordner ; dateitypen ; format } )   wie BE_FileSaveDialog
void dialog_save_file(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 4);
    @autoreleasepool {
        NSSavePanel* panel = [NSSavePanel savePanel];
        panel.canCreateDirectories = YES;
        const std::string title = ctx.args.text(0);
        if (!title.empty()) { panel.message = ns(title); panel.title = ns(title); }
        if (!ctx.args.text(1).empty()) panel.nameFieldStringValue = ns(ctx.args.text(1));
        if (NSURL* dir = start_folder(ctx, ctx.args.text(2))) panel.directoryURL = dir;
        if (NSArray* types = file_types(ctx.args.text(3))) panel.allowedFileTypes = types;
        if ([panel runModal] != NSModalResponseOK || !panel.URL) { set_text(ctx.result, ""); return; }
        set_text(ctx.result, result_path(ctx, panel.URL, format, false));
    }
}

// GFM ( "Dialog.SelectFolder" { ; titel ; startordner ; format } )
void dialog_select_folder(Context& ctx) {
    require_main_thread(ctx);
    const std::string format = check_format(ctx, 2);
    @autoreleasepool {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.canChooseFiles = NO;
        panel.canChooseDirectories = YES;
        panel.canCreateDirectories = YES;
        panel.allowsMultipleSelection = NO;
        const std::string title = ctx.args.text(0);
        if (!title.empty()) { panel.message = ns(title); panel.title = ns(title); }
        if (NSURL* dir = start_folder(ctx, ctx.args.text(1))) panel.directoryURL = dir;
        if ([panel runModal] != NSModalResponseOK || panel.URLs.count == 0) { set_text(ctx.result, ""); return; }
        set_text(ctx.result, result_path(ctx, panel.URLs.firstObject, format, true));
    }
}

}  // namespace
}  // namespace gfm

// ================================================================== Fortschrittsfenster
@interface GFMProgressController : NSObject
@property(nonatomic, strong) NSPanel* panel;
@property(nonatomic, strong) NSTextField* topLabel;
@property(nonatomic, strong) NSTextField* bottomLabel;
@property(nonatomic, strong) NSProgressIndicator* bar;
@property(nonatomic, strong) NSButton* button;
@property(nonatomic) BOOL cancelled;
- (void)cancel:(id)sender;
@end

@implementation GFMProgressController
- (void)cancel:(id)sender {
    (void)sender;
    self.cancelled = YES;
    self.button.enabled = NO;
}
@end

namespace gfm {
namespace {

struct ProgressState {
    std::string title = "gFM";
    std::string top;
    std::string bottom;
    std::string button = i18n::text("cancel");
    double value = -1;  // < 0: unbestimmt
};

ProgressState& state() {
    static ProgressState s;
    return s;
}

GFMProgressController* g_progress = nil;  // ui_shutdown() gibt es frei

GFMProgressController* controller() {
    if (g_progress) return g_progress;
    GFMProgressController* c = [[GFMProgressController alloc] init];

    const CGFloat w = 440, h = 132;
    NSPanel* p = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskNonactivatingPanel |
                                                      NSWindowStyleMaskUtilityWindow
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
    p.level = NSFloatingWindowLevel;
    p.hidesOnDeactivate = NO;
    p.releasedWhenClosed = NO;
    p.becomesKeyOnlyIfNeeded = YES;
    p.floatingPanel = YES;
    mac::track_window(p);

    NSTextField* top = [NSTextField labelWithString:heap_string("")];
    top.frame = NSMakeRect(20, h - 40, w - 40, 20);
    top.font = [NSFont boldSystemFontOfSize:[NSFont systemFontSize]];
    top.lineBreakMode = NSLineBreakByTruncatingMiddle;

    NSProgressIndicator* bar = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(20, h - 68, w - 40, 20)];
    bar.style = NSProgressIndicatorStyleBar;
    bar.minValue = 0;
    bar.maxValue = 100;

    NSTextField* bottom = [NSTextField labelWithString:heap_string("")];
    bottom.frame = NSMakeRect(20, 20, w - 150, 32);
    bottom.font = [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
    bottom.lineBreakMode = NSLineBreakByTruncatingMiddle;

    NSButton* button = [NSButton buttonWithTitle:ns(i18n::text("cancel")) target:c action:@selector(cancel:)];
    button.frame = NSMakeRect(w - 120, 16, 100, 32);
    button.keyEquivalent = heap_string("\033");  // Esc; AppKit liest es noch beim Abbau des Fensters

    [p.contentView addSubview:top];
    [p.contentView addSubview:bar];
    [p.contentView addSubview:bottom];
    [p.contentView addSubview:button];
    c.panel = p;
    c.topLabel = top;
    c.bottomLabel = bottom;
    c.bar = bar;
    c.button = button;
    g_progress = c;
    return c;
}

void apply_state() {
    GFMProgressController* c = controller();
    const ProgressState& s = state();
    c.panel.title = ns(s.title);
    c.topLabel.stringValue = ns(s.top);
    c.bottomLabel.stringValue = ns(s.bottom);
    c.button.title = ns(s.button);
    c.button.hidden = s.button.empty();
    // Werte ohne Animation setzen: Die Übergangsanimation der Leiste läuft über Timer des
    // Hauptthreads, die während eines Scripts nicht feuern – die Leiste bliebe auf halbem Weg
    // stehen (gesehen 09.12.: „Schritt 20 von 250“ bei drei Vierteln Füllung).
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext* ctx) {
        ctx.duration = 0;
        ctx.allowsImplicitAnimation = NO;
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        if (s.value < 0) {
            c.bar.indeterminate = YES;
            [c.bar startAnimation:nil];
        } else {
            [c.bar stopAnimation:nil];
            c.bar.indeterminate = NO;
            c.bar.doubleValue = s.value > 100 ? 100 : s.value;
        }
        [CATransaction commit];
    }];
}

// Run-Loop-Modus für das Holen der Ereignisse (siehe Kopfkommentar), einmal je geladenem Image.
// Kennung, Schlüssel und der eigene Modusname sind Heap-Strings: CFPreferences und die Run-Loop
// behalten sie prozessweit, auch nachdem dieses Image entladen ist.
NSRunLoopMode event_mode() {
    static NSRunLoopMode mode = [] {
        NSString* app = heap_string("de.gfm.core");
        NSString* key = heap_string("ProgressRunLoopMode");
        id m = CFBridgingRelease(CFPreferencesCopyAppValue((__bridge CFStringRef)key, (__bridge CFStringRef)app));
        const std::string v = [m isKindOfClass:[NSString class]] ? utf8(m) : std::string();
        if (v == "default") return NSDefaultRunLoopMode;
        if (v == "tracking") return NSEventTrackingRunLoopMode;
        return (NSRunLoopMode)heap_string("de.gfm.core.progress");
    }();
    return mode;
}

// Verarbeitet anstehende Ereignisse für das Panel; alle anderen kommen in alter Reihenfolge zurück.
void pump_panel_events() {
    GFMProgressController* c = controller();
    if (!c.panel.visible) return;
    NSRunLoopMode mode = event_mode();
    NSMutableArray<NSEvent*>* others = [NSMutableArray array];
    for (int i = 0; i < 200; ++i) {
        NSEvent* ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:mode
                                           dequeue:YES];
        if (!ev) break;
        if (ev.window == c.panel) [NSApp sendEvent:ev];
        else [others addObject:ev];
    }
    for (NSEvent* ev in others) [NSApp postEvent:ev atStart:NO];
}

void redraw() {
    GFMProgressController* c = controller();
    if (!c.panel.visible) return;
    apply_state();
    [c.panel displayIfNeeded];
    // Während ein Script läuft, kommt der Hauptthread nicht zur Run-Loop; ohne flush bliebe das
    // Fenster bis zum Scriptende unverändert.
    [CATransaction flush];
}

// Progress.* ohne Oberfläche oder außerhalb des Hauptthreads: nichts tun.
bool ui_available() { return has_user_interface() && [NSThread isMainThread]; }

void show_panel();

void progress_show(Context& ctx) {
    ProgressState& s = state();
    if (ctx.args.has(0)) s.title = ctx.args.text(0);
    if (ctx.args.has(1)) s.top = ctx.args.text(1);
    if (ctx.args.has(2)) s.bottom = ctx.args.text(2);
    if (ctx.args.has(3)) s.button = ctx.args.text(3);
    if (!ui_available()) return;
    show_panel();
}

void show_panel() {
    @autoreleasepool {
        GFMProgressController* c = controller();
        c.cancelled = NO;
        c.button.enabled = YES;
        apply_state();
        if (!c.panel.visible) {
            NSWindow* anchor = NSApp.mainWindow ? NSApp.mainWindow : NSApp.keyWindow;
            if (anchor) {
                const NSRect a = anchor.frame, f = c.panel.frame;
                [c.panel setFrameOrigin:NSMakePoint(NSMidX(a) - f.size.width / 2, NSMidY(a) - f.size.height / 2 + a.size.height / 6)];
            } else {
                [c.panel center];
            }
        }
        [c.panel orderFront:nil];
        redraw();
    }
}

void progress_hide(Context&) {
    if (!ui_available()) return;
    @autoreleasepool {
        GFMProgressController* c = controller();
        [c.bar stopAnimation:nil];
        [c.panel orderOut:nil];
    }
}

void progress_update(Context&) {
    if (!ui_available()) return;
    @autoreleasepool {
        redraw();
        pump_panel_events();
    }
}

template <std::string ProgressState::*Member>
void progress_set_text(Context& ctx) {
    state().*Member = ctx.args.text(0);
    if (!ui_available()) return;
    @autoreleasepool { redraw(); }
}

// GFM ( "Progress.SetValue" ; wert )   0 … 100; negativ oder leer = unbestimmt (Lauflicht)
// Als FileMaker-Zahl gelesen: "12,5" aus einer deutschen Umgebung gilt als 12,5.
void progress_set_value(Context& ctx) {
    state().value = ctx.args.text(0).empty() ? -1.0 : ctx.args.data(0).GetAsNumber().AsFloat();
    if (!ui_available()) return;
    @autoreleasepool { redraw(); }
}

// GFM ( "Progress.Start" ; titel ; text { ; optionen } )  optionen: total, cancel (Beschriftung, "" = ohne), delayMs (500)
// Das Fenster erscheint erst, wenn die Arbeit länger als delayMs dauert (beim ersten Progress.Step danach).
void progress_start(Context& ctx) {
    const json::Value opt = ctx.args.text(2).empty() ? json::Value{} : json::parse(ctx.args.text(2));
    progress::Run& r = progress::run();
    r.begin(opt.is(json::Value::Type::Object) ? &opt : nullptr);
    ProgressState& s = state();
    s.title = ctx.args.text(0, "gFM");
    s.top = ctx.args.text(1);
    s.bottom = r.status_text();
    s.button = r.cancelLabel;
    s.value = r.percent() < 0 ? -1 : 0;
    if (ui_available() && r.due_draw(false)) {
        show_panel();
        r.shown = true;
    }
    set_number(ctx.result, 1);
}

// GFM ( "Progress.Step" { ; text ; schritte } )  → 1, wenn „Abbrechen“ geklickt wurde, sonst 0
void progress_step(Context& ctx) {
    progress::Run& r = progress::run();
    if (!r.active) r.begin(nullptr);
    r.current += ctx.args.integer(1, 1);
    ProgressState& s = state();
    const std::string text = ctx.args.text(0);
    if (!text.empty()) s.top = text;
    s.value = r.percent();
    s.bottom = r.status_text();
    long long cancelled = 0;
    if (ui_available()) {
        @autoreleasepool {
            if (r.due_draw(false)) {
                if (!r.shown) {
                    show_panel();
                    r.shown = true;
                } else {
                    redraw();
                }
                pump_panel_events();
            }
            if (r.shown) cancelled = controller().cancelled ? 1 : 0;
        }
    }
    set_number(ctx.result, cancelled);
}

// GFM ( "Progress.End" )  → Dauer in Sekunden seit Progress.Start
void progress_end(Context& ctx) {
    progress::Run& r = progress::run();
    const double secs = r.active ? r.elapsed_s() : 0;
    const bool shown = r.shown;
    r = progress::Run{};
    if (shown && ui_available()) {
        @autoreleasepool {
            GFMProgressController* c = controller();
            [c.bar stopAnimation:nil];
            [c.panel orderOut:nil];
        }
    }
    set_real(ctx.result, static_cast<double>(static_cast<long long>(secs * 10 + 0.5)) / 10);
}

// GFM ( "Progress.Cancelled" ) → 1, wenn seit Progress.Show „Abbrechen“ geklickt wurde
void progress_cancelled(Context& ctx) {
    long long r = 0;
    if (ui_available()) {
        @autoreleasepool {
            pump_panel_events();
            r = controller().cancelled ? 1 : 0;
        }
    }
    set_number(ctx.result, r);
}

// ================================================================== Window.ID, Clipboard.* (Block 11, Etappe 3)
// GFM ( "Window.ID" )   Nummer des vordersten FileMaker-Fensters (wie MBS Window.Current: eine Zahl, die je
//   Fenster gleich bleibt). Dokumentfenster vor Paletten; 0, wenn kein Fenster offen ist.
void window_id(Context& ctx) {
    require_main_thread(ctx);
    @autoreleasepool {
        NSWindow* w = NSApp.mainWindow ? NSApp.mainWindow : NSApp.keyWindow;
        if (!w) {
            for (NSWindow* o in NSApp.orderedWindows) {
                if (o.visible) {
                    w = o;
                    break;
                }
            }
        }
        set_number(ctx.result, w ? static_cast<long long>(w.windowNumber) : 0);
    }
}

// GFM ( "Clipboard.GetText" )   Text der Zwischenablage; leer, wenn keiner da ist
void clipboard_get_text(Context& ctx) {
    @autoreleasepool {
        NSString* s = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
        set_text(ctx.result, s ? utf8(s) : std::string());
    }
}

// GFM ( "Clipboard.GetImage" { ; format ; dateiname } )   format: "PNG" (Vorgabe) oder "JPEG"
//   Bild der Zwischenablage als Container; kein Bild: CLIPBOARD_NO_IMAGE.
void clipboard_get_image(Context& ctx) {
    std::string format = utf::to_lower_ascii(ctx.args.text(0, "png"));
    if (format.empty()) format = "png";
    if (format == "jpg") format = "jpeg";
    if (format != "png" && format != "jpeg") throw Error(err::InvalidParameter, "format muss PNG oder JPEG sein");
    std::string name = ctx.args.text(1);
    if (name.empty()) name = format == "png" ? "image.png" : "image.jpg";
    std::vector<uint8_t> raw;
    @autoreleasepool {
        NSPasteboard* pb = NSPasteboard.generalPasteboard;
        NSData* d = nil;
        for (NSPasteboardType t in @[ NSPasteboardTypePNG, heap_string("public.jpeg"), NSPasteboardTypeTIFF ]) {
            d = [pb dataForType:t];
            if (d.length) break;
        }
        if (!d.length) {
            NSImage* img = [[NSImage alloc] initWithPasteboard:pb];
            d = img.TIFFRepresentation;
        }
        if (d.length) raw.assign(static_cast<const uint8_t*>(d.bytes), static_cast<const uint8_t*>(d.bytes) + d.length);
    }
    if (raw.empty()) throw Error(err::ClipboardNoImage, "Kein Bild in der Zwischenablage");
    const image::Decoded dec = image::decode(raw.data(), raw.size());
    const std::vector<uint8_t> out = image::encode(dec.bitmap, format, 90, dec.dpiX);
    set_image(ctx.result, format == "png" ? "PNGf" : "JPEG", out, dec.bitmap.width, dec.bitmap.height, name);
}

}  // namespace

void ui_startup() {
    if (!has_user_interface() || !NSApp) return;
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            ui_startup();
        });
        return;
    }
    @autoreleasepool {
        if (const int n = mac::adopt_orphaned_windows())
            write_log("info", "Austausch im laufenden Betrieb: " + std::to_string(n) +
                                  " Fenster einer früheren gFM-Core-Version festgehalten (Schutz vor Absturz beim Freigeben)");
    }
}

void ui_shutdown() {
    // Shutdown kommt auf dem Hauptthread; sonst lieber nichts anfassen als AppKit von außen.
    if (![NSThread isMainThread]) {
        if (g_progress) write_log("warn", "Shutdown nicht auf dem Hauptthread: Fenster des Plugins bleiben stehen");
        return;
    }
    @autoreleasepool {
        if (GFMProgressController* c = g_progress) {
            g_progress = nil;
            [c.bar stopAnimation:nil];
            mac::retire_window(c.panel);  // ohne close, siehe mac_lifetime.h
            c.panel = nil;
            c.topLabel = nil;
            c.bottomLabel = nil;
            c.bar = nil;
            c.button = nil;
        }
        if (const int n = mac::retire_all_windows()) write_log("debug", "Shutdown: " + std::to_string(n) + " weitere Fenster abgebaut");
    }
}

void register_ui_module() {
    register_function({"Window.ID", "Window.ID", "Nummer des vordersten FileMaker-Fensters (wie MBS Window.Current)", 0, 0,
                       "mac,win", false, window_id});
    register_function({"Clipboard.GetText", "Clipboard.GetText", "Text der Zwischenablage (leer, wenn keiner da ist)", 0, 0,
                       "mac,win", false, clipboard_get_text});
    register_function({"Clipboard.GetImage", "Clipboard.GetImage { ( format ; dateiname ) }",
                       "Bild der Zwischenablage als PNG (Vorgabe) oder JPEG", 0, 2, "mac,win", false, clipboard_get_image});
    register_function({"Dialog.OpenFile", "Dialog.OpenFile { ( titel ; startordner ; dateitypen ; mehrfach ; format ) }",
                       "Datei auswählen; Ergebnis Pfad(e), Abbrechen → leer; dateitypen z. B. \"pdf xml\"; format native|filemaker",
                       0, 5, "mac,win", false, dialog_open_file});
    register_function({"Dialog.SaveFile", "Dialog.SaveFile { ( titel ; dateiname ; startordner ; dateitypen ; format ) }",
                       "Speicherort wählen (wie BE_FileSaveDialog); Abbrechen → leer", 0, 5, "mac,win", false, dialog_save_file});
    register_function({"Dialog.SelectFolder", "Dialog.SelectFolder { ( titel ; startordner ; format ) }",
                       "Ordner auswählen; Abbrechen → leer", 0, 3, "mac,win", false, dialog_select_folder});

    register_function({"Progress.Show", "Progress.Show { ( titel ; text oben ; text unten ; schaltfläche ) }",
                       "Fortschrittsfenster zeigen (Ersatz für MBS ProgressDialog.Show); auf dem Server wirkungslos",
                       0, 4, "mac,win", true, progress_show});
    register_function({"Progress.Hide", "Progress.Hide", "Fortschrittsfenster ausblenden", 0, 0, "mac,win", true, progress_hide});
    register_function({"Progress.Update", "Progress.Update", "Neu zeichnen und Klick auf „Abbrechen“ annehmen",
                       0, 0, "mac,win", true, progress_update});
    register_function({"Progress.SetValue", "Progress.SetValue ( wert )", "Fortschritt 0 … 100; negativ = unbestimmt",
                       1, 1, "mac,win", true, progress_set_value});
    register_function({"Progress.SetTitle", "Progress.SetTitle ( text )", "Fenstertitel", 1, 1, "mac,win", true,
                       progress_set_text<&ProgressState::title>});
    register_function({"Progress.SetTopText", "Progress.SetTopText ( text )", "Text über dem Balken", 1, 1, "mac,win", true,
                       progress_set_text<&ProgressState::top>});
    register_function({"Progress.SetBottomText", "Progress.SetBottomText ( text )", "Text unter dem Balken", 1, 1, "mac,win", true,
                       progress_set_text<&ProgressState::bottom>});
    register_function({"Progress.SetButton", "Progress.SetButton ( text )", "Beschriftung der Schaltfläche; leer blendet sie aus",
                       1, 1, "mac,win", true, progress_set_text<&ProgressState::button>});
    register_function({"Progress.Cancelled", "Progress.Cancelled", "1, wenn „Abbrechen“ seit Progress.Show geklickt wurde",
                       0, 0, "mac,win", true, progress_cancelled});
    // Komfortbefehle (Block 10b): auf jeder Plattform aufrufbar; ohne Oberfläche (Server, Linux) wird nur gezählt
    register_function({"Progress.Start", "Progress.Start ( titel ; text { ; optionen } )",
                       "Fortschritt beginnen (Fenster nach delayMs, total, cancel)", 0, 3, "mac,win,linux", true, progress_start});
    register_function({"Progress.Step", "Progress.Step { ( text ; schritte ) }",
                       "Weiterzählen, Prozent und Restzeit anzeigen → 1, wenn abgebrochen", 0, 2, "mac,win,linux", true,
                       progress_step});
    register_function({"Progress.End", "Progress.End", "Fortschritt beenden → Dauer in Sekunden", 0, 0, "mac,win,linux", true,
                       progress_end});
}

}  // namespace gfm
