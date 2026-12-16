#pragma once
#include "Makeover.h"
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <string_view>
#include <mutex>
#include <set>

// Optional, process-local ABI. No shared C++ ownership or calls back into
// World Makeover. Arrays are borrowed only for the duration of a single call.
namespace wm::parts {
using Mask=std::vector<uint8_t>;
enum Kind : uint32_t {Npc=1,Self=2,Peer=3};
struct alignas(8) Part {
    uint64_t actor{},context{},resource{},serial{},signature{};
    uint32_t part{},kind{},count{},reserved{};
    const uint8_t* hidden{};
    char path[96]{};
};
static_assert(sizeof(Part)==160 && offsetof(Part,hidden)==56 && offsetof(Part,path)==64);
using Submit=uint32_t(__cdecl*)(const Part*,uint32_t,uint32_t);
using Query=uint32_t(__cdecl*)(const Part*,uint8_t*,uint32_t);
struct Api {
    Submit submit{};
    Query query{};
    explicit operator bool() const {return submit && query;}
};
inline Api connect(){
    auto moduleHandle=GetModuleHandleW(L"WorldDiff.dll");
    if(!moduleHandle)return {};
    return {reinterpret_cast<Submit>(GetProcAddress(moduleHandle,"WorldDiffSubmitPartsV1")),
            reinterpret_cast<Query>(GetProcAddress(moduleHandle,"WorldDiffQueryPartV1"))};
}
inline std::atomic<bool> connected{};
inline std::mutex skipLock;
inline std::set<std::string> skipped;
inline bool supported(const std::string& path){
    if(!connected.load(std::memory_order_acquire))return false;
    std::lock_guard guard(skipLock);
    return !skipped.contains(path);
}
inline void reject(const std::string& path){
    std::lock_guard guard(skipLock);
    if(skipped.insert(path).second)log("WorldDiff V1: private model fallback "+path);
}
// Equipment loads can briefly suspend the provider. Never tear down all
// stable NPC mounts on a single missed refresh. Keep the same local actor
// only, bounded by the provider's own short outfit-change window.
struct Continuity {
    uint64_t local{},accepted{};
    bool use(bool present,bool ready,uint64_t owner,uint64_t now) {
        if(present && ready && owner){local=owner;accepted=now;return true;}
        if(present && owner && local==owner && now>=accepted && now-accepted<750)return true;
        local=accepted=0;return false;
    }
};
inline uint64_t nextSerial(){
    static std::atomic<uint64_t> serial{};
    return serial.fetch_add(1,std::memory_order_relaxed)+1;
}
inline unsigned slotOf(std::string_view path){
    // A legacy one-piece rule stores its body/arm in array element zero.
    // Identify the underlying equipment slot rather than guessing "helmet".
    if(path.size()<=22 || path[21]!='\\')return 5;
    auto stop=path.find('\\',22);
    if(stop==path.npos || !path.substr(stop).starts_with("\\mod\\"))return 5;
    for(unsigned i=0;i<5;i++)if(path.substr(22,stop-22)==partKeys[i])return i;
    return 5;
}
struct Batch {
    Api api;
    std::vector<Part> entries;
    std::vector<std::shared_ptr<const Mask>> bases;
    Mask result;
    size_t rowCount{};
    explicit Batch(Api service):api(service){}
    const Part* add(uint64_t actor,uint64_t context,uint64_t resource,uint64_t serial,
                    unsigned slot,Kind kind,std::string_view path,uint64_t stamp,std::shared_ptr<const Mask> base) {
        if(!api || !actor || !context || !resource || !serial || !stamp || slot>=5 ||
           !base || base->empty() || base->size()>65535 || entries.size()>=512 ||
           rowCount+base->size()>2*1024*1024 || path.size()>=sizeof(Part::path) || slotOf(path)!=slot ||
           std::any_of(entries.begin(),entries.end(),[context](const Part& e){return e.context==context;}))return nullptr;
        Part e{actor,context,resource,serial,stamp,slot,kind,uint32_t(base->size()),0,base->data()};
        std::memcpy(e.path,path.data(),path.size());
        rowCount+=base->size();bases.push_back(std::move(base));entries.push_back(e);
        return &entries.back();
    }
    // This target is never submitted as a new baseline. In particular a
    // temporary motion/transform on a peer cannot become a shared saved preset.
    bool target(const Part& entry) {
        result.resize(entry.count);
        if(api.query(&entry,result.data(),entry.count)==1 &&
           std::all_of(result.begin(),result.end(),[](uint8_t x){return x<=1;}))return true;
        result.clear();return false;
    }
    bool send() const {
        return api && api.submit(entries.empty()?nullptr:entries.data(),uint32_t(entries.size()),sizeof(Part))==1;
    }
};
}
