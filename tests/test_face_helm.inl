// The native armor setter selects an ID in slot 0. HelmFace puts the
// actual helmet on the facial unit when the face accessory is refreshed.
void mountHelm(Hunter& p) {
    const int id=p.getIds()[0];
    if(id!=504 && id!=510){
        p.models[7].path("pl\\f_face\\face000\\mod\\f_face000");
        return;
    }
    p.models[0].path("pl\\HelmFace\\empty_helm");
    auto& face=p.unit(7);
    auto& model=p.models[7];
    face.resize(0x1100);
    put(p.ctrl,0x3f0,address(face));
    put(face,0,Game::active->base+0x3451520);
    put(face,0x998,address(p.actor));
    put(face,0x4a0,144u);
    put(face,0x4a8,address(p.poses[7]));
    put(face,0x2a0,address(model.table));
    put(model.table,0xa8,address(model.rows));
    put(model.table,0xb0,144u);
    model.path(armorPath("pl128_0000",0,p.sex));
}
void faceHelm(Game& g) {
    auto astra=all(504);
    g.reset(all(306));g.helm=true;g.onFace=mountHelm;g.slow=true;g.stable();
    auto& me=g.players[g.me];
    auto& view=g.view.rows[g.me];
    g.cfg.self=astra;rescanHunters=true;g.step();
    check(g.calls.size()==1 && g.calls.front().part==0 && g.extra==2,"first head only");
    g.run(2700);
    std::cout<<"HelmFace 306->504 ready="<<std::popcount(view.finished)
             <<" failed="<<view.failed<<" calls="<<g.calls.size()<<" ids=";
    for(auto id:me.getIds())std::cout<<id<<' ';
    std::cout<<'\n';
    auto ok=view.finished==31 && !view.failed && g.calls.size()==5 && me.getIds()==astra;
    g.cfg.self=wolf;rescanHunters=true;g.run(800);
    std::cout<<"HelmFace ->300 ready="<<std::popcount(view.finished)
             <<" failed="<<view.failed<<" calls="<<g.calls.size()<<'\n';
    check(ok && view.finished==31 && me.getIds()==wolf && g.calls.size()==10,"face helm blocked outfit");
    g.cfg.self=follow;g.run(900);
    check(me.getIds()==all(306) && g.clean() && g.calls.size()==15,"original after face helm");
    g.slow=false;
    passed("HelmFace staggered head, remaining four pieces, switch and exact undo");

    // Native assignment with an alias, then change the real head and undo.
    auto original=astra;original[0]=510;
    g.reset(original);g.helm=true;g.onFace=mountHelm;mountHelm(me);
    g.cfg.self=astra;g.stable();g.run(450);
    auto& mine=g.scheduler.capture[g.me];
    check(view.finished==31 && view.actual[0]==510 && g.calls.empty(),"native alias");
    auto head=mine.parts[0];
    check(head.unit==address(me.unit(7)) && head.resource==address(me.models[7].table) &&
          std::string(head.path)==armorPath("pl128_0000",0,'f') && !head.chain,"effective face and resource");
    // A replacement can retire HelmFace's placeholder between the scan
    // and variant/UI checks. A caught first-chance fault still consumes
    // a guard page and triggers third-party crash observers.
    auto stalePair=[&](bool linked,bool real){
        void* dead=VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE|PAGE_GUARD);
        check(dead!=nullptr,"guarded helmet allocation");
        auto stale=head;
        auto& unit=me.unit(real?7:0);
        auto& model=real?stale.resource:stale.helm.model;
        const auto saved=model;
        model=reinterpret_cast<P>(dead);
        if(linked)put(unit,0x2a0,model);
        bool rejected=!partCurrent(mine.owner,0,stale);
        if(linked){
            Part scanned{};
            rejected=!readPart(mine.owner,0,&scanned,true) && rejected;
            put(unit,0x2a0,saved);
        }
        MEMORY_BASIC_INFORMATION info{};
        bool untouched=VirtualQuery(dead,&info,sizeof(info)) && (info.Protect&PAGE_GUARD);
        VirtualFree(dead,0,MEM_RELEASE);
        std::cout<<"HelmFace retired linked="<<linked<<" real="<<real<<" rejected="<<rejected
                 <<" untouched="<<untouched<<'\n';
        return rejected && untouched && partCurrent(mine.owner,0,head);
    };
    const bool stubGone=stalePair(false,false),realGone=stalePair(false,true);
    const bool staleStub=stalePair(true,false),staleReal=stalePair(true,true);
    check(stubGone && realGone && staleStub && staleReal,"retired helmet was dereferenced or accepted");
    passed("HelmFace retired placeholder and real model, including delayed slot clear");
    auto helmet=follow;helmet[0]=300;g.cfg.self=helmet;g.run(680);
    check(me.getIds()[0]==300 && g.calls.size()==1,"only head replaced");
    g.cfg.self=follow;g.run(750);
    check(me.getIds()==original && g.clean() && view.finished==31 && g.calls.size()==2,"exact native alias undo");

    // Only the identity of the face/rig can stay stable across animation
    // buffer changes. Stale observations must not be used as live handles.
    for(int n=0;n<8;n++){
        put(me.unit(7),0x4a8,address(me.poses[(n&1)?7:6]));
        if(!n)check(!partCurrent(mine.owner,0,head),"stale pose accepted");
        g.now+=60;g.scan();
        check(view.finished==31 && !view.failed && g.calls.size()==2,"face pose rotation");
    }
    passed("HelmFace native alias, actual model, double buffering and exact restore");

    // A bad pair cannot unblock even one write. Restoring a complete pair
    // should unblock the latest requested appearance without another click.
    auto invalid=[&](const char* why){
        g.cfg.self=bath;g.stable();g.run(2400);
        check(view.finished==0 && (view.failed&1) && g.calls.size()==2,why);
    };
    g.helm=false;invalid("empty helmet without HelmFace");g.helm=true;
    auto& slot=me.unit(7);
    auto& mdl=me.models[7];
    put(slot,0x998,address(g.players[4].actor));invalid("wrong face owner");
    put(slot,0x998,address(me.actor));
    put(slot,0,g.base+0x349fc20);invalid("armor as facial unit");
    put(slot,0,g.base+0x34a7868);
    put(mdl.table,0xb0,143u);invalid("incomplete rig");
    put(mdl.table,0xb0,144u);
    put(mdl.table,0xd0,0u);invalid("no mesh rows");put(mdl.table,0xd0,1u);
    put(me.ctrl,0x3f0,P{});invalid("missing face");put(me.ctrl,0x3f0,address(slot));
    mdl.path("pl\\f_face\\face000\\mod\\f_face000");invalid("original face as helmet");
    mdl.path(armorPath("pl105_0000",0,'f'));invalid("stale helmet path");
    mdl.path(armorPath("pl128_0000",0,'f'));
    me.models[0].path("pl\\HelmFace\\empty_helm2");invalid("prefix match");
    me.models[0].path("PL/HelmFace/empty_helm.mod3");
    g.run(920);
    check(view.finished==31 && me.getIds()==bath && g.calls.size()==7,"valid mount resumes");
    passed("HelmFace invalid pairing refused, delayed face accepted, latest goal resumed");

    g.reset(wolf);g.helm=true;g.onFace=mountHelm;g.stable();
    auto& peer=g.join(8,bath,'m',false);
    g.stable();g.request(astra);g.run(700);
    auto& remote=g.scheduler.capture[8];
    check(g.view.rows[8].finished==31 && remote.parts[0].unit==address(peer.unit(7)) &&
          !std::strcmp(remote.parts[0].path,armorPath("pl128_0000",0,'m').c_str()),"male peer");
    auto previous=remote.parts[0];
    put(peer.ctrl,0x70,address(peer.unit(3)));
    check(!partCurrent(remote.owner,0,previous),"lost placeholder");
    put(peer.ctrl,0x70,address(peer.unit(0)));
    put(peer.unit(0),0x2a0,address(peer.models[5].table));
    peer.models[5].path("pl\\HelmFace\\empty_helm");
    check(!partCurrent(remote.owner,0,previous),"replaced placeholder resource");
    g.stable();g.run(450);
    check(g.view.rows[8].finished==31 && !previous.sameResource(remote.parts[0]),"pair identity");
    g.request(follow);g.run(880);
    check(peer.getIds()==bath && me.getIds()==wolf && g.clean(),"independent remote restore");
    passed("HelmFace peer male model, placeholder replacement and undo without metadata");

    g.reset(astra);g.helm=true;g.onFace=mountHelm;mountHelm(me);
    g.cfg.self=astra;g.stable();g.run(300);
    nativeRoot=settingsDir/L"face-reload"/L"nativePC";
    auto& cycle=hot::cycle();
    cycle.mark(hot::scope(L"f_equip\\pl128_0000\\helm\\mod\\f_helm128_0000.mod3"),g.now);
    g.run(610);hot::requested=true;rescanHunters=true;g.run(1900);
    check(g.calls.size()==2 && !g.calls[0].part && g.calls[0].id!=504 &&
          !g.calls[1].part && g.calls[1].id==504 && !cycle.start &&
          view.finished==31 && g.clean() && me.getIds()==astra,"face-mounted helmet reload");
    cycle={};hot::versions.store({});nativeRoot.clear();
    passed("HelmFace hot reload detours only the helmet and restores the requested five");
}
