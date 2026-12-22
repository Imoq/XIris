// Private 03.2. Included by device.cpp inside xi12::native. The four FFXI
// draw interfaces and their matching signatures are from AlgarDude's
// FrameTamer 1.02 (GPL-3.0, see THIRD_PARTY_NOTICES.md). XIris owns the
// device check, the visibility query and both presentation boundaries.
static thread_local EarlyCycle *early_cycle=nullptr;
bool background_skipping() { return early_cycle && early_cycle->skip; }
void background_visibility_hit(bool reused) {
    if (background_skipping()) {
        detail_hit(BackgroundDetail::Visibility);
        ++early_cycle->queries;
        early_cycle->reused+=unsigned(reused);
    }
}

namespace early_client {
using Scene=void (__thiscall *)(void *,int);
using Model=int (__thiscall *)(void *,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t *,uint32_t *);
using Ui=HRESULT (__thiscall *)(void *,uint32_t,uint32_t,uint32_t);
using UiUp=HRESULT (__thiscall *)(void *,uint32_t,uint32_t,uint32_t,uint32_t);
enum Site { SceneBody, ModelBody, Text, TextUp, Count };
static game::Detour sites[Count]{};
static Device *owner=nullptr;
static HMODULE module=nullptr;
static thread_local Device *local_device=nullptr;

static int64_t trial_now() {
    LARGE_INTEGER q{};
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}
static void __fastcall scene(void *object,void *,int draw) {
    auto *const f=early_cycle;
    if (f) {
        const bool alternate=(static_cast<const uint8_t *>(object)[4]&4u)==0;
        f->observe(draw!=0,alternate);
        if (f->cpu && f->scenes==1) f->cpu->mark(BackgroundCpu::Scene);
        if (f->skip) {
            draw=0;
            if (f->scenes==1) f->scene_begin=trial_now();
        }
    }
    reinterpret_cast<Scene>(sites[SceneBody].trampoline)(object,draw);
    if (f && early_cycle==f && f->scenes==1) {
        if (f->skip) f->scene_end=trial_now();
        if (f->cpu) f->cpu->mark(BackgroundCpu::SceneEnd);
    }
}
static int __fastcall model(void *object,void *,uint32_t a,uint32_t b,uint32_t c,uint32_t d,uint32_t *vertices,uint32_t *indices) {
    if (background_skipping() && vertices && indices) {
        detail_hit(BackgroundDetail::Model);
        ++early_cycle->models;
        *vertices=0;
        *indices=0;
        return 0;
    }
    return reinterpret_cast<Model>(sites[ModelBody].trampoline)(object,a,b,c,d,vertices,indices);
}
static HRESULT __fastcall text(void *object,void *,uint32_t a,uint32_t b,uint32_t c) {
    if (!background_skipping()) return reinterpret_cast<Ui>(sites[Text].trampoline)(object,a,b,c);
    detail_hit(BackgroundDetail::Ui);
    ++early_cycle->ui;
    return D3D_OK;
}
static HRESULT __fastcall text_up(void *object,void *,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    if (!background_skipping()) return reinterpret_cast<UiUp>(sites[TextUp].trampoline)(object,a,b,c,d);
    detail_hit(BackgroundDetail::Ui);
    ++early_cycle->ui;
    return D3D_OK;
}

struct DrawSites {
    uintptr_t at[Count]{};
    // Observe the argument before either path. XIris's general install()
    // cannot move the entry conditional. Use only install_scene_draw here.
    bool locate(const ClientText &image) {
        const auto entry=image.find("F6 41 04 04 74 19 8B 44 24 04 C6 05");
        if (!entry || !image.contains(entry,32) || !image.data_operand(entry+12,1)) return false;
        at[SceneBody]=entry;
        at[ModelBody]=image.find("83 EC 50 53 55 56 57 8B D9 6A 00 89");
        static constexpr char shared[]="83 EC 08 8D 44 24 00 56 8B F1 8D 4C 24 08 50 51 8B CE E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 53 55 57 8B BE 10 08 00 00 8B CE C7 86 10 08 00 00 00 00 00 00 E8 ?? ?? ?? ?? 8B 5C 24 ";
        at[Text]=image.find((std::string(shared)+"24 8B 46 0C").c_str());
        at[TextUp]=image.find((std::string(shared)+"28 8B 6C 24").c_str());
        for (unsigned i=0;i<Count;++i) {
            if (!at[i]) return false;
            for (unsigned k=0;k<i;++k)
                if (at[i]<at[k]+16 && at[k]<at[i]+16) return false;
        }
        return true;
    }
};
static bool intact(Device *d) {
    if (!d || d!=owner || local_device!=d || module!=GetModuleHandleW(L"FFXiMain.dll") ||
        GetModuleHandleW(L"_frametamer.dll")) return false;
    for (const auto &site:sites)
        if (!site.installed || !game::is_jump_to(site.target,site.hook)) return false;
    return true;
}
static void release(Device *d) {
    if (!d || owner!=d) return;
    early_cycle=nullptr;
    local_device=nullptr;
    owner=nullptr;
    // Same lifecycle as XIris's other observers. If another component has
    // replaced an entry, leave its chain untouched and pass through forever.
    if (module==GetModuleHandleW(L"FFXiMain.dll"))
        for (unsigned i=Count;i>0;--i)
            if (!game::remove(sites[i-1])) log("native: early draw observer %u remains passive",i-1);
    module=nullptr;
}
static bool attach(Device *d) {
    if (!d || owner || sizeof(void*)!=4 || GetModuleHandleW(L"_frametamer.dll")) return false;
    for (const auto &site:sites) if (site.installed) return false;
    const auto mod=GetModuleHandleW(L"FFXiMain.dll");
    if (!mod) return false;
    DrawSites found{};
    if (!found.locate(ClientText::loaded(reinterpret_cast<uintptr_t>(mod)))) {
        log("native: early draw interfaces not recognized, trial refused");
        return false;
    }
    void *const handler[]={reinterpret_cast<void*>(&scene),reinterpret_cast<void*>(&model),
                          reinterpret_cast<void*>(&text),reinterpret_cast<void*>(&text_up)};
    constexpr unsigned bytes[]={0,5,7,7};
    module=mod;
    local_device=d;
    owner=d;
    for (unsigned i=0;i<Count;++i) {
        const bool ready=i==SceneBody ? game::install_scene_draw(sites[i],found.at[i],handler[i])
                                      : game::install(sites[i],found.at[i],handler[i],bytes[i]);
        if (!ready) {
            release(d);
            return false;
        }
    }
    if (!intact(d)) { release(d); return false; }
    return true;
}
} // namespace early_client
