#pragma once
#include "ShapeCatalog.h"
#include "../third_party/WorldShapeKeys.h"
#include <algorithm>

namespace wm::wardrobe {
enum class LinkState { Absent, Old, Waiting, Missing, Disabled, Conflict, NoFace, Ready };
struct Reading {
    Subject subject;
    LinkState state=LinkState::Waiting;
    std::wstring preset;
    unsigned controlled{},manual{},other{},blending{},faceMissing{};
    std::array<unsigned,6> keys{};
    bool faceSupported{};
    bool operator==(const Reading&) const=default;
};
inline bool sameActor(const Subject& who,const WSK_Actor& a){
    if(!who.actor || who.actor!=a.actor || !a.target.id || !a.target.revision)return false;
    if(who.npc)return a.npc==who.npc && a.kind==unsigned(who.scene?WSK_CINEMATIC:WSK_NPC);
    if(!who.remote)return a.kind==unsigned(who.preview?WSK_PREVIEW:WSK_LOCAL);
    return a.kind==WSK_PEER && a.slot<16 && who.seat==int(a.slot) && who.record &&
           a.record==who.record && a.token==who.token;
}
inline bool samePath(const std::string& path,const char (&raw)[256]){
    if(path.empty() || path.size()>=sizeof(raw) || raw[path.size()])return false;
    for(size_t i=0;i<path.size();++i){
        auto c=raw[i];
        if(c=='/')c='\\';
        if(c>='A'&&c<='Z')c+=32;
        if(c!=path[i])return false;
    }
    return true;
}
template<size_t N>inline std::string apiString(const char (&v)[N]){
    auto count=strnlen_s(v,N);
    return count<N?std::string(v,count):std::string{};
}
inline bool readable(const WSK_API& a){
    constexpr unsigned features=WSK_PER_ACTOR|WSK_INSPECT|WSK_LEASES;
    return a.abi==WSK_ABI && a.size>=sizeof(WSK_API) && (a.features&features)==features &&
        a.keySize==sizeof(WSK_Key) && a.actorSize==sizeof(WSK_Actor) && a.targetSize==sizeof(WSK_Target) &&
        a.claimSize==sizeof(WSK_Claim) && a.actors && a.keys && a.claims && a.revision;
}
template<class T,class F>bool inspectList(std::vector<T>& v,int limit,F fn){
    const int count=fn(nullptr,0u);
    if(count<0 || count>limit)return false;
    v.resize(count);
    return fn(v.data(),unsigned(count))==count;
}
// ABI 1.0 extensions. Never infer face input from a non-null face address.
inline constexpr unsigned equipmentFeature=WSK_NPC_EQUIPMENT,noFaceFlag=WSK_NO_FACE_INPUT,equipmentFlag=WSK_EQUIPMENT;
// WSK_INDEPENDENT_FACE from ShapeKeySystem-World 05572ab, ABI 1.0.
// Keep the original SDK layout. Older runtimes do not publish slot 5.
inline constexpr unsigned independentFaceFeature=1u<<8;
inline void inspect(const WSK_API& a,Reading& out){
    if(!readable(a)){out.state=LinkState::Old;return;}
    out.faceSupported=(a.features&independentFaceFeature)!=0;
    const auto revision=a.revision();
    std::vector<WSK_Actor> actors;
    if(!revision || !inspectList(actors,256,a.actors))return;
    const WSK_Actor* actor=nullptr;
    for(auto& r:actors)if(sameActor(out.subject,r)){
        if(actor){out.state=LinkState::Conflict;return;}
        actor=&r;
    }
    if(!actor){out.state=LinkState::Missing;return;}
    if(actor->status==WSK_DISABLED){out.state=LinkState::Disabled;return;}
    if(actor->status==WSK_CONFLICT){out.state=LinkState::Conflict;return;}
    if(actor->status==WSK_UNAVAILABLE && out.subject.npc){out.state=LinkState::NoFace;return;}
    if(actor->status!=WSK_OK && actor->status!=WSK_PARTIAL)return;
    std::vector<WSK_Key> keys;std::vector<WSK_Claim> claims;
    const auto target=actor->target;
    if(!inspectList(keys,32768,[&](WSK_Key* p,unsigned n){return a.keys(target,p,n);}) ||
       keys.size()!=actor->keyCount ||
       !inspectList(claims,8192,[&](WSK_Claim* p,unsigned n){return a.claims(target,p,n);}) ||
       a.revision()!=revision)return;
    std::set<unsigned> direct;
    bool group=false;
    for(auto& c:claims)if(c.remainingMs && c.status==WSK_OK && apiString(c.owner)=="WorldDiff"){
        if(c.op==WSK_VALUE)direct.insert(c.key);
        if(c.op==WSK_PRESET || c.op==WSK_GROUP)group=true;
    }
    bool matched=false;
    for(size_t n=0;n<keys.size();++n){
        auto& k=keys[n];
        if(k.id!=n+1 || k.part>=out.keys.size() || !k.attachment || !k.model || k.flags&WSK_SEPARATOR)continue;
        const bool face=k.part==5;
        if(face && (!out.faceSupported || out.subject.npc || (k.flags&WSK_NO_FACE_INPUT) ||
           (actor->face && actor->face!=k.attachment) || !hunter::faceModel(out.subject.face.path)))continue;
        auto& p=face?out.subject.face:out.subject.pieces[k.part];
        if(k.attachment!=p.unit || k.model!=p.model || !samePath(p.path,k.path))continue;
        matched=true;
        if((a.features&equipmentFeature) && (k.flags&noFaceFlag)){
            out.faceMissing=1;
            if(!(k.flags&equipmentFlag))continue;
        }
        if(k.status!=WSK_OK && k.status!=WSK_PARTIAL)continue;
        ++out.keys[k.part];
        const unsigned bit=1u<<k.part;
        auto owner=apiString(k.owner);
        if(k.flags&WSK_MANUAL)out.manual|=bit;
        if(k.flags&WSK_BLENDING)out.blending|=bit;
        if(owner=="WorldDiff" && (direct.contains(k.id)||group))out.controlled|=bit;
        else if(!owner.empty() && owner!="WorldDiff")out.other|=bit;
    }
    if(!matched)return;
    if(std::none_of(out.keys.begin(),out.keys.end(),[](unsigned n){return n>0;})){
        if(out.faceMissing)out.state=LinkState::NoFace;
        return;
    }
    const auto name=apiString(actor->preset);
    wchar_t label[64]{};
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.c_str(),-1,label,64)>0)out.preset=label;
    out.state=LinkState::Ready;
}
struct LinkService {
    std::atomic<std::shared_ptr<const Subject>> request;
    std::atomic<std::shared_ptr<const Reading>> result;
    ULONGLONG due{};
    struct Module {
        HMODULE handle{};
        ~Module(){if(handle)FreeLibrary(handle);}
    };
    void poll(ULONGLONG now,bool shown){
        auto subject=request.load();
        if(!shown || !subject || !subject->actor){result.store({});due=0;return;}
        auto prior=result.load();
        if(now<due && prior && prior->subject==*subject)return;
        due=now+350;
        auto next=std::make_shared<Reading>();next->subject=*subject;
        try{
            Module m;
            if(!GetModuleHandleExW(0,L"WorldShapeKeys.dll",&m.handle))next->state=LinkState::Absent;
            else{
                auto raw=GetProcAddress(m.handle,WSK_EXPORT_NAME);WSK_GetAPI fn{};
                static_assert(sizeof(fn)==sizeof(raw));std::memcpy(&fn,&raw,sizeof(fn));
                auto api=fn?fn(WSK_ABI,sizeof(WSK_API)):nullptr;
                if(api)inspect(*api,*next);
                else next->state=LinkState::Old;
            }
        }catch(...){result.store({});return;}
        if(request.load()==subject && (!prior || *prior!=*next))result.store(std::move(next));
    }
};
}
