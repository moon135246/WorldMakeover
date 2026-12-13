#include "Makeover.h"
#include "NpcVariants.h"
#include "HunterSchedule.h"
#include "HunterVariants.h"
#include "safetyhook.hpp"
#include <algorithm>
#include <cstring>
#include <mutex>

namespace wm {
namespace {
uintptr_t base;
SafetyHookInline updateHook, resourceHook;
using Tick = uintptr_t(*)(uintptr_t);
using Assemble = void(*)(uintptr_t,int,int);
Assemble setArmor{},setAccessory{};
using GetResource = uintptr_t(*)(uintptr_t,uintptr_t,const char*,unsigned);
template<class T> T field(uintptr_t p,uintptr_t offset) { return *reinterpret_cast<const T*>(p+offset); }
hunter::Scheduler schedule;
std::atomic_flag scanning=ATOMIC_FLAG_INIT;
std::atomic<unsigned> managed{};
uintptr_t tick(uintptr_t work) {
    auto result=updateHook.original<Tick>()(work);
    // Keep one writer. The frame hook also services roster entries whose
    // native equipment tick is idle, including already loaded remote hunters.
    auto manager=field<uintptr_t>(base,0x50139a0);
    if(manager && field<uintptr_t>(manager,0x50)==field<uintptr_t>(work,8)) {
        localTicks.fetch_add(1,std::memory_order_relaxed);
        if(!npcReady.load(std::memory_order_relaxed))updateLoadedPeers();
    }
    return result;
}
uintptr_t resource(uintptr_t manager,uintptr_t dti,const char* path,unsigned flags) {
    auto original=resourceHook.original<GetResource>();
    if(const auto* source=variantCompanion(path);source&&dti){
        // A private geometry variant still uses its donor's material library,
        // including MRL3s that only exist in the game's packed assets.
        if(dti!=base+0x51c4330)return original(manager,dti,source,flags);
    }
    if(!path || !dti || _strnicmp(path,"npc\\npc",7)!=0) return original(manager,dti,path,flags);
    auto name=field<const char*>(dti,8);
    if(!name) return original(manager,dti,path,flags);
    std::string key(path);
    std::transform(key.begin(),key.end(),key.begin(),[](char c){return c>='A' && c<='Z'?char(c-'A'+'a'):c;});
    if(!strcmp(name,"rModel") && npcBody(key)) observeBody(key);
    return original(manager,dti,path,flags);
}
bool match(uintptr_t off,std::initializer_list<unsigned char> bytes) {
    return !memcmp(reinterpret_cast<const void*>(base+off),bytes.begin(),bytes.size());
}
bool hook(SafetyHookInline& dst,uintptr_t off,void* detour) {
    auto result=SafetyHookInline::create(reinterpret_cast<void*>(base+off),detour,SafetyHookInline::StartDisabled);
    if(!result) return false;
    dst=std::move(*result);
    return dst.enable().has_value();
}
}
void flushHunterLog() {hunter::flushSummary();}
void updateLoadedPeers() {
    if(!hunterReady || scanning.test_and_set(std::memory_order_acquire))return;
    struct Unlock {~Unlock(){scanning.clear(std::memory_order_release);}} guard;
    auto now=GetTickCount64();
    if(!rescanHunters.exchange(false) && now<schedule.next)return;
    if(auto when=acceptedEditUs.exchange(0)){
        hunter::updatePeak(hunter::counters.toScanUs,unsigned(std::min<uint64_t>(timestampUs()-when,UINT_MAX)));
        ++hunter::counters.edits;
    }
    auto config=rules.load();
    if(!config)return;
    hunter::Batch batch{now};
    batch.equip=setArmor;batch.extra=setAccessory;batch.focus=prioritySeat.exchange(-1);
    batch.helmFace=GetModuleHandleW(L"MHWI-HelmFace.dll")!=nullptr;
    auto views=schedule.poll(base,*config,batch);
    managed.store(schedule.managed,std::memory_order_relaxed);
    hunter::updateVariants(base,schedule.capture,views);
    publishHunters(views);
}
void install() {
    base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if(nt->FileHeader.TimeDateStamp!=0x66d13cb6 || nt->OptionalHeader.SizeOfImage!=0x55d3000) {
        log("Unrecognized game build"); return;
    }
    if(match(0x1257e30,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18}) &&
       match(0x12f0d40,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x30,0x8b,0xda,0x41,0x8b,0xf0}) &&
       match(0x12f1680,{0x48,0x89,0x5c,0x24,0x18,0x89,0x54,0x24,0x10})) {
        setArmor=reinterpret_cast<Assemble>(base+0x12f0d40);
        setAccessory=reinterpret_cast<Assemble>(base+0x12f1680);
        hunterReady=hook(updateHook,0x1257e30,reinterpret_cast<void*>(tick));
    }
    // Stracker can already own the first five bytes. SafetyHook chains that jump.
    bool entry=match(0x22228d0,{0x48,0x89,0x5c,0x24,8}) || match(0x22228d0,{0xe9});
    if(entry && match(0x22228d5,{0x48,0x89,0x6c,0x24,0x10}) &&
       match(0x22228ea,{0x48,0x83,0xec,0x30,0x80,0xb9,0x7b,0x80,0x20,0,0}))
        hook(resourceHook,0x22228d0,reinterpret_cast<void*>(resource));
    npcReady=installNpcRuntime(base);
    log("Steam 421810 / hunters="+std::to_string(hunterReady.load())+" npc="+std::to_string(npcReady.load()));
}
}
