#include "Makeover.h"
#include "OptionalStartup.h"
#include "AsteraFrame.h"
#include "NpcPose.h"
#include "MeshReady11.h"
#include "TextureBudget11.h"
#include "HotReload.h"
#include "FacePeers.h"
#include "CostumeCover.h"
#include "EffectiveFace.h"
#include "NpcVariants.h"
#include "WorldDiffParts.h"
namespace wm::hunter {void appendParts(parts::Batch&,ULONGLONG);}
#include "safetyhook.hpp"
#include <algorithm>
#include <bitset>
#include <cstring>
#include <mutex>
#include <set>
#include <shared_mutex>

namespace wm {
namespace {
using Address = uintptr_t;
Address gameBase;
SafetyHookInline drawHook, poseHook;
SafetyHookMid frameHook, physicsHook;
template<class T> T& at(Address object, size_t offset) {
    return *reinterpret_cast<T*>(object + offset);
}
template<class T> T engine(size_t offset) { return reinterpret_cast<T>(gameBase + offset); }
template<class T> T method(Address object, size_t index) {
    return at<T>(at<Address>(object,0),index*sizeof(Address));
}
bool actorType(Address kind) {
    return kind==gameBase+0x34a0d70 || kind==gameBase+0x34a08f8;
}
// Cutscenes may animate a second actor alongside the normal quest NPC.
// uMhActorModel and its face have different layouts from uNpc* and uPlFace.
constexpr unsigned actorLine=32, actorPartLine=33;
bool sceneActor(Address kind) { return kind==gameBase+0x3495658; }
bool sceneFace(Address kind) { return kind==gameBase+0x3494da0; }
Address faceOwner(Address face,Address kind) {
    return at<Address>(face,sceneFace(kind)?0xb70:0x998);
}
Address faceLens(Address face,Address kind) {
    return at<Address>(face,sceneFace(kind)?0x1118:0x9c8);
}
bool faceType(Address kind) {
    // uFacialModel (generic faces) and uPlFace (e.g. Seliana's Handler).
    // Both can belong to hunters. Only an active NPC owner may hide them.
    return kind==gameBase+0x3451520 || kind==gameBase+0x34a7868 || sceneFace(kind);
}
std::string_view pathOf(Address resource) {
    if(!resource) return {};
    auto text=reinterpret_cast<const char*>(resource+12);
    auto length=strnlen_s(text,128);
    return length<128 ? std::string_view(text,length) : std::string_view{};
}

// Crowd bodies (npcbs), hunter doubles, props and detached hair/face
// models cannot identify an individual. Require a complete numeric body path.
unsigned sceneNumber(const std::string& body) {
    if(!body.starts_with("npc\\npc") || body.starts_with("npc\\npcbs") || !npcBody(body)) return 0;
    return 100*(body[7]-'0')+10*(body[8]-'0')+(body[9]-'0');
}

// The engine links each reference into the unit's list and clears all three
// words on destruction. Registered slots must keep their address until cleared.
struct UnitRef { Address unit{}, previous{}, next{}; };
void assign(UnitRef& ref, Address value) {
    Address registry=engine<Address(*)()>(0x2229230)();
    engine<void(*)(Address,Address,UnitRef*)>(0x2229160)(registry,value,&ref);
}
struct PartPhysics {
    Address owner{},model{};
    NpcChain chain;
};
struct MountedPart {
    UnitRef ref;
    PartPhysics physics;
    const uint64_t serial=parts::nextSerial();
    ULONGLONG missingSince{};
    parts::Mask lastTarget;
    // Keep submitting the actual mounted asset during a failed or incomplete
    // outfit change. Release the binding with the unit, not with the rule.
    VariantPiece variant;
};
struct Coverage {
    bool dummyHelm{},face{},hair{},checkTorso{};
    bool operator==(const Coverage&) const=default;
};
Coverage coverage(const std::array<PieceLook,5>& looks) {
    Coverage cover;
    cover.dummyHelm=looks[0].placeholder;
    bool torso=false;
    for(const auto& look:looks) {
        cover.face|=look.face;
        cover.hair|=look.hair;
        torso|=look.body;
    }
    cover.checkTorso=looks[1].hairOnly && !torso;
    return cover;
}
// A hub NPC can retain its number and body resource when the game rebuilds
// the skeleton. Bind parent pose, visibility and mounted parts to one rig.
struct NativeRig {
    Address joints{}, map{};
    unsigned count{};
    bool operator==(const NativeRig&) const=default;
    static NativeRig read(Address owner) {
        return {at<Address>(owner,0x4a8),at<Address>(owner,0x4b0),at<unsigned>(owner,0x4a0)};
    }
    bool ready() const {return joints && map && count>0 && count<=1024;}
};
struct Outfit {
    NativeRig rig;
    uint64_t encounter{};
    Address original{}, data{};
    unsigned id{};
    bool scene{};
    // The logical path owns the CTC, CCL and WDP. Only the render model
    // may point at private geometry. Keep engine-registered refs stationary.
    std::vector<std::string> sources,modelPaths;
    std::array<std::unique_ptr<MountedPart>,5> parts;
    std::shared_ptr<NpcPose> fit;
    Coverage cover{};
    size_t count() const {return sources.size();}
    bool full() const {return count()==5;}
    Address unit(size_t i) const {return parts[i]?parts[i]->ref.unit:0;}
    unsigned released{};
    void releaseSlot(size_t i) {
        auto& ref=parts[i]->ref;
        engine<void(*)(Address)>(0x2228f10)(ref.unit);
        assign(ref,0);
        modelPaths[i].clear();
        fit.reset();
        released|=1u<<i;
    }
    bool complete(Address owner,NativeRig currentRig) const {
        if(rig!=currentRig || !currentRig.ready()) return false;
        for(size_t i=0;i<count();i++) {
            if((released&(1u<<i)) && !unit(i))continue;
            if(!unit(i) || !(at<unsigned char>(unit(i),12)&0xe) ||
               at<Address>(unit(i),0x548)!=owner ||
               at<Address>(unit(i),0x2a0)!=parts[i]->physics.model) return false;
        }
        return count()>0;
    }
    void remove() {
        for(auto& p:parts) if(p && p->ref.unit) {
            engine<void(*)(Address)>(0x2228f10)(p->ref.unit);
            assign(p->ref,0);
        }
    }
};
// Match original paths, including legacy private WDP aliases. Release
// each registered child at most once, even across repeated refresh passes.
template<class Release>
bool drainChanged(hot::Cycle& cycle,std::unique_ptr<Outfit>& current,
                  const std::vector<std::string>& sources,ULONGLONG now,Release release){
    if(!cycle.start)return false;
    auto affected=[&](const auto& paths){
        return std::any_of(paths.begin(),paths.end(),[&](const auto& p){return cycle.blocks(p);});
    };
    if(!affected(sources) && (!current || !affected(current->sources)))return false;
    if(current){
        for(size_t i=0;i<current->count();++i){
            if(!current->unit(i) || !cycle.blocks(current->sources[i]))continue;
            release(*current,i);cycle.released(now);
        }
        // Show the original when the entire replacement is detached.
        if(current->released==((1u<<current->count())-1u))current.reset();
    }
    return true;
}
// Stage all changed slots first. On failure the old outfit is still intact,
// including the original registered references and live physics controllers.
template<class Create>
size_t stageParts(Outfit& next,Outfit* before,Create create,unsigned& reused) {
    for(size_t i=0;i<next.count();i++) {
        if(before && before->count()==next.count() && before->sources[i]==next.sources[i] &&
           before->modelPaths[i]==next.modelPaths[i]) continue;
        next.parts[i]=std::make_unique<MountedPart>();
        if(!create(i,*next.parts[i])) return i;
    }
    for(size_t i=0;i<next.count();i++) if(!next.parts[i]) {
        next.parts[i]=std::move(before->parts[i]);
        ++reused;
    }
    return next.count();
}
struct Identity {
    Address original{},data{};
    unsigned id{};
    bool full{};
    Address faceHelm{};
    std::shared_ptr<NpcPose> fit;
    Coverage cover{};
    bool scene{};
    NativeRig rig{};
    bool borrow{};
    bool replacesFace() const {return full && (faceHelm || cover.face);}
    bool replacesHair() const {return full && (faceHelm || cover.hair);}
    bool matches(Address owner) const {
        auto type=at<Address>(owner,0);
        if(scene ? !sceneActor(type) : !actorType(type)) return false;
        if(original!=at<Address>(owner,0x2a0) || rig!=NativeRig::read(owner)) return false;
        if(scene) return data && data==rig.joints;
        return data==at<Address>(owner,0x13c88) && id==at<uint16_t>(owner,0x12608);
    }
    bool operator==(const Identity&) const = default;
};
std::map<Address,std::unique_ptr<Outfit>> outfits;
std::map<Address,Identity> hidden;
std::map<Address,Address> hiddenLenses;
std::map<Address,PartPhysics> partPhysics;
std::shared_mutex drawLock;
constexpr int faceStart=300, faceEnd=512;
struct FacePose {
    std::bitset<faceEnd-faceStart> valid;
    std::array<std::array<float,16>,faceEnd-faceStart> world;
};
std::map<Address,FacePose> facePoses;
std::mutex statusLock;
std::map<std::string,NpcStatus> liveStatus;

// uNpcCombineArmor normally dispatches controllers only for 150..200.
// Change only the temporary comparison operand, before the engine rebuilds
// the joint and steps its own controller in hierarchy order. The joint ID,
// owner skeleton and hunter update path are never modified.
void dispatchPhysics(SafetyHookContext& ctx) {
    int id=static_cast<int>(ctx.rcx);
    if(id<=200 || id>=512 || !at<Address>(ctx.rbx,8)) return;
    Address child=ctx.rdi;
    std::shared_lock lock(drawLock);
    auto it=partPhysics.find(child);
    if(it==partPhysics.end()) return;
    const auto& part=it->second;
    if(!part.chain.accepts(id) || part.model!=at<Address>(child,0x2a0) ||
       part.chain.resource!=at<Address>(child,0x748) || part.owner!=at<Address>(child,0x548)) return;
    auto actor=hidden.find(part.owner);
    if(actor!=hidden.end() && actor->second.matches(part.owner)) ctx.rcx=150;
}

// SPL 0.0.8 can temporarily exhaust nearby allocations. A longer detour
// would cross the range branch, so only accept the original six-byte LEA.
bool nativeNpcPhysics(const uint8_t* entry) {
    constexpr uint8_t gate[]{0x8b,0x8b,0xa0,0,0,0,0x8d,0x81,0x6a,0xff,0xff,0xff,
                             0x83,0xf8,0x32,0x77,0x42,0x48,0x8b,0xcb};
    constexpr uint8_t step[]{0x48,0x8b,0x01,0x4c,0x8b,0xc7,0x48,0x8b,0xd3,0xff,0x50,0x28};
    return !memcmp(entry,gate,sizeof(gate)) && !memcmp(entry+0x42,step,sizeof(step));
}
startup::Result installNpcPhysics() {
    using enum startup::Result;
    auto* entry=reinterpret_cast<uint8_t*>(gameBase+0x1ff713a);
    if(!nativeNpcPhysics(entry))return unavailable;
    auto hook=SafetyHookMid::create(entry+6,dispatchPhysics,SafetyHookMid::StartDisabled);
    if(!hook){
        auto& error=hook.error();
        if(error.type==SafetyHookMid::Error::BAD_INLINE_HOOK &&
           error.inline_hook_error.type==SafetyHookInline::Error::IP_RELATIVE_INSTRUCTION_OUT_OF_RANGE &&
           error.inline_hook_error.ip==entry+15)return noSpace;
        return unavailable;
    }
    const auto& saved=hook->original_bytes();
    if(saved.size()!=6 || !nativeNpcPhysics(entry) || memcmp(saved.data(),entry+6,6))return unavailable;
    physicsHook=std::move(*hook);
    return physicsHook.enable()?enabled:unavailable;
}

#include "HunterFace.inl"
// Hide just the mesh submission. The enclosing model draw still reports
// visibility to the game, which controls the NPC's nameplate and other UI.
using SubmitMeshes=void(*)(Address,Address,Address,Address,Address);
bool hideMesh(Address object) {
    Address kind=at<Address>(object,0);
    bool child=kind==gameBase+0x349fc20;
    bool face=faceType(kind);
    if(face && !sceneFace(kind)){
        auto covers=hunter::coveredPortraits.load();
        if(covers && covers->hides(object,GetTickCount64()))return true;
    }
    if(kind==gameBase+0x3505e98) {
        // Eye reflections are separate uModel units. A resource path alone
        // would hide unrelated NPCs and hunters sharing the same material.
        std::shared_lock lock(drawLock);
        auto it=hiddenLenses.find(object);
        return it!=hiddenLenses.end() && it->second==at<Address>(object,0x2a0);
    } else if(child || face || actorType(kind) || sceneActor(kind)) {
        Address owner=child ? at<Address>(object,0x548) : face ? faceOwner(object,kind) : object;
        std::shared_lock lock(drawLock);
        auto it=hidden.find(owner);
        if(it!=hidden.end() && it->second.matches(owner)) {
            const auto& h=it->second;
            if(face) return h.replacesFace();
            if(!child) return true;
            if(child && h.replacesHair()) {
                auto path=pathOf(at<Address>(object,0x2a0));
                return path.starts_with("pl\\hair\\") || path.find("_hair")!=path.npos;
            }
        }
    }
    return false;
}
void draw(Address object, Address context, Address model, Address materials, Address pass) {
    if(!hideMesh(object) && portrait::route(object,model,materials)) drawHook.original<SubmitMeshes>()(object,context,model,materials,pass);
}
bool facialRig(Address model) {
    auto map=at<Address>(model,0x4b0);
    // Eye, brow, mouth and jaw groups in a hunter's facial rig.
    return map && at<uint8_t>(map,300)!=255 && at<uint8_t>(map,314)!=255 &&
           at<uint8_t>(map,340)!=255 && at<uint8_t>(map,374)!=255;
}
void matchPose(Address object) {
    Address kind=at<Address>(object,0);
    bool source=kind==gameBase+0x3451520 || sceneFace(kind);
    if(!source && kind!=gameBase+0x349fc20) return;
    Address owner=source?faceOwner(object,kind):at<Address>(object,0x548);
    std::unique_lock lock(drawLock);
    auto it=hidden.find(owner);
    if(it==hidden.end()) return;
    if(!it->second.matches(owner)) return;
    auto& h=it->second;
    if(h.fit) {
        auto path=pathOf(at<Address>(object,0x2a0));
        bool hair=!source && !h.replacesHair() && (path.starts_with("pl\\hair\\") || path.find("_hair")!=path.npos);
        if(fitNpcPose(*h.fit,object,source,source?h.replacesFace():h.faceHelm==object,hair)) return;
    }
    if(!h.faceHelm || (!source && h.faceHelm!=object)) return;
    const auto joints=at<Address>(object,0x4a8);
    int count=at<int>(object,0x4a0);
    if(!joints || count<1 || count>1024) return;
    auto& pose=facePoses[owner];
    if(source) pose.valid.reset();
    for(int i=0;i<count;i++) {
        auto joint=joints+0xc0*i;
        int id=at<int>(joint,0xa0);
        if(id<faceStart || id>=faceEnd) continue;
        auto index=id-faceStart;
        auto matrix=reinterpret_cast<void*>(joint+0x20);
        if(source) {
            memcpy(pose.world[index].data(),matrix,64);
            pose.valid.set(index);
        } else if(pose.valid.test(index)) memcpy(matrix,pose.world[index].data(),64);
    }
}
void finishPose(Address model) {
    matchPose(model);
    poseHook.original<void(*)(Address)>()(model);
}
struct Resource {
    Address value;
    Resource(Address manager, size_t type, const std::string& path, const char* extension=nullptr) : value{} {
        Address dti=gameBase+type;
        if(extension) {
            std::error_code ec;
            if(!fs::is_regular_file(nativeRoot/(path+extension),ec) &&
               !engine<bool(*)(const char*,Address)>(0x2108170)(path.c_str(),dti)) return;
        }
        value=method<Address(*)(Address,Address,const char*,unsigned)>(manager,11)(manager,dti,path.c_str(),1);
    }
    ~Resource() { if(value) engine<void(*)(Address)>(0x22174d0)(value); }
};
auto& textureStage(){
    static auto* stage=new textures::Stage<Resource>;
    return *stage;
}
bool stageTextures(const std::string& path){
    return textureStage().defer(nativeRoot,path,hot::revision(path));
}
// Avoid exposing newly requested geometry to every wearer in the same
// frame as its COPY recording. Preload loose models once per render path.
// A published stream is not proof of GPU completion; the asynchronous
// DX12 readback still checks the attached geometry. Never wait on a GPU here.
template<class Ref> struct ModelStage {
    struct Request {
        std::unique_ptr<Ref> ref;
        ULONGLONG began{};
        bool checked{},pending{},hold{};
    };
    std::map<std::string,Request> batch;
    std::set<std::string> mounted;
    unsigned budget{};
    Address manager{};
    void begin(Address resources) {
        if(manager!=resources)batch.clear();
        manager=resources;budget=2;mounted.clear();
        for(auto& [_,entry]:batch)entry.checked=entry.hold=false;
    }
    template<class Ready,class Warming=std::nullptr_t>
    bool defer(const std::vector<std::string>& paths,const std::array<VariantPiece,5>& variants,
               ULONGLONG now,Ready ready,Warming warming=nullptr){
        if(paths.size()!=5)return false;
        bool wait=false;
        // Keep body and arms in separate batches on a full cold load.
        for(unsigned i:{1u,0u,2u,3u,4u}){
            const auto& path=paths[i];
            if(!variants[i].looseModel || mounted.contains(path))continue;
            auto it=batch.find(path);
            if(it==batch.end()){
                if(!budget){wait=true;continue;}
                if constexpr(!std::is_same_v<Warming,std::nullptr_t>)
                    if(warming(i)){wait=true;continue;}
                --budget;
                auto ref=std::make_unique<Ref>(manager,0x51c4330,path,".mod3");
                batch.emplace(path,Request{std::move(ref),now,true,true});
                wait=true;continue;
            }
            auto& r=it->second;
            if(!r.checked){
                // Fall through to normal addPart error handling on failed
                // loads and to native behavior on unsupported renderers.
                r.pending=r.ref->value && now-r.began<650 && !ready(path,r.ref->value);
                r.checked=true;
            }
            wait|=r.pending;
        }
        if(wait)for(const auto& path:paths){
            if(auto it=batch.find(path);it!=batch.end())it->second.hold=true;
        }
        return wait;
    }
    void finish(){
        std::erase_if(batch,[&](auto& item){return !item.second.hold || mounted.contains(item.first);});
    }
};
bool compatible(Address child,Address parent) {
    auto joints=at<Address>(child,0x4a8), map=at<Address>(parent,0x4b0);
    int count=at<int>(child,0x4a0);
    if(!joints || !map || count<=0 || count>1024) return false;
    for(int i=0;i<count;i++) {
        int id=at<int>(joints,0xc0*i+0xa0);
        if(id>=0 && id<150 && at<uint8_t>(map,id)!=0xff) return true;
    }
    return false;
}
void attachPhysics(Address manager, Address child, const std::string& path) {
    Resource chain(manager,0x51c6b80,path,".ctc");
    if(!chain.value) return;
    Address component=child+0x560;
    at<unsigned>(child,0x708)|=0x10000000;
    engine<void(*)(Address,Address,Address)>(0xa8f8e0)(component,child,chain.value);
    Resource collision(manager,0x51c6b48,path,".ccl");
    if(collision.value) {
        engine<void(*)(Address,Address)>(0x2374960)(component,collision.value);
        engine<void(*)(Address,Address)>(0x2374930)(component,child);
    }
    method<void(*)(Address)>(component,5)(component);
    engine<void(*)(Address)>(0x2373f90)(component);
}
bool addPart(Address units,Address resources,Address owner,int line,const std::string& path,const std::string& renderPath,UnitRef& ref) {
    Resource model(resources,0x51c4330,renderPath,".mod3");
    if(!model.value) return false;
    Address child=engine<Address(*)(Address,Address)>(0xa7e980)(units,gameBase+0x502d768);
    if(!child) return false;
    if(!engine<bool(*)(Address,int,Address,uint64_t,bool)>(0x2219070)(units,line,child,0x20000,false)) {
        method<void(*)(Address,unsigned)>(child,0)(child,1);
        return false;
    }
    assign(ref,child);
    if(ref.unit!=child) {engine<void(*)(Address)>(0x2228f10)(child);return false;}
    engine<void(*)(Address,int,Address)>(0x1ff5730)(child,0,owner);
    method<void(*)(Address,Address)>(child,38)(child,model.value);
    if(at<Address>(child,0x2a0)!=model.value || !compatible(child,owner)) return false;
    std::memcpy(reinterpret_cast<void*>(child+0x180),reinterpret_cast<void*>(owner+0x180),12);
    at<float>(child,0x18c)=0;
    engine<void(*)(Address)>(0x1ff6570)(child);
    attachPhysics(resources,child,path);
    at<unsigned>(child,0x2bc)=4;
    at<unsigned char>(child,0x2c9)&=0x7f;
    return true;
}
#include "FaceMounts.inl"
struct Retry {Identity who;std::vector<std::string> sources,paths;ULONGLONG next;};
std::map<Address,Retry> retries;
void describeMount(parts::Batch& batch,Outfit& outfit,Address owner,size_t slot,
                   PieceLook& look,unsigned& hiddenCount,ULONGLONG now){
    auto& unit=*outfit.parts[slot];
    const auto& base=unit.variant;
    if(!base.baseline || !base.geometry || !batch.api || !base.model.empty() ||
       outfit.modelPaths[slot]!=outfit.sources[slot])return;
    const auto& path=outfit.sources[slot];
    auto item=batch.add(owner,unit.ref.unit,unit.physics.model,unit.serial,parts::slotOf(path),
                        parts::Npc,path,base.geometry->stamp,base.baseline);
    if(item && batch.target(*item)){
        unit.missingSince=0;
        look=base.geometry->look(batch.result);
        hiddenCount=unsigned(std::count(batch.result.begin(),batch.result.end(),uint8_t(1)));
        if(unit.lastTarget!=batch.result){
            if(!unit.lastTarget.empty())
                log("WorldDiff V1: NPC target id="+std::to_string(outfit.id)+" serial="+std::to_string(unit.serial)+
                    " part="+std::to_string(item->part)+" hidden="+std::to_string(hiddenCount));
            unit.lastTarget=batch.result;
        }
    }else if(!unit.missingSince || !parts::connected.load())unit.missingSince=now;
    else if(now-unit.missingSince>=2000 && parts::connected.load())parts::reject(path);
}
void submitParts(parts::Batch& batch,ULONGLONG now) {
    hunter::appendParts(batch,now);
    static parts::Continuity continuity;
    auto manager=at<Address>(gameBase,0x50139a0);
    auto local=manager?at<Address>(manager,0x50):0;
    const bool accepted=batch.send();
    const bool ok=continuity.use(bool(batch.api),accepted,local,now);
    if(!local){
        std::lock_guard guard(parts::skipLock);
        parts::skipped.clear();
    }
    if(parts::connected.exchange(ok)!=ok)
        log(ok?"WorldDiff V1: connected":"WorldDiff V1: fallback");
    static std::array<unsigned,3> previous{};
    std::array<unsigned,3> counts{};
    if(ok)for(auto& item:batch.entries)++counts[item.kind-1];
    if(previous!=counts){
        previous=counts;
        log("WorldDiff V1: NPC="+std::to_string(counts[0])+" self="+std::to_string(counts[1])+
            " peer="+std::to_string(counts[2]));
    }
}
// Collect only live equipment, including WDP aliases and single-piece
// legacy rules. Original NPC bodies, face lenses and hair are never targets.
void inspectEquipment(ULONGLONG now) noexcept {
    try {
        mesh::Groups groups;
        mesh::collectHunters(groups);
        for(auto& [owner,item]:outfits) {
            if(!item)continue;
            for(size_t i=0;i<item->count();++i){
                auto child=item->unit(i);
                if(!child || (at<uint8_t>(child,12)&14)==0 || at<Address>(child,0x548)!=owner)continue;
                auto& p=*item->parts[i];
                auto model=at<Address>(child,0x2a0);
                if(!model || model!=p.physics.model)continue;
                auto slot=parts::slotOf(item->sources[i]);
                mesh::Holder h{item->scene?mesh::Kind::Scene:mesh::Kind::Npc,slot,p.serial,
                    owner,child,at<Address>(child,0x4a8),at<Address>(child,0x748)};
                mesh::add(groups,item->modelPaths[i].c_str(),model,h);
            }
        }
        // A same-size MOD3 replacement can change connectivity while the
        // previous geometry is still mounted. Never repair across revisions.
        if(!hot::cycle().dirty.empty())for(auto& [_,g]:groups){
            auto original=variantCompanion(g.path.c_str());
            if(hot::matches(hot::cycle().dirty,original?std::string_view(original):g.path))g.path.clear();
        }
        mesh::watch().tick(gameBase,groups,now);
    }catch(...){/* a missing or changing resource must not block normal outfit updates */}
}
void refresh() {
    auto config=rules.load();
    if(!config || !npcReady) return;
    Address units=at<Address>(gameBase,0x51238c8), resources=at<Address>(gameBase,0x5123a00);
    if(!units || !resources) return;
    unsigned lines=at<unsigned>(units,0x3e38);
    if(lines>64) return;
    parts::Batch submission(parts::connect());
    portrait::Scan portraits;
    std::map<Address,Identity> visibleReplacements;
    std::map<Address,PartPhysics> activePhysics;
    std::map<Address,Address> lensOwners,activeLenses;
    std::map<std::string,NpcStatus> feedback;
    std::set<Address> present;
    std::string previewBody;
    const auto now=GetTickCount64();
    // A readback from a retired resource must not be paired with a
    // post-reload model which happens to have the same address.
    if(hot::cycle().start)mesh::watch().records.clear();
    else inspectEquipment(now);
    static auto* prefetch=new ModelStage<Resource>;
    prefetch->begin(resources);
    // drainChanged skips affected outfits. finish() drops their unused
    // references without restarting unrelated preloads on every drain tick.
    for(const auto& [_,item]:outfits)if(item)
        for(size_t i=0;i<item->count();++i)if(item->unit(i))prefetch->mounted.insert(item->modelPaths[i]);
    for(unsigned line=0;line<lines;line++) {
        Address u=at<Address>(units,0x80+line*0xf8);
        for(int step=0;u && step<4096;step++,u=at<Address>(u,0x30)) {
            auto kind=at<Address>(u,0);
            portraits.observe(u,kind);
            if(faceType(kind)) {
                // Only compare the lens pointer with live units. Never
                // dereference a saved face attachment across a scene unload.
                if(Address lens=faceLens(u,kind)) lensOwners[lens]=faceOwner(u,kind);
                continue;
            }
            if(kind==gameBase+0x3505e98) {
                Address res=at<Address>(u,0x2a0);
                if(pathOf(res).ends_with("_eyelens")) activeLenses.emplace(u,res);
                continue;
            }
            // uNpcCostume belongs to the housekeeper. Report the selection
            // but never cover the native preview or write the saved costume.
            if(kind==gameBase+0x34a03e0 && line==12 && (at<uint8_t>(u,12)&0xe)) {
                auto path=pathOf(at<Address>(u,0x2a0));
                if(handlerIndex(path)>=0) previewBody=path;
                continue;
            }
            const bool scene=sceneActor(kind);
            if((scene ? line!=actorLine || lines<=actorPartLine : !actorType(kind)) ||
               !(at<uint8_t>(u,12)&0xe)) continue;
            Address model=at<Address>(u,0x2a0);
            if(!model) continue;
            std::string body(pathOf(model));
            unsigned number=scene?sceneNumber(body):at<uint16_t>(u,0x12608);
            if(number>999 || !number) continue;
            std::string id="npc"+std::to_string(1000+number).substr(1);
            // No NPC data record on an actor. Its own live skeleton distinguishes
            // instances even when two units use the same model resource.
            Address data=at<Address>(u,scene?0x4a8:0x13c88);
            if(!scene && pathOf(data)!="npc\\"+id+"\\data\\"+id) continue;
            const auto* rule=npcRule(*config,id,body);
            const bool inherited=rule && !config->npcById.contains(id) &&
                !(number==2 && config->splitHandler && config->handlerOutfits.contains(body));
            NpcStatus state;
            state.body=body;
            auto& result=state.text;
            auto report=[&] {
                if(scene) result=L"过场 · "+result;
                auto publish=[&](const std::string& key){
                    auto& row=feedback[key];
                    auto list=std::move(row.instances);
                    row=state;
                    if(!state.instances.empty() && list.size()<48)list.push_back(state.instances.front());
                    row.instances=std::move(list);
                };
                publish(id);
                if(inherited)publish(body);
            };
            if(!rule || rule->base=="-" || rule->base==body) {
                result=L"在场 · 跟随游戏";
                report();
                feedback.try_emplace(body,state);
                continue;
            }
            const auto sources=npcSources(*rule);
            if(sources.size()!=1 && sources.size()!=5) {
                result=L"外观来源不可用，保留原装";
                report();
                continue;
            }
            present.insert(u);
            auto& current=outfits[u];
            Identity identity{model,data,number,sources.size()==5,0,{}};
            identity.scene=scene;
            identity.rig=NativeRig::read(u);
            std::vector<std::string> desired;
            std::array<PieceLook,5> looks{};
            std::array<VariantPiece,5> variants{};
            unsigned masked=0;
            bool pending=false,unmatched=false,readError=false,paused=false;
            for(size_t i=0;i<sources.size();i++) {
                const auto& path=sources[i];
                auto part=npcVariant(path);
                // Until the switch, keep the mask, EVHL and face decision
                // belonging to the mounted model, not the replacement file.
                if(current && current->count()==sources.size() && current->unit(i) &&
                   current->sources[i]==path && hot::matches(hot::cycle().dirty,path))
                    part=current->parts[i]->variant;
                looks[i]=part.look;
                desired.push_back(part.model.empty()?path:part.model);
                if(part.state==VariantState::Matched) state.matched|=1u<<i;
                state.hidden[i]=part.hidden;
                masked+=part.hidden;
                pending|=part.state==VariantState::Loading;
                unmatched|=part.state==VariantState::Mismatch;
                readError|=part.state==VariantState::Error;
                paused|=part.state==VariantState::Paused;
                variants[i]=std::move(part);
            }
            if(current && (current->original!=model || current->data!=data || current->id!=number || current->scene!=scene ||
               !current->complete(u,identity.rig))) {
                current->remove();
                current.reset();
            }
            auto& plan=mesh::recovery();
            bool waiting=false;
            if(plan.active(now)){
                for(size_t i=0;i<desired.size();++i){
                    if(desired[i]!=plan.group.path)continue;
                    waiting=true;
                    if(!current || current->count()!=desired.size() || !current->unit(i) ||
                       current->modelPaths[i]!=desired[i])continue;
                    auto& part=*current->parts[i];
                    if(plan.release(u,part.serial,part.physics.model,parts::slotOf(current->sources[i])))
                        current->releaseSlot(i);
                }
            }
            bool reloading=drainChanged(hot::cycle(),current,sources,now,
                [](Outfit& outfit,size_t i){outfit.releaseSlot(i);});
            if(reloading){waiting=true;retries.erase(u);}
            const bool needLoad=!current || current->sources!=sources || current->modelPaths!=desired;
            bool deferred=false;
            if(!waiting && !pending && needLoad && identity.rig.ready()) {
                auto fail=retries.find(u);
                bool first=fail==retries.end() || fail->second.sources!=sources ||
                           fail->second.who!=identity || fail->second.paths!=desired;
                const bool allowed=first || now>=fail->second.next;
                deferred=allowed && !scene && prefetch->defer(desired,variants,now,[](const auto& path,Address model){
                    mesh::View view;
                    return mesh::identify(gameBase,mesh::Group{path,model,{}},view) ||
                           mesh::published11(gameBase,path,model);
                },[&](size_t i){
                    // A visibility alias can share the original MRL3.
                    return stageTextures(sources[i]);
                });
                if(allowed && !deferred) {
                    auto next=std::make_unique<Outfit>();
                    next->rig=identity.rig;
                    // Current survived the owner, model and rig checks above.
                    next->encounter=current?current->encounter:parts::nextSerial();
                    next->id=number;next->data=data;next->original=model;next->scene=scene;
                    next->sources=sources;next->modelPaths=desired;
                    unsigned reused=0;
                    auto part=stageParts(*next,current.get(),[&](size_t i,MountedPart& slot) {
                        if(!addPart(units,resources,u,scene?actorPartLine:16,sources[i],desired[i],slot.ref)) return false;
                        auto child=slot.ref.unit;
                        slot.physics={u,at<Address>(child,0x2a0),readNpcChain(child)};
                        return true;
                    },reused);
                    if(part==next->count()) {
                        std::vector<Address> unitsToFit;
                        for(size_t i=0;i<part;i++) unitsToFit.push_back(next->unit(i));
                        // The active torso defines proportions, even when it
                        // comes from another series than the original base.
                        next->fit=buildNpcPose(u,unitsToFit,next->full()?1:0);
                        if(current) current->remove();
                        current=std::move(next);
                        retries.erase(u);
                        npcLoads++;
                        std::string detail;
                        if(identity.full) for(size_t i=0;i<5;i++) {
                            if(!rule->overrides[i].empty()) detail+=" "+std::string(partKeys[i])+"="+rule->overrides[i];
                        }
                        log((scene?"NPC scene applied ":"NPC applied ")+id+" "+rule->base+detail+" parts="+std::to_string(part)+
                            " reused="+std::to_string(reused)+(current->fit?" pose=outfit":" pose=native")+
                            " wdp_parts="+std::to_string(std::bitset<5>(state.matched).count())+
                            " hidden="+std::to_string(masked)+" original="+body);
                    } else {
                        next->remove();
                        if(first) log((scene?"NPC scene could not bind ":"NPC could not bind ")+id+" part="+std::to_string(part)+" "+sources[part]);
                        if(current && current->released){current->remove();current.reset();}
                        retries[u]={identity,sources,desired,now+5000};
                    }
                }
            } else if(!needLoad) retries.erase(u);
            if(current) {
                identity.full=current->full();
                identity.fit=current->fit;
                // Retain the old visibility decisions while a new slot is loading
                // or when it failed. Face and hair can come from different slots.
                const bool settled=!pending && current->modelPaths==desired && current->sources==sources;
                for(size_t i=0;i<current->count();i++){
                    if(current->released&(1u<<i))continue;
                    if(settled)current->parts[i]->variant=std::move(variants[i]);
                    describeMount(submission,*current,u,i,looks[i],state.hidden[i],now);
                }
                if(settled)current->cover=current->full()?coverage(looks):Coverage{};
                identity.cover=current->cover;
                const auto head=current->parts[0]->variant.head;
                if(identity.full){
                    identity.cover.face|=head.hideFace;
                    identity.cover.hair|=head.hideHair;
                }
                if(identity.full && !identity.cover.dummyHelm && current->unit(0) && facialRig(current->unit(0)))
                    identity.faceHelm=current->unit(0);
                identity.borrow=!scene && !head.keepNative && !current->released && npcUsesHunterFace(*config,id,body);
                visibleReplacements.emplace(u,identity);
                for(size_t i=0;i<current->count();i++) {
                    if(current->released&(1u<<i))continue;
                    const auto& physics=current->parts[i]->physics;
                    if(physics.chain.resource) activePhysics.emplace(current->unit(i),physics);
                }
                state.applied=!pending && current->modelPaths==desired && current->sources==sources;
                if(state.applied) {
                    if(panelShown.load(std::memory_order_relaxed)){
                        auto& who=state.instances.emplace_back();
                        who.actor=u;who.npc=number;who.body=body;who.scene=scene;who.generation=current->encounter;
                        for(size_t n=0;n<current->count();n++){
                            auto i=parts::slotOf(current->sources[n]);
                            if(i>=5)continue;
                            const auto& part=*current->parts[n];
                            if(state.matched&(1u<<n))who.matched|=1u<<i;
                            if(variants[n].state==VariantState::Mismatch)who.invalid|=1u<<i;
                            if(variants[n].state==VariantState::Unlisted)who.unlisted|=1u<<i;
                            who.pieces[i]={current->unit(n),part.physics.model,current->sources[n],part.physics.chain.resource!=0};
                        }
                    }
                    result=current->fit?L"已应用 · 外观骨架比例":L"已应用 · 原生骨架绑定";
                    if(state.matched) result+=L" · 差分 "+std::to_wstring(std::bitset<5>(state.matched).count())+L" 件";
                    if(unmatched) result+=L" · 预设不匹配";
                    if(readError) result+=L" · 预设读取失败";
                    if(paused) result+=L" · 差分已暂停";
                    if(inherited) result+=L" · 继承模型规则";
                    if(current->cover.checkTorso)
                        result=L"身体件主要是头发，若缺少躯干，请检查同系列腕部。";
                } else if(pending) result=L"正在读取部件差分…";
                else result=L"部件未就绪，暂时保留上次搭配";
            } else if(pending) result=L"正在读取部件差分…";
            else result=retries.contains(u)?L"部件或骨架不可用，保留原装":L"在场 · 等待骨架就绪";
            if(deferred)result=L"正在准备外观模型…";
            if(waiting)result=reloading?L"正在重新加载外观…":L"正在重新载入异常部件…";
            report();
        }
    }
    portraits.finish(units,resources,lines,*config,visibleReplacements,activePhysics);
    prefetch->finish();
    if(!previewBody.empty() && !feedback.contains("npc002"))
        feedback["npc002"]={previewBody,L"管家试衣保留原装",0,{},false,true};
    std::erase_if(activeLenses,[&](const auto& entry) {
        auto lens=lensOwners.find(entry.first);
        if(lens==lensOwners.end()) return true;
        auto it=visibleReplacements.find(lens->second);
        return it==visibleReplacements.end() || !it->second.replacesFace();
    });
    {
        std::unique_lock lock(drawLock);
        std::erase_if(facePoses,[&](const auto& entry) {
            auto before=hidden.find(entry.first),after=visibleReplacements.find(entry.first);
            return before==hidden.end() || after==visibleReplacements.end() || before->second!=after->second;
        });
        portrait::active.swap(portraits.next);
        hidden.swap(visibleReplacements);
        hiddenLenses.swap(activeLenses);
        partPhysics.swap(activePhysics);
    }
    portraits.discard();
    std::erase_if(outfits,[&](const auto& entry){
        if(present.contains(entry.first)) return false;
        if(entry.second) entry.second->remove();
        return true;
    });
    submitParts(submission,now);
    std::erase_if(retries,[&](const auto& entry){return !present.contains(entry.first);});
    {std::lock_guard lock(statusLock);liveStatus.swap(feedback);}
}
// Steam 421810. Leave the whole sMhMain::move entry (including the two
// early calls) and its vtable slot to other loaders and MHW-DLSS4. Its
// frame-start lookup needs the first 45 bytes even when we load first.
// The next load is on the common path before the first branch. The mid
// hook saves registers and the flags of the preceding comparison.
constexpr size_t frameUpdate = 0x1af2b60;
constexpr size_t framePoint = 0x2d;
bool supportsFramePoint(const uint8_t* update) {
    constexpr uint8_t before[]{
        0x48,0x8b,0x8b,0x88,0xf8,0x0a,0,0x48,0x8b,0x01,0xff,0x50,0x48,
        0x83,0xbb,0xcc,0,0,0,0x01
    };
    constexpr uint8_t atPoint[]{
        0x48,0x8b,0x8b,0x80,0xf8,0x0a,0,0x48,0x8b,0x01,0x48,0x8b,0x50,0x30,0x0f,0x86
    };
    return !memcmp(update+framePoint-sizeof(before),before,sizeof(before)) &&
           !memcmp(update+framePoint,atPoint,sizeof(atPoint));
}
void updateFrame() {
    static ULONGLONG next{};
    auto now=GetTickCount64();
    textureStage().begin(at<Address>(gameBase,0x5123a00),now,[]{return textures::allowance11(gameBase);});
    updateLoadedPeers(stageTextures);
    portrait::pruneEyes();
    if(npcVariantsChanged() || now>=next || hot::cycle().npcWake) {
        hot::cycle().npcWake=false;
        next=now+(parts::connected.load()?90:150);
        const auto before=textureStage().calls;
        refresh();
        if(textureStage().calls!=before)next=now+25;
    }
}
void onFrame(SafetyHookContext&) { updateFrame(); }
void __cdecl onAsteraFrame(uint64_t index) noexcept {
    if(!npcReady.load())return;
    try {
        static bool reported{};
        if(!reported){
            reported=true;
            log("Astera al.frame BEGIN active index="+std::to_string(index));
        }
        updateFrame();
    } catch(...) {
        // Exceptions cannot cross the AL C boundary.
        static bool warned{};
        if(!warned){warned=true;try { log("Astera frame update failed"); }catch(...){}}
    }
}
}
NpcStatus npcStatus(const std::string& key) {
    if(!npcReady) return {{},L"当前版本的 NPC 装配入口未就绪"};
    std::lock_guard lock(statusLock);
    auto it=liveStatus.find(key);
    return it==liveStatus.end()?NpcStatus{{},L"目标进场后自动应用"}:it->second;
}
std::wstring npcResult(const std::string& key) {return npcStatus(key).text;}
bool installNpcRuntime(uintptr_t base) {
    gameBase=base;
    HMODULE relay=GetModuleHandleW(astera::moduleName);
    auto bindFrame=relay?reinterpret_cast<astera::Bind>(GetProcAddress(relay,astera::bindName)):nullptr;
    const auto clock=astera::choose(GetModuleHandleW(L"AsteraLoader.dll")!=nullptr,
        GetModuleHandleW(L"mhw_dlss.dll")!=nullptr,relay!=nullptr,bindFrame!=nullptr);
    if(clock==astera::Clock::unavailable){
        log("Astera frame service missing: install AsteraLoader/plugins/world_makeover_frame/world_makeover_frame.dll");
        return false;
    }
    auto bytes=[](size_t offset,std::initializer_list<uint8_t> expected) {
        return !memcmp(reinterpret_cast<void*>(gameBase+offset),expected.begin(),expected.size());
    };
    if(!bytes(0x222e630,{0x4c,0x89,0x4c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18}) ||
       !bytes(0x22378d0,{0x48,0x81,0xec,0xf8,0,0,0}) ||
       (clock==astera::Clock::native && !supportsFramePoint(reinterpret_cast<const uint8_t*>(base+frameUpdate))) ||
       !bytes(0x1f90211,{0x41,0xb9,0,0,2,0})) return false;
    auto drawResult=SafetyHookInline::create(reinterpret_cast<void*>(base+0x222e630),reinterpret_cast<void*>(draw),SafetyHookInline::StartDisabled);
    // The full Main:Update body belongs to AL and its clients, including
    // MHW DLSS 0.40 during late Reflex install and shutdown verification.
    if(clock==astera::Clock::native){
        auto result=SafetyHookMid::create(reinterpret_cast<void*>(base+frameUpdate+framePoint),
                                          onFrame,SafetyHookMid::StartDisabled);
        if(!result)return false;
        frameHook=std::move(*result);
    }
    auto poseResult=SafetyHookInline::create(reinterpret_cast<void*>(base+0x22378d0),reinterpret_cast<void*>(finishPose),SafetyHookInline::StartDisabled);
    if(!drawResult || !poseResult) return false;
    drawHook=std::move(*drawResult);
    poseHook=std::move(*poseResult);
    if(!drawHook.enable()) return false;
    if(!poseHook.enable()) { (void)drawHook.disable(); return false; }
    if(clock==astera::Clock::astera ? !bindFrame(onAsteraFrame) : !frameHook.enable()) {
        (void)poseHook.disable(); (void)drawHook.disable();
        log("Frame registration failed; Main:Update left untouched");
        return false;
    }
    log(clock==astera::Clock::astera ? "Frame update via Astera al.frame; Main:Update untouched" :
        "Frame update enabled after main entry");
    // Optional and version-checked. An incompatible physics patch must not
    // disable normal equipment, face suppression or built-in CTC updates.
    startup::physics.begin(installNpcPhysics,GetTickCount64());
    log(portrait::install()?"Hunter face enabled":"Hunter face unavailable; preserving native appearance");
    log(portrait::evaluationHook?"EffectiveFace V1 active":"EffectiveFace V1 unavailable");
    return true;
}
}
