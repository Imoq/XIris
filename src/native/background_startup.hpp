#pragma once
#include "game_clock.hpp"

namespace xi12::native {
// One login window per session, shared by all profiles. Observe the
// same entity and wall clock as GameTime, even when the window is in front.
// Only the local FrameLimit changes. per_second() still caps it from above.
struct BackgroundStartup {
    static constexpr uint64_t timeout_ms = 90000;

    void apply(FrameLimit &limit, uint64_t now, bool has_player) {
        if (has_player || limit.in_world) entered_ = true;
        if (!entered_ && !expired_) {
            if (!started_) { start_ = last_ = now; started_ = true; }
            expired_ = now < last_ || now - start_ >= timeout_ms;
            last_ = now;
        }
        if (limit.in_front || limit.in_world || !limit.background || !limit.render_background ||
            limit.vr || limit.shown > 1) return;

        // RenderClock already draws every update outside the world. Let a
        // low in-world ceiling yield to loading, without restarting login.
        if (entered_) limit.background = (std::max)(limit.background, 30u);
        else if (!expired_) limit.background = (std::max)(limit.background, 60u);
    }

private:
    uint64_t start_ = 0, last_ = 0;
    bool started_ = false, expired_ = false, entered_ = false;
};
}
