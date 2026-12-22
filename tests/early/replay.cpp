// CPU-only replay of pre-existing sparse blocks. Excludes construction, cache
// warm-up, token lookup, resource references, other device state and GPU work.
#include "background_replay.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using Replay=xi12::native::BackgroundReplay;
static_assert(sizeof(DWORD)==4 && sizeof(float)==4);
struct Maps {
    std::map<DWORD,DWORD> rs;
    std::map<uint32_t,DWORD> tss;
    std::map<DWORD,std::array<float,4>> vs,ps;
    Replay snapshot() const { return Replay(rs,tss,vs,ps); }
    template<class R,class T> void apply_states(R r,T t) const {
        for (const auto &p:rs) r(p.first,p.second);
        for (const auto &p:tss) t(p.first>>8,p.first&255,p.second);
    }
    template<class V,class P> void apply_constants(V v,P p) const {
        for (const auto &x:vs) v(x.first,x.second.data());
        for (const auto &x:ps) p(x.first,x.second.data());
    }
};

// Stride 197 permutes all 495 keys. The short prefixes give sparse sets
// inserted out of order. Changing seed changes every selected value.
void populate(Maps &m,unsigned n,DWORD seed) {
    for (unsigned i=0;i<n;++i) {
        const DWORD k=(197*i)%495;
        const DWORD word=((k+1)*0x9e3779b9u)^seed;
        if (k<167) m.rs[7+k]=word;
        else if (k<391) {
            const DWORD index=k-167;
            m.tss[((index/28)<<8)|(1+index%28)]=word;
        } else {
            auto &reg=k<487 ? m.vs[k-391] : m.ps[k-487];
            const DWORD bits[]={word,0x7fc00000u|(word&0x003fffffu),
                                (k&1)?0x80000000u:0u,(k&2)?1u:0xff800000u};
            std::memcpy(reg.data(),bits,sizeof bits);
        }
    }
}

// Exact order and values, including NaN payloads, signed zero and subnormals.
using Trace=std::vector<std::array<DWORD,7>>;
template<class Block> Trace trace(const Block &b) {
    Trace t;
    b.apply_states([&](DWORD k,DWORD v){ t.push_back({1,0,k,v}); },
                   [&](DWORD s,DWORD k,DWORD v){ t.push_back({2,s,k,v}); });
    auto constant=[&](DWORD kind,DWORD reg,const float *p) {
        t.push_back({kind,0,reg});
        std::memcpy(t.back().data()+3,p,16);
    };
    b.apply_constants([&](DWORD i,const float *p){ constant(3,i,p); },
                      [&](DWORD i,const float *p){ constant(4,i,p); });
    return t;
}

struct Image { DWORD rs[256],tss[8][32],vs[96][4],ps[8][4]; };

// A setter updates only when its value changes. The measured result depends
// on every call, including unchanged values, and is checked after each batch.
template<class Block> __declspec(noinline) unsigned apply_block(const Block &b,Image &out) {
    unsigned changes=0;
    auto scalar=[&](DWORD &dest,DWORD value) {
        if (dest!=value) { dest=value; ++changes; }
    };
    auto constant=[&](DWORD *dest,const float *p) {
        if (std::memcmp(dest,p,16)) { std::memcpy(dest,p,16); ++changes; }
    };
    b.apply_states([&](DWORD k,DWORD v){ scalar(out.rs[k],v); },
                   [&](DWORD s,DWORD k,DWORD v){ scalar(out.tss[s][k],v); });
    b.apply_constants([&](DWORD i,const float *p){ constant(out.vs[i],p); },
                      [&](DWORD i,const float *p){ constant(out.ps[i],p); });
    return changes;
}

bool verify(unsigned n) {
    Maps source;
    populate(source,n,17);
    const auto old=source.snapshot();
    const auto expected=trace(source);
    if (old.size()!=n || expected.size()!=n || trace(old)!=expected) return false;
    Image reference{},cached{};
    if (apply_block(source,reference)!=apply_block(old,cached) ||
        std::memcmp(&reference,&cached,sizeof cached)) return false;
    for (DWORD seed=18;seed<34;++seed) {
        populate(source,n,seed);
        const auto fresh=source.snapshot();
        if (fresh.size()!=n || trace(fresh)!=trace(source) || trace(old)!=expected ||
            apply_block(source,reference)!=n || apply_block(fresh,cached)!=n ||
            apply_block(source,reference)!=0 || apply_block(fresh,cached)!=0 ||
            std::memcmp(&reference,&cached,sizeof cached)) return false;
    }
    source={};
    return trace(old)==expected && trace(source.snapshot()).empty();
}

struct Timing { double ns=0,cycles=0; };
template<class Block>
Timing measure(const Block (&blocks)[2],Image &out,unsigned count,unsigned n) {
    apply_block(blocks[1],out);
    const auto thread=GetCurrentThread();
    ULONG64 first=0,last=0;
    unsigned changed=0;
    if (!QueryThreadCycleTime(thread,&first)) return {};
    const auto start=std::chrono::steady_clock::now();
    // X,X,Y,Y repeats, so exactly half the applies change every selected key.
    for (unsigned i=0;i<count;++i) changed+=apply_block(blocks[(i>>1)&1],out);
    const auto end=std::chrono::steady_clock::now();
    if (!QueryThreadCycleTime(thread,&last) || last<=first || changed!=n*(count/2)) return {};
    return {std::chrono::duration<double,std::nano>(end-start).count()/count,
            double(last-first)/count};
}

bool bench(unsigned n,unsigned count) {
    Maps maps[2];
    populate(maps[0],n,41);
    populate(maps[1],n,42);
    const Replay cache[]={maps[0].snapshot(),maps[1].snapshot()};
    Image out[2]{};
    if (!measure(maps,out[0],count,n).cycles || !measure(cache,out[1],count,n).cycles) return false;
    constexpr unsigned rounds=8;
    Timing totals[2]{};
    for (unsigned round=0;round<rounds;++round) {
        for (unsigned slot=0;slot<4;++slot) {
            // ABBA, then BAAB. Both arms use the same two immutable blocks.
            const unsigned arm=unsigned(slot==1 || slot==2)^(round&1u);
            const auto t=arm ? measure(cache,out[1],count,n) : measure(maps,out[0],count,n);
            if (t.ns<=0 || t.cycles<=0) return false;
            totals[arm].ns+=t.ns;
            totals[arm].cycles+=t.cycles;
            if ((slot&1u) && std::memcmp(&out[0],&out[1],sizeof(Image))) return false;
        }
    }
    for (unsigned arm=0;arm<2;++arm)
        std::printf("%u,%s,%u,%.2f,%.2f\n",n,arm?"cache":"maps",count*2*rounds,
                    totals[arm].ns/(2*rounds),totals[arm].cycles/(2*rounds));
    return true;
}
} // namespace

int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && std::strcmp(argv[1],"--bench"))) return 2;
    for (unsigned n:{0u,1u,2u,16u,64u,495u}) {
        if (!verify(n)) { std::printf("FAIL replay with %u keys\n",n); return 1; }
    }
    std::puts("PASS replay order, bits, counts, repeated applies and rebuilt snapshots.");
    if (argc==1) return 0;
    std::puts("Pre-existing blocks, four groups only. Half the applies change state.");
    std::puts("keys,variant,applies,mean_ns_per_apply,mean_thread_cycles_per_apply");
    if (!bench(2,65536) || !bench(16,32768) || !bench(64,8192) || !bench(495,2048)) {
        std::puts("FAIL benchmark clock, change count or output comparison");
        return 1;
    }
    return 0;
}
