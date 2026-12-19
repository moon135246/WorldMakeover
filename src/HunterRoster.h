#pragma once
#include "HunterIds.h"
#include <mutex>
#include <chrono>

namespace wm {
// On disk -1 remains native. Only the peers line accepts -2.
// -3 exists only for a single appearance in the current game's roster.
inline constexpr int copyLocal=-2,inheritPeer=-3;
inline constexpr Slots inheritAll{inheritPeer,inheritPeer,inheritPeer,inheritPeer,inheritPeer};
inline constexpr unsigned fullOutfit=31;
enum class SceneKind : unsigned char { Unknown, Gathering, Quest, Preview };
struct HunterView {
    uint64_t generation{};
    int slot{-1};
    char sex{};
    bool local{},unreadable{},loading{};
    Slots personal=inheritAll,policy=follow,original=follow,target=follow,actual=follow;
    unsigned ready{},finished{},pending{},restoring{},failed{},unsupported{},waiting{},owned{};
    // A profile on disk, verified signatures and observed visibility are different observations.
    unsigned preset{},matched{},queried{},hidden{},invalid{},unlisted{},expected{},partial{},verified{};
    Subject subject;
    bool operator==(const HunterView&) const = default;
};
struct RosterView {
    std::array<HunterView,16> rows{};
    int self{-1};
    SceneKind scene{};
    bool operator==(const RosterView&) const = default;
};
inline std::atomic<std::shared_ptr<const RosterView>> hunterViews{};
inline std::atomic<bool> rescanHunters{true}, panelShown{};
inline std::atomic<uint64_t> rosterVersion{};
inline std::atomic<int> prioritySeat{-1};
inline std::atomic<uint64_t> acceptedEditUs{};
inline uint64_t timestampUs(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
inline void notifyHunterEdit(){
    acceptedEditUs.store(timestampUs(),std::memory_order_release);
    rescanHunters.store(true,std::memory_order_release);
}
inline void publishHunters(const RosterView& v) {
    auto previous=hunterViews.load();
    if(previous && *previous==v) return;
    bool changed=!previous || previous->self!=v.self || previous->scene!=v.scene;
    for(size_t i=0;!changed && i<v.rows.size();i++)
        changed=v.rows[i].generation!=previous->rows[i].generation || v.rows[i].sex!=previous->rows[i].sex || v.rows[i].original[1]!=previous->rows[i].original[1];
    hunterViews.store(std::make_shared<const RosterView>(v));
    if(changed)++rosterVersion;
}
struct SessionChoice { uint64_t generation{}; Slots slots=inheritAll; int face=-1; };
inline std::mutex choiceLock;
inline std::array<SessionChoice,16> choices{};
inline Slots personalRule(int slot,uint64_t generation) {
    if(slot<0 || slot>=16 || !generation)return inheritAll;
    std::lock_guard lock(choiceLock);
    auto& c=choices[slot];
    return c.generation==generation?c.slots:inheritAll;
}
inline bool changePersonal(int slot,uint64_t generation,const Slots& value) {
    if(!generation || slot<0 || slot>=16)return false;
    for(int i=0;i<5;i++) if(value[i]<inheritPeer || (value[i]>=0 && !armorId(i,value[i])))return false;
    std::lock_guard lock(choiceLock);
    auto current=hunterViews.load();
    if(!current || current->self==slot || current->rows[slot].local ||
       current->rows[slot].generation!=generation || current->rows[slot].unreadable)return false;
    auto& setting=choices[slot];
    if(setting.generation!=generation)setting={generation};
    setting.slots=value;
    prioritySeat=slot;
    notifyHunterEdit();
    return true;
}
inline int personalFace(int slot,uint64_t generation) {
    if(slot<0 || slot>=16 || !generation)return -1;
    std::lock_guard lock(choiceLock);
    auto& c=choices[slot];
    return c.generation==generation?c.face:-1;
}
inline bool changePersonalFace(int slot,uint64_t generation,int value) {
    if(!generation || slot<0 || slot>=16 || value< -1 || value>1)return false;
    std::lock_guard lock(choiceLock);
    auto v=hunterViews.load();
    if(!v || v->self==slot || v->rows[slot].local || v->rows[slot].unreadable ||
       v->rows[slot].generation!=generation)return false;
    auto& c=choices[slot];
    if(c.generation!=generation)c={generation};
    c.face=value;
    return true;
}
inline Slots combine(const Slots& shared,const Slots& own) {
    Slots out=shared;
    for(int i=0;i<5;i++)if(own[i]!=inheritPeer)out[i]=own[i];
    return out;
}
inline bool isPersonal(std::string_view key) {return key.starts_with("peer/");}
inline std::string personKey(int slot,uint64_t generation) {
    return "peer/"+std::to_string(slot+1)+"/"+std::to_string(generation);
}
}
