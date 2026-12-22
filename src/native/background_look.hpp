#pragma once
#include "look_settings.hpp"

namespace xi12::native {
// Only change the local copy that look_frame_end prepares for the NEXT frame.
// In particular, never synthesize a panel command, rewrite a profile, or
// restore a stale snapshot if the player changed a setting while behind.
struct BackgroundLook {
    bool paused = false;
    bool choose(LookOptions &next, bool behind, bool session_matches) {
        const bool previous = paused;
        paused = next.look && behind && session_matches && !next.hdr && !next.framegen &&
            !next.view && next.fps_limit == 60 && next.fps_background == 5;
        if (paused) next.look = 0;
        return previous != paused;
    }
    bool plain(bool requested, bool effective) const {
        return !effective && (!requested || paused);
    }
};
}
