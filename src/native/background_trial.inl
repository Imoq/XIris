// Compare uses the configured name. The manual path binds it from the
// independently checked local identity after each per-character opt-in.
std::string background_character_;
bool background_upscale_ = false;
BackgroundPacer background_pacer_;
// Wall time from just after the previous GameTime wait to just before this one.
// Includes client work, submission and GPU waits. This is neither CPU time nor GPU time.
// Read existing cumulative counters once per measured update.
struct BackgroundWork {
    unsigned frames = 0;
    uint64_t submits = 0, waits = 0, ui = 0;
    double elapsed = 0, longest = 0, game_ticks = 0;
    unsigned timed=0;
    double before=0, scene=0, after=0, present=0;
    void segments(const EarlyCycle &f,int64_t from,int64_t to,int64_t freq) {
        if (f.scenes!=1 || from>f.scene_begin || f.scene_begin>f.scene_end ||
            f.scene_end>f.present_begin || f.present_begin>to || freq<=0) return;
        const double unit=1000.0/double(freq);
        before+=unit*double(f.scene_begin-from);
        scene+=unit*double(f.scene_end-f.scene_begin);
        after+=unit*double(f.present_begin-f.scene_end);
        present+=unit*double(to-f.present_begin);
        ++timed;
    }
    void report(const char *kind) const {
        if (frames)
            log("native: background work: %s samples=%u mean_ms=%.3f max_ms=%.3f submits=%llu "
                "readback_waits=%llu ui_batches=%llu game_60ths=%.0f", kind, frames, elapsed / frames, longest,
                static_cast<unsigned long long>(submits), static_cast<unsigned long long>(waits),
                static_cast<unsigned long long>(ui), game_ticks);
        if (timed)
            log("native: background wall %s samples=%u before_scene_ms=%.4f in_scene_ms=%.4f after_scene_ms=%.4f present_ms=%.4f",
                kind,timed,before/timed,scene/timed,after/timed,present/timed);
    }
};
struct BackgroundSample {
    LARGE_INTEGER start{}, frequency{};
    uint64_t submits = 0, waits = 0, ui = 0;
} background_sample_;

struct BackgroundCounts {
    BackgroundWork hidden_work, visible_work;
    uint64_t start = 0;
    unsigned updates = 0, normal = 0, shown = 0, held = 0, lean = 0, late = 0;
    unsigned focus = 0, scene = 0, event = 0, menu = 0, path = 0;
    unsigned combat_command = 0;
    char last_menu[9]{};
    unsigned surface = 0, missing_colour = 0, missing_depth = 0, incomplete = 0, no_candidates = 0;
    unsigned probes = 0, cached = 0, depth = 0, skipped = 0, candidates = 0, fallback = 0;
} background_counts_;
bool background_lean_frame_ = false, background_bypassed_ = false;

struct BackgroundWindow {
    uint32_t who = 0;
    int zone = 0;
};
// The final copy happens before Present. Re-evaluate the guards at both points:
// never hold a foreground picture merely because we were behind earlier in the frame.
bool background_window(BackgroundWindow &out, BackgroundCounts *stats, bool require_light=true) {
    if (!environment_installed_) return false;
    char name[29];
    out.who = environment_.local_name(name);
    if (!out.who || background_character_ != name) { out.who = 0; return false; }
    if (manual_available_ && (!manual_.enabled() || manual_.player!=out.who ||
        !xi12::panel::background_trial_enabled() || !xi12::panel::background_trial_matches(name))) return false;
    if (stats) ++stats->updates;
    if (!pp_.Windowed || !r_.swap || r_.lost() || !r_.hwnd || !IsWindow(r_.hwnd) ||
        stereo_.mode || stereo_.producer.configured() || r_.hdr || look_.hdr ||
        presenter_.running() || look_.framegen || look_used_.framegen || look_used_.view ||
        look_.fps_background != 5 || look_.fps_limit != 60 || game_time_.why() ||
        xi12::panel::is_open() || !xi12::panel::character_applied()) {
        if (stats) ++stats->path;
        return false;
    }
    const auto *light = environment_.light();
    if (require_light && (!light || !light->player)) {
        if (stats) ++stats->scene;
        return false;
    }
    const auto zone = environment_.zone_kind();
    if (!zone.known || zone.zone <= 0) {
        if (stats) ++stats->scene;
        return false;
    }
    out.zone = zone.zone;
    bool menu_blocked = false;
    BackgroundMenu info;
    if (!game_time_.ordinary_play(environment_.local_entity(), menu_blocked, manual_available_, info)) {
        if (stats) {
            if (menu_blocked) {
                ++stats->menu;
                std::memcpy(stats->last_menu,info.blocked,sizeof info.blocked);
            }
            else ++stats->event;
        }
        return false;
    }
    const auto front = GetForegroundWindow();
    if (!front || front == r_.hwnd || IsIconic(r_.hwnd)) {
        if (stats) ++stats->focus;
        return false;
    }
    if (stats && info.command) ++stats->combat_command;
    return true;
}

// A second opt-in. Only a straight upscaler on a live, healthy helper. Keep the
// current world and UI. make_window_image() already takes its unassisted source
// from world_picture_ when the helper has not supplied a result for this frame.
bool background_skip_upscale() {
    if (!background_upscale_ || !background_pacer_.active || !look_used_.look ||
        look_used_.helper != HelperOn || !look_dlss_upscales(look_used_.dlss) ||
        look_used_.dlss5 || look_used_.sun || look_used_.water || look_used_.traced ||
        look_used_.cel || look_used_.cel_outline > 0.f || look_used_.cel_shade > 0.f ||
        motion_stats_open_ || motion_fresh_ || motion_view_srv_.ptr || !motion_sink_.rings.empty() ||
        !world_depth_ || !world_picture_ ||
        !world_picture_->res || !helper_tex_.generation || r_.look_link.in_first_run() ||
        !helper_dlss_output(look_used_.dlss)) return false;
    const auto d = world_picture_->res->GetDesc();
    if (!helper_source(d) || d.Format != helper_format_ ||
        helper_size_[0] != d.Width || helper_size_[1] != d.Height) return false;
    const char *why = nullptr;
    BackgroundWindow window;
    // Leave a margin at the deadline for the UI and Present. If focus changes
    // in between, Present will use the current image and restart the pacer.
    return helper_usable(why) && background_window(window, nullptr) &&
           background_pacer_.holding(GetTickCount64() + 24, window.who, window.zone);
}

// One decision at the existing presentation boundary. The game still finishes
// its D3D8 frame, including the wait, movement and one tick from GameTime.
bool background_hold(bool special) {
    if (background_character_.empty()) return false;
    if (early_phase()) return early_hold(special);
    auto &counts = background_counts_;
    BackgroundWindow window;
    const bool match = !special && background_window(window, &counts);
    background_matching_ = window.who != 0;
    background_eligible_ = background_eligible_ && match && window.who==background_scene_.player && window.zone==background_scene_.zone;
    const bool ready = !background_depth_ || (background_probe_ && background_scene_.admitted && background_scene_.valid);
    const bool allowed = match && ready && !background_audit_;
    const uint64_t now = GetTickCount64();
    const bool planned = background_pacer_.advance(now, window.who, window.zone, allowed);
    const bool held = background_scene_.retain(planned);
    if (background_depth_ && background_watch_.trip(background_pacer_.active,background_scene_.replay && planned)) {
        background_scene_.failed = true;
        background_scene_.valid = false;
        background_pacer_.reset();
        ++counts.fallback;
        log("native: background trial: insufficient colour reuse, ordinary pacing until Reset");
    }
    if (held && !planned) {
        // A hidden picture used cached scenery colour. Never publish it, even
        // on a focus change between the cut and Present. Keep the last good
        // desktop picture for this update only and require a new one next.
        ++counts.late;
        background_pacer_.request_full(now);
        background_scene_.valid = false;
    }
    if (!allowed) background_scene_.valid = false;
    if (held) ++counts.held;
    else if (background_pacer_.active) ++counts.shown;
    else if (window.who) ++counts.normal;
    background_bypassed_ = background_lean_frame_;
    if (background_lean_frame_) {
        ++counts.lean;
        // Focus, a menu or the deadline changed since the cut. Show this frame's
        // live unassisted image and force a full-quality one at the next update.
        if (!held) {
            ++counts.late;
            background_pacer_.request_full(now);
        }
    }
    background_lean_frame_ = false;
    return held;
}

void background_begin() {
    auto &s = background_sample_;
    if (!s.frequency.QuadPart && !QueryPerformanceFrequency(&s.frequency)) return;
    s.submits = r_.stats_submits;
    s.waits = r_.stats_readback_waits;
    s.ui = ui_batches_;
    QueryPerformanceCounter(&s.start);
}

void background_finish(bool held) {
    auto &s = background_sample_;
    auto &counts = background_counts_;
    if (background_pacer_.active && s.start.QuadPart && s.frequency.QuadPart > 0) {
        LARGE_INTEGER end{};
        if (QueryPerformanceCounter(&end) && end.QuadPart >= s.start.QuadPart) {
            auto &work = held ? counts.hidden_work : counts.visible_work;
            const double ms = 1000.0 * double(end.QuadPart - s.start.QuadPart) / double(s.frequency.QuadPart);
            ++work.frames;
            if (held && early_phase()) work.segments(early_.frame,s.start.QuadPart,end.QuadPart,s.frequency.QuadPart);
            work.game_ticks += game_time_.previous_step();
            work.elapsed += ms;
            work.longest = (std::max)(work.longest, ms);
            work.submits += r_.stats_submits - s.submits;
            work.waits += r_.stats_readback_waits - s.waits;
            work.ui += ui_batches_ - s.ui;
        }
    }
    if (background_profiler_owned_ && background_matching_ && r_.frame_times) {
        auto &p=background_draw_;
        r_.frame_times->mark_trial(r_.frame-1, {early_phase() ? 4u : background_audit_ ? 1u : background_depth_ ? 2u : 3u,
            unsigned(background_pacer_.active),unsigned(held),unsigned(background_eligible_),
            unsigned(p.replay),unsigned(background_saved_),p.full,p.candidates,p.depth,p.omitted,p.fallback+unsigned(background_scene_.failed),
            unsigned(background_bypassed_),unsigned(early_.frame.skip && early_.frame.scenes!=0),
            early_.frame.models,early_.frame.ui,early_.frame.queries,early_.frame.reused,
            early_.frame.native,early_.frame.clears,early_.frame.scenes,early_.frame.enabled,
            unsigned(early_.frame.entered),early_.frame.checks,early_.frame.begins,early_.frame.before_device,early_.frame.alternate,
            early_.frame.first_open,early_.frame.pending,early_.frame.pre_submits,early_.frame.auto_depth,
            early_.frame.window_copy,early_.frame.panel_skips});
    }
    if (background_probe_) {
        ++counts.probes;
        counts.cached+=unsigned(background_draw_.replay);
        counts.depth+=background_draw_.depth;
        counts.skipped+=background_draw_.omitted;
        counts.candidates+=background_draw_.candidates;
        counts.fallback+=background_draw_.fallback;
    }
    // A decision belongs to exactly one game update, even if the next one
    // has no scene (login, warp, etc.). Keep only the complete snapshot.
    if (early_requested_) {
        if (early_cycle==&early_.frame) early_cycle=nullptr;
        if (comparison_.stage==BackgroundComparison::Audit1 && background_eligible_) {
            early_audit_.sample(early_.frame);
            if (early_audit_.eligible==15) early_audit_.report();
        }
    }
    if (manual_available_) manual_tick(held);
    else if (comparison_enabled_) comparison_tick();
    early_.frame={};
    background_draw_={};
    background_eligible_=background_probe_=background_saved_=background_scene_.replay=background_scene_.admitted=false;
    if (!background_scene_.valid && background_colour_.res && !background_pacer_.active)
        background_colour_.destroy(this);
    s.start.QuadPart = 0;
    const uint64_t now = GetTickCount64();
    if (!counts.start) counts.start = now;
    if (now - counts.start < 30000) return;
    if (counts.updates) {
        log("native: background trial: ms=%llu updates=%u normal=%u scheduled=%u held=%u "
            "upscale_bypassed=%u late=%u focus=%u scene=%u event=%u menu=%u path=%u",
            static_cast<unsigned long long>(now - counts.start), counts.updates, counts.normal, counts.shown,
            counts.held, counts.lean, counts.late, counts.focus, counts.scene, counts.event, counts.menu, counts.path);
        if (manual_available_ && (counts.combat_command || counts.menu))
            log("native: session menus playermo_engaged=%u blocked=%u last_blocked=%s",
                counts.combat_command,counts.menu,
                !counts.menu ? "none" : counts.last_menu[0] ? counts.last_menu : "unknown");
        if (background_depth_ || background_audit_)
            log("native: background scenery: probes=%u cached=%u candidates=%u depth_only=%u blended_skipped=%u fallbacks=%u",
                counts.probes,counts.cached,counts.candidates,counts.depth,counts.skipped,counts.fallback);
        if (background_depth_ || background_audit_)
            log("native: scenery vetoes: surface=%u missing_colour_clear=%u missing_z_clear=%u incomplete=%u no_candidates=%u",
                counts.surface,counts.missing_colour,counts.missing_depth,counts.incomplete,counts.no_candidates);
        if (window_clears_.total) {
            const auto &c=window_clears_;
            log("native: background window clears total=%u stored=%u repeated=%u state=%u surface=%u rect=%u flags=%u changed=%u fresh=%u",
                c.total,c.recorded,c.reused,c.state,c.surface,c.rect,c.flags,c.changed,c.other);
            window_clears_={};
        }
        counts.hidden_work.report("held");
        counts.visible_work.report("scheduled");
    }
    counts = {};
    counts.start = now;
}
