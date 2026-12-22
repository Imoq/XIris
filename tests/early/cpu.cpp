#include "background_cpu.hpp"
#include <cstdio>
using xi12::native::BackgroundCpu;
static int n=0;
#define REQUIRE(x) do { ++::n; if (!(x)) { std::printf("FAIL %d %s\n",__LINE__,#x); return 1; } } while(false)
int main() {
    using C=BackgroundCpu;
    C f{};
    C::Sum sum{};
    f.tid=123;
    f.ticks=200;
    f.timer=f.early=true;
    for (unsigned i=0;i<C::Count;++i) f.cycle[i]=0x1'0000'0000ULL+5ull*i*i;
    REQUIRE(sum.add(f,123,400));
    REQUIRE(sum.cpu_ticks==200 && sum.n==1 && sum.ticks_n==1);
    uint64_t total=0;
    for (int i=0;i<C::Count-1;++i) {
        REQUIRE(sum.segments[i]==uint64_t(5*(2*i+1)));
        total+=sum.segments[i];
    }
    REQUIRE(total==f.cycle[C::End]-f.cycle[C::Start]);
    REQUIRE(sum.timers==1 && sum.early_wakes==1 && !sum.failures);
    REQUIRE(!sum.add(f,124,500));
    for (int i=0;i<C::Count;++i) {
        auto h=f;
        h.cycle[i]=0;
        REQUIRE(!sum.add(h,123,500));
    }
    REQUIRE(sum.rejected==C::Count+1 && sum.n==1 && sum.cpu_ticks==200);
    f.early=false; f.failed=true;
    REQUIRE(sum.add(f,123,100));
    REQUIRE(sum.n==2 && sum.ticks_n==1 && sum.failures==1 && sum.timers==2 && sum.early_wakes==1);
    f.cycle[C::Awake]=f.cycle[C::Wait];
    REQUIRE(sum.add(f,123,200));
    REQUIRE(sum.n==3 && sum.ticks_n==2 && sum.cpu_ticks==200);
    C::Sum real{};
    for (int frame=0;frame<1800;++frame) {
        f.start(100);
        for (int i=C::Ready;i<C::Count;++i) f.mark(static_cast<C::Point>(i));
        REQUIRE(real.add(f,GetCurrentThreadId(),100));
    }
    REQUIRE(real.n==1800 && real.timers==0 && real.failures==0 && real.early_wakes==0);
    std::printf("PASS %d CPU checks, phase accounting, timer flags, missing and reversed counters, 1800 live clock reads per point.\n",::n);
}
