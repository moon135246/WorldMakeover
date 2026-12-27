#include "Makeover.h"
#include "OptionalStartup.h"
#include "NpcVariants.h"
#include "HunterSchedule.h"
#include "HunterVariants.h"
#include "FacePeers.h"
#include "CostumeCover.h"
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
startup::Result installResource() {
    using enum startup::Result;
    auto* entry=reinterpret_cast<uint8_t*>(base+0x22228d0);
    static const auto original=field<startup::Prefix>(base,0x22228d0);
    if(!startup::sameResourceEntry(entry,original))return unavailable;
    auto result=SafetyHookInline::create(entry,reinterpret_cast<void*>(resource),SafetyHookInline::StartDisabled);
    if(!result){
        auto& error=result.error();
        if(original.front()==0xe9 && error.type==SafetyHookInline::Error::IP_RELATIVE_INSTRUCTION_OUT_OF_RANGE &&
           error.ip==entry)return noSpace;
        return unavailable;
    }
    const auto& saved=result->original_bytes();
    if((original.front()==0xe9 && saved.size()!=original.size()) || !startup::sameResourceEntry(entry,original) ||
       memcmp(saved.data(),entry,saved.size()))return unavailable;
    resourceHook=std::move(*result);
    return resourceHook.enable()?enabled:unavailable;
}
}
static bool validCtc(uintptr_t unit,uintptr_t offset) noexcept {
    __try {
        auto p=field<uintptr_t>(unit,offset);
        return p && field<unsigned>(p,0xb0)==0x435443 && field<unsigned>(p,0xbc)>0 &&
            field<unsigned>(p,0xbc)<=16384 && field<uintptr_t>(p,0x100);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
void mesh::collectHunters(mesh::Groups& groups) {
    if(!hunterReady || !npcReady || !schedule.scene.base || !hunter::sceneCurrent(schedule.scene))return;
    for(unsigned i=0;i<schedule.capture.size();++i){
        auto& o=schedule.capture[i];auto& a=schedule.entries[i];
        if(!a.generation || !a.view.generation || a.owner!=o.owner || o.presence!=hunter::Presence::Present ||
           o.busy || !hunter::ownerCurrent(o.owner) || hunter::workBusy(o.owner))continue;
        for(unsigned n=0;n<5;n++){
            auto& p=o.parts[n];
            if(!p.ready || !hunter::partCurrent(o.owner,n,p))continue;
            // Keep an unready holder visible to the drain logic. Never use
            // that observation to issue equipment or confirm a repair.
            mesh::Holder h{o.owner.local()?mesh::Kind::Self:mesh::Kind::Peer,n,a.generation,
                o.owner.actor,p.unit,p.pose,p.chain,o.owner,p.id,p.equip,p.layer,a.view.policy[n],p.helm};
            mesh::add(groups,p.path,p.resource,h);
            if(!(a.view.ready&(1u<<n)) || !(a.view.finished&(1u<<n)) ||
               (!o.owner.local() && !o.owner.token))groups[p.resource].path.clear();
        }
    }
}
// Called on the same thread as schedule.poll. UI snapshots can be several
// frames old and intentionally omit attachment identity while the panel is shut.
std::vector<hunter::FacePeer> hunter::facePeers(const Rules& config) {
    std::vector<FacePeer> targets;
    if(!hunterReady || !npcReady || !schedule.scene.base || !sceneCurrent(schedule.scene))return targets;
    for(int i=0;i<16;i++){
        const auto& a=schedule.entries[i];
        const auto& o=schedule.capture[i];
        if(!a.generation || a.generation!=a.view.generation || a.owner!=o.owner ||
           o.presence!=Presence::Present || o.busy || o.owner.local() || !o.owner.token ||
           !followsFace(a.view,config.peerFace,personalFace(i,a.generation)) ||
           !ownerCurrent(o.owner) || workBusy(o.owner))continue;
        // A face-mounted helmet already owns the face, even without an EVHL.
        if(o.parts[0].helm.stub || costume(0,o.parts[0].id))continue;
        bool hair=true,allow=true;
        for(int n=0;n<5;n++){
            const auto& part=o.parts[n];
            if(!part.ready || !partCurrent(o.owner,n,part)){allow=false;break;}
            auto v=npcVariant(part.path);
            if(v.state==VariantState::Loading || v.state==VariantState::Error || v.head.hideFace || v.head.keepNative || v.look.face){allow=false;break;}
            if(v.look.hair || v.head.hideHair)hair=false;
        }
        if(allow)targets.push_back({o.owner,a.generation,hair});
    }
    return targets;
}
void flushHunterLog() {hunter::flushSummary();}
static void updateCostumeCovers(const RosterView& views,ULONGLONG now){
    std::shared_ptr<hunter::CostumeCovers> next;
    auto previous=hunter::coveredPortraits.load();
    if(views.self>=0)for(int i=0;i<16;i++){
        auto& o=schedule.capture[i];
        auto& v=views.rows[i];
        if(!v.generation || v.generation!=schedule.entries[i].generation || o.owner!=schedule.entries[i].owner)continue;
        auto c=hunter::costumeCover(o,v,npcVariant,now);
        if(!c && previous)c=previous->retain(o,v,npcVariant,now);
        if(c){
            if(!next)next=std::make_shared<hunter::CostumeCovers>();
            next->items.push_back(*c);
            if(!previous || std::none_of(previous->items.begin(),previous->items.end(),[&](auto& p){
                return p.unit==c->unit && p.model==c->model && p.piece.unit==c->piece.unit &&
                       p.piece.resource==c->piece.resource && p.mesh==c->mesh;
            }))log("Costume portrait covered "+std::string(c->path)+" by "+c->piece.path+
                   " row="+std::to_string(c->mesh.row));
        }
    }
    if(previous || next)hunter::coveredPortraits.store(std::move(next));
}
static bool hunterModelExists(const std::string& path){
    std::error_code ec;
    if(fs::is_regular_file(nativeRoot/(path+".mod3"),ec))return true;
    return reinterpret_cast<bool(*)(const char*,uintptr_t)>(base+0x2108170)(path.c_str(),base+0x51c4330);
}
void updateLoadedPeers(PrepareTextures defer) {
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
    batch.defer=defer;
    batch.hasModel=hunterModelExists;
    batch.equip=setArmor;batch.extra=setAccessory;batch.focus=prioritySeat.exchange(-1);
    batch.helmFace=GetModuleHandleW(L"MHWI-HelmFace.dll")!=nullptr;
    // Queue notifications on this long-lived frame thread. The read is
    // overlapped and polled only when the roster is already being sampled.
    static auto* files=new hot::Directory;
    files->poll(now,[&](std::string path){hot::cycle().mark(std::move(path),now);});
    auto views=schedule.poll(base,*config,batch);
    updateCostumeCovers(views,now);
    // Log only preview transitions; never log the save name or token.
    static uint64_t previewGeneration{};
    static unsigned previewStatus{};
    if(views.scene==SceneKind::Preview && views.self==0){
        const auto& v=views.rows[0];
        const unsigned status=v.failed?2u:v.finished==fullOutfit?1u:0u;
        if(previewGeneration!=v.generation || previewStatus!=status){
            log("save preview ready="+std::to_string(std::popcount(v.finished))+
                "/5 failed="+std::to_string(v.failed));
            previewGeneration=v.generation;previewStatus=status;
        }
    }else if(previewGeneration){
        log("save preview ended");previewGeneration=0;previewStatus=0;
    }
    managed.store(schedule.managed,std::memory_order_relaxed);
    hunter::updateVariants(base,schedule.capture,views);
    if(panelShown.load(std::memory_order_relaxed)){
        for(int i=0;i<16;i++){
            const auto& o=schedule.capture[i];auto& h=views.rows[i];
            if(!h.generation || h.unreadable || h.loading || o.presence!=hunter::Presence::Present ||
                o.busy || !hunter::ownerCurrent(o.owner) || h.local!=o.owner.local())continue;
            auto& who=h.subject;
            who.actor=o.owner.actor;who.record=o.owner.record;who.token=o.owner.token;
            who.generation=h.generation;who.seat=i;who.remote=!h.local;
            who.preview=o.owner.scene.preview();
            if(!o.parts[0].helm.stub)who.face=hunter::independentFace(o.owner);
            for(int n=0;n<5;n++){
                const auto& p=o.parts[n];
                if(p.ready && hunter::partCurrent(o.owner,n,p))
                    who.pieces[n]={p.unit,p.resource,p.path,!p.helm.stub && validCtc(n==1?o.owner.actor:p.unit,n==1?0xe8a8:0x748)};
            }
        }
    }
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
    startup::resource.begin(installResource,GetTickCount64());
    npcReady=installNpcRuntime(base);
    log("Steam 421810 / hunters="+std::to_string(hunterReady.load())+" npc="+std::to_string(npcReady.load()));
}
}
