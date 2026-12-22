#pragma once
#include "game_clock.hpp"

namespace xi12::native {
// Owned by the device across Reset. Count wall time from its first pilot
// Present, including time in front and time minimised. A lost player during
// zoning, logout or a second character selection must never reopen this gate.
struct BackgroundStartup {
    static constexpr std::uint64_t timeout_ms = 90000;

    bool active() const { return active_; }
    bool done() const { return done_; }

    // The caller supplies the current window state. GameTime samples focus
    // again before waiting. Change only this frame's background ceiling.
    bool apply(FrameLimit &limit, std::uint64_t now, bool has_player,
               bool behind, bool eligible) {
        if (done_) return false;
        if (!started_) {
            started_ = true;
            start_ = last_ = now;
        }
        if (has_player || limit.in_world || limit.background_sleep ||
            now < last_ || now - start_ >= timeout_ms) {
            done_ = true;
            active_ = false;
            return false;
        }
        last_ = now;
        active_ = eligible && behind && !limit.vr && limit.shown == 1 &&
                  limit.setting == 60 && limit.background == 5;
        if (active_) limit.background = limit.setting;
        return active_;
    }

private:
    std::uint64_t start_ = 0, last_ = 0;
    bool started_ = false, done_ = false, active_ = false;
};
}
