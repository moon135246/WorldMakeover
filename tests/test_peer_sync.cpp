// Run the actual preset worker and visibility filter against isolated hunter fixtures.
#include "HunterFixture.h"
#include "../src/HunterVariants.cpp"
using namespace fixture;
namespace {
uint32_t submitted{};uint64_t phase{};
uint32_t __cdecl mockSubmit(const parts::Part* list,uint32_t count,uint32_t stride){
    submitted=count;
    if(stride!=160 || bool(count)!=bool(list))return 0;
    for(unsigned i=0;i<count;i++){
        auto& e=list[i];
        if(!e.actor || !e.serial || !e.context || !e.signature || e.reserved || e.part!=3 ||
           e.kind!=parts::Peer || e.count!=1 || e.hidden[0]!=1)return 0;
    }
    return 1;
}
uint32_t __cdecl mockTarget(const parts::Part* e,uint8_t* mask,uint32_t n){
    if(n!=1 || !e || !mask)return 0;
    mask[0]=uint8_t(e->actor==phase?1:0);
    return 1;
}
}
int wmain(int argc,wchar_t** argv)try {
    if(argc<2 || !fs::path(argv[1]).is_absolute() ||
        fs::path(argv[1]).wstring().find(L"WorldMakeover-Offline-")==std::wstring::npos)return 2;
    nativeRoot=fs::path(argv[1])/L"nativePC";
    const auto folder=nativeRoot/L"plugins/WorldDiff/Presets";
    fs::create_directories(folder);
    const auto file=folder/L"pl106_0000.wdp";
    const auto root=folder.parent_path();
    auto config=[&](int version,const std::string& fields){
        std::ofstream(root/L"Settings.cfg")<<"WorldDiffSettings "<<version<<"\nSET "<<fields<<"\n";
        return visibilitySettings(root,true);
    };
    const std::string fields="1 1 0 120 1.1 0 1 0 +0 0 2 ";
    check(!visibilitySettings(root,true).controllerFirst && !config(132,"0").enabled,"absent settings and pause");
    for(int version=129;version<=132;++version){
        check(config(version,fields+"0 1 600 2").controllerFirst && !visibilitySettings(root,false).controllerFirst,
              "both opt-out and loaded controller required");
        check(!config(version,fields+"1 0 400 0").controllerFirst,"AVM default priority");
    }
    check(!config(128,fields+"0").controllerFirst && !config(133,fields+"0").controllerFirst &&
          !config(132,fields+"\n0").controllerFirst && !config(132,fields+"0x").controllerFirst &&
          !config(132,fields+std::string(600,' ')+"0").controllerFirst,
          "unknown or truncated SET cannot select controller priority");
    passed("WorldDiff 129-132 priority, +0, pause and late controller load");
    Game g;
    g.reset({300,300,300,512,300});
    auto& p=g.join(7);
    for(int k=0;k<16;k++)if(k!=7 && k!=g.me)g.join(k);
    g.stable();g.request(bath);g.run(800);
    auto request=gather(g.base,g.scheduler.capture,g.view,g.now,nullptr);
    check(request.items.size()==75,"missing managed slots");
    auto& waist=request.items.at(6*5+3);
    check(waist.part==3 && waist.gap && waist.seat==7,"mixed slot fallback");
    auto& source=waist.piece;
    auto& fixture=p.models[3];
    std::string path=source.path;
    auto preset=[&](bool hide){
        std::ostringstream f;
        f<<"WorldDiffProfile 144\nSOURCE \"pl106_0000\"\nMESH "<<std::quoted(path)
         <<" 0 4294967295 0 50 150 0\nDOCUMENT\nWorldDiffEquipment 122\nGROUP 1 \"Main\" \"pl106_0000\" 1 0 3 2\n";
        if(hide)f<<"RULE 1 0 0 1 "<<std::quoted(path)<<" 0\n";
        f<<"PRESET 1 2 \"Visible\"\nPRESET 1 3 \"Hidden\"\nRULE 1 3 0 1 "<<std::quoted(path)<<" 0\n";
        return f.str();
    };
    auto save=[&](std::string bytes){
        static int offset{};
        std::ofstream(file,std::ios::binary|std::ios::trunc)<<bytes;
        fs::last_write_time(file,fs::file_time_type::clock::now()+std::chrono::seconds(++offset));
    };
    save(preset(true));beginVariantSession();
    Reader reader;
    std::shared_ptr<Table> result;
    auto update=[&](){
        g.now+=200;
        result=reader.build(request,folder,false,g.now,result.get(),false);
        return result->find(source.unit);
    };
    auto shows=[&](){return filter(*result,source.unit,source.rows,true,g.now);};
    auto first=update();
    check(first && first->profile->state==VariantState::Matched && shows(),"startup");
    auto firstSerial=first->serial;
    passed("mixed local waist vs complete remote, startup default wins");
    save(preset(true));auto again=update();
    check(again && !shows(),"same bytes saved with a new revision must use this session's working rules");
    check(again->serial==firstSerial,"preset changed serial");
    passed("same payload saved in session");
    hot::invalidate({R"(pl\f_equip\pl106_0000\wst\)"});
    auto reloaded=update();
    check(reloaded && reloaded->serial!=firstSerial && !shows(),"new resource reuses addresses and mask");
    passed("hot reload renews registration even with identical runtime addresses");
    save("WorldDiffProfile 144\n");update();check(!shows(),"partial write lost last valid state");
    passed("incomplete file keeps previous verified state");
    save(preset(false));update();check(shows(),"restore");
    save(preset(true));update();check(!shows(),"hide");
    check(!filter(*result,source.unit,source.rows,false,g.now),"native visibility lost");
    passed("repeated switches in either direction and upstream visibility");
    put(fixture.rows,6,uint16_t(3));check(shows(),"material reuse");
    put(fixture.rows,6,uint16_t(0));check(!shows(),"fixture reset");
    // All 15 actors now share one waist resource, but not a context or
    // an animation. A peer's own transition must not be suppressed twice.
    for(int i=0;i<16;i++)if(i!=g.me)put(g.players[i].unit(3),0x2a0,source.resource);
    g.stable();
    auto sharedRequest=gather(g.base,g.scheduler.capture,g.view,g.now,nullptr);
    Header wd{0x34304457,104,GetCurrentProcessId(),8192,1,1,0,0,LONG(GetTickCount()),0};
    header.store(&wd);phase=waist.owner.actor;
    result=reader.build(sharedRequest,folder,true,g.now,result.get(),false);
    check(!shows(),"default WDP fallback before provider registration");
    result->controllerFirst=config(132,fields+"0 1 600 2").controllerFirst;
    check(shows() && !filter(*result,source.unit,source.rows,false,g.now),
          "upstream show and hide both survive initial registration");
    result->online=false;
    check(!shows(),"standalone keeps mixed outfit mask");
    result->online=true;
    publish(result);
    parts::Batch bridge({mockSubmit,mockTarget});
    appendParts(bridge,g.now);
    check(bridge.send() && submitted==15,"mixed 15 peers");
    result->controllerFirst=false;
    std::set<uint64_t> serials,units;
    for(auto& item:bridge.entries){
        check(item.resource==source.resource && units.insert(item.context).second &&
              serials.insert(item.serial).second,"duplicate binding");
        auto b=result->find(item.context);
        check(b && b->hits->target==parts::Mask{uint8_t(item.actor==phase)},"wrong animation target");
        check(filter(*result,item.context,source.rows,true,g.now),"fade out clipped too early");
        check(!filter(*result,item.context,source.rows,false,g.now),"upstream hide lost");
    }
    passed("15 actors share geometry, 15 serials and actor-specific live masks, no double clipping");
    result->controllerFirst=true;
    check(filter(*result,source.unit,source.rows,true,g.now+400) &&
          !filter(*result,source.unit,source.rows,false,g.now+400),
          "expired PartsV1 lease cannot reverse controller priority");
    result->controllerFirst=visibilitySettings(root,false).controllerFirst;
    passed("controller priority preserves both upstream results across a PartsV1 gap");
    check(!filter(*result,source.unit,source.rows,true,g.now+400),"expired provider kept transition alive");
    passed("lost heartbeat falls back to saved rule");
    g.leave(7);check(shows(),"expired actor");
    parts::Batch rest({mockSubmit,mockTarget});
    appendParts(rest,g.now);
    check(rest.send() && submitted==14 && !units.empty(),"left slot retained");
    publish({});header.store(nullptr);
    parts::Batch empty({mockSubmit,mockTarget});appendParts(empty,g.now);
    check(empty.send() && !submitted,"empty roster did not clear");
    passed("remove only departed peer and clear full registration when empty");
    passed("material reuse and stale peer rejected");
    g.reset();g.join(7);g.stable();g.run(500);
    parts::connected=true;
    auto nativeHeads=gather(g.base,g.scheduler.capture,g.view,g.now,nullptr);
    check(nativeHeads.items.size()==2 && nativeHeads.items[0].part==0 && nativeHeads.items[1].part==0 &&
          nativeHeads.items[0].piece.unit!=address(g.players[g.me].unit(7)) && g.clean() && !g.calls.size(),
          "native helmet routed to face or claimed");
    parts::connected=false;
    check(gather(g.base,g.scheduler.capture,g.view,g.now,nullptr).items.empty(),"legacy native rule changed");
    passed("native local and peer helmets supplement the face slot only with V1, no equipment write");
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
