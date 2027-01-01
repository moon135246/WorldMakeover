// Steam 421810 save selection. Row zero owns a complete, rigged avatar
// even when the cursor is on an empty save or the player returns to title.
void savePreview(Game& g){
    int prior=g.me;
    g.me=0;g.reset(wolf);
    auto& p=g.players[0];
    p.equipment(follow);p.layered(follow);
    g.join(9,bath);
    g.helm=true;g.onFace=mountHelm;g.slow=true;
    g.cfg.self=all(504);g.cfg.peers=wolf;
    Bytes gui(0x290),table(8*256),window(48),second(48);
    put(g.globals,0x51c4640,address(gui));
    put(gui,0x278,address(table));put(gui,0x268,44u);put(gui,0x26c,256u);
    put(table,21*8,address(window));put(table,43*8,address(second));
    for(auto* u:{&window,&second})put(*u,0,g.base+0x3487740);
    put(window,0x14,0x13u);put(second,0x14,0x10u);
    put(g.manager,0x50,P{});put(p.actor,0x14,0x13u);
    g.stable();g.run(1300);
    auto& v=g.view.rows[0];
    std::cout<<"save selection self="<<g.view.self<<" calls="<<g.calls.size()<<" ready="
             <<std::popcount(v.finished)<<" ids=";
    for(auto id:p.getIds())std::cout<<id<<' ';
    std::cout<<'\n';
    check(g.view.self==0 && v.local && v.finished==31 && !v.failed &&
          p.getIds()==all(504) && g.calls.size()==5 && g.extra==2,"visible save avatar not dressed");
    check(!g.view.rows[9].generation && g.players[9].getIds()==bath,"preview leaked peer rules");
    check(!changePersonal(0,v.generation,bath),"preview accepted peer override");
    check(g.cfg.self==all(504) && g.cfg.peers==wolf,"preview altered user choices");
    passed("preview 300->504, HelmFace and no peer dispatch");

    check(g.view.scene==SceneKind::Preview && v.original==wolf,"preview baseline");
    Scene donor{};
    check(readScene(g.base,&donor)!=Presence::Present,"preview became a face donor");
    auto first=g.scheduler.capture[0].owner;
    check(ownerCurrent(first),"missing live preview");
    {
        // A retired GUI entry must not abort enumeration before a live row.
        void* dead=VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_NOACCESS);
        check(dead!=nullptr,"unreadable window allocation");
        put(table,8,reinterpret_cast<P>(dead));
        Scene found{};
        bool valid=readScene(g.base,&found,true)==Presence::Present && found==first.scene;
        put(table,8,P{});VirtualFree(dead,0,MEM_RELEASE);
        check(valid,"stale UI entry suppressed a valid selector");
        passed("unreadable window before valid save selector");
    }
    {
        // A caught access violation would still trip the guard page. Assert
        // that stale scene validation never touches a former avatar at all.
        void* old=VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE|PAGE_GUARD);
        check(old!=nullptr,"guard allocation");
        Scene stale=first.scene;
        stale.local=reinterpret_cast<P>(old);
        bool previewGone=!sceneCurrent(stale);
        stale.selection={};
        bool playerGone=!sceneCurrent(stale);
        put(g.roster,0x58,stale.local);
        put(g.globals,0x51c4640,P{});
        Scene missing{};
        bool selectorGone=readScene(g.base,&missing,true)==Presence::Empty;
        put(g.globals,0x51c4640,address(gui));
        put(g.roster,0x58,first.scene.local);
        MEMORY_BASIC_INFORMATION info{};
        bool untouched=VirtualQuery(old,&info,sizeof(info)) && (info.Protect&PAGE_GUARD);
        VirtualFree(old,0,MEM_RELEASE);
        check(previewGone && playerGone && selectorGone && untouched,"read a retired hunter during scene transition");
        passed("retired preview, gameplay owner and hidden selector never read stale avatar");
    }
    auto generation=v.generation;
    put(p.actor,0x14,0x11u);
    check(!ownerCurrent(first),"hidden avatar still usable");
    g.cfg.self=follow;g.run(1650);
    check(g.view.self<0 && !v.generation && g.clean() && g.calls.size()==5,
          "hidden save dispatched or stayed managed");
    put(p.actor,0x14,0x13u);g.run(1200);
    check(v.generation!=generation && v.finished==31 && p.getIds()==wolf &&
          g.clean() && g.calls.size()==10,"cached preview could not restore true original");
    passed("empty row hidden, no calls, same cached avatar resumes exact undo");

    g.cfg.self=follow;g.cfg.self[3]=512;g.run(680);
    auto mixed=wolf;mixed[3]=512;
    check(p.getIds()==mixed && g.calls.size()==11 && v.finished==31,"single preview waist");
    g.cfg.self=all(504);g.cfg.self[3]=512;g.run(1100);
    auto wanted=all(504);wanted[3]=512;
    check(p.getIds()==wanted && g.calls.size()==15 && v.original==wolf,"mixed preview");
    put(p.actor,0x14,0x11u);g.run(580);
    put(g.roster,Game::row(0)+8,P{3003});
    put(p.actor,0x14,0x13u);g.cfg.self=follow;g.run(900);
    check(v.finished==31 && g.clean() && p.getIds()==wanted && g.calls.size()==15,
          "new record inherited preview undo");
    put(g.roster,Game::row(0)+8,P{99});
    g.cfg.self=wolf;g.run(900);check(p.getIds()==wolf,"second save not dressed");
    put(p.actor,0x14,0x11u);g.run(610);
    p.set(bath);put(p.actor,0x14,0x13u);g.cfg.self=follow;g.run(880);
    check(p.getIds()==bath && g.clean() && v.original==bath,"replacement model inherited old baseline");
    passed("mixed preview, new record and changed models do not inherit undo");

    auto rejected=[&](const char* label){
        auto count=g.calls.size();
        g.run(620);
        check(g.view.self<0 && g.calls.size()==count && g.clean(),label);
    };
    g.cfg.self=wolf;
    auto before=g.scheduler.capture[0].owner;
    put(window,0x14,3u);put(second,0x14,0u);
    check(!ownerCurrent(before),"previous title registration survived hide");
    rejected("title screen");
    put(window,0x14,0x13u);
    put(window,0,g.base+0x3487748);rejected("wrong window class");
    put(window,0,g.base+0x3487740);put(gui,0x26c,4097u);rejected("oversize GUI");
    put(gui,0x26c,32u);rejected("count > capacity");
    put(gui,0x26c,256u);put(gui,0x278,P{});rejected("missing GUI table");
    put(gui,0x278,address(table));put(table,21*8,P{});rejected("missing registration");
    put(table,31*8,address(window));
    put(p.actor,0x14,3u);rejected("actor not on the selection stage");
    put(p.actor,0x14,0x13u);put(p.ctrl,0x60,address(g.players[9].actor));
    rejected("controller belongs to another hunter");
    put(p.ctrl,0x60,address(p.actor));
    p.busy(true);auto n=g.calls.size();g.run(700);
    check(g.calls.size()==n && v.loading,"busy preview dispatch");
    p.busy(false);g.run(940);
    check(p.getIds()==wolf && v.finished==31 && g.calls.size()==n+5,"moved window not reacquired");
    passed("title, invalid GUI, changed registration, invalid controller, loading");
    // Both save and gameplay views may still point at the same actor.
    auto preview=g.scheduler.capture[0].owner;
    put(g.manager,0x50,address(p.actor));
    check(!ownerCurrent(preview),"preview retained priority over gameplay");
    g.cfg.self=follow;g.cfg.peers=follow;g.run(700);
    check(v.local && g.view.scene!=SceneKind::Preview && g.view.rows[9].generation &&
          g.clean() && p.getIds()==wolf && v.original==wolf,"preview state leaked into gameplay");
    g.request(wolf);g.run(620);
    check(g.players[9].getIds()==wolf && p.getIds()==wolf,"gameplay peer policy did not return");
    passed("real hunter takes priority, preview lease discarded, peer rules resume");
    // Hiding the avatar between two expensive native calls stops the
    // unfinished batch immediately, including accessory refreshes.
    g.reset(wolf);g.helm=true;g.slow=true;g.cfg.self=bath;
    put(g.manager,0x50,P{});put(p.actor,0x14,0x13u);
    g.onFace=[](Hunter& h){put(h.actor,0x14,0x11u);};
    g.stable();g.run(1320);
    check(g.view.self<0 && g.clean() && g.calls.size()==1 && g.extra==1,
          "stale call after save preview hid during equip");
    passed("preview hidden mid-batch prevents further accessory and armor dispatches");
    auto start=[&]{
        g.reset(wolf);p.equipment(follow);p.layered(follow);
        put(g.manager,0x50,P{});put(p.actor,0x14,0x13u);
        g.cfg.self=all(504);g.slow=true;
    };
    start();g.stable();g.run(1300);
    auto priorWindow=g.scheduler.capture[0].owner;
    put(table,31*8,P{});put(table,22*8,address(window));
    check(!ownerCurrent(priorWindow),"old GUI registration still usable");
    g.run(620);g.cfg.self=follow;g.run(1200);
    check(v.finished==31 && g.clean() && p.getIds()==wolf && g.calls.size()==10,
          "selector reindex lost preview undo");
    passed("moving selector keeps original outfit but invalidates stale owner");
    start();
    for(int i=0;i<80 && g.calls.size()<2;i++)g.step();
    check(g.calls.size()==2,"preview batch split");
    put(p.actor,0x14,0x11u);g.run(500);g.cfg.self=follow;g.run(400);
    check(g.view.self<0 && g.calls.size()==2,"hidden batch continued");
    put(p.actor,0x14,0x13u);g.run(1250);
    check(g.clean() && v.finished==31 && p.getIds()==wolf && g.calls.size()==4,
          "hidden partial preview lost undo");
    passed("restore confirmed and just mounted pieces after partial preview hides");
    start();g.cfg.self={226,226,226,228,226};g.run(1400);
    auto face=[&]{return currentHead(g.scheduler.capture[0].owner);};
    check(face()==FacePair{3,401} && v.finished==31,"dedicated preview portrait");
    put(window,0x14,3u);put(second,0x14,0x13u);
    g.run(600);g.cfg.self[0]=-1;g.run(800);
    check(face()==FacePair{7,55} && p.getIds()==Slots{300,226,226,228,226} &&
          v.original==wolf,"head undo lost native face or hair after GUI change");
    g.cfg.self=follow;g.run(1100);
    check(g.clean() && p.getIds()==wolf,"remaining dedicated pieces not restored");
    passed("selector handoff, single head undo with face and hair, then remaining pieces");
    start();g.run(1300);
    put(g.roster,Game::row(0)+8,P{1001});
    put(second,0x14,3u);put(window,0x14,0x13u);
    g.cfg.self=follow;g.run(800);
    check(v.original==all(504) && p.getIds()==all(504) && g.calls.size()==5 && g.clean(),
          "selector replacement carried undo across records");
    passed("different record with identical equipment never inherits undo on GUI change");
    start();g.run(1300);
    put(p.actor,0x14,0x11u);g.run(460);
    p.busy(true);put(p.actor,0x14,0x13u);g.run(460);
    put(p.actor,0x14,0x11u);g.run(460);
    check(g.calls.size()==5 && g.view.self<0,"dispatched while hidden or busy");
    g.cfg.self=follow;p.busy(false);put(p.actor,0x14,0x13u);g.run(1300);
    check(g.clean() && p.getIds()==wolf && v.finished==31 && g.calls.size()==10,
          "busy preview blink discarded unconsumed undo");
    passed("repeated empty row and busy preview keep a verified undo until readable");
    // On title -> save selection the second window can become visible one
    // poll before the first. The dressed hunter survives both transitions.
    start();g.helm=true;g.onFace=mountHelm;g.run(1300);
    put(window,0x14,3u);put(p.actor,0x14,0x11u);g.run(650);
    put(second,0x14,0x10u);put(p.actor,0x14,0x13u);g.scan();
    check(g.scheduler.scene.selection.window==address(second) && !v.ready,
          "did not observe transitional selector");
    put(window,0x14,0x13u);g.now+=47;g.scan();
    check(g.scheduler.scene.selection.window==address(window) && g.calls.size()==5,
          "did not return to main selector");
    g.run(580);g.cfg.self=follow;g.run(1220);
    check(g.clean() && p.getIds()==wolf && v.finished==31 && g.calls.size()==10,
          "two-stage title return lost original IDs");
    passed("HelmFace preview across title and two selector registrations");
    put(g.globals,0x51c4640,P{});g.me=prior;g.reset();
}
