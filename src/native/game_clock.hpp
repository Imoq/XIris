#pragma once
// The game's clock as XIris keeps it (game_time.cpp), without Windows: the frame limit's rate and the tick each frame gets.
// Offline test: tests/game-time-test.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace xi12::native {
// Decide once before the next game update. Carry fractional intervals across updates,
// but discard missed pictures after a stall. A change of cap draws immediately.
struct RenderClock {
    uint32_t rate = 0;
    double phase = 0;
    bool was_in_front = true;
    bool due(uint32_t fps, double seconds, bool in_front = true) {
        const bool regained = in_front && !was_in_front;
        was_in_front = in_front;
        if (!fps || fps != rate || regained) {
            rate = fps;
            phase = 0;
            return true;
        }
        phase += seconds * fps;
        if (phase < 1 - 1e-7) return false;
        phase -= std::floor(phase + 1e-7);
        return true;
    }
    void reset() { phase = 0; }
};

// The frame limit as the settings and the moment give it.
struct FrameLimit {
    uint32_t setting = 1;      // native.fps_limit: 0 off, 1 the screen, 20 to 1000 that rate
    uint32_t background = 0;   // native.fps_background: 0 as in front, else that rate behind other windows (at most the limit)
    bool vsync = false, vr = false, in_world = false, in_front = true;
    uint32_t refresh = 0;      // the screen's refresh rate, Hz (0: unknown)
    // Frame generation: the frames that reach the screen for each the game draws (2 at 2x). The limit counts what is shown, so
    // the game is held at the rate / shown; with no limit set, at the screen's (made frames past it would never be seen).
    uint32_t shown = 1;
    uint32_t render_front = 0, render_background = 0;
    uint32_t render_rate() const {
        return !in_world || vr || shown > 1 ? 0 : in_front ? render_front : render_background;
    }
    // Game updates per second; 0: no wait of ours.
    double per_second() const {
        double rate = setting >= 20 ? double((std::min)(setting, 1000u)) : 0;
        // The screen: vsync holds it by itself, and in the headset the headset program does; else a little under the refresh
        // (NVIDIA's rule for G-Sync, refresh - refresh^2/3600: 157 at 165 Hz), so every frame stays in the range the screen follows.
        if ((setting == 1 || (shown > 1 && !rate)) && !vsync && !vr && refresh) rate = refresh - refresh * double(refresh) / 3600;
        // Frame generation on vblanks: the game held at the screen's own rate over the frames shown, so its frames never queue
        // up behind the screen (a frame waiting there is a frame of delay); a hair fast, a made frame is dropped now and then.
        if (shown > 1 && vsync && !vr && refresh && (setting == 1 || !rate)) rate = refresh;
        // Skipped pictures have no blocking Present to pace the game under V-Sync.
        if (render_rate() && vsync && refresh) rate = rate ? (std::min)(rate, double(refresh)) : refresh;
        if (!in_front && background) rate = rate ? (std::min)(rate, double(background)) : background;
        // Out of the world (title, character select, between zones) the game counts its waits for the servers in frames
        // (VanaCore: unlocked, FFXI-3001 three or four seconds after the map server's first packet). The timeout is kept to
        // the clock now (WaitClock); never unlimited there all the same.
        if (!in_world) rate = rate ? (std::min)(rate, 1000.0) : 1000.0;
        return shown > 1 ? rate / shown : rate;
    }
};

// The tick (the 60ths of a second a frame stands for) every reader of the game's tick gets: whole 60ths, the rest carried to the
// next frame, so the game moves at its own speed at any frame rate. The step behind it is the last four frames' mean on the wall
// clock, each at most 20 60ths (a longer stall is let go, as the game itself does): TrueFPS's. A long frame is spread over the
// four after it and counted once (a repayment on top of the mean paid it twice: the world lagged, rushed, then slowed).
struct GameStep {
    double recent[4] = {}, carry = 0, smooth = 0;   // smooth: this frame's step in 60ths, fractions kept
    double carry_before = 0;                        // the carry owed before this frame's whole 60ths
    double real = 0;                                // the step before a cutscene's speed-up
    unsigned count = 0;
    // `speed`: a cutscene played faster (1 normal): the step times it, the wall clock's account kept without it.
    double next(double seconds, double speed = 1) {
        recent[count++ % 4] = (std::min)((std::max)(0.0, seconds * 60), 20.0);
        const unsigned n = (std::min)(count, 4u);
        real = 0;
        for (unsigned i = 0; i < n; ++i) real += recent[i];
        real /= n;
        smooth = real * (std::max)(1.0, speed);
        carry_before = carry;
        const double whole = std::floor(carry + smooth + 1e-9);
        carry += smooth - whole;
        return whole;
    }
};

// The game's waits counted in drawn frames, kept to the wall clock (game_waits.cpp; TrueFPS's watchdog.h and caret.h, MIT).
// A countdown the game lowers once a drawn frame, held to `per_second` of wall time: only ever held up, never lowered, and a
// value that went up is a new start.
struct PacedCountdown {
    int32_t last = 0, start = 0;
    double elapsed = 0;
    bool active = false;
    // True with `write` the value to put back.
    bool next(int32_t value, double seconds, double per_second, int32_t &write) {
        if (value <= 0) { active = false; last = value; return false; }
        if (!active || value > last) { active = true; start = value; elapsed = 0; last = value; return false; }
        elapsed += (std::max)(0.0, seconds);
        const double allowed = std::ceil(double(start) - elapsed * per_second - 1e-9);   // a clock exactly on a count is that count
        if (allowed >= 1 && double(value) < allowed) { write = last = int32_t(allowed); return true; }
        last = value;
        return false;
    }
};
// The connection timeout: the client adds one to its counter a poll (about two a drawn frame) while it waits for the server
// and gives up at its limit (FFXI-3001, 3600: two minutes at 30 polls a second). Held to `per_second` polls of wall time from
// the wait's start; a wait ends when the counter drops or stands still for half a second; once the wall clock reaches the
// limit too the client's own expiry applies.
struct WaitClock {
    bool started = false, waiting = false;
    uint32_t seen = 0, base = 0;
    double waited = 0, idle = 0, longest = 0;
    bool next(uint32_t counter, double seconds, uint32_t limit, uint32_t &write, double per_second = 30) {
        const double dt = (std::max)(0.0, seconds);
        if (!started) { started = true; seen = counter; return false; }   // what an earlier login left
        if (counter < seen) { waiting = false; waited = idle = 0; seen = counter; return false; }
        if (counter == seen) {
            if (waiting) {
                waited += dt; idle += dt;
                longest = (std::max)(longest, waited);
                if (idle >= 0.5) { waiting = false; waited = idle = 0; }
            }
            return false;
        }
        if (!waiting) { waiting = true; base = counter; waited = 0; }
        idle = 0;
        waited += dt;
        longest = (std::max)(longest, waited);
        const double allowed = double(base) + waited * per_second;
        if (allowed >= double(limit) || counter <= uint32_t(allowed)) { seen = counter; return false; }
        write = seen = uint32_t(allowed);
        return true;
    }
};
// A blink cycle the game moves on once a drawn frame (the chat caret's 26, the menu cursors' 24), moved on by native frames
// (30 a second) instead, from where the game had it.
struct PhaseClock {
    double carry = 0;
    int phase = 0;
    bool started = false;
    int next(int64_t counter, double native_frames, int period) {
        if (!started) { started = true; phase = counter >= 0 && counter < period ? int(counter) : 0; carry = 0; return phase; }
        carry += (std::max)(0.0, native_frames);
        const double whole = std::floor(carry + 1e-9);
        carry = (std::max)(0.0, carry - whole);
        phase = int((uint64_t(phase) + uint64_t(whole)) % uint64_t(period));
        return phase;
    }
};
}
