// gFM Core – Modul UI für Linux (und Server): ohne Oberfläche. Windows: ui_win.cpp (Block 10c).
// Dialog.* und Progress.Show … gibt es hier nicht (der Dispatcher meldet NOT_SUPPORTED_ON_PLATFORM).
// Progress.Start/Step/End (Block 10b) zählen nur (wie auf dem Server), damit Scripts überall laufen.
#include "core/fmx.h"
#include "progress_run.h"

namespace gfm {
namespace {

void progress_start(Context& ctx) {
    const json::Value opt = ctx.args.text(2).empty() ? json::Value{} : json::parse(ctx.args.text(2));
    progress::run().begin(opt.is(json::Value::Type::Object) ? &opt : nullptr);
    set_number(ctx.result, 1);
}

void progress_step(Context& ctx) {
    progress::Run& r = progress::run();
    if (!r.active) r.begin(nullptr);
    r.current += ctx.args.integer(1, 1);
    set_number(ctx.result, 0);
}

void progress_end(Context& ctx) {
    progress::Run& r = progress::run();
    const double secs = r.active ? r.elapsed_s() : 0;
    r = progress::Run{};
    set_real(ctx.result, static_cast<double>(static_cast<long long>(secs * 10 + 0.5)) / 10);
}

// Window.ID und Clipboard.* gibt es nur mit Benutzeroberfläche (macOS, Windows).
void desktop_only(Context& ctx) {
    throw Error(err::NotSupportedOnPlatform, ctx.function + " gibt es nur unter macOS und Windows");
}

}  // namespace

void register_ui_module() {
    register_function({"Window.ID", "Window.ID", "Nummer des vordersten FileMaker-Fensters (wie MBS Window.Current)", 0, 0,
                       "mac,win", false, desktop_only});
    register_function({"Clipboard.GetText", "Clipboard.GetText", "Text der Zwischenablage (leer, wenn keiner da ist)", 0, 0,
                       "mac,win", false, desktop_only});
    register_function({"Clipboard.GetImage", "Clipboard.GetImage { ( format ; dateiname ) }",
                       "Bild der Zwischenablage als PNG (Vorgabe) oder JPEG", 0, 2, "mac,win", false, desktop_only});
    register_function({"Progress.Start", "Progress.Start ( titel ; text { ; optionen } )",
                       "Fortschritt beginnen (Fenster nach delayMs, total, cancel)", 0, 3, "mac,win,linux", true, progress_start});
    register_function({"Progress.Step", "Progress.Step { ( text ; schritte ) }",
                       "Weiterzählen, Prozent und Restzeit anzeigen → 1, wenn abgebrochen", 0, 2, "mac,win,linux", true,
                       progress_step});
    register_function({"Progress.End", "Progress.End", "Fortschritt beenden → Dauer in Sekunden", 0, 0, "mac,win,linux", true,
                       progress_end});
}
void ui_shutdown() {}
void ui_startup() {}
void show_preferences() {}  // ohne Oberfläche kein Dialog; Einstellungen dort mit Core.SetSetting
}  // namespace gfm
