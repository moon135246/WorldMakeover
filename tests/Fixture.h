#pragma once
#include "../src/Panel.cpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace fixture {
using namespace wm;
using namespace wm::wardrobe;
inline void require(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}
inline void pass(const char* message){std::cout<<"PASS "<<message<<std::endl;}
inline Target bar{"npc710",L"NPC 酒场的接待员 npc710",true};
inline Target gang{"peers",L"全体同场猎人 · 仅本机显示"};
inline Target peer{personKey(4,94),L"集会猎人  05 号 · 女装  【但丁】",true,4,94};
inline NpcStatus atBar{"npc\\npcbs\\npcbs049\\npcbs049",L"已应用 · 外观骨架比例 · 差分 5 件",31,{0,0,19,0,0},true};
inline std::string fileText(const fs::path& p){std::ifstream f(p);return {std::istreambuf_iterator<char>(f),{}};}
inline void populate(const fs::path& root){
    require(root.is_absolute() && !fs::exists(root/L"MonsterHunterWorld.ini") &&
        root.generic_wstring().find(L"WorldMakeover-Offline-")!=std::wstring::npos,"isolated fixture location");
    nativeRoot=root/L"nativePC";
    settingsDir=nativeRoot/L"plugins/WorldMakeover";
    fs::create_directories(settingsDir);
    auto presets=nativeRoot/L"plugins/WorldDiff/Presets";
    fs::create_directories(presets);
    for(auto model:{"pl105_0000","pl106_0000","pl007_0001"}){
        std::ofstream(presets/(std::string(model)+".wdp"))<<"fixture";
        for(auto part:partKeys){
            auto stem=std::string("pl/f_equip/")+model+"/"+part+"/mod/f_"+part+std::string(model).substr(2);
            if(stem.find("pl007_0001/helm")!=std::string::npos)continue;
            auto f=nativeRoot/(stem+".mod3");fs::create_directories(f.parent_path());std::ofstream(f)<<"fixture";
        }
    }
    for(std::string id:{"npc002","npc709","npc710","npc022","npc019"}){
        auto folder=nativeRoot/"npc"/id/"mod";fs::create_directories(folder);
        for(auto ext:{".mod3",".mrl3",".ctc",".ccl"})std::ofstream(folder/(id+ext))<<"fixture";
    }
    std::ofstream(settingsDir/L"rules.txt")<<"self -1 -1 -1 -1 -1\npeers -1 -1 -1 -1 -1\nnpc-id npc709 -\n";
    fs::create_directories(nativeRoot/L"plugins/WorldPluginHub");
}
inline void setup(const fs::path& root){
    populate(root);
    module=GetModuleHandleW(nullptr);load();hunterReady=true;
    // Never inspect a real process. This fixture has no game, renderer, hooks or world.
    npcReady=true;
    RosterView s;s.scene=SceneKind::Gathering;s.self=3;
    auto& mine=s.rows[3];mine.generation=93;mine.slot=3;mine.sex='f';mine.local=true;
    mine.actual=mine.original=mine.target={300,300,300,512,300};
    mine.finished=mine.ready=mine.matched=31;mine.expected=mine.verified=4;
    auto& p=s.rows[4];p.generation=94;p.slot=4;p.sex='f';p.original={239,235,235,237,235};
    p.ready=p.finished=31;p.actual=p.original;p.target=p.original;
    publishHunters(s);
}
inline void savePng(Gdiplus::Bitmap& bm,const fs::path& out){
    const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    require(out.is_absolute() && bm.Save(out.c_str(),&png,nullptr)==Ok,"write PNG");
}
}
