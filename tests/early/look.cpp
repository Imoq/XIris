// Actual renderer options and the private look policy. No game or helper needed.
#include "background_look.hpp"
#include "background_roster.hpp"
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#define CHECK(x) do { if (!(x)) {std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::exit(1);} } while (0)
using namespace xi12::native;
int main() {
    const std::set<std::string> expected={"Testalpha","Testfoxtrot","Testbravo","Testecho","Testcharlie","Testdelta","Testgolf",
        "Testindia","Testkilo","Testjuliet","Testhotel","Testlima","Testmike"};
    static_assert(sizeof(xi12::background_roster)/sizeof(*xi12::background_roster)==13);
    for(const auto& n:expected) CHECK(xi12::background_allowed(n.c_str()));
    for(auto bad:{"", "Testbravo2", "Testbravo ", "testbravo", "Everyone", "roster045", "Other"}) CHECK(!xi12::background_allowed(bad));
    CHECK(!xi12::background_allowed(nullptr));
    LookOptions source;
    source.look=1;source.vsync=1;source.fps_limit=60;source.fps_background=5;
    source.detail=1;source.sharpen=0.5f;source.picture_brightness=0.05f;source.picture_contrast=0.2f;
    source.picture_dark=0.1f;source.picture_color=1.f;source.picture_warmth=0.1f;source.draw_distance=2000;
    source.dlss=DlssPerformance;source.cutscene_speed=6;
    const auto before=look_effective(source);
    CHECK(before.look && before.helper && before.motion && before.dlss==DlssPerformance);
    BackgroundLook states[13]{};
    for(unsigned k=0;k<520;++k) for(unsigned i=0;i<13;++i) {
        const bool behind=(k%13!=i), enabled=((k/13+i)%4!=0);
        auto choice=source;
        const bool previous=states[i].paused;
        CHECK(states[i].choose(choice,behind,enabled)==(previous!=(behind && enabled)));
        const auto actual=look_effective(choice);
        if (behind && enabled) {
            CHECK(!actual.look && !actual.dlss && !actual.helper && !actual.jitter && !actual.motion);
            CHECK(!actual.sharpen && !actual.picture_brightness && !actual.picture_contrast && !actual.picture_dark);
            CHECK(!actual.picture_color && !actual.picture_warmth && !actual.world);
            CHECK(actual.detail && actual.vsync && actual.cutscene_speed==6);
            CHECK(!states[i].plain(true,true) && states[i].plain(true,false));
        } else CHECK(actual==before && !states[i].plain(true,false));
        CHECK(look_effective(source)==before);
    }
    BackgroundLook policy;
    for(auto field:{&LookOptions::hdr,&LookOptions::framegen,&LookOptions::view,
                    &LookOptions::fps_background,&LookOptions::fps_limit}) {
        auto blocked=source; blocked.*field=1;const auto saved=blocked;
        CHECK(!policy.choose(blocked,true,true) && blocked==saved && !policy.paused);
    }
    auto current=source;
    CHECK(policy.choose(current,true,true));
    auto newer=source; newer.picture_warmth=-0.2f; newer.dlss=DlssQuality;
    const auto expected_new=look_effective(newer);
    CHECK(policy.choose(newer,false,true) && look_effective(newer)==expected_new);
    auto off=source; off.look=0;
    CHECK(!policy.choose(off,true,true) && !policy.paused && !off.look);
    CHECK(!policy.choose(off,false,true) && !off.look);
    std::puts("PASS roster, 6760 independent Look decisions, colour, DLSS, fresh settings, exclusions.");
}
