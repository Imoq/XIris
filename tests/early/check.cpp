// Self-contained x86 fixture. No game image, game process or display.
#include "game.hpp"
#include "client_discovery.hpp"
#include "background_early.hpp"
#include "background_queue.hpp"
#include "background_comparison.hpp"
#include "game_clock.hpp"
#include <string>
#include <cstdio>
#include <thread>
#define D3D_OK S_OK
namespace xi12::native {
class Device;
void log(const char*,...) {}
#include "background_client.inl"
}
using namespace xi12::native;
static int checks=0;
#define EXPECT(x) do{ ++checks; if(!(x)){std::printf("FAIL line %d %s\n",__LINE__,#x); return 1;} }while(false)
struct FakeScene { int seen; unsigned flags; };
static volatile unsigned char touched=1;
// Synthetic renderer: both paths can consume the same draw argument.
// The alternate path adds a tag so the caller can check its identity.
// This fixture models a possible ordering, not the contents of FFXiMain.
__declspec(naked) static void __fastcall fixture(FakeScene*,void*,int) {
    __asm {
        test byte ptr [ecx+4],4
        jz short finish
        mov eax,[esp+4]
        mov byte ptr [touched],1
        mov [ecx],eax
        ret 4
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
        nop
    finish:
        mov eax,[esp+4]
        add eax,100
        mov [ecx],eax
        ret 4
    }
}
static int __fastcall model_original(void *,void *,unsigned a,unsigned b,unsigned c,unsigned d,unsigned *v,unsigned *i) {
    *v=a+b; *i=c+d; return 37;
}
static HRESULT __fastcall draw3(void*,void*,unsigned a,unsigned b,unsigned c) { return HRESULT(a+b+c); }
static HRESULT __fastcall draw4(void*,void*,unsigned a,unsigned b,unsigned c,unsigned d) { return HRESULT(a+b+c+d); }
int main() {
    // Repeated, already clipped window clear after actual depth/color writes.
    BackgroundClearProof cache{};
    const BackgroundWindowClear key{7,0xff303040u,8,1.f,2,3,1718,717};
    EXPECT(!cache.reuse(key,55,true));
    cache.record(key,55);
    EXPECT(cache.reuse(key,55,true));
    EXPECT(!cache.reuse(key,54,true) && !cache.reuse(key,56,true));
    EXPECT(!cache.reuse(key,55,false));
    for (unsigned i=0;i<8;++i) {
        auto changed=key;
        switch(i) {
            case 0: changed.flags=3; break;
            case 1: changed.color^=0x80; break;
            case 2: changed.stencil++; break;
            case 3: changed.z=.5f; break;
            case 4: changed.left+=1; break;
            case 5: changed.right-=1; break;
            case 6: changed.top-=1; break;
            case 7: changed.bottom+=1; break;
        }
        EXPECT(changed.valid() && !cache.reuse(changed,55,true));
    }
    cache.invalidate(); EXPECT(!cache.reuse(key,55,true));
    for(unsigned i=0;i<6;++i) {
        auto bad=key;
        switch(i) {
            case 0: bad.flags=0; break;
            case 1: bad.z=2.f; break;
            case 2: bad.top=-1; break;
            case 3: bad.left=-1; break;
            case 4: bad.right=bad.left; break;
            case 5: bad.bottom=bad.top; break;
        }
        cache.record(bad,55);
        EXPECT(!cache.reuse(bad,55,true));
    }
    BackgroundAutoDepth depth{};
    EXPECT(!depth.same(2,1.f,0));
    depth.record(2,1.f,0);
    EXPECT(depth.same(2,1.f,0) && !depth.same(3,1.f,0) && !depth.same(2,0.f,0) && !depth.same(2,1.f,1));
    depth.invalidate(); EXPECT(!depth.same(2,1.f,0));
    depth.record(3,0.f,254); EXPECT(depth.same(3,0.f,254));
    depth.record(3,1.5f,0); EXPECT(!depth.known);
    depth.record(0,0.f,0); EXPECT(!depth.known);
    for (unsigned mask=0;mask<64;++mask) {
        const bool match=background_window_blit(mask&1,mask&2,mask&4,mask&8,mask&16,mask&32);
        EXPECT(match==(mask==15));
    }
    BackgroundQueueTrace trace;
    EXPECT(trace.first==0);
    trace.opened(BackgroundOpen::Visibility); trace.opened(BackgroundOpen::Draw);
    EXPECT(trace.first==12);
    trace={}; trace.opened(BackgroundOpen::WindowClear); EXPECT(trace.first==3);
    namespace ec=early_client;
    using namespace xi12;
    const auto image=ClientText::loaded(uintptr_t(GetModuleHandleW(nullptr)));
    const auto entry=uintptr_t(&fixture);
    EXPECT(image.matches(entry,"F6 41 04 04 74 19 8B 44 24 04 C6 05"));
    EXPECT(image.matches(entry+31,"8B 44 24 04"));
    EXPECT(image.data_operand(entry+12,1)==uintptr_t(&touched));
    ec::DrawSites empty;
    EXPECT(!empty.locate(image)); // this program has no game interface
    FakeScene object{-1,4};
    fixture(&object,nullptr,7);
    EXPECT(object.seen==7);
    auto &site=ec::sites[ec::SceneBody];
    const auto handler=reinterpret_cast<void*>(&ec::scene);
    EXPECT(!game::install_scene_draw(site,entry+6,handler));
    EXPECT(!game::install_scene_draw(site,entry,nullptr));
    // Regression: observing only at +6 misses an entire alternate path.
    EXPECT(game::install(site,entry+6,handler,11));
    EarlyCycle missed{};
    object.flags=0;
    early_cycle=&missed;
    for(int i=0;i<300;++i) {
        fixture(&object,nullptr,5);
        EXPECT(object.seen==105 && missed.scenes==0);
    }
    early_cycle=nullptr;
    EXPECT(game::remove(site));
    EXPECT(game::install_scene_draw(site,entry,handler));
    EXPECT(!game::install_scene_draw(site,entry,handler));
    fixture(&object,nullptr,8);
    EXPECT(object.seen==108);
    object.flags=4;
    fixture(&object,nullptr,8);
    EXPECT(object.seen==8);
    EarlyCycle f{};
    early_cycle=&f;
    ec::sites[ec::ModelBody].trampoline=reinterpret_cast<void*>(&model_original);
    ec::sites[ec::Text].trampoline=reinterpret_cast<void*>(&draw3);
    ec::sites[ec::TextUp].trampoline=reinterpret_cast<void*>(&draw4);
    unsigned v=0,i=0;
    for (int k=0;k<5000;++k) {
        f.skip=k%2!=0;
        f.checks=0;
        object.flags=0; object.seen=-1; touched=0;
        fixture(&object,nullptr,5);
        EXPECT(object.seen==(f.skip?100:105) && touched==0);
        ++f.checks;
        object.flags=4;
        fixture(&object,nullptr,5);
        EXPECT(object.seen==(f.skip?0:5) && touched==1);
        const int out=ec::model(&object,nullptr,1,2,3,4,&v,&i);
        EXPECT(f.skip ? (v==0 && i==0 && out==0) : (v==3 && i==7 && out==37));
        EXPECT(ec::text(&object,nullptr,3,4,5)==(f.skip?0:12));
        EXPECT(ec::text_up(&object,nullptr,2,3,4,5)==(f.skip?0:14));
    }
    EXPECT(f.scenes==10000 && f.enabled==10000 && f.models==2500 && f.ui==5000);
    EXPECT(f.alternate==5000 && f.before_device==5000);
    ++f.begins;
    fixture(&object,nullptr,0);
    EXPECT(f.scenes==10001 && f.enabled==10000 && f.before_device==5000);
    bool isolated=false;
    std::thread second([&]{ isolated=!background_skipping() && ec::text(nullptr,nullptr,1,2,3)==6; });
    second.join(); EXPECT(isolated);
    EXPECT(game::remove(ec::sites[ec::SceneBody]));
    fixture(&object,nullptr,9);
    EXPECT(object.seen==9);
    object.flags=0;
    fixture(&object,nullptr,9);
    EXPECT(object.seen==109);
    EXPECT(image.matches(entry,"F6 41 04 04 74 19 8B 44 24 04 C6 05"));
    early_cycle=nullptr;
    EarlyPolicy p;
    BackgroundPacer pacer;
    // Qualify at stock background cadence. First active frame must be full.
    for (uint64_t now=100;now<=700;now+=200) {
        p.start(pacer,now,1,2,true);
        EXPECT(!p.frame.skip);
        p.frame.enabled=p.frame.scenes=1;
        EXPECT(p.end(now+4,true,true));
        p.frame={};
    }
    EXPECT(pacer.active);
    unsigned shown=0,hidden=0;
    for (unsigned n=1;n<=1800;++n) {
        const uint64_t now=700+uint64_t(n)*1000/30;
        p.start(pacer,now,1,2,true);
        bool skip=p.frame.skip;
        p.start(pacer,now+1,1,2,true);
        EXPECT(p.frame.skip==skip);
        EXPECT(skip==(n%30!=0));
        p.frame.scenes=p.frame.enabled=1;
        EXPECT(p.end(now+2,true,!skip));
        skip ? ++hidden : ++shown;
        p.frame={};
    }
    EXPECT(hidden==1740 && shown==60);
    for (int n=0;n<8;++n) {
        auto a=p; auto q=pacer;
        a.start(q,60733,n==1?7:1,n==2?7:2,n!=0);
        if (n<3) { EXPECT(!a.frame.skip && !q.active); continue; }
        EXPECT(a.frame.skip);
        a.frame.scenes=n==3?0:1;
        a.frame.enabled=n==7?0:1;
        EXPECT(!a.end(n==4?61100:60736,n!=5,n==6));
        EXPECT(a.frame.skip && !a.seeded); // withdrawn late, never publish
    }
    FrameLimit lim{};
    {
        BackgroundComparison experiment{};
        const auto check_rate=[&](bool experimental) {
            FrameLimit idle{};
            idle.setting=60; idle.background=5; idle.in_world=true; idle.in_front=false;
            experiment.match_cadence(idle,false);
            EXPECT(idle.per_second()==5 && !idle.background_sleep);
            experiment.match_cadence(idle,true);
            EXPECT(idle.per_second()==(experimental?30:5));
            EXPECT(idle.background_sleep==experimental);
            idle.in_front=true; EXPECT(idle.per_second()==60);
            return 0;
        };
        EXPECT(check_rate(false)==0);
        EXPECT(experiment.update(1000,true,true,77,255,1));
        for (unsigned i=1; i<=5400; ++i) {
            EXPECT(check_rate(true)==0);
            const auto t=1000u+i*1000u/30u;
            EXPECT(experiment.update(t,false,true,77,255,1)==(i%1800==0));
        }
        EXPECT(check_rate(false)==0);
        EXPECT(experiment.stage==BackgroundComparison::Done);
        experiment={};
        EXPECT(experiment.update(1,true,true,77,255,1));
        EXPECT(experiment.update(20,false,false,77,255,1));
        EXPECT(experiment.stage==BackgroundComparison::Aborted);
        EXPECT(check_rate(false)==0);
    }
    lim.in_world=true; lim.in_front=false; lim.setting=60; lim.background=30;
    EXPECT(lim.per_second()==30);
    lim.in_front=true; EXPECT(lim.per_second()==60);
    std::printf("PASS %d checks. 30/1 simulation %u shown, %u suppressed. x86 two branches, UI, model, thread isolation, restore.\n",checks,shown,hidden);
}
