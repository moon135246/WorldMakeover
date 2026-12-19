#pragma once
#include "../third_party/EffectiveFaceV1.h"
#include <windows.h>
#include <array>
#include <atomic>
#include <cstring>

namespace wm::eyes {
using Request=WmpFaceRequestV1;
using Face=WmpEffectiveFaceV1;

// No table, pose or unit pointers are followed by the reader. The lifetimes
// below belong to this process only and never become part of a player profile.
struct Lifetime {
    uintptr_t ctrl{},work{},record{},token{},local{};
    bool operator==(const Lifetime&)const=default;
};
struct Borrow {
    uintptr_t unit{},ctrl{},token{};
    uint64_t generation{};
    bool operator==(const Borrow&)const=default;
};
inline bool valid(const Request& q){
    return q.bytes==sizeof(q) && q.abi==WMP_FACE_ABI_V1 && !q.reserved &&
           q.owner && q.unit && q.model && q.skeleton && q.pose && q.count==132;
}
inline bool same(const Request& a,const Request& b){return std::memcmp(&a,&b,sizeof(a))==0;}
inline bool sameRig(Request a,Request b){
    a.pose=b.pose=0;
    return same(a,b);
}
inline bool sameInputs(const Face& a,const Face& b){
    return a.source==b.source && a.mode==b.mode && a.sex==b.sex &&
        a.tracks==b.tracks && a.scaleTable==b.scaleTable && a.restTable==b.restTable &&
        !std::memcmp(a.edit10c,b.edit10c,2) && !std::memcmp(a.edit112,b.edit112,2) &&
        !std::memcmp(a.edit118,b.edit118,8);
}
inline bool complete(const Face& f){
    if(!valid(f.target) || !f.tracks || !f.scaleTable || !f.restTable || !f.source ||
       f.sex>1 || f.mode!=(f.source==f.target.owner?WMP_FACE_NATIVE_V1:WMP_FACE_DONOR_V1))return false;
    for(float y:f.finalY)if(!(y>-40.f && y<40.f))return false;
    return true;
}

// Bounded by the hunter roster plus previews. Never hold a lock across a
// game call, allocation, user buffer access or another module's code.
class Archive {
    struct Entry {
        Face face{};
        Lifetime life{};
        Borrow donor{};
        uint64_t write{},publishedPose{},previousPose{},changedAt{};
        unsigned writers{};
        int status{};
    };
    std::array<Entry,32> list{};
    SRWLOCK lock=SRWLOCK_INIT;
    // SRW shared try-locks can bypass a queued writer under continuous
    // polling. Yield the read attempt while an animation writer is waiting.
    std::atomic_uint waiting{};
    uint64_t serial{};
    struct Writer {
        SRWLOCK& l;
        explicit Writer(Archive& a):l(a.lock){
            if(!TryAcquireSRWLockExclusive(&l)){
                ++a.waiting;
                AcquireSRWLockExclusive(&l);
                --a.waiting;
            }
        }
        ~Writer(){ReleaseSRWLockExclusive(&l);}
    };
    uint64_t next(){
        if(!serial){
            LARGE_INTEGER t{};QueryPerformanceCounter(&t);
            serial=uint64_t(t.QuadPart)<<20;
        }
        return ++serial;
    }
public:
    uint64_t begin(const Request& q,Lifetime life,bool* overlap=nullptr){
        Writer w(*this);
        Entry* slot=nullptr;
        for(auto& e:list){
            const auto& old=e.face.target;
            if(!e.write || (old.unit!=q.unit && old.owner!=q.owner))continue;
            if(!sameRig(old,q) || e.life!=life){e={};continue;}
            slot=&e;
        }
        if(!slot){
            slot=&list.front();
            for(auto& e:list)if(e.write<slot->write)slot=&e;
            *slot={};
            slot->life=life;
            slot->face.instance=next();
        }
        // Each scope closes exactly once. Once tainted, reject the entire
        // group until the last overlapping evaluator has returned.
        if(overlap)*overlap=slot->writers!=0;
        if(slot->writers++){
            slot->status=WMP_FACE_UNCERTAIN;
            slot->face.revision=0;
            return slot->write;
        }
        slot->face.target=q;
        slot->status=WMP_FACE_UPDATING;
        return slot->write=next();
    }
    bool finish(uint64_t ticket,Face value,Borrow donor,bool ok){
        if(!ticket)return false;
        Writer w(*this);
        for(auto& e:list)if(e.write==ticket && e.writers){
            --e.writers;
            if(e.status!=WMP_FACE_UPDATING)return false;
            if(!ok || !same(e.face.target,value.target) || !complete(value)){
                e.status=WMP_FACE_UNCERTAIN;
                e.face.revision=0;
                return false;
            }
            value.bytes=sizeof(value);value.abi=WMP_FACE_ABI_V1;value.reserved=0;
            value.instance=e.face.instance;
            value.revision=e.face.revision && sameInputs(e.face,value) && e.donor==donor?e.face.revision:next();
            value.publication=next();
            if(e.publishedPose!=value.target.pose){
                e.previousPose=e.publishedPose;
                e.publishedPose=value.target.pose;
                e.changedAt=GetTickCount64();
            }
            e.face=value;e.donor=donor;e.status=WMP_FACE_OK;
            return true;
        }
        return false;
    }
    void remove(uintptr_t unit){
        Writer w(*this);
        for(auto& e:list)if(e.write && (!unit || e.face.target.unit==unit))e={};
    }
    template<class Current> void prune(Current current){
        struct Seen {Request q;Lifetime life;uint64_t stamp;};
        std::array<Seen,32> seen;
        size_t n=0;
        {
            Writer w(*this);
            for(auto& e:list)if(e.write)seen[n++]={e.face.target,e.life,e.write};
        }
        for(size_t i=0;i<n;++i)if(!current(seen[i].q,seen[i].life)){
            Writer w(*this);
            for(auto& e:list)if(e.write==seen[i].stamp)e={};
        }
    }
    int read(const Request& q,Face& result){
        if(waiting.load(std::memory_order_relaxed) || !TryAcquireSRWLockShared(&lock))return WMP_FACE_UPDATING;
        int status=WMP_FACE_MISSING;
        for(const auto& e:list)if(e.write && sameRig(q,e.face.target)){
            // MISSING would immediately recalibrate the consumer on raw
            // eyelids. Bridge only an in-flight swap or its previous buffer.
            // Repeated frames on the new pose must not extend this window.
            if(same(q,e.face.target)){
                status=e.status;
                if(status==WMP_FACE_OK)result=e.face;
            }else if(e.writers)status=e.status;
            else if(q.pose==e.previousPose && GetTickCount64()-e.changedAt<48)
                status=WMP_FACE_UNCERTAIN;
            break;
        }
        ReleaseSRWLockShared(&lock);
        return status;
    }
};
inline Archive archive;
}

// Compiled in the single NPC runtime translation unit.
extern "C" __declspec(dllexport) int32_t __cdecl WorldMakeoverQueryEffectiveFaceV1(
    const WmpFaceRequestV1* request,WmpEffectiveFaceV1* out,uint32_t capacity){
    using namespace wm::eyes;
    __try {
        if(!request || !out || capacity<sizeof(Face) || request->bytes!=sizeof(Request) ||
           request->abi!=WMP_FACE_ABI_V1 || request->reserved || out->bytes!=sizeof(Face) ||
           out->abi!=WMP_FACE_ABI_V1 || out->reserved)return WMP_FACE_INCOMPATIBLE;
        Request q=*request;
        if(!valid(q))return WMP_FACE_MISSING;
        Face copy{};
        int status=archive.read(q,copy);
        if(status==WMP_FACE_OK)*out=copy;
        return status;
    } __except(EXCEPTION_EXECUTE_HANDLER){return WMP_FACE_INCOMPATIBLE;}
}
