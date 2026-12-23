// the tiny camera shift DLSS needs (the jitter) and its
// texture sharpness (a mip bias), one value of each per frame, applied only to world draws through our own clip-space
// half-pixel constant and world samplers. The game's matrices are never touched, so its camera, picking, culling and
// name projection, and the motion matrices, stay unshifted. Included inside Device. Both off (the default) changes
// nothing: the constants are today's.
float jitter_now_[2]{};          // this frame's shift, in real pixels of the world picture, x right, y down
float mip_bias_now_=0;           // this frame's world texture bias (0: off)
uint64_t jitter_counter_=0;      // frames with the shift on: the Halton index (never time)
uint32_t jitter_phases_=32, jitter_big_left_=0;
float shift_bound_[2]{}, bias_bound_=0;   // what the bound VSCommon and sampler table carry (target pixels, bias)
bool aniso_bound_=false;                  // ... and whether its samplers are 16x anisotropic (look_world_draw)

// For our main-view scenery and bodies: the frame's shift and bias when they draw into the world picture and its depth.
LookShift look_main_shift() const {
    if (!look_used_.look || !world_picture_ || !world_depth_ || !rt_ || rt_->img!=world_picture_ || !ds_ || ds_->img!=world_depth_) return {};
    return {jitter_now_[0],jitter_now_[1],mip_bias_now_};
}
// Per draw, before bind_targets: a world draw takes the frame's shift (in its own target's pixels) and bias. A change
// marks only what it affects, so a frame without either switch uploads today's constants.
void look_world_draw(const VertexDecl &decl) {
    float shift[2]{}, bias=0;
    bool world=false;   // a draw into the world picture (or an eye): aniso may apply
    if (look_used_.look && stereo_.mode && !decl.rhw) {
        // VR (look_eyes.inl): the eyes' DLSS texture bias on the game's world draws (their copies into the eyes take the
        // draw's own samplers) and on our bodies in the eyes; the shift is in the eye projections themselves.
        const SceneryTarget *t=independent_view_target_;
        if (look_in_eyes() && (!t || t->view_id==1 || t->view_id==2)) bias=eye_mip_bias_, world=true;
    } else if (look_used_.look && !stereo_.mode && !decl.rhw && !final_copy_scope_ && !after_final_copy_) {
        if (independent_view_target_) {   // our bodies' main view (and its faded copy) carry it; every other target is zero
            shift[0]=independent_view_target_->jitter[0]; shift[1]=independent_view_target_->jitter[1];
            bias=independent_view_target_->mip_bias;
            world=true;
        } else if (world_picture_ && rt_ && (rt_->img==world_picture_ || (ds_ && ds_->img==world_depth_))) {
            // A picture of another size that shares the world depth (the game's own, tested against its proxy) moves by
            // the same share of itself.
            const float wx=float(rt_->img->real_width())/float(world_picture_->real_width()),wy=float(rt_->img->real_height())/float(world_picture_->real_height());
            shift[0]=jitter_now_[0]*wx; shift[1]=jitter_now_[1]*wy; bias=mip_bias_now_;
            world=true;
        }
    }
    // 16x filtering only on solid world draws, the ones that write depth: the sky's clouds (mapped at steep angles near the
    // horizon) and effects write none, and would flicker through it.
    const bool aniso=world && look_used_.aniso && rs_[D3DRS_ZENABLE] && rs_[D3DRS_ZWRITEENABLE];
    if (shift[0]!=shift_bound_[0] || shift[1]!=shift_bound_[1]) { shift_bound_[0]=shift[0]; shift_bound_[1]=shift[1]; dirty_|=DIRTY_VSCOMMON; }
    if (bias!=bias_bound_ || aniso!=aniso_bound_) { bias_bound_=bias; aniso_bound_=aniso; dirty_|=DIRTY_SAMPLERS; }
}
// At Present, once the next frame's look and world size are settled: the next frame's shift and bias.
// `output`: DLSS's output pixels while DLSS runs (the phases and the bias are measured against it), else 0 (the window).
void look_shift_frame(const LookOptions &want, uint64_t output) {
    jitter_now_[0]=jitter_now_[1]=0; mip_bias_now_=0;
    if (want.look && world_picture_ && world_depth_ && backbuffer_) {
        const uint64_t world=uint64_t(world_picture_->real_width())*world_picture_->real_height(),
            window=output ? output : uint64_t(backbuffer_->width())*backbuffer_->height();
        if (want.jitter) {
            jitter_phases_=look_jitter_phases(window,world,want.upscaler==UpscalerFsr ? 8u : 32u);   // (AMD's rule, NVIDIA's)
            // Choose the next sample after a picture, retaining it through game-only updates.
            if (!jitter_counter_ || game_time_.draw_frame()) ++jitter_counter_;
            look_jitter_offset(want.jitter,jitter_counter_-1,jitter_phases_,jitter_now_[0],jitter_now_[1]);
        }
        if (want.mip_bias) mip_bias_now_=look_mip_bias(world,window);
    }
    // The big test shift runs its frames and then switches itself off, whatever else happens meanwhile.
    if (look_.jitter==JitterBig && jitter_big_left_ && !--jitter_big_left_) {
        log("native: look: the big test shift ran its %u frames; the camera shift goes back off",look_.jitter_frames);
        xi12_look_command("jitter off");
    }
}
void look_shift_reset() { jitter_now_[0]=jitter_now_[1]=0; mip_bias_now_=0; }
