void costumeAssembly(Game& g){
    constexpr Slots ryu{226,226,226,228,226};
    constexpr Slots sakura{228,228,228,230,228};
    check(costume(3,228)==costume(0,226) && costume(0,228)!=costume(3,228) &&
          costume(1,291)==costume(0,226) && !costume(0,230),"slot alias or Dante");
    auto pair=[&](int seat){
        auto& h=g.players[seat];
        return FacePair{hunter::get<int>(address(h.ctrl),0x408),hunter::get<int>(address(h.ctrl),0x388)};
    };
    auto expect=[&](int seat,Slots ids,FacePair face,char sex){
        auto& h=g.players[seat];
        check(h.getIds()==ids && pair(seat)==face,"outfit or portrait mismatch");
        check(hunter::get<unsigned char>(address(h.actor),0x7624)==(h.sex=='f'),"model selector leaked");
        for(int i=0;i<5;i++){
            auto p=reinterpret_cast<char*>(h.models[i].table.data()+12);
            check(armorPath(armorId(i,ids[i])->model,i,sex)==p,"wrong model path");
        }
        check(g.view.rows[seat].finished==31,"outfit not stable");
    };
    g.reset(wolf);g.slow=true;
    auto& peer=g.join(6,bath,'m');
    put(peer.ctrl,0x388,88);put(peer.ctrl,0x408,0);
    g.stable();
    for(const auto& row:costumes){
        auto set=modelSuit(row.family);
        check(set!=nullptr,"missing stock suit");
        g.cfg.self=set->ids;g.request(all(copyLocal));g.run(1400);
        for(int k:{g.me,6})expect(k,set->ids,{row.face,row.hair},row.sex);
    }
    g.cfg.self=follow;g.request(follow);g.run(1000);
    expect(g.me,wolf,{7,55},'f');expect(6,bath,{0,88},'m');
    check(g.clean(),"costume lease remained");
    passed("eight dedicated appearances, split loads, opposite-sex follow, independent face and hair undo");
    g.reset(wolf);g.join(2,bath);g.stable();
    g.request(ryu);g.run(400);expect(2,ryu,{3,401},'m');
    g.leave(2);g.run(500);
    auto& replacement=g.join(2,wolf,'m',true,101);
    put(replacement.ctrl,0x388,99);put(replacement.ctrl,0x408,0);
    g.request(sakura);g.run(500);expect(2,sakura,{2,402},'f');
    g.request(follow);g.run(500);expect(2,wolf,{0,99},'m');
    passed("same-seat replacement never receives the departed costume's portrait");
    g.reset(wolf);g.stable();
    g.deny="body069";g.cfg.self=ryu;g.run(500);
    check(g.players[g.me].getIds()[1]==300 &&
          std::none_of(g.calls.begin(),g.calls.end(),[](auto c){return c.part==1;}),"missing body dispatched");
    g.deny="";g.run(2300);expect(g.me,ryu,{3,401},'m');
    g.deny="hair402";g.cfg.self=sakura;g.run(600);
    check(g.players[g.me].getIds()[0]==226 && pair(g.me)==FacePair{3,401},"missing hair replaced the head");
    g.deny="";g.run(2300);expect(g.me,sakura,{2,402},'f');
    g.cfg.self=follow;g.run(500);expect(g.me,wolf,{7,55},'f');
    passed("missing body and hair refused before native calls, later available resources recover");
    g.cfg.self[1]=226;g.run(500);
    check(g.players[g.me].getIds()==Slots{300,226,300,300,300} && pair(g.me)==FacePair{7,55}
          && g.view.rows[g.me].finished==31,"body-only mixed outfit");
    g.cfg.self=follow;g.run(500);expect(g.me,wolf,{7,55},'f');
    passed("ordinary face preserved on a dedicated body-only change");
}
