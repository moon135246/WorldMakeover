#pragma once
#include "HunterEngine.h"
#include "MeshRecovery.h"
#include "HotReload.h"

namespace wm::hunter {
struct Scheduler {
    hot::Local hotLocal;
    Scene scene{};
    std::array<State,16> entries{};
    std::array<Observation,16> capture{};
    uint64_t serial{};
    unsigned cursor{},managed{};
    Time next{},noScene{},fastUntil{};
    Owner previousLocal{};
    int previousIndex{-1},stage{-1};

    // The title reuses a dressed avatar on empty -> occupied. Retain only
    // verified undo IDs, never the dispatch queue or a live roster entry.
    // Saved addresses are equality witnesses and never dereferenced.
    struct PreviewUndo {
        Owner owner{};
        Part worn[5]{};
        Slots originals=follow,issued=follow;
        HeadChange head{};
        bool sameAvatar(Owner current) const {
            // Only compare a freshly read preview. The GUI registration can
            // move without replacing the avatar or any of its equipment.
            if(!current.scene.preview())return false;
            current.scene.selection=owner.scene.selection;
            return current==owner;
        }
        void remember(const State& a){
            // A short visible interval can end before the models are readable.
            if(owner.actor && !a.active() && sameAvatar(a.owner))return;
            *this={};
            if(!a.owner.token || !a.active() || a.view.unreadable)return;
            for(int i=0;i<5;i++){
                auto& l=a.lease[i];
                if(l.pending)issued[i]=l.issued;
                else if(!a.last[i].ready || (l.held && a.last[i].id!=l.owned))return;
                worn[i]=a.last[i];
                if(l.held)originals[i]=l.original;
            }
            owner=a.owner;head=a.head;
        }
        void resume(State& a,const Observation& o,Time now){
            if(!owner.actor)return;
            if(!sameAvatar(o.owner)){owner={};return;}
            if(o.busy || o.mask!=fullOutfit)return;
            owner={};
            for(int i=0;i<5;i++){
                // A split batch may have mounted the requested model between
                // the last observation and hiding. Never replay its requests.
                const auto& p=o.parts[i];
                if(a.lease[i].held || worn[i].metadata()!=p.metadata() ||
                   (!worn[i].sameMount(p) && issued[i]!=p.id))return;
            }
            a.head=head;
            for(int i=0;i<5;i++)if(originals[i]>=0){
                auto& l=a.lease[i];
                l.held=true;l.original=originals[i];l.owned=o.parts[i].id;l.nativeAt=now;
            }
        }
    } undo;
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
    bool read(Addr base,Time now,int& local,bool helmFace) {
        Scene here{};
        auto valid=readScene(base,&here,true);
        capture={};
        if(valid!=Presence::Present){
            if(scene.preview())undo.remember(entries[0]);
            if(scene.preview() || valid==Presence::Empty)clear();
            if(here.local || here.roster!=undo.owner.scene.roster || here.manager!=undo.owner.scene.manager)undo.owner={};
            return false;
        }
        if(!here.preview())undo.owner={};
        auto area=here.preview()?-1:stageId(base);
        if(scene!=here || (stage>0 && area>0 && area!=stage)){
            if(scene.preview() && here.preview())undo.remember(entries[0]);
            clear();scene=here;
        }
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
        for(auto& c:capture)readOutfit(c,helmFace);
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
        if(here.preview())undo.resume(entries[0],capture[0],now);
        return true;
    }
    RosterView poll(Addr base,const Rules& cfg,Batch& batch) {
        RosterView result;int local=-1;
        if(!read(base,batch.now,local,batch.helmFace)){
            // A scene may disappear mid-drain. Never leave NPCs deferred
            // indefinitely when no hunter is available to drive the pass.
            if(hot::cycle().start)hot::cycle().step(batch.now,false,false);
            if(!noScene)noScene=batch.now;
            for(int k=0;k<16;k++){
                if(capture[k].presence==Presence::Empty && scene.roster && sceneCurrent(scene))forget(k);
                else suspend(k,batch.now);
                result.rows[k]=entries[k].view;
            }
            next=batch.now+(batch.now-noScene<lossGrace?75:260);
            return result;
        }
        result.self=local;result.scene=scene.preview()?SceneKind::Preview:stageKind(stage);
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
        auto& cycle=hot::cycle();
        auto switched=hotLocal.switched(entries[local],capture[local],stage,cfg.self);
        cycle.step(batch.now,hot::requested.exchange(false) || switched,entries[local].view.ready==fullOutfit);
        if(cycle.armed || cycle.start)batch.fast=true;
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
            auto self=k==local?nullptr:&entries[local].view;
            const auto blocked=cycle.route(a,capture[k],self,batch);
            maintain(a,capture[k],self,batch);
            if(blocked){
                a.view.policy=saved;a.view.finished&=~blocked;a.view.pending|=blocked;
                for(int i=0;i<5;i++)if(blocked&(1u<<i))a.view.target[i]=-1;
            }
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
