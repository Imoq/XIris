// Light from the game's effects: a spell, a job ability, a weapon skill, a monster's or a pet's move lights what is
// around it, in the frame it shows. The game lights nothing from its effects; this is our own.
//
// Which effects: by what the effect is in the game, never by how it looks. Every element the game draws names its
// generator (a handle at +0xfc); a running copy of a generator (CMoGeneratorClone) keeps its owner at +0x64; for
// everything an action starts the owner is the action's script (CMoSchedularTask), whose status (+0x90) names the
// action's record (+0x0c), whose kind is at +0x0c: 1 melee, 2 ranged, 3 weapon skill, 4 magic, 5 item, 6 job ability,
// 11 monster move, 13 pet ability. Footsteps, weather, scenery and mounts have no such owner. (Worked out on the
// local client: effect light by FFXI's own effect categories. The
// classes are found by their names in the client, each step unique; without them no effect gives light.)
// Kinds that give light: weapon skills, magic, job abilities, monsters' moves and pets' abilities; melee swings, ranged
// shots and items do not (an earlier RTX Remix setup's defaults). Crafting too (issue 136): a synthesis's pieces have no
// action (their script's status is empty, or another class runs them as they fade), but each is a running copy of a
// generator from the game's crystal effect, whose top resource is `cris`, in every outcome and with every crystal
// (effect_kinds.hpp). Its light follows what it draws, so a break, a success and a high quality light as they look.
// Weapon glows give light too, on their own dial (weapon_light): the glow a level-119 Relic, Mythic or Empyrean weapon
// puts round its wielder is a copy of a generator in a directory named `aura` (`fr00`, `gp00` under `aura` in the
// race's file), owned by a script with no action (status 0) that runs while the weapon is worn, one a character (issue
// 135: Ragnarok, Bravura, Conqueror and Ukonvasara on the local client, December 9, 2026). A job emote (/jobemote) is
// run the same way, from a job's folder in the race's emote file (`war0` under `hm_e`: effect_job_emote), and lights as
// a glow does, on its own dial (emote_light; issue 221: Warrior, Monk, Scholar and Rune Fencer on the local client,
// December 11, 2026). Unlike a weapon's glow it is still left out where painted onto the ground.
// An element the game paints onto the zone's ground gives none (Stone's glow, Raise's circle, 61 animations of the census
// of December 5, 2026): one class of element also draws the floor's collision triangles round it again, with
// its picture, each floor piece from that piece's own place. Counted as pieces of the spell they lit rubble, steps and
// walls well outside it, in pale light at the top strength (Stone in Fei'Yin). The glow stays as the game paints it.
//
// Where and how bright: each glowing draw of such an element (added to the picture: destination blend ONE, with a
// texture) counts at the middle of what it draws in the world (its origin where its corners are not in memory), in its texture's mean colour times the game's colour factor
// and its corners' own colours (where the game's effects carry their hue). A spell's draws within 1.5 units become one
// light, where they were drawn: the effect lights from its source, on every body's size; a glow's draws become one light
// with each other only (its script), so characters side by side keep their own (effect_light_list.hpp). At most
// kEffectLightsMost a frame (the hand-off's whole lamp list; a test of 254 lights at once cost no more than 64, within
// the PC's noise, December 9, 2026), the nearest the camera. A light's strength follows the square root
// of what was drawn there, a median spell as strong as before (the spell census of December 5, 2026: the drawn weight
// follows how bright an effect looks). It is handed over with the frame's lamps and torches, so it shadows as they
// do, but for the body of the character it sits in (effect_lights_own). What a draw adds to that strength: its opacity times its triangles (a burst of many sprites
// more than one card) or how much it covers (effect_light_cover), whichever is more, so an effect of a few large pieces
// (Aero, Water: a twentieth of Fire's light by triangles alone) lights too, and one of many small sparks (Fire, Bio)
// keeps its light.
// (ended: CMoTask, a finished script's pieces' owner: by its name once one is seen, effect_class_named; the client's name
// for it is not unique enough for effect_class_table)
struct EffectLightTables { uintptr_t clone=0, task=0, ground=0, ended=0, doll=0; };
static inline EffectLightTables effect_light_tables{};
// A class's table in the client, by its name: the name, the one descriptor that points to it, that descriptor's accessor
// (mov eax, descriptor; ret), and the one table whose first entry is that accessor. 0: a step is missing or not unique.
static uintptr_t effect_class_table(const ClientText &t,const char *name) {
    const struct { uintptr_t start; size_t size; } parts[3]{{t.start,t.size},{t.rdata_start,t.rdata_size},{t.data_start,t.data_size}};
    const size_t length=strlen(name)+1;
    const auto each_dword=[&](uint32_t value,bool aligned,auto &&found) {
        for(const auto &p:parts) {
            if(!p.start || p.size<4) continue;
            const auto *bytes=reinterpret_cast<const uint8_t *>(p.start);
            for(size_t off=aligned ? (4-(p.start&3))&3 : 0; off+4<=p.size; off+=aligned?4:1) {
                uint32_t v; memcpy(&v,bytes+off,4);
                if(v==value) found(p.start+off);
            }
        }
    };
    std::vector<uintptr_t> accessors;
    for(const auto &p:parts) {
        if(!p.start || p.size<=length) continue;
        const auto *bytes=reinterpret_cast<const uint8_t *>(p.start);
        for(size_t off=1; off+length<=p.size; ++off) {
            if(bytes[off-1]!=0 || bytes[off]!=uint8_t(name[0]) || memcmp(bytes+off,name,length)) continue;
            each_dword(uint32_t(p.start+off),true,[&](uintptr_t descriptor) {
                each_dword(uint32_t(descriptor),false,[&](uintptr_t at) {
                    if(t.contains(at-1,6) && *reinterpret_cast<const uint8_t *>(at-1)==0xb8 && *reinterpret_cast<const uint8_t *>(at+4)==0xc3)
                        accessors.push_back(at-1);
                });
            });
        }
    }
    if(accessors.size()!=1) return 0;
    std::vector<uintptr_t> tables;
    each_dword(uint32_t(accessors[0]),true,[&](uintptr_t at) { tables.push_back(at); });
    return tables.size()==1 ? tables[0] : 0;
}
static void discover_effect_lights(const ClientText &t) {
    // The ground painter: the element class's own draw (its table's +0x48), by its call into the walk over the floor's
    // pieces (two vectors and the element, to a helper that passes them on with a reach of 10 units), 0xf9 bytes in.
    const auto walk=t.find("8D 44 24 14 8D 4C 24 20 50 51 8D 4C 24 18 E8 ?? ?? ?? ?? 8B 13 8B CB FF 52 3C 50 8B CB E8");
    const auto walker=walk ? t.branch(walk+14) : 0;
    const bool painter=walker && t.matches(walk-0xf9,"83 EC 28 53 8B D9 8B 83 04 01 00 00 85 C0 0F 84") && t.matches(walker+0x1c,"68 00 00 20 41");
    effect_light_tables={effect_class_table(t,"CMoGeneratorClone"),effect_class_table(t,"CMoSchedularTask"),painter ? walk-0xf9 : 0};
    if(effect_light_tables.clone && effect_light_tables.task && effect_light_tables.ground)
        log("native: effect light: the game's generator copies, action scripts and ground painter found (tables +0x%x, +0x%x, draw +0x%x)",
            unsigned(effect_light_tables.clone-t.start),unsigned(effect_light_tables.task-t.start),unsigned(effect_light_tables.ground-t.start));
    else {
        log("native: effect light unavailable: %s",effect_light_tables.clone && effect_light_tables.task ? "the game's ground painter was not found" : "the game's effect classes were not found by name");
        effect_light_tables={};
        return;
    }
    effect_light_tables.doll=effect_class_table(t,"CXiDollActor");
    if(effect_light_tables.doll) log("native: effect light: the game's doll actors found (table +0x%x): parts of actions cast through one are their owner's",unsigned(effect_light_tables.doll-t.start));
    else log("native: effect light: the game's doll actors were not found; parts of actions cast through one light whoever's they are");
}
// What is read of an effect element (effect objects can end while their pieces fade: every read is guarded): the names
// from its generator copy up to the top resource of its data file (`chain`, the top last; a resource's parent: a handle at
// +0x28, its name at +0x20, as lamps.cpp reads them) and that file's number (the top's +0x34); its generator copy's owner
// (+0x64): a running script (`script`; its action status +0x90 -> record +0x0c -> kind +0x0c, its caster's and target's actors +0x40 and +0x44), a finished one's (`ended`: CMoTask, its pieces still fading) or another (a character's
// footsteps, scenery: none).
struct EffectSeen {
    uint32_t chain[8]{}; uint32_t links=0, file=0, action=0;
    uintptr_t script=0; bool status=false, ended=false;
    uintptr_t actors[2]{};
    uintptr_t rides=0;   // without a running script: the actor its generator copy is fixed to (+0x3c; effect_body_glow), 0: none
};
static bool effect_seen(uintptr_t element,EffectSeen &s) {
    if(!effect_light_tables.clone) return false;
    __try {
        const auto handle=*reinterpret_cast<const uintptr_t *>(element+0xfc);
        uintptr_t p=handle ? *reinterpret_cast<const uintptr_t *>(handle) : 0;
        if(!p || *reinterpret_cast<const uintptr_t *>(p)!=effect_light_tables.clone) return false;
        const auto owner=*reinterpret_cast<const uintptr_t *>(p+0x64),rides=*reinterpret_cast<const uintptr_t *>(p+0x3c);
        while(s.links<8) {
            s.chain[s.links++]=*reinterpret_cast<const uint32_t *>(p+0x20);
            const auto parent=*reinterpret_cast<const uintptr_t *>(p+0x28);
            const auto next=parent ? *reinterpret_cast<const uintptr_t *>(parent) : 0;
            if(!next || next==p) { s.file=*reinterpret_cast<const uint32_t *>(p+0x34); break; }
            p=next;
        }
        const auto owner_class=owner ? *reinterpret_cast<const uintptr_t *>(owner) : 0;
        if(owner_class==effect_light_tables.task) {
            s.script=owner;
            const auto status=*reinterpret_cast<const uintptr_t *>(owner+0x90);
            const auto record=status ? *reinterpret_cast<const uintptr_t *>(status+0x0c) : 0;
            s.status=status!=0;
            s.action=record ? *reinterpret_cast<const uint32_t *>(record+0x0c) : 0;
            s.actors[0]=*reinterpret_cast<const uintptr_t *>(owner+0x40); s.actors[1]=*reinterpret_cast<const uintptr_t *>(owner+0x44);
        } else if(owner_class) {
            if(!effect_light_tables.ended && effect_class_named(owner_class,"CMoTask")) {
                effect_light_tables.ended=owner_class;
                log("native: effect light: finished scripts' pieces found (their owner's table %p)",reinterpret_cast<void *>(owner_class));
            }
            s.ended=owner_class==effect_light_tables.ended;
        }
        if(!owner || s.ended) s.rides=rides;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Whether a class's table is the one with this name: its first entry the accessor (mov eax, descriptor; ret), the
// descriptor's first words the name's (as effect_class_table finds them, the other way round).
static bool effect_class_named(uintptr_t table,const char *name) {
    __try {
        const auto accessor=*reinterpret_cast<const uintptr_t *>(table);
        if(*reinterpret_cast<const uint8_t *>(accessor)!=0xb8 || *reinterpret_cast<const uint8_t *>(accessor+5)!=0xc3) return false;
        const auto descriptor=*reinterpret_cast<const uintptr_t *>(accessor+1);
        for(int i=0;i<4;++i) {
            const auto *p=*reinterpret_cast<const char *const *>(descriptor+4*i);
            if(p && p[0]=='C' && !strcmp(p,name)) return true;
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
// A doll's owner (effect_kinds.hpp's effect_doll_owner), its reads guarded.
static uintptr_t effect_read_word(uintptr_t at) {
    __try { return *reinterpret_cast<const uintptr_t *>(at); } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uintptr_t effect_actor_owner(uintptr_t actor) { return effect_doll_owner(actor,effect_light_tables.doll,effect_read_word); }
// An actor's entity index (actor +0x70 -> entity +0x74), UINT32_MAX: none or unreadable.
static uint32_t effect_actor_index(uintptr_t actor) {
    if(!actor) return UINT32_MAX;
    __try {
        const auto entity=*reinterpret_cast<const uintptr_t *>(actor+0x70);
        return entity ? *reinterpret_cast<const uint32_t *>(entity+0x74) : UINT32_MAX;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return UINT32_MAX; }
}
// The generator behind an element, 0: none or unreadable (guarded as above).
static uintptr_t effect_generator(uintptr_t element) {
    __try {
        const auto handle=*reinterpret_cast<const uintptr_t *>(element+0xfc);
        return handle ? *reinterpret_cast<const uintptr_t *>(handle) : 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// ... of an element drawn as a card kept turned to the screen (its flags: bit 0, none of 0x1c0, as
// effect_element_matrix notes a glow card).
static uintptr_t effect_card_generator(uintptr_t element) {
    if(!effect_element.flags) return 0;
    __try {
        const uint32_t flags=*reinterpret_cast<const uint32_t *>(element+effect_element.flags);
        if(!(flags&1) || (flags&0x1c0)) return 0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return effect_generator(element);
}
// Whether an element is one the game paints onto the zone's ground (above): its class's own draw is the ground painter.
static bool effect_ground_painted(uintptr_t element) {
    __try { return *reinterpret_cast<const uintptr_t *>(*reinterpret_cast<const uintptr_t *>(element)+0x48)==effect_light_tables.ground; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static constexpr size_t kEffectLightsMost=look::max_lamps;
size_t effect_lights_most() const { return std::clamp<size_t>(size_t(look_used_.spell_most),1,kEffectLightsMost); }   // (spell_most)

std::vector<EffectLight> effect_lights_;          // this frame's, merged
uint64_t effect_lights_frame_=UINT64_MAX;
float effect_lights_eye_[3]{};                    // this frame's camera, in the world (the nearest lights are kept)
uint32_t effect_light_kind_=0;                    // the group of the element being drawn (EffectGroup), where it gives light
uintptr_t effect_light_source_=0;                 // ... for a weapon's glow or a job emote, its script (EffectGlows, EffectEmotes)
// Each light's colour from what the game's effects add to the picture round it (effect_light_screen_colour): at the
// hand-off the world picture after the effects minus before them is summed in a circle round each light
// (LookPasses::tint), read back two or three frames later and matched to that frame's lights by place. Where the picture
// before the effects is not taken (the headset) the lights keep their pieces' colour.
struct EffectScreenPending { Microsoft::WRL::ComPtr<ID3D12Resource> readback; uint64_t fence; std::vector<EffectScreenColour> at; };
std::vector<EffectScreenPending> effect_screen_pending_;
std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> effect_screen_spare_;
std::vector<EffectScreenColour> effect_screen_seen_;
LookPasses::Picture effect_screen_picture_;
UINT effect_screen_before_srv_=UINT_MAX; uint64_t effect_screen_before_generation_=UINT64_MAX;
// At the hand-off, before the picture is overwritten (helper_round_trip): this frame's lights' circles measured.
void effect_screen_measure() {
    if(effect_lights_frame_!=r_.frame || effect_lights_.empty() || effects_before_frame_!=r_.frame || !world_picture_
       || !world_picture_->res || motion_now_.frame!=r_.frame || !look_passes_.ready() || effect_screen_pending_.size()>=8) return;
    ID3D12Resource *before=effects_before_texture();
    if(!before) return;
    const D3D12_RESOURCE_DESC d=world_picture_->res->GetDesc();
    const float w=float(d.Width),h=float(d.Height);
    LookPasses::MovedNames circles{};
    std::vector<EffectScreenColour> at;
    const auto &m=motion_now_.vp;
    const float p11=fabsf(motion_now_.projection._11);
    for(const auto &l:effect_lights_) {
        if(at.size()>=LookPasses::MovedNames::kMost) break;
        const float *q=l.at;
        const float cx=q[0]*m._11+q[1]*m._21+q[2]*m._31+m._41,cy=q[0]*m._12+q[1]*m._22+q[2]*m._32+m._42,cw=q[0]*m._14+q[1]*m._24+q[2]*m._34+m._44;
        float (&c)[4]=circles.rect[at.size()];
        // (a circle 1.5 units across round the light, at least 4 pixels; behind the camera none)
        if(cw>1e-3f) { c[0]=(cx/cw*.5f+.5f)*w; c[1]=(.5f-cy/cw*.5f)*h; c[2]=(std::max)(4.f,1.5f*p11*.5f*w/cw); c[3]=1; }
        EffectScreenColour s; s.at[0]=q[0]; s.at[1]=q[1]; s.at[2]=q[2];
        at.push_back(s);
    }
    if(at.empty() || !look_passes_.make(effect_screen_picture_,64,1,DXGI_FORMAT_R32G32B32A32_FLOAT,false)) return;
    Microsoft::WRL::ComPtr<ID3D12Resource> readback;
    if(!effect_screen_spare_.empty()) { readback=std::move(effect_screen_spare_.back()); effect_screen_spare_.pop_back(); }
    else {
        D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC b{}; b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER; b.Width=1024; b.Height=1; b.DepthOrArraySize=1; b.MipLevels=1;
        b.SampleDesc.Count=1; b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(FAILED(r_.dev->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback)))) return;
    }
    if(effect_screen_before_srv_==UINT_MAX) effect_screen_before_srv_=r_.srv_cpu.alloc();
    if(effect_screen_before_srv_==UINT_MAX) return;
    if(effect_screen_before_generation_!=helper_tex_.generation) {
        r_.dev->CreateShaderResourceView(before,nullptr,r_.srv_cpu.at(effect_screen_before_srv_));
        effect_screen_before_generation_=helper_tex_.generation;
    }
    r_.ensure_open();
    r_.transition(effect_screen_picture_.res.Get(),effect_screen_picture_.state,D3D12_RESOURCE_STATE_RENDER_TARGET);
    D3D12_RESOURCE_STATES colour=D3D12_RESOURCE_STATE_COMMON;
    r_.transition(before,colour,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    r_.transition(world_picture_->res,world_picture_->state,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    look_passes_.tint(r_.rtv_cpu.at(effect_screen_picture_.view),r_.srv_cpu.at(world_picture_->srv),r_.srv_cpu.at(effect_screen_before_srv_),UINT(w),UINT(h),circles);
    r_.transition(before,colour,D3D12_RESOURCE_STATE_COMMON);
    r_.transition(effect_screen_picture_.res.Get(),effect_screen_picture_.state,D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION to{},from{};
    to.pResource=readback.Get(); to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint={DXGI_FORMAT_R32G32B32A32_FLOAT,64,1,1,1024};
    from.pResource=effect_screen_picture_.res.Get(); from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; from.SubresourceIndex=0;
    r_.list->CopyTextureRegion(&to,0,0,0,&from,nullptr);
    invalidate_owned_state();
    effect_screen_pending_.push_back({std::move(readback),r_.pending_value(),std::move(at)});
}
// In the slot (effect_lights_slot): the newest finished measurement read, and the lights turned toward its colours.
void effect_screen_apply() {
    const uint64_t done=r_.completed();
    for(auto i=effect_screen_pending_.begin();i!=effect_screen_pending_.end();) {
        if(i->fence>done) { ++i; continue; }
        const D3D12_RANGE range{0,1024},none{};
        void *p=nullptr;
        if(SUCCEEDED(i->readback->Map(0,&range,&p))) {
            const float *v=static_cast<const float *>(p);
            effect_screen_seen_=std::move(i->at);
            for(size_t k=0;k<effect_screen_seen_.size();++k) {
                auto &s=effect_screen_seen_[k];
                s.rgb[0]=v[4*k]; s.rgb[1]=v[4*k+1]; s.rgb[2]=v[4*k+2]; s.samples=v[4*k+3];
            }
            i->readback->Unmap(0,&none);
        }
        effect_screen_spare_.push_back(std::move(i->readback));
        i=effect_screen_pending_.erase(i);
    }
    effect_light_screen_colour(effect_lights_,effect_screen_seen_);
}
uintptr_t effect_light_actors_[2]{};              // ... its script's caster and target (actors), whose bodies may let its light through
// What each data file's effect was, by the file's number, while its script ran: its group and whose (EffectWho), and the
// frame last seen, so its pieces still fading once the script has ended (owner `ended`) light as it did.
// shortcut: by file number alone, two characters' same effect share one entry; key by the generator copy if that mixes.
struct EffectLeftover { uint32_t group=0, who=0; uint64_t frame=0; uintptr_t actors[2]{}; };
std::unordered_map<uint32_t,EffectLeftover> effect_leftovers_;
int32_t effect_crystal_=-1;                       // the zone's glowing crystal whose picture is being drawn (its flame), -1: none
// What each kind of glowing crystal (what its pictures show, sheet or flat: as look_lamps_frame's kind_of) looks like as
// the game draws it: its draws' colours, weighed (effect_crystal_note), and their weight. For this zone (sun_epoch_).
std::unordered_map<uint64_t,std::array<float,4>> crystal_kind_colours_;
uint32_t effect_light_said_=0,effect_light_draws_=0,effect_light_most_=0;
// The draw's own corners, where the caller has them in memory (a draw from memory, or from a buffer we keep a copy of):
// set around prepare() by the draw calls while such an element draws.
const uint8_t *effect_light_vertices_=nullptr; UINT effect_light_stride_=0,effect_light_vertex_count_=0;
bool effect_light_upload_=false;   // the corners lie in upload memory (a dynamic buffer's slice): read with upload_read
mutable std::vector<uint8_t> effect_light_copy_;   // ... copied out at the draw's first read (effect_light_corner)
mutable bool effect_light_copied_=false;
void effect_light_corners(const void *data,UINT stride,UINT count,bool upload=false) {
    effect_light_vertices_=effect_light_kind_ || effect_crystal_>=0 || effect_flame_>=0 || effect_sea_ ? static_cast<const uint8_t *>(data) : nullptr; effect_light_stride_=stride; effect_light_vertex_count_=count;
    effect_light_upload_=upload; effect_light_copied_=false;
}
// `size` bytes of corner v, `at` bytes in. In upload memory, the draw's first read copies all its corners out in whole
// lines and the rest read the copy, up to 32 KB (past that, copying costs more than the reads it saves: the cover reads
// at most 256 corners).
void effect_light_corner(UINT v,UINT at,void *out,UINT size) const {
    const uint8_t *from=effect_light_vertices_+size_t(v)*effect_light_stride_+at;
    const size_t all=size_t(effect_light_vertex_count_)*effect_light_stride_;
    if(!effect_light_upload_) memcpy(out,from,size);
    else if(all>32768) upload_read(from,out,size);
    else {
        if(!effect_light_copied_) { effect_light_copy_.resize(all); upload_copy(effect_light_vertices_,effect_light_copy_.data(),all); effect_light_copied_=true; }
        memcpy(out,effect_light_copy_.data()+(from-effect_light_vertices_),size);
    }
}
// ... from stream 0's buffer, `first` corners in. (Not stream_vertices(): a draw whose corner count runs past the buffer's
// end, as the game's count for an indexed draw can, still lights by the corners there.)
void effect_light_corners_stream(UINT first,UINT count) {
    effect_light_vertices_=nullptr;
    if((!effect_light_kind_ && effect_crystal_<0 && effect_flame_<0 && !effect_sea_) || !streams_[0].vb || !streams_[0].stride) return;
    const auto &b=streams_[0].vb->buf;
    const uint8_t *bytes=b.dynamic ? b.slice.cpu : (b.shadow.empty() ? nullptr : b.shadow.data());
    const UINT64 from=UINT64(first)*streams_[0].stride;
    if(!bytes || from>=b.size) return;
    effect_light_corners(bytes+from,streams_[0].stride,UINT((std::min)(UINT64(count),(b.size-from)/streams_[0].stride)),b.dynamic);
}
// Each group's strength (Effect Lighting's sliders), 0 for none.
float effect_group_dial(uint32_t group) const {
    const auto &o=look_used_;
    if(group==EffectBodies) return o.lamps_flames ? 1.f : 0.f;   // (Realistic Light Sources' own, not Effect Lighting's)
    if(!o.effect_light) return 0.f;
    switch(group) {
    case EffectSpells: return o.spell_light;   case EffectAbilities: return o.ability_light; case EffectSkills: return o.skill_light;
    case EffectMonsters: return o.monster_light; case EffectPets: return o.pet_light;     case EffectItems: return o.item_light;
    case EffectCrafting: return o.craft_light; case EffectGlows: return o.weapon_light;   case EffectEmotes: return o.emote_light;
    default: return 0.f;
    }
}
bool effect_lights_wanted() const {
    if(!look_used_.lamps_own || !effect_light_tables.clone) return false;
    for(uint32_t g=EffectSpells; g<EffectGroups; ++g) if(effect_group_dial(g)>0.f) return true;
    return false;
}
EffectWho effect_who_of(uintptr_t actor) const {
    const auto &r=GameTime::entity_ranges();
    return effect_who(effect_actor_index(actor),environment_installed_ ? environment_.local_index() : UINT32_MAX,r.players,r.players_end);
}
// An actor's model as its entity's look gives it (0: none), UINT32_MAX: not an actor whose entity names it back (the
// game's own check: effect_doll_owner).
uint32_t effect_actor_model(uintptr_t actor) const {
    if(!scenery_ || !scenery_->registry.entity_layout.appearance) return UINT32_MAX;
    const uintptr_t entity=effect_read_word(actor+0x70);
    if(!entity || effect_read_word(entity+0xa0)!=actor) return UINT32_MAX;
    return uint32_t(effect_read_word(entity+scenery_->registry.entity_layout.appearance))&0xffff;
}
// From the game's element dispatch: the element about to draw (its group and a glow's script kept while it draws), and
// after it.
struct EffectLightNow { uint32_t kind; uintptr_t source, actors[2]; };
EffectLightNow effect_light_enter(uintptr_t element) {
    const EffectLightNow prior{effect_light_kind_,effect_light_source_,{effect_light_actors_[0],effect_light_actors_[1]}};
    effect_light_kind_=0; effect_light_source_=0; effect_light_actors_[0]=effect_light_actors_[1]=0;
    if(!effect_lights_wanted()) return prior;
    EffectSeen s;
    if(!effect_seen(element,s)) return prior;
    uint32_t group=EffectNone; EffectWho who=WhoUnknown;
    if(s.script) {
        const auto &r=GameTime::entity_ranges();
        const auto pet=[&](uintptr_t actor) { const uint32_t i=effect_actor_index(actor); return r.players_end && i!=UINT32_MAX && i>=r.players_end; };
        const bool glow=!s.status && s.links>2 && s.chain[2]==effect_tag("aura");   // (lop0 < aura < the weapon's file)
        // (whose: a doll's owner; the dolls themselves stay the actors whose bodies may let the light through)
        const uintptr_t caster=effect_actor_owner(s.actors[0]),target=effect_actor_owner(s.actors[1]);
        group=effect_group(s.action,s.chain,s.links,glow,s.action==11 ? pet(caster) : !s.action && (pet(caster) || pet(target)));
        who=effect_who_of(caster);
        if(group==EffectGlows || group==EffectEmotes) effect_light_source_=s.script;   // (each character's its own light)
        if(group && s.file) {
            if(effect_leftovers_.size()>=512)   // (the long gone, now and then)
                for(auto i=effect_leftovers_.begin(); i!=effect_leftovers_.end();) i=picture_frame()-i->second.frame>=600 ? effect_leftovers_.erase(i) : std::next(i);
            effect_leftovers_[s.file]={group,uint32_t(who),picture_frame(),{s.actors[0],s.actors[1]}};
        }
        effect_light_actors_[0]=s.actors[0]; effect_light_actors_[1]=s.actors[1];
    } else if(s.ended && s.file) {
        const auto left=effect_leftovers_.find(s.file);
        if(left!=effect_leftovers_.end()) {
            if(picture_frame()-left->second.frame<600) {   // (10 s at 60 FPS)
                group=left->second.group,who=EffectWho(left->second.who);
                effect_light_actors_[0]=left->second.actors[0]; effect_light_actors_[1]=left->second.actors[1];
            }
            else effect_leftovers_.erase(left);
        }
    }
    // A glow its body always wears (effect_body_glow): one light a body (or two: effect_body_part), whoever's effects are on.
    if(!group || group==EffectPets) {
        const uintptr_t body=s.script ? s.actors[0] : s.rides;
        const auto &r=GameTime::entity_ranges();
        const uint32_t model=body && !s.action ? effect_actor_model(body) : UINT32_MAX;
        if(model!=UINT32_MAX && !(look_used_.lamps_crystals && crystal_model(model)) &&
           effect_body_glow(s.script!=0,s.status,s.ended,effect_actor_index(body),r.players,r.players_end,s.file,model)) {
            group=EffectBodies; who=WhoUnknown; effect_light_source_=body+effect_body_part(model,s.links>1 ? s.chain[1] : 0); effect_light_actors_[0]=body; effect_light_actors_[1]=0;
        }
    }
    if(!group || !(effect_group_dial(group)>0.f) || !effect_who_lights(who,look_used_.effect_mine,look_used_.effect_players,look_used_.effect_others)
       || (group!=EffectGlows && effect_ground_painted(element))) { effect_light_source_=0; return prior; }
    effect_light_kind_=group;
    return prior;
}
void effect_light_leave(const EffectLightNow &prior) {
    effect_light_kind_=prior.kind; effect_light_source_=prior.source; effect_light_actors_[0]=prior.actors[0]; effect_light_actors_[1]=prior.actors[1];
}
// ... and whether it is a glowing crystal's picture (its generator a placed picture of the zone painted as a crystal),
// while crystals give light: its flame, -1 none.
int32_t effect_crystal_enter(uintptr_t element) {
    const int32_t prior=effect_crystal_;
    effect_crystal_=-1;
    if(look_used_.lamps_crystals && look_used_.lamps_own && scenery_ && scenery_->registry.lamps) {
        const int32_t f=LampRegistry::flame_of(effect_generator(element));
        const auto &flames=scenery_->registry.lamps->flames();
        if(f>=0 && size_t(f)<flames.size() && flames[size_t(f)].glow==GlowCrystal) effect_crystal_=f;
    }
    return prior;
}
// Flame-first lamps (lamps_flames, a trial): a flame or lamp of the whole game's list (LampFlame::lamp) whose picture is
// being drawn (its flame; -1: none), and each such flame as the game last drew it, by its number, for this zone
// (sun_epoch_): the frame, the colour its draws added (its texture's mean times the game's colour factors and its
// opacity; summed over the frame's draws), the brightest of them (`now`: its strongest channel), where its draws'
// corners are in the world, from its own place (`off`: their middle, eased over its draws; `placed` once there is one.
// The game sets a picture's place and draws its shape from there, and the shape need not be round it: Aht Urhgan
// Whitegate's hanging lamps are drawn a unit below their place, its pillars' fires 10.9 units above theirs, on the
// ground), and how far the corners have reached from that middle (`size`: the farthest times the square root of two,
// which is the side of a square card whichever way the card or the camera is turned; 0 while no draw had its corners
// in memory). `elsewhere`: its draws that were not at that place (the game draws some pictures at several places:
// two of Aht Urhgan Whitegate's wall lamps, whose draws' middle lay 8 units from their place and spread 20 units; the
// lamp is lit at the first place drawn, and a draw more than its size from there, or 2 units, counts neither for its
// place nor for its size).
// `missed`: how long
// the game has run it in view without drawing it, in seconds (a fire's pictures come in bursts); `seen_from`: the farthest from the camera it has been drawn
// (look_lamps_frame).
int32_t effect_flame_=-1;
// The sea the game draws past the water it marks (Water (Trial): water_map.hpp's WaterSheets): the generator of the
// zone's own placed picture being drawn, while it is one whose draws are still looked at (0: none), and each such
// generator's draws looked at in its first three frames drawn (for the zone's water map's generation).
uintptr_t effect_sea_=0;
struct SeaSeen { uint64_t frame=0,again=0,peek=UINT64_MAX-1; uint8_t frames=0; };   // (again: not looked at before this frame; peek: effect_sea_peek's last)
// An indexed draw's indices, from its first (null where they are not in memory we read), and what its first corner is
// called there; set round prepare() while such a picture draws.
struct SeaIndices { bool indexed=false,wide=false; const uint8_t *at=nullptr; size_t count=0; UINT first=0; } effect_sea_indices_;
void effect_sea_indexed(UINT start,UINT first) {
    if(!effect_sea_) return;
    const auto &b=ib_->buf; const bool wide=ib_->format==D3DFMT_INDEX32; const size_t size=wide ? 4 : 2,whole=b.dynamic ? 0 : b.shadow.size()/size;
    effect_sea_indices_={true,wide,start<whole ? b.shadow.data()+start*size : nullptr,start<whole ? whole-start : 0,first};
}
std::unordered_map<uintptr_t,SeaSeen> effect_sea_seen_; uint64_t effect_sea_zone_=UINT64_MAX; unsigned effect_sea_said_=0;
// A zone's sheet the game hides at this distance, run all the same until its draws have been looked at (effect_distance):
// the water far from the character has its height from it, as under the sheets the game draws. What it draws meanwhile is
// left out of the picture (effect_sea_hidden_, in prepare).
bool effect_sea_hidden_=false;
bool effect_sea_peek(uintptr_t element) {
    if(!look_used_.water || stereo_.mode || !scenery_ || scenery_->registry.water_map.empty() || effect_sea_zone_!=scenery_->registry.water_generation) return false;   // (none looked at in VR)
    const uintptr_t g=effect_generator(element);
    if(!g) return false;
    const auto [found,fresh]=effect_sea_seen_.try_emplace(g);
    SeaSeen &seen=found->second;
    if(fresh && !LampRegistry::zone_picture(g)) seen.frames=3;
    if(seen.frames>=3 || r_.frame<seen.again) return false;
    seen.peek=r_.frame;
    return true;
}
uintptr_t effect_sea_enter(uintptr_t element) {
    const uintptr_t prior=effect_sea_;
    effect_sea_=0; effect_sea_hidden_=false;
    if(!look_used_.water || !scenery_ || scenery_->registry.water_map.empty()) return prior;
    if(effect_sea_zone_!=scenery_->registry.water_generation) { effect_sea_seen_.clear(); effect_sea_zone_=scenery_->registry.water_generation; if(scenery_->registry.water_sheet_list.empty()) effect_sea_said_=0; }
    const uintptr_t g=effect_generator(element);
    if(!g) return prior;
    const auto found=effect_sea_seen_.find(g);
    effect_sea_hidden_=found!=effect_sea_seen_.end() && found->second.peek+1>=r_.frame && found->second.peek<=r_.frame;
    if(found!=effect_sea_seen_.end() && found->second.frames>=3 && found->second.frame!=r_.frame) return prior;
    if(found!=effect_sea_seen_.end() && r_.frame<found->second.again) return prior;
    if(LampRegistry::zone_picture(g)) effect_sea_=g;
    else effect_sea_seen_[g].frames=3;   // (not one: never looked at again)
    return prior;
}
// One draw of such a picture into the world picture (Device::prepare): a sheet lying level (its corners within 0.05 of
// one height), at least 32 units each way, within a unit of a level the zone's water gives, is the sea there. One of any
// size over water the zone's file gives no height gives it its own (SceneRegistry::note_water_body), level to half a unit:
// the steam and rings on a spring lie over it.
void effect_sea_note(D3DPRIMITIVETYPE type,UINT primitives) {
    SeaSeen &seen=effect_sea_seen_[effect_sea_];
    if(seen.frame!=r_.frame) { seen.frame=r_.frame; ++seen.frames; }
    if(glow_view_frame_!=r_.frame || !effect_light_vertices_ || effect_light_vertex_count_<3 || (vs_&0x80000000) ||
       (vs_&D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW || effect_light_stride_<12) return;
    using namespace DirectX;
    XMVECTOR det;
    const XMMATRIX to=XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[10]))*XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[0]))*
        XMMatrixInverse(&det,XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&glow_view_)));
    WaterSheet s{0,1e30f,1e30f,-1e30f,-1e30f};
    float low=1e30f,high=-1e30f;
    static float points[1024][2];
    size_t count=0;
    for(UINT v=0,step=(effect_light_vertex_count_+1023)/1024;v<effect_light_vertex_count_ && count<1024;v+=step) {
        XMFLOAT3 p; effect_light_corner(v,0,&p,12);
        XMFLOAT3 w; XMStoreFloat3(&w,XMVector3TransformCoord(XMLoadFloat3(&p),to));
        if(!(std::isfinite(w.x) && std::isfinite(w.y) && std::isfinite(w.z))) return;
        low=(std::min)(low,w.y); high=(std::max)(high,w.y);
        s.x0=(std::min)(s.x0,w.x); s.z0=(std::min)(s.z0,w.z); s.x1=(std::max)(s.x1,w.x); s.z1=(std::max)(s.z1,w.z);
        points[count][0]=w.x; points[count][1]=w.z; ++count;
    }
    auto &scene=scenery_->registry;
    s.height=0.5f*(low+high);
    if(!(high-low<0.5f) || s.x1-s.x0<4 || s.z1-s.z0<4) return;
    water_sheet_whole_lake(s);
    // Its shape: its triangles by its corners' alpha. (Corners past the first 16,384, or indices we cannot read: its box.)
    const bool sea=high-low<0.05f && s.x1-s.x0>=32 && s.z1-s.z0>=32;
    if(scene.water_map.unlevelled.empty() && (!sea || scene.water_sheet_keys.count(scene.water_sheet_key(s)))) return;   // (nothing new in it)
    const UINT triangles=type==D3DPT_TRIANGLELIST || type==D3DPT_TRIANGLESTRIP || type==D3DPT_TRIANGLEFAN ? primitives : 0;
    if(triangles && effect_light_vertex_count_<=16384 && (!effect_sea_indices_.indexed || (effect_sea_indices_.at && index_count(type,primitives)<=effect_sea_indices_.count))) {
        const UINT colour=(vs_&D3DFVF_POSITION_MASK)==D3DFVF_XYZ && (vs_&D3DFVF_DIFFUSE) ? 12u+((vs_&D3DFVF_NORMAL) ? 12u : 0u)+((vs_&D3DFVF_PSIZE) ? 4u : 0u) : 0u;
        std::vector<WaterSheetCorner> corners(effect_light_vertex_count_);
        for(UINT v=0;v<effect_light_vertex_count_;++v) {
            XMFLOAT3 p; effect_light_corner(v,0,&p,12);
            XMFLOAT3 w; XMStoreFloat3(&w,XMVector3TransformCoord(XMLoadFloat3(&p),to));
            uint32_t c=0xFF000000u; if(colour && colour+4<=effect_light_stride_) effect_light_corner(v,colour,&c,4);
            corners[v]={w.x,w.z,float(c>>24)/255};
        }
        water_sheet_shape(s,corners,triangles,[&](size_t i) {
            const size_t t=i/3,k=i%3,n=type==D3DPT_TRIANGLELIST ? i : type==D3DPT_TRIANGLESTRIP ? t+k : k ? t+k : 0;
            const auto &from=effect_sea_indices_;
            if(!from.indexed) return n;
            uint32_t at=0; memcpy(&at,from.at+n*(from.wide ? 4 : 2),from.wide ? 4 : 2);
            return size_t(at)-from.first;
        });
    }
    // (its colour factor's alpha, which each of the game's sheets fades by: an eighth and more on those that show; one that
    // does not is looked at again every 64 frames, as it may come up: Ro'Maeve's water by the moon)
    const bool shown=(rs_[D3DRS_TEXTUREFACTOR]>>24)>=32;
    const auto water=scene.note_water_body(s,shown);
    if(water.changed && effect_sea_said_<16)
        log("native: water: the game's sheet at %.2f over %.0f %.0f to %.0f %.0f %s%s",s.height,s.x0,s.z0,s.x1,s.z1,
            shown ? "gives the water under it its height (the zone's file gives none)" : "does not show: no water under it now",
            ++effect_sea_said_==16 ? "; no more said this zone" : "");
    if(!shown && !scene.water_map.unlevelled.empty()) seen.frames=0,seen.again=r_.frame+64;
    // (a strip narrower than 32 units is a wave along a shore, not the sea: Valkurm's at 3.87, 24 wide, lay on its beach;
    // the surface of a body that has its height from it is the water there at any size, its mirror whole over a bed a hair
    // under it: the Chocobo Circuit's sea)
    if(water.body) { if(!(high-low<0.05f)) return; }
    else if(!sea) return;
    bool near_level=false;
    for(const float l:scene.water_map.marked) near_level=near_level || std::fabs(l-s.height)<=1.f;
    if(!water.body && (!near_level || !water_sheet_past_marked(scene.water_map,points,count,s.height))) return;
    if(!water.body) water_sheet_open(s);
    if(!scene.note_water_sheet(s)) return;
    if(effect_sea_said_<16) log("native: water: the game's sea sheet at %.2f over %.0f %.0f to %.0f %.0f taken as water (%zu sheets, the map %d x %d squares of %.0f units)%s",
        s.height,s.x0,s.z0,s.x1,s.z1,scene.water_sheet_list.size(),scene.water_sheets.width,scene.water_sheets.height,WaterSheets::kCell,++effect_sea_said_==16 ? "; no more said this zone" : "");
}
struct FlameDrawn { uint64_t frame=0; float colour[3]{},now=0,size=0,seen_from=0,missed=0,off[3]{}; bool placed=false; uint32_t elsewhere=0; };
std::unordered_map<uint32_t,FlameDrawn> flame_drawn_;
int32_t effect_flame_enter(uintptr_t element) {
    const int32_t prior=effect_flame_;
    effect_flame_=-1;
    if(look_used_.lamps_flames && look_used_.lamps_own && scenery_ && scenery_->registry.lamps) {
        const int32_t f=LampRegistry::flame_of(effect_generator(element));
        const auto &flames=scenery_->registry.lamps->flames();
        if(f>=0 && size_t(f)<flames.size() && (flames[size_t(f)].lamp || flames[size_t(f)].glow_kind>=0)) effect_flame_=f;   // (or a glow: glow_table.hpp)
    }
    return prior;
}
// One draw of such a flame's picture into the world picture (Device::prepare).
void effect_flame_note() {
    const auto &flames=scenery_->registry.lamps->flames();
    if(size_t(effect_flame_)>=flames.size() || glow_view_frame_!=r_.frame) return;
    const LampFlame &f=flames[size_t(effect_flame_)];
    float colour[3],amount,corner_alpha;
    if(!effect_draw_colour(colour,amount,corner_alpha)) return;
    // (a glow's picture that takes light away, a teleporter's, leaves its opposite colour on the ground)
    if(!f.lamp && rs_[D3DRS_BLENDOP]==D3DBLENDOP_REVSUBTRACT) {
        const float most=(std::max)(colour[0],(std::max)(colour[1],colour[2]));
        for(float &c:colour) c=most-c;
    }
    FlameDrawn &d=flame_drawn_[f.id];
    if(d.frame!=r_.frame) { d.frame=r_.frame; d.now=0; d.colour[0]=d.colour[1]=d.colour[2]=0; }
    for(int i=0;i<3;++i) { d.colour[i]+=colour[i]*amount; d.now=(std::max)(d.now,colour[i]*amount); }
    // Its corners in the world (as effect_light_note takes a spell's), those within 16 units of the flame's own place
    // (the widest lamp there is; up to 64 of them, evenly spread).
    if(!effect_light_vertices_ || effect_light_vertex_count_<3 || (vs_&0x80000000) || (vs_&D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW || effect_light_stride_<12) return;
    using namespace DirectX;
    XMVECTOR det;
    const XMMATRIX to=XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[10]))*XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[0]))*
        XMMatrixInverse(&det,XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&glow_view_)));
    XMFLOAT3 from[64]; UINT n=0; float sum[3]{};
    for(UINT v=0,step=(effect_light_vertex_count_+63)/64;v<effect_light_vertex_count_ && n<64;v+=step) {
        XMFLOAT3 p; effect_light_corner(v,0,&p,12);
        XMFLOAT3 w; XMStoreFloat3(&w,XMVector3TransformCoord(XMLoadFloat3(&p),to));
        const XMFLOAT3 o{w.x-f.at.x,w.y-f.at.y,w.z-f.at.z};
        if(!(o.x*o.x+o.y*o.y+o.z*o.z<=16.f*16.f)) continue;   // (also one that is no number)
        from[n++]=o; sum[0]+=o.x; sum[1]+=o.y; sum[2]+=o.z;
    }
    if(!n) return;
    const float middle[3]{sum[0]/float(n),sum[1]/float(n),sum[2]/float(n)};
    if(d.placed) {
        const float x=middle[0]-d.off[0],y=middle[1]-d.off[1],z=middle[2]-d.off[2],within=(std::max)(2.f,d.size);   // (`near` is a macro of windows.h)
        if(x*x+y*y+z*z>within*within) { ++d.elsewhere; return; }
    }
    for(int i=0;i<3;++i) d.off[i]=d.placed ? d.off[i]+(middle[i]-d.off[i])*0.05f : middle[i];
    d.placed=true;
    float farthest=0;
    for(UINT i=0;i<n;++i) {
        const float x=from[i].x-d.off[0],y=from[i].y-d.off[1],z=from[i].z-d.off[2];
        farthest=(std::max)(farthest,x*x+y*y+z*z);
    }
    d.size=(std::max)(d.size,sqrtf(2*farthest));
}
// How much one draw covers, the opacity its alpha stages give it (the colour factor's alpha and its corners'
// alpha, where a stage reads them) times its size in the world (the two longest sides of the box round its corners, at
// most 100 square units); -1 without its corners in memory. `to` takes its corners into the world; `mid` gets the middle
// of the box round them (left as it was without them). Times 1.1, so Fire's pieces add up to what they did (measured in
// game over 36 spells, 11 job abilities and 7 weapon skills: the mean over Fire's own part).
float effect_light_cover(const DirectX::XMMATRIX &to,float corner_alpha,float mid[3]) const {
    if(!effect_light_vertices_ || effect_light_vertex_count_<3 || (vs_&0x80000000) || (vs_&D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW || effect_light_stride_<12)
        return -1;
    bool factor=false,corners=false;
    for(unsigned s=0;s<2;++s) {
        const DWORD op=tss_[s][D3DTSS_ALPHAOP];
        if(op==D3DTOP_DISABLE) break;
        for(const auto arg:{D3DTSS_ALPHAARG1,D3DTSS_ALPHAARG2}) {
            if((arg==D3DTSS_ALPHAARG1 && op==D3DTOP_SELECTARG2) || (arg==D3DTSS_ALPHAARG2 && op==D3DTOP_SELECTARG1)) continue;
            const DWORD from=tss_[s][arg]&D3DTA_SELECTMASK;
            factor=factor || from==D3DTA_TFACTOR; corners=corners || from==D3DTA_DIFFUSE;
        }
    }
    using namespace DirectX;
    float lo[3]{FLT_MAX,FLT_MAX,FLT_MAX},hi[3]{-FLT_MAX,-FLT_MAX,-FLT_MAX};
    for(UINT v=0,step=(std::max)(1u,effect_light_vertex_count_/256);v<effect_light_vertex_count_;v+=step) {
        XMFLOAT3 p; effect_light_corner(v,0,&p,12);
        XMFLOAT3 w; XMStoreFloat3(&w,XMVector3TransformCoord(XMLoadFloat3(&p),to));
        const float c[3]{w.x,w.y,w.z};
        for(int i=0;i<3;++i) { lo[i]=(std::min)(lo[i],c[i]); hi[i]=(std::max)(hi[i],c[i]); }
    }
    if(std::isfinite(lo[0]+lo[1]+lo[2]+hi[0]+hi[1]+hi[2])) for(int i=0;i<3;++i) mid[i]=(lo[i]+hi[i])/2;
    float side[3]{hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]};
    std::sort(side,side+3,std::greater<float>());
    const float area=side[0]*side[1];
    if(!std::isfinite(area)) return -1;
    return 1.1f*(factor ? float(rs_[D3DRS_TEXTUREFACTOR]>>24)/255 : 1.f)*(corners ? corner_alpha : 1.f)*(std::min)(area,100.f);
}
// One draw of such an element into the world picture (Device::prepare).
void effect_light_note(UINT primitives) {
    if(!effect_light_kind_ || !rs_[D3DRS_ALPHABLENDENABLE] || rs_[D3DRS_DESTBLEND]!=D3DBLEND_ONE || !tex_[0] || glow_view_frame_!=r_.frame) return;
    using namespace DirectX;
    XMVECTOR det;
    const XMMATRIX back=XMMatrixInverse(&det,XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&glow_view_)));
    if(effect_lights_frame_!=r_.frame) {
        effect_lights_frame_=r_.frame; effect_lights_.clear();
        XMFLOAT3 eye; XMStoreFloat3(&eye,XMVector3TransformCoord(XMVectorZero(),back));
        effect_lights_eye_[0]=eye.x; effect_lights_eye_[1]=eye.y; effect_lights_eye_[2]=eye.z;
    }
    // Where the draw's own origin lands: through its world and view matrices into the camera's space, then by this
    // frame's main camera back into the world (the game places some effects in the camera's space with a plain view).
    XMMATRIX world=XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[10]));
    const XMMATRIX view=XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4 *>(&xf_[0]));
    // A card the game pushed out to the camera's near depth (note_flame_card: one beside or just behind the camera, as a
    // weapon's glow round a character the camera brushes past) counts at its own place: from where it was drawn, the
    // light landed tens to hundreds of units off along the eye's line, a light that flew across the view as the camera
    // turned (the retail video of December 20, 2026). A push not known gives no light.
    if(flame_card_.kind) {
        XMFLOAT4X4 drawn,put;
        memcpy(&drawn,&xf_[10],64);
        if(flame_card_.kind==2 || !card_draw_world(drawn,flame_card_.built,flame_card_.card,put)) return;
        world=XMLoadFloat4x4(&put);
    }
    const XMVECTOR seen=XMVector3TransformCoord(XMVectorZero(),world*view);
    if(!(XMVectorGetX(XMVector3LengthSq(seen))>0.25f)) return;   // (at the eye itself: a draw whose corners carry their own places)
    XMFLOAT3 at; XMStoreFloat3(&at,XMVector3TransformCoord(seen,back));
    if(!std::isfinite(at.x+at.y+at.z)) return;
    float colour[3],amount,corner_alpha;
    if(!effect_draw_colour(colour,amount,corner_alpha)) return;
    amount*=(std::min)(float(primitives),64.f)/8;   // (a burst of many sprites counts for more than one card)
    float mid[3]{at.x,at.y,at.z};
    amount=(std::max)(amount,effect_light_cover(world*view*back,corner_alpha,mid));   // (whichever is more)
    at={mid[0],mid[1],mid[2]};   // (the draw counts where it draws, not at its origin)
    // (a body's glow by all it adds, however dark its picture's mean: a portal's is a small bright core on black)
    if(!(colour[0]+colour[1]+colour[2]>(effect_light_kind_==EffectBodies ? 0.f : 0.02f)) || !(amount>0)) return;
    if(effect_light_kind_==EffectBodies && rs_[D3DRS_BLENDOP]!=D3DBLENDOP_ADD) return;
    ++effect_light_draws_;
    const float where[3]{at.x,at.y,at.z};
    effect_light_add(effect_lights_,where,colour,amount,effect_light_kind_,effect_light_source_,effect_lights_eye_,effect_lights_most(),
                     effect_light_actors_);
}
// One draw of a glowing crystal's picture into the world picture (Device::prepare): its colour into its kind's
// (crystal_kind_colours_), until the kind is well known.
void effect_crystal_note(UINT primitives) {
    const auto &flames=scenery_->registry.lamps->flames();
    if(size_t(effect_crystal_)>=flames.size()) return;
    const LampFlame &f=flames[size_t(effect_crystal_)];
    auto &kind=crystal_kind_colours_[uint64_t(f.shown)|(uint64_t(f.sheet)<<32)];
    if(kind[3]>=200.f) return;   // (well known: no more to learn)
    float colour[3],amount,corner_alpha;
    if(!effect_draw_colour(colour,amount,corner_alpha)) return;
    amount*=(std::min)(float(primitives),64.f)/8;
    if(!(colour[0]+colour[1]+colour[2]>0.02f) || !(amount>0)) return;
    for(int i=0;i<3;++i) kind[i]+=colour[i]*amount;
    if((kind[3]+=amount)>=200.f) {
        const float most=(std::max)(kind[0],(std::max)(kind[1],kind[2]));
        char shown[5]; for(unsigned i=0;i<4;++i) { const char c=char((f.shown>>(8*i))&255); shown[i]=c>=32 && c<=126 ? c : '?'; } shown[4]=0;
        log("native: lamps you see: crystals showing %s (%s) are drawn in colour (%.2f %.2f %.2f): their light's",shown,f.sheet ? "sheet" : "picture",
            kind[0]/most,kind[1]/most,kind[2]/most);
    }
}
// The colour one effect draw adds: its texture's mean (weighed by its alpha) times the game's colour factor where a stage
// reads it, and its corners' own colours; `amount` its opacity from those, `corner_alpha` its corners' alone. False: no
// texture.
bool effect_draw_colour(float colour[3],float &amount,float &corner_alpha) {
    if(!tex_[0] || tex_[0]->GetType()!=D3DRTYPE_TEXTURE) return false;
    const uint32_t mean=texture_colour(static_cast<Texture8 *>(tex_[0])->img,true,0x808080);
    colour[0]=float((mean>>16)&255)/255; colour[1]=float((mean>>8)&255)/255; colour[2]=float(mean&255)/255;
    amount=1; corner_alpha=1;
    bool factor=false;
    for(unsigned s=0;s<2;++s) for(const auto arg:{D3DTSS_COLORARG1,D3DTSS_COLORARG2}) factor=factor || (tss_[s][arg]&D3DTA_SELECTMASK)==D3DTA_TFACTOR;
    if(factor) {
        const DWORD f=rs_[D3DRS_TEXTUREFACTOR];
        colour[0]*=float((f>>16)&255)/255; colour[1]*=float((f>>8)&255)/255; colour[2]*=float(f&255)/255; amount=float(f>>24)/255;
    }
    // The corners' own colours (a fixed-function draw with a diffuse colour: after the position, the normal and the
    // point size), up to 32 of them, evenly spread.
    if(effect_light_vertices_ && effect_light_vertex_count_ && !(vs_&0x80000000) && (vs_&D3DFVF_DIFFUSE)) {
        UINT at_colour=0;
        switch(vs_&D3DFVF_POSITION_MASK) {
        case D3DFVF_XYZ: at_colour=12; break;
        case D3DFVF_XYZRHW: case D3DFVF_XYZB1: at_colour=16; break;
        case D3DFVF_XYZB2: at_colour=20; break;
        case D3DFVF_XYZB3: at_colour=24; break;
        case D3DFVF_XYZB4: at_colour=28; break;
        case D3DFVF_XYZB5: at_colour=32; break;
        }
        if(vs_&D3DFVF_NORMAL) at_colour+=12;
        if(vs_&D3DFVF_PSIZE) at_colour+=4;
        if(at_colour && at_colour+4<=effect_light_stride_) {
            const UINT step=(std::max)(1u,effect_light_vertex_count_/32);
            float sum[4]{}; UINT n=0;
            for(UINT v=0;v<effect_light_vertex_count_;v+=step,++n) {
                DWORD c; effect_light_corner(v,at_colour,&c,4);
                sum[0]+=float((c>>16)&255); sum[1]+=float((c>>8)&255); sum[2]+=float(c&255); sum[3]+=float(c>>24);
            }
            if(n) { for(int i=0;i<3;++i) colour[i]*=sum[i]/(255*n); corner_alpha=sum[3]/(255*n); amount*=corner_alpha; }
        }
    }
    return true;
}
// Into the hand-off's lamps, after the lamps and torches, the nearest the camera first (where the lamps leave too little
// room): each as a spell's light (kind 3: a ball of light on the characters within it, look_lamps.hlsli's spell_ball),
// a weapon's glow as a light of our own (kind 2: its point is inside its wielder, and a ball lit the wielder whole in the
// glow's colour, Ukonvasara's a solid red: it lights what is around them), its colour kept and its strength by what was drawn there (1 at the most), times its dial (a weapon's glow:
// its group's: effect_group_dial); its light reaches `spell_reach` units. A job emote's light gives a surface at most half
// its colour (Slot::lamp_peak), kept a unit over its character's feet (effect_lights_own): a unit over the floor it lit the
// floor under the character at its full colour, Monk's a solid gold, Rune Fencer's pure white (issue 221); what is
// farther away, lit at less than that, is lit as before.
void effect_lights_slot(look::Slot &slot) {
    if(effect_lights_frame_==r_.frame) effect_screen_apply();
    if(effect_lights_frame_!=r_.frame || effect_lights_.empty() || !(slot.lamp_gain>0 || slot.lamp_direct>0) || !effect_lights_wanted()) return;
    std::sort(effect_lights_.begin(),effect_lights_.end(),[this](const EffectLight &a,const EffectLight &b) {
        return effect_light_distance2(a,effect_lights_eye_)<effect_light_distance2(b,effect_lights_eye_);
    });
    uint32_t added=0,glows=0;
    effect_lamp_lights_.clear();
    for(const auto &l:effect_lights_) {
        if(slot.lamp_count>=look::max_lamps) break;
        const float most=(std::max)(l.colour[0],(std::max)(l.colour[1],l.colour[2]));
        const float dial=effect_group_dial(l.kind);
        if(!(most>0) || !(dial>0)) continue;
        // (3 at the census's median weight, 11; the square root, from a quarter to two and a half times that)
        // (a body's glow has no least: an eye's glint is no lamp)
        // (its second light, half a unit over the ground, at four tenths: at all of it the ground went white)
        const float power=3.f*dial*(l.source&1 ? 0.4f : 1.f)*std::clamp(std::sqrt(l.weight/11.f),l.kind==EffectBodies ? 0.f : .25f,2.5f)/most;
        glows+=l.source!=0;
        const uint32_t i=slot.lamp_count++;
        slot.lamp[i]={{l.at[0],l.at[1],l.at[2]},look_used_.spell_reach,{l.colour[0]*power,l.colour[1]*power,l.colour[2]*power},0.3f};
        if(l.kind==EffectEmotes) slot.lamp_peak[i]=128;   // (half)
        slot.lamp_kinds[i/16]|=(l.source ? 2u : 3u)<<(2*(i%16));
        static constexpr const char *kGroupNames[EffectGroups]{"effect","spell","ability","weapon skill","monster","pet","item","crafting","weapon glow","job emote","creature"};
        snprintf(slot_lamp_names_[i],sizeof slot_lamp_names_[i],"%s",l.kind<EffectGroups ? kGroupNames[l.kind] : "effect");
        if(l.actors[0] || l.actors[1]) effect_lamp_lights_.push_back({i,uint32_t(&l-effect_lights_.data())});
        ++added;
    }
    if(added>effect_light_most_ && added>=8)   // a new most (from 8 up), to see how full a busy frame gets
        log("native: effect light: frame %llu: %u lights, the most yet (of at most %zu), from %u draws",
            static_cast<unsigned long long>(r_.frame),added,effect_lights_most(),effect_light_draws_);
    effect_light_most_=(std::max)(effect_light_most_,added);
    if(added && effect_light_said_<24) {   // the first few, for a look at what it found
        const auto &l=effect_lights_.front();
        ++effect_light_said_;
        log("native: effect light: frame %llu: %u lights (%u weapon glows) from %u draws; the nearest: kind %u at (%.2f %.2f %.2f), colour (%.2f %.2f %.2f), weight %.2f",
            static_cast<unsigned long long>(r_.frame),added,glows,effect_light_draws_,l.kind,l.at[0],l.at[1],l.at[2],l.colour[0],l.colour[1],l.colour[2],l.weight);
    }
    effect_light_draws_=0;
}
// Which body lets each effect's light through (Slot::lamp_own), once this frame's bodies are listed: of its caster's and
// target's, the one standing nearest the light, which sits inside it (the middle of what it draws: a spell on its
// target, a glow in its wielder). Blocking it, that body threw its own shadow on the ground and walls round it; every
// other character's body still blocks it. A job emote's light stays at least a unit over where that body stands (+y is
// down): Rune Fencer's circle put the middle of what it draws on the floor, which it lit on one side of a hard line.
std::vector<std::pair<uint32_t,uint32_t>> effect_lamp_lights_;   // this frame's: (lamp, light in effect_lights_)
void effect_lights_own(look::Slot &slot) {
    if(effect_lights_frame_!=r_.frame) return;
    const auto &cast=sun_body_pool_.cast();
    const size_t bodies=(std::min)(cast.size(),size_t(slot.bodies));
    uint32_t owned=0,glows=0,glows_owned=0;
    for(const auto &[lamp,light]:effect_lamp_lights_) {
        if(lamp>=slot.lamp_count || light>=effect_lights_.size()) continue;
        const auto &l=effect_lights_[light];
        float nearest=1e30f,stands=0;
        for(size_t b=0;b<bodies;++b) {
            if(!cast[b].actor || (cast[b].actor!=l.actors[0] && cast[b].actor!=l.actors[1])) continue;
            const float dx=cast[b].at.x-l.at[0],dy=cast[b].at.y-l.at[1],dz=cast[b].at.z-l.at[2],d2=dx*dx+dy*dy+dz*dz;
            if(d2<nearest) nearest=d2,slot.lamp_own[lamp]=uint8_t(b),stands=cast[b].at.y;
        }
        if(l.kind==EffectEmotes && nearest<1e30f) slot.lamp[lamp].at[1]=(std::min)(slot.lamp[lamp].at[1],stands-1.f);
        owned+=nearest<1e30f; glows+=l.source!=0; glows_owned+=l.source && nearest<1e30f;
    }
    if(!effect_lamp_lights_.empty() && effect_own_said_<24 && r_.frame-effect_own_said_at_>=60) {   // (a few, a second apart)
        ++effect_own_said_; effect_own_said_at_=r_.frame;
        log("native: effect light: frame %llu: %u of %zu lights pass their own character's body (%u of %u weapon glows), of %zu bodies",
            static_cast<unsigned long long>(r_.frame),owned,effect_lamp_lights_.size(),glows_owned,glows,bodies);
    }
}
uint32_t effect_own_said_=0; uint64_t effect_own_said_at_=0;
