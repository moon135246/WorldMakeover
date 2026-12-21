#pragma once
#include "HunterRead.h"

// Only the existing equipment scheduler and the NPC frame pass consume
// recovery requests. No access to stored addresses outside a fresh observation.
namespace wm::mesh {
using Addr=uintptr_t;
using Time=ULONGLONG;
enum class Kind { Self,Peer,Npc,Scene };
struct Holder {
    Kind kind{};
    unsigned slot{};
    uint64_t generation{};
    Addr actor{},unit{},pose{},chain{};
    hunter::Owner owner{};
    int id{-1},equip{-1},layer{-1},policy{-1};
    hunter::HelmMount helm{};
    bool operator==(const Holder&)const=default;
    bool hunter()const {return kind==Kind::Self || kind==Kind::Peer;}
};
struct Group {
    std::string path;
    Addr model{};
    std::vector<Holder> holders;
    bool operator==(const Group&)const=default;
    unsigned roles()const{
        unsigned mask=0;
        for(auto& h:holders)mask|=1u<<unsigned(h.kind);
        return mask;
    }
};
using Groups=std::map<Addr,Group>;
inline void add(Groups& groups,const char* path,Addr model,const Holder& holder) {
    if(!model || holder.slot>=5 || !holder.generation || !holder.unit || !holder.actor)return;
    auto& g=groups[model];
    if(!g.model){g.model=model;g.path=path;}
    if(g.path!=path)g.path.clear(); // Ambiguous backing: never act on it.
    g.holders.push_back(holder);
}
struct Plan {
    Group group;
    int neutral{-1};
    Time start{},lastSeen{};
    // Give all local displays of the same resource time to release it.
    // Always stop asking for the temporary model, even after a failed reload.
    bool active(Time now)const {
        return group.model && now>=start && now-start<2600 && now-lastSeen<460;
    }
    void advance(const Groups& live,Time now) {
        if(!active(now)){group={};return;}
        auto it=live.find(group.model);
        // A partially ready hunter intentionally has a blank path. It still
        // owns the model. Wait (bounded by active), never target it by guess.
        if(it!=live.end() && (it->second.path.empty() || it->second.path==group.path))lastSeen=now;
    }
    int temporary(const hunter::Observation& c,uint64_t generation,const Slots& policy,
                  Time now,bool& started)const {
        started=false;
        if(neutral<0 || !active(now) || c.presence!=hunter::Presence::Present ||
           c.busy || !c.owner.actor || (!c.owner.local() && !c.owner.token))return -1;
        for(auto& h:group.holders){
            if(!h.hunter() || h.owner!=c.owner || h.generation!=generation || h.slot>=5 ||
               h.policy!=policy[h.slot])continue;
            auto& p=c.parts[h.slot];
            if(!p.ready || p.equip!=h.equip || p.layer!=h.layer)continue;
            if(p.id==neutral){started=true;return int(h.slot);}
            if(p.id==h.id && p.unit==h.unit && p.resource==group.model && p.pose==h.pose &&
               p.chain==h.chain && p.helm==h.helm && group.path==p.path)return int(h.slot);
        }
        return -1;
    }
    bool release(Addr owner,uint64_t serial,Addr model,unsigned slot)const {
        if(!model || model!=group.model)return false;
        for(auto& h:group.holders)if(!h.hunter() && h.actor==owner && h.generation==serial && h.slot==slot)return true;
        return false;
    }
};
inline Plan& recovery(){static auto* value=new Plan;return *value;}
void collectHunters(Groups&);
} // namespace wm::mesh
