// Optional session control. Only the private, unprofiled per-character
// installation can expose this. A tick never changes an already held image.
bool manual_available_=false, manual_attached_=false;
BackgroundSession manual_{};
BackgroundLook manual_look_{};
bool background_plain() const {
    return manual_look_.plain(look_.look,look_used_.look);
}
uint64_t manual_since_=0;
unsigned manual_shown_=0,manual_held_=0;
void manual_report(uint64_t now) {
    if (manual_since_ && now>manual_since_ && (manual_shown_ || manual_held_))
        log("native: session interval ms=%llu updates=%u shown=%u held=%u",now-manual_since_,
            manual_shown_+manual_held_,manual_shown_,manual_held_);
    manual_since_=now;
    manual_shown_=manual_held_=0;
}
void manual_boundary(uint64_t now) {
    using M=BackgroundSession;
    if (comparison_.stage==BackgroundComparison::Depth) manual_report(now);
    const bool audited=comparison_.stage==BackgroundComparison::Audit1 && manual_.stage==M::Depth;
    early_close();
    background_pacer_.reset();
    if (audited) background_pacer_.after_audit(now,manual_.player,manual_.zone);
    background_sample_={};
    background_watch_={};
    background_scene_.forget();
    background_lean_frame_=false;
    early_audit_={};
    comparison_={};
    comparison_.stage=manual_.stage==M::Depth ? BackgroundComparison::Depth :
        manual_.stage==M::Audit1 ? BackgroundComparison::Audit1 : BackgroundComparison::Waiting;
    comparison_.player=manual_.player;
    comparison_.zone=manual_.zone;
    comparison_.epoch=manual_.epoch;
    comparison_.start=comparison_.last=now;
    manual_since_=now;
    manual_shown_=manual_held_=0;
    if (!manual_.enabled()) {
        background_character_.clear();
        background_counts_={};
        early_requested_=false;
    }
    if (manual_.stage==M::Aborted) {
        if (manual_attached_) early_client::release(this);
        manual_attached_=manual_available_=false;
        xi12::panel::background_trial_available(false);
    }
    const char *name=manual_.stage==M::Depth ? "active" : manual_.stage==M::Waiting ? "waiting" :
        manual_.stage==M::Audit1 ? "audit" : manual_.stage==M::Off ? "off" : "aborted";
    log("native: session state=%s pid=%lu",name,GetCurrentProcessId());
}
void manual_reset() {
    if (!manual_available_ || (!manual_.enabled() && !manual_attached_)) return;
    if (manual_.abort()) manual_boundary(GetTickCount64());
}
void manual_tick(bool held) {
    const bool requested=xi12::panel::background_trial_enabled();
    if (!requested && !manual_.enabled()) return;
    const auto now=GetTickCount64();
    char name[29]{};
    const auto who=environment_installed_ ? environment_.local_name(name) : 0u;
    // Once armed, a different identity must never inherit a prior character's state.
    if (manual_.enabled() && who && (who!=manual_.player || (name[0] && background_character_!=name))) {
        if (manual_.abort()) manual_boundary(now);
        return;
    }
    if (!requested) {
        if (manual_.disable()) manual_boundary(now);
        return;
    }
    if (!manual_.enabled()) {
        if (who && xi12::background_allowed(name) && xi12::panel::background_trial_matches(name) &&
            manual_.enable(who)) {
            background_character_=name;
            manual_boundary(now);
        }
        return;
    }
    const auto &f=early_.frame;
    const bool active=manual_.stage==BackgroundSession::Depth;
    if (active) {
        if (held) ++manual_held_; else ++manual_shown_;
        if (now>=manual_since_+10000) manual_report(now);
    }
    const bool eligible=who && name[0] && xi12::panel::background_trial_matches(name) && !motion_stats_open_ && background_matching_ && background_eligible_ &&
        (background_probe_ || (active && f.skip)) && !background_draw_.fallback &&
        !background_scene_.failed && !recording_ && !independent_view_target_ &&
        background_plain() && scenery_ && scenery_->enabled;
    bool healthy=!r_.lost() && !background_scene_.failed && (!manual_attached_ || early_client::intact(this));
    if (eligible && healthy) {
        healthy=background_visibility_ready(this);
        if (healthy && !manual_attached_) {
            manual_attached_=early_client::attach(this);
            healthy=manual_attached_;
        }
        early_requested_=healthy;
    }
    // A focus or menu transition pauses. Re-enter only after validating
    // a fresh series of full draws for the new zone and scene generation.
    const bool observed=f.entered && f.scenes && f.enabled && !f.before_device && f.saw_device() &&
        (active ? background_eligible_ : !held);
    const auto gap=manual_.gap_ms(now);
    const bool expired=active && held && !early_.seeded && background_eligible_;
    const bool changed=manual_.update(now,healthy,eligible,observed,who,background_scene_.zone,background_scene_.epoch);
    if (gap || expired) {
        const bool kept=manual_.stage==BackgroundSession::Depth || manual_.stage==BackgroundSession::Audit1;
        log("native: session delay ms=%llu from=%s kept=%u refresh=%u pid=%lu",
            gap,active ? "active" : "audit",unsigned(kept),unsigned(expired && kept),GetCurrentProcessId());
    }
    if (changed) manual_boundary(now);
}
