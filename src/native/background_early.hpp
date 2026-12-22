#pragma once
#include "background_pacer.hpp"
#include "background_cpu.hpp"
#include "background_detail.hpp"
#include <cstdint>

namespace xi12::native {
// Called once per game cycle before the client draws. A held update must
// always end on the previous picture even if focus changes halfway through it.
struct EarlyCycle {
    uint64_t start=0;
    bool entered=false, skip=false, gate=false;
    unsigned scenes=0, enabled=0, models=0, ui=0, queries=0, reused=0, native=0, clears=0;
    unsigned checks=0, begins=0, before_device=0, alternate=0;
    unsigned first_open=0, pending=0, pre_submits=0, auto_depth=0, window_copy=0, panel_skips=0;
    int64_t scene_begin=0, scene_end=0, present_begin=0;
    bool reuse_actor_work=false;
    unsigned saved_binds=0;
    BackgroundCpu *cpu=nullptr;
    bool saw_device() const { return checks!=0 || begins!=0; }
    void observe(bool draw,bool other_path) {
        ++scenes;
        enabled+=unsigned(draw);
        before_device+=unsigned(!saw_device());
        alternate+=unsigned(other_path);
    }
};
struct EarlyPolicy {
    uint64_t complete=0;
    bool seeded=false;
    EarlyCycle frame{};
    bool recent(uint64_t now) const {
        return seeded && now>=complete && now-complete<=1100;
    }
    void start(BackgroundPacer &pacer, uint64_t now, uint32_t who, int zone, bool ok) {
        if (frame.entered) return;
        frame.entered=true;
        frame.start=now;
        frame.gate=ok;
        const bool scheduled=pacer.advance(now,who,zone,ok);
        frame.skip=scheduled && recent(now);
        if (!frame.skip) seeded=false;
    }
    bool end(uint64_t now, bool valid, bool full, BackgroundPacer *pacer=nullptr) {
        const bool audited=pacer && pacer->active && pacer->audited;
        const bool ok=frame.entered && frame.gate && valid && now>=frame.start &&
            (audited || now-frame.start<350) && frame.scenes && frame.enabled &&
            (frame.skip ? !full && recent(audited ? frame.start : now) : full);
        if (!ok) seeded=false;
        else if (!frame.skip) {
            seeded=true;
            complete=now;
            // A slow full draw already refreshed the picture. Never catch up in a burst.
            if (audited && now-frame.start>=350) pacer->due=now+1000;
        } else if (audited && !recent(now)) {
            // The frame was skipped while its source was fresh. Never publish it.
            // Expire the source, draw once next cycle and keep the update cadence.
            seeded=false;
            pacer->request_full(now);
        }
        return ok;
    }
};
}
