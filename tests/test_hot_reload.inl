// Production routing, real directory notifications in a private output tree,
// synthetic roster and native setter. No installed files or game required.
void hotReload(Game& g){
    nativeRoot=settingsDir/L"reload"/L"nativePC";
    auto path=armorPath("pl105_0000",1,'f');
    auto file=nativeRoot/(path+".mod3");
    fs::create_directories(file.parent_path());
    std::string bytes(448,'\0');bytes.replace(0,3,"MOD");
    std::ofstream(file,std::ios::binary)<<bytes;
    auto mtime=fs::last_write_time(file);
    const auto body=hot::scope(L"F_EQUIP/PL105_0000/BODY/mod/f_body105_0000.MOD3");
    const auto suit=hot::scope(L"f_equip\\pl105_0000");
    check(body==R"(pl\f_equip\pl105_0000\body\)" && hot::matches({body},path),"body prefix");
    check(hot::scope(L"textures\\abc.tex").empty() && hot::scope(L"f_equip\\pl105_0000\\body\\other.tmp").empty() &&
          !hot::matches({body},armorPath("pl105_0000",1,'m')) && !hot::matches({body},armorPath("pl105_0000",2,'f')),"slot sex and file boundaries");
    auto& c=hot::cycle();
    auto reset=[&](){
        c={};hot::requested=false;g.reset(wolf);g.cfg.self=wolf;g.stable();g.run(900);
    };
    auto request=[&](){hot::requested=true;notifyHunterEdit();g.step();};
    auto mark=[&](const std::string& scope){c.mark(scope,g.now);g.run(600);};
    reset();
    {
        hot::Directory reader;
        auto pump=[&](){reader.poll(g.now,[&](std::string key){c.mark(std::move(key),g.now);});};
        pump();bytes[322]='B';std::ofstream(file,std::ios::binary)<<bytes;fs::last_write_time(file,mtime);
        for(int tries=0;tries<80 && c.dirty.empty();tries++){Sleep(5);pump();}
        check(c.dirty.contains(body),"real same-time same-size file change");
    }
    g.run(1100);
    check(g.calls.empty() && !c.start,"no forced swap from copying alone");
    request();g.run(260);
    check(g.calls.size()==1 && g.calls[0].part==1 && g.calls[0].id!=300,"reselect changes only body");
    check(c.blocks(path) && !c.blocks(armorPath("pl106_0000",1,'f')),"NPC drain follows changed path");
    g.run(1200);
    check(g.calls.size()==2 && g.players[g.me].getIds()==wolf && g.cfg.self==wolf && g.clean(),"restore exact stock outfit");
    request();g.run(1200);check(g.calls.size()==2,"clean reselect is a no-op");
    passed("real directory replace, unchanged timestamp, reselect, dirty body only");

    reset();mark(suit);
    auto& h=g.players[g.me];
    h.set(bath);h.equipment(bath);h.layered(bath);
    auto at=g.now;g.run(370);
    check(h.getIds()==bath && g.calls.empty() && c.start,"fixed target waits for native release");
    g.run(1200);
    check(h.getIds()==wolf && g.calls.size()==5 && g.calls.front().now-at>=520,"fixed suit resumes once");
    std::cout<<"PASS fixed 300 native 512 delay="<<g.calls.front().now-at<<"ms\n";
    g.cfg.self=follow;request();g.run(1300);
    check(h.getIds()==bath && g.clean(),"restore latest native metadata");

    reset();mark(suit);g.cfg.self=bath;request();g.run(110);
    check(h.getIds()==bath && g.calls.size()==5,"direct switch goes to real destination");
    g.cfg.self=wolf;request();g.run(220);
    check(h.getIds()==bath && g.calls.size()==5,"rapid return blocked");
    g.run(1200);
    check(h.getIds()==wolf && g.calls.size()==10,"rapid return resumes");
    reset();g.cfg.self=follow;g.stable();mark(suit);
    h.set(bath);h.equipment(bath);h.layered(bath);g.run(310);
    check(c.start && c.blocks(path) && g.calls.empty(),"native follow still refreshes changed NPCs");
    g.run(1200);check(g.clean() && h.getIds()==bath && g.calls.empty(),"native follow stays native");
    passed("rapid direct return, native follow, latest original");

    reset();g.join(1,wolf);g.join(2,wolf,'m');g.join(6,bath);g.stable();mark(suit);
    request();g.run(320);
    check(h.getIds()!=wolf && g.players[1].getIds()!=wolf && g.players[2].getIds()==wolf &&
          g.players[6].getIds()==bath && g.calls.size()==10,"drain only shared female path");
    g.leave(1);g.run(120);g.join(1,all(508),'f',true,135);g.run(1350);
    check(g.players[1].getIds()==all(508) && h.getIds()==wolf && g.clean(),"slot reuse during reload");
    reset();mark(suit);request();g.run(200);g.cfg.self=bath;request();g.run(1200);
    check(h.getIds()==bath && g.calls.size()==10,"new user rule wins during drain");
    g.cfg.self=follow;request();g.run(1000);check(g.clean() && h.getIds()==wolf,"detour never becomes original");
    passed("same-path holders, sex split, peer departure, latest rule wins");

    reset();c.mark(suit,g.now);h.set(bath);h.equipment(bath);request();g.run(450);
    check(g.calls.empty(),"no return while files settle");
    g.run(1300);check(h.getIds()==wolf && g.calls.size()==5,"coalesced one return");
    reset();mark(body);h.fail=2;request();g.run(4600);
    check(!c.start && !c.armed && h.getIds()==wolf && g.clean(),"failed temporary request bounded");
    reset();mark(suit);g.cfg.self=bath;request();g.run(1250);
    check(!c.start && h.getIds()==bath && g.calls.size()==5,"direct switch no extra writes");
    reset();mark(body);g.scheduler.hotLocal.area=302;g.scheduler.stage=306;rescanHunters=true;g.run(260);
    check(c.start && g.calls.size()==1,"scene change with unchanged IDs");
    g.run(1300);check(g.clean() && h.getIds()==wolf,"scene refresh complete");
    passed("copy race, timeout, scene-only refresh");
    reset();std::ofstream(file,std::ios::binary)<<"MOD";mark(body);request();g.run(2700);
    check(g.calls.empty() && !c.start && !c.armed,"truncated file preserves old model");
    std::ofstream(file,std::ios::binary)<<bytes;request();g.run(1650);
    check(g.calls.size()==2 && g.clean(),"complete file succeeds after retry");
    passed("truncated MOD3 skipped and recovered");
    reset();mark(body);h.busy(true);request();g.run(4000);
    check(g.calls.empty() && c.armed && !c.start,"unready player must not consume reload");
    h.busy(false);g.run(1500);
    check(g.calls.size()==2 && g.clean() && !c.start,"post-load stable gear responds once");
    passed("long scene transition retains pending refresh");
    reset();
    auto faceScope=hot::scope(L"M_FACE/Face003/mod/M_face003.MOD3");
    check(faceScope==R"(pl\m_face\face003\)" && hot::scope(L"m_face/face003")==faceScope &&
          hot::scope(L"m_face/face003/mod/m_face004.mod3").empty() &&
          hot::scope(L"m_face/face003/mod/f_face003.mod3").empty(),"strict independent face scope");
    auto faceFile=nativeRoot/(facePath('m',3)+".mod3");
    fs::create_directories(faceFile.parent_path());
    std::ofstream(faceFile,std::ios::binary)<<"MOD";
    check(!hot::available(faceScope),"incomplete portrait");
    std::ofstream(faceFile,std::ios::binary)<<bytes;
    check(hot::available(faceScope),"complete portrait");
    g.cfg.self=modelSuit("pl069_0000")->ids;request();g.run(1200);
    check(h.getIds()==g.cfg.self,"wear Ryu");
    auto& unit=h.unit(7);auto& table=h.models[7].table;
    unit.resize(0xa00);
    put(h.ctrl,0x3f0,address(unit));put(h.gear,0x300,address(unit));
    put(unit,0,g.base+0x3451520);put(unit,0x998,address(h.actor));
    put(table,0xa8,address(unit));put(table,0xb0,162u);
    auto owner=g.scheduler.capture[g.me].owner;
    check(independentFace(owner).path==facePath('m',3),"actual opposite-sex face mount");
    put(unit,0x998,P{});check(!independentFace(owner).unit,"detached face");
    put(unit,0x998,address(h.actor));put(table,0xb0,161u);
    check(!independentFace(owner).unit,"stale rig count");put(table,0xb0,162u);
    h.models[7].path(armorPath("pl069_0000",0,'m'));
    check(!independentFace(owner).unit,"HelmFace stays on armor channel zero");
    h.models[7].path(facePath('m',3));
    g.calls.clear();mark(faceScope);
    check(g.calls.empty(),"face copy alone does not equip");
    request();g.run(1800);
    check(g.calls.size()==2 && !g.calls[0].part && !g.calls[1].part && h.getIds()==g.cfg.self &&
          independentFace(owner).path==facePath('m',3),"only head detours for changed independent face");
    g.cfg.self=follow;request();g.run(1200);
    check(h.getIds()==wolf && independentFace(owner).path==facePath('f',7) && g.clean(),"restore face and ice after reselect");
    passed("independent face ownership, HelmFace, hot reload, head-only detour, exact undo");
    c={};hot::versions.store({});hot::requested=false;nativeRoot.clear();
}
