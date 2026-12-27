#pragma once
#include "Makeover.h"
#include <cstring>

namespace wm::startup {
// install() and the panel loop share the same worker. Never wait for space
// on a game, drawing or Hub thread. Only preparation can request a retry.
enum class Result { enabled, noSpace, unavailable };
struct Optional {
    using Attempt=Result(*)();
    const char* name;
    Attempt pending{};
    ULONGLONG started{},next{};

    static Result prepare(Attempt attempt) noexcept {
        try { return attempt(); }
        catch(...) { return Result::unavailable; }
    }
    void begin(Attempt attempt,ULONGLONG now) {
        const auto result=prepare(attempt);
        if(result==Result::noSpace){
            pending=attempt;started=now;next=now+500;
            log(std::string(name)+" deferred; no nearby space");
        }else log(std::string(name)+(result==Result::enabled?" enabled":" unavailable"));
    }
    void poll(ULONGLONG now) {
        if(!pending || now<next)return;
        const auto age=now-started;
        const auto result=age<120000?prepare(pending):Result::unavailable;
        if(result==Result::noSpace){
            next=now+(age<15000?500:5000);
            return;
        }
        pending=nullptr;
        log(std::string(name)+(result==Result::enabled?" enabled":age>=120000?" timed out":" unavailable")+
            " after "+std::to_string(age)+" ms");
    }
};
inline Optional physics{"NPC extended CTC"},resource{"NPC resource routing"};
inline void poll(ULONGLONG now) {
    physics.poll(now);
    resource.poll(now);
}

// The loader can already own the first five bytes. A different destination
// appearing during the wait invalidates the original chain.
using Prefix=std::array<uint8_t,5>;
inline bool sameResourceEntry(const uint8_t* entry,const Prefix& original) {
    constexpr Prefix native{0x48,0x89,0x5c,0x24,8};
    constexpr uint8_t next[]{0x48,0x89,0x6c,0x24,0x10};
    constexpr uint8_t tail[]{0x48,0x83,0xec,0x30,0x80,0xb9,0x7b,0x80,0x20,0,0};
    return (original==native || original[0]==0xe9) && !memcmp(entry,original.data(),original.size()) &&
           !memcmp(entry+5,next,sizeof(next)) && !memcmp(entry+0x1a,tail,sizeof(tail));
}
}
