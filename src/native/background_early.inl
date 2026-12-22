// Per-device state for the private comparison and the opt-in manual session.
bool early_requested_=false;
EarlyPolicy early_{};
BackgroundClearProof window_clear_{};
Microsoft::WRL::ComPtr<ID3D12Resource> held_window_,held_depth_;
struct WindowClearCounts {
    unsigned total=0, recorded=0, reused=0, state=0, surface=0, rect=0, flags=0, changed=0, other=0;
} window_clears_;
void forget_window_clear() {
    window_clear_.invalidate();
    held_window_.Reset();
    held_depth_.Reset();
}
struct EarlyAudit {
    unsigned eligible=0, armed=0, scene=0, enabled=0, alternate=0, before_device=0, check=0, begin=0;
    void sample(const EarlyCycle &f) {
        ++eligible;
        armed+=unsigned(f.entered);
        scene+=unsigned(f.scenes!=0);
        enabled+=unsigned(f.entered && f.scenes && f.enabled);
        alternate+=unsigned(f.alternate!=0);
        before_device+=unsigned(f.before_device!=0);
        check+=unsigned(f.checks!=0);
        begin+=unsigned(f.begins!=0);
    }
    void report() const {
        log("native: early audit eligible=%u armed=%u scene=%u enabled=%u other_path=%u before_device=%u check=%u begin=%u",
            eligible,armed,scene,enabled,alternate,before_device,check,begin);
    }
} early_audit_;
bool early_phase() const {
    return early_requested_ && comparison_.stage==BackgroundComparison::Depth;
}
void early_close() {
    detail_release();
    if (early_cycle==&early_.frame) early_cycle=nullptr;
    early_={};
    forget_window_clear();
    background_visibility_reset(this);
}
bool early_same_world(BackgroundWindow &out, BackgroundCounts *stats, bool fresh) {
    return background_window(out,stats,fresh) && background_plain() &&
        !independent_view_target_ && !recording_ && !motion_stats_open_ &&
        scenery_ && scenery_->enabled && scenery_->registry.epoch==comparison_.epoch &&
        out.who==comparison_.player && out.zone==comparison_.zone &&
        early_client::intact(this) && background_visibility_ready(this);
}
// Observe from one completed Present to the next, after the clock wait.
// Count the device check and BeginScene independently to measure ordering.
void early_start() {
    if (early_client::local_device!=this || early_cycle || !early_requested_ ||
        !comparison_.running() || early_.frame.entered) return;
    auto &f=early_.frame;
    if (!early_phase()) {
        f.entered=true;
        early_cycle=&f;   // count only, to verify the draw body on real full frames
        return;
    }
    BackgroundWindow window;
    const bool ok=early_same_world(window,nullptr,false);
    early_.start(background_pacer_,GetTickCount64(),window.who,window.zone,ok);
    if (!ok) { background_visibility_reset(this); return; }
    if (!f.skip) {
        forget_window_clear();
        background_visibility_begin(this);
    }
    early_cycle=&f;
}
bool early_hold(bool special) {
    auto &counts=background_counts_;
    auto &f=early_.frame;
    BackgroundWindow window;
    const bool hidden=f.skip;
    const bool ok=early_same_world(window,&counts,!hidden) && !special &&
        early_cycle==&f && !background_draw_.fallback && !background_scene_.failed;
    background_matching_=window.who!=0;
    const bool full=background_probe_ && background_eligible_ &&
        window.who==background_scene_.player && window.zone==background_scene_.zone &&
        background_scene_.epoch==comparison_.epoch;
    background_eligible_=early_.end(GetTickCount64(),ok,full,&background_pacer_);
    if (!background_eligible_) {
        log("native: early stop entered=%u gate=%u world=%u hidden=%u full=%u scenes=%u enabled=%u",
            unsigned(f.entered),unsigned(f.gate),unsigned(ok),unsigned(hidden),unsigned(full),f.scenes,f.enabled);
        background_pacer_.reset();
        background_visibility_reset(this);
        ++counts.fallback;
    }
    if (hidden) ++counts.held;
    else ++counts.shown;
    // Once ANY drawing was suppressed the output is never safe to show.
    // Keep the last image and let the very next cycle draw normally on exit.
    return hidden;
}
bool early_target() {
    if (early_cycle!=&early_.frame || !early_.frame.skip || !rt_ || !rt_->img ||
        independent_view_target_ || recording_ || rt_->subresource()) return false;
    const auto *image=rt_->img;
    return (backbuffer_ && image==backbuffer_->img) ||
        (image->res && image->res==background_source_);
}
// Binding and inspecting a surface do not change it. Actual writes
// (including copies and depth binds) end the proof. Never cache a
// lockable image, a texture surface, a scaled target or a second rect.
bool window_clear_key(BackgroundWindowClear &key,bool retained,DWORD flags,D3DCOLOR color,
                      float z,DWORD stencil,const std::vector<D3D12_RECT> &region) {
    if (!early_.frame.skip || rt_!=backbuffer_) return false;
    auto &c=window_clears_;
    ++c.total;
    if (!retained || framegen_layers_live_ || !ds_ || !ds_->img || ds_->subresource()) {
        ++c.state; return false;
    }
    const auto *bb=rt_->img, *depth=ds_->img;
    if (!ds_->owns || !rt_->owns || !depth->ds || !depth->res || !bb->res ||
        depth->format!=D3DFMT_D24S8 ||
        bb->lockable || depth->lockable || bb->any_dirty || depth->any_dirty ||
        bb->res_w || bb->res_h || depth->res_w || depth->res_h ||
        bb->levels!=1 || depth->levels!=1 || bb->faces!=1 || depth->faces!=1) {
        ++c.surface; return false;
    }
    if (region.size()!=1) { ++c.rect; return false; }
    const auto &r=region.front();
    if (r.right>LONG(bb->width) || r.bottom>LONG(bb->height) ||
        r.right>LONG(depth->width) || r.bottom>LONG(depth->height)) { ++c.rect; return false; }
    if (!(flags & (D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL)) ||
        (flags & ~(D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL))) { ++c.flags; return false; }
    key={unsigned(flags),unsigned((flags & D3DCLEAR_TARGET) ? color : 0u),
         unsigned((flags & D3DCLEAR_STENCIL) ? stencil & 255u : 0u),(flags & D3DCLEAR_ZBUFFER) ? z : 0.f,
         int(r.left),int(r.top),int(r.right),int(r.bottom)};
    if (!key.valid()) { ++c.flags; return false; }
    return true;
}
bool early_native_draw() {
    if (!early_target()) return false;
    detail_hit(BackgroundDetail::Draw);
    ++early_.frame.native;
    return true;
}
