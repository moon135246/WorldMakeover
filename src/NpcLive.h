#pragma once
#include "Makeover.h"
#include <mutex>

// Only read WorldDiff's documented visibility telemetry. A row identifies
// a resource, not its actor. Do not use it for a shared / ambiguous outfit.
namespace wm::npcLive {
struct Source {
    uintptr_t resource{},rows{};
    unsigned count{};
    std::string path;
    bool operator==(const Source&) const=default;
};
struct Local {
    ULONGLONG tick{};
    std::array<Source,5> parts;
};
inline std::mutex localLock;
inline Local observed;
inline std::atomic<ULONGLONG> wanted{};
inline Local snapshot(ULONGLONG now) {
    std::lock_guard guard(localLock);
    if(now>observed.tick+1250)return {};
    return observed;
}
struct alignas(8) Row {
    volatile LONG ready;
    char path[256];
    uint32_t index,material,group;
    uint64_t resource,query;
    char name[128];
    uint32_t hash,count,materials,lod;
    volatile LONG hide,hits,hiddenHits,lastTick,originalVisible;
};
struct Shared {
    uint32_t magic,version,pid,capacity;
    volatile LONG ready,enabled,rowCount,overflow,heartbeat,error;
    char message[256];
    Row rows[8192];
};
static_assert(sizeof(Row)==456 && offsetof(Shared,rows)==296);
inline bool compatible(const Shared& s) {
    return s.magic==0x34304457 && s.version==104 && s.pid==GetCurrentProcessId() && s.capacity==8192;
}
inline bool fresh(const Shared& s,DWORD now) {
    return compatible(s) && s.ready==1 && !s.error && DWORD(now-DWORD(s.heartbeat))<5000;
}
struct Connection {
    const Shared* view{};
    ULONGLONG retry{};
    const Shared* read(ULONGLONG now) {
        if(!view && now>=retry){
            retry=now+1500;
            auto key=L"Local\\WorldDiff104_"+std::to_wstring(GetCurrentProcessId());
            HANDLE file=OpenFileMappingW(FILE_MAP_READ,FALSE,key.c_str());
            if(file){
                const auto* s=static_cast<const Shared*>(MapViewOfFile(file,FILE_MAP_READ,0,0,sizeof(Shared)));
                CloseHandle(file);
                if(s && compatible(*s))view=s;
                else if(s)UnmapViewOfFile(s);
            }
        }
        return view && fresh(*view,DWORD(now))?view:nullptr;
    }
    ~Connection(){if(view)UnmapViewOfFile(view);}
};
}
