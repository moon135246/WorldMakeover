// Synthetic equipment only. No game window, real presets or game files.
#include "../src/NpcVariants.cpp"
#include <iostream>
namespace wm {
fs::path nativeRoot,settingsDir;
void log(const std::string&) {}
}
using namespace wm;
static void check(bool ok,const char* label) {
    if(!ok)throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<"\n";
}
// Numbered meshes share a material library with unused face and hair entries.
// Verify the exact bindings, including after an in-place WDP mask change.
static void testMaterialLookup(const fs::path& root){
    const std::string base=R"(pl\f_equip\pl012_0001\wst\mod\f_wst012_0001)";
    const auto mod=root/(base+".mod3"),mrl=root/(base+".mrl3");
    fs::create_directories(mod.parent_path());
    constexpr size_t table=320,rows=table+3*128;
    Bytes raw(rows+3*80);
    auto put=[](Bytes& b,size_t k,auto val){memcpy(b.data()+k,&val,sizeof(val));};
    memcpy(raw.data(),"MOD",3);put(raw,4,uint16_t(237));put(raw,8,uint16_t(3));put(raw,10,uint16_t(3));
    put(raw,64,uint64_t(table));put(raw,72,uint64_t(rows));
    constexpr size_t tex=40,mat=tex+3*272,refs=mat+3*56;
    Bytes m(refs+3*32);
    memcpy(m.data(),"MRL",3);put(m,4,12u);put(m,16,3u);put(m,20,3u);
    put(m,24,uint64_t(tex));put(m,32,uint64_t(mat));
    const std::string textures[]={R"(mod\face\cloth)",R"(mod\texture\HAIR_BM)",R"(mod\texture\Face.tex)"};
    for(unsigned i=0;i<3;++i){
        auto name="FX__"+std::to_string(i);
        memcpy(raw.data()+table+128*i,name.data(),name.size());
        auto k=rows+i*80;
        put(raw,k+2,uint16_t(1500));put(raw,k+6,uint16_t(i));put(raw,k+32,3600u);
        memcpy(m.data()+tex+i*272+16,textures[i].data(),textures[i].size());
        auto material=mat+56*(2-i),binding=refs+i*32;
        put(m,material+4,nameHash(name));put(m,material+16,32u);
        put(m,material+22,uint16_t(4));put(m,material+48,uint64_t(binding));
        put(m,binding,0xc2u);put(m,binding+4,0x52ad9000u);put(m,binding+8,i+1);
        put(m,binding+16,0xc2u);put(m,binding+20,0xe0cc0000u);put(m,binding+24,3u);
    }
    auto g=geometry(raw);
    auto info=inspectGeometry(raw,g,parseMaterialHints(m));
    check(visibleFace(g,info,Mask{1,1,0})==FaceMesh{3,2,3600,1500,0,2,0} &&
          !visibleFace(g,info,Mask{0,0,1}).count && !visibleFace(g,info,Mask{0,0}).count,
          "only visible faces with a complete mask witness costume coverage");
    auto onlyCloth=info.look(Mask{0,1,1}),onlyHair=info.look(Mask{1,0,1}),onlyFace=info.look(Mask{1,1,0});
    check(!onlyCloth.face && !onlyCloth.hair && onlyHair.hair && !onlyHair.face &&
          onlyFace.face && !onlyFace.hair && !info.look(Mask{1,1,1}).face,
          "numbered materials resolve via active diffuse binding, independent of library and mesh order");
    check(!textureHint("face_mask") && !textureHint("FacePaint") && !textureHint("hairpin") &&
          !textureHint("myface") && !textureHint("folder/face/eyes") && !textureHint("face_NM"),
          "ignore face paint, masks, accessories, directories and auxiliary textures");
    for(unsigned ref:{0u,4u,~0u}){
        auto invalid=m;put(invalid,refs+64+8,ref);
        check(!inspectGeometry(raw,g,parseMaterialHints(invalid)).look({}).face,"reject invalid texture number");
    }
    auto other=m;put(other,refs+64,0xc1u);
    check(!inspectGeometry(raw,g,parseMaterialHints(other)).look({}).face,"sampler records cannot identify faces");
    other=m;put(other,mat+48,~uint64_t{});
    check(!inspectGeometry(raw,g,parseMaterialHints(other)).look({}).face,"reject untrusted material offset");
    other=m;put(other,mat+56+4,nameHash("FX__2"));
    check(!inspectGeometry(raw,g,parseMaterialHints(other)).look({}).face,"ambiguous hash cannot suppress native face");
    writeModel(mod,raw);writeModel(mrl,m);
    Watcher watch;
    watch.poll({base},1000,nullptr,{});
    auto& piece=watch.watched.at(base).value;
    check(piece.state==VariantState::Original && piece.look.face && piece.look.hair,"numbered face works without a preset");
    check(piece.faceMesh.row==2 && piece.faceMesh.count==3,"face witness without a preset");
    auto bad=m;bad.resize(49);writeModel(mrl,bad);watch.poll({base},1200,nullptr,{});
    check(!piece.look.face && !piece.look.hair,"truncated MRL falls back to original visibility");
    check(!piece.faceMesh.count,"material reload drops stale witness");
    writeModel(mrl,m);watch.poll({base},1400,nullptr,{});
    check(piece.look.face && piece.look.hair,"material-only reload updates NPC coverage");
    memset(raw.data()+table,0,128);memcpy(raw.data()+table,"Skin_Face",9);
    writeModel(mod,raw);writeModel(mrl,bad);
    check(readAppearance(mod,raw.size()).face,"named face still works with an unsupported MRL");
    auto helm=armorPath("pl131_0000",0,'f');
    auto evhl=root/(helm+".evhl"),portrait=root/(hunter::facePath('f',4)+".mod3");
    fs::create_directories(evhl.parent_path());fs::create_directories(portrait.parent_path());
    Bytes policy(100+753);
    uint8_t header[]={1,16,9,24,'E','V','H','L',37,0,0,0,0,0,128,127};
    memcpy(policy.data(),header,sizeof(header));policy[92]=policy[93]=policy[94]=1;
    writeModel(evhl,policy);
    watch.poll({helm},1700,nullptr,{});
    auto& h=watch.watched.at(helm).value;
    check(h.head.hideFace && !h.customPortrait,"complete crossover EVHL");
    writeModel(portrait,raw);watch.poll({helm},1800,nullptr,{});
    check(h.customPortrait,"separate face mod hot installed");
    fs::remove(portrait);watch.poll({helm},1900,nullptr,{});
    check(!h.customPortrait,"separate face mod hot removed");
    policy.pop_back();writeModel(evhl,policy);watch.poll({helm},2000,nullptr,{});
    check(!h.head.hideFace,"broken EVHL cannot hide a portrait");
    (void)npcVariantsChanged();
}
int wmain(int argc,wchar_t** argv)try{
    if(argc<2 || !fs::path(argv[1]).is_absolute() ||
        fs::path(argv[1]).wstring().find(L"WorldMakeover-Offline-")==std::wstring::npos)return 2;
    nativeRoot=fs::path(argv[1])/L"nativePC";
    testMaterialLookup(nativeRoot);
    const std::string scope="pl105_0000",path=R"(pl\f_equip\pl105_0000\body\mod\f_body105_0000)";
    fs::path preset=nativeRoot/L"plugins/WorldDiff/Presets/pl105_0000.wdp",model=nativeRoot/(path+".mod3");
    fs::create_directories(preset.parent_path());fs::create_directories(model.parent_path());
    Bytes raw(448+80*2);
    auto set=[&](size_t i,auto value){memcpy(raw.data()+i,&value,sizeof(value));};
    memcpy(raw.data(),"MOD",3);set(4,uint16_t(237));set(8,uint16_t(2));set(10,uint16_t(1));
    set(0x40,uint64_t(320));set(0x48,uint64_t(448));memcpy(raw.data()+320,"hair",4);
    for(size_t i:{448,528}){set(i+2,uint16_t(70));set(i+32,uint32_t(120));}
    writeModel(model,raw);
    auto profile=[&](int def,int choice,bool empty=false){
        std::ostringstream f;
        f<<"WorldDiffProfile 144\nSOURCE "<<std::quoted(scope)<<"\nSTAMP "<<std::quoted(path)<<" "<<geometry(raw).stamp
         <<"\nDOCUMENT\nWorldDiffEquipment 122\nGROUP 1 \"Main\" "<<std::quoted(scope)<<" 1 0 3 "<<def
         <<"\nRULE 1 0 0 1 "<<std::quoted(path)<<" "<<choice<<"\nPRESET 1 2 \"Default\"\n";
        if(!empty)f<<"RULE 1 2 0 1 "<<std::quoted(path)<<" 0\n";
        f<<"PRESET 1 3 \"Last\"\nRULE 1 3 0 1 "<<std::quoted(path)<<" 1\n";
        return f.str();
    };
    auto put=[&](std::string text){
        static int n=0;
        std::ofstream(preset,std::ios::binary|std::ios::trunc)<<text;
        fs::last_write_time(preset,fs::file_time_type::clock::now()+std::chrono::seconds(++n));
    };
    auto hides=[&](std::string text,bool boot){
        std::istringstream in(text);auto p=readProfile(in,scope,path,boot);
        return unsigned(p.hides(0,nameHash("hair"),0))+2u*p.hides(1,nameHash("hair"),0);
    };
    auto normal=profile(2,1);
    {
        Bytes names(raw.begin()+320,raw.begin()+448),rows(raw.begin()+448,raw.end());
        auto head=R"(pl\f_equip\pl105_0000\helm\mod\f_helm105_0000)";
        check(resolveProfile(head,normal,names,rows).state==VariantState::Unlisted,"no helmet in set");
        check(resolveProfile(path,normal,names,rows).state==VariantState::Matched,"body in set");
        // WorldDiff 2.x adds shape libraries (150) and group members (151).
        // They count towards ROWS but never claim a visibility rule.
        auto shapePreset=[&](unsigned format,unsigned doc) {
            std::ostringstream f;
            f<<"WorldDiffProfile "<<format<<"\nSOURCE "<<std::quoted(scope)
             <<"\nSTAMP "<<std::quoted(path)<<" "<<geometry(raw).stamp
             <<"\nDOCUMENT\nWorldDiffEquipment "<<doc<<" ROWS 8\n"
             <<"NEXTID 5\nGROUP 1 \"Main\" "<<std::quoted(scope)<<" 1 0 3 2 0 -1\n"
             <<"RULE 1 0 0 1 "<<std::quoted(path)<<" 1\nPRESET 1 2 \"Default\"\n"
             <<"RULE 1 2 0 1 "<<std::quoted(path)<<" 0\nPRESET 1 3 \"Last\"\n"
             <<"GROUP 4 \"Shape\" "<<std::quoted(scope)<<" 0 0 0 0 0 -1\n";
            if(doc==150)f<<"KGLIB "<<std::quoted(scope)<<" 1\n";
            else f<<"SHMEMBER 4 5 \"\" \"\" \"Smile\" 0\n";
            return f.str();
        };
        for(auto version:{150u,151u}){
            auto text=shapePreset(version,version);
            check(hides(text,true)==1 && hides(text,false)==2,"shape records preserve NPC startup and working masks");
            check(resolveProfile(path,text,names,rows).state==VariantState::Matched,"hunter reads shape-enabled equipment");
            text.pop_back();
            check(resolveProfile(path,text,names,rows).state==VariantState::Error,"incomplete shape row rejected");
        }
        check(resolveProfile(path,shapePreset(152,151),names,rows).state==VariantState::Error &&
              resolveProfile(path,shapePreset(151,152),names,rows).state==VariantState::Error,"future WDP headers rejected");
        rows[2]=71;
        check(resolveProfile(path,normal,names,rows).state==VariantState::Mismatch,"body stamp mismatch");
    }
    check(hides(normal,false)==2 && hides(normal,true)==1,"last choice B, restart A");
    check(hides(profile(2,1,true),true)==0,"empty default restores visibility");
    check(hides(profile(0,1),true)==2 && hides(profile(9,1),true)==2,"no default / stale ID falls back to working");
    std::ostringstream extra;
    extra<<"GROUP 5 \"extra\" "<<std::quoted(scope)<<" 0 1 0 0\nMEMBER 5 "<<std::quoted(path)<<" "<<nameHash("hair")
         <<"\nRULE 5 0 0 1 "<<std::quoted(path)<<" 1\n";
    check(hides(normal+extra.str(),true)==3,"independent global group retains working");
    put(normal);beginVariantSession();
    Watcher worker;
    auto& current=worker.watched[path];
    auto poll=[&](ULONGLONG now,const npcLive::Shared* state=nullptr,const npcLive::Local& local={}){
        worker.poll({path},now,state,local);
    };
    poll(1000);
    const auto saved=current.value.model;
    check(!saved.empty() && current.applied==Mask{1,0} && npcVariantsChanged(),"first NPC uses startup default");
    check(!npcVariantsChanged(),"one refresh per published change");
    {
        parts::connected=true;
        Watcher integrated;
        auto& mounted=integrated.watched[path];
        auto sync=[&](ULONGLONG at){integrated.poll({path},at,nullptr,{});};
        sync(1000);
        check(mounted.value.model.empty() && mounted.value.geometry && mounted.value.geometry->stamp==geometry(raw).stamp &&
              mounted.value.baseline && *mounted.value.baseline==Mask{1,0},"renderer gets full geometry and startup mask");
        put(profile(2,1));sync(1200);
        check(mounted.value.model.empty() && *mounted.value.baseline==Mask{0,1} && npcVariantsChanged(),
              "same hidden count, different target, no remount");
        put(profile(2,0));sync(1450);
        check(mounted.value.model.empty() && *mounted.value.baseline==Mask{1,0} && npcVariantsChanged(),
              "reverse mid-transition on the same resource");
        parts::connected=false;sync(1700);
        check(!mounted.value.baseline && mounted.value.model==saved && npcVariantsChanged(),"legacy provider restores private geometry");
        put(normal);beginVariantSession();current.checked=0;poll(1020);npcVariantsChanged();
    }
    auto live=std::make_unique<npcLive::Shared>();
    live->pid=GetCurrentProcessId();live->magic=0x34304457;live->version=104;live->capacity=8192;
    live->ready=1;live->enabled=1;live->rowCount=2;live->heartbeat=1000;
    npcLive::Local local{};local.parts[1]={1234,100,2,path};
    for(int i=0;i<2;i++){
        auto& r=live->rows[i];r.ready=1;r.resource=1234;r.query=100+i*80;r.index=i;
        r.count=2;r.materials=1;r.hash=nameHash("hair");r.originalVisible=1;
        strcpy_s(r.path,path.c_str());r.hits=1;r.lastTick=1000;r.hide=i;
    }
    poll(1030,live.get(),local);
    check(!npcVariantsChanged(),"skip incomplete frame");
    poll(1060,live.get(),local);
    const auto last=current.value.model;
    check(last!=saved && current.applied==Mask{0,1} && npcVariantsChanged(),"live before save");
    auto test=[&](bool expected,const char* label){
        check((liveMask(path,current.plan,local,live.get(),1060)==Mask{0,1})==expected,label);
    };
    live->rows[0].query=101;test(false,"reject wrong mesh address");live->rows[0].query=100;
    live->rows[1].originalVisible=0;test(false,"ignore native-hidden row");live->rows[1].originalVisible=1;
    live->overflow=1;test(false,"ignore overflow");live->overflow=0;
    live->rows[1].hash=42;test(false,"reject other material");live->rows[1].hash=nameHash("hair");
    live->rows[1].lastTick=11;test(false,"ignore stale row");live->rows[1].lastTick=1000;
    current.plan.fixed[0]=1;test(false,"do not mirror actor-specific motion");current.plan.fixed[0]=0;
    live->pid++;test(false,"reject foreign process");live->pid--;
    test(true,"fresh local rows");
    poll(1400);poll(1450);
    check(current.value.model==last && !npcVariantsChanged(),"unchanged file, confirmed last choice survives lost live rows");
    worker.watched.clear();poll(1500);
    check(worker.watched.at(path).value.model==last && npcVariantsChanged(),"same-session late spawn after a no-write selection");
    auto& after=worker.watched.at(path);
    put(normal);poll(1600);
    check(!npcVariantsChanged() && after.value.model==last,"manual B saved, no duplicate remount");
    put("WorldDiffProfile 144\n");poll(1800);
    check(after.failed && !npcVariantsChanged() && after.value.model==last,"partial save preserves last valid outfit");
    put(profile(2,0));poll(2150);
    check(!after.failed && after.value.model==saved,"retry restores A");
    put(normal);Watcher firstLate;firstLate.poll({path},2400,nullptr,{});
    check(firstLate.watched.at(path).value.model==last,"edit before first NPC spawn");
    beginVariantSession();Watcher reboot;reboot.poll({path},3000,nullptr,{});
    check(reboot.watched.at(path).value.model==saved,"second launch restores A");
    fs::remove(preset);reboot.poll({path},3200,nullptr,{});
    check(reboot.watched.at(path).value.model==saved,"brief replacement window retains outfit");
    reboot.poll({path},3450,nullptr,{});
    check(reboot.watched.at(path).value.state==VariantState::Original,"deleted preset restores native");
    check(geometry(readTables(model,raw.size())).stamp==geometry(raw).stamp,"source untouched");
    // An installer can preserve size, mtime, all row headers and preset.
    put(normal);beginVariantSession();
    Watcher fresh;fresh.poll({path},4000,nullptr,{});
    auto first=fresh.watched[path].value.model;
    auto stamp=fs::last_write_time(model);
    auto changed=raw;changed[240]=11;writeModel(model,changed);fs::last_write_time(model,stamp);
    auto refresh=[&](ULONGLONG t){
        hot::invalidate({R"(pl\f_equip\pl105_0000\body\)"});
        fresh.poll({path},t,nullptr,{});
        return fresh.watched[path].value.model;
    };
    auto second=refresh(4200);
    check(!first.empty() && !second.empty() && first!=second,"same metadata MOD3 invalidates private path");
    auto mat=nativeRoot/(path+".mrl3");
    writeModel(mat,Bytes(256,1));auto third=refresh(4400);
    auto when=fs::last_write_time(mat);
    writeModel(mat,Bytes(256,2));fs::last_write_time(mat,when);
    auto fourth=refresh(4600);
    check(!third.empty() && !fourth.empty() && third!=fourth,"same metadata MRL3 invalidates private path");
    auto dest=nativeRoot/(fourth+".mod3");
    writeModel(dest,Bytes(raw.size(),0));auto again=refresh(4800);
    std::ifstream reopened(dest,std::ios::binary);
    check(again==fourth && reopened.get()=='M',"repair damaged same-size cached model");
    return 0;
}catch(...){std::cerr<<"FAIL NPC preset synchronization\n";return 1;}
