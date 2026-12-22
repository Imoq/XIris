// Standalone C++17 check. Test inputs supply all observations and timestamps.
#include "background_session.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using S = xi12::native::BackgroundSession;
using std::uint64_t;
constexpr std::uint32_t who = 123;
constexpr int zone = 9;
constexpr uint64_t base = (1ull << 35) + 400, epoch = (1ull << 36) + 3;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

void audit(S &s, uint64_t t, int where = zone, uint64_t scene = epoch) {
    CHECK(s.stage == S::Waiting && s.enabled() && s.player == who);
    CHECK(s.update(t,true,true,false,who,where,scene));
    CHECK(s.stage == S::Audit1 && s.zone == where && s.epoch == scene);
    for (unsigned k=1; k<=4; ++k) {
        CHECK(!s.update(t+100*k,true,true,true,who,where,scene));
        CHECK(s.stage == S::Audit1);
    }
    CHECK(s.update(t+500,true,true,true,who,where,scene));
    CHECK(s.stage == S::Depth && s.enabled());
}

void terminal(S &s) {
    CHECK(s.stage == S::Aborted && !s.enabled());
    CHECK(!s.disable() && !s.enable(who) && !s.abort());
    CHECK(!s.update(base+5000,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Aborted);
}

void opt_in() {
    S s;
    CHECK(s.stage == S::Off && !s.enabled() && !s.player);
    CHECK(!s.update(base,true,true,true,who,zone,epoch));
    CHECK(!s.disable() && !s.enable(0) && s.stage == S::Off);
    CHECK(s.enable(who) && !s.enable(who+1));
    CHECK(!s.update(base,true,false,true,who,zone,epoch));
    CHECK(!s.update(base+5000,true,true,true,0,zone,epoch));
    CHECK(!s.update(base+6000,true,true,true,who,0,epoch));
    audit(s,base+7000);
    // More than three minutes at approximately 30 updates per second.
    for (unsigned k=1; k<=6000; ++k)
        CHECK(!s.update(base+7500+1000ull*k/30,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Depth && !s.enable(who));
    CHECK(s.disable() && s.stage == S::Off && !s.enabled() && !s.player);
    CHECK(!s.update(base+208000,true,true,true,who,zone,epoch));
    CHECK(s.enable(who));
    audit(s,base+209000);
}

void thresholds() {
    S s;
    CHECK(s.enable(who));
    CHECK(s.update(0,true,true,true,who,zone,epoch));
    for (unsigned k=1; k<=5; ++k)
        CHECK(!s.update(k*99,true,true,true,who,zone,epoch));
    CHECK(!s.update(499,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Audit1 && s.update(500,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Depth && s.disable() && s.enable(who));
    CHECK(s.update(600,true,true,true,who,zone,epoch));
    for (unsigned k=1; k<=4; ++k)
        CHECK(!s.update(600+150*k,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Audit1 && s.update(1300,true,true,true,who,zone,epoch));
    CHECK(s.stage == S::Depth);
}

void pauses() {
    S s;
    CHECK(s.enable(who));
    audit(s,base);
    // The owner folds focus, menus and events into eligibility. Every pause
    // must discard both identity-of-world evidence and the completed count.
    CHECK(s.update(base+510,true,false,true,who,zone,epoch));
    CHECK(!s.zone && !s.epoch && s.player == who);
    CHECK(!s.update(base+5000,true,false,false,who,zone,epoch));
    audit(s,base+5100);
    CHECK(s.update(base+5700,true,true,true,who,zone+1,epoch));
    audit(s,base+5800,zone+1);
    CHECK(s.update(base+6400,true,true,true,who,zone+1,epoch+1));
    audit(s,base+6500,zone+1,epoch+1);
    CHECK(s.update(base+7100,true,true,true,0,zone+1,epoch+1));
    audit(s,base+7200);
    CHECK(s.update(base+7800,true,true,false,who,zone,epoch));
    CHECK(s.stage == S::Waiting);
    CHECK(s.update(base+7900,true,true,true,who,zone,epoch));
    CHECK(s.update(base+8000,true,true,false,who,zone,epoch));
    CHECK(s.stage == S::Waiting && s.update(base+8100,true,true,true,who,zone,epoch));
    CHECK(!s.update(base+8450,true,true,true,who,zone,epoch));
    CHECK(s.stage==S::Audit1);
    CHECK(s.update(base+8800,true,true,false,who,zone,epoch));
    audit(s,base+9000);
}

void stalls() {
    S s;
    CHECK(s.enable(who));
    audit(s,base);
    uint64_t t=base+500;
    constexpr unsigned gaps[]={349,350,375,391,547,12170};
    for (unsigned ms:gaps) {
        t+=ms;
        CHECK(s.gap_ms(t)==(ms<350 ? 0 : ms));
        CHECK(!s.update(t,true,true,true,who,zone,epoch));
        CHECK(s.stage==S::Depth && s.enabled() && s.zone==zone && s.epoch==epoch);
    }
    // Focus/zone/invalid draws still pause on the same cycle as a stall.
    CHECK(s.update(t+=12170,true,false,false,0,0,0));
    CHECK(s.stage==S::Waiting && !s.zone && !s.epoch);
    CHECK(s.update(t+=200,true,true,true,who,zone,epoch));
    for (unsigned k=1;k<=4;++k) {
        CHECK(!s.update(t+=456,true,true,true,who,zone,epoch));
        CHECK(s.stage==S::Audit1);
    }
    CHECK(s.update(t+=456,true,true,true,who,zone,epoch));
    CHECK(s.stage==S::Depth);
    CHECK(s.update(t+=391,true,true,true,who,zone+1,epoch));
    CHECK(s.stage==S::Waiting);
    audit(s,t+=200,zone+1,epoch);
    CHECK(s.update(t+=500+12170,true,true,false,who,zone+1,epoch));
    CHECK(s.stage==S::Waiting && s.disable());
    CHECK(!s.update(t+2000,true,true,true,who,zone+1,epoch));
    CHECK(s.stage==S::Off && !s.player);
}

void faults() {
    S backwards;
    CHECK(backwards.enable(who));
    audit(backwards,base);
    CHECK(!backwards.gap_ms(base+499));
    CHECK(backwards.update(base+499,true,true,true,who,zone,epoch));
    terminal(backwards);
    // Identity changes and integrity failures take priority over a pause,
    // including while the observers are passive.
    for (int step=0; step<3; ++step) {
        S live;
        CHECK(live.enable(who));
        if (step==1) CHECK(live.update(base+400,true,true,true,who,zone,epoch));
        if (step==2) audit(live,base);
        for (unsigned delayed=0; delayed<2; ++delayed) {
            const auto now=base+510+delayed*12170;
            S changed=live, broken=live;
            CHECK(changed.update(now,true,false,false,who+1,0,0));
            terminal(changed);
            CHECK(broken.update(now,false,false,false,0,0,0));
            terminal(broken);
        }
    }
}
} // namespace

int main() {
    opt_in();
    thresholds();
    pauses();
    stalls();
    faults();
    std::puts("PASS session: opt-in, full-cycle audit, sustained operation, stall telemetry, continuity, structural re-audit, terminal faults.");
}
