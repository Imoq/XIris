#pragma once
#include <cstdint>

namespace xi12::native {
// One explicit opt-in per session. Each transition applies to the NEXT cycle.
// The owner resets pacing, cached images and draw evidence at each boundary.
struct BackgroundSession {
    enum Stage { Off, Waiting, Audit1, Depth, Aborted };
    Stage stage = Off;
    std::uint32_t player = 0;
    int zone = 0;
    std::uint64_t epoch = 0;

    bool enabled() const {
        return stage == Waiting || stage == Audit1 || stage == Depth;
    }
    bool enable(std::uint32_t who) {
        if (stage != Off || !who) return false;
        player = who;
        return leave_world(Waiting);
    }
    bool disable() {
        if (!enabled()) return false;
        player = 0;
        return leave_world(Off);
    }
    bool abort() {
        if (stage == Aborted) return false;
        return leave_world(Aborted);
    }

    // Count slow cycles for comparison with 04.7. A delayed but valid cycle
    // is evidence too. The image deadline is handled separately by EarlyPolicy.
    std::uint64_t gap_ms(std::uint64_t now) const {
        if ((stage != Depth && stage != Audit1) || now < last_) return 0;
        return now - last_ >= 350 ? now - last_ : 0;
    }

    // Call once after each completed cycle. Supply the actual identity even
    // when ineligible. Zero means temporarily unknown. 'observed' certifies
    // a full draw during audit, or the expected held/full contract in Depth.
    // Return true only when the owner must handle a stage transition.
    bool update(std::uint64_t now, bool healthy, bool eligible, bool observed,
                std::uint32_t who, int where, std::uint64_t scene) {
        if (!enabled()) return false;
        if (!healthy || (who && who != player)) return abort();
        if (stage != Waiting && now < last_)
            return stage == Depth ? abort() : leave_world(Waiting);
        if (!eligible || !who || where <= 0) return leave_world(Waiting);
        if (stage == Waiting) {
            zone = where;
            epoch = scene;
            start_ = last_ = now;
            stage = Audit1;
            return true; // The preceding cycle was outside this audit.
        }
        if (zone != where || epoch != scene || !observed) return leave_world(Waiting);
        last_ = now;
        if (stage == Depth) return false;
        if (complete_ < 5) ++complete_;
        if (complete_ < 5 || now - start_ < 500) return false;
        stage = Depth;
        return true;
    }

private:
    std::uint64_t start_ = 0, last_ = 0;
    unsigned complete_ = 0;
    bool leave_world(Stage next) {
        const bool changed = stage != next;
        stage = next;
        zone = 0;
        epoch = start_ = last_ = 0;
        complete_ = 0;
        return changed;
    }
};
}
