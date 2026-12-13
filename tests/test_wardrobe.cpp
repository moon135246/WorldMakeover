// Renders the same UI as the plugin entirely in memory. Never opens a window.
#include "../src/WardrobeView.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace wm;
using namespace wm::wardrobe;
void check(bool result,const char* label) {
    if(!result) throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<'\n';
}
void preview(View& v,const fs::path& out,float scale) {
    constexpr float gap=22;
    Bitmap bm(int(std::ceil((leftW+rightW+gap)*scale)),int(std::ceil(leftH*scale)),PixelFormat32bppARGB);
    {
        Graphics g(&bm);g.Clear(Color(0xff151314));Brushwork p(g);g.ScaleTransform(scale,scale);
        Wearing worn(v.target,v.state,*rules.load());
        paintLeft(p,v,worn);
        auto state=g.Save();
        g.TranslateTransform(targetBox.x,targetBox.y);
        paintTarget(p,targetBox.w,targetBox.h,v.target,false);
        g.Restore(state);
        p.text({56,116,217,37},L"搜索套装名或 pl 编号",16,dim);
        g.TranslateTransform(leftW+gap,0);
        paintRight(p,v,worn);
    }
    const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    check(bm.Save(out.c_str(),&png,nullptr)==Ok,"GDI+ offscreen panel");
}
int run(const fs::path& tmp,const fs::path& out) {
    nativeRoot=tmp/L"ui-fixture"/L"nativePC";settingsDir=nativeRoot/L"plugins/WorldMakeover";
    fs::create_directories(settingsDir);
    auto presets=nativeRoot/L"plugins/WorldDiff/Presets";
    fs::create_directories(presets);
    for(auto model:{"pl105_0000","pl106_0000","pl007_0001"}) {
        std::ofstream(presets/(std::string(model)+".wdp"))<<"fixture";
        for(auto part:partKeys) {
            std::string stem=std::string("pl/f_equip/")+model+"/"+part+"/mod/f_"+part+std::string(model).substr(2);
            if(stem.find("pl007_0001/helm")!=std::string::npos) continue;
            auto file=nativeRoot/(stem+".mod3");fs::create_directories(file.parent_path());std::ofstream(file)<<"fixture";
        }
    }
    std::ofstream(settingsDir/L"rules.txt")<<"npc npc\\npcbs\\npcbs049\\npcbs049 set:f:pl105_0000\n";
    load();
    Catalog catalog;
    catalog.scan();
    View v;
    v.target={"npc710",L"NPC 酒场的接待员 npc710",true};
    v.state={"npc\\npcbs\\npcbs049\\npcbs049",L"已应用 · 外观骨架比例 · 差分 5 件",31,{0,0,19,0,0},true};
    v.rows=catalog.rows(true,false,v.tab,L"");
    auto config=*rules.load();
    check(v.rows.size()==std::size(suits) && v.rows[0].model==L"pl105_0000" &&
          v.rows[1].model==L"pl106_0000" && v.rows[2].installed==30,"installed series sort first");
    check(catalog.rows(true,false,Tab::Installed,L"").size()==3 && catalog.rows(true,true,Tab::Installed,L"").empty() &&
          catalog.rows(true,false,Tab::Presets,L"PL106").size()==1 &&
          catalog.rows(false,false,Tab::All,L"冰狼").size()==1,"sex, preset and Chinese filters");
    check(v.hit(24,gridY+15,1000)==Cursor{Hit::Source,0,-1} &&
          v.hit(131,gridY+40,1000)==Cursor{Hit::Source,0,-1},"row name and model number equip a set");
    for(int i=0;i<5;i++) {
        auto b=iconBox(1,i);
        check(v.hit(b.x+b.w/2,b.y+b.h/2,1000)==Cursor{Hit::Source,1,i},"slot hit target");
    }
    auto before=config;
    check(edit(config,{"npc002",L""},{},Action::Equip,3,&v.rows[1])==EditResult::NeedSet && config==before,
          "first single click on native NPC cannot overwrite unrelated slots");
    check(edit(config,v.target,v.state,Action::Equip,3,&v.rows[1])==EditResult::Changed && config.npc==before.npc,
          "per-actor waist edit copies inherited base without mutating shared model");
    auto worn=Wearing(v.target,v.state,config);
    check(worn.mixed() && worn.mixed(3) && worn.on(v.rows[0],4) && !worn.on(v.rows[0],3) &&
          worn.on(v.rows[1],3) && !worn.on(v.rows[1],4),"worn dots map to correct source");
    rules.store(std::make_shared<const Rules>(config));
    v.cursor={Hit::Source,1,3};
    preview(v,out/L"面板绘制测试.png",1.f);
    check(v.hit(1038,266,1000)==Cursor{Hit::Slot,3} && v.hit(1040,460,1000)==Cursor{Hit::ResetSet} &&
          v.hit(1200,460,1000)==Cursor{Hit::Reset},"right-side undo and restore hit targets");
    auto restoreCheck=config;
    check(edit(config,v.target,v.state,Action::RestoreSlot,3)==EditResult::Changed &&
          config.npcById.at("npc710").overrides==Parts{},"undo restores one source");
    edit(restoreCheck,v.target,v.state,Action::RestoreSet,-1);
    check(restoreCheck==config,"restore set retains base");
    edit(config,v.target,v.state,Action::Follow,-1);
    check(config.npcById.at("npc710").base=="-" && config.npc==before.npc,"follow clears an inherited actor only");
    Target peers{"peers",L"全体同场猎人 · 仅本机显示"};
    edit(config,peers,{},Action::Equip,-1,&v.rows[0]);
    edit(config,peers,{},Action::Equip,3,&v.rows[1]);
    check(config.peers==Slots{300,300,300,512,300} && config.self==follow,"separate hunter and peer selection");
    RosterView snap;snap.scene=SceneKind::Gathering;snap.self=3;
    auto& mine=snap.rows[3];mine.slot=3;mine.local=true;mine.generation=88;mine.sex='f';
    mine.original=mine.actual=mine.target={300,300,300,512,300};mine.finished=mine.ready=31;
    auto& friendA=snap.rows[4];friendA.slot=4;friendA.generation=94;friendA.sex='f';
    friendA.original={239,235,235,237,235};
    friendA.personal={-1,inheritPeer,300,copyLocal,inheritPeer};
    friendA.policy=combine(config.peers,friendA.personal);
    friendA.target=friendA.actual={239,300,300,512,300};
    friendA.finished=friendA.ready=31;
    friendA.preset=friendA.matched=30;friendA.queried=30;friendA.hidden=4;friendA.expected=20;friendA.verified=4;friendA.partial=16;
    auto& other=snap.rows[15];other.slot=15;other.generation=97;other.sex='m';other.original.fill(508);
    other.policy=config.peers;
    publishHunters(snap);hunterReady=true;
    check(changePersonal(4,94,friendA.personal),"session policy installed");
    auto list=targets(config);
    check(list.size()>4 && list[2].seat==4 && list[3].seat==15 && list[4].npc() &&
          list[2].label.find(L"但丁")!=std::wstring::npos,"roster before NPCs, native ID alias recognized");
    v.rows=catalog.rows(false,false,Tab::All,L"");
    v.target=list[2];v.cursor={};v.state={};
    rules.store(std::make_shared<const Rules>(config));
    preview(v,out/L"指定猎人.png",1.f);
    preview(v,out/L"指定猎人-高清.png",1.6f);
    auto personal=friendA.personal;
    check(peerEdit(personal,true,Action::Equip,-1,&v.rows[1])==EditResult::Changed &&
          personal==Slots{512,512,512,512,512},"all personal");
    check(peerEdit(personal,true,Action::Equip,3,&v.rows[1])==EditResult::Changed &&
          personal[3]==inheritPeer,"repeat part reverts to shared");
    for(int i=-1;i<5;i++)for(int a=0;a<3;a++){
        auto b=modeBox(i,a,true);
        check(v.hit(1000+b.x+b.w*.5f,b.y+b.h*.5f,1000)==Cursor{modeHit(a),i},"personal mode click");
    }
    check(v.hit(1050,peerRow(3).y+20,1000)==Cursor{Hit::Slot,3},"personal row undo");
    auto untouched=config;
    check(edit(config,v.target,{},Action::Equip,2,&v.rows[1])==EditResult::Unavailable && config==untouched,
          "personal intent never enters persisted rules");
    check(evidence(friendA,2)==L"隐藏已核验" && evidence(friendA,4)==L"部分已核验" &&
          evidence(friendA,1)==L"预设匹配","profile vs per-mesh evidence");
    auto buffered=friendA;buffered.ready=buffered.finished=0;buffered.loading=true;
    buffered.failed=1;buffered.pending=2;buffered.waiting=4;buffered.restoring=8;
    check(progress(buffered,1)==L"资源失败" && progress(buffered,2)==L"装配中" &&
          progress(buffered,4)==L"等数据" && progress(buffered,8)==L"待还原" &&
          progress(buffered,16)==L"加载中","status precedence per live part");
    v.target=peers;v.cursor={Hit::Copy,3};
    preview(v,out/L"全体规则.png",1.f);
    for(int i=-1;i<5;i++)for(int a=1;a<3;a++){
        auto b=modeBox(i,a,false);
        check(v.hit(1000+b.x+b.w*.5f,b.y+b.h*.5f,1000)==Cursor{modeHit(a),i},"shared mode click");
    }
    check(edit(config,peers,{},Action::Copy,3)==EditResult::Changed && config.peers[3]==copyLocal &&
          edit(config,peers,{},Action::Native,0)==EditResult::Changed && config.peers[0]==-1,"shared native/copy");
    config.peers[1]=235;
    check(save(config),"save mixed shared IDs");
    load();check(*rules.load()==config,"native alias, follow flag and NPC persisted");
    std::ifstream checkFile(settingsDir/L"rules.txt");
    std::string all{std::istreambuf_iterator<char>(checkFile),{}};
    check(all.find("peer/")==all.npos && all.find("-3")==all.npos,"no individual data in file");
    v.target=list[2];v.cursor={};
    snap.rows[4]={};publishHunters(snap);
    check(!changePersonal(4,94,inheritAll),"departed edit rejected");
    preview(v,out/L"已离场.png",1.f);
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=3 || !fs::path(argv[1]).is_absolute() || !fs::path(argv[2]).is_absolute()) return 2;
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token{};
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 3;
    auto code=run(argv[1],argv[2]);
    Gdiplus::GdiplusShutdown(token);
    return code;
}
