#pragma once
// Private experiment, 2026-12-21. Inspired by AlgarDude's FrameTamer (separate update
// and redraw rates). This pacer predates the client-side port in 03. See docs/BACKGROUND-048.md.
#include <cstdint>

namespace xi12::native {
// One instance per D3D device. No wait here: the existing GameTime remains the only pacer.
// Inputs are monotonic wall milliseconds, not game ticks (which can be sped up in events).
struct BackgroundPacer {
    uint64_t last = 0, due = 0, since = 0;
    uint32_t player = 0;
    int zone = 0;
    bool active = false;
    // Only the opted-in session has an independent identity and scene audit.
    bool audited = false;

    bool continuous(uint64_t now, uint32_t who, int where) const {
        return who != 0 && where > 0 && who == player && where == zone &&
               now >= last && (audited || now - last < 350);
    }

    // A preview before processing the final world image. This never commits a deadline.
    bool holding(uint64_t now, uint32_t who, int where) const {
        return active && continuous(now, who, where) && now < due;
    }

    // A late fallback presented an unassisted picture. Force the next update through
    // both full passes, retaining the update rate if the window is still eligible.
    void request_full(uint64_t now) {
        if (active) due = now;
    }

    void reset() {
        last = due = since = 0;
        player = 0;
        zone = 0;
        active = audited = false;
    }

    // The manual session has already verified at least five full draws
    // over >=500 ms. Start a fresh cadence, never reuse an audit image.
    void after_audit(uint64_t now, uint32_t who, int where) {
        reset();
        if (!who || where <= 0) return;
        player = who;
        zone = where;
        last = since = now;
        active = audited = true;
        // due=0 forces the next advance to draw and anchor its own deadline.
    }

    // Once per Present. True means submit and retire this update, keeping the last
    // desktop picture. Audited sessions follow the redraw deadline across stalls.
    bool advance(uint64_t now, uint32_t who, int where, bool allowed) {
        if (!allowed || who == 0 || where <= 0) {
            reset();
            return false;
        }
        if (!continuous(now, who, where)) {
            reset();
            player = who;
            zone = where;
            since = now;
        }
        last = now;
        if (!active) {
            if (now - since < 500) return false;
            active = true;
            due = now + 1000;
            return false;
        }
        if (!due) {
            due = now + 1000;
            return false;
        }
        if (now < due) return true;
        // Stay on the original wall-clock grid even at 14.99 Hz. Never burst to catch up.
        due = now - due < 350 ? due + 1000 : now + 1000;
        return false;
    }
};
}
