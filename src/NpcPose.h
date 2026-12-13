#pragma once
#include <bitset>
#include <cstdint>
#include <memory>
#include <vector>

namespace wm {
// A failed read must protect unknown channels from retargeting, but cannot
// authorize any additional controller calls.
struct NpcChain {
    uintptr_t resource{};
    std::bitset<512> nodes;
    bool accepts(int id) const {
        return resource && ((id>200 && id<245) || (id>=256 && id<512)) && nodes.test(id);
    }
};
NpcChain readNpcChain(uintptr_t child);
struct NpcPose;
std::shared_ptr<NpcPose> buildNpcPose(uintptr_t owner, const std::vector<uintptr_t>& parts, size_t body);
bool fitNpcPose(NpcPose&, uintptr_t model, bool originalFace, bool faceHelm, bool visibleHair);
}
