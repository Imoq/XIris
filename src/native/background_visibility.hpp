#pragma once
#include <cstdint>

namespace xi12::native {
// Private pilot. A single full draw seeds the intervening updates. The normal
// XIris copies and fences never see the provisional answers. Four ways per
// bucket bound both query time and storage, even with many new objects.
struct BackgroundVisibility {
    struct Object {
        uint32_t caller, self, server;
        bool same(Object b) const {
            return caller == b.caller && self == b.self && server == b.server;
        }
    };
    struct Sample { Object object; uint32_t answer, generation; };
    struct Answer { uint32_t value; bool reused; };
    static constexpr unsigned buckets = 512, ways = 4;
    Sample samples[buckets][ways]{};
    uint32_t generation = 0;
    uint64_t started = 0;
    bool enabled = false, collecting = false;

    static unsigned bucket(Object o) {
        // Use the high bits of the product. Pointers are typically aligned.
        return ((o.self ^ o.caller) * 2654435769u) >> 23;
    }
    void reset() { enabled = collecting = false; }
    void begin(uint64_t now) {
        if (++generation == 0) {
            for (auto &row : samples) for (auto &s : row) s.generation = 0;
            generation = 1;
        }
        started = now;
        enabled = collecting = true;
    }
    void finish() { collecting = false; }
    void remember(Object o, uint32_t value) {
        if (!collecting || !o.caller || !o.self || value > 256) return;
        for (auto &s : samples[bucket(o)]) {
            if (s.generation != generation || (s.object.caller == o.caller && s.object.self == o.self)) {
                s = {o, value, generation};
                return;
            }
        }
    }
    Answer answer(Object o, uint64_t now) const {
        // One second between draws, plus a small scheduling margin. No new
        // occupant of the same character or door slot inherits its old count.
        if (enabled && !collecting && now >= started && now - started <= 1100 && o.caller && o.self)
            for (const auto &s : samples[bucket(o)])
                if (s.generation == generation && s.object.same(o)) return {s.answer, true};
        return {256, false};
    }
};
}
