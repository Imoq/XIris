// Policy shared with the native trial. No D3D or Windows dependencies here.
{
    BackgroundWatch w;
    for (unsigned i=0; i<29; ++i) CHECK(!w.trip(true,i<19));
    CHECK(w.trip(true,false));
    for (unsigned i=0; i<30; ++i) CHECK(!w.trip(true,i<20));
    for (unsigned i=0; i<29; ++i) CHECK(!w.trip(true,false));
    CHECK(!w.trip(false,false) && !w.trip(true,false));
}
{
    BackgroundDraw d;
    unsigned full = 0, depth = 0, skipped = 0;
    for (unsigned mask = 0; mask < 16; ++mask) {
        bool ok=(mask&1u)!=0, blend=(mask&2u)!=0, rigid=(mask&4u)!=0, water=(mask&8u)!=0;
        for (int alpha = -1; alpha <= 3; ++alpha) {
            int route=d.classify(ok,alpha,blend,rigid,water);
            if (route==1) ++depth;
            else if (route==2) ++skipped;
            else ++full;
            CHECK((route==0) == (!ok || rigid || water || alpha==-1 || alpha==1 || alpha==3));
            CHECK(route==0 || (blend ? route==2 : route==1));
        }
    }
    CHECK(full==76 && depth==2 && skipped==2);
}
{
    BackgroundScenePolicy s;
    CHECK(!s.begin(10,100,7,3,8,6,true,true));   // nothing has ever been saved
    s.finish(100,true,true,false,false);
    CHECK(s.valid && !s.replay);
    CHECK(s.begin(11,166,7,3,8,6,true,true));
    s.finish(166,true,false,true,false);
    CHECK(s.valid && s.captured==100 && s.retain(false));
    CHECK(!s.begin(12,233,7,3,8,7,true,true));   // material/geometry revision
    s.finish(234,true,true,false,false);
    CHECK(!s.begin(13,300,7,3,9,7,true,true));   // epoch
    s.finish(300,true,true,false,false);
    CHECK(!s.begin(14,366,7,4,9,7,true,true));   // zone
    s.finish(366,true,true,false,false);
    CHECK(!s.begin(15,433,8,4,9,7,true,true));   // player
    s.finish(433,true,true,false,false);
    CHECK(!s.begin(17,500,8,4,9,7,true,true));   // missed scene
    s.finish(500,true,true,false,false);
    CHECK(!s.begin(18,499,8,4,9,7,true,true));   // backwards time
    s.finish(499,true,true,false,false);
    CHECK(!s.begin(19,1499,8,4,9,7,true,true)); // 1000 ms expiration
    s.finish(1499,true,true,false,false);
    CHECK(!s.begin(20,1510,8,4,9,7,false,true));
    CHECK(!s.retain(false) && !s.valid && !s.admitted);
    CHECK(!s.begin(21,1600,8,4,9,7,true,false));
    s.finish(1600,false,true,false,false);       // failed complete render
    CHECK(!s.valid && !s.admitted);
    CHECK(!s.begin(22,1666,8,4,9,7,true,false));
    s.finish(1666,true,true,false,false);
    CHECK(s.begin(23,1733,8,4,9,7,true,true));
    s.finish(1733,false,false,false,true);
    CHECK(s.failed && !s.valid && s.retain(false)); // late failure cannot leak stale output
    s.forget();
    CHECK(!s.begin(24,1800,8,4,9,7,true,true) && !s.admitted && !s.retain(false));
}
{
    BackgroundScenePolicy s;
    BackgroundPacer p;
    for (unsigned i=0; i<3; ++i) p.advance(i*200u,7,3,true);
    unsigned from_cache=0, fresh=0;
    for (unsigned i=0; i<900; ++i) {
        uint64_t now=600u+i*1000u/15u;
        bool cached=s.begin(i,now,7,3,13,1,true,p.holding(now+24,7,3));
        s.finish(now,true,!cached,cached,false);
        bool hold=p.advance(now,7,3,s.admitted && s.valid);
        CHECK(hold==cached && p.active && !s.failed);
        if (s.retain(hold)) ++from_cache;
        else ++fresh;
    }
    CHECK(from_cache==840 && fresh==60);
}
