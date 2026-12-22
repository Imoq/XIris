#include "background_menu.hpp"
#include "background_early.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace xi12::native;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

static void menus() {
    char raw[16];
    std::memcpy(raw,"menu    playermo",16);
    for (int manual=0;manual<2;++manual) {
        for (unsigned status=0;status<256;++status) {
            BackgroundMenu menu;
            const bool accept=manual && status==1;
            CHECK(menu.permit(raw,status,manual!=0)==accept);
            CHECK(menu.command==accept);
        }
    }
    for (int i=0;i<16;++i) {
        char changed[16]; std::memcpy(changed,raw,16);
        changed[i]^=1;
        BackgroundMenu info;
        CHECK(!info.permit(changed,1,true) && !info.command);
    }
    const char* names[]={"query","evitem","evitem01","comyn","inventor","equip","magic","ability",
                         "mgc","abi","inline","map","menuwind","unknown","player","playerm","playermx","shop"};
    for (const auto *name:names) {
        std::memset(raw+8,' ',8);
        std::memcpy(raw+8,name,std::strlen(name));
        BackgroundMenu menu;
        CHECK(!menu.permit(raw,1,true) && !menu.command);
        CHECK(!std::strcmp(menu.blocked,name));
    }
    BackgroundMenu bad;
    std::memcpy(raw+8,"test\nABC",8);
    CHECK(!bad.permit(raw,1,true) && !bad.blocked[0]);
}

static void pacing() {
    constexpr unsigned who=77, zone=8;
    constexpr uint64_t now=(1ull<<35)+14;
    // No other mode skips its normal warm-up.
    BackgroundPacer ordinary;
    CHECK(!ordinary.advance(now,who,zone,true) && !ordinary.active);
    CHECK(!ordinary.advance(now+250,who,zone,true) && !ordinary.active);
    CHECK(!ordinary.advance(now+500,who,zone,true) && ordinary.active);
    for(unsigned i=0;i<6;++i) {
        BackgroundPacer p;
        p.after_audit(now,who,zone);
        CHECK(!p.holding(now,who,zone));
        EarlyPolicy e;
        const auto first=now+(i==0 ? 350 : 34);
        e.start(p,first,i==1?who+1:who,i==2?zone+1:zone,i!=3);
        CHECK(!e.frame.skip && !e.seeded);
        if(!i) { CHECK(p.active && p.due==first+1000); continue; }
        if(i<=3) { CHECK(!p.active); continue; } // identity, zone, focus
        e.frame.observe(true,false);
        // If focus returns after the gate or the first draw is incomplete,
        // a subsequent frame cannot be held even before the owner's reset.
        CHECK(!e.end(first+5,i!=4,i!=5));
        CHECK(!e.seeded);
        e.frame={};
        e.start(p,first+34,who,zone,true);
        CHECK(!e.frame.skip);
    }
    BackgroundPacer p;
    p.after_audit(now,0,zone); CHECK(!p.active);
    p.after_audit(now,who,0); CHECK(!p.active);
    p.after_audit(now,who,zone);
    EarlyPolicy e;
    e.start(p,now+100,who,zone,true);
    CHECK(!e.frame.skip && p.due==now+1100);
    e.frame.observe(true,false);
    CHECK(e.end(now+101,true,true) && e.seeded);
    e.frame={};
    e.start(p,now+133,who,zone,true);
    CHECK(e.frame.skip);
    e.frame.observe(true,false);
    CHECK(!e.end(now+135,false,false) && !e.seeded);
}
static void delays() {
    BackgroundPacer p;
    EarlyPolicy e;
    p.after_audit(1000,77,8);
    auto step=[&](uint64_t start, uint64_t finish, bool skip) {
        e.frame={};
        e.start(p,start,77,8,true);
        CHECK(p.active && p.audited && e.frame.skip==skip);
        e.frame.observe(true,false);
        CHECK(e.end(finish,true,!skip,&p));
    };
    step(1450,1454,false);
    step(1804,2200,true); // 350 ms boundary between cycles and 396 ms late within.
    step(2210,3000,true); // Age >1100 ms after the skip. Force one refresh.
    CHECK(!e.seeded && p.due==3000);
    step(3010,3015,false);
    step(3050,3055,true);
    step(15225,16700,false); // Missing many deadlines plus a very slow visible draw.
    CHECK(e.seeded && p.due==17700);
    step(16734,16740,true);
    step(17700,17715,false);
    CHECK(!p.holding(17699,77,8));
    p.reset();
    CHECK(!p.active && !p.audited);
    CHECK(!p.advance(18000,77,8,true));
    CHECK(!p.advance(18250,77,8,true));
    CHECK(!p.advance(18500,77,8,true) && p.active);
    CHECK(!p.advance(18850,77,8,true) && !p.active);
}
int main() {
    delays();
    menus();
    pacing();
    std::puts("PASS exact combat command gate, submenus, post-audit pacing, mandatory first draw, focus changes and stale state.");
}
