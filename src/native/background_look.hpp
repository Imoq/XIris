#pragma once
#include "look_settings.hpp"

namespace xi12::native {
// Apply the automatic Look pause to the next picture only. Always start
// from today's settings, including changes made while the game was behind.
struct BackgroundLook {
    bool paused = false;
    bool choose(LookOptions &next, bool behind, bool compatible) {
        const bool previous = paused;
        paused = next.look && next.render_background && behind && compatible &&
                 !next.hdr && !next.framegen && !next.view && !next.ao_view && !next.traced_view &&
                 !next.lamps_balls && !next.lamps_heat && !next.material_check && next.scenery_paint;
        if (paused) next.look = 0;
        return previous != paused;
    }
};
}
