// Uses the same game layout as test_peer_refresh. The only synthetic face
// settings are two different eye selectors and the four local Y values.
void testEffectiveFace(){
    using namespace wm;
    using namespace wm::portrait;
    using namespace wm::eyes;
    fixture::Game g;
    gameBase=g.base;
    g.join(5);g.stable();
    Block skeleton(132*24),rotation(132*192);
    constexpr uint16_t ids[]={338,321,334,325};
    for(unsigned j=0;j<4;j++)put(skeleton,(j+7)*24,ids[j]);
    auto setup=[&](int k){
        auto& h=g.players[k];auto& f=h.units[7];auto& model=h.models[7].table;
        f.resize(0x1120);
        put(h.ctrl,faceSlot,addr(f));put(f,0,gameBase+0x34a7868);put(f,0x998,addr(h.actor));
        put(f,0x2b0,addr(h.models[7].rows));put(f,0x2b8,8u);put(f,0x4a0,132u);
        put(f,0xf40,gameBase+0x34514a0);put(f,0xf48,uintptr_t{31});put(f,0xf50,uintptr_t{32});
        put(f,0xf70,addr(f)+512);put(f,0xf78,393u);put(f,0xfbc,-1);put(f,0xfc0,1u);
        put(f,0x1054,1u);put(f,0x105a,uint8_t(k==g.me?5:16));
        put(model,0xa8,addr(skeleton));put(model,0xb0,132u);
        for(unsigned j=0;j<4;++j)put(h.poses[7],192*(j+7)+0x94,float(j+k));
        return addr(f);
    };
    auto a=setup(g.me),b=setup(5);
    auto src=g.scheduler.capture[g.me].owner,dst=g.scheduler.capture[5].owner;
    auto original=at<uintptr_t>(b,0x4a8);
    auto borrow=[&](){
        auto& bind=active[dst.actor];
        bind.local=src;bind.peer=dst;bind.owner=dst.actor;bind.generation=17;
        at<uintptr_t>(b,0x2a0)=at<uintptr_t>(a,0x2a0);
        bind.face=Surface::read(b);bind.donor=Surface::read(a);
    };
    borrow();active.clear();
    auto query=[](Request q,Face& f){
        f.bytes=sizeof(f);f.abi=1;
        return WorldMakeoverQueryEffectiveFaceV1(&q,&f,sizeof(f));
    };
    auto feed=[](Evaluation& e,bool first){
        Input tmp;Selection selection;
        auto ptr=tmp.select(e.edit,e.unit,&selection);
        e.record(first,ptr,selection);
        std::memset(tmp.data,255,sizeof(tmp.data));
    };
    auto publish=[&](uintptr_t unit){
        Evaluation e{unit+editOffset,unit};feed(e,true);feed(e,false);
        Face f{};
        if(!e.finish() || query(e.face.target,f)!=WMP_FACE_OK)throw std::runtime_error("face publication");
        return f;
    };
    auto local=publish(a),peer=publish(b);
    check(local.source==src.actor && local.mode==1 && local.edit118[2]==5 &&
          peer.source==dst.actor && peer.mode==1 && peer.edit118[2]==16 && local.instance!=peer.instance &&
          peer.finalY[0]==6 && peer.finalY[1]==8 && peer.finalY[2]==7 && peer.finalY[3]==5,
          "native donor and unchanged peer, same model independent lids in SDK order");
    auto q=peer.target;
    Face answer=peer;
    for(int i=0;i<6;++i){
        auto other=q;
        switch(i){
        case 0:++other.unit;break;case 1:++other.owner;break;case 2:++other.model;break;
        case 3:++other.skeleton;break;case 4:++other.pose;break;default:--other.count;
        }
        if(query(other,answer)!=WMP_FACE_MISSING || std::memcmp(&answer,&peer,sizeof(peer)))
            throw std::runtime_error("wrong target or partial write");
    }
    auto api=WorldMakeoverQueryEffectiveFaceV1;
    auto bad=q;bad.reserved=1;
    check(api(&bad,&answer,sizeof(answer))==-2 && api(&q,&answer,159)==-2 &&
          api(nullptr,&answer,160)==-2 && api(&q,nullptr,160)==-2 &&
          !std::memcmp(&answer,&peer,sizeof(peer)),"bad requests leave output untouched");
    answer.abi=2;
    check(api(&q,&answer,160)==-2 && answer.abi==2,"unsupported output ABI");
    at<uintptr_t>(b,0x4a8)=addr(rotation);
    Evaluation rotating{b+editOffset,b};
    feed(rotating,true);
    check(query(q,answer)==WMP_FACE_UPDATING,"old buffer blocked while next one is being written");
    feed(rotating,false);
    Face rotated{};
    check(rotating.finish() && query(rotating.face.target,rotated)==1,"next buffer complete");
    check(rotated.publication!=peer.publication && rotated.instance==peer.instance &&
          rotated.revision==peer.revision && query(q,answer)==WMP_FACE_UNCERTAIN,"pose rotation keeps calibration and retires previous pose");
    auto badPose=q;++badPose.pose;
    check(query(badPose,answer)==0,"unrelated address receives no grace");
    Sleep(65);
    publish(b);
    check(query(q,answer)==0,"fresh publication of same pose does not extend old buffer guard");
    at<uintptr_t>(b,0x4a8)=original;borrow();
    auto donor=publish(b);
    check(donor.mode==2 && donor.source==src.actor && donor.edit118[2]==5 &&
          donor.restTable==b+512 && donor.revision!=peer.revision &&
          donor.instance==peer.instance && donor.finalY[0]==6 && at<uint8_t>(b,0x105a)==16,
          "borrowed scratch captured by value with target rest and current pose");
    active.clear();
    auto back=publish(b);
    check(back.mode==1 && back.revision!=peer.revision && back.revision!=donor.revision &&
          back.instance==peer.instance && back.edit118[2]==16,"A to B to A never revives a revision");
    Evaluation pending{b+editOffset,b};feed(pending,true);
    check(query(q,answer)==-1 && query(local.target,answer)==1,"only evaluating actor blocked");
    borrow();feed(pending,false);
    check(!pending.finish() && query(q,answer)==-3,"no stitching when donor changes between calls");
    active.clear();publish(b);
    Evaluation partial{b+editOffset,b};feed(partial,true);
    check(!partial.finish() && query(q,answer)==-3,"missing detail rejected");
    Evaluation later{b+editOffset,b};feed(later,false);
    check(!later.finish() && query(q,answer)!=1,"next detail alone cannot complete old shape");
    Evaluation completeEval{b+editOffset,b};feed(completeEval,true);feed(completeEval,false);
    at<float>(original,192*8+0x94)=7.125f;
    check(completeEval.finish() && query(q,answer)==1 && answer.finalY[0]==7.125f,
          "reads final eyelids after last native fixup");
    Evaluation swap{b+editOffset,b};feed(swap,true);feed(swap,false);
    at<uintptr_t>(b,0x4a8)=addr(rotation);
    check(!swap.finish() && query(q,answer)!=1,"pose changed before completion");
    at<uintptr_t>(b,0x4a8)=original;
    Evaluation x{b+editOffset,b},y{b+editOffset,b},z{b+editOffset,b};
    feed(x,true);feed(y,true);feed(y,false);feed(x,false);
    check(!y.finish() && query(q,answer)==-3,"overlap taints both evaluations");
    feed(z,true);feed(z,false);
    check(!z.finish() && !x.finish() && query(q,answer)==-3,"third writer cannot bypass active overlap");
    put(skeleton,0,uint16_t(338));
    Evaluation duplicate{b+editOffset,b};feed(duplicate,true);feed(duplicate,false);
    check(!duplicate.finish() && query(q,answer)==-3,"duplicate lid rejected");
    put(skeleton,0,uint16_t(0));
    at<float>(original,192*8+0x94)=std::numeric_limits<float>::quiet_NaN();
    Evaluation badY{b+editOffset,b};feed(badY,true);feed(badY,false);
    check(!badY.finish() && query(q,answer)==-3,"non-finite lid rejected");
    at<float>(original,192*8+0x94)=6.f;
    auto before=publish(b);g.leave(5);pruneEyes();
    check(query(q,answer)==0,"roster departure removes stale publication");
    put(g.roster,fixture::Game::row(5)+0x18,dst.actor);
    auto after=publish(b);
    check(after.instance!=before.instance,"same addresses reused on reentry");
    put(g.roster,fixture::Game::row(5)+8,uintptr_t{345});
    auto replacement=publish(b);
    check(replacement.instance!=after.instance,"token change retires prior encounter");
    put(g.manager,0x50,uintptr_t{});
    g.leave(g.me);
    put(g.roster,fixture::Game::row(0),gameBase+0x33fe588);
    put(g.roster,fixture::Game::row(0)+0x18,src.actor);
    put(g.players[g.me].actor,0x14,0x13u);
    auto preview=publish(a);
    check(preview.instance!=local.instance && preview.mode==1 && preview.source==src.actor,
          "save preview without local donor");
    put(g.players[g.me].actor,0x14,0x11u);pruneEyes();
    check(query(preview.target,answer)==0,"empty save row retires hidden preview");
    put(g.players[g.me].actor,0x14,0x13u);
    check(publish(a).instance!=preview.instance,"return to same save row gets a fresh instance");
    put(g.players[g.me].actor,0,gameBase+0x34a0d70);
    pruneEyes();
    check(query(preview.target,answer)==0,"NPC does not enter hunter interface");
    archive.remove(0);gameBase=0;
}
