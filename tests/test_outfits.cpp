// Exercise the same rule editor, parser and staged mounts as the live panel.
// The single output argument is an isolated, absolute, disposable fixture root.
#include "../src/NpcRuntime.cpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace wm;
void check(bool ok,const char* name) {
    if(!ok) throw std::runtime_error(name);
    std::cout<<"PASS "<<name<<'\n';
}
void fixtures(const fs::path& root) {
    nativeRoot=root/L"nativePC";
    settingsDir=nativeRoot/L"plugins/WorldMakeover";
    fs::create_directories(settingsDir);
    for(auto folder:{"pl105_0000","pl106_0000"}) for(auto part:partKeys) {
        std::string path=std::string("pl/f_equip/")+folder+"/"+part+"/mod/f_"+part+std::string(folder).substr(2);
        for(auto ext:{".mod3",".mrl3",".ctc",".ccl"}) {
            auto file=nativeRoot/(path+ext);
            fs::create_directories(file.parent_path());
            std::ofstream(file)<<"placeholder";
        }
    }
    std::ofstream(settingsDir/L"rules.txt")
        <<"self -1 -1 -1 -1 -1\npeers 300 300 300 300 300\n"
        <<"npc-id npc002 set:f:pl105_0000\nnpc-id npc709 -\n"
        <<"npc npc\\npcbs\\npcbs049\\npcbs049 set:f:pl105_0000\n"
        <<"npc-name npc\\npcbs\\npcbs049\\npcbs049 npc710\n"
        <<"npc npc\\npc019\\mod\\npc019 pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000\n";
    load();
}
uint32_t __cdecl submitMock(const parts::Part* item,uint32_t n,uint32_t stride){
    if(stride!=160 || n!=2 || !item)return 0;
    return item[0].serial!=item[1].serial && item[0].context!=item[1].context &&
           item[0].resource==item[1].resource && item[0].part==1 && item[1].part==1 &&
           item[0].hidden[0]==0 && item[1].hidden[1]==1;
}
uint32_t __cdecl queryMock(const parts::Part* item,uint8_t* out,uint32_t n){
    if(item->kind!=parts::Npc || item->part!=1 || n!=2)return 0;
    out[0]=item->actor==1001;out[1]=1;return 1;
}
void optionalStartup(){
    using namespace wm::startup;
    static unsigned calls;
    static Result outcome;
    auto attempt=[](){++calls;return outcome;};
    Optional a{"test CTC"},b{"test resource"};
    outcome=Result::noSpace;
    a.begin(attempt,1000);
    b.begin(attempt,1000);
    a.poll(1499);
    check(calls==2 && a.pending && b.pending,"near allocation failure defers only optional startup");
    a.poll(1500);
    outcome=Result::enabled;
    a.poll(2000);a.poll(2500);
    check(!a.pending && b.pending && calls==4,"one recovery at 1 s, independent resource retry");
    b.poll(12625);b.poll(13000);
    check(!b.pending && calls==5,"recovery after 11.625 s never repeats a successful install");
    Optional changed{"test changed"},timeout{"test timeout"};
    outcome=Result::noSpace;
    changed.begin(attempt,1000);timeout.begin(attempt,1000);
    timeout.poll(16000);timeout.poll(20999);
    check(calls==8 && timeout.next==21000,"persistent pressure backs off to 5 s");
    outcome=Result::unavailable;
    changed.poll(1500);changed.poll(2000);
    timeout.poll(121000);
    check(!changed.pending && !timeout.pending && calls==9,"changed entry and timeout stop without further attempts");
    Optional failure{"test fault"};
    failure.begin([]()->Result{throw std::bad_alloc();},1000);
    check(!failure.pending,"optional setup error cannot take down the panel worker");
    uint8_t gate[80]{0x8b,0x8b,0xa0,0,0,0,0x8d,0x81,0x6a,0xff,0xff,0xff,
                     0x83,0xf8,0x32,0x77,0x42,0x48,0x8b,0xcb};
    constexpr uint8_t step[]{0x48,0x8b,0x01,0x4c,0x8b,0xc7,0x48,0x8b,0xd3,0xff,0x50,0x28};
    memcpy(gate+0x42,step,sizeof(step));
    check(nativeNpcPhysics(gate),"unchanged NPC range and controller step");
    for(size_t i=0;i<0x42+sizeof(step);i++){
        if(i>=20 && i<0x42)continue;
        gate[i]^=1;
        if(nativeNpcPhysics(gate))throw std::runtime_error("modified NPC physics site accepted");
        gate[i]^=1;
    }
    uint8_t entry[40]{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x6c,0x24,0x10};
    constexpr uint8_t tail[]{0x48,0x83,0xec,0x30,0x80,0xb9,0x7b,0x80,0x20,0,0};
    memcpy(entry+0x1a,tail,sizeof(tail));
    check(sameResourceEntry(entry,{0x48,0x89,0x5c,0x24,8}),"original resource entry");
    Prefix loader{0xe9,1,2,3,4};
    memcpy(entry,loader.data(),loader.size());
    check(sameResourceEntry(entry,loader),"existing loader retained");
    entry[2]^=1;
    check(!sameResourceEntry(entry,loader),"changed loader destination stops retry");
    entry[2]^=1;entry[0x1b]^=1;
    check(!sameResourceEntry(entry,loader),"changed resource tail stops retry");
}
void liveMounts(){
    parts::Continuity state;
    check(!state.use(true,false,1,10) && state.use(true,true,1,100) &&
          state.use(true,false,1,521) && state.use(true,false,1,849) && !state.use(true,false,1,850),
          "421ms assembly gap retains mounts, repeated misses cannot extend 750ms deadline");
    check(state.use(true,true,1,1000) && !state.use(true,false,2,1001) &&
          !state.use(true,false,1,1002) && state.use(true,true,1,1003) &&
          !state.use(false,false,1,1004) && !state.use(true,true,0,1005),
          "owner loss, provider removal and character switch immediately end continuity");
    auto file=R"(pl\f_equip\pl106_0000\body\mod\f_body106_0000)";
    check(parts::slotOf(file)==1 && parts::slotOf("plugins\\worldmakeover\\cache\\alias")==5,
          "standalone body maps to body, private cache is not an original asset");
    auto info=std::make_shared<VariantGeometry>();
    info->stamp=123;info->traits={VariantGeometry::Large|VariantGeometry::Face,VariantGeometry::Large|VariantGeometry::Hair};
    auto base=std::make_shared<parts::Mask>(parts::Mask{0,1});
    parts::Batch batch({submitMock,queryMock});
    Outfit actors[2];
    for(int k=0;k<2;k++){
        auto& actor=actors[k];actor.modelPaths=actor.sources={file};
        actor.parts[0]=std::make_unique<MountedPart>();
        auto& unit=*actor.parts[0];unit.ref.unit=100+k;unit.physics.model=700;
        unit.variant.geometry=info;unit.variant.baseline=base;
        unsigned n{};PieceLook look;
        describeMount(batch,actor,1001+k,0,look,n,1500);
        check(look.face==bool(k) && !look.hair && n==unsigned(2-k),"actor-specific coverage and hidden rows");
        check(!batch.add(1001+k,100+k,700,unit.serial,1,parts::Npc,file,123,base),"duplicate context rejected");
        unit.variant={};
    }
    base.reset();
    check(batch.send(),"immutable baseline still alive, targets never written into next input");
    parts::Batch partial({submitMock,nullptr});
    check(!partial.send(),"incomplete ABI disables bridge");
    parts::Batch stale({submitMock,queryMock});
    auto& actor=actors[1];actor.parts[0]->variant.geometry=info;
    actor.parts[0]->variant.baseline=std::make_shared<parts::Mask>(1,uint8_t(1));
    unsigned count=3;PieceLook old{};old.hair=true;
    describeMount(stale,actor,1002,0,old,count,1800);
    check(count==3 && old.hair && stale.result.empty(),"no target retains baseline without another actor's last mask");
}
void mounts() {
    Outfit before;
    before.sources=before.modelPaths={"h","b","a","w","l"};
    std::array<MountedPart*,5> saved{};
    for(int i=0;i<5;i++) {
        before.parts[i]=std::make_unique<MountedPart>();
        before.parts[i]->ref.unit=100+i;
        saved[i]=before.parts[i].get();
    }
    Outfit next;
    next.sources=before.sources;next.modelPaths=before.modelPaths;
    next.sources[3]="new-waist";next.modelPaths[3]="private-waist";
    unsigned created=0,reused=0;
    auto add=[&](size_t i,MountedPart& p){p.ref.unit=200+i;created++;return true;};
    check(stageParts(next,&before,add,reused)==5 && created==1 && reused==4,"only one changed slot spawns a new unit");
    check(before.unit(3)==103 && next.unit(3)==203,"discard list owns only the previous waist");
    bool stable=true;
    for(int i:{0,1,2,4}) stable&=next.parts[i].get()==saved[i] && !before.parts[i];
    check(stable,"unchanged game-registered UnitRefs are never relocated");
    Outfit bad;
    bad.sources=next.sources;bad.modelPaths=next.modelPaths;
    bad.modelPaths[1]="changed-body";bad.modelPaths[4]="missing-leg";
    reused=0;
    auto fail=[](size_t i,MountedPart& p){p.ref.unit=300+i;return i!=4;};
    check(stageParts(bad,&next,fail,reused)==4 && reused==0 && next.unit(1)==101 && next.unit(3)==203 &&
          next.unit(4)==104 && !bad.parts[0],"failed leg after staged torso leaves all old mounts intact");
    Outfit variant;
    variant.sources=next.sources;variant.modelPaths=next.modelPaths;
    variant.modelPaths[2]="private-arm";created=0;
    check(stageParts(variant,&next,add,reused)==5 && created==1 && reused==4 &&
          variant.unit(3)==203,"a WDP-only update replaces only its own render unit");
    Outfit logical;
    logical.sources=variant.sources;logical.modelPaths=variant.modelPaths;
    logical.sources[3]="different-ctc";created=reused=0;
    stageParts(logical,&variant,add,reused);
    check(created==1 && reused==4,"source change reloads physics even for equal render paths");
}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2 || !fs::path(argv[1]).is_absolute()) return 2;
    fixtures(fs::path(argv[1])/L"mixed-wardrobe");
    optionalStartup();
    auto c=*rules.load();
    auto ice=*findDonor("set:f:pl105_0000"), bath=*findDonor("set:f:pl106_0000");
    auto partial=*findDonor("set:f:pl005_0000");
    auto shared=std::string("npc\\npcbs\\npcbs049\\npcbs049");
    check(ice.installed==31 && bath.installed==31 && ice.complete(),"installed complete donor rows");
    check(!partial.complete() && partial.pieces[1].empty() && !partial.pieces[2].empty(),"missing slot is disabled on one-piece rows");
    check(npcSources(*npcRule(c,"npc002","")).size()==5 && npcRule(c,"npc709",shared)->base=="-" &&
          npcRule(c,"npc710",shared)->base==ice.path,"legacy base rule, shared model inheritance and ID opt-out");
    auto single=c.npc.at("npc\\npc019\\mod\\npc019");
    check(npcSources(single).size()==1 && chooseNpc(single,bath,3)==EditResult::NeedSet,"legacy single body is not silently expanded");
    auto mixed=*npcRule(c,"npc710",shared);
    check(chooseNpc(mixed,bath,3)==EditResult::Changed && mixed.base==ice.path && mixed.source(3)==bath.path,"waist override retains original base");
    c.npcById["npc710"]=mixed;
    check(npcRule(c,"npc708",shared)->source(3)==ice.path && npcRule(c,"npc709",shared)->base=="-","ID override leaves neighbours untouched");
    auto sources=npcSources(mixed);
    bool exact=sources.size()==5;
    for(int i=0;i<5 && exact;i++) exact&=sources[i]==(i==3?bath:ice).pieces[i];
    check(exact,"physical paths and WDP lookup keys use the same slot-specific source");
    check(chooseNpc(c.npc.at(shared),bath,0)==EditResult::Changed,"shared model rule also supports mixed sets");
    check(c.peerFace && c.localFaces.empty() && npcUsesHunterFace(c,"npc710",""),"default face on existing config");
    c.localFaces["npc710"]=false;
    c.localFaces["npc709"]=true;
    c.peerFace=false;
    check(!npcUsesHunterFace(c,"npc710","") && npcUsesHunterFace(c,"npc709",""),"per-NPC opt out");
    check(save(c),"atomic mixed outfit save");
    load();check(*rules.load()==c,"reload preserves hunter, peer, ID, shared and single model rules");
    check(chooseNpc(mixed,bath,3)==EditResult::Changed && mixed==NpcRule{ice.path},"second click on swapped waist restores only the base waist");
    auto start=mixed;
    check(chooseNpc(mixed,partial,-1)==EditResult::Unavailable && chooseNpc(mixed,partial,4)==EditResult::Unavailable &&
          chooseNpc(mixed,bath,5)==EditResult::Unavailable && mixed==start,"invalid and incomplete choices do not mutate the rule");
    for(int i=0;i<5;i++) chooseNpc(mixed,bath,i);
    auto all=npcSources(mixed);
    check(all.size()==5 && std::equal(all.begin(),all.end(),bath.pieces.begin()),"five independent overrides");
    chooseNpc(mixed,ice,2);
    check(mixed.source(2)==ice.path && mixed.source(0)==bath.path,"base icon restores only that slot");
    chooseNpc(mixed,bath,-1);
    check(mixed==NpcRule{bath.path},"series click clears all old overrides");
    restoreNpc(c,"npc710");
    check(npcRule(c,"npc710",shared)->base=="-" && npcRule(c,"npc708",shared)->source(0)==bath.path,"native restore masks a shared fallback");
    Slots ids=follow;
    check(chooseHunter(ids,*ice.suit,-1) && chooseHunter(ids,*bath.suit,3) && ids==Slots{300,300,300,512,300} &&
          chooseHunter(ids,*bath.suit,3) && ids==Slots{300,300,300,-1,300},"hunter range, single override and per-part restore");
    std::ofstream(settingsDir/L"rules.txt",std::ios::app)
        <<"npc-part npc002 wst ..\\external\nnpc-part npc002 leg set:f:pl005_0000\n"
        <<"npc-part npc709 body set:f:pl106_0000\nnpc-part npc710 other set:f:pl106_0000\n";
    load();
    check(rules.load()->npcById.at("npc002").overrides==Parts{} && rules.load()->npcById.at("npc709").overrides==Parts{},
          "malformed keys, missing parts and overrides without base ignored");
    mounts();liveMounts();
}
