// Win32 CPU-only check of the four D3DSBT_ALL maps. Shared work (textures,
// matrices, lights, streams, COM references, token lookup and device setters)
// is outside this test. The microbenchmark is not a game or GPU measurement.
#include "background_state.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using Dense=xi12::native::BackgroundFullState;
using xi12::native::full_state_covers;
constexpr DWORD inside[]={7,173}, below[]={6,7}, above[]={173,174};
static_assert(full_state_covers(inside) && !full_state_covers(below) && !full_state_covers(above));
static_assert(sizeof(DWORD)==4 && sizeof(float)==4);

struct Image {
    DWORD rs[256], tss[8][32];
    float vs[96][4], ps[8][4];
};

void fill(Image &a,DWORD seed) {
    auto next=[&] { return seed=seed*1664525u+1013904223u; };
    for (auto &v:a.rs) v=next();
    for (auto &row:a.tss) for (auto &v:row) v=next();
    const DWORD edge[]={0u,0x80000000u,0x7f800000u,0xff800000u,
                        1u,0x807fffffu,0x7fc12345u,0xffc54321u};
    auto constants=[&](auto &rows) {
        unsigned i=0;
        for (auto &row:rows) for (auto &v:row) {
            const DWORD bits=i<8 ? edge[i] : next();
            std::memcpy(&v,&bits,4);
            ++i;
        }
    };
    constants(a.vs);
    constants(a.ps);
}

// Independent reference: one insertion per final key. Redundant pixel and
// vertex subset insertions of the original full block are omitted in timing.
struct Maps {
    std::map<DWORD,DWORD> rs;
    std::map<uint32_t,DWORD> tss;
    std::map<DWORD,std::array<float,4>> vs,ps;
    void capture(const DWORD (&r)[256],const DWORD (&t)[8][32],
                 const float (&v)[96][4],const float (&p)[8][4]) {
        for (DWORD k=7;k<=173;++k) rs[k]=r[k];
        for (DWORD s=0;s<8;++s) for (DWORD k=1;k<=28;++k) tss[(s<<8)|k]=t[s][k];
        for (DWORD i=0;i<96;++i) std::memcpy(vs[i].data(),v[i],16);
        for (DWORD i=0;i<8;++i) std::memcpy(ps[i].data(),p[i],16);
    }
    template<class R,class T,class V,class P>
    void apply(R r,T t,V v,P p) const {
        for (const auto &x:rs) r(x.first,x.second);
        for (const auto &x:tss) t(x.first>>8,x.first&255,x.second);
        for (const auto &x:vs) v(x.first,x.second.data());
        for (const auto &x:ps) p(x.first,x.second.data());
    }
};

// Preserve order, stage and key independently. Compare all four constant
// lanes as bits, including signed zero, subnormals and NaN payloads.
using Trace=std::vector<std::array<DWORD,7>>;
template<class Block> Trace trace(const Block &b) {
    Trace calls;
    calls.reserve(495);
    auto constant=[&](DWORD kind,DWORD reg,const float *p) {
        calls.push_back({kind,0,reg});
        std::memcpy(calls.back().data()+3,p,16);
    };
    b.apply([&](DWORD k,DWORD v){ calls.push_back({1,0,k,v}); },
            [&](DWORD s,DWORD k,DWORD v){ calls.push_back({2,s,k,v}); },
            [&](DWORD i,const float *p){ constant(3,i,p); },
            [&](DWORD i,const float *p){ constant(4,i,p); });
    return calls;
}

bool verify() {
    Dense block,independent;
    Maps maps;
    Trace original;
    Image source{};
    for (DWORD pass=0;pass<64;++pass) {
        if (pass==63) std::memset(&source,0,sizeof source);
        else fill(source,pass+1);
        maps.capture(source.rs,source.tss,source.vs,source.ps);
        block.capture(source.rs,source.tss,source.vs,source.ps);
        const auto expected=trace(maps);
        if (!pass) {
            independent.capture(source.rs,source.tss,source.vs,source.ps);
            original=expected;
        }
        // Invalidate every source byte before reading either snapshot.
        std::memset(&source,0x5a,sizeof source);
        if (expected.size()!=495 || trace(block)!=expected || trace(block)!=expected ||
            trace(independent)!=original) {
            std::printf("FAIL state block on capture %lu\n",pass);
            return false;
        }
    }
    std::puts("PASS 64 full captures, 495 ordered calls each, repeated apply and independent snapshots.");
    return true;
}

// Keep the entire output observable across the call boundary. Both variants
// do a heap create/capture, replay into the same kind of target and delete.
template<class Block> __declspec(noinline) Block *create_block(const Image &a) {
    auto *b=new Block;
    b->capture(a.rs,a.tss,a.vs,a.ps);
    return b;
}
template<class Block> __declspec(noinline) void replay(const Block &b,Image &out) {
    b.apply([&](DWORD k,DWORD v){ out.rs[k]=v; },
            [&](DWORD s,DWORD k,DWORD v){ out.tss[s][k]=v; },
            [&](DWORD i,const float *p){ std::memcpy(out.vs[i],p,16); },
            [&](DWORD i,const float *p){ std::memcpy(out.ps[i],p,16); });
}

constexpr unsigned batch=1024;
struct Timing { double ns=0,cycles=0; };
template<class Block> Timing measure(const Image &a,Image &out) {
    ULONG64 first=0,last=0;
    const auto thread=GetCurrentThread();
    if (!QueryThreadCycleTime(thread,&first)) return {};
    const auto start=std::chrono::steady_clock::now();
    for (unsigned i=0;i<batch;++i) {
        auto *b=create_block<Block>(a);
        replay(*b,out);
        delete b;
    }
    const auto end=std::chrono::steady_clock::now();
    if (!QueryThreadCycleTime(thread,&last) || last<=first) return {};
    return {std::chrono::duration<double,std::nano>(end-start).count()/batch,double(last-first)/batch};
}

bool benchmark() {
    Image source{},out[2]{};
    fill(source,71);
    measure<Maps>(source,out[0]);
    measure<Dense>(source,out[1]);
    constexpr unsigned rounds=8;
    Timing sum[2]{};
    for (unsigned round=0;round<rounds;++round) {
        fill(source,round+72);
        for (unsigned slot=0;slot<4;++slot) {
            // Alternate ABBA and BAAB. Identical source for each quartet.
            const unsigned arm=((slot==1 || slot==2)?1u:0u)^(round&1u);
            const auto t=arm ? measure<Dense>(source,out[1]) : measure<Maps>(source,out[0]);
            if (t.cycles<=0 || t.ns<=0) {
                std::puts("FAIL benchmark clock");
                return false;
            }
            sum[arm].cycles+=t.cycles;
            sum[arm].ns+=t.ns;
            if ((slot&1u) && std::memcmp(&out[0],&out[1],sizeof(Image))) {
                std::puts("FAIL benchmark output mismatch");
                return false;
            }
        }
    }
    std::puts("Four groups only, synthetic create/apply/delete. Excludes shared device work.");
    std::puts("variant,blocks,mean_ns_per_block,mean_thread_cycles_per_block");
    for (unsigned arm=0;arm<2;++arm)
        std::printf("%s,%u,%.2f,%.2f\n",arm?"dense":"maps",batch*2*rounds,
                    sum[arm].ns/(2*rounds),sum[arm].cycles/(2*rounds));
    return true;
}
} // namespace

int main(int argc,char **argv) {
    if (argc>2 || (argc==2 && std::strcmp(argv[1],"--bench"))) return 2;
    if (!verify()) return 1;
    return argc==1 || benchmark() ? 0 : 1;
}
