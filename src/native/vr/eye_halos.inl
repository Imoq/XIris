// Device's per-eye consumer for the verified world-billboard halo recipe.
// Native opacity/simulation remain original. Only private draw snapshots enter the native effect order.
// Layout and allocator are shared with the native SSE regression test (native_owned_memory.hpp).
EyeHaloQueue eye_halos_;
std::unordered_map<uintptr_t,uint64_t> halo_sources_;
uint64_t halo_frame_ = UINT64_MAX;
EyeHalo *drawing_halo_ = nullptr;
unsigned drawing_halo_eye_ = 0;
float halo_opacity_ = 0;
bool halo_gpu_alpha_ = true;
const CharacterEyeAnswer *halo_answer_ = nullptr;
bool native_halo_drawing_ = false;
#ifdef XI12_SCENE_DEBUG
bool halo_trace_ = false;
#endif
uintptr_t halo_position_site_ = 0, halo_position_ = 0, halo_transform_ = 0, halo_queue_ = 0, halo_draw_ = 0;
uint8_t halo_position_saved_[5]{};
bool halo_consumer_enabled() const {
#ifdef XI12_SCENE_DEBUG
    if (scenery_ && !scenery_->inspection.glow_consumer) return false;
#endif
    return halo_position_site_ && stereo_.mode && eye_visibility_;
}
static void __fastcall halo_position(uintptr_t element,void *) {
    auto &self=*active_scenery_device;
    reinterpret_cast<void(__thiscall *)(uintptr_t)>(self.halo_position_)(element);
    self.queue_eye_halo(element);
}
static void __cdecl halo_eye_dispatch(EyeHalo *halo) { halo->device->draw_eye_halo(*halo); }
void queue_eye_halo(uintptr_t element) {
    if (!halo_consumer_enabled() || lamp_halo_card(element)) return;   // (a lamp's glow card: none for the eyes either)
    DirectX::XMFLOAT3 world;
    if (!eye_visibility_->glow_position(element,world)) return;
    auto u32=[&](unsigned offset) {return *reinterpret_cast<const uint32_t *>(element+offset);};
    const auto methods=u32(0),parent_ref=u32(0xfc);
    // Only the observed CMoElem world-billboard path; alternate resources/position recipes retain native work.
    if (*reinterpret_cast<const uintptr_t *>(methods+0x2c)!=halo_draw_ || u32(0x10c)!=1 || !parent_ref ||
        *reinterpret_cast<const uint8_t *>(element+0x179) || !u32(0x104)) return;
    const auto parent=*reinterpret_cast<const uintptr_t *>(parent_ref);
    if (!parent) return;
    const auto words=*reinterpret_cast<const uint32_t *const *>(parent+0xe8);
    if (!words || words[0]!=0x42e || words[3] || words[4]!=0x353 || words[6]!=0x3f800000 ||
        words[7]!=0x250 || words[8] || words[9]!=0x100) return;
    const auto *a=eye_visibility_->answer(element,0),*b=eye_visibility_->answer(element,1);
    if (!a || !b || a->state==CharacterEyeAnswer::Unavailable || b->state==CharacterEyeAnswer::Unavailable) return;
    if (halo_frame_!=r_.frame) { eye_halos_.clear();halo_sources_.clear();halo_frame_=r_.frame; }
    if (halo_sources_.find(element)!=halo_sources_.end()) return;
    eye_halos_.emplace_back();auto &halo=eye_halos_.back();
    memcpy(halo.element,reinterpret_cast<const void *>(element),sizeof halo.element);
    halo.device=this;halo.source=element;halo.world=world;
    halo.near_distance=*reinterpret_cast<const float *>(words+1);halo.far_distance=*reinterpret_cast<const float *>(words+2);
    halo.gain=*reinterpret_cast<const float *>(words+6);halo.main_opacity=*reinterpret_cast<const float *>(element+0x138);
    const auto copy=reinterpret_cast<uintptr_t>(halo.element);
    // The native intrusive ordering node belongs to this copy, never the game element.
    *reinterpret_cast<uintptr_t *>(copy+0x38)=0;
    *reinterpret_cast<uintptr_t *>(copy+0x44)=0;
    *reinterpret_cast<uintptr_t *>(copy+0x48)=0;
    *reinterpret_cast<uintptr_t *>(copy+0x3c)=uintptr_t(&halo_eye_dispatch);
    *reinterpret_cast<uintptr_t *>(copy+0x40)=uintptr_t(&halo);
    *reinterpret_cast<float *>(copy+0x138)=1;
    reinterpret_cast<void(__thiscall *)(uintptr_t)>(halo_transform_)(copy);
    halo_sources_[element]=r_.frame;
    reinterpret_cast<void(__thiscall *)(uintptr_t,float)>(halo_queue_)(copy,*reinterpret_cast<const float *>(copy+0x12c));
}
void draw_eye_halo(EyeHalo &halo) {
    if (!halo_consumer_enabled()) return;
    flush_ui();
    if (r_.eye_commands) r_.submit();
    r_.ensure_open();
    const auto *saved_target=independent_view_target_;
    DirectX::XMFLOAT3 centres[2];stereo_.scenery_eye_centers(camera_view_,centres);
    for (unsigned eye=0;eye<2;++eye) {
        const auto *answer=eye_visibility_->answer(halo.source,eye);
        if (!answer || answer->state!=CharacterEyeAnswer::Conditional) continue;
        const auto &p=centres[eye];
        const float dx=p.x-halo.world.x,dy=p.y-halo.world.y,dz=p.z-halo.world.z;
        const float distance=sqrtf(dx*dx+dy*dy+dz*dz);
        const float fade=distance<=halo.near_distance?1:distance>=halo.far_distance?0:
            1-(distance-halo.near_distance)/(halo.far_distance-halo.near_distance);
        if (fade<=0) continue;
        SceneryTarget target;DirectX::XMFLOAT4X4 view,projection;
        if (!stereo_.scenery_view(eye,camera_view_,target,view,projection)) continue;
        independent_view_target_=&target;drawing_halo_=&halo;drawing_halo_eye_=eye;
        halo_answer_=answer;halo_opacity_=fade*halo.gain;
        halo_gpu_alpha_=true;
#ifdef XI12_SCENE_DEBUG
        if (scenery_ && scenery_->inspection.glow_consumer==2) {
            // Stable-camera oracle only: original native color math on our private element.
            // This deliberately uses a late CPU copy; production strength always reads the GPU count.
            halo_gpu_alpha_=false;
            *reinterpret_cast<float *>(halo.element+0x138)=float(answer->late_count)*(1.f/256)*halo_opacity_;
        }
#endif
        invalidate_owned_state();eye_condition(answer);
        reinterpret_cast<void(__thiscall *)(uintptr_t)>(halo_draw_)(uintptr_t(halo.element));
        *reinterpret_cast<float *>(halo.element+0x138)=1;
        flush_ui();eye_condition(nullptr);
#ifdef XI12_SCENE_DEBUG
        if (halo_trace_ && fabsf(halo.world.x-337.150391f)<.01f)
            log("native: eye-halo frame=%llu element=%08x eye=%u main_opacity=%.9g fade=%.9g base_alpha=%u other_opacity=%.9g blend=%u gpu=%p+%llu late_frame=%llu late_count=%u",
                r_.frame,unsigned(halo.source),eye,halo.main_opacity,fade,unsigned(halo.element[0xfb]),
                *reinterpret_cast<const float *>(halo.element+0x134),unsigned(halo.element[0x16c]),answer->predicate,
                answer->offset,answer->late_frame,answer->late_count);
#endif
    }
    drawing_halo_=nullptr;halo_answer_=nullptr;independent_view_target_=saved_target;
    invalidate_owned_state();
}
void install_eye_halos(const ClientText &text) {
    if (!cfg_int("native.vr_glow_consumer",1) || (!stereo_.mode && !stereo_.producer.configured()) || r_.glow_root==UINT_MAX || !effect_element.site) return;
#ifdef XI12_SCENE_DEBUG
    halo_trace_=cfg_int("native.vr_glow_consumer_trace",0)!=0;
#endif
    const auto gate=text.find("D9 86 38 01 00 00 D8 1D ?? ?? ?? ?? DF E0 F6 C4 44 7A ?? C7 86 38 01 00 00 00 00 80 3F");
    const auto draw=text.find("83 EC 50 8D 44 24 0C 55 8B E9 51 D9 85 38 01 00 00 D8 8D 34 01 00 00");
    const auto dispatch=text.find("8B 4C 24 04 8B 01 FF 60 2C");
    const auto submit=gate?text.branch(gate+0x52):0,queue=submit?text.branch(submit+0x1f):0;
    if (!gate || !draw || !dispatch || !text.matches(gate-7,"8B CE E8") ||
        !submit || !text.matches(submit,"D9 81 38 01 00 00 D8 1D") ||
        !queue || !text.matches(queue,"8D 41 34 8B 4C 24 04 89 44 24 04 89 08 8B 0D")) {
        log("native: halo consumer native update/order/draw contracts unavailable");return;
    }
    halo_position_=text.branch(gate-5);halo_transform_=text.branch(gate+0x28);halo_queue_=queue;halo_draw_=draw;
    const auto site=gate-5;memcpy(halo_position_saved_,reinterpret_cast<const void *>(site),5);
    uint8_t call[5]{0xe8};
    const auto rel=uint32_t(uintptr_t(&halo_position)-site-5);memcpy(call+1,&rel,4);
    if (game::write_code(site,call,5)) {halo_position_site_=site;log("native: per-eye halo submission and GPU alpha consumer enabled");}
}
void remove_eye_halos() {
    if (halo_position_site_) game::write_code(halo_position_site_,halo_position_saved_,5);
    halo_position_site_=0;eye_halos_.clear();halo_sources_.clear();
}
