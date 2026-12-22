    {
        using Trial = xi12::native::BackgroundComparison;
        Trial c;
        CHECK(!c.update(1,false,true,5,7,9));
        CHECK(c.stage == Trial::Waiting && !c.running());
        CHECK(c.update(100,true,true,5,7,9));
        CHECK(c.stage == Trial::Audit1 && !strcmp(c.name(),"audit1"));
        unsigned transitions = 0;
        for (uint64_t elapsed=200; elapsed<=180000; elapsed+=200) {
            const bool changed=c.update(100+elapsed,true,true,5,7,9);
            transitions+=changed;
            CHECK(changed == (elapsed%60000==0));
            CHECK(c.stage == (elapsed<60000 ? Trial::Audit1 : elapsed<120000 ? Trial::Depth :
                              elapsed<180000 ? Trial::Audit2 : Trial::Done));
        }
        CHECK(transitions==3 && !c.running() && !strcmp(c.name(),"done"));
        CHECK(!c.update(181000,true,true,5,7,9) && !c.cancel());
        for(int phase=0;phase<3;++phase) for(int issue=0;issue<7;++issue) {
            Trial t;
            CHECK(t.update(1000,true,true,5,7,9));
            for (int i=1;i<=phase*300;++i) t.update(1000+200*i,false,true,5,7,9);
            CHECK(t.running());
            const auto now = t.last;
            CHECK(issue==6 ? t.cancel() : t.update(issue==0 ? now-1 : now+(issue==1?350:201),false,
                issue!=2,issue==3 ? 4 : 5,issue==4 ? 8 : 7,issue==5 ? 33 : 9));
            CHECK(t.stage==Trial::Aborted && !strcmp(t.name(),"aborted"));
            CHECK(!t.update(now+333,true,true,5,7,9) && !t.running());
        }
        Trial idle;
        CHECK(idle.update(1,true,false,5,7,9) && idle.stage==Trial::Aborted);
    }
