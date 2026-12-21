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
void costumeAliases(Game& g){
    unsigned total=0,aliases=0,missing=0;
    for(const auto& id:armorIds){
        if(id.part)continue;
        auto row=costume(0,id.id);
        if(!row)continue;
        auto canonical=modelSuit(row->family)->ids;
        auto native=canonical;native[0]=id.id;
        g.reset(wolf);
        auto& peer=g.join(4,native,row->sex,true,404);
        auto& other=g.join(5,native,row->sex,true,405);
        for(auto h:{&peer,&other}){
            auto& f=h->unit(7);f.resize(0x1100);
            put(h->ctrl,0x3f0,address(f));put(h->ctrl,0x408,row->face);
            put(f,0,g.base+0x3451520);put(f,0x998,address(h->actor));
            auto& m=peer.models[7]; // Two distinct units sharing one portrait resource.
            put(m.table,0xa8,address(m.rows));put(m.table,0xb0,162u);
            m.path(facePath(row->sex,row->face));put(f,0x2a0,address(m.table));
        }
        g.stable();g.edit(4,canonical);g.run(500);
        auto find=[&](const char* path){
            VariantPiece p;
            if(path==armorPath(row->family,0,row->sex))p.head={true,true,true};
            if(path==armorPath(row->family,2,row->sex)){
                p.looseModel=p.look.face=true;p.faceMesh={1,0,150,50,0,0,0};
            }
            return p;
        };
        auto pick=[&](int k){return costumeCover(g.scheduler.capture[k],g.view.rows[k],find);};
        check(g.view.rows[4].finished==31 && peer.getIds()==native && g.calls.empty(),
              "native special ID retained when the requested model is already equipped");
        ++total;aliases+=canonical[0]!=id.id;
        auto c=pick(4);
        if(!c){++missing;std::cout<<"MISS requested="<<canonical[0]<<" actual="<<id.id<<'\n';continue;}
        check(c->matches(address(peer.unit(7))) && !c->matches(address(other.unit(7))) && !pick(5),
              "shared face resource is not a shared hide decision");
        auto bad=g.view.rows[4];bad.target[0]=canonical[0]==535?226:535;
        check(!costumeCover(g.scheduler.capture[4],bad,find),"different costume family rejected");
        g.edit(4,follow);g.run(400);
        check(!pick(4) && peer.getIds()==native && g.calls.empty(),"undo retains the exact native alias");
    }
    std::cout<<"Costume heads="<<total<<" aliases="<<aliases<<" missing="<<missing<<'\n';
    check(total>=15 && aliases>=7 && !missing,"missing portrait suppression on equivalent costume IDs");
}
void costumeFollow(Game& g){
    g.reset(wolf);auto& peer=g.join(5,bath,'m');
    g.stable();g.cfg.self=all(535);g.request(all(copyLocal));g.run(900);
    auto& f=peer.unit(7);f.resize(0x1100);put(peer.ctrl,0x3f0,address(f));
    put(f,0,g.base+0x3451520);put(f,0x998,address(peer.actor));
    auto& m=peer.models[7];
    put(m.table,0xa8,address(m.rows));put(m.table,0xb0,162u);
    bool visible=true;
    auto find=[&](const char* path){
        VariantPiece p;
        if(path==armorPath("pl131_0000",0,'f'))p.head={true,true,true};
        if(path==armorPath("pl131_0000",2,'f')){
            p.looseModel=true;p.look.face=visible;p.faceMesh={1,0,150,50,0,0,0};
        }
        return p;
    };
    auto& o=g.scheduler.capture[5];auto& v=g.view.rows[5];
    auto before=costumeCover(o,v,find,g.now);
    check(before.has_value(),"following Claire before an unrelated edit");
    g.cfg.self[3]=512;g.request(all(copyLocal));
    g.now+=30;g.scan();
    check((v.waiting&1) && before->matches(address(f)),"following waits for local waist only");
    CostumeCovers prior{{*before}};
    auto held=prior.retain(o,v,find,g.now);
    check(held && held->matches(address(f)),"same peer portrait still covered while waiting for local waist");
    CostumeCovers heldTable{{*held}};
    auto end=before->confirmed+500;
    check(heldTable.hides(address(f),end-1) && !heldTable.hides(address(f),end) &&
          !heldTable.retain(o,v,find,end),"continued waits never extend the cover");
    visible=false;check(!prior.retain(o,v,find,g.now),"replacement face hidden by preset");
    visible=true;
    auto changed=v;changed.policy[0]=-1;
    check(!prior.retain(o,changed,find,g.now),"undo cancels hold");
    changed=v;++changed.generation;
    check(!prior.retain(o,changed,find,g.now),"new encounter cancels hold");
    changed=v;changed.pending|=4;
    check(!prior.retain(o,changed,find,g.now),"pending carrier cancels hold");
    changed=v;changed.target[0]=534;
    check(!prior.retain(o,changed,find,g.now),"new head cancels hold");
    peer.busy(true);check(!prior.retain(o,v,find,g.now),"native load cancels hold");peer.busy(false);
    g.run(700);
    check(peer.getIds()[3]==512 && bool(costumeCover(o,v,find)),"following after local waist edit");
    auto stable=costumeCover(o,v,find,g.now);
    auto personal=inheritAll;personal[3]=300;
    g.edit(5,personal);g.now+=30;g.scan();
    CostumeCovers previous{{*stable}};
    check(!v.ready && peer.getIds()[3]==300 && previous.retain(o,v,find,g.now),
          "peer's own waist edit leaves the confirmed helmet and carrier intact");
    auto swapped=o;
    swapped.parts[2].resource=address(g.players[g.me].models[2].table);
    check(!previous.retain(swapped,v,find,g.now),"new carrier resource invalidates continuity");
    put(g.roster,Game::row(5)+8,P(305));
    check(!previous.retain(o,v,find,g.now) && !previous.hides(address(f),g.now),
          "replacement peer cannot inherit a previous cover at the same addresses");
    passed("copy-local waist edit, bounded continuity and immediate invalidation");
}
void costumeCoverage(Game& g){
    costumeAliases(g);
    costumeFollow(g);
    for(auto& row:costumes){
        g.reset(wolf);g.join(5,bath,'m');g.stable();
        g.cfg.self=modelSuit(row.family)->ids;g.request(all(copyLocal));g.run(900);
        for(int seat:{g.me,5}){
            auto& h=g.players[seat];
            auto& face=h.unit(7);auto& model=h.models[7];
            face.resize(0x1100);put(h.ctrl,0x3f0,address(face));
            put(face,0,g.base+0x3451520);put(face,0x998,address(h.actor));
            put(model.table,0xa8,address(model.rows));put(model.table,0xb0,162u);
            auto real=facePath(row.sex,row.face);model.path(real);
            auto o=g.scheduler.capture[seat];auto v=g.view.rows[seat];
            VariantPiece head,arm;
            head.head={true,true,true};
            arm.looseModel=arm.look.face=true;
            arm.faceMesh={1,0,150,50,0,0,0};
            auto find=[&](const char* path){
                if(!std::strcmp(path,o.parts[0].path))return head;
                if(!std::strcmp(path,o.parts[2].path))return arm;
                return VariantPiece{};
            };
            auto pick=[&]{return costumeCover(o,v,find);};
            auto c=pick();
            check(c && c->carrier==2 && c->matches(address(face)),"cover attached costume portrait");
            CostumeCovers table{{*c}};
            check(table.hides(address(face),1499) && !table.hides(address(face),1500) &&
                  !table.hides(address(h.unit(2)),999),"exact owner and unit during the lease");
            head.head.hideFace=false;check(!pick(),"hair-only EVHL keeps original face");
            head.head.hideFace=true;head.customPortrait=true;check(!pick(),"keyed independent face has priority");
            head.customPortrait=false;arm.look.face=false;check(!pick(),"hidden equipment face keeps native");
            arm.look.face=true;arm.looseModel=false;check(!pick(),"no replacement model");
            arm.looseModel=true;arm.state=VariantState::Loading;check(!pick(),"pending replacement");
            arm.state=VariantState::Original;o.parts[0].helm.stub=1;check(!pick(),"HelmFace owns its slot");
            o.parts[0].helm.stub=0;v.policy[0]=-1;check(!pick(),"untouched head");
            v=g.view.rows[seat];check(bool(pick()),"restored binding");
            put(h.models[2].rows,32,153u);check(!pick() && !c->matches(address(face)),"changed live row");
            put(h.models[2].rows,32,150u);model.path(facePath(row.sex,0));
            check(!pick() && !c->matches(address(face)),"same address changed to ordinary face");
            model.path(real);h.busy(true);check(!c->matches(address(face)),"native transition");
            h.busy(false);put(face,0x998,P{});check(!c->matches(address(face)),"detached portrait");
            put(face,0x998,address(h.actor));check(c->matches(address(face)),"attachment restored");
            if(seat==5){g.leave(seat);check(!c->matches(address(face)),"departed peer");}
        }
    }
    passed("eight costume faces x local and remote, EVHL + live replacement row, ownership and expiry");
}
