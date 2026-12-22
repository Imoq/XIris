#include "background_detail.hpp"
#include <thread>
#include <cstdio>
using namespace xi12::native;
using D=BackgroundDetail;
using C=BackgroundCpu;
#define CHECK(t) do{if(!(t)){std::printf("FAIL %d %s\n",__LINE__,#t);return 1;} ++checks;}while(false)
int main(){
    D d{};
    int checks=0;
    const uint64_t base=(1ull<<34)+300;
    CHECK(D::bucket(base,base-1)==30 && D::bucket(base,base+60000)==30 && !D::use(30));
    int a=0,b=0;
    for(unsigned k=0;k<30;++k){
        CHECK(D::bucket(base,base+2000*k)==k);
        CHECK(D::bucket(base,base+2000*k+1999)==k);
        if(k>=4 && k<28) {
            CHECK(D::use(k)==((k%4==1)||(k%4==2)));
            if(D::use(k)) ++b; else ++a;
        } else CHECK(D::use(k));
    }
    CHECK(a==12 && b==12);
    C f{};
    f.tid=123;
    for(unsigned i=0;i<C::Count;++i) f.cycle[i]=base+i*100;
    d.sample.bin=5;
    d.sample.first[D::ActorStart]=base+115;
    d.sample.first[D::ActorFinish]=base+207;
    d.sample.first[D::ScanDone]=base+265;
    d.sample.first[D::Ui]=base+460;
    d.sample.calls[D::ActorStart]=d.sample.calls[D::ActorFinish]=d.sample.calls[D::ScanDone]=1;
    d.sample.calls[D::Ui]=301;
    auto &o=d.per[5];
    d.add(f,7,9,11,1,123);
    CHECK(o.n==1 && o.work==700 && o.before==100 && o.after==100 && !o.bad);
    CHECK(o.actor==92 && o.scan==58 && o.actors==1 && o.scans==1);
    CHECK(o.hits==9 && o.misses==11 && o.binds==7 && o.saved_loops==1);
    CHECK(d.landmarks[D::Ui][2].calls==301 && d.landmarks[D::Ui][2].offset==60);
    CHECK(d.landmarks[D::ActorStart][0].total==100 && d.landmarks[D::ActorFinish][1].offset==7);
    ++d.sample.calls[D::ActorStart];
    d.add(f,0,0,0,0,123);
    CHECK(o.n==2 && o.actors==1 && o.scans==2 && o.actor==92 && o.scan==116);
    // Present can separate a scene's return and scan from its original start.
    const auto pair=[&](unsigned start,unsigned finish,unsigned done,unsigned finishes=1,unsigned scans=1) {
        D trial{};
        auto &s=trial.sample;
        s.bin=4;
        s.first[D::ActorStart]=base+start; s.calls[D::ActorStart]=1;
        s.first[D::ActorFinish]=base+finish; s.calls[D::ActorFinish]=finishes;
        s.first[D::ScanDone]=base+done; s.calls[D::ScanDone]=scans;
        trial.add(f,0,0,0,0,123);
        return trial.per[4];
    };
    const auto split=pair(199,102,105);
    CHECK(split.n==1 && split.work==700 && !split.bad && !split.actors && !split.actor);
    CHECK(split.scans==1 && split.scan==3);
    const auto duplicate=pair(115,207,265,2);
    CHECK(!duplicate.actors && !duplicate.scans);
    const auto missing=pair(115,207,265,1,0);
    CHECK(missing.actors==1 && missing.actor==92 && !missing.scans);
    CHECK(!pair(115,207,206).scans && !pair(115,207,501).scans && !pair(115,99,265).scans);
    const auto edges=pair(100,207,500);
    CHECK(edges.actor==107 && edges.scan==293);
    {
        D log{};
        auto &s=log.sample;
        s.bin=6; s.created=3; s.all=2; s.dense=2; s.recorded=1;
        s.applied=5; s.dense_applied=4; s.captured=6;
        s.last_end=base+480; s.last_visibility=base+425;
        log.add(f,0,0,0,0,123);
        const auto &m=log.per[6];
        CHECK(m.created==3 && m.all==2 && m.dense==2 && m.recorded==1);
        CHECK(m.applied==5 && m.dense_applied==4 && m.captured==6);
        CHECK(m.ends==1 && m.after_end==20 && m.vis==1 && m.after_vis==75);
        s.last_end=base+399; s.last_visibility=base+501;
        log.add(f,0,0,0,0,123);
        CHECK(m.ends==1 && m.vis==1 && m.after_end==20 && m.after_vis==75);
        log.add(f,0,0,0,0,0);
        CHECK(m.n==2 && m.bad==1 && m.dense==4 && m.after_end==20);
    }
    d.add(f,0,0,0,0,122);
    f.cycle[C::Scene]=0;
    d.add(f,0,0,0,0,123);
    CHECK(o.bad==2 && o.n==2 && o.work==1400);
    d.sample={};
    d.add(f,0,0,0,0,123);
    CHECK(o.bad==2 && o.n==2);
    detail_active=&d.sample;
    detail_hit(D::Draw);
    const auto first=d.sample.first[D::Draw];
    CHECK(first && d.sample.calls[D::Draw]==1);
    std::thread other([] {detail_hit(D::Draw);});
    other.join();
    CHECK(d.sample.calls[D::Draw]==1);
    detail_hit(D::Draw);
    d.sample.counts_only=true;
    detail_hit(D::Draw);
    CHECK(d.sample.first[D::Draw]==first && d.sample.calls[D::Draw]==2);
    CHECK(D::use(0));
    detail_active=nullptr;
    detail_hit(D::Draw);
    CHECK(d.sample.first[D::Draw]==first && d.sample.calls[D::Draw]==2);
    std::printf("PASS %d detail checks. Balanced windows, thread isolation, first events, nested calls and invalid samples.\n",checks);
}
