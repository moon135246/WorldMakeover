#pragma once
#include "HunterRead.h"
#include <bit>
#include <chrono>

namespace wm::hunter {
using Assemble=void(*)(Addr,int,int);
using Time=ULONGLONG;
constexpr int maxBatch=5;
// Soft limit for time already spent inside synchronous native calls. A
// single load cannot be interrupted, but it need not be followed by four.
constexpr unsigned nativeBudgetUs=2000;
constexpr Time settleMs=32,metadataGrace=760,lossGrace=900;
struct Lease {
    // Once held, only a new verified *native* part or a newer native field can
    // replace original. A second edit never snapshots the first edit.
    int original{-1},owned{-1},issued{-1},before{-1},metadata{-1};
    int lastGoal{-1};
    unsigned attempts{};
    Time issuedAt{},retryAt{},changedAt{},nativeAt{};
    bool held{},pending{},restoring{};
};
// Keep a small, short lived record only for unconfirmed writes which were
// superseded. The game can accept a request and return the untouched, ready
// model for several polls. A late completion must not become the new original.
struct RetiredWrites {
    struct Entry {int id{-1};Time until{};};
    std::array<Entry,12> pending{};
    Time expires{};
    int original{-1};
    void remember(const Lease& l,Time now){
        original=l.original;
        auto* dst=&pending[0];
        for(auto& w:pending){
            if(w.id==l.issued){dst=&w;break;}
            if(w.until<dst->until)dst=&w;
        }
        *dst={l.issued,now+5000};expires=dst->until;
    }
    void observe(Lease& l,int current,int meta,Time now){
        if(expires<=now)return;
        bool late=false;
        for(auto& w:pending)if(w.until>now && w.id==current){w={};late=true;}
        if(!late || current==meta){
            if(!l.held)original=current;
            return;
        }
        if(l.pending && current==l.issued)return;
        if(!l.held){
            if(original<0 || original==current)return;
            l.held=true;l.original=original;l.nativeAt=now;
            if(meta>=0 && meta!=original && now-l.changedAt>=metadataGrace)l.original=meta;
        }
        l.owned=current;
        if(l.pending)l.before=current;
    }
};
struct State {
    Owner owner{};
    uint64_t generation{};
    Time lost{},settle{},previousAt{},loadingAt{};
    unsigned equal{};
    Part last[5]{};
    Lease lease[5]{};
    HeadChange head{};
    RetiredWrites retired[5]{};
    HunterView view{};
    bool active() const {
        for(auto& item:lease)if(item.held)return true;
        return false;
    }
    void resetStability() {equal=0;settle=0;previousAt=0;}
};
struct Counters {
    std::atomic<unsigned> dispatched{},restored{},confirmed{},expired{},retried{},failed{};
    std::atomic<unsigned> nativeUs{},peakUs{},limited{};
    std::atomic<unsigned> edits{},toScanUs{},toReadyMs{};
};
inline Counters counters;
inline void updatePeak(std::atomic<unsigned>& slot,unsigned value) {
    auto previous=slot.load(std::memory_order_relaxed);
    while(previous<value && !slot.compare_exchange_weak(previous,value,std::memory_order_relaxed)){}
}
inline void flushSummary() {
    auto a=counters.dispatched.exchange(0),b=counters.restored.exchange(0),c=counters.confirmed.exchange(0);
    auto d=counters.expired.exchange(0),e=counters.retried.exchange(0),f=counters.failed.exchange(0);
    auto cost=counters.nativeUs.exchange(0),peak=counters.peakUs.exchange(0),limited=counters.limited.exchange(0);
    auto edits=counters.edits.exchange(0),scan=counters.toScanUs.exchange(0),ready=counters.toReadyMs.exchange(0);
    if(a||b||c||d||e||f||cost||peak||limited||edits||scan||ready)log("hunter batches equip="+std::to_string(a)+" restore="+std::to_string(b)+
        " confirmed="+std::to_string(c)+" departed="+std::to_string(d)+" retries="+std::to_string(e)+
        " unavailable="+std::to_string(f)+" native_us="+std::to_string(cost)+
        " peak_us="+std::to_string(peak)+" split="+std::to_string(limited)+
        " edits="+std::to_string(edits)+" scan_us="+std::to_string(scan)+" ready_ms="+std::to_string(ready));
}
struct Batch {
    Time now{};
    int remaining=maxBatch;
    bool fast{},queued{},tracking{};
    Assemble equip{},extra{};
    bool helmFace{};
    int focus{-1};
    unsigned spentUs{};
    bool (*hasModel)(const std::string&){};
    PrepareTextures defer{};
    bool available() const {return remaining>0 && spentUs<nativeBudgetUs;}
    bool reserve(){
        if(available())return true;
        if(!queued && remaining>0)++counters.limited;
        queued=true;
        return false;
    }
};
inline unsigned maskOf(const State& a) {
    unsigned bits=0;
    for(int i=0;i<5;i++)if(a.lease[i].held)bits|=1u<<i;
    return bits;
}
inline bool issuedHead(const Owner& o,int id) {
    __try {return get<int>(o.ctrl,0x88)==id;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void refreshHead(const Owner& o,Assemble extra) {
    if(!extra)return;
    for(int i:{7,6}) {
        if(!ownerCurrent(o))return;
        auto id=accessory(o,i);if(id>=0)extra(o.ctrl,i,id);
    }
}
inline FacePair currentHead(const Owner& o) {
    return {accessory(o,7),accessory(o,6)};
}
struct Assembly {
    std::string model;
    const Costume* row{};
    FacePair before{},after{};
    bool portrait{};
};
// Preflight before recording any pending write. The engine will happily
// accept the numeric ID even if the requested sex has no body skeleton.
inline bool prepareAssembly(const Batch& b,State& a,int i,int id,Assembly& plan){
    auto& o=a.owner;
    auto piece=armorId(i,id);
    if(!piece)return false;
    plan.row=costume(i,id);
    char normal=get<unsigned char>(o.actor,0x7624)?'f':'m';
    char sex=plan.row?plan.row->sex:normal;
    plan.model=armorPath(piece->model,i,sex);
    if(b.hasModel && !b.hasModel(plan.model))return false;
    if(i)return true;
    if(!plan.row && !a.head.active())return true;
    plan.before=currentHead(o);
    if(!plan.before.valid())return false;
    a.head.reconcile(plan.before);
    if(!plan.row && !a.head.active())return true;
    plan.portrait=true;
    plan.after=plan.row?FacePair{plan.row->face,plan.row->hair}:a.head.original;
    return plan.after.valid() && (!b.hasModel ||
        (b.hasModel(facePath(sex,plan.after.face)) && b.hasModel(hairPath(plan.after.hair))));
}
// setArmor derives every resource name from the render actor's model
// selector, including the face model and its edit tables. Scope it to the
// synchronous assembly only. Never change the roster, work IDs or save.
inline void assemble(Batch& b,State& a,int i,int wanted,const Assembly& plan){
    const auto& o=a.owner;
    auto& selector=*reinterpret_cast<volatile unsigned char*>(o.actor+0x7624);
    const auto prior=selector;
    bool overrideModel=plan.row && prior!=unsigned(plan.row->sex=='f');
    __try {
        if(overrideModel)selector=plan.row->sex=='f';
        b.equip(o.ctrl,i,wanted);
        if(!i && ownerCurrent(o) && issuedHead(o,wanted)){
            if(plan.portrait){
                // Controller slots 7 and 6 include the game's own face edit
                // selection and hair visibility refresh, unlike setAccessory.
                if(plan.row){
                    if(!a.head.active())a.head.original=plan.before;
                    a.head.applied=plan.after;
                }
                b.equip(o.ctrl,7,plan.after.face);
                if(ownerCurrent(o) && issuedHead(o,wanted)){
                    b.equip(o.ctrl,6,plan.after.hair);
                    if(!plan.row)a.head={};
                }
            }else if(b.helmFace)refreshHead(o,b.extra);
        }
    } __finally {
        if(overrideModel)selector=prior;
    }
}
inline void dispatch(Batch& b,State& a,int i,int wanted,bool restore,const Assembly& plan){
    using namespace std::chrono;
    auto begin=steady_clock::now();
    assemble(b,a,i,wanted,plan);
    auto cost=static_cast<unsigned>(duration_cast<microseconds>(steady_clock::now()-begin).count());
    b.spentUs+=cost;
    counters.nativeUs.fetch_add(cost,std::memory_order_relaxed);
    updatePeak(counters.peakUs,cost);
    if(restore)++counters.restored;else ++counters.dispatched;
    --b.remaining;++swaps;b.fast=true;
}
inline bool saneMeta(int i,const Part& p) {
    return (p.layer==-1 || armorId(i,p.layer)) &&
           (p.layer>=0 || p.equip==-1 || armorId(i,p.equip));
}
inline bool sameSeries(int i,int left,int right) {
    auto a=armorId(i,left),b=armorId(i,right);
    return a && b && !std::strcmp(a->model,b->model);
}
inline void observe(State& a,const Observation& o,const Slots& policy,Time now) {
    auto& v=a.view;
    v={};v.generation=a.generation;v.local=o.owner.local();v.policy=policy;
    v.loading=o.busy || o.mask!=fullOutfit;
    if(v.loading){a.resetStability();if(!a.loadingAt)a.loadingAt=now;}
    for(int i=0;i<5;i++){
        unsigned bit=1u<<i;
        auto& l=a.lease[i];auto& p=o.parts[i];
        if(l.held){v.owned|=bit;v.original[i]=l.original;}
        if(p.ready) {
            v.actual[i]=p.id;
            if(!v.sex)v.sex=costume(i,p.id)?
                (get<unsigned char>(o.owner.actor,0x7624)?'f':'m'):p.path[3];
        }
        if(!o.busy && o.mask==fullOutfit && p.ready) {
            if(!a.previousAt || !a.last[i].sameMount(p) || a.last[i].metadata()!=p.metadata()){
                a.settle=now;a.equal&=~bit;
            }else a.equal|=bit;
        }
        a.last[i]=p;
        if(l.metadata!=p.metadata()){
            // A native load can publish the new IDs before clearing its old
            // models. Hold the entire outfit until the transition is over.
            l.metadata=p.metadata();
            l.changedAt=now;
        }
    }
    if(!v.loading){
        if(!a.previousAt)a.settle=now;
        a.previousAt=now;
        if(a.equal==fullOutfit && now-a.settle>=settleMs)v.ready=fullOutfit;
    }
}
inline void release(Lease& l) {
    auto metadata=l.metadata;auto changed=l.changedAt;
    l={};l.metadata=metadata;l.changedAt=changed;
}
inline bool pendingNative(const State& a,const Observation& o,Time now) {
    for(int i=0;i<5;i++){
        auto& p=o.parts[i];auto& l=a.lease[i];
        if(!saneMeta(i,p))return true;
        auto m=p.metadata();if(m<0 || m==p.id)continue;
        if(l.held && (m==l.original || l.changedAt<l.nativeAt))continue;
        if(!l.held && sameSeries(i,p.id,m))continue;
        if(now-l.changedAt<metadataGrace)return true;
    }
    return false;
}
inline void chooseGoals(HunterView& v,const HunterView* self) {
    for(int i=0;i<5;i++){
        int id=v.policy[i];
        if(id==copyLocal){
            if(!self || !(self->ready&(1u<<i)) || !(self->finished&(1u<<i)))v.waiting|=1u<<i;
            else {
                id=followId(i,self->actual[i],v.sex);
                if(id<0)v.unsupported|=1u<<i;
            }
        }
        if(id>=0 && v.sex && !suitable(armorId(i,id),v.sex)){
            id=followId(i,id,v.sex);
            if(id<0)v.unsupported|=1u<<i;
        }
        if(id>=0)v.target[i]=id;
    }
}
inline void confirm(Lease& l,int current,Time now) {
    if(!l.pending || current!=l.issued)return;
    updatePeak(counters.toReadyMs,unsigned(std::min<Time>(now-l.issuedAt,UINT_MAX)));
    ++counters.confirmed;
    l.pending=false;l.owned=current;l.attempts=0;l.retryAt=0;
    if(l.restoring)release(l);
}
inline void maintain(State& a,const Observation& o,const HunterView* self,Batch& b) {
    auto& v=a.view;
    chooseGoals(v,self);
    bool settling=v.ready!=fullOutfit;
    bool transitioning=!settling && pendingNative(a,o,b.now);
    bool hasRule=v.policy!=follow || v.owned;
    if(settling || transitioning) {
        if(transitioning){v.loading=true;v.ready=0;if(!a.loadingAt)a.loadingAt=b.now;}
        for(int i=0;i<5;i++){
            auto& l=a.lease[i];unsigned bit=1u<<i;
            if(l.held && (v.policy[i]==-1 || (v.unsupported&bit))){v.restoring|=bit;v.target[i]=l.original;}
            if(l.pending){
                v.pending|=bit;
                if(b.now-l.issuedAt>=2200 || l.attempts>=3)v.failed|=bit;
                // An ID echo with the *old live resource* can persist if the
                // request was dropped. Never retry while native slots are empty,
                // the loader is busy, or front/back references differ.
                auto& p=o.parts[i];
                bool stale=p.id==l.issued && matchesPiece(armorId(i,l.before),i,p.path);
                if(stale && !(v.waiting&bit) && (v.failed&bit) && b.now>=l.retryAt && !o.busy &&
                   (o.mask|bit)==fullOutfit && saneMeta(i,p) &&
                   (p.metadata()<0 || p.metadata()==l.original) &&
                   (o.owner.local() || o.owner.token || p.metadata()>=0) &&
                   ownerCurrent(o.owner) && !workBusy(o.owner) && partCurrent(o.owner,i,p)){
                    bool restoring=v.policy[i]==-1 || (v.unsupported&bit);
                    int wanted=restoring?l.original:v.target[i];
                    if(wanted<0 || (bit&v.waiting) || !b.reserve())continue;
                    Assembly plan;
                    if(!prepareAssembly(b,a,i,wanted,plan)){
                        v.failed|=bit;l.retryAt=b.now+1500;continue;
                    }
                    if(b.defer && b.defer(plan.model)){b.queued=true;continue;}
                    l.issued=wanted;l.restoring=restoring;l.issuedAt=b.now;l.pending=true;
                    l.retryAt=b.now+5000;++l.attempts;++counters.retried;
                    dispatch(b,a,i,wanted,restoring,plan);
                }
            }
        }
        if(a.loadingAt && b.now-a.loadingAt>=2200 && !o.busy){
            for(int i=0;i<5;i++)if(a.lease[i].held || v.policy[i]!=-1){
                if(!(o.mask&(1u<<i)))v.failed|=1u<<i;
                if(!saneMeta(i,o.parts[i]))v.waiting|=1u<<i;
            }
        }
        if((hasRule || (!v.loading && !v.ready)) && (!a.loadingAt || b.now-a.loadingAt<1800))b.fast=true;
        return;
    }
    a.loadingAt=0;
    for(int i=0;i<5;i++){
        unsigned bit=1u<<i;
        auto& p=o.parts[i];auto& l=a.lease[i];
        int current=p.id,meta=p.metadata();
        auto& retired=a.retired[i];
        retired.observe(l,current,meta,b.now);
        confirm(l,current,b.now);
        // A third, stable controller model wins over both an older field and
        // a previously issued request. Never undo it with the old snapshot.
        if(l.held && current!=l.owned && (!l.pending || (current!=l.before && current!=l.issued))){
            if(l.pending)retired.remember(l,b.now);
            retired.original=current;
            release(l);
        }
        bool unsupported=(v.unsupported&bit)!=0;
        bool restore=v.policy[i]==-1 || unsupported;
        // Native metadata can catch up to the exact target we already wear.
        // In that case removing the rule must keep the current native choice.
        if(l.held && meta>=0 && meta!=l.original && l.changedAt>l.nativeAt &&
           (meta==current || b.now-l.changedAt>=metadataGrace))l.original=meta;
        v.original[i]=l.held?l.original:current;
        if(restore){
            v.target[i]=v.original[i];
            if(l.held)v.restoring|=bit;
        }
        if(l.pending && current==l.before && current!=l.issued) {
            bool changed=!(v.waiting&bit) && v.target[i]>=0 && v.target[i]!=l.issued;
            if(changed && b.now-l.issuedAt>=420){
                retired.remember(l,b.now);
                l.pending=false;l.owned=current;l.attempts=0;l.retryAt=0;
            }else if(b.now<l.retryAt) {
                v.pending|=bit;
                if(l.attempts>=3 && !changed)v.failed|=bit;else b.fast=true;
                continue;
            }
        }
        if(v.waiting&bit)continue;
        if(!l.held && restore){if(!unsupported)v.finished|=bit;continue;}
        int wanted=v.target[i];
        if(wanted<0 || (!o.owner.local() && !o.owner.token && meta<0)){
            v.waiting|=bit;continue;
        }
        // If the actual native asset is already correct, do not claim it.
        // Aliases are equivalent for equipping, but restore must be exact.
        if(wanted==current || (!restore && sameSeries(i,wanted,current))) {
            // Returning from a reload to a fixed ID which is itself the
            // native choice must not leave a synthetic override behind.
            if(restore || (l.held && !l.pending && current==l.original && current==meta)){
                release(l);v.restoring&=~bit;
            }
            if(!unsupported)v.finished|=bit;
            continue;
        }
        if(l.lastGoal!=wanted){l.lastGoal=wanted;l.attempts=0;l.retryAt=0;}
        if(l.attempts>=3)v.failed|=bit;
        if(l.retryAt && b.now<l.retryAt){v.pending|=bit;continue;}
        if(!b.reserve()){v.pending|=bit;continue;}
        if(!ownerCurrent(o.owner) || workBusy(o.owner) || !partCurrent(o.owner,i,p)){
            v.pending|=bit;b.fast=true;continue;
        }
        Assembly plan;
        if(!prepareAssembly(b,a,i,wanted,plan)){
            v.failed|=bit;l.retryAt=b.now+1500;continue;
        }
        if(b.defer && b.defer(plan.model)){
            v.pending|=bit;b.queued=true;continue;
        }
        if(!l.held){
            l.held=true;l.original=current;l.nativeAt=b.now;
        }
        l.issued=wanted;l.before=current;l.pending=true;l.restoring=restore;l.issuedAt=b.now;
        if(l.attempts)++counters.retried;
        if(++l.attempts==3)++counters.failed;
        if(l.attempts>=3)v.failed|=bit;
        l.retryAt=b.now+(l.attempts==1?420:l.attempts==2?850:l.attempts==3?1800:5000);
        dispatch(b,a,i,wanted,restore,plan);
        v.pending|=bit;
        // No success claim on the setter's immediate numeric echo. Wait for
        // a stable, live unit, correct sex/model and mesh table on later frames.
        v.ready&=~bit;
    }
    v.owned=maskOf(a);
}
}
