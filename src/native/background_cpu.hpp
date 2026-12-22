#pragma once
#include <windows.h>
#include <cstdint>

namespace xi12::native {
// Private comparison only. Keep cycles in cycles. A cycle is not a fixed
// fraction of a millisecond. GetThreadTimes is an independent, coarse clock.
struct BackgroundCpu {
    enum Point { Start, Ready, DeviceCheck, Scene, SceneEnd, Present, Submitted,
                 Finish, Wait, Awake, End, Count };
    uint64_t cycle[Count]{};
    int64_t ticks=0;
    DWORD tid=0;
    bool timer=false, failed=false, early=false;
    void mark(Point p) {
        ULONG64 now=0;
        if (!QueryThreadCycleTime(GetCurrentThread(),&now)) now=0;
        cycle[p]=now;
    }
    void start(int64_t t) {
        *this={};
        tid=GetCurrentThreadId();
        ticks=t;
        mark(Start);
    }
    struct Sum {
        uint64_t segments[Count-1]{}, cpu_ticks=0;
        unsigned n=0, rejected=0, ticks_n=0, timers=0, failures=0, early_wakes=0;
        bool add(const BackgroundCpu &f, DWORD thread, int64_t end_ticks) {
            if (thread==0 || f.tid!=thread || !f.cycle[Start]) { ++rejected; return false; }
            for (int i=1;i<Count;++i) {
                if (f.cycle[i]<f.cycle[i-1]) { ++rejected; return false; }
            }
            for (int i=1;i<Count;++i) segments[i-1]+=f.cycle[i]-f.cycle[i-1];
            if (f.ticks>0 && end_ticks>=f.ticks) {
                ++ticks_n;
                cpu_ticks+=uint64_t(end_ticks-f.ticks);
            }
            ++n;
            timers+=unsigned(f.timer);
            failures+=unsigned(f.failed);
            early_wakes+=unsigned(f.early);
            return true;
        }
    };
};
}
