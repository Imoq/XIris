#pragma once
#include "background_cpu.hpp"
#include <cstdint>

namespace xi12::native {
// One game thread and one explicitly selected device. These probes only
// run between the skip decision and Present of a retained update.
struct BackgroundDetail {
    enum Event { ActorStart, ActorFinish, ScanDone, Begin, Clear, Model, Ui, Visibility, Draw, EndScene, Light, Events };
    static constexpr unsigned seconds=60, bins=30;
    static unsigned bucket(uint64_t start,uint64_t now) {
        return now>=start && now-start<60000 ? unsigned((now-start)/2000) : bins;
    }
    static bool use(unsigned b) {
        // Warm-up and tail use the candidate. Six complete, time-balanced
        // comparisons in [8,56) use old,new,new,old (two seconds each).
        return b<bins && (b<4 || b>=28 || b%4==1 || b%4==2);
    }
    // At most 256 compact replays can be constructed over this single
    // comparison, even when callers keep creating and deleting tokens.
    unsigned replay_allocations=0;
    struct Sample {
        unsigned bin=bins;
        bool counts_only=false;
        unsigned replayed=0, builds=0, entries=0, empty=0, missed=0;
        unsigned created=0, all=0, dense=0, recorded=0, applied=0, dense_applied=0, captured=0;
        uint64_t last_end=0, last_visibility=0;
        uint64_t first[Events]{};
        unsigned calls[Events]{};
        void hit(Event e) {
            const bool initial=calls[e]++==0;
            if (initial || e==EndScene || e==Visibility) {
                ULONG64 c=0;
                if (!QueryThreadCycleTime(GetCurrentThread(),&c)) c=0;
                if (initial) first[e]=c;
                if (e==EndScene) last_end=c;
                if (e==Visibility) last_visibility=c;
            }
        }
    } sample;
    struct Bin {
        unsigned n=0, bad=0;
        uint64_t replayed=0, builds=0, entries=0, empty=0, missed=0;
        unsigned created=0, all=0, dense=0, recorded=0, applied=0, dense_applied=0, captured=0;
        unsigned ends=0, vis=0;
        uint64_t after_end=0, after_vis=0;
        uint64_t work=0, before=0, after=0, scan=0, actor=0;
        unsigned scans=0, actors=0, hits=0, misses=0, binds=0, saved_loops=0;
    } per[bins]{};
    struct Landmark {
        unsigned n=0;
        uint64_t offset=0, total=0, calls=0;
    } landmarks[Events][3]{};
    void add(const BackgroundCpu &f, unsigned saved, unsigned hits, unsigned misses, unsigned loops, DWORD tid) {
        if (sample.bin>=bins) return;
        auto &out=per[sample.bin];
        const auto &c=f.cycle;
        using C=BackgroundCpu;
        if (!tid || f.tid!=tid || !c[C::Start]) { ++out.bad; return; }
        for (unsigned i=1;i<=C::Finish;++i) if (c[i]<c[i-1]) { ++out.bad; return; }
        ++out.n;
        out.work+=c[C::Finish]-c[C::Start];
        out.before+=c[C::Scene]-c[C::DeviceCheck];
        out.after+=c[C::Present]-c[C::SceneEnd];
        out.hits+=hits; out.misses+=misses; out.binds+=saved; out.saved_loops+=loops;
        out.replayed+=sample.replayed; out.builds+=sample.builds;
        out.entries+=sample.entries; out.empty+=sample.empty; out.missed+=sample.missed;
        out.created+=sample.created; out.all+=sample.all; out.dense+=sample.dense;
        out.applied+=sample.applied; out.dense_applied+=sample.dense_applied;
        out.recorded+=sample.recorded; out.captured+=sample.captured;
        // Overlapping intervals, not exclusive time. Report coverage separately.
        if (sample.last_end && sample.last_end>=c[C::SceneEnd] && sample.last_end<=c[C::Present]) {
            ++out.ends; out.after_end+=c[C::Present]-sample.last_end;
        }
        if (sample.last_visibility && sample.last_visibility>=c[C::SceneEnd] && sample.last_visibility<=c[C::Present]) {
            ++out.vis; out.after_vis+=c[C::Present]-sample.last_visibility;
        }
        const auto *v=sample.first;
        // Present may split a scene call. Its return and scan can precede
        // the next ActorStart. Time each complete pair in this sample only.
        const bool finished=sample.calls[ActorFinish]==1 &&
            v[ActorFinish]>=c[C::Ready] && v[ActorFinish]<=c[C::Present];
        if (finished && sample.calls[ActorStart]==1 &&
            v[ActorStart]>=c[C::Ready] && v[ActorStart]<=v[ActorFinish]) {
            ++out.actors; out.actor+=v[ActorFinish]-v[ActorStart];
        }
        if (finished && sample.calls[ScanDone]==1 &&
            v[ScanDone]>=v[ActorFinish] && v[ScanDone]<=c[C::Present]) {
            ++out.scans; out.scan+=v[ScanDone]-v[ActorFinish];
        }
        const uint64_t lo[3]={c[C::Ready],c[C::DeviceCheck],c[C::SceneEnd]};
        const uint64_t hi[3]={c[C::DeviceCheck],c[C::Scene],c[C::Present]};
        for (unsigned e=0;e<Events;++e) for (unsigned k=0;k<3;++k) {
            if (!v[e] || v[e]<lo[k] || v[e]>=hi[k]) continue;
            auto &l=landmarks[e][k];
            ++l.n;
            l.offset+=v[e]-lo[k];
            l.total+=hi[k]-lo[k];
            l.calls+=sample.calls[e];
            break;
        }
    }
};
inline thread_local BackgroundDetail::Sample *detail_active=nullptr;
inline void detail_hit(BackgroundDetail::Event e) {
    if (detail_active && !detail_active->counts_only) detail_active->hit(e);
}
}
