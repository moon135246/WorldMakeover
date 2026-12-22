// Synthetic controller and roster only. No game files or recorded player data.
#include "HunterFixture.h"
#include "../src/TextureStage.h"
#include "../src/FacePeers.h"
#include "../src/CostumeCover.h"
#include "MixedRoster.h"
#include <cmath>
using namespace fixture;
namespace {
#include "test_texture_stage.inl"
#include "test_hot_reload.inl"
#include "test_face_helm.inl"
#include "test_save_preview.inl"
#include "test_costume.inl"
void faceSettings(Game& g){
    g.reset();g.join(2,wolf);g.join(4,wolf);g.stable();
    g.request(bath);g.run(550);
    auto old=g.view.rows[2].generation;
    auto enabled=[&](int i){
        const auto& v=g.scheduler.entries[i].view;
        return hunter::followsFace(v,true,personalFace(i,v.generation));
    };
    check(enabled(2) && enabled(4) && !enabled(g.me),"face policy on dressed peer");
    check(changePersonalFace(2,old,0) && !enabled(2) && enabled(4),"independent opt out");
    g.edit(2,bath);g.run(200);check(!enabled(2),"outfit edit lost face preference");
    g.leave(2);g.run(700);
    g.join(2,wolf);g.run(800);
    check(g.view.rows[2].generation!=old && !changePersonalFace(2,old,0) && enabled(2),"old face setting reached new arrival");
    g.request(follow);g.run(650);
    check(!enabled(2) && !enabled(4),"undo keeps face");
    passed("personal face preference, shared rule, expiry and undo");
}
void meshRecovery(Game& g){
    auto begin=[&](int k,unsigned slot){
        auto& o=g.scheduler.capture[k];
        auto& p=o.parts[slot];auto& a=g.scheduler.entries[k];
        mesh::Holder h{k==g.me?mesh::Kind::Self:mesh::Kind::Peer,slot,a.generation,o.owner.actor,
            p.unit,p.pose,p.chain,o.owner,p.id,p.equip,p.layer,a.view.policy[slot]};
        mesh::recovery()={{p.path,p.resource,{h}},2,g.now,g.now};
        rescanHunters=true;
    };
    for(unsigned i=0;i<5;++i)for(int k:{g.me,15}){
        g.reset();g.join(15,wolf);g.stable();
        auto before=g.players[k].getIds();
        begin(k,i);g.run(260);
        auto expected=before;expected[i]=2;
        check(g.players[k].getIds()==expected,"mesh detour only one part");
        g.run(1300);
        check(g.players[k].getIds()==before&&g.clean()&&g.calls.size()==2,"mesh exact native restore");
        mesh::recovery()={};
    }
    passed("mesh recovery local and peer native 5/5");
    g.reset();auto& p=g.join(15,wolf,'f',false);g.stable();g.request(bath);g.run(500);
    begin(15,3);g.run(180);check(p.getIds()[3]==2,"mesh held lease temporary piece");
    g.run(1200);check(p.getIds()==bath,"mesh existing peer override restored");
    g.request(follow);g.run(1200);check(p.getIds()==wolf&&g.clean(),"mesh did not replace original by temporary id");
    g.reset();g.join(15,wolf);g.stable();begin(15,2);g.run(170);g.leave(15);g.run(120);
    g.join(15,all(508),'f',true,123);g.run(1500);
    check(p.getIds()==all(508)&&g.clean(),"mesh reused seat never receives old recovery");
    g.reset();g.join(15,wolf);g.stable();begin(15,1);g.run(140);g.edit(15,bath);g.run(1500);
    check(p.getIds()==bath,"a new rule wins during mesh recovery");
    g.edit(15,inheritAll);g.run(1100);check(p.getIds()==wolf&&g.clean(),"native retained under new rule");
    g.reset();g.join(15,wolf);g.stable();begin(15,4);g.run(165);p.set(4,508);p.layered({-1,-1,-1,-1,508});g.run(1400);
    check(p.getIds()[4]==508&&g.clean(),"native equip wins during recovery");
    g.reset();g.join(15,wolf);g.stable();g.request(all(copyLocal));g.run(520);
    begin(g.me,1);g.run(1150);
    check(p.getIds()==bath && g.players[g.me].getIds()==bath,"copy-local recovery");
    for(auto& c:g.calls)check(c.seat!=15||c.id!=2,"temporary piece not copied");
    passed("mesh existing lease, missing fields, departure, override, native change, local following");
    g.reset();
    for(int k=0;k<16;++k)if(k!=g.me)g.join(k,bath);
    g.stable();
    for(unsigned slot=0;slot<5;++slot) {
        // Models in this synthetic roster have distinct addresses by default.
        // Share one actual model pointer for the confirmed repair group.
        Model sharedModel;
        sharedModel.path(armorPath(armorId(int(slot),512)->model,int(slot),'f'));
        auto key=address(sharedModel.table);
        for(int k=0;k<16;++k)put(g.players[k].unit(slot),0x2a0,key);
        g.stable();g.run(400);
        mesh::Group shared;
        for(int k=0;k<16;++k){
            begin(k,slot);
            auto& m=mesh::recovery().group;
            shared.model=key;shared.path=m.path;shared.holders.push_back(m.holders.front());
        }
        auto start=g.calls.size();mesh::recovery().group=shared;
        g.run(260);
        for(int k=0;k<16;++k)check(g.players[k].getIds()[slot]==2,"full roster releases shared piece slot="+std::to_string(slot)+" k="+std::to_string(k)+" calls="+std::to_string(g.calls.size()-start));
        g.run(1400);
        for(int k=0;k<16;++k)check(g.players[k].getIds()==bath,"full roster restores exact ids");
        check(g.calls.size()==start+32 && g.clean() && g.peak<=maxBatch,"one detour and return each; batch budget");
    }
    mesh::recovery()={};
    passed("shared recovery sixteen hunters, all five slots, native budget and ownership");
}
void recovery(Game& g) {
    g.reset();auto& p=g.join(15,all(508),'f',false);g.stable();
    g.request(bath);g.run(100);
    put(p.work,0xe4+2*4,665);put(p.work,0xcc+3*4,705);
    g.request(follow);g.run(1200);
    check(p.getIds()==Slots{508,508,665,705,508} && g.clean(),"newer partial metadata lost");
    g.reset();g.join(15,all(508),'f',false);g.stable();g.request(bath);g.run(150);
    p.set(3,665);g.stable();g.run(150);
    check(p.getIds()==bath,"new native waist not covered");
    g.request(follow);g.run(180);
    check(p.getIds()==Slots{508,508,508,665,508} && g.clean(),"native waist not restored");
    passed("partial fields, native waist during override, undo actual new native model");
    g.reset();g.join(15,all(508),'f',false,0);g.stable();g.request(bath);g.run(400);
    check(g.calls.empty() && g.view.rows[15].waiting==31,"blind undo with no token or fields");
    p.equipment(all(508));g.run(340);
    check(p.getIds()==bath,"valid fields should recover zero token");
    p.equipment(follow);g.request(follow);g.run(180);
    check(!g.clean() && p.getIds()==bath && g.view.rows[15].restoring==31,"unsafe zero token fallback");
    p.equipment(all(508));g.run(400);
    check(p.getIds()==all(508) && g.clean(),"tokenless current metadata");
    passed("zero token never uses a blind snapshot; current metadata can safely restore");
    g.reset();g.join(15,all(508),'f',false);g.stable();
    for(int i=0;i<72;i++)g.request(i%3==0?bath:i%3==1?wolf:follow);
    g.run(1100);
    check(g.clean() && p.getIds()==all(508) && g.calls.size()<210,"coalescing rapid requests");
    std::cout<<"PASS rapid 72 edits / 16ms, "<<g.calls.size()<<" writes, exact end state\n";
    g.reset();g.join(15);g.stable();p.defer=31;
    g.request(wolf);g.request(follow);g.run(180);
    check(!g.clean() && g.calls.size()==5,"abandoned delayed request");
    p.finish();g.run(330);
    check(g.clean() && p.getIds()==all(508) && g.calls.size()==10,"async cancellation race");
    g.reset();g.join(15);g.stable();p.echo=31;g.request(bath);g.run(150);
    check(g.view.rows[15].finished==0 && g.view.rows[15].ready==0,"numeric echo counted as applied");
    g.request(follow);p.finish();g.run(280);check(g.clean() && p.getIds()==all(508),"echo restore");
    passed("cancel before setter completion, numeric echo with stale asset, verify real model");
    g.reset();g.join(15);g.stable();p.fail=8;g.request(wolf);g.run(1850);
    check(g.view.rows[15].failed==8 && g.calls.size()==7,"bounded failing waist retry");
    p.fail=0;g.run(1850);
    check(g.view.rows[15].finished==31 && g.calls.size()==8 && p.getIds()==wolf,"retry stuck");
    g.request(follow);g.run(240);check(g.clean(),"failed lease retained");
    passed("bounded retries affect only failing waist, recovery and release");
    g.reset();g.join(15);g.stable();g.request(bath);g.run(160);
    p.layered(bath);g.run(380);g.request(follow);g.run(260);
    check(g.clean() && p.getIds()==bath && g.calls.size()==5,"native matched outgoing override");
    g.reset();g.join(15);g.stable();p.echo=8;g.request(bath);g.run(1300);
    check(!(g.view.rows[15].finished&8) && g.calls.size()==5,"transitional echo retry too early");
    p.echo=0;g.run(1580);
    check(g.view.rows[15].finished==31 && g.calls.size()==6,"persistent old resource never recovered");
    g.request(follow);g.run(290);check(g.clean() && p.getIds()==all(508),"echo recovery undo");
    passed("metadata converges to own target; stale resource echo retries after 2.2 seconds");
}
void delayed(Game& g){
    // A setter may signal neither loading nor an ID change, then commit long
    // after the user has cancelled. This must not poison the fallback.
    auto waist=follow;waist[3]=512;auto next=follow;next[3]=300;
    g.reset();auto& p=g.join(15,all(508),'f',false);g.stable();
    p.defer=8;g.request(waist);g.request(follow);g.run(980);
    check(g.calls.size()==1 && p.getIds()==all(508),"late cancellation wrote while no live change");
    p.finish();g.run(540);
    check(g.clean() && p.getIds()==all(508) && g.calls.size()==2,"late cancellation escaped");
    g.reset();g.join(15,all(508),'f',false);g.stable();p.defer=8;
    g.request(waist);g.request(next);g.run(540);
    check(p.pending[3]==300 && g.calls.size()==2,"superseded edit never scheduled");
    p.set(3,512);g.run(175);p.finish();g.run(270);
    check(g.view.rows[15].original[3]==508 && p.getIds()[3]==300,"late first edit became original");
    g.request(follow);g.run(340);
    check(g.clean() && p.getIds()==all(508),"late first edit restored instead of native");
    g.reset();g.join(15,all(508),'f',false);g.stable();p.defer=8;
    g.request(waist);g.request(follow);g.run(730);
    p.set(3,665);g.run(470);p.finish();g.run(470);
    check(p.getIds()[3]==665 && g.clean(),"late edit overwrote newer native waist");
    g.reset();g.join(15,all(508),'f',false);g.stable();p.fail=8;
    g.request(waist);g.run(4150);
    check(g.view.rows[15].failed==8,"missing failure");
    p.fail=0;g.request(next);g.run(185);
    check(p.getIds()[3]==300 && g.view.rows[15].finished==31,"fresh edit inherited failed setter cooldown");
    g.request(follow);g.run(240);check(g.clean() && p.getIds()==all(508),"failed setter cancel");
    g.reset();g.join(15,all(508),'f',false);g.stable();p.defer=8;
    g.request(waist);g.request(follow);g.run(680);g.leave(15);g.run(370);
    g.join(15,bath,'f',false);g.run(350);
    check(p.getIds()==bath && g.calls.size()==1 && g.clean(),"retired write reached new appearance");
    passed("late cancellation, out-of-order commitments, newer native model, failure backoff reset, safe reuse");
}
void splitSex(Game& g){
    g.reset();auto& f=g.join(0,all(508),'f');auto& m=g.join(1,all(508),'m');g.stable();
    auto head=follow;head[0]=20;g.request(head);g.run(220);
    check(f.getIds()[0]==169 && m.getIds()[0]==20,"legacy single-sex alias");
    head[0]=214;g.request(head);g.run(230);
    check(f.getIds()[0]==508 && m.getIds()[0]==214 && (g.view.rows[0].unsupported&1) &&
          !(g.view.rows[0].finished&1),"unavailable model retained prior unrelated override");
    g.request(follow);g.run(240);
    check(g.clean() && f.getIds()==all(508) && m.getIds()==all(508),"gender restore");
    passed("separate model IDs by target sex and missing counterpart returns only unsupported piece to native");
}
void loading(Game& g){
    g.reset();auto& p=g.join(2);g.stable();
    put(p.ctrl,0x70+3*0x80,P{});
    g.request(bath);g.run(3000);
    check(g.calls.empty() && g.view.rows[2].loading && g.view.rows[2].failed==8 &&
          g.scheduler.next-g.lastScan==225,"missing native piece reported or polled incorrectly");
    p.set(3,508);g.run(720);
    check(g.view.rows[2].finished==31 && g.calls.size()==5 && p.getIds()==bath,"missing piece never resumed");
    p.busy(true);g.request(follow);g.run(2600);
    check(g.calls.size()==5 && p.getIds()==bath && g.view.rows[2].restoring==31,"wrote into native load");
    p.busy(false);g.run(790);
    check(p.getIds()==all(508) && g.clean(),"did not restore after native load");
    g.reset();g.join(2);g.stable();
    put(p.work,0xe4+3*4,32767);g.request(bath);g.run(2700);
    check(g.calls.empty() && (g.view.rows[2].waiting&8) && g.scheduler.next-g.lastScan==225,"permanent sentinel");
    put(p.work,0xe4+3*4,-1);g.run(720);
    check(g.view.rows[2].finished==31 && p.getIds()==bath,"metadata repair failed");
    g.reset();g.join(2);g.stable();put(p.unit(2),0x4a8,P{});
    g.request(bath);g.run(480);check(g.calls.empty(),"missing pose overwritten");
    put(p.unit(2),0x4a8,address(p.poses[2]));g.run(370);
    check(p.getIds()==bath,"pose repair did not resume");
    g.request(follow);g.run(320);check(g.clean(),"pose repair undo");
    passed("prolonged empty waist, missing pose, native busy during cancel and 32767: safe slow polling, retry and cleanup");
}
void lifecycle(Game& g){
    for(int pass=0;pass<9;pass++){
        g.reset();auto& p=g.join(2);g.stable();g.edit(2,wolf);g.run(175);
        const auto gen=g.view.rows[2].generation;
        check(!g.clean() && p.getIds()==wolf,"individual edit");
        const auto writes=g.calls.size();
        Bytes other;
        switch(pass){
        case 0:g.leave(2);g.run(300);g.join(2);break;
        case 1:put(g.roster,Game::row(2)+8,P(122));break;
        case 2:other=p.work;put(p.actor,0x12610,address(other));break;
        case 3:other=p.ctrl;put(p.actor,0x126c8,address(other));break;
        case 4:other=p.gear;put(p.actor,0xc928,address(other));break;
        case 5:other=g.roster;put(g.globals,0x500eca0,address(other));break;
        case 6:put(g.manager,0x50,P{});g.run(310);put(g.manager,0x50,address(g.players[g.me].actor));break;
        case 7:put(p.work,8,P{});g.run(1300);put(p.work,8,address(p.actor));break;
        case 8:put(g.roster,Game::row(2),P(123));g.run(1400);put(g.roster,Game::row(2),g.base+0x33fe588);break;
        }
        g.stable();g.run(320);
        check(g.view.rows[2].generation!=gen && g.view.rows[2].personal==inheritAll,"identity leaked "+std::to_string(pass));
        check(g.clean() && g.calls.size()==writes && !changePersonal(2,gen,bath),"stale rule or undo on new generation");
    }
    passed("confirmed gap, token, work, controller, armor, roster, disconnect, invalid work and unreadable slot");
    g.reset();auto& peer=g.join(2);g.stable();g.edit(2,bath);g.run(180);
    auto gen=g.view.rows[2].generation;
    put(peer.work,8,P(1));g.run(290);
    check(g.view.rows[2].unreadable && !changePersonal(2,gen,wolf),"unreadable snapshot editable");
    put(peer.work,8,address(peer.actor));g.stable();check(g.view.rows[2].generation==gen,"short gap discarded");
    g.edit(2,inheritAll);g.run(200);check(g.clean() && peer.getIds()==all(508),"transient read loss");
    g.reset();g.join(2);g.stable();g.leave(g.me);g.request(bath);g.run(600);
    check(g.calls.empty(),"missing local changed remote");
    g.join(g.me,bath);put(g.roster,Game::row(4),g.base+0x33fe588);
    put(g.roster,Game::row(4)+0x18,address(peer.actor));g.run(340);
    check(g.calls.empty(),"duplicate actor changed");
    g.leave(4);g.run(340);
    check(peer.getIds()==bath && g.calls.size()==5,"restore from duplicate roster");
    check(!changePersonal(g.me,g.view.rows[g.me].generation,wolf),"personal rule on self accepted");
    passed("short read loss suspends then resumes, missing local and duplicate actors block writes, self excluded");
    Bytes root(0x100),data(0xf000),area(0x200);
    put(g.globals,0x500cda0,address(root));put(root,0x80,address(data));put(data,0xeec0,address(area));
    put(area,0x118,uint16_t{306});g.reset();g.join(2);g.stable();g.edit(2,wolf);g.run(130);
    auto saved=g.view.rows[2].generation;
    check(g.view.scene==SceneKind::Gathering,"gathering label");
    put(area,0x118,uint16_t{108});peer.set(all(705));peer.equipment(all(705));g.stable();
    check(g.view.scene==SceneKind::Quest && g.view.rows[2].generation!=saved && g.clean() &&
          peer.getIds()==all(705) && g.view.rows[2].personal==inheritAll,"area switch");
    put(g.globals,0x500cda0,P{});
    passed("gathering to field stage changes generation even when slot and pointers are reused");
}
void personal(Game& g) {
    g.reset();auto& p=g.join(0);auto& q=g.join(4,all(705),'m');g.stable();
    g.request(wolf);g.run(220);
    auto one=inheritAll;one[3]=512;one[0]=-1;g.edit(0,one);g.run(165);
    check(p.getIds()==Slots{508,300,300,512,300} && q.getIds()==wolf,"individual precedence");
    g.edit(4,follow);g.run(190);
    check(q.getIds()==all(705),"native opt-out");
    g.request(all(copyLocal));g.run(270);
    check(q.getIds()==all(705) && p.getIds()==Slots{508,512,512,512,512},"follow global precedence");
    g.edit(4,inheritAll);g.run(210);check(q.getIds()==bath,"inherit global copy");
    g.cfg.self=wolf;g.cfg.self[3]=512;g.stable();g.run(440);
    check(q.getIds()==Slots{300,300,300,512,300} && p.getIds()==Slots{508,300,300,512,300},"follow local mix");
    check(q.models[3].table[15]=='m' && p.models[3].table[15]=='f',"target sex");
    auto subset=follow;subset[3]=copyLocal;g.edit(4,subset);g.run(210);
    check(q.getIds()==Slots{705,705,705,512,705},"personal copy subset");
    g.cfg.self=follow;g.request(follow);g.run(360);
    check(q.getIds()==Slots{705,705,705,512,705} && p.getIds()==Slots{508,508,508,512,508},"quit global");
    g.edit(0,inheritAll);g.edit(4,inheritAll);g.run(410);
    check(q.getIds()==all(705) && p.getIds()==all(508) && g.clean(),"quit follow exact IDs");
    passed("global + per-appearance set, native exemption, one-part undo, local follow, mixed exceptions, female and male paths");
    g.reset();g.join(0);g.stable();g.helm=true;g.request(bath);g.run(210);
    check(g.extra==2,"HelmFace accessories on");g.helm=false;g.request(follow);g.run(180);check(g.extra==2,"HelmFace off");
    passed("HelmFace loaded and absent accessory branches");
}
void pressure(Game& g) {
    g.reset();
    for(int k=0;k<16;k++)if(k!=g.me)g.join(k,all(508),k%2?'m':'f');
    g.stable();auto start=g.now;
    check(changePersonal(15,g.view.rows[15].generation,wolf),"prioritize");
    g.request(bath);
    check(g.calls.size()==5 && g.calls.front().seat==15,"selected seat priority");
    while(g.now-start<1400 && !std::all_of(g.view.rows.begin(),g.view.rows.end(),[](auto& v){return v.finished==31;}))g.step();
    check(g.calls.size()==75 && g.now-start<520,"15-remote budget");
    std::cout<<"PASS 16 actors: peak="<<g.peak<<" issue 1..75="<<g.calls.front().now-start<<".."<<g.calls.back().now-start
             <<"ms last confirmed="<<g.now-start<<"ms (16ms simulated frames)\n";
    g.run(1000);check(g.calls.size()==75,"stable rewrites");
    auto one=g.cfg.peers;one[3]=300;g.request(one);g.run(320);
    check(g.calls.size()==75+14,"only 14 waists dirty");
    g.edit(15,inheritAll);g.request(follow);g.run(640);
    check(g.clean(),"leaked ownership");
    for(int k=0;k<16;k++)if(k!=g.me)check(g.players[k].getIds()==all(508),"stale full lobby");
    g.request(bath);g.run(400);
    std::vector<double> times;
    for(int j=0;j<2600;j++){
        g.now+=225;
        auto startClock=std::chrono::steady_clock::now();
        g.scan();
        auto dur=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-startClock);
        times.push_back(dur.count());
    }
    std::sort(times.begin(),times.end());
    std::cout<<std::fixed<<std::setprecision(2)<<"BENCH isolated/full/steady scan 2600 samples total 16 actors median="
             <<times[1300]<<"us p95="<<times[2470]<<"us p99="<<times[2574]<<"us; excludes game setter, disk and render\n";
    g.request(follow);g.run(520);check(g.clean(),"final cleanup");
}
void slowPressure(Game& g) {
    g.reset();
    for(int k=0;k<16;k++)if(k!=g.me)g.join(k,all(508),k%2?'m':'f');
    g.stable();g.slow=true;
    auto original=counters.limited.load();
    auto t=g.now;
    g.request(bath);
    while(g.now-t<3200 && !std::all_of(g.view.rows.begin(),g.view.rows.end(),[](auto& v){return v.finished==31;}))g.step();
    check(g.peak==1 && g.calls.size()==75 && g.now-t<3200 && counters.limited>original,"slow calls piled up or stalled");
    for(int k=0;k<16;k++)check(g.players[k].getIds()==bath,"slow mix missing seat");
    std::cout<<"PASS 15 remote x 5 slow calls (3ms each), max/frame="<<g.peak<<" last confirmed="<<g.now-t<<"ms on simulated 16ms ticks\n";
    g.slow=false;g.request(follow);g.run(910);check(g.clean(),"budget blocked restore");
}
void timed(Game& g) {
    g.reset();auto& p=g.join(15);g.stable();
    using namespace std::chrono;
    auto start=steady_clock::now();auto origin=g.now;
    auto tick=[&](){
        auto now=duration_cast<milliseconds>(steady_clock::now()-start).count();
        g.step(unsigned(origin+now-g.now));
    };
    for(int j=0;j<10;j++) {
        auto before=g.calls.size();
        auto requested=duration_cast<milliseconds>(steady_clock::now()-start).count();
        g.cfg.peers=(j%2==0)?wolf:follow;rescanHunters=true;
        do {
            std::this_thread::sleep_for(milliseconds(8));tick();
        } while((g.calls.size()==before || g.view.rows[15].finished!=31) && g.now-origin-requested<1000);
        check(g.calls.size()==before+5 && g.view.rows[15].finished==31,"clocked request");
        std::cout<<"TIMING "<<(j%2?"undo":"apply")<<" dispatch="<<g.calls.at(before).now-origin-requested
                 <<"ms ready="<<g.now-origin-requested<<"ms\n";
    }
    check(p.getIds()==all(508) && g.clean(),"clocked undo");
    passed("wall clock requests, debounce and confirmed undo with no forced scan");
    auto initial=g.calls.size();auto begin=steady_clock::now();
    for(int i=0;i<36;++i){
        check(changePersonal(15,g.view.rows[15].generation,i%3==0?bath:i%3==1?wolf:inheritAll),"burst choice");
        std::this_thread::sleep_for(milliseconds(8));tick();
    }
    auto lastChoice=steady_clock::now();
    do{
        std::this_thread::sleep_for(milliseconds(8));tick();
    }while((!g.clean() || g.view.rows[15].finished!=31) && steady_clock::now()-lastChoice<seconds(2));
    check(g.clean() && p.getIds()==all(508) && g.view.rows[15].finished==31,"wall clock burst undo");
    std::cout<<"PASS wall clock 36 rapid personal choices duration="<<duration_cast<milliseconds>(lastChoice-begin).count()
             <<"ms issued="<<g.calls.size()-initial<<" native restored after last="
             <<duration_cast<milliseconds>(steady_clock::now()-lastChoice).count()<<"ms\n";
}
}
int wmain(int argc,wchar_t** argv) {
    try{
        if(argc!=2 || !fs::path(argv[1]).is_absolute())return 2;
        settingsDir=argv[1];Game game;
        textureStageTest(game);
        costumeCoverage(game);
        costumeAssembly(game);savePreview(game);faceHelm(game);hotReload(game);faceSettings(game);meshRecovery(game);recovery(game);delayed(game);splitSex(game);loading(game);lifecycle(game);personal(game);pressure(game);slowPressure(game);timed(game);mixedLobby(game);
        return 0;
    } catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
