#pragma once
#include "HunterRead.h"
#include "NpcVariants.h"
#include <optional>

namespace wm::hunter {
// An EVHL can hide the head but leave other rows of a crossover portrait
// (e.g. Claire's chest) visible. Keep the unit and its animation alive.
// Suppress only its mesh submission, while an equipment face replaces it.
struct CostumeCover {
    Owner owner;
    Addr unit{},model{};
    int faceId{},carrier{};
    char path[72]{};
    Part helmet,piece;
    FaceMesh mesh;
    bool matches(Addr object) const noexcept {
        if(!object || object!=unit || carrier<0 || carrier>=5 || !mesh.indices ||
           mesh.row>=mesh.count || mesh.count!=piece.count)return false;
        __try {
            if(!ownerCurrent(owner) || workBusy(owner) || get<Addr>(owner.ctrl,0x3f0)!=object ||
               get<Addr>(object,0x998)!=owner.actor || get<Addr>(object,0x2a0)!=model ||
               accessory(owner,7)!=faceId || !partCurrent(owner,0,helmet) ||
               !partCurrent(owner,carrier,piece))return false;
            auto type=get<Addr>(object);
            if(type!=owner.scene.base+0x3451520 && type!=owner.scene.base+0x34a7868)return false;
            char current[72]{};
            if(!readPath(model,current,sizeof(current)) || std::strcmp(current,path) ||
               !readPath(helmet.resource,current,sizeof(current)) || std::strcmp(current,helmet.path) ||
               !readPath(piece.resource,current,sizeof(current)) || std::strcmp(current,piece.path))return false;
            auto row=piece.rows+80ull*mesh.row;
            return get<uint16_t>(row,2)==mesh.vertices && get<uint16_t>(row,4)==mesh.group &&
                   get<uint16_t>(row,6)==mesh.material && get<uint16_t>(row,8)==mesh.lod &&
                   get<unsigned>(row,32)==mesh.indices;
        } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
};
template<class Lookup>
std::optional<CostumeCover> costumeCover(const Observation& o,const HunterView& v,Lookup lookup){
    const auto& h=o.parts[0];
    if(o.presence!=Presence::Present || o.busy || !v.generation || v.unreadable ||
       v.local!=o.owner.local() || (!v.local && !o.owner.token) || !h.ready || h.helm.stub ||
       (v.policy[0]<0 && v.policy[0]!=copyLocal) || v.target[0]!=h.id ||
       !(v.finished&v.ready&1) || !ownerCurrent(o.owner))return {};
    auto row=costume(0,h.id);
    if(!row || !matchesPiece(armorId(0,h.id),0,h.path) || h.path[3]!=row->sex)return {};
    auto head=lookup(h.path);
    if(!head.head.hideFace || head.customPortrait || head.state==VariantState::Loading ||
       head.state==VariantState::Error)return {};
    CostumeCover c{};
    c.owner=o.owner;c.faceId=row->face;c.helmet=h;
    if(!faceHeader(c.owner,c.unit,c.model,c.path) || facePath(row->sex,row->face)!=c.path)return {};
    for(int i=0;i<5;i++){
        const auto& p=o.parts[i];
        if(!p.ready || !(v.finished&v.ready&(1u<<i)) || p.unit==c.unit || p.helm.stub ||
           !matchesPiece(armorId(i,p.id),i,p.path))continue;
        auto part=i?lookup(p.path):head;
        if(!part.looseModel || !part.look.face || part.state==VariantState::Loading ||
           part.state==VariantState::Error)continue;
        c.carrier=i;c.piece=p;c.mesh=part.faceMesh;
        if(c.matches(c.unit))return c;
    }
    return {};
}

struct CostumeCovers {
    ULONGLONG expires{};
    std::vector<CostumeCover> items;
    bool hides(Addr unit,ULONGLONG now) const {
        if(now>=expires)return false;
        for(auto& c:items)if(c.matches(unit))return true;
        return false;
    }
};
inline std::atomic<std::shared_ptr<const CostumeCovers>> coveredPortraits;
}
