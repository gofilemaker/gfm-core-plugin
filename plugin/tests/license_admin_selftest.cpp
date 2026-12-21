// gFM Core – Selbsttest Geräteschlüssel der Verwaltung (Block 12, M3, PT14) für Windows (CNG) und macOS (Schlüsselbund).
//
// Läuft ohne FileMaker auf dem Zielrechner: legt einen P-256-Schlüssel im Schlüsselspeicher des Benutzers an, prüft,
// dass er nicht exportierbar ist, signiert die kanonische Zeichenkette einer Verwaltungsanfrage, prüft die Signatur,
// prüft die Fehler 12004 (doppelt angelegt, fehlt beim Signieren) und löscht den Schlüssel wieder. Ausgabe: je Fall
// „OK“ oder „FEHLER“, am Ende „n von m bestanden“; Rückgabewert 0 nur, wenn alle bestanden.
#include <cstdio>
#include <functional>
#include <string>

#include "gfm/errors.h"
#include "license/device_key.h"
#include "license/manage.h"

namespace lic = gfm::license;

static int bestanden = 0, gesamt = 0;

static void fall(const char* name, bool ok, const std::string& info = "") {
    ++gesamt;
    if (ok) ++bestanden;
    std::printf("%s %s%s%s\n", ok ? "OK    " : "FEHLER", name, info.empty() ? "" : " – ", info.c_str());
}

static int fehlernummer(const std::function<void()>& f) {
    try {
        f();
    } catch (const gfm::Error& e) {
        return e.num;
    }
    return 0;
}

int main() {
    std::printf("gFM Core %s – Selbsttest Geräteschlüssel (PT14)\n", GFM_VERSION);
    fall("Schlüsselspeicher unterstützt", lic::device_keys_supported());
    if (!lic::device_keys_supported()) {
        std::printf("%d von %d bestanden\n", bestanden, gesamt);
        return 1;
    }
    const std::string id = lic::new_key_id();
    std::string punkt;
    int f = fehlernummer([&] { punkt = lic::create_device_key(id, "gFM Core Selbsttest"); });
    fall("Schlüssel angelegt, öffentlicher Punkt 65 Byte (0x04)", f == 0 && punkt.size() == 65 && punkt[0] == '\x04',
         f ? "Fehler " + std::to_string(f) : "");
    fall("Schlüssel vorhanden", lic::device_key_exists(id));
    fall("öffentlicher Punkt wieder lesbar und gleich", lic::device_public_point(id) == punkt);
    fall("privater Schlüssel nicht exportierbar", !lic::device_key_exportable(id));
    const std::string daten =
        lic::manage_canonical("POST", "/v1/manage/licenses", "", "{}", 1781000000, "bm9uY2Vub25jZW5vbmNl", "01TEST");
    std::string sig;
    f = fehlernummer([&] { sig = lic::device_sign(id, daten); });
    fall("signiert", f == 0 && !sig.empty(), f ? "Fehler " + std::to_string(f) : "Länge " + std::to_string(sig.size()));
    fall("Signatur gültig (Prüfung über die Kryptografie des Systems)", lic::device_verify(punkt, daten, sig));
    fall("veränderte Daten: Signatur ungültig", !lic::device_verify(punkt, daten + "x", sig));
    fall("derselbe Schlüssel ein zweites Mal: Fehler 12004",
         fehlernummer([&] { lic::create_device_key(id, "doppelt"); }) == 12004);
    lic::delete_device_key(id);
    fall("gelöscht", !lic::device_key_exists(id));
    fall("Signieren mit gelöschtem Schlüssel: Fehler 12004", fehlernummer([&] { lic::device_sign(id, daten); }) == 12004);
    f = fehlernummer([&] { lic::delete_device_key(id); });
    fall("Löschen eines fehlenden Schlüssels ist kein Fehler", f == 0);
    std::printf("%d von %d bestanden\n", bestanden, gesamt);
    return bestanden == gesamt ? 0 : 1;
}
