#pragma once
#include "Makeover.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <set>
#include <memory>
#include <tuple>

namespace wm::textures {
inline constexpr uint64_t MiB=1ull<<20;
inline constexpr uint64_t batchBytes=96*MiB;
inline constexpr uint64_t maxBatch11=3*batchBytes;
inline constexpr uintptr_t textureType=0x51c5468; // rTexture on Steam 421810
struct Image {
    std::string path;
    uint64_t bytes,modified;
    std::string key;
};
// Read only the bounded MRL3 texture table. Keep the original spelling for
// the engine. Ignore packed, missing and non-canonical resource names.
inline std::vector<Image> images(const fs::path& root,const std::string& model){
    std::ifstream in(root/(model+".mrl3"),std::ios::binary);
    char header[32]{};
    if(!in.read(header,sizeof(header)) || memcmp(header,"MRL\0",4))return {};
    uint32_t count{};
    uint64_t offset{};
    memcpy(&count,header+20,4);
    memcpy(&offset,header+24,8);
    if(!count || count>1024 || offset<32 || offset>1024*1024)return {};
    in.seekg(offset);
    std::vector<Image> result;
    std::set<std::string> seen;
    uint64_t total{};
    for(uint32_t i=0;i<count;i++){
        char row[272]{};
        if(!in.read(row,sizeof(row)))return {};
        auto n=strnlen(row+16,256);
        if(!n || n>=64)continue;
        std::string path(row+16,n);
        std::replace(path.begin(),path.end(),'/','\\');
        std::string key=path;
        for(auto& c:key)if(c>='A' && c<='Z')c+=32;
        if(!key.starts_with("pl\\") || key.ends_with('\\') ||
           key.find("\\\\")!=key.npos ||
           key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_- \\()")!=key.npos ||
           !seen.insert(key).second)continue;
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if(!GetFileAttributesExW((root/(path+".tex")).c_str(),GetFileExInfoStandard,&info) ||
           (info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || info.nFileSizeHigh)continue;
        auto size=info.nFileSizeLow;
        if(size<64 || size>512*MiB)continue;
        auto& t=info.ftLastWriteTime;
        total+=size;
        result.push_back({std::move(path),size,(uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime,std::move(key)});
    }
    if(total<batchBytes)return {};
    std::sort(result.begin(),result.end(),[](auto& a,auto& b){return a.bytes>b.bytes;});
    return result;
}

// The game's DX12 192 MiB COPY upload heap can wrap within ONE model request.
// Load large loose dependencies through the native manager in earlier frames.
// Never touch an upload buffer, claim a lease or keep a wearer pointer here.
template<class Ref,class Clock=std::chrono::steady_clock> struct Stage {
    // Only overlapping plans share an acquisition. Reserve even the tail of
    // each plan so a faster part can mount before a slower one reaches it.
    struct Slot {
        std::unique_ptr<Ref> ref;
        uint64_t acquired{};
    };
    using Key=std::tuple<std::string,uint64_t,uint64_t,uint64_t>;
    std::map<Key,std::weak_ptr<Slot>> pool;
    struct Job {
        uint64_t stamp{},used{},last{},touched{};
        size_t next{};
        std::vector<Image> plan;
        std::vector<std::shared_ptr<Slot>> slots;
        bool consumed{};
    };
    std::map<std::string,Job> jobs;
    uintptr_t manager{};
    uint64_t frame{},now{},spent{},limit=batchBytes;
    using Allowance=uint64_t(*)();
    Allowance allowance{};
    typename Clock::time_point started{};
    bool checked{},failed{};
    unsigned calls{};
    void begin(uintptr_t source,uint64_t tick,Allowance extra=nullptr) {
        if(manager!=source){jobs.clear();pool.clear();}
        manager=source;now=tick;spent=0;calls=0;++frame;
        allowance=extra;checked=failed=false;limit=batchBytes;
        std::erase_if(jobs,[&](auto& it){
            // Allow the next poll even across a single slow frame.
            const auto& job=it.second;
            return job.consumed || (now-job.used>350 && frame>job.touched+2);
        });
        std::erase_if(pool,[](const auto& it){return it.second.expired();});
    }
    // Accounting is by loose file size, not GPU upload bytes. Only admit
    // extra requests after fast successful calls on a verified DX11 device.
    // One slow call cannot be preempted. Include time spent between jobs.
    bool admit(uint64_t bytes) {
        if(calls>=16)return false;
        if(!calls){
            if(allowance)started=Clock::now();
            return true;
        }
        if(spent+bytes<=batchBytes)return true;
        if(!allowance || failed || bytes>batchBytes || (calls==1 && spent>batchBytes))return false;
        auto fast=[&]{return Clock::now()-started < std::chrono::milliseconds(1);};
        if(!checked){
            checked=true;
            if(fast())limit=std::clamp(allowance(),batchBytes,maxBatch11);
        }
        return spent+bytes<=limit && fast();
    }
    bool defer(const fs::path& root,const std::string& path,uint64_t stamp) {
        if(!manager || path.empty())return false;
        auto [it,fresh]=jobs.try_emplace(path);
        auto& job=it->second;
        if(fresh || job.stamp!=stamp){
            job={};
            job.stamp=stamp;
            job.plan=images(root,path);
            job.slots.reserve(job.plan.size());
            for(auto& tex:job.plan){
                auto& weak=pool[{std::move(tex.key),tex.bytes,tex.modified,stamp}];
                auto slot=weak.lock();
                if(!slot)weak=slot=std::make_shared<Slot>();
                job.slots.push_back(std::move(slot));
            }
        }
        job.used=now;job.touched=frame;
        if(job.plan.empty() || job.consumed){job.consumed=true;return false;}
        while(job.next<job.plan.size()){
            auto& tex=job.plan[job.next];
            auto& slot=*job.slots[job.next];
            if(slot.ref){
                job.last=std::max(job.last,slot.acquired);
                ++job.next;
                continue;
            }
            // One image larger than the allowance must still make progress.
            if(!admit(tex.bytes))return true;
            auto ref=std::make_unique<Ref>(manager,textureType,tex.path,".tex");
            // A failed request still spends budget but is never shared.
            if(ref->value){slot.ref=std::move(ref);slot.acquired=frame;}
            else failed=true;
            job.last=frame;
            ++job.next;++calls;spent+=tex.bytes;
        }
        if(job.last==frame)return true;
        job.consumed=true;
        return false;
    }
};
}
