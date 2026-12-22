// Exercise the actual session/device boundary without a window, DLL or game.
#include "background_session.hpp"
#include "background_roster.hpp"
#include "background_look.hpp"
#include "background_comparison.hpp"
#include "background_early.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

namespace xi12::panel {
static bool checked=false;
static const char* applied="Testbravo";
bool background_trial_matches(const char* name) { return checked && applied && name && std::strcmp(applied,name)==0; }
bool background_trial_enabled() { return checked; }
void background_trial_available(bool allowed) { if (!allowed) checked=false; }
}
namespace xi12::native {
struct Device;
namespace early_client {
static bool valid=true;
static int installed=0;
bool intact(Device*) { return valid && installed==1; }
bool attach(Device*) { CHECK(!installed); ++installed; return valid; }
void release(Device*) { CHECK(installed==1); --installed; }
}
struct Device {
    struct Environment {
        const char *name="Testbravo";
        unsigned player=44;
        unsigned local_name(char *dst) { std::memcpy(dst,name,std::strlen(name)+1); return player; }
    } environment_;
    bool environment_installed_=true;
    struct Health { bool failed=false; bool lost() const { return failed; } } r_;
    struct Scene {
        int zone=1;
        unsigned epoch=16;
        bool failed=false;
        void forget() {}
    } background_scene_;
    struct Draw { bool fallback=false; } background_draw_;
    LookOptions look_,look_used_;
    struct Settings { bool enabled=true; } settings, *scenery_=&settings;
    bool early_requested_=false, background_lean_frame_=false;
    bool recording_=false, independent_view_target_=false, motion_stats_open_=false;
    bool background_matching_=true,background_eligible_=false,background_probe_=false;
    unsigned background_sample_=0,background_watch_=0,early_audit_=0,background_counts_=0;
    bool visibility=true;
    bool background_visibility_ready(Device*) const { return visibility; }
    BackgroundPacer background_pacer_;
    EarlyPolicy early_;
    BackgroundComparison comparison_;
    std::string background_character_;
    void early_close() { early_={}; }
    uint64_t clock=1000;
    uint64_t GetTickCount64() const { return clock; }
    void log(const char*,...) {}
#include "background_session.inl"
    void step(unsigned dt,bool eligible,bool draw=true,unsigned inside=0) {
        clock+=dt;
        auto &f=early_.frame;
        f={};
        f.entered=comparison_.running();
        if (manual_.stage==BackgroundSession::Depth) {
            f.entered=false;
            early_.start(background_pacer_,clock,environment_.player,background_scene_.zone,eligible);
        }
        if (f.entered) { ++f.checks; f.observe(draw,false); }
        clock+=inside;
        const bool plain=background_plain();
        background_probe_=eligible && plain && !f.skip;
        background_eligible_=eligible && plain;
        if (manual_.stage==BackgroundSession::Depth)
            background_eligible_=early_.end(clock,eligible && plain,background_probe_,&background_pacer_);
        // As in Present, decide the next picture after observing this one.
        auto next=look_;
        manual_look_.choose(next,eligible,manual_.enabled() && xi12::panel::checked);
        look_used_=look_effective(next);
        manual_tick(f.skip);
        CHECK(comparison_.running()==(manual_.stage==BackgroundSession::Depth || manual_.stage==BackgroundSession::Audit1));
        CHECK((manual_.stage==BackgroundSession::Depth)==(comparison_.stage==BackgroundComparison::Depth));
    }
    void arm() {
        CHECK(manual_.stage==BackgroundSession::Waiting);
        step(200,true);
        for (int i=0;i<4;++i) {
            step(200,true);
            CHECK(manual_.stage==BackgroundSession::Audit1 && background_probe_ && !early_.frame.skip);
        }
        step(200,true);
        CHECK(manual_.stage==BackgroundSession::Depth && early_requested_ && background_probe_);
        CHECK(background_pacer_.active && !early_.seeded && !background_pacer_.due);
        // The five completed audit draws have already proved stability.
        // A fresh full draw must seed the first second under the new cadence.
        step(34,true);
        CHECK(background_pacer_.active && !early_.frame.skip && early_.seeded);
        CHECK(background_pacer_.due==clock+1000);
    }
    void stall(unsigned gap,bool inside) {
        CHECK(manual_.stage==BackgroundSession::Depth && background_pacer_.active);
        // Exercise both a delayed Present within a held cycle and a gap between calls.
        if (inside) {
            CHECK(background_pacer_.holding(clock,environment_.player,background_scene_.zone));
            step(0,true,true,gap);
        } else step(gap,true);
        CHECK(manual_.stage==BackgroundSession::Depth && manual_.enabled());
        CHECK(manual_available_ && manual_attached_ && xi12::panel::checked && early_client::installed==1);
        CHECK(manual_.player==environment_.player && background_character_==environment_.name);
        CHECK(manual_.zone==background_scene_.zone && manual_.epoch==background_scene_.epoch);
        CHECK(background_pacer_.active && background_pacer_.audited);
        if (inside) CHECK(early_.frame.skip);
        else if (gap>=1000) CHECK(!early_.frame.skip && early_.seeded);
    }
};
}
void worker(const char *name,bool sync) {
    using namespace xi12::native;
    CHECK(xi12::background_allowed(name));
    using M=BackgroundSession;
    Device d;
    d.manual_available_=true;
    d.environment_.name=name;
    xi12::panel::checked=true;
    xi12::panel::applied=std::strcmp(name,"Testecho") ? "Testecho" : "Testbravo";
    d.step(17,false);
    CHECK(d.manual_.stage==M::Off && d.background_character_.empty());
    xi12::panel::applied=name;
    const bool look=!std::strcmp(name,"Testalpha") || !std::strcmp(name,"Testfoxtrot");
    auto &choice=d.look_;
    choice.look=look;
    choice.fps_limit=60; choice.fps_background=5;
    choice.dlss=look ? DlssPerformance : DlssOff;
    choice.picture_color=look ? 1.f : 0.f;
    choice.picture_warmth=look ? 0.1f : 0.f;
    const auto original=choice;
    constexpr unsigned gaps[]={443,456,12170};
    d.step(17,false);
    CHECK(d.manual_.stage==M::Waiting && d.background_character_==name);
    CHECK(d.look_used_==look_effective(original));
    for(int pass=0;pass<3;++pass) {
        if (look) {
            d.step(200,true);
            CHECK(d.manual_look_.paused && !d.look_used_.look && !d.look_used_.dlss);
            CHECK(!d.look_used_.picture_color && !d.look_used_.picture_warmth);
            CHECK(d.manual_.stage==M::Waiting && !d.background_probe_);
        }
        d.arm();
        int skipped=0;
        for(int i=0;i<1800;++i) {
            d.step(i%3==0?34:33,true);
            CHECK(d.manual_.stage==M::Depth && d.background_plain());
            CHECK(choice==original);
            skipped+=d.early_.frame.skip;
        }
        CHECK(skipped>=1739 && skipped<=1741);
        // The launcher releases all 13 processes once they are already in Depth.
        if (sync && !pass) {
            std::puts("READY");std::fflush(stdout);CHECK(std::getchar()=='G');
        }
        d.stall(gaps[pass],pass==0);
        CHECK(d.manual_look_.paused==look && d.background_plain() && choice==original);
        CHECK(d.manual_.stage==M::Depth && d.background_pacer_.active);
        unsigned resumed=0;
        for (int k=0;k<30;++k) {
            d.step(k%3==0?34:33,true);
            CHECK(d.manual_.stage==M::Depth && d.background_plain() && choice==original);
            resumed+=d.early_.frame.skip;
        }
        CHECK(resumed==29);
        if(pass==2) xi12::panel::checked=false;
        d.step(33,false);
        CHECK(d.manual_.stage==(pass==2?M::Off:M::Waiting));
        CHECK(!d.manual_look_.paused && d.look_used_==look_effective(original));
        CHECK(!d.background_pacer_.active && !d.early_.frame.skip);
    }
    CHECK(d.background_character_.empty());
    std::printf("PASS %s 3x1800, 443/456/12170 ms stalls, 30/1 maintained, foreground, opt-out, look=%u.\n",name,choice.look);
}
int main(int argc,char** argv) {
    using namespace xi12::native;
    if (argc==2 || argc==3) {
        if (argc==3) CHECK(!std::strcmp(argv[2],"--sync"));
        worker(argv[1],argc==3);
        return 0;
    }
    using M=BackgroundSession;
    Device d;
    d.manual_available_=true;
    d.step(50,true);
    CHECK(d.manual_.stage==M::Off && !early_client::installed);
    xi12::panel::checked=true;
    d.step(17,false);
    CHECK(!early_client::installed);
    d.step(200,true);
    d.step(200,true,false);
    CHECK(d.manual_.stage==M::Waiting);
    d.arm();
    unsigned held=0;
    for (unsigned k=0;k<5400;++k) {
        d.step(k%3==0?34:33,true);
        CHECK(d.manual_.stage==M::Depth);
        held+=d.early_.frame.skip;
    }
    CHECK(held>=5218 && held<=5222);
    d.step(33,false);
    CHECK(d.manual_.stage==M::Waiting && !d.background_pacer_.active);
    d.step(5000,false);
    d.arm();
    d.environment_.name="";
    d.step(33,true);
    CHECK(d.manual_.stage==M::Waiting && xi12::panel::checked);
    d.environment_.name="Testbravo";
    d.motion_stats_open_=true;
    for (unsigned i=0;i<10;++i) d.step(200,true);
    CHECK(d.manual_.stage==M::Waiting);
    d.motion_stats_open_=false;
    d.arm();
    ++d.background_scene_.epoch;
    d.step(33,true);
    CHECK(d.manual_.stage==M::Waiting);
    d.arm();
    xi12::panel::checked=false;
    d.step(33,false);
    CHECK(!d.manual_.enabled() && d.background_character_.empty());
    CHECK(early_client::installed==1 && !d.early_requested_);
    xi12::panel::checked=true;
    d.step(16,false);
    d.arm();
    d.stall(350,false);
    d.stall(12170,true);
    CHECK(!d.early_.seeded && d.early_.frame.skip);
    d.step(34,true);
    CHECK(d.manual_.stage==M::Depth && d.early_.seeded && !d.early_.frame.skip);
    d.step(33,true);
    CHECK(d.manual_.stage==M::Depth && d.early_.frame.skip);
    // 04.7 field trace. Relative end times and lengths of the twelve slow
    // cycles, with ordinary 33 ms ticks synthesized between them.
    struct Delay { unsigned end, length; };
    constexpr Delay trace[]={{391,391},{1113,453},{2040,547},{2791,407},{4572,391},{5639,422},
                             {6705,391},{7722,375},{8387,375},{9124,390},{9647,359},{10368,422}};
    const auto origin=d.clock;
    unsigned drawn=0;
    auto tick=[&](unsigned dt) {
        d.step(dt,true);
        CHECK(d.manual_.stage==M::Depth && d.background_pacer_.active);
        drawn+=!d.early_.frame.skip;
    };
    for (const auto &gap:trace) {
        while (d.clock+33<origin+gap.end-gap.length) tick(33);
        if (d.clock<origin+gap.end-gap.length) tick(unsigned(origin+gap.end-gap.length-d.clock));
        tick(gap.length);
    }
    while (d.clock+33<=origin+12007) tick(33);
    CHECK(drawn>=9 && drawn<=12);
    std::printf("PASS 12 delayed cycles over 12 seconds, %u full draws, zero pauses. Synthetic intervening ticks.\n",drawn);
    d.step(375,false);
    CHECK(d.manual_.stage==M::Waiting && !d.background_pacer_.active);
    d.arm();
    xi12::panel::checked=false;
    d.step(200,true);
    CHECK(d.manual_.stage==M::Off && !d.early_requested_ && d.background_character_.empty());
    d.step(12170,true);
    CHECK(d.manual_.stage==M::Off && !d.background_pacer_.active);
    xi12::panel::checked=true;
    d.step(16,false);
    d.arm();
    d.environment_.name="Other";
    d.step(33,false);
    CHECK(d.manual_.stage==M::Aborted && !early_client::installed && !xi12::panel::checked);
    Device reset;
    reset.manual_available_=true;
    xi12::panel::checked=true;
    reset.step(16,false);
    reset.arm();
    reset.manual_reset();
    CHECK(reset.manual_.stage==M::Aborted && !early_client::installed && !xi12::panel::checked);
    for (int fault=0;fault<3;++fault) {
        Device bad;
        bad.manual_available_=true;
        xi12::panel::checked=true;
        bad.step(16,false);
        bad.arm();
        if (fault==0) bad.r_.failed=true;
        if (fault==1) bad.background_scene_.failed=true;
        if (fault==2) early_client::valid=false;
        bad.step(456,true);
        CHECK(bad.manual_.stage==M::Aborted && !bad.manual_available_ && !bad.manual_attached_);
        CHECK(!early_client::installed && !xi12::panel::checked);
        early_client::valid=true;
    }
    std::printf("PASS session device transitions, %u retained of 5400, pause, rearm, opt-out, identity, reset and terminal faults during a stall.\n",held);
}
