#pragma once
#include "MeshLayout.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <future>
#include <chrono>

// Ownership and queue work stay on the game thread. Workers only see a
// sanitized relative asset name, a retained READBACK or immutable row data.
namespace wm::mesh {
using Microsoft::WRL::ComPtr;
using Buffer=ID3D12Resource;
using Queue=ID3D12CommandQueue;
struct Stream {
    Addr wrapper{},backing{};
    Buffer* resource{};
    UINT64 address{};
    unsigned length{},offset{};
    bool pooled{};
    bool operator==(const Stream&)const=default;
};
struct View {
    Addr model{},table{};
    unsigned count{};
    Queue* queue{};
    Stream vertex,index;
    bool operator==(const View&)const=default;
};
inline bool stream(Addr model,size_t offset,Stream& s,unsigned bytes,Addr renderer) {
    s.wrapper=get<Addr>(model,offset);
    if(!s.wrapper || !(s.backing=get<Addr>(s.wrapper,0x60)))return false;
    s.length=get<unsigned>(s.backing,0x10);
    s.resource=get<Buffer*>(s.backing,0x20);
    // Small streams share a renderer buffer. Both the byte range and its
    // independently recorded GPU address must match before any copy.
    s.pooled=!s.resource;
    s.offset=s.pooled?get<unsigned>(s.backing,0x28):0;
    if(s.pooled)s.resource=get<Buffer*>(renderer,0x1440);
    s.address=get<UINT64>(s.backing,0x40);
    return s.resource && s.address && s.length && s.length<=maxGeometry && (!bytes || s.length==bytes);
}
inline bool identify(Addr base,const Group& group,View& v) noexcept {
    __try{
        Addr model=group.model;
        char path[128]{};
        if(!model || !hunter::readPath(model,path,sizeof(path)) || group.path!=path ||
           !(v.count=get<unsigned>(model,0xd0)) || v.count>8192 || !(v.table=get<Addr>(model,0xc8)))return false;
        auto singleton=get<Addr>(base,0x51c4480);
        if(!singleton || get<Addr>(singleton,0)!=base+0x31e2e70)return false;
        auto renderer=get<Addr>(singleton,0x78);
        if(!renderer || !get<Addr>(renderer,0x1470) || !(v.queue=get<Queue*>(renderer,0x20)))return false;
        v.model=model;
        auto vb=get<unsigned>(model,0x100);
        return vb && stream(model,0x110,v.vertex,vb,renderer) && stream(model,0x108,v.index,0,renderer) &&
           get<Addr>(v.index.wrapper,0)==base+0x354d8b0 && get<Addr>(v.index.backing,0)==base+0x3539990 &&
           get<Addr>(v.vertex.wrapper,0)==base+0x354d158 && get<Addr>(v.vertex.backing,0)==base+0x3539948;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool matches(const View& v,const Layout& layout) noexcept {
    __try{
        if(layout.rows.empty() || v.vertex.length!=layout.vb || v.index.length<layout.ib ||
           v.index.length-layout.ib>3 || v.count!=layout.rows.size())return false;
        for(unsigned n=0;n<v.count;++n){
            auto live=rowAt(v.table+80ull*n);
            auto& disk=layout.rows[n];
            // WorldDiff may mask materials, LOD and draw count independently.
            if(live.count!=disk.count || live.stride!=disk.stride || live.offset!=disk.offset ||
               live.sub!=disk.sub || live.first!=disk.first || live.base!=disk.base)return false;
        }
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// A proxy may return a different interface pointer. Compare controlling
// IUnknown identities, never adapter names or LUIDs. Continue calling the
// game's original object, including its queue wrapper, on the verified path.
inline bool identical(IUnknown* a,IUnknown* b) {
    if(!a || !b)return false;
    if(a==b)return true;
    ComPtr<IUnknown> x,y;
    return SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&x))) && x &&
           SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(&y))) && x.Get()==y.Get();
}
template<class T> bool retain(T* p,ComPtr<T>& out) noexcept {
    __try{
        if(!p || FAILED(p->QueryInterface(IID_PPV_ARGS(&out))) || !out)return false;
        if(p==out.Get())return true;
        if(!identical(p,out.Get()))return false;
        out=p;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool deviceOf(ID3D12DeviceChild* child,ComPtr<ID3D12Device>& owner) {
    return child && SUCCEEDED(child->GetDevice(IID_PPV_ARGS(&owner))) && owner;
}
struct Readback {
    ComPtr<Queue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    ComPtr<Buffer> vertex,index,dest;
    bool marked{},viaChild{};
    bool same(const Stream& s,ComPtr<Buffer>& owned,ComPtr<ID3D12Device>& owner) {
        if(!retain(s.resource,owned) || !deviceOf(owned.Get(),owner))return false;
        auto desc=owned->GetDesc();
        return desc.Dimension==D3D12_RESOURCE_DIMENSION_BUFFER && s.length && s.length<=maxGeometry &&
               desc.Width>=UINT64(s.offset)+s.length && (s.pooled || (!s.offset && desc.Width<=s.length+65536)) &&
               s.address>s.offset && owned->GetGPUVirtualAddress()==s.address-s.offset;
    }
    bool start(const View& v,const Layout& layout) {
        const auto vb=layout.vb,ib=layout.ib,total=layout.total();
        if(!vb || !ib || vb!=v.vertex.length || ib>v.index.length ||
           (v.vertex.resource==v.index.resource && UINT64(v.vertex.offset)+vb>v.index.offset &&
            UINT64(v.index.offset)+v.index.length>v.vertex.offset))return false;
        ComPtr<ID3D12Device> vd,id;
        if(!retain(v.queue,queue) || queue->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT ||
           !deviceOf(queue.Get(),device) || !same(v.vertex,vertex,vd) || !same(v.index,index,id) ||
           !identical(vd.Get(),id.Get()))return false;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width=total;desc.Height=desc.SampleDesc.Count=1;desc.DepthOrArraySize=desc.MipLevels=1;
        desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        constexpr auto direct=D3D12_COMMAND_LIST_TYPE_DIRECT;
        if(FAILED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,
                                                  nullptr,IID_PPV_ARGS(&dest))) || !dest)return false;
        // Some queue devices wrap D3D12 while resources expose the underlying
        // device. Our own READBACK is created through this exact queue device.
        // Require both source buffers to agree with its owner before recording.
        ComPtr<ID3D12Device> dd;
        if(!deviceOf(dest.Get(),dd) || !identical(vd.Get(),dd.Get()))return false;
        viaChild=!identical(vd.Get(),device.Get());
        if(FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))) || !fence ||
           FAILED(device->CreateCommandAllocator(direct,IID_PPV_ARGS(&allocator))) || !allocator ||
           FAILED(device->CreateCommandList(0,direct,allocator.Get(),nullptr,IID_PPV_ARGS(&list))) || !list)return false;
        list->CopyBufferRegion(dest.Get(),0,vertex.Get(),v.vertex.offset,vb);
        list->CopyBufferRegion(dest.Get(),vb,index.Get(),v.index.offset,ib);
        if(FAILED(list->Close()))return false;
        ID3D12CommandList* commands[]={list.Get()};
        queue->ExecuteCommandLists(1,commands);
        marked=SUCCEEDED(queue->Signal(fence.Get(),1));
        return true;
    }
    bool ready(){
        if(FAILED(device->GetDeviceRemovedReason()))return true;
        if(!marked)marked=SUCCEEDED(queue->Signal(fence.Get(),1));
        return marked && fence->GetCompletedValue()>=1;
    }
};
inline Fault examine(ComPtr<Buffer> read,const Layout& layout) {
    void* ptr{}; D3D12_RANGE range{0,layout.total()},empty{};
    if(!read || FAILED(read->Map(0,&range,&ptr)) || !ptr)return {Fault::Invalid};
    auto fault=layout.inspect({static_cast<const unsigned char*>(ptr),layout.total()});
    layout.fingerprint({static_cast<const unsigned char*>(ptr),layout.total()},fault);
    read->Unmap(0,&empty);
    return fault;
}
inline int neutral(const Group& g) {
    for(int id:{2,1,5,6,4}){
        bool ok=true;
        for(auto& h:g.holders)if(h.hunter()){
            auto piece=armorId(int(h.slot),id);
            if(!piece || !suitable(piece,g.path[3]) || matchesPiece(piece,int(h.slot),g.path)){
                ok=false;break;
            }
            std::error_code ec;
            auto alt=armorPath(piece->model,int(h.slot),g.path[3]);
            if(fs::is_regular_file(nativeRoot/(alt+".mod3"),ec) ||
               (ec && ec!=std::errc::no_such_file_or_directory)){ok=false;break;}
        }
        if(ok)return id;
    }
    return -1;
}
inline std::string describe(const Group& g) {
    return " part="+std::to_string(g.holders.front().slot)+" roles="+std::to_string(g.roles())+
           " users="+std::to_string(g.holders.size())+" path="+g.path;
}
inline std::string location(Fault f){
    const char* why=f.state==Fault::Stretch?"long-edge":f.state==Fault::Link?"cross-link":
        f.state==Fault::Joint?"bone-index":f.index()?"index-range":"position-range";
    return std::string(f.index()?" IB ":" VB ")+why+" row="+std::to_string(f.row)+
        " offset="+std::to_string(f.offset)+" bits="+std::to_string(f.bits)+" disk="+std::to_string(f.original)+
        " delta="+std::to_string(f.changed)+"/"+std::to_string(f.window)+
        " tags="+std::to_string(f.before)+"/"+std::to_string(f.after);
}
inline bool overlaps(const Stream& a,const Stream& b){
    return a.address && b.address && a.length && b.length &&
        (a.address<=b.address?b.address-a.address<a.length:a.address-b.address<b.length);
}
struct Record {
    Group group;
    View view;
    uint64_t change{};
    Time due{};
    Fault first{};
    uint64_t stamp{};
    Time since{},sampled{};
    unsigned hits{},attempts{};
    bool suppressed{};
};
struct Work {
    uint64_t change{};
    Addr key{};
    std::future<Layout> disk;
    std::shared_ptr<Layout> layout;
    std::unique_ptr<Readback> flight;
    std::future<Fault> result;
};
template<class T> inline bool ready(std::future<T>& f) {
    return f.wait_for(std::chrono::milliseconds(0))==std::future_status::ready;
}
struct Watch {
    struct Review {
        uint64_t stamp{},change{};
        Time until{};
        bool detached{};
    };
    std::map<Addr,Record> records;
    std::map<std::string,Time> cooldown;
    std::map<std::string,Review> review;
    uint64_t serial{};
    Work job;
    unsigned reports{},rejected{},diagnostics{};
    bool reportedChild{};
    void trace(const Record& r,const std::string& message){
        if(diagnostics>=96)return;
        ++diagnostics;
        log("Mesh check: "+message+" epoch="+std::to_string(r.change)+describe(r.group));
    }
    void report(Record& rec,Fault f,Time now) {
        auto& g=rec.group;
        if(rec.first.bad() && now<rec.sampled+185){rec.due=rec.sampled+185;return;}
        rec.due=now+60000;
        if(f.state==Fault::Invalid){rec.first={};return;}
        const auto id=job.layout->stamp;
        auto audit=review.find(g.path);
        if(audit!=review.end() && !recovery().active(now)){
            const auto prior=audit->second;
            std::string verdict=prior.stamp!=id?"baseline changed":
                f.bad()?"fault persists":f.exact?"VB+IB equal to disk":"no structural fault, data differs";
            trace(rec,"post-reload "+verdict+" observedGap="+std::to_string(prior.detached)+
                " previousEpoch="+std::to_string(prior.change));
            review.erase(audit);
        }
        if(!f.bad()){
            if(rec.first.bad())trace(rec,"transient cleared");
            if(reports<40){
                log(std::string("Mesh check: ")+(f.exact?"VB+IB equal to disk":"geometry in range, data differs")+describe(g));
                ++reports;
            }
            rec.first={};rec.suppressed=false;return;
        }
        if(rec.suppressed && rec.stamp==id)return;
        rec.suppressed=false;
        if(!rec.first.bad() || rec.stamp!=id || now-rec.since>4000){
            rec.first=f;rec.stamp=id;rec.since=rec.sampled=now;rec.attempts=rec.hits=1;rec.due=now+185;
            trace(rec,"suspect"+location(f)+" stamp="+std::to_string(id));
            return;
        }
        // Exact repeats need two samples. For moving damage require three
        // consecutive independent reads of the same fault class and row.
        ++rec.attempts;
        rec.hits=f.state==rec.first.state && f.row==rec.first.row?rec.hits+1:1;
        if(rec.first!=f && rec.hits<3){
            if(rec.attempts>=4){
                rec.first={};rec.due=now+5000;trace(rec,"inconclusive, defer");return;
            }
            rec.first=f;rec.sampled=now;rec.due=now+185;
            trace(rec,"changing, confirm again"+location(f));return;
        }
        rec.first={};
        if(cooldown.contains(g.path)){
            rec.suppressed=true;
            trace(rec,"persistent during cooldown, no repeat reload"+location(f));return;
        }
        // Distinct game models can refer to the same pooled resource. An
        // overlapping slice cannot be retired by reloading just this group.
        for(auto& [model,other]:records)if(model!=g.model && rec.view.queue==other.view.queue){
            auto& s=f.index()?rec.view.index:rec.view.vertex;
            if(overlaps(s,other.view.vertex) || overlaps(s,other.view.index)){
                trace(rec,"other model shares affected range, defer");
                rec.due=now+5000;return;
            }
        }
        // Serialize independent recoveries, but coalesce all users of a
        // shared model. Never issue an assembly from a background thread.
        if(recovery().active(now)){rec.due=now+700;return;}
        auto alt=neutral(g);
        if(alt<0){log("Mesh check: no safe temporary piece"+describe(g));return;}
        recovery()={g,alt,now,now};
        cooldown[g.path]=now+30000;
        review[g.path]={id,rec.change,now+15000};
        rec.due=now+3000;
        rescanHunters.store(true);
        trace(rec,"confirmed, reload requested"+location(f));
    }
    bool pump(Time now){
        auto found=records.find(job.key);
        auto* r=found!=records.end() && found->second.change==job.change?&found->second:nullptr;
        if(job.disk.valid()){
            if(!ready(job.disk))return false;
            auto data=job.disk.get();
            if(!r || data.rows.empty())return true;
            if(!matches(r->view,data)){
                if(reports<40){log("Mesh check: unmatched layout"+describe(r->group));++reports;}
                return true;
            }
            job.layout=std::make_shared<Layout>(std::move(data));
            job.flight=std::make_unique<Readback>();
            if(!job.flight->start(r->view,*job.layout)){
                if(rejected<4){log("Mesh check: DX12 readback unavailable"+describe(r->group));++rejected;}
                job.flight.reset();return true;
            }
            if(job.flight->viaChild && !reportedChild){
                reportedChild=true;
                log("Mesh check: DX12 resource owner verified through queue-created readback");
            }
            return false;
        }
        if(job.flight){
            if(!job.flight->ready())return false;
            auto complete=std::move(job.flight);
            if(!r || !complete->marked || complete->fence->GetCompletedValue()!=1)return true;
            job.result=std::async(std::launch::async,[read=complete->dest,disk=job.layout]{
                return examine(read,*disk);
            });
            return false;
        }
        if(job.result.valid()){
            if(!ready(job.result))return false;
            auto result=job.result.get();
            if(r && matches(r->view,*job.layout))report(*r,result,now);
        }
        return true;
    }
    void tick(Addr base,Groups& groups,Time now) {
        recovery().advance(groups,now);
        std::erase_if(review,[&](auto& kv){
            if(now<kv.second.until)return false;
            if(diagnostics<96){++diagnostics;log("Mesh check: reload unverified path="+kv.first);}
            return true;
        });
        for(auto& [path,check]:review)
            if(std::none_of(groups.begin(),groups.end(),[&](auto& kv){return kv.second.path.empty() || kv.second.path==path;}))
                check.detached=true;
        std::erase_if(cooldown,[&](auto& kv){return now>=kv.second;});
        std::erase_if(records,[&](auto& kv){return !groups.contains(kv.first);});
        for(auto& [key,g]:groups){
            View view;
            if(g.holders.empty() || !allowedPath(g.path) || !identify(base,g,view)){
                records.erase(key);continue;
            }
            auto& r=records[key];
            if(r.view!=view || r.group!=g)r={std::move(g),view,++serial,now+240};
        }
        if(job.key){
            try{if(!pump(now))return;}catch(...){
                if(job.flight && job.flight->marked && !job.flight->ready())return;
            }
            job={};
        }
        Record* best=nullptr;
        for(auto& [_,rec]:records){
            if(now<rec.due)continue;
            if(!best || (rec.first.bad()!=best->first.bad()?rec.first.bad():rec.due<best->due))best=&rec;
        }
        if(!best)return;
        best->due=now+60000;
        job.change=best->change;job.key=best->view.model;
        job.disk=std::async(std::launch::async,[name=best->group.path,root=nativeRoot]{
            return loadLayout(root,name);
        });
    }
};
inline Watch& watch(){
    // Pin submitted lists through shutdown, even after a failed Signal.
    static auto* value=new Watch;
    return *value;
}
} // namespace wm::mesh
