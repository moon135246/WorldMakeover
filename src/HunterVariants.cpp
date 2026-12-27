#include "HotFiles.h"
#include "HunterVariants.h"
#include "NpcVariants.h"
#include "NpcLive.h"
#include "WorldDiffParts.h"
#include "safetyhook.hpp"
#include <fstream>
#include <sstream>
#include <thread>
#include <set>
#include <tuple>

namespace wm::hunter {
namespace {
using Clock=ULONGLONG;
using ProfilePtr=std::shared_ptr<const HunterProfile>;
struct Candidate {
    Owner owner;
    Part piece;
    uint64_t generation{};
    int seat{},part{};
    bool gap{};
    bool same(const Candidate& c) const {
        return generation==c.generation && seat==c.seat && part==c.part &&
               owner==c.owner && piece.sameResource(c.piece) && gap==c.gap;
    }
};
struct Request {
    Addr base{};
    std::vector<Candidate> items;
};
struct Hits {
    std::atomic<Clock> tested{},effective{},alreadyOff{},shown{};
    std::atomic<unsigned> checks{},suppressed{};
    // Only the game thread reads the returned vector. The renderer sees a
    // short lease and keeps WorldDiff's upstream result throughout a fade.
    std::atomic<Clock> delegatedUntil{};
    parts::Mask target;
    // Evidence is per unit, appearance, profile revision and requested mesh.
    std::unique_ptr<std::atomic<Clock>[]> lastOff;
    explicit Hits(const HunterProfile& p){
        if(p.state==VariantState::Matched)lastOff=std::make_unique<std::atomic<Clock>[]>(p.meshes.size());
    }
};
struct Binding {
    Candidate source;
    Addr names{};
    unsigned materials{};
    ProfilePtr profile;
    std::shared_ptr<Hits> hits;
    bool addFilter{};
    uint64_t serial{};
    std::shared_ptr<const parts::Mask> baseline;
    uint64_t outfit{};
};
struct Table {
    std::vector<Binding> items;
    Clock built{};
    bool online{};
    bool controllerFirst{};
    uint64_t bucket{};
    const Binding* find(Addr unit) const {
        auto b=std::lower_bound(items.begin(),items.end(),unit,
            [](auto& entry,Addr target){return entry.source.piece.unit<target;});
        return b!=items.end() && b->source.piece.unit==unit?&*b:nullptr;
    }
};
std::atomic<std::shared_ptr<const Request>> requested{};
std::atomic<std::shared_ptr<const Table>> published{};
std::atomic<uint64_t> buckets{},publication{};
std::array<std::atomic<uint64_t>,16> generation{};
std::array<std::atomic<unsigned>,16> permitted{};
std::atomic<bool> workerLaunched{};
SafetyHookMid consumer;
// Documented WorldDiff 104 shared header. This view never writes settings,
// visibility requests or rows. A suspended WorldDiff takes precedence.
struct Header {
    uint32_t magic,version,pid,capacity;
    volatile LONG ready,enabled,rowCount,overflow,heartbeat,lastError;
};
std::atomic<const Header*> header{};
inline uint64_t bucket(Addr unit) {
    return 1ull<<(((unit>>7)^(unit>>17))&63);
}
inline bool running(const Header* h) {
    return h && h->magic==0x34304457 && h->version==104 && h->pid==GetCurrentProcessId() &&
        h->ready==1 && h->enabled!=0 && DWORD(GetTickCount()-DWORD(h->heartbeat))<5000;
}
inline bool active(const Candidate& c) {
    return (permitted[c.seat].load(std::memory_order_acquire)&(1u<<c.part)) &&
           generation[c.seat].load(std::memory_order_acquire)==c.generation;
}
inline bool validSource(const Candidate& c) {
    return active(c) && ownerCurrent(c.owner) && !workBusy(c.owner) &&
        partCurrent(c.owner,c.part,c.piece);
}
bool validateQuery(const Binding& binding,Addr query,unsigned* index) {
    const auto& c=binding.source;auto& p=c.piece;
    __try {
        if(!query || query<p.rows || (query-p.rows)%80 || (query-p.rows)/80>=p.count ||
           !validSource(c) || get<Addr>(p.resource,0x400)!=binding.names ||
           get<unsigned>(p.resource,0xe4)!=binding.materials)return false;
        *index=unsigned((query-p.rows)/80);
        const auto& m=binding.profile->meshes[*index];
        if(get<uint16_t>(query,2)!=m.vertices || get<uint16_t>(query,4)!=m.group ||
           get<uint16_t>(query,6)!=m.material || get<uint16_t>(query,8)!=m.lod ||
           get<unsigned>(query,32)!=m.indices)return false;
        // Resource addresses, rows and their sizes may be reused while the
        // material string changes. Never hide an unrelated replacement.
        if(m.hide && (m.material>=binding.profile->materialNames.size() ||
           std::strncmp(reinterpret_cast<const char*>(binding.names+128ull*m.material),
               binding.profile->materialNames[m.material].c_str(),128)))return false;
        char path[72]{};
        return readPath(p.resource,path,sizeof(path)) && !std::strcmp(path,p.path);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool filter(const Table& t,Addr unit,Addr query,bool visible,Clock now) {
    if((now>t.built && now-t.built>1500) || (t.online && !running(header.load(std::memory_order_acquire))))return visible;
    auto b=t.find(unit);
    if(!b || !b->profile || b->profile->state!=VariantState::Matched ||
       b->profile->meshes.size()!=b->source.piece.count)return visible;
    unsigned index{};
    if(!validateQuery(*b,query,&index))return visible;
    auto& hits=*b->hits;
    hits.tested.store(now,std::memory_order_relaxed);
    hits.checks.fetch_add(1,std::memory_order_relaxed);
    bool hide=b->profile->meshes[index].hide;
    // During initial registration or a missed PartsV1 refresh we only have
    // the final upstream result. A disk mask cannot distinguish a controller's
    // explicit "show" from an ordinary visible mesh. Leave arbitration to AVM.
    const bool filterHere=b->addFilter && !(t.online && t.controllerFirst) &&
                          now>=hits.delegatedUntil.load(std::memory_order_relaxed);
    hits.lastOff[index].store(!visible || (hide && filterHere)?now:0,std::memory_order_relaxed);
    if(!visible){
        if(hide)hits.alreadyOff.store(now,std::memory_order_relaxed);
        return false;
    }
    if(!hide || !filterHere) {
        hits.shown.store(now,std::memory_order_relaxed);
        return true;
    }
    hits.effective.store(now,std::memory_order_relaxed);
    hits.suppressed.fetch_add(1,std::memory_order_relaxed);
    return false;
}
// At +14 the original caller consumes AL after all visibility providers.
// RDI / RBP still hold this unit and mesh. Preserve all original hide decisions.
bool applyAfter(Addr unit,Addr query,bool visible) {
    if(!(buckets.load(std::memory_order_relaxed)&bucket(unit)))return visible;
    static thread_local uint64_t cached{};
    static thread_local std::shared_ptr<const Table> view;
    auto mark=publication.load(std::memory_order_acquire);
    if(cached!=mark){view=published.load(std::memory_order_acquire);cached=mark;}
    return view?filter(*view,unit,query,visible,GetTickCount64()):visible;
}
void afterQuery(SafetyHookContext& ctx) {
    if(!applyAfter(ctx.rdi,ctx.rbp,(ctx.rax&0xff)!=0))ctx.rax&=~Addr(0xff);
}
// Steam 421810 actually dispatches hunter meshes through the two game class
// tables below. Call the existing provider once and consume its result, in
// the same order as the direct path. The native objects and all other 264
// tables stay intact. Never substitute the face or alter a shared resource.
using Query=bool(__fastcall*)(Addr,Addr,Addr,Addr);
std::atomic<Query> priorQuery{};
bool __fastcall hunterQuery(Addr unit,Addr arg,Addr mesh,Addr pass) {
    auto next=priorQuery.load(std::memory_order_acquire);
    return applyAfter(unit,mesh,next(unit,arg,mesh,pass));
}
bool installSlot(Addr* slot,Addr expected,Addr replacement) {
    DWORD before{};
    if(!VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&before))return false;
    auto value=InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(slot),
        reinterpret_cast<void*>(replacement),reinterpret_cast<void*>(expected));
    DWORD old{};VirtualProtect(slot,sizeof(*slot),before,&old);
    return reinterpret_cast<Addr>(value)==expected;
}
bool installDispatch(Addr game,bool wd) {
    auto unit=reinterpret_cast<Addr*>(game+0x34a7560+0x188);
    auto body=reinterpret_cast<Addr*>(game+0x34a6d18+0x188);
    auto wrapper=reinterpret_cast<Addr>(hunterQuery);
    if(*unit==wrapper && *body==wrapper)return true;
    auto old=*unit;
    if(!old || *body!=old || old==wrapper)return false;
    if(wd){
        // Both already point to the same active WorldDiff provider. Fail
        // closed on other providers and when its mapping is not ready.
        MEMORY_BASIC_INFORMATION mb{};
        if(!running(header.load()) || !VirtualQuery(reinterpret_cast<void*>(old),&mb,sizeof(mb)) ||
           mb.Type!=MEM_IMAGE || mb.AllocationBase!=GetModuleHandleW(L"WorldDiff.dll"))return false;
    }else if(old!=game+0x222fc90)return false;
    priorQuery.store(reinterpret_cast<Query>(old),std::memory_order_release);
    if(!installSlot(unit,old,wrapper))return false;
    if(installSlot(body,old,wrapper))return true;
    installSlot(unit,wrapper,old);
    return false;
}
void publish(std::shared_ptr<const Table> fresh) {
    auto mask=fresh?fresh->bucket:0;
    published.store(std::move(fresh),std::memory_order_release);
    publication.fetch_add(1,std::memory_order_release);
    buckets.store(mask,std::memory_order_release);
}
void connectWorldDiff() {
    if(header.load())return;
    auto name=L"Local\\WorldDiff104_"+std::to_wstring(GetCurrentProcessId());
    auto mapping=OpenFileMappingW(FILE_MAP_READ,FALSE,name.c_str());
    if(!mapping)return;
    auto result=static_cast<const Header*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,sizeof(Header)));
    CloseHandle(mapping);
    if(result){
        if(result->magic==0x34304457 && result->version==104 && result->pid==GetCurrentProcessId())
            header.store(result,std::memory_order_release);
        else UnmapViewOfFile(result);
    }
}
bool installConsumer(Addr game,bool wd) {
    if(consumer)return installDispatch(game,wd);
    // Let WorldDiff install its original CALL first. Only the unmodified five
    // bytes *after* that CALL are ours. Never modify any other plugin's code.
    if(wd && !running(header.load()))return false;
    unsigned char code[19]{};SIZE_T got{};
    auto p=game+0x26dc304;
    if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(p),code,sizeof(code),&got)
        || got!=sizeof(code))return false;
    constexpr unsigned char prefix[]={0x49,0x8b,0xd9,0x49,0x8b,0xe8,0x48,0x8b,0xf9};
    constexpr unsigned char direct[]={0xe8,0x7e,0x39,0xb5,0xff};
    constexpr unsigned char tail[]={0x0f,0xb6,0xf0,0x84,0xc0};
    if(std::memcmp(code,prefix,sizeof(prefix)) || std::memcmp(code+14,tail,sizeof(tail)) ||
       (wd?code[9]!=0xe9:std::memcmp(code+9,direct,sizeof(direct))!=0))return false;
    auto hook=SafetyHookMid::create(reinterpret_cast<void*>(p+14),afterQuery,SafetyHookMid::StartDisabled);
    if(!hook || hook->original_bytes().size()!=5)return false;
    consumer=std::move(*hook);
    if(!consumer.enable()){consumer.reset();return false;}
    log("Hunter WDP: final visibility consumer ready");
    auto both=installDispatch(game,wd);
    if(both)log("Hunter WDP: armor and body dispatch ready");
    return both;
}
bool copyMemory(Addr p,void* dest,size_t bytes) {
    SIZE_T count{};
    return p>=0x10000 && p<0x00007fffffff0000ull && bytes>0 && bytes<=65535*128 &&
        ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(p),dest,bytes,&count) && count==bytes;
}
struct Asset {
    std::string path;
    Addr resource{},rows{},names{};
    unsigned count{},materials{};
    auto operator<=>(const Asset&) const=default;
};
bool identify(const Candidate& c,Asset& a) {
    auto& p=c.piece;
    if(!validSource(c))return false;
    a.path=p.path;a.resource=p.resource;a.rows=p.rows;a.count=p.count;
    return copyMemory(p.resource+0x400,&a.names,sizeof(a.names)) && a.names &&
        copyMemory(p.resource+0xe4,&a.materials,sizeof(a.materials)) && a.materials && a.materials<=65535;
}
ProfilePtr snapshotProfile(const Candidate& c,const Asset& a,const std::string& text,bool startup) {
    std::vector<unsigned char> names(a.materials*128),mesh(a.count*80);
    if(!copyMemory(a.names,names.data(),names.size()) || !copyMemory(a.rows,mesh.data(),mesh.size()))return {};
    Asset after;
    if(!identify(c,after) || a!=after)return {};
    return std::make_shared<const HunterProfile>(resolveProfile(a.path,text,names,mesh,startup));
}
struct File {
    fs::file_time_type modified{};
    uintmax_t size{};
    Clock checked{},seen{},missing{};
    bool startup{};
    std::string text;
    uint64_t revision{};
};
bool readPreset(const fs::path& path,File& f,Clock now) {
    f.seen=now;
    std::error_code ec;
    auto stamp=fs::last_write_time(path,ec);
    auto size=ec?0:fs::file_size(path,ec);
    if(ec || !size || size>8*1024*1024){
        if(!f.missing)f.missing=now;
        if(now-f.missing<250 && !f.text.empty())return true;
        f.text.clear();return false;
    }
    f.missing=0;
    if(f.modified==stamp && f.size==size && !f.text.empty() && now-f.checked<3000)return true;
    std::ifstream input(path,std::ios::binary);
    std::string next(static_cast<size_t>(size),'\0');
    if(!input.read(next.data(),size) || fs::last_write_time(path,ec)!=stamp || ec ||
        fs::file_size(path,ec)!=size || ec)return !f.text.empty();
    const bool startup=startupProfile(path.stem().string());
    if(fs::last_write_time(path,ec)!=stamp || ec)return !f.text.empty();
    // The default is applied only to the version seen at process startup.
    // Saving the same working bytes again can change that decision.
    if(next!=f.text || startup!=f.startup){
        f.text=std::move(next);f.startup=startup;++f.revision;
    }
    f.checked=now;f.modified=stamp;f.size=size;
    return true;
}
struct CacheEntry {
    ProfilePtr value;
    uint64_t revision{};
    Clock checked{},seen{};
    uint64_t outfit{};
};
struct Reader {
    std::map<Asset,CacheEntry> cache;
    std::map<std::string,File> files;
    std::shared_ptr<Table> build(const Request& request,const fs::path& folder,bool online,Clock now,
                                  const Table* last,bool emitLog=true) {
        auto next=std::make_shared<Table>();
        next->built=now;next->online=online;
        std::map<std::string,bool> checked;
        for(auto& c:request.items){
            auto scope=std::string(c.piece.path+11,10);
            auto& file=files[scope];
            if(!checked.contains(scope))checked[scope]=readPreset(folder/(scope+".wdp"),file,now);
            if(!checked[scope])continue;
            Asset asset;
            if(!identify(c,asset))continue;
            auto& found=cache[asset];
            auto version=hot::revision(c.piece.path);
            if(found.outfit!=version){found={};found.outfit=version;}
            found.seen=now;
            if(!found.value || found.revision!=file.revision || now-found.checked>2000){
                auto value=snapshotProfile(c,asset,file.text,file.startup);
                if(!value){found={};continue;}
                // Hold the last good result only for the same verified asset.
                // Retry on the next file revision or periodic geometry check.
                if(value->state==VariantState::Error && found.value &&
                   found.value->state==VariantState::Matched)value=found.value;
                if(!found.value || found.revision!=file.revision || value->stamp!=found.value->stamp ||
                   value->state!=found.value->state) {
                    if(emitLog)log("Hunter WDP "+asset.path+" state="+std::to_string(int(value->state))+
                        " meshes="+std::to_string(value->meshes.size())+" hidden="+std::to_string(value->hidden));
                    found.value=std::move(value);
                }
                found.revision=file.revision;found.checked=now;
            }
            Binding b{c,asset.names,asset.materials,found.value,{},!online || c.gap};
            b.outfit=version;
            next->items.push_back(std::move(b));
        }
        // If WorldDiff could not admit a whole remote scope, only the
        // independently verified parts of that same actor may use our fallback.
        for(auto& b:next->items)if(!b.source.owner.local() && !b.addFilter){
            for(auto& other:next->items)if(other.source.seat==b.source.seat && other.source.part!=0 &&
                !std::strncmp(b.source.piece.path+11,other.source.piece.path+11,10) &&
                other.profile->state!=VariantState::Matched){b.addFilter=true;break;}
        }
        for(auto& b:next->items){
            const auto& c=b.source;
            const auto* prior=last?last->find(c.piece.unit):nullptr;
            if(prior && prior->outfit==b.outfit && prior->source.same(c) && prior->names==b.names && prior->materials==b.materials &&
               prior->profile->stamp==b.profile->stamp){
                b.serial=prior->serial;
                if(prior->profile==b.profile && prior->addFilter==b.addFilter){
                    b.hits=prior->hits;b.baseline=prior->baseline;
                }else if(prior->hits && b.addFilter && prior->addFilter){
                    b.hits=std::make_shared<Hits>(*b.profile);
                    b.hits->delegatedUntil.store(prior->hits->delegatedUntil.load());
                }
            }else b.serial=parts::nextSerial();
            if(!b.hits)b.hits=std::make_shared<Hits>(*b.profile);
            if(!b.baseline && b.addFilter && b.profile->state==VariantState::Matched){
                auto mask=std::make_shared<parts::Mask>();
                mask->reserve(b.profile->meshes.size());
                for(auto& m:b.profile->meshes)mask->push_back(m.hide);
                b.baseline=std::move(mask);
            }
        }
        std::sort(next->items.begin(),next->items.end(),[](auto& a,auto& b){return a.source.piece.unit<b.source.piece.unit;});
        for(auto& b:next->items)if(b.profile->state==VariantState::Matched)next->bucket|=bucket(b.source.piece.unit);
        std::erase_if(cache,[&](auto& pair){return now-pair.second.seen>4000;});
        std::erase_if(files,[&](auto& pair){return now-pair.second.seen>4000;});
        return next;
    }
};
struct VisibilitySettings {
    bool enabled=true,controllerFirst=false;
};
VisibilitySettings visibilitySettings(const fs::path& root,bool controllerLoaded) {
    std::ifstream f(root/L"Settings.cfg");
    if(!f)return {};
    std::string name,key;int ver{};bool on{};
    if(!(f>>name>>ver>>key>>on) || name!="WorldDiffSettings" || key!="SET" || !on)return {false};
    if(!controllerLoaded || ver<129 || ver>132)return {};
    // WorldDiff Settings 129..132, SET column 12. Read only this line and
    // require an explicit opt-out. Column 9 may be the literal "+0".
    char rest[512]{};
    if(!f.getline(rest,sizeof(rest)))return {};
    std::istringstream line(rest);
    std::string token;
    for(int i=2;i<=11;i++)if(!(line>>token))return {};
    return {true,bool(line>>token) && token=="0"};
}
void worker() {
    Reader cache;
    auto root=nativeRoot/L"plugins"/L"WorldDiff";
    bool warned=false;
    for(;;){
        try {
            auto r=requested.load(std::memory_order_acquire);
            if(r && !r->items.empty()){
                bool online=GetModuleHandleW(L"WorldDiff.dll")!=nullptr;
                if(online)connectWorldDiff();
                const bool controller=online && (GetModuleHandleW(L"visual_controller_v5.dll") ||
                                                 GetModuleHandleW(L"MHWI-VisualControllerExtended.dll"));
                auto settings=online && !running(header.load())?VisibilitySettings{false}:visibilitySettings(root,controller);
                if(settings.enabled){
                    auto previous=published.load();
                    auto fresh=cache.build(*r,root/L"Presets",online,GetTickCount64(),previous.get());
                    fresh->controllerFirst=settings.controllerFirst;
                    if(fresh->bucket && !installConsumer(r->base,online) && !warned){
                        log("Hunter WDP: unrecognized visibility consumer, observation only");warned=true;
                    }
                    publish(std::move(fresh));
                }else if(published.load())publish({});
            } else {
                if(published.load())publish({});
                if(!cache.files.empty() || !cache.cache.empty())cache={};
            }
        } catch(const std::exception&){publish({});}
        Sleep(requested.load() && parts::connected.load()?80:160);
    }
}
bool readsFace(const Observation& r) {
    __try {return get<Addr>(r.owner.gear,0x300)!=r.parts[0].unit;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool needsSupplement(const Observation& self,const Observation& target,int part) {
    if(!part)return readsFace(target);
    if(target.owner.local())return false;
    bool common=false,partial=false;
    auto scope=target.parts[part].path+11;
    for(int i=1;i<5;i++){
        if(self.parts[i].ready && !std::strncmp(scope,self.parts[i].path+11,10))common=true;
        auto& p=target.parts[i];auto& l=self.parts[i];
        if(p.ready && !std::strncmp(scope,p.path+11,10) &&
           (!l.ready || std::strcmp(p.path,l.path)))partial=true;
    }
    return common && partial;
}
void feedback(const Table* table,const Candidate& c,HunterView& v,Clock now) {
    if(!table || (now>table->built && now-table->built>1500) || (table->online && !running(header.load())))return;
    auto b=table->find(c.piece.unit);if(!b || !b->source.same(c))return;
    unsigned bit=1u<<c.part;
    v.preset|=bit;
    if(b->profile->state==VariantState::Unlisted){v.unlisted|=bit;return;}
    if(b->profile->state!=VariantState::Matched){v.invalid|=bit;return;}
    v.matched|=bit;
    auto recent=[now](const std::atomic<Clock>& stamp){
        auto t=stamp.load(std::memory_order_relaxed);
        return t && (t>=now || now-t<1250);
    };
    if(recent(b->hits->tested))v.queried|=bit;
    if(recent(b->hits->effective))v.hidden|=bit;
    const auto& live=b->hits->target;
    auto useLive=live.size()==b->profile->meshes.size() && now<b->hits->delegatedUntil.load();
    if(!useLive && !b->profile->hidden)return;
    unsigned count=0,expected=0;
    for(size_t i=0;i<b->profile->meshes.size();i++){
        if(!(useLive?bool(live[i]):b->profile->meshes[i].hide))continue;
        ++expected;
        if(recent(b->hits->lastOff[i]))++count;
    }
    if(!expected)return;
    v.expected|=bit;
    if(count==expected)v.verified|=bit;
    else if(count)v.partial|=bit;
}
Request gather(Addr base,const std::array<Observation,16>& observed,RosterView& views,Clock now,const Table* table) {
    Request out;out.base=base;
    for(int k=0;k<16;k++){
        auto& v=views.rows[k];auto& actor=observed[k];
        v.preset=v.matched=v.queried=v.hidden=v.invalid=v.unlisted=v.expected=v.partial=v.verified=0;
        unsigned mask=0;
        if(views.self>=0 && v.generation && !v.unreadable && !v.loading &&
           actor.presence==Presence::Present && observed[views.self].presence==Presence::Present) {
            for(int i=0;i<5;i++) {
                unsigned bit=1u<<i;
                // WorldDiff's legacy head slot can be the face, even for an
                // unmodified hunter. With the V1 renderer register the verified
                // helmet independently. This grants no ownership over equipment.
                const bool nativeHead=i==0 && parts::connected.load() && readsFace(actor);
                if((v.policy[i]==-1 && !nativeHead) || !(v.finished&v.ready&bit) || !actor.parts[i].ready)continue;
                bool unique=true;
                for(int j=0;j<16 && unique;j++)if(j!=k && observed[j].presence==Presence::Present)
                    for(auto& p:observed[j].parts)if(p.unit==actor.parts[i].unit){unique=false;break;}
                if(!unique)continue;
                Candidate c{actor.owner,actor.parts[i],v.generation,k,i,needsSupplement(observed[views.self],actor,i)};
                feedback(table,c,v,now);
                out.items.push_back(c);mask|=bit;
            }
        }
        if(generation[k].load()!=v.generation){
            permitted[k].store(0,std::memory_order_release);
            generation[k].store(v.generation,std::memory_order_release);
        }
        permitted[k].store(mask,std::memory_order_release);
    }
    return out;
}
}
void appendParts(parts::Batch& batch,ULONGLONG now){
    auto t=published.load(std::memory_order_acquire);
    if(!batch.api || !t || !t->online || (now>t->built && now-t->built>1500) || !running(header.load()))return;
    for(auto& b:t->items){
        auto& c=b.source;
        if(!b.addFilter || !b.baseline || !validSource(c))continue;
        auto e=batch.add(c.owner.actor,c.piece.unit,c.piece.resource,b.serial,unsigned(c.part),
                         c.owner.local()?parts::Self:parts::Peer,c.piece.path,b.profile->stamp,b.baseline);
        if(e && batch.target(*e)){
            b.hits->target=batch.result;
            b.hits->delegatedUntil.store(now+350,std::memory_order_release);
        }
    }
}
void updateVariants(Addr base,const std::array<Observation,16>& observed,RosterView& views) {
    // Also observe a fully native local outfit. It may have no hunter
    // rule at all while providing live visibility to an NPC.
    const auto now=GetTickCount64();
    if(now<npcLive::wanted.load(std::memory_order_relaxed)){
        npcLive::Local local{};
        local.tick=now;
        if(views.self>=0 && views.self<16){
            const auto& me=observed[views.self];
            if(me.presence==Presence::Present && me.owner.local() && !me.busy && ownerCurrent(me.owner)){
                for(int i=0;i<5;i++){
                    const auto& p=me.parts[i];
                    if(!p.ready || !p.resource || !p.rows || !p.count || !partCurrent(me.owner,i,p))continue;
                    bool unique=true;
                    for(int j=0;j<16 && unique;j++)if(j!=views.self){
                        if(observed[j].presence==Presence::Unknown){unique=false;break;}
                        if(observed[j].presence!=Presence::Present)continue;
                        for(const auto& other:observed[j].parts)if(p.resource==other.resource){unique=false;break;}
                    }
                    if(unique)local.parts[i]={p.resource,p.rows,p.count,p.path};
                }
            }
        }
        std::lock_guard guard(npcLive::localLock);
        npcLive::observed=std::move(local);
    }
    auto table=published.load();
    auto next=gather(base,observed,views,GetTickCount64(),table.get());
    if(next.items.empty()){requested.store({});return;}
    auto prior=requested.load(std::memory_order_acquire);
    if(!prior || prior->base!=next.base || prior->items.size()!=next.items.size() ||
       !std::equal(prior->items.begin(),prior->items.end(),next.items.begin(),[](auto& a,auto& b){
           return a.same(b) && a.piece.equip==b.piece.equip && a.piece.layer==b.piece.layer;
       }))requested.store(std::make_shared<const Request>(std::move(next)),std::memory_order_release);
    if(!workerLaunched.exchange(true)){
        try{std::thread(worker).detach();}
        catch(const std::exception&){workerLaunched=false;}
    }
}
}
