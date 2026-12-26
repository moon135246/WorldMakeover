// Synthetic MRL3 plus length-only image files, no game assets or GPU.
struct TextureClock {
    using time_point=std::chrono::steady_clock::time_point;
    static inline time_point tick{};
    static time_point now(){return tick;}
};
void textureStageTest(Game& g){
    using namespace wm::textures;
    auto root=settingsDir/L"texture_stage";
    fs::create_directories(root/"pl");
    for(auto path:{"A","B","C"}){
        auto f=root/"pl"/(std::string(path)+".tex");
        std::ofstream(f,std::ios::binary).put(0);
        fs::resize_file(f,42*MiB);
    }
    auto table=[&](std::initializer_list<const char*> names){
        Bytes m(32+272*names.size());
        std::memcpy(m.data(),"MRL",3);
        put(m,20,uint32_t(names.size()));put(m,24,uint64_t(32));
        size_t offset=48;
        for(auto name:names){
            std::memcpy(m.data()+offset,name,strlen(name));
            offset+=272;
        }
        std::ofstream(root/"arm.mrl3",std::ios::binary).write((char*)m.data(),m.size());
    };
    table({"pl/A","pl/B","PL/a","pl/../pl/C","pl/missing"});
    check(images(root,"arm").empty(),"small, absent, duplicate or invalid dependencies");
    table({"pl/A","pl/B","pl/C","PL/a"});
    auto list=images(root,"arm");
    check(list.size()==3 && list.front().bytes==42*MiB,"bounded material table and case folding");
    struct Ref {
        uintptr_t value=1;
        Ref(uintptr_t manager,uintptr_t type,const std::string& name,const char* ext){
            value=manager!=107 && (manager!=103 || name!="pl\\A");
            check(manager && type==textureType && (name.starts_with("pl\\") || name.starts_with("PL\\")) &&
                  std::string_view(ext)==".tex","only named native textures requested");
        }
    };
    {
        using namespace std::chrono;
        Stage<Ref,TextureClock> flex;
        static unsigned queries;
        auto extra=[]()->uint64_t{++queries;return 999*MiB;};
        queries=0;
        flex.begin(101,1,extra);
        check(flex.defer(root,"arm",1) && flex.calls==3 && flex.spent==126*MiB &&
              queries==1 && flex.limit==288*MiB,"fast qualified batch, clamped once");
        flex.begin(101,2,extra);
        check(!flex.defer(root,"arm",1) && flex.limit==batchBytes && queries==1,"no query after final-frame wait");
        flex.begin(101,3,extra);
        check(flex.admit(85*MiB),"first request starts clock");
        flex.calls=1;flex.spent=85*MiB;
        TextureClock::tick+=milliseconds(1);
        check(!flex.admit(12*MiB) && flex.admit(11*MiB) && queries==1,"slow call keeps original byte ceiling");
        flex.begin(101,4,extra);
        flex.admit(85*MiB);flex.calls=1;flex.spent=85*MiB;
        check(flex.admit(85*MiB) && queries==2,"one extra fast request");
        flex.calls=2;flex.spent+=85*MiB;
        TextureClock::tick+=milliseconds(2);
        check(!flex.admit(1) && queries==2,"stop extra work immediately after a slow request");
        flex.begin(107,5,extra);
        check(flex.defer(root,"arm",1) && flex.failed && flex.calls==2 && queries==2,"failure closes extra allowance");
        flex.begin(101,6,extra);
        check(flex.admit(120*MiB),"one oversize request");
        flex.calls=1;flex.spent=120*MiB;
        check(!flex.admit(1),"oversized request remains alone");
        flex.calls=16;flex.spent=10;
        check(!flex.admit(1),"16 requests per frame even with large allowance");
        flex.begin(101,7,[]()->uint64_t{TextureClock::tick+=milliseconds(1);return maxBatch11;});
        check(flex.defer(root,"arm",1) && flex.calls==2,"slow budget observation consumes the time allowance");
    }
    Stage<Ref> s;
    auto held=[&]{
        auto& slots=s.jobs.at("arm").slots;
        return std::count_if(slots.begin(),slots.end(),[](auto& p){return bool(p->ref);});
    };
    s.begin(101,100);
    for(int i=0;i<16;++i)check(s.defer(root,"arm",1) && held()==2,"shared batch and per-frame cap");
    s.begin(101,120);
    check(s.defer(root,"arm",1) && held()==3,"no model in last upload frame");
    s.begin(101,140);
    check(!s.defer(root,"arm",1) && !s.defer(root,"arm",1) && held()==3,"ready for every wearer");
    s.begin(101,160);
    check(s.jobs.empty(),"drop references on frame after mount");
    check(s.defer(root,"arm",1),"new warmup");
    s.begin(101,170);
    check(s.defer(root,"arm",2) && held()==2,"rebuild on hot reload");
    s.begin(102,190);
    check(s.jobs.empty(),"new manager invalidates preload");
    s.defer(root,"arm",2);
    s.begin(102,610);s.begin(102,630);s.begin(102,650);
    check(s.jobs.empty(),"cancelled selection cannot pin texture references");
    check(s.pool.empty(),"expired plans drop all shared entries");
    // Distinct sizes fix request order independently of the sorting implementation.
    fs::resize_file(root/"pl"/"A.tex",43*MiB);
    fs::resize_file(root/"pl"/"B.tex",41*MiB);
    fs::copy_file(root/"arm.mrl3",root/"leg.mrl3",fs::copy_options::overwrite_existing);
    table({"PL/a","PL/B","PL/C"});
    s.begin(101,680);
    check(s.defer(root,"leg",1) && s.defer(root,"arm",1) && held()==2 &&
          s.calls==2 && s.spent==85*MiB,"overlap ignores case and charges only actual requests");
    s.begin(101,700);
    check(s.defer(root,"arm",1) && s.defer(root,"leg",1) && s.calls==1 && held()==3,
          "both consumers wait through the final shared request frame");
    s.begin(101,720);
    check(!s.defer(root,"leg",1) && !s.calls,"first consumer mounts without more requests");
    s.begin(101,740);
    check(s.jobs.size()==1 && held()==3 && !s.defer(root,"arm",1) && !s.calls,
          "second consumer outlives the first without losing references");
    s.begin(101,760);
    check(s.pool.empty() && s.defer(root,"leg",1),"no permanent texture cache");
    s.begin(101,780);
    check(s.defer(root,"arm",2) && s.calls==2,"changed generation never borrows an old plan");
    s.begin(103,800);
    check(s.pool.empty() && s.defer(root,"leg",1) && s.calls==2,"manager switch clears shared requests");
    s.begin(103,820);
    check(s.defer(root,"arm",1) && s.calls==2 && held()==3,"failed request is retried by the next consumer");
    s.begin(104,840);
    check(s.defer(root,"leg",1),"start a plan before a same-size file replacement");
    for(auto file:{"A","B","C"}){
        auto p=root/"pl"/(std::string(file)+".tex");
        fs::last_write_time(p,fs::last_write_time(p)-std::chrono::seconds(3));
    }
    s.begin(104,860);
    check(s.defer(root,"arm",1) && s.calls==2,"new file time invalidates sharing");
    s.begin(106,862);
    check(s.defer(root,"leg",1) && s.defer(root,"arm",1),"faster plan begins sharing");
    s.begin(106,864);
    check(s.defer(root,"leg",1) && s.calls==1,"producer finishes while consumer waits");
    s.begin(106,866);
    check(!s.defer(root,"leg",1),"producer consumed before consumer visits the tail");
    s.begin(106,868);
    check(s.jobs.size()==1 && !s.defer(root,"arm",1) && !s.calls && held()==3,
          "later consumer already owns the tail after producer leaves");
    fs::resize_file(root/"pl"/"A.tex",120*MiB);
    s.begin(105,880);
    check(s.defer(root,"leg",1) && s.defer(root,"arm",1) && s.calls==1 && s.spent==120*MiB &&
          held()==1,"one oversized image still progresses and shares under an exhausted budget");
    fs::remove(root/"leg.mrl3");
    fs::resize_file(root/"arm.mrl3",64);
    check(!s.defer(root,"arm",3),"truncated table uses native path");
    for(auto path:{"A","B","C"})fs::remove(root/"pl"/(std::string(path)+".tex"));

    g.reset(wolf);g.join(5,wolf);g.stable();
    g.cfg.self=bath;g.cfg.peers=bath;
    auto poll=[&](bool warm){
        Batch b{g.now+=32};b.equip=Game::issue;b.extra=Game::accessoryCall;
        if(warm)b.defer=[](const std::string&){return true;};
        g.view=g.scheduler.poll(g.base,g.cfg,b);
    };
    poll(true);
    check(g.calls.empty() && g.clean() && g.view.rows[g.me].pending==31 &&
          !g.view.rows[5].finished,"warming does not issue, claim or confirm");
    g.cfg.self=follow;g.cfg.peers=follow;poll(false);
    check(g.clean() && g.calls.empty(),"undo before assembly is a no-op");
    g.cfg.self=bath;g.cfg.peers=bath;poll(true);g.leave(5);
    for(int i=0;i<10;++i)poll(false);
    check(g.players[g.me].getIds()==bath && g.calls.size()==5,"no command for departed peer");
    g.cfg.self=follow;g.run(600);
    check(g.players[g.me].getIds()==wolf && g.clean(),"original survives texture gate");
    passed("large texture preload, change, cancel, departure and restore");
}
