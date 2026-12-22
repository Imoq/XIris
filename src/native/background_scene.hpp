#pragma once
#include <array>
#include <cstdint>

namespace xi12::native {
// Full clears can be split and interleaved. Match the two resources independently
// within one update. Identities are never dereferenced. Overflow fails closed
// for the additional untracked targets.
struct BackgroundClears {
    uint64_t frame = UINT64_MAX;
    std::array<const void *,4> colours{}, depths{};
    void remember(uint64_t current, const void *resource, bool colour) {
        if (!resource) return;
        if (frame != current) { *this = {}; frame = current; }
        auto &slots = colour ? colours : depths;
        for (auto &slot : slots) {
            if (slot == resource) return;
            if (!slot) { slot = resource; return; }
        }
    }
    bool seen(uint64_t current, const void *resource, bool colour) const {
        if (frame != current || !resource) return false;
        const auto &slots = colour ? colours : depths;
        for (const auto *slot : slots) if (slot == resource) return true;
        return false;
    }
};

// Prototype 02. A single snapshot of scenery colour, before actors and UI.
// Never reuse depth. A reset or missed update breaks the chain.
struct BackgroundScenePolicy {
    uint64_t epoch = 0, version = 0, captured = 0, last_frame = 0;
    uint32_t player = 0;
    int zone = 0;
    bool valid = false;
    bool replay = false;
    bool admitted = false;
    bool failed = false;

    void forget() {
        valid = false;
        admitted = false;
        replay = false;
    }

    bool begin(uint64_t frame, uint64_t now, uint32_t who, int where,
               uint64_t scene, uint64_t surfaces, bool permitted, bool holding) {
        admitted = permitted && !failed && who != 0 && where > 0;
        replay = admitted && holding && valid && last_frame + 1 == frame &&
                 player == who && zone == where && epoch == scene && version == surfaces &&
                 now >= captured && now - captured < 1000;
        if (!replay) valid = false;
        last_frame = frame;
        player = who;
        zone = where;
        epoch = scene;
        version = surfaces;
        return replay;
    }

    void finish(uint64_t now, bool complete, bool saved, bool useful, bool hard_error) {
        if (hard_error || (replay && !useful)) failed = true;
        if (!admitted || failed || !complete || (!replay && !saved)) {
            admitted = false;
            valid = false;
            return;
        }
        if (!replay) captured = now;
        valid = true;
    }

    // Even on a late focus change, never send an old-colour composite to DXGI.
    bool retain(bool scheduled_hold) const {
        return replay || scheduled_hold;
    }
};

// Protect against a frame that always changes targets or asset versions:
// 15 updates made entirely of full draws are not a viable trial. This
// guard measures reuse coverage, not the cost of a draw.
struct BackgroundWatch {
    unsigned seen = 0, reduced = 0;
    bool trip(bool active, bool useful) {
        if (!active) {
            seen = reduced = 0;
            return false;
        }
        ++seen;
        if (useful) ++reduced;
        if (seen < 30) return false;
        bool low = reduced < 20;
        seen = reduced = 0;
        return low;
    }
};

// Selection runs every frame. Only the main scenery render receives this record.
struct BackgroundDraw {
    bool replay = false;
    unsigned full = 0, candidates = 0, depth = 0, omitted = 0, fallback = 0;
    // 0 = native path. 1 = write fresh geometry depth. 2 = no depth writes,
    // so the prior blended colour already in the snapshot is sufficient.
    int classify(bool compatible, int alpha, bool blend, bool transport, bool water) const {
        if (!compatible || transport || water || (alpha != 0 && alpha != 2)) return 0;
        return blend ? 2 : 1;
    }
};
}
