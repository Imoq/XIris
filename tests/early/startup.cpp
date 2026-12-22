// Exercise the startup policy with the renderer's actual FrameLimit logic.
#include "background_startup.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using xi12::native::BackgroundStartup;
using xi12::native::FrameLimit;
constexpr std::uint64_t base = (1ull << 35) + 200;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

FrameLimit defaults() {
    FrameLimit f;
    f.setting = 60;
    f.background = 5;
    f.in_front = false;
    f.vsync = true;
    f.refresh = 160;
    return f;
}

void first_login() {
    BackgroundStartup startup;
    FrameLimit f = defaults();
    CHECK(f.per_second() == 5 && !startup.done() && !startup.active());
    CHECK(startup.apply(f, base, false, true, true));
    CHECK(startup.active() && !startup.done() && f.per_second() == 60);
    CHECK(f.setting == 60 && !f.background_sleep && !f.in_world && f.vsync);
    f.in_front = true;
    CHECK(f.per_second() == 60);  // focus changed before the final wait

    f = defaults();
    f.in_front = true;
    CHECK(!startup.apply(f, base+100, false, false, true));
    CHECK(!startup.active() && !startup.done() && f.background == 5 && f.per_second() == 60);
    f = defaults();
    CHECK(!startup.apply(f, base+500, false, false, true));  // minimised
    CHECK(f.per_second() == 5 && !startup.done());
    CHECK(startup.apply(f, base+600, false, true, true));

    f = defaults();
    CHECK(!startup.apply(f, base+620, true, true, true));  // entity before light
    CHECK(startup.done() && !startup.active() && f.per_second() == 5);
    CHECK(!startup.apply(f, base+700, false, true, true)); // zone or logout
    CHECK(f.per_second() == 5);
    f.background = 30;
    f.background_sleep = true;
    CHECK(!startup.apply(f, base+1400, true, true, true));
    CHECK(f.per_second() == 30 && f.background_sleep);
}

void restrictions() {
    BackgroundStartup startup;
    FrameLimit f = defaults();
    CHECK(!startup.apply(f, base, false, true, false));  // caller path veto
    CHECK(!startup.done() && f.background == 5);
    f.vr = true;
    CHECK(!startup.apply(f, base+1, false, true, true) && f.background == 5);
    f = defaults();
    f.shown = 2;
    CHECK(!startup.apply(f, base+2, false, true, true) && f.background == 5);
    f = defaults();
    f.background = 15;
    CHECK(!startup.apply(f, base+3, false, true, true) && f.background == 15);
    f = defaults();
    f.setting = 30;
    CHECK(!startup.apply(f, base+4, false, true, true) && f.background == 5);
    f = defaults();
    f.in_world = true;
    CHECK(!startup.apply(f, base+5, false, false, false) && startup.done());
    f = defaults();
    CHECK(!startup.apply(f, base+6, false, true, true) && f.background == 5);

    BackgroundStartup front;
    CHECK(!front.apply(f, base, true, false, false) && front.done());
    CHECK(!front.apply(f, base+500, false, true, true));
    BackgroundStartup already_paced;
    f.background_sleep = true;
    CHECK(!already_paced.apply(f, base, false, true, true) && already_paced.done());
    CHECK(f.background == 5 && f.background_sleep);
}

void expiry() {
    BackgroundStartup startup;
    FrameLimit f = defaults();
    CHECK(!startup.apply(f, 0, false, false, false));  // first frame in front
    CHECK(startup.apply(f, BackgroundStartup::timeout_ms-1, false, true, true));
    f = defaults();
    CHECK(!startup.apply(f, BackgroundStartup::timeout_ms, false, true, true));
    CHECK(startup.done() && !startup.active() && f.per_second() == 5);
    CHECK(!startup.apply(f, BackgroundStartup::timeout_ms+10, false, true, true));

    BackgroundStartup reversed;
    CHECK(reversed.apply(f, base, false, true, true));
    f = defaults();
    CHECK(!reversed.apply(f, base+5, false, false, true));
    CHECK(!reversed.apply(f, base+4, false, true, true));
    CHECK(reversed.done() && f.per_second() == 5);
}
}

int main() {
    first_login();
    restrictions();
    expiry();
    std::puts("PASS startup: first-login 60/5, focus, exclusions, one-shot player gate, timeout and clock reversal.");
}
