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
int wmain(int argc,wchar_t** argv)try{
    if(argc<2 || !fs::path(argv[1]).is_absolute() ||
        fs::path(argv[1]).wstring().find(L"WorldMakeover-Offline-")==std::wstring::npos)return 2;
    nativeRoot=fs::path(argv[1])/L"nativePC";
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
    return 0;
}catch(...){std::cerr<<"FAIL NPC preset synchronization\n";return 1;}
