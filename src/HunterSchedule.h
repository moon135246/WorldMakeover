#pragma once
#include "HunterEngine.h"
#include "MeshRecovery.h"

namespace wm::hunter {
struct Scheduler {
    Scene scene{};
    std::array<State,16> entries{};
    std::array<Observation,16> capture{};
    uint64_t serial{};
    unsigned cursor{},managed{};
    Time next{},noScene{},fastUntil{};
    Owner previousLocal{};
    int previousIndex{-1},stage{-1};
    void forget(int k) {
        auto& a=entries[k];
        if(!a.generation)return;
        if(!a.owner.local())++counters.expired;
        a={};managed&=~(1u<<k);
        std::lock_guard lock(choiceLock);
        choices[k]={};
    }
    void clear() {
        for(int k=0;k<16;k++)forget(k);
        scene={};previousLocal={};previousIndex=-1;noScene=0;stage=-1;
    }
    void suspend(int k,Time now) {
        auto& a=entries[k];if(!a.generation)return;
        if(!a.lost)a.lost=now;
        if(now-a.lost>=lossGrace){forget(k);return;}
        a.view.unreadable=true;a.view.ready=a.view.finished=0;
        a.view.queried=a.view.hidden=a.view.partial=a.view.verified=0;
        a.resetStability();
    }
    bool read(Addr base,Time now,int& local) {
        Scene here{};
        auto valid=readScene(base,&here);
        capture={};
        if(valid!=Presence::Present){
            if(valid==Presence::Empty && (!here.manager || !here.roster || !here.local))clear();
            return false;
        }
        auto area=stageId(base);
        if(scene!=here || (stage>0 && area>0 && area!=stage)){clear();scene=here;}
        if(area>0)stage=area;
        unsigned duplicates=0;
        for(int k=0;k<16;k++){
            auto& c=capture[k];c.presence=readOwner(here,k,&c.owner);
            if(c.presence!=Presence::Present)continue;
            if(c.owner.local())local=k;
            for(int j=0;j<k;j++)if(capture[j].presence==Presence::Present && capture[j].owner.actor==c.owner.actor)
                duplicates|=(1u<<k)|(1u<<j);
        }
        for(int k=0;k<16;k++)if(duplicates&(1u<<k))capture[k].presence=Presence::Unknown;
        if(local<0 || (duplicates&(1u<<local)) || !sceneCurrent(here))return false;
        if(previousIndex>=0 && (previousIndex!=local || previousLocal!=capture[local].owner)) {
            for(int k=0;k<16;k++)forget(k);
        }
        previousLocal=capture[local].owner;previousIndex=local;
        for(auto& c:capture)readOutfit(c);
        if(capture[local].presence!=Presence::Present || !ownerCurrent(previousLocal))return false;
        noScene=0;
        for(int k=0;k<16;k++){
            auto& a=entries[k];auto& c=capture[k];
            if(c.presence==Presence::Empty)forget(k);
            else if(c.presence==Presence::Unknown)suspend(k,now);
            else {
                if(a.generation && (a.owner!=c.owner || (a.lost && now-a.lost>=lossGrace)))forget(k);
                if(!a.generation){a.generation=++serial;a.owner=c.owner;}
                a.lost=0;
            }
        }
        return true;
    }
    RosterView poll(Addr base,const Rules& cfg,Batch& batch) {
        RosterView result;int local=-1;
        if(!read(base,batch.now,local)){
            if(!noScene)noScene=batch.now;
            for(int k=0;k<16;k++){
                if(capture[k].presence==Presence::Empty && scene.roster && sceneCurrent(scene))forget(k);
                else suspend(k,batch.now);
                result.rows[k]=entries[k].view;
            }
            next=batch.now+(batch.now-noScene<lossGrace?75:260);
            return result;
        }
        result.self=local;result.scene=stageKind(stage);
        auto prepare=[&](int k) {
            auto& a=entries[k];auto& c=capture[k];
            if(c.presence!=Presence::Present)return;
            auto own=k==local?inheritAll:personalRule(k,a.generation);
            auto desired=k==local?cfg.self:combine(cfg.peers,own);
            observe(a,c,desired,batch.now);
            a.view.slot=k;a.view.personal=own;
            if(std::find(desired.begin(),desired.end(),copyLocal)!=desired.end())batch.tracking=true;
        };
        for(int k=0;k<16;k++)prepare(k);
        auto apply=[&](int k) {
            auto& a=entries[k];
            if(capture[k].presence!=Presence::Present)return;
            int before=batch.remaining;
            const auto saved=a.view.policy;
            auto& plan=mesh::recovery();
            bool started=false;
            int part=plan.temporary(capture[k],a.generation,saved,batch.now,started);
            // A player may have switched to the same ID by hand. Do not
            // acquire that outfit unless it belongs to our own pending lease.
            if(part>=0 && started && (!a.lease[part].held || a.lease[part].issued!=plan.neutral))part=-1;
            if(part>=0)a.view.policy[part]=plan.neutral;
            maintain(a,capture[k],k==local?nullptr:&entries[local].view,batch);
            if(part>=0){
                a.view.policy=saved;
                a.view.finished&=~(1u<<part); // followers never inherit the temporary piece
                a.view.pending|=1u<<part;
                a.view.target[part]=-1;
                batch.fast=true;
            }
            if(a.active())managed|=1u<<k;
            else managed&=~(1u<<k);
            if(before!=batch.remaining && !batch.available())cursor=(k+1u)%16;
        };
        apply(local);
        // A personal edit, even a return to the shared rule, has priority.
        auto begin=cursor;
        for(int band=0;band<3;band++)for(int pos=0;pos<16;pos++){
            int k=(begin+pos)%16;if(k==local)continue;
            auto& v=entries[k].view;
            int priority=k==batch.focus?0:v.personal!=inheritAll?1:2;
            if(band==priority)apply(k);
        }
        for(int k=0;k<16;k++)result.rows[k]=entries[k].view;
        if(batch.remaining<maxBatch)fastUntil=batch.now+1300;
        Time interval=batch.queued?1:batch.fast?(batch.now<fastUntil?25:55):
                      batch.tracking?95:panelShown.load()?120:225;
        next=batch.now+interval;
        return result;
    }
};
}
