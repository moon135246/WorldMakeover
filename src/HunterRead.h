#pragma once
#include "HunterRoster.h"
#include "HunterCostume.h"
#include <cstring>

// All addresses in this file are for the checked Steam 421810 executable.
// These are short-lived frame observations. Never dereference a pointer
// stored in a prior view to perform an equip or recover an old appearance.
namespace wm::hunter {
using Addr=uintptr_t;
template<class T> inline T get(Addr p,size_t off=0) {
    return *reinterpret_cast<const volatile T*>(p+off);
}
inline int stageId(Addr game) {
    __try {
        auto root=get<Addr>(game,0x500cda0);
        auto data=root?get<Addr>(root,0x80):0;
        auto map=data?get<Addr>(data,0xeec0):0;
        return map?get<unsigned short>(map,0x118):-1;
    } __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
inline SceneKind stageKind(int id) {
    if(id==302 || id==306)return SceneKind::Gathering;
    if((id>=101 && id<=109) || (id>=201 && id<=203))return SceneKind::Quest;
    switch(id){
    case 403:case 405:case 406:case 409:case 411:case 412:case 413:case 415:case 416:case 417:
        return SceneKind::Quest;
    default:return SceneKind::Unknown;
    }
}
// The title UI keeps the last avatar alive while no save is selected.
// Use the exact live registration, never a fixed GUI index or a cached actor alone.
struct SaveWindow {
    Addr gui{},table{},window{};
    unsigned index{};
    bool operator==(const SaveWindow&) const=default;
};
struct Scene {
    Addr base{},manager{},roster{},local{};
    SaveWindow selection{};
    bool preview() const {return selection.window!=0;}
    bool operator==(const Scene&) const=default;
};
struct Owner {
    Scene scene;
    Addr record{},actor{},token{},ctrl{},work{},gear{};
    bool local() const {return actor==scene.local;}
    bool operator==(const Owner&) const=default;
};
// MHWI-HelmFace leaves the equipment ID in slot 0 but attaches the
// helmet model to the hunter's facial unit. Keep both ends of that pair.
struct HelmMount {
    Addr stub{},model{},rig{},type{};
    bool operator==(const HelmMount&) const=default;
};
struct Part {
    Addr unit{},resource{},rows{},pose{},chain{};
    unsigned count{},joints{};
    int id{-1},equip{-1},layer{-1};
    char path[72]{};
    bool ready{};
    HelmMount helm{};
    int metadata() const {
        return layer==-1?equip:layer;
    }
    bool sameMount(const Part& o) const {
        // The facial animation can swap pose buffers on every tick. Only
        // relax this across polls, never when rechecking a particular read.
        return unit==o.unit && resource==o.resource && rows==o.rows && count==o.count &&
            helm==o.helm && (helm.stub || pose==o.pose) && joints==o.joints &&
            chain==o.chain && id==o.id && !std::strcmp(path,o.path);
    }
    bool sameResource(const Part& o) const {return pose==o.pose && sameMount(o);}
};
enum class Presence { Unknown, Empty, Present };
struct Observation {
    Owner owner{};
    Part parts[5]{};
    Presence presence{};
    bool busy{};
    unsigned mask{};
};
// Called inside the guarded scene reads below. Both the title selector
// and its displayed hunter are required. Empty save rows keep the window.
// The GUI registry may contain retired entries. Copy only the header so
// one unreadable candidate cannot abort enumeration or fault in a renderer.
inline bool previewHeader(Addr object,Addr type,unsigned mask) {
    struct Header {Addr vtable;unsigned reserved[3],flags;};
    static_assert(offsetof(Header,flags)==0x14);
    Header h{};SIZE_T read{};
    return object>=0x10000 &&
           ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(object),&h,sizeof(h),&read) &&
           read==sizeof(h) && h.vtable==type && (h.flags&mask)==mask;
}
inline bool visibleSelector(Addr base,Addr window) {
    return previewHeader(window,base+0x3487740,0x10);
}
inline bool selectionCurrent(const Scene& s) {
    auto& w=s.selection;
    if((s.manager && get<Addr>(s.manager,0x50)) ||
       get<Addr>(s.base,0x51c4640)!=w.gui || get<Addr>(w.gui,0x278)!=w.table)return false;
    auto count=get<unsigned>(w.gui,0x268),capacity=get<unsigned>(w.gui,0x26c);
    return w.index<count && count<=capacity && capacity<=4096 &&
           get<Addr>(w.table,8*w.index)==w.window && visibleSelector(s.base,w.window) &&
           get<Addr>(s.roster,0x58)==s.local;
}
inline bool sceneCurrent(const Scene& s) {
    __try {
        // The selector and the roster can outlive the avatar. Validate the
        // live owner before touching a cached actor, including during a mesh scan.
        if(!s.base || !s.roster || !s.local || get<Addr>(s.base,0x50139a0)!=s.manager ||
           get<Addr>(s.base,0x500eca0)!=s.roster || get<Addr>(s.roster)!=s.base+0x33fe5b0)return false;
        if(s.preview())return selectionCurrent(s) && previewHeader(s.local,s.base+0x34a6d18,0x12);
        return s.manager && get<Addr>(s.manager,0x50)==s.local && get<Addr>(s.local)==s.base+0x34a6d18;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
// Only the outfit scheduler opts into the preview. A save avatar must
// never become a donor for NPC faces, nor a source of remote player rules.
inline Presence readScene(Addr game,Scene* s,bool allowPreview=false) {
    __try {
        *s={};s->base=game;
        s->manager=get<Addr>(game,0x50139a0);s->roster=get<Addr>(game,0x500eca0);
        if(!s->roster)return Presence::Empty;
        s->local=s->manager?get<Addr>(s->manager,0x50):0;
        if(s->local)return sceneCurrent(*s)?Presence::Present:Presence::Unknown;
        if(!allowPreview || get<Addr>(s->roster)!=game+0x33fe5b0)return Presence::Empty;
        auto avatar=get<Addr>(s->roster,0x58);
        if(!avatar)return Presence::Empty;
        auto gui=get<Addr>(game,0x51c4640);
        if(!gui)return Presence::Empty;
        auto table=get<Addr>(gui,0x278);
        auto count=get<unsigned>(gui,0x268),capacity=get<unsigned>(gui,0x26c);
        if(!table || !count || count>capacity || capacity>4096)return Presence::Empty;
        for(unsigned i=0;i<count;i++){
            auto window=get<Addr>(table,i*8);
            if(!visibleSelector(game,window))continue;
            Scene candidate=*s;
            candidate.local=avatar;candidate.selection={gui,table,window,i};
            if(!sceneCurrent(candidate))return Presence::Empty;
            *s=candidate;
            return Presence::Present;
        }
        return Presence::Empty;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return Presence::Unknown;}
}
inline bool ownerCurrent(const Owner& o) {
    __try {
        if(o.scene.preview() && (!o.local() || o.record!=o.scene.roster+0x40))return false;
        return sceneCurrent(o.scene) && get<Addr>(o.record)==o.scene.base+0x33fe588 &&
            get<Addr>(o.record,0x18)==o.actor && get<Addr>(o.record,8)==o.token &&
            get<Addr>(o.actor)==o.scene.base+0x34a6d18 &&
            get<Addr>(o.actor,0x126c8)==o.ctrl && get<Addr>(o.ctrl,0x60)==o.actor &&
            get<Addr>(o.actor,0x12610)==o.work && get<Addr>(o.work,8)==o.actor &&
            get<Addr>(o.actor,0xc928)==o.gear && get<Addr>(o.gear)==o.actor;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
inline bool readPath(Addr model,char* out,size_t size) {
    for(size_t p=0;p<size-1;p++) {
        char ch=get<char>(model,12+p);
        if(!ch){
            out[p]=0;
            if(p>=5 && !std::strcmp(out+p-5,".mod3"))out[p-5]=0;
            return true;
        }
        if(ch<' ' || ch>126)return false;
        out[p]=ch=='/'?'\\':(ch>='A' && ch<='Z'?char(ch+32):ch);
    }
    return false;
}
inline constexpr char emptyHelm[]=R"(pl\helmface\empty_helm)";
// HelmFace can retire either model before the slots have been cleared.
// Copy the 421810 model header without faulting the calling thread. Never
// follow any pointer from this copy until the live pair has been rechecked.
struct HelmHeader {
    alignas(Addr) unsigned char data[0xd4];
    Addr base() const {return reinterpret_cast<Addr>(data);}
    bool load(Addr model) {
        SIZE_T read{};
        return model>=0x10000 &&
            ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(model),data,sizeof(data),&read) &&
            read==sizeof(data);
    }
};
// The preview and remote hunters also have a controller face slot. Copy its
// identity only. Neither the UI nor the SDK worker follows a game pointer.
inline bool faceHeader(const Owner& o,Addr& unit,Addr& model,char (&path)[72]){
    __try {
        if(!o.ctrl || !ownerCurrent(o))return false;
        unit=get<Addr>(o.ctrl,0x3f0);
        if(!unit)return false;
        auto type=get<Addr>(unit);
        if((type!=o.scene.base+0x3451520 && type!=o.scene.base+0x34a7868) ||
           get<Addr>(unit,0x998)!=o.actor || !(get<unsigned char>(unit,12)&14) ||
           !get<Addr>(unit,0x4a8))return false;
        model=get<Addr>(unit,0x2a0);
        auto count=get<unsigned>(unit,0x4a0);
        HelmHeader header;
        return count && count<=1024 && header.load(model) && get<Addr>(header.base(),0xa8) &&
            count==get<unsigned>(header.base(),0xb0) && readPath(header.base(),path,sizeof(path)) &&
            ownerCurrent(o) && get<Addr>(o.ctrl,0x3f0)==unit && get<Addr>(unit,0x2a0)==model &&
            get<Addr>(unit)==type && get<Addr>(unit,0x998)==o.actor;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline LivePiece independentFace(const Owner& o){
    Addr unit{},model{};char path[72]{};
    if(faceHeader(o,unit,model,path) && faceModel(path))return {unit,model,path,false};
    return {};
}
inline bool helmLinked(const Owner& o,const Part& p) {
    const auto& h=p.helm;
    return get<Addr>(o.actor,0x126c8)==o.ctrl && get<Addr>(o.ctrl,0x60)==o.actor &&
        get<Addr>(o.ctrl,0x70)==h.stub && get<Addr>(o.ctrl,0x3f0)==p.unit &&
        get<Addr>(h.stub,0x2a0)==h.model && (get<unsigned char>(h.stub,12)&14) &&
        get<Addr>(p.unit,0x2a0)==p.resource && get<Addr>(p.unit)==h.type && get<Addr>(p.unit,0x998)==o.actor;
}
inline bool helmCurrent(const Owner& o,const Part& p) {
    const auto& h=p.helm;
    char placeholder[72]{},path[72]{};
    HelmHeader stub,real;
    return h.stub!=p.unit && h.model!=p.resource && h.rig && p.pose && p.joints && p.joints<=1024 &&
        (h.type==o.scene.base+0x3451520 || h.type==o.scene.base+0x34a7868) &&
        helmLinked(o,p) && stub.load(h.model) && real.load(p.resource) &&
        get<Addr>(real.base(),0xa8)==h.rig && get<unsigned>(real.base(),0xb0)==p.joints &&
        get<Addr>(real.base(),0xc8)==p.rows && get<unsigned>(real.base(),0xd0)==p.count &&
        readPath(stub.base(),placeholder,sizeof(placeholder)) && !std::strcmp(placeholder,emptyHelm) &&
        readPath(real.base(),path,sizeof(path)) && !std::strcmp(path,p.path) &&
        matchesPiece(armorId(0,p.id),0,path) && helmLinked(o,p);
}
inline bool partCurrent(const Owner& o,int i,const Part& p) {
    __try {
        if(!p.unit || !p.resource)return false;
        if(p.helm.stub){
            if(i!=0 || !helmCurrent(o,p))return false;
        }else if(get<Addr>(o.ctrl,0x70+i*0x80)!=p.unit || get<Addr>(p.unit,0x748)!=p.chain)return false;
        return (get<unsigned char>(p.unit,12)&14) &&
            get<int>(o.ctrl,0x88+i*0x80)==p.id && get<Addr>(p.unit,0x2a0)==p.resource &&
            get<Addr>(p.unit,0x4a8)==p.pose && get<unsigned>(p.unit,0x4a0)==p.joints &&
            (p.helm.stub || (get<Addr>(p.resource,0xc8)==p.rows && get<unsigned>(p.resource,0xd0)==p.count)) &&
            get<int>(o.work,0xcc+i*4)==p.equip && get<int>(o.work,0xe4+i*4)==p.layer;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
inline bool readPart(const Owner& o,int i,Part* p,bool helmFace) {
    __try {
        p->equip=get<int>(o.work,0xcc+i*4);p->layer=get<int>(o.work,0xe4+i*4);
        p->id=get<int>(o.ctrl,0x88+i*0x80);
        p->unit=get<Addr>(o.ctrl,0x70+i*0x80);
        if(!p->unit || !(get<unsigned char>(p->unit,12)&14))return false;
        p->resource=get<Addr>(p->unit,0x2a0);
        if(!p->resource)return false;
        HelmHeader head;
        Addr header=p->resource;
        if(!i && helmFace) {
            if(!head.load(p->resource))return false;
            header=head.base();
        }
        char stem[72]{};
        if(!i && helmFace && readPath(header,stem,sizeof(stem)) && !std::strcmp(stem,emptyHelm)){
            auto& h=p->helm;
            h.stub=p->unit;h.model=p->resource;
            p->unit=get<Addr>(o.ctrl,0x3f0);
            if(!p->unit || p->unit==h.stub || !(get<unsigned char>(p->unit,12)&14))return false;
            h.type=get<Addr>(p->unit);
            p->resource=get<Addr>(p->unit,0x2a0);
            if(!head.load(p->resource))return false;
            h.rig=get<Addr>(head.base(),0xa8);
        }
        // Some pieces have no independent runtime CTC. Keep its identity
        // when present, never use a pose buffer by itself as an owner key.
        p->pose=get<Addr>(p->unit,0x4a8);p->joints=get<unsigned>(p->unit,0x4a0);
        p->chain=p->helm.stub?0:get<Addr>(p->unit,0x748);
        if(p->joints>65535 || (p->joints && !p->pose))return false;
        p->rows=get<Addr>(header,0xc8);p->count=get<unsigned>(header,0xd0);
        if(!p->rows || !p->count || p->count>65535 || !readPath(header,p->path,sizeof(p->path)))return false;
        p->ready=matchesPiece(armorId(i,p->id),i,p->path) && partCurrent(o,i,*p);
        return p->ready;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
inline bool workBusy(const Owner& o) {
    __try {return get<unsigned char>(o.work,0x2a0)!=0 || (o.local() && get<unsigned>(o.work,0x10)!=0);}
    __except(EXCEPTION_EXECUTE_HANDLER) {return true;}
}
inline Presence readOwner(const Scene& s,int slot,Owner* out) {
    __try {
        if(s.preview() && slot!=0)return Presence::Empty;
        auto& o=*out;
        o.scene=s;o.record=s.roster+0x40+slot*0x740;
        auto vt=get<Addr>(o.record);
        o.actor=get<Addr>(o.record,0x18);
        if(!o.actor && (!vt || vt==s.base+0x33fe588) && !get<Addr>(o.record,0x18))return Presence::Empty;
        if(vt!=s.base+0x33fe588 || !o.actor || get<Addr>(o.actor)!=s.base+0x34a6d18)return Presence::Unknown;
        o.token=get<Addr>(o.record,8);o.work=get<Addr>(o.actor,0x12610);
        o.ctrl=get<Addr>(o.actor,0x126c8);o.gear=get<Addr>(o.actor,0xc928);
        if(!o.ctrl || !o.work || !o.gear || !ownerCurrent(o))return Presence::Unknown;
        return Presence::Present;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return Presence::Unknown;}
}
inline void readOutfit(Observation& r,bool helmFace) {
    if(r.presence!=Presence::Present)return;
    r.busy=workBusy(r.owner);
    char sex=0;
    for(int i=0;i<5;i++){
        auto& p=r.parts[i];
        if(!readPart(r.owner,i,&p,helmFace))continue;
        // A budget split, single-piece edit or undo may leave a mix of
        // ordinary and dedicated models. Ordinary parts must still agree.
        if(auto row=costume(i,p.id)){
            if(row->sex!=p.path[3]){r.busy=true;continue;}
        }else{
            if(!sex)sex=p.path[3];
            if(sex!=p.path[3]){r.busy=true;continue;}
        }
        r.mask|=1u<<i;
    }
    if(!ownerCurrent(r.owner))r.presence=Presence::Unknown;
    r.busy=r.busy || workBusy(r.owner);
}
inline int accessory(const Owner& o,int i) {
    __try {
        auto unit=get<Addr>(o.ctrl,0x70+i*0x80);
        int id=get<int>(o.ctrl,0x88+i*0x80);
        return unit && (get<unsigned char>(unit,12)&14) && id>=0 && id<32767?id:-1;
    } __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
}
