// One device, one character, one explicitly requested comparison.
// No marker is interpreted as a command line or read as data.
BackgroundComparison comparison_;
bool comparison_enabled_ = false;
std::wstring comparison_marker_;
uint64_t comparison_poll_ = 0;

BackgroundDetail pilot_detail_;
BackgroundDetail::Sample *held_state_sample() {
    return detail_active==&pilot_detail_.sample && early_cycle==&early_.frame && early_.frame.skip
        ? detail_active : nullptr;
}
void detail_release() {
    if (detail_active==&pilot_detail_.sample) detail_active=nullptr;
    if (scenery_) scenery_->registry.reuse_actor_work=false;
}
void detail_begin() {
    auto &f=early_.frame;
    if (!early_phase() || early_cycle!=&f || !f.skip || !scenery_) return;
    auto &r=scenery_->registry;
    auto &s=pilot_detail_.sample;
    s={};
    // Use one treatment throughout 30/1. Retain the activity counters
    // but omit the high-frequency timestamp probes from the paired trial.
    s.bin=0;
    s.counts_only=true;
    f.reuse_actor_work=true;
    r.trial_hits=r.trial_misses=r.trial_loops=0;
    r.reuse_actor_work=f.reuse_actor_work;
    detail_active=&s;
}
void detail_finish(BackgroundCpu *cpu) {
    if (detail_active!=&pilot_detail_.sample) return;
    if (cpu && scenery_) {
        const auto &r=scenery_->registry;
        pilot_detail_.add(*cpu,early_.frame.saved_binds,r.trial_hits,r.trial_misses,r.trial_loops,GetCurrentThreadId());
    }
    detail_release();
}
void detail_report() {
    const auto &b=pilot_detail_.per[0];
    if (b.n || b.bad)
        log("native: background cpu treatment n=%u rejected=%u all=%u dense=%u dense_applied=%u hits=%u binds=%u loops=%u",
            b.n,b.bad,b.all,b.dense,b.dense_applied,b.hits,b.binds,b.saved_loops);
    if (b.n || b.bad)
        log("native: background cpu replay applied=%u reused=%llu built=%llu entries=%llu empty=%llu missed=%llu",
            b.applied,b.replayed,b.builds,b.entries,b.empty,b.missed);
    pilot_detail_={};
}
BackgroundCpu cpu_frame_;
BackgroundCpu::Sum cpu_hidden_,cpu_shown_;
const char *cpu_phase_=nullptr;
void cpu_report(BackgroundCpu::Sum &s,const char *group) {
    if (cpu_phase_ && (s.n || s.rejected)) {
        const auto *v=s.segments;
        log("native: background cpu phase=%s group=%s n=%u rejected=%u ticks_n=%u cpu100ns=%llu "
            "timer=%u failed=%u early=%u gate=%llu game=%llu pre_scene=%llu scene=%llu post_scene=%llu "
            "present=%llu tail=%llu clock=%llu wait=%llu resume=%llu",
            cpu_phase_,group,s.n,s.rejected,s.ticks_n,s.cpu_ticks,s.timers,s.failures,s.early_wakes,
            v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9]);
    }
    s={};
}
void comparison_boundary() {
    LARGE_INTEGER now{}, freq{};
    if (!QueryPerformanceFrequency(&freq) || !QueryPerformanceCounter(&now) || freq.QuadPart <= 0)
        comparison_.cancel();
    if (early_requested_) {
        early_close();
        if (early_phase()) early_audit_.report();
        if (early_phase() && (early_audit_.enabled<5 || early_audit_.enabled!=early_audit_.eligible)) {
            log("native: early trial refused, incomplete full cycles (%u of %u)",early_audit_.enabled,early_audit_.eligible);
            comparison_.cancel();
        }
        if (!comparison_.running()) early_client::release(this);
    }
    if (early_requested_) {
        if (cpu_hidden_.n || cpu_hidden_.rejected) detail_report();
        cpu_report(cpu_hidden_,"held");
        cpu_report(cpu_shown_,"shown");
        cpu_phase_=comparison_.running() ? (early_phase() ? "early" : comparison_.name()) : nullptr;
        if (cpu_phase_) log("native: background cpu thread=%lu phase=%s",GetCurrentThreadId(),cpu_phase_);
    }
    background_depth_ = !early_requested_ && comparison_.stage == BackgroundComparison::Depth;
    background_audit_ = !background_depth_;
    background_pacer_.reset();
    background_sample_ = {};
    background_watch_ = {};
    background_scene_.forget();
    // Actual destruction uses the existing deferred release in background_finish.
    log("native: background comparison phase=%s qpc=%lld frequency=%lld pid=%lu",
        early_phase() ? "early" : comparison_.name(), now.QuadPart, freq.QuadPart, GetCurrentProcessId());
}
void comparison_tick() {
    if (!comparison_enabled_ || !background_profiler_owned_) return;
    bool trigger = false;
    const auto now = GetTickCount64();
    if (comparison_.stage == BackgroundComparison::Waiting) {
        if (comparison_marker_.empty() || now < comparison_poll_) return;
        comparison_poll_ = now + 500;
        const auto attr = GetFileAttributesW(comparison_marker_.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return;
        trigger = true;
    } else if (!comparison_.running()) return;
    bool ok = background_matching_ && background_eligible_ && !background_scene_.failed &&
        (background_probe_ || (early_phase() && early_.frame.skip)) && !background_draw_.fallback && r_.frame_times;
    if (early_requested_ && ok) {
        if (trigger) {
            ok=background_visibility_ready(this) && early_client::attach(this);
            log("native: early comparison 30/1, four draw observers %s",ok?"ready":"unavailable");
        } else if (!early_phase()) {
            // During the trial early_hold has just revalidated both at Present.
            // The audit controls never call early_hold, so still check here.
            ok=early_client::intact(this) && background_visibility_ready(this);
        }
    }
    if (comparison_.update(now, trigger, ok, background_scene_.player, background_scene_.zone, background_scene_.epoch))
        comparison_boundary();
}
