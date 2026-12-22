#pragma once
#include <cstdint>
namespace xi12::native {
// Single-shot ABA trial. Only an explicit start in the session-specific folder
// can leave Audit. Any interruption invalidates the series, even during warmup.
struct BackgroundComparison {
    enum Stage { Waiting, Audit1, Depth, Audit2, Done, Aborted } stage = Waiting;
    uint64_t last = 0, start = 0, epoch = 0;
    uint32_t player = 0;
    int zone = 0;
    bool running() const { return stage == Audit1 || stage == Depth || stage == Audit2; }
    // Keep both the background update rate and sleep policy identical in
    // all three phases. Foreground priority is resolved by FrameLimit.
    template<class Limit> void match_cadence(Limit &limit, bool early) const {
        if (early && running()) {
            limit.background=30u;
            limit.background_sleep=true;
        }
    }
    const char *name() const {
        switch(stage) {
        case Audit1: return "audit1";
        case Depth: return "depth";
        case Audit2: return "audit2";
        case Done: return "done";
        case Aborted: return "aborted";
        default: return "waiting";
        }
    }
    bool cancel() {
        if (!running()) return false;
        stage = Aborted;
        return true;
    }
    // Return true only on the boundary following a completed update.
    bool update(uint64_t now, bool trigger, bool ok, uint32_t who, int where, uint64_t scene) {
        if (stage == Waiting) {
            if (!trigger) return false;
            if (!ok || !who || where <= 0) { stage = Aborted; return true; }
            last = start = now;
            player = who;
            zone = where;
            epoch = scene;
            stage = Audit1;
            return true;
        }
        if (!running()) return false;
        if (!ok || player != who || zone != where || scene != epoch || now < last || now - last >= 350)
            return cancel();
        last = now;
        if (now - start < 60000) return false;
        start = now;
        stage = stage == Audit1 ? Depth : stage == Depth ? Audit2 : Done;
        return true;
    }
};
}
