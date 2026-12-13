#include "Makeover.h"
#include <algorithm>
#include <set>

namespace wm {
namespace {
const std::map<std::string, std::wstring> names = {
#include "NpcNames.inc"
};
std::map<std::string, std::set<std::string>> sharedOwners;

std::string stemOf(const std::string& path) {
    auto slash = path.find_last_of("\\/");
    return slash == path.npos ? path : path.substr(slash+1);
}

// The panel thread only samples the scene when it opens. A unit may disappear
// during a zone change, so every read is checked and its identity is rechecked.
template<class T> T sample(uintptr_t p) {
    T value{};
    SIZE_T copied{};
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(p), &value, sizeof(T), &copied)
        || copied != sizeof(T)) return {};
    return value;
}
std::string resourcePath(uintptr_t resource) {
    if (!resource) return {};
    auto raw = sample<std::array<char,128>>(resource+12);
    auto end = std::find(raw.begin(), raw.end(), '\0');
    return end == raw.end() ? std::string{} : std::string(raw.begin(),end);
}
void observeActor(uintptr_t unit, uintptr_t kind) {
    auto number = sample<uint16_t>(unit+0x12608);
    if (!number || number>999) return;
    auto id = "npc"+std::to_string(1000+number).substr(1);
    auto data = sample<uintptr_t>(unit+0x13c88);
    if (resourcePath(data)!="npc\\"+id+"\\data\\"+id) return;
    auto model = sample<uintptr_t>(unit+0x2a0);
    auto path = resourcePath(model);
    if (!path.starts_with("npc\\npcbs\\") || !npcBody(path)) return;
    if (sample<uintptr_t>(unit)!=kind || sample<uintptr_t>(unit+0x13c88)!=data ||
        sample<uintptr_t>(unit+0x2a0)!=model || sample<uint16_t>(unit+0x12608)!=number) return;
    sharedOwners[path].insert(id);
    if (std::find(npcBodies.begin(),npcBodies.end(),path)==npcBodies.end()) npcBodies.push_back(path);
}
}

void refreshNpcLabels() {
    if (!npcReady.load()) return;
    auto config=rules.load();
    if (!config) return;
    auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    auto manager=sample<uintptr_t>(base+0x51238c8);
    if (!manager) return;
    auto lines=sample<uint32_t>(manager+0x3e38);
    if (lines>64) return;
    for (unsigned i=0;i<lines;i++) {
        auto unit=sample<uintptr_t>(manager+0x38+i*0xf8+0x48);
        for (unsigned n=0;unit && n<4096;n++) {
            auto next=sample<uintptr_t>(unit+0x30);
            auto kind=sample<uintptr_t>(unit);
            if (kind==base+0x34a0d70 || kind==base+0x34a08f8) observeActor(unit,kind);
            if (next==unit) break;
            unit=next;
        }
    }
}

std::vector<std::string> npcOwners(const std::string& path) {
    auto it=sharedOwners.find(path);
    if(it==sharedOwners.end()) return {};
    return {it->second.begin(),it->second.end()};
}
void rememberNpcOwner(const std::string& path,const std::string& id) {
    if(path.starts_with("npc\\npcbs\\") && id.size()==6 && id.starts_with("npc") &&
       id.find_first_not_of("0123456789",3)==id.npos) sharedOwners[path].insert(id);
}

std::wstring npcLabel(const std::string& path) {
    auto stem = stemOf(path);
    if (stem.starts_with("npcbs")) return L"NPC 共用身体 "+wide(stem);
    auto it = names.find(stem.substr(0,stem.find('_')));
    return L"NPC "+(it == names.end() ? std::wstring(L"未命名") : it->second)+L" "+wide(stem);
}

std::vector<std::wstring> npcChoices(const std::string& path) {
    auto it = sharedOwners.find(path);
    if(it==sharedOwners.end()) return {npcLabel(path)};
    std::vector<std::wstring> choices;
    for(const auto& id:it->second) {
        auto label=npcLabel(id);
        bool multiple=std::any_of(sharedOwners.begin(),sharedOwners.end(),[&](const auto& other){
            return other.first!=path && other.second.contains(id);
        });
        if(multiple) label+=L" · "+wide(stemOf(path));
        choices.push_back(std::move(label));
    }
    return choices;
}
}
