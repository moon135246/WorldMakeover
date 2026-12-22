#pragma once
#include "Version.h"
#include "HandlerCostumes.h"
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace wm {
inline constexpr wchar_t PluginDisplayName[]=WMP_DISPLAY_NAME;
namespace fs = std::filesystem;
using Slots = std::array<int, 5>;
inline constexpr Slots follow{-1,-1,-1,-1,-1};
struct Suit { const char* model; const wchar_t* name; Slots ids; };
inline constexpr Suit suits[] = {
#include "Catalog.inc"
};
inline constexpr const char* partKeys[]{"helm","body","arm","wst","leg"};
inline constexpr const wchar_t* partNames[]{L"头部",L"身体",L"腕部",L"腰部",L"脚部"};
using Parts=std::array<std::string,5>;
struct NpcRule {
    // The original donor remains the base, including for legacy single models.
    std::string base;
    Parts overrides{};
    const std::string& source(size_t slot) const {
        return overrides[slot].empty()?base:overrides[slot];
    }
    bool operator==(const NpcRule&) const = default;
};
struct Rules {
    Slots self = follow, peers = follow;
    std::map<std::string,NpcRule> npc;
    std::map<std::string,NpcRule> npcById;
    // Visual choices never change the game's character records. Numbered
    // NPCs keep their preference when costumes change, even on shared bodies.
    std::map<std::string,bool> localFaces;
    bool peerFace{true};
    bool splitHandler{};
    std::map<std::string,NpcRule> handlerOutfits;
    bool operator==(const Rules&) const = default;
};
inline bool npcUsesHunterFace(const Rules& cfg,const std::string& id,const std::string& body) {
    if(auto i=cfg.localFaces.find(id);i!=cfg.localFaces.end())return i->second;
    auto i=cfg.localFaces.find(body);
    return i==cfg.localFaces.end() || i->second;
}
struct Donor {
    std::string path;
    std::wstring label;
    Parts pieces{};
    const Suit* suit{};
    unsigned installed{};
    bool complete() const;
};
// Published snapshots and queued UI commands may outlive a directory scan.
// Unchanged rows retain their identity across scans.
using DonorRef=std::shared_ptr<const Donor>;
using DonorIndex=std::map<std::string,DonorRef,std::less<>>;
using DonorSnapshot=std::shared_ptr<const DonorIndex>;
DonorSnapshot donorSnapshot();
DonorSnapshot refreshEquipment();
inline DonorRef findDonor(const DonorSnapshot& snapshot,std::string_view key) {
    if(!snapshot)return {};
    auto it=snapshot->find(key);
    return it==snapshot->end()?DonorRef{}:it->second;
}
inline DonorRef findDonor(std::string_view key){return findDonor(donorSnapshot(),key);}
const NpcRule* npcRule(const Rules& config,const std::string& id,const std::string& body);
std::vector<std::string> npcSources(const NpcRule& rule);
enum class EditResult { Changed, NeedSet, Unavailable, Unchanged };
EditResult chooseNpc(NpcRule& rule,const Donor& donor,int slot);
void restoreNpc(Rules& config,const std::string& key);
bool chooseHunter(Slots& slots,const Suit& suit,int slot);
extern fs::path nativeRoot, settingsDir;
extern std::vector<std::string> npcBodies;
extern std::atomic<std::shared_ptr<const Rules>> rules;
extern std::atomic<bool> hunterReady, npcReady;
extern std::atomic<unsigned> localTicks, swaps, npcLoads;
extern HMODULE module;
std::wstring wide(const std::string&);
void refreshNpcLabels();
std::vector<std::string> npcOwners(const std::string&);
void rememberNpcOwner(const std::string&,const std::string&);
std::wstring npcLabel(const std::string&);
std::vector<std::wstring> npcChoices(const std::string&);
bool npcBody(const std::string&);
bool npcId(const std::string&);
bool installNpcRuntime(uintptr_t base);
using PrepareTextures=bool(*)(const std::string&);
void updateLoadedPeers(PrepareTextures defer=nullptr);
void flushHunterLog();
std::wstring npcResult(const std::string& key);
// Opaque equality tokens only. The panel never dereferences a game address.
struct LivePiece {
    uintptr_t unit{},model{};
    std::string path;
    bool chain{};
    bool operator==(const LivePiece&) const=default;
};
struct Subject {
    uintptr_t actor{},record{},token{};
    uint64_t generation{};
    unsigned npc{},matched{},invalid{},unlisted{};
    int seat{-1};
    bool scene{},remote{};
    std::string body;
    std::array<LivePiece,5> pieces{};
    LivePiece face{}; // Read-only channel, not an equipment slot.
    bool preview{};
    bool operator==(const Subject&) const=default;
};
struct NpcStatus {
    std::string body;
    std::wstring text;
    unsigned matched{};
    std::array<unsigned,5> hidden{};
    bool applied{};
    bool preview{};
    std::vector<Subject> instances;
    bool operator==(const NpcStatus&) const = default;
};
NpcStatus npcStatus(const std::string& key);
void observeBody(const std::string&);
void refreshBodies();
void load();
bool save(Rules value);
void log(const std::string&);
void install();
void panelLoop();
}
