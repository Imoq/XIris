// Private, per-device trial. Only the colour of the owned scenery is cached.
// The game still draws the sky first, then scene depth is built from THIS camera
// and the current poses. Actors, game updates and visibility are never replayed.
bool background_depth_ = false, background_audit_ = false, background_profile_ = false;
bool background_matching_ = false, background_profile_started_ = false;
bool background_profiler_owned_ = false;
BackgroundScenePolicy background_scene_;
BackgroundWatch background_watch_;
BackgroundDraw background_draw_;
Image background_colour_;
BackgroundClears background_clear_;
bool background_eligible_ = false;
uint64_t background_scene_call_ = UINT64_MAX;
bool background_saved_ = false, background_probe_ = false;
// Non-owning identities, never dereferenced. The resource descriptors are
// checked independently before each copy (the real format can change).
ID3D12Resource *background_source_=nullptr, *background_z_=nullptr;

bool background_copy_compatible(const Image &colour, const Image &cache) const {
    if (!colour.res || !cache.res || colour.res==cache.res) return false;
    const auto a=colour.res->GetDesc(), b=cache.res->GetDesc();
    return a.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && a.Dimension==b.Dimension &&
        a.Format==b.Format && a.Width==b.Width && a.Height==b.Height &&
        a.DepthOrArraySize==1 && b.DepthOrArraySize==1 && a.MipLevels==1 && b.MipLevels==1 &&
        a.SampleDesc.Count==1 && b.SampleDesc.Count==1 && a.SampleDesc.Quality==b.SampleDesc.Quality;
}

void background_release() {
    if (background_colour_.res) background_colour_.destroy(this);
    background_scene_ = {};
    background_watch_ = {};
    background_draw_ = {};
    background_clear_ = {};
    background_source_=background_z_=nullptr;
    background_scene_call_ = UINT64_MAX;
    background_saved_ = background_probe_ = background_eligible_ = false;
    background_matching_ = false;
}

void background_cleared(DWORD flags, const std::vector<D3D12_RECT> &rect) {
    if (rect.size()!=1) return;
    const auto &box=rect.front();
    if (box.left!=0 || box.top!=0) return;
    auto full=[&](const Image *img) {
        return img && box.right==LONG(img->width) && box.bottom==LONG(img->height);
    };
    if ((flags&D3DCLEAR_TARGET) && rt_ && full(rt_->img) && !rt_->subresource())
        background_clear_.remember(r_.frame,rt_->img->res,true);
    if ((flags&D3DCLEAR_ZBUFFER) && ds_ && full(ds_->img) && !ds_->subresource())
        background_clear_.remember(r_.frame,ds_->img->res,false);
}

bool background_surface(Image &colour, Image &depth) {
#ifdef XI12_SCENE_DEBUG
    return false;
#else
    if (!backbuffer_ || backbuffer_->img==&colour || !colour.res || !depth.res ||
        independent_view_target_ || game_fill_==D3DFILL_WIREFRAME ||
        !background_plain() || !colour.rt || !depth.ds || colour.lockable ||
        colour.width!=depth.width || colour.height!=depth.height ||
        colour.wide() || colour.any_dirty || colour.levels!=1 || colour.faces!=1 || colour.res_w || colour.res_h ||
        depth.res_w || depth.res_h || colour.width==0 || colour.height==0 ||
        uint64_t(colour.width)*colour.height>4096u*2160u ||
        (colour.format!=D3DFMT_A8R8G8B8 && colour.format!=D3DFMT_X8R8G8B8)) {
        ++background_counts_.surface;
        return false;
    }
    const bool c=background_clear_.seen(r_.frame,colour.res,true);
    const bool z=background_clear_.seen(r_.frame,depth.res,false);
    if (!c) ++background_counts_.missing_colour;
    if (!z) ++background_counts_.missing_depth;
    if (!c || !z) return false;
    return true;
#endif
}

BackgroundDraw *background_enter_scene(Image &colour, Image &depth, uint64_t epoch, uint64_t version) {
    if ((!background_depth_ && !background_audit_) || background_scene_.failed ||
        background_scene_call_==r_.frame) return nullptr;
    background_scene_call_=r_.frame;
    BackgroundWindow window;
    if (!background_window(window,nullptr) || !background_surface(colour,depth)) {
        background_scene_.forget();
        return nullptr;
    }
    auto &cache=background_colour_;
    if (colour.res!=background_source_ || depth.res!=background_z_) background_scene_.forget();
    background_source_=colour.res;
    background_z_=depth.res;
    if (cache.res && !background_copy_compatible(colour,cache)) {
        cache.destroy(this);
        background_scene_.forget();
    }
    const auto now=GetTickCount64();
    const bool preview=background_depth_ && cache.res &&
        background_pacer_.holding(now+24,window.who,window.zone);
    background_draw_.replay=background_scene_.begin(r_.frame,now,window.who,window.zone,epoch,version,true,preview);
    if (background_draw_.replay) {
        copy_image(cache,colour);
        // The normal render entry transitions the colour to RENDER_TARGET.
    }
    background_probe_=true;
    return &background_draw_;
}

void background_leave_scene(Image &colour, bool rendered) {
    auto &cache=background_colour_;
    auto &pass=background_draw_;
    const bool useful=pass.depth+pass.omitted>0;
    bool error=pass.fallback!=0;
    // No GPU resources allocated at all while auditing. Never feed a replay
    // or a failed render back into the snapshot.
    if (background_depth_ && rendered && !pass.replay && pass.candidates) {
        if (!cache.res && !cache.create(this,colour.width,colour.height,1,1,D3DUSAGE_RENDERTARGET,
                                       colour.format,D3DPOOL_DEFAULT,false)) error=true;
        if (cache.res && !error) {
            if (!background_copy_compatible(colour,cache)) error=true;
            else {
                copy_image(colour,cache);
                r_.transition(colour.res,colour.state,D3D12_RESOURCE_STATE_RENDER_TARGET);
                background_saved_=true;
            }
        }
    }
    background_scene_.finish(GetTickCount64(),rendered,background_saved_,useful,error);
    background_eligible_=rendered && pass.candidates!=0 && !background_scene_.failed;
    if (!rendered) ++background_counts_.incomplete;
    else if (!pass.candidates) ++background_counts_.no_candidates;
    if (background_scene_.failed)
        log("native: background trial: reduced scene disabled until Reset (fallback %u, useful %u)",
            pass.fallback,unsigned(useful));
}

// The PID-qualified recorder starts only on the selected character. Do not
// take over a recording already requested by the stock frame_times option.
void background_open_profile() {
    if (!background_profile_ || background_profile_started_ || !background_matching_) return;
    background_profile_started_=true;
    if (r_.frame_times) {
        log("native: background trial: existing frame_times recorder in use, private capture unavailable");
        return;
    }
    try {
        const auto pid=GetCurrentProcessId();
        const auto folder=user_background_trace();
        if (folder.empty()) {
            log("native: background trial: local trace directory unavailable pid=%lu",pid);
            return;
        }
        if (comparison_enabled_) comparison_marker_=folder+L"\\compare.start";
        auto recorder=std::make_unique<FrameTimes>(folder,pid);
        // For all three phases of 03.2 use the same external Windows
        // engine counters. Do not add timestamp queries to idle cycles.
        if (!early_requested_) recorder->gpu_init(r_.dev,r_.queue);
        recorder->gpu_frame(r_.frame);
        r_.frame_times=std::move(recorder);
        background_profiler_owned_=true;
        log("native: background trial: private recorder pid=%lu gpu=%u",pid,unsigned(r_.frame_times->gpu()));
    } catch (const std::bad_alloc &) {
        log("native: background trial: private recorder unavailable (allocation)");
    }
}
