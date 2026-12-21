#pragma once
#include "HotFiles.h"
#include "HunterEngine.h"
#include "MeshRecovery.h"

namespace wm::hot {
// All state below is touched by the single equipment/frame writer. No retained
// units, models, or borrowed native references. Recompute goals from the live
// lease on every poll, including during cancellation and native gear changes.
// A short metadata check on a debounced change, never in the render hook.
// Deliberate removal is legal: it means "use the packed game model".
inline bool completeModel(const std::string& path){
    auto file=nativeRoot/(path+".mod3");
    HANDLE f=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE){
        auto err=GetLastError();
        return err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND;
    }
    LARGE_INTEGER n{};DWORD read{};
    unsigned char head[104]{};
    bool ok=GetFileSizeEx(f,&n) && n.QuadPart>=320 &&
        ReadFile(f,head,sizeof(head),&read,nullptr) && read==sizeof(head);
    CloseHandle(f);
    if(!ok || memcmp(head,"MOD\0",4))return false;
    uint64_t tail{};
    memcpy(&tail,head+96,sizeof(tail));
    return tail<=uint64_t(n.QuadPart);
}
inline bool available(std::string_view key){
    if(key.starts_with("pl\\f_face\\") || key.starts_with("pl\\m_face\\")){
        for(auto& row:hunter::costumes){
            auto path=hunter::facePath(row.sex,row.face);
            if(path.starts_with(key) && !completeModel(path))return false;
        }
        return true;
    }
    if(key.size()<=22)return true;
    auto part=key.substr(22,key.size()-23);
    int i=0;
    while(i<5 && part!=partKeys[i])++i;
    if(i==5)return true;
    auto model=std::string(key.substr(11,10));
    return completeModel(armorPath(model.c_str(),i,key[3]));
}
// The game's costume setter restores the original face and hair through the
// head lease. Never detour an NPC or ordinary hunter for a face-only change.
inline bool affected(const Paths& paths,int slot,int id,std::string_view model){
    if(matches(paths,model))return true;
    if(slot || paths.empty())return false;
    auto row=hunter::costume(0,id);
    return row && matches(paths,hunter::facePath(row->sex,row->face));
}
struct Cycle {
    Paths dirty,draining;
    Time changed{},start{},lastUse{},retry{};
    bool armed{},npcWake{};
    unsigned detached{};
    std::map<std::string,int,std::less<>> alternatives;
    void mark(std::string prefix,Time now){
        if(dirty.size()>=2048){dirty.clear();prefix="pl\\";}
        dirty.insert(std::move(prefix));changed=now;
        if(start)armed=true;
    }
    bool blocks(std::string_view path)const {return matches(draining,path);}
    void released(Time now){++detached;lastUse=now;}
    void step(Time now,bool trigger,bool ready=true){
        if(trigger && !dirty.empty())armed=true;
        if(start){
            // Do not keep a detour alive indefinitely for an uncooperative
            // loader or an unidentifiable online player.
            if(now-start>=3200 || (now-lastUse>=520 && (!armed || dirty.empty()))){
                log("hot reload "+std::string(now-start>=3200?"timeout":"resume")+
                    " npc_parts="+std::to_string(detached)+" elapsed="+std::to_string(now-start));
                start=0;draining.clear();alternatives.clear();npcWake=true;detached=0;
            }
        }
        // Scene and generation can change long before the hunter is
        // mounted. Start the bounded drain only once it can actually act.
        if(!armed || !ready || now-changed<300 || mesh::recovery().active(now))return;
        if(now<retry)return;
        // Never start a detour for a truncated or locked file. Keep the
        // outstanding signal for a subsequent switch if no writer finishes.
        if(!dirty.contains("pl\\") && dirty.size()<=80 &&
           std::any_of(dirty.begin(),dirty.end(),[](const auto& key){return !available(key);})){
            retry=now+170;
            if(now-changed>=2200){
                armed=false;
                log("hot reload file incomplete, retry on next switch");
            }
            return;
        }
        retry=0;
        invalidate(dirty);
        draining.merge(dirty);dirty.clear();armed=false;
        if(!start)start=now;
        lastUse=now;npcWake=true;
        log("hot reload drain scopes="+std::to_string(draining.size())+" first="+*draining.begin());
    }
    int alternate(int i,std::string_view path){
        auto hit=alternatives.find(path);
        if(hit!=alternatives.end())return hit->second;
        int alt=-1;
        for(int id:{2,1,5,6,4}){
            auto piece=armorId(i,id);
            if(!suitable(piece,path[3]))continue;
            auto other=armorPath(piece->model,i,path[3]);
            if(other==path)continue;
            std::error_code ec;
            if(fs::exists(nativeRoot/(other+".mod3"),ec) || (ec && ec!=std::errc::no_such_file_or_directory))continue;
            alt=id;break;
        }
        alternatives.emplace(path,alt);
        if(alt<0)log("hot reload no safe alternate "+std::string(path));
        return alt;
    }
    // Return a mask of temporary or deferred goals. 'maintain' still owns
    // the original-ID ledger, stable-state checks and per-frame call budget.
    unsigned route(hunter::State& a,const hunter::Observation& c,const HunterView* self,hunter::Batch& b){
        if(!start && !armed)return 0;
        b.fast=true;
        auto& v=a.view;
        auto goals=v;
        hunter::chooseGoals(goals,self);
        unsigned held=0;
        for(int i=0;i<5;i++){
            auto& p=c.parts[i];auto& lease=a.lease[i];
            auto bit=1u<<i;
            bool native=v.policy[i]==-1 || (goals.unsupported&bit);
            int wanted=native?(lease.held?lease.original:p.id):goals.target[i];
            auto piece=armorId(i,wanted);
            auto target=piece && v.sex?armorPath(piece->model,i,hunter::modelSex(i,wanted,v.sex)):std::string{};
            bool incoming=affected(draining,i,wanted,target);
            bool old=p.ready && affected(draining,i,p.id,p.path);
            // An in-progress copy can coincide with a native equip. Do not
            // snap back to a fixed model before its last writer has settled.
            if(!old && armed && affected(dirty,i,wanted,target) && target!=p.path){
                held|=bit;v.waiting|=bit;continue;
            }
            // A parent directory notification can also match a stock
            // temporary piece. Do not turn that piece into a second detour.
            if(old && lease.held && lease.issued==p.id && incoming){
                auto it=alternatives.find(target);
                if(it!=alternatives.end() && it->second==p.id)old=false;
            }
            if(old)lastUse=b.now;
            if(!old && !incoming)continue;
            // Prefer the real requested outfit when leaving an old resource.
            // Do not send a follower to the local hunter's temporary model.
            if(old && !incoming && !(goals.waiting&bit))continue;
            held|=bit;
            if(!old || c.busy || (!c.owner.local() && !c.owner.token)){
                v.waiting|=bit;continue;
            }
            int id=alternate(i,p.path);
            if(id<0)v.waiting|=bit;
            else v.policy[i]=id;
        }
        return held;
    }
};
inline Cycle& cycle(){static auto* state=new Cycle;return *state;}
struct Local {
    int area{-1};
    uint64_t generation{};
    Slots actual=follow,meta=follow,policy=follow;
    bool seen{};
    bool switched(const hunter::State& a,const hunter::Observation& c,int stage,const Slots& rule){
        bool changed=seen && (policy!=rule || generation!=a.generation || (stage>0 && area>0 && stage!=area));
        if(stage>0)area=stage;
        generation=a.generation;policy=rule;
        if(!c.busy && c.mask==fullOutfit){
            for(int i=0;i<5;i++){
                auto& p=c.parts[i];
                changed|=seen && (actual[i]!=p.id || meta[i]!=p.metadata());
                actual[i]=p.id;meta[i]=p.metadata();
            }
            seen=true;
        }
        return changed;
    }
};
}
