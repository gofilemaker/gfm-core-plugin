// gFM Core – Info- und Einstellungsdialog für macOS (seit 0.15.0)
//
// FileMaker Pro ruft ihn über Einstellungen > Plugins > gFM Core > „Konfigurieren …“ auf (kFMXT_DoAppPreferences,
// Optionsstring Zeichen 6 = 'Y'). Zwei Reiter: Info (Version, Plattform, Signatur, Engines, Links) und
// Einstellungen (Sprache, Protokoll, Diagnose, Fortschrittsfenster, Engines, freigegebene Programme).
// Änderungen gelten sofort und landen in settings.json (core/settings.cpp). Texte in 10 Sprachen (core/i18n.cpp);
// wechselt die Sprache, baut sich das Fenster neu auf.
//
// Das Fenster kann das Entladen des Plugins überleben (mac_lifetime.h): Alle Zeichenketten entstehen zur Laufzeit,
// die Ansichten sind reine AppKit-Klassen (Koordinaten von oben rechnet top_rect() um, statt einer eigenen
// NSView-Unterklasse), und nach dem modalen Lauf baut retire_window() das Fenster ab.
#import <AppKit/AppKit.h>

#include <filesystem>
#include <string>
#include <vector>

#include "core/fmx.h"
#include "core/settings.h"
#include "mac_lifetime.h"
#include "prefs_common.h"

namespace {

using gfm::mac::heap_string;

NSString* ns(const std::string& s) {
    NSString* r = [NSString stringWithUTF8String:s.c_str()];
    return r ? r : [NSString string];
}

// Rahmen mit y von oben in einer nicht gespiegelten Ansicht; bleibt oben, falls die Ansicht die Höhe ändert.
void place(NSView* sub, NSView* in, CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
    sub.frame = NSMakeRect(x, in.frame.size.height - y - h, w, h);
    sub.autoresizingMask = NSViewMinYMargin;
}

std::string str(NSString* s) { return s && s.UTF8String ? std::string(s.UTF8String) : std::string(); }

using gfm::prefs::T;
using gfm::prefs::fill_in;

void open_folder(const std::string& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
    [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:ns(dir) isDirectory:YES]];
}

}  // namespace

@interface GFMPrefsController : NSObject <NSWindowDelegate>
@property(nonatomic, strong) NSWindow* window;
@property(nonatomic, strong) NSTabView* tabs;
@property(nonatomic, strong) NSTextField* copiedLabel;
@property(nonatomic, strong) NSTextField* enginesLabel;
@property(nonatomic, strong) NSButton* enginesButton;
@property(nonatomic) NSInteger selectedTab;
- (void)build;
@end

@implementation GFMPrefsController {
    std::string _lang;
}

// ---- kleine Bausteine (Koordinaten von oben, place()) ----
- (NSTextField*)label:(const std::string&)text in:(NSView*)v x:(CGFloat)x y:(CGFloat)y w:(CGFloat)w {
    NSTextField* l = [NSTextField labelWithString:ns(text)];
    place(l, v, x, y, w, 20);
    l.lineBreakMode = NSLineBreakByTruncatingTail;
    [v addSubview:l];
    return l;
}

- (NSTextField*)section:(const std::string&)text in:(NSView*)v y:(CGFloat)y {
    NSTextField* l = [self label:text in:v x:20 y:y w:v.frame.size.width - 40];
    l.font = [NSFont boldSystemFontOfSize:[NSFont systemFontSize]];
    return l;
}

- (NSButton*)button:(const std::string&)title in:(NSView*)v x:(CGFloat)x y:(CGFloat)y w:(CGFloat)w action:(SEL)action {
    NSButton* b = [NSButton buttonWithTitle:ns(title) target:self action:action];
    place(b, v, x, y - 4, w, 30);
    [v addSubview:b];
    return b;
}

- (NSPopUpButton*)popup:(NSView*)v x:(CGFloat)x y:(CGFloat)y w:(CGFloat)w action:(SEL)action {
    NSPopUpButton* p = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    place(p, v, x, y - 3, w, 26);
    p.target = self;
    p.action = action;
    [v addSubview:p];
    return p;
}

- (void)addItem:(NSPopUpButton*)p title:(const std::string&)title value:(NSString*)value {
    [p addItemWithTitle:ns(title)];
    p.lastItem.representedObject = value;
}

- (void)select:(NSPopUpButton*)p value:(NSString*)value {
    for (NSMenuItem* it in p.itemArray)
        if ([it.representedObject isEqual:value]) {
            [p selectItem:it];
            return;
        }
}

// ---- Aufbau ----
- (void)build {
    _lang = gfm::settings::ui_language();
    const CGFloat W = 640, H = 600;
    if (!self.window) {
        self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, W, H)
                                                  styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
        self.window.title = heap_string("gFM Core");
        self.window.releasedWhenClosed = NO;
        self.window.delegate = self;
    }
    NSView* content = self.window.contentView;
    for (NSView* sub in [content.subviews copy]) [sub removeFromSuperview];

    self.tabs = [[NSTabView alloc] initWithFrame:NSMakeRect(12, 52, W - 24, H - 64)];
    NSTabViewItem* info = [[NSTabViewItem alloc] initWithIdentifier:heap_string("info")];
    info.label = ns(T(_lang, "tab.info"));
    NSTabViewItem* prefs = [[NSTabViewItem alloc] initWithIdentifier:heap_string("settings")];
    prefs.label = ns(T(_lang, "tab.settings"));
    [self.tabs addTabViewItem:info];
    [self.tabs addTabViewItem:prefs];
    const NSRect inner = self.tabs.contentRect;
    NSView* iv = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, inner.size.width, inner.size.height)];
    NSView* sv = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, inner.size.width, inner.size.height)];
    info.view = iv;
    prefs.view = sv;
    [self buildInfo:iv];
    [self buildSettings:sv];
    [content addSubview:self.tabs];
    [self.tabs selectTabViewItemAtIndex:self.selectedTab];

    NSButton* close = [NSButton buttonWithTitle:ns(T(_lang, "close")) target:self action:@selector(close:)];
    close.frame = NSMakeRect(W - 132, 12, 120, 32);
    close.keyEquivalent = heap_string("\r");
    [content addSubview:close];
}

- (void)buildInfo:(NSView*)v {
    const CGFloat w = v.frame.size.width;
    gfm::json::Value info;
    try {
        info = gfm::json::parse(gfm::core_info_json());
    } catch (...) {
    }
    NSTextField* title = [self label:"gFM Core" in:v x:20 y:14 w:w - 40];
    title.font = [NSFont boldSystemFontOfSize:22];
    place(title, v, 20, 12, w - 40, 30);
    NSTextField* tag = [self label:T(_lang, "tagline") in:v x:20 y:44 w:w - 40];
    tag.textColor = NSColor.secondaryLabelColor;

    const auto rows = gfm::prefs::info_rows(_lang, info);
    CGFloat y = 82;
    for (const auto& [k, val] : rows) {
        NSTextField* l = [self label:k in:v x:20 y:y w:140];
        l.textColor = NSColor.secondaryLabelColor;
        NSTextField* r = [self label:val in:v x:170 y:y w:w - 190];
        r.selectable = YES;
        y += 26;
    }

    y += 14;
    const auto links = gfm::prefs::links(_lang);
    const CGFloat bw = (w - 40 - 8) / 2;  // zwei Reihen zu zwei Knöpfen (lange Übersetzungen)
    for (size_t i = 0; i < links.size(); ++i) {
        NSButton* b = [self button:T(_lang, links[i].first) in:v x:20 + (i % 2) * (bw + 8) y:y + (i / 2) * 36 w:bw
                            action:@selector(openLink:)];
        b.identifier = ns(links[i].second);
        b.toolTip = ns(links[i].second);
    }
    y += 2 * 36 + 14;
    [self button:T(_lang, "copy") in:v x:20 y:y w:180 action:@selector(copyInfo:)];
    self.copiedLabel = [self label:"" in:v x:210 y:y + 2 w:w - 230];
    self.copiedLabel.textColor = NSColor.secondaryLabelColor;
}

- (void)buildSettings:(NSView*)v {
    const CGFloat w = v.frame.size.width;
    const gfm::settings::Values s = gfm::settings::get();
    const CGFloat lx = 20, lw = 180, cx = 210;
    CGFloat y = 16;

    [self label:T(_lang, "set.language") in:v x:lx y:y w:lw];
    NSPopUpButton* lang = [self popup:v x:cx y:y w:260 action:@selector(changeLanguage:)];
    const std::string autoLang = gfm::settings::resolve_language("auto", gfm::settings::filemaker_language(), gfm::settings::os_language());
    [self addItem:lang title:fill_in(T(_lang, "set.language.auto"), gfm::i18n::language_name(autoLang)) value:heap_string("auto")];
    [lang.menu addItem:[NSMenuItem separatorItem]];
    for (const std::string& code : gfm::settings::languages()) [self addItem:lang title:gfm::i18n::language_name(code) value:ns(code)];
    [self select:lang value:ns(s.language)];

    y += 42;
    [self section:T(_lang, "set.log") in:v y:y];
    y += 28;
    [self label:T(_lang, "set.log.level") in:v x:lx y:y w:lw];
    NSPopUpButton* level = [self popup:v x:cx y:y w:260 action:@selector(changeLogLevel:)];
    for (const char* l : {"off", "error", "warn", "info", "debug"})
        [self addItem:level title:T(_lang, std::string("log.") + l) value:ns(l)];
    [self select:level value:ns(s.logLevel)];
    y += 32;
    [self label:T(_lang, "set.log.max") in:v x:lx y:y w:lw];
    NSPopUpButton* size = [self popup:v x:cx y:y w:120 action:@selector(changeLogSize:)];
    std::vector<int> sizes = {1, 5, 10, 50, 100};
    if (std::find(sizes.begin(), sizes.end(), s.logMaxMB) == sizes.end()) sizes.push_back(s.logMaxMB);
    std::sort(sizes.begin(), sizes.end());
    for (int mb : sizes) [self addItem:size title:std::to_string(mb) + " MB" value:ns(std::to_string(mb))];
    [self select:size value:ns(std::to_string(s.logMaxMB))];
    [self button:T(_lang, "set.log.open") in:v x:cx + 130 y:y w:w - cx - 150 action:@selector(openLogFolder:)];
    y += 34;
    NSButton* trace = [NSButton checkboxWithTitle:ns(T(_lang, "set.trace")) target:self action:@selector(changeTrace:)];
    place(trace, v, lx - 2, y, w - 40, 22);  // volle Breite (lange Übersetzungen)
    trace.state = gfm::settings::trace() || gfm::trace_enabled() ? NSControlStateValueOn : NSControlStateValueOff;
    [v addSubview:trace];

    y += 40;
    [self section:T(_lang, "set.progress") in:v y:y];
    y += 28;
    [self label:T(_lang, "set.progress.delay") in:v x:lx y:y w:lw];
    NSPopUpButton* delay = [self popup:v x:cx y:y w:160 action:@selector(changeDelay:)];
    std::vector<int> delays = {0, 250, 500, 1000, 2000, 5000};
    if (std::find(delays.begin(), delays.end(), s.progressDelayMs) == delays.end()) delays.push_back(s.progressDelayMs);
    std::sort(delays.begin(), delays.end());
    for (int ms : delays) [self addItem:delay title:gfm::prefs::seconds_label(_lang, ms) value:ns(std::to_string(ms))];
    [self select:delay value:ns(std::to_string(s.progressDelayMs))];

    y += 42;
    [self section:T(_lang, "info.engines") in:v y:y];
    y += 28;
    self.enginesLabel = [self label:"" in:v x:lx y:y w:w - 290];
    self.enginesButton = [self button:T(_lang, "engines.delete") in:v x:w - 260 y:y w:240 action:@selector(deleteEngines:)];
    [self refreshEngines];

    y += 42;
    [self section:T(_lang, "set.allow") in:v y:y];
    y += 28;
    const std::vector<std::string> allowed = gfm::settings::allowed_programs();
    NSTextField* al = [self label:gfm::prefs::allow_status(_lang) in:v x:lx y:y w:w - 290];
    if (!allowed.empty()) {
        std::string tip;
        for (const auto& p : allowed) tip += (tip.empty() ? "" : "\n") + p;
        al.toolTip = ns(tip);
    }
    [self button:T(_lang, "allow.open") in:v x:w - 260 y:y w:240 action:@selector(openConfigFolder:)];
    y += 26;
    NSTextField* hint = [self label:T(_lang, "allow.hint") in:v x:lx y:y w:w - 40];
    hint.font = [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
    hint.textColor = NSColor.secondaryLabelColor;

    y += 34;
    NSTextField* note = [NSTextField wrappingLabelWithString:ns(T(_lang, "set.note"))];
    place(note, v, lx, y, w - 40, 36);
    note.font = [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
    note.textColor = NSColor.secondaryLabelColor;
    [v addSubview:note];
}

- (void)refreshEngines {
    int old = 0;
    self.enginesLabel.stringValue = ns(gfm::prefs::engines_status(_lang, old));
    self.enginesButton.enabled = old > 0;
}

// ---- Aktionen ----
- (void)remember {
    NSTabViewItem* sel = self.tabs.selectedTabViewItem;
    self.selectedTab = sel ? [self.tabs indexOfTabViewItem:sel] : 0;
}

- (void)apply:(const char*)name value:(NSString*)value {
    try {
        gfm::settings::set(name, str(value));
        gfm::write_log("info", std::string("Einstellung ") + name + " = " + str(value) + " (Dialog)");
    } catch (const std::exception& e) {
        NSAlert* a = [[NSAlert alloc] init];
        a.messageText = ns(e.what());
        [a beginSheetModalForWindow:self.window completionHandler:nil];
    }
}

- (void)changeLanguage:(NSPopUpButton*)p {
    [self apply:"language" value:p.selectedItem.representedObject];
    [self remember];
    // Neu aufbauen erst nach dieser Aktion (die Auswahlliste selbst wird dabei ersetzt), auch im modalen Lauf
    [self performSelector:@selector(build) withObject:nil afterDelay:0 inModes:@[ NSModalPanelRunLoopMode, NSDefaultRunLoopMode ]];
}
- (void)changeLogLevel:(NSPopUpButton*)p { [self apply:"logLevel" value:p.selectedItem.representedObject]; }
- (void)changeLogSize:(NSPopUpButton*)p { [self apply:"logMaxMB" value:p.selectedItem.representedObject]; }
- (void)changeDelay:(NSPopUpButton*)p { [self apply:"progressDelayMs" value:p.selectedItem.representedObject]; }
- (void)changeTrace:(NSButton*)b {
    gfm::settings::set_trace(b.state == NSControlStateValueOn);
    gfm::write_log("info", std::string("Diagnose ") + (b.state == NSControlStateValueOn ? "an" : "aus") + " (Dialog)");
}
- (void)openLogFolder:(id)sender {
    (void)sender;
    open_folder(gfm::settings::log_dir());
}
- (void)openConfigFolder:(id)sender {
    (void)sender;
    open_folder(gfm::settings::config_dir());
}
- (void)openLink:(NSButton*)b {
    if (NSURL* u = [NSURL URLWithString:b.identifier]) [[NSWorkspace sharedWorkspace] openURL:u];
}
- (void)copyInfo:(id)sender {
    (void)sender;
    const std::string text = gfm::prefs::copy_text();
    NSPasteboard* pb = [NSPasteboard generalPasteboard];
    [pb clearContents];
    [pb setString:ns(text) forType:NSPasteboardTypeString];
    self.copiedLabel.stringValue = ns(T(_lang, "copied"));
}
- (void)deleteEngines:(id)sender {
    (void)sender;
    int old = 0;
    for (const auto& f : gfm::settings::engine_folders(gfm::kVersion)) old += f.current ? 0 : 1;
    if (old == 0) return;
    NSAlert* a = [[NSAlert alloc] init];
    a.messageText = ns(fill_in(T(_lang, "engines.confirm"), std::to_string(old), gfm::kVersion));
    [a addButtonWithTitle:ns(T(_lang, "delete"))];
    [a addButtonWithTitle:ns(T(_lang, "cancel"))];
    if ([a runModal] != NSAlertFirstButtonReturn) return;
    const int n = gfm::settings::delete_old_engine_folders(gfm::kVersion);
    gfm::write_log("info", "Alte Engine-Versionen gelöscht: " + std::to_string(n) + " (Dialog)");
    [self refreshEngines];
}
- (void)close:(id)sender {
    (void)sender;
    [self.window close];
}
- (void)windowWillClose:(NSNotification*)n {
    (void)n;
    [NSApp stopModal];
}
@end

namespace gfm {

void show_preferences() {
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            show_preferences();
        });
        return;
    }
    @autoreleasepool {
        GFMPrefsController* c = [[GFMPrefsController alloc] init];
        [c build];
        mac::track_window(c.window);
        [c.window center];
        [NSApp runModalForWindow:c.window];
        // Ein noch ausstehender Neuaufbau (Sprachwechsel) hielte den Controller fest und riefe später ins Image.
        [NSObject cancelPreviousPerformRequestsWithTarget:c];
        mac::retire_window(c.window);
        c.window = nil;
        c.tabs = nil;
        c.copiedLabel = nil;
        c.enginesLabel = nil;
        c.enginesButton = nil;
    }
}

}  // namespace gfm
