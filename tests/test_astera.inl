#include "../third_party/al/al_plugin.h"
#include <bit>
namespace test_frame {
al_frame_fn listener{};
al_frame_state_t state=AL_FRAME_WAITING;
unsigned attempts{},calls{};
uint64_t last{};
bool reject{};
uint32_t subscribe(al_plugin_t*,uint32_t event,al_frame_fn fn,void*){
    ++attempts;
    if(reject || event!=AL_FRAME_BEGIN)return 0;
    listener=fn;return 7;
}
void status(al_plugin_t*,al_frame_status_t* s){s->state=state;}
al_frame_t frames{sizeof(frames),AL_FRAME_VERSION,subscribe,nullptr,nullptr,status};
const void* service(al_plugin_t*,const char* name,uint32_t version){
    return !strcmp(name,"al.frame") && version==AL_FRAME_VERSION?&frames:nullptr;
}
void emit(uint64_t index,uint32_t phase=AL_FRAME_BEGIN){
    al_frame_info_t f{sizeof(f),0,index,0};
    listener(nullptr,phase,&f,nullptr);
}
void client(uint64_t index){++calls;last=index;emit(index);}
void test(){
    using namespace wm::astera;
    check(choose(false,false,false,false)==Clock::native,"Stracker retains independent frame point");
    check(choose(true,false,true,true)==Clock::astera && choose(true,true,true,true)==Clock::astera,
          "Astera owns full Main:Update before DLSS, after arming and after fallback");
    check(choose(true,true,false,false)==Clock::unavailable &&
          choose(true,false,true,false)==Clock::unavailable && choose(false,true,false,false)==Clock::unavailable,
          "missing adapter never falls through to native patch");
    HMODULE relay=LoadLibraryExW(moduleName,nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    check(relay!=nullptr,"load packaged adapter separately");
    auto info=std::bit_cast<al_plugin_info_fn>(GetProcAddress(relay,"al_plugin_info"));
    auto init=std::bit_cast<al_plugin_init_fn>(GetProcAddress(relay,"al_plugin_init"));
    auto bind=std::bit_cast<Bind>(GetProcAddress(relay,bindName));
    check(info && init && bind && !strcmp(info()->name,"world_makeover_frame") &&
          !strcmp(info()->version,WMP_VERSION) && !bind(client),"correct plugin identity and init order");
    al_api_t api{sizeof(api),AL_API_VERSION,nullptr,nullptr,service,nullptr};
    al_init_t args{};args.size=sizeof(args);args.self=reinterpret_cast<al_plugin_t*>(&args);
    state=AL_FRAME_UNAVAILABLE;
    check(init(&api,&args)==AL_ERROR && !attempts,"unavailable game clock");
    state=AL_FRAME_WAITING;
    frames.size=0;
    check(init(&api,&args)==AL_ERROR && !attempts,"reject truncated API");
    frames.size=sizeof(frames);reject=true;
    check(init(&api,&args)==AL_ERROR && !bind(client),"reject failed subscription");
    reject=false;
    check(init(&api,&args)==AL_OK && listener && init(&api,&args)==AL_ERROR && attempts==2,"single BEGIN subscription");
    emit(0);
    check(!calls && !bind(nullptr) && bind(client) && bind(client) &&
        !bind(+[](uint64_t){}),"late client and duplicate registration");
    listener(nullptr,0,nullptr,nullptr);
    for(uint64_t i=0;i<600;++i){emit(i);emit(i);emit(i,AL_FRAME_END);}
    check(calls==600 && last==599,"600 updates, no duplicate, nested or END dispatch");
    info()->on_phase(nullptr,AL_PHASE_EXITING,nullptr);
    emit(600);
    info()->on_phase(nullptr,AL_PHASE_SHUTDOWN,nullptr);
    emit(601);
    check(calls==600 && !bind(client),"retired on exit");
    FreeLibrary(relay);
}
}
