// gFM Core – Progress.Start/Step/End: Zählen, Prozent, Restzeit (plattformunabhängig, ohne Oberfläche)
//
// Die Oberfläche (macOS: ui_mac.mm, Windows: Block 10c) zeigt das Fenster erst nach delayMs und zeichnet
// höchstens 20-mal je Sekunde neu; Zählen und Restzeit sind hier.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <string>

#include "biz/json_access.h"
#include "core/settings.h"

namespace gfm::progress {

struct Run {
    bool active = false;
    long long total = 0;    // 0 = unbekannt (Lauflicht)
    long long current = 0;
    int delayMs = settings::get().progressDelayMs;  // Vorgabe aus den Einstellungen (500 ms, seit 0.15.0 einstellbar)
    bool shown = false;
    std::chrono::steady_clock::time_point start{}, lastDraw{};
    std::string cancelLabel = i18n::text("cancel");  // in der Sprache der Plugin-Fenster

    void begin(const json::Value* opt) {
        *this = Run{};
        active = true;
        total = 0;
        const std::string t = biz::jstr(opt, "total");
        if (!t.empty()) total = std::max(0LL, std::atoll(t.c_str()));
        const std::string d = biz::jstr(opt, "delayMs");
        if (!d.empty()) delayMs = std::max(0, std::atoi(d.c_str()));
        if (opt && opt->get("cancel")) cancelLabel = biz::jstr(opt, "cancel");
        start = lastDraw = std::chrono::steady_clock::now();
    }
    double elapsed_s() const {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
    double percent() const {
        if (total <= 0) return -1;
        const double p = 100.0 * static_cast<double>(current) / static_cast<double>(total);
        return p > 100 ? 100 : p;
    }
    // Text unter dem Balken: "12 von 250 · noch etwa 2 Min."
    std::string status_text() const {
        std::string s = std::to_string(current);
        if (total > 0) s += " von " + std::to_string(total);
        const double el = elapsed_s();
        if (total > 0 && current > 0 && current < total && el >= 2) {
            const double rest = el / static_cast<double>(current) * static_cast<double>(total - current);
            char b[48];
            if (rest < 60) std::snprintf(b, sizeof b, " · noch etwa %d Sek.", static_cast<int>(rest + 0.5) < 5 ? 5 : (static_cast<int>(rest + 4.5) / 5) * 5);
            else if (rest < 3600) std::snprintf(b, sizeof b, " · noch etwa %d Min.", static_cast<int>(rest / 60 + 0.5));
            else std::snprintf(b, sizeof b, " · noch etwa %d Std. %d Min.", static_cast<int>(rest / 3600), static_cast<int>(rest / 60) % 60);
            s += b;
        }
        return s;
    }
    // Soll jetzt (neu) gezeichnet werden? Erst nach delayMs, dann höchstens alle 50 ms.
    bool due_draw(bool force) {
        const auto now = std::chrono::steady_clock::now();
        if (!shown) {
            if (!force && std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count() < delayMs) return false;
            lastDraw = now;
            return true;
        }
        if (!force && std::chrono::duration_cast<std::chrono::milliseconds>(now - lastDraw).count() < 50) return false;
        lastDraw = now;
        return true;
    }
};

inline Run& run() {
    static Run r;
    return r;
}

}  // namespace gfm::progress
