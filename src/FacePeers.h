#pragma once
#include "HunterRead.h"
#include "NpcVariants.h"
namespace wm::hunter {
struct FacePeer {
    Owner owner{};
    uint64_t generation{};
    bool hair{};
};
inline bool followsFace(const HunterView& view,bool group,int personal) {
    if(!view.generation || view.local || view.unreadable || view.loading || view.failed ||
       view.pending || view.restoring || view.waiting || view.unsupported ||
       view.ready!=fullOutfit || view.finished!=fullOutfit || !(personal<0?group:personal!=0))return false;
    for(auto rule:view.policy)if(rule>=0 || rule==copyLocal)return true;
    return false;
}
std::vector<FacePeer> facePeers(const Rules& config);
}
