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
    mounts();
}
