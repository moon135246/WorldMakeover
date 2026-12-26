// Isolated D3D12 WARP. No game files, input, windows, or injected DLLs.
#include "../src/MeshWatch.h"
#include "../src/WorldUploadHeap/WorldUploadHeap.cpp"
#include <dxgi1_4.h>
#include <stdexcept>
#include <cstdio>
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"d3d12.lib")

using namespace wm::mesh;
extern "C" unsigned testStats(bool);
extern "C" Buffer* foreignBuffer(Buffer*);
extern "C" Queue* setupProxy(Queue*,ID3D12Device*,unsigned);

static void check(bool ok,const char* what) {
    if(!ok)throw std::runtime_error(what);
}
// Forwarding resource with selectable GetDevice behavior. No game or hooks.
struct UploadChild {
    ID3D12Resource* child;
    HRESULT unknown;
    bool wrongIdentity=false;
    HRESULT GetDevice(REFIID id,void** out){
        *out=nullptr;
        if(id==__uuidof(IUnknown)){
            if(unknown==S_FALSE)return S_OK; // malformed success without a pointer
            if(unknown!=S_OK)return unknown;
            if(wrongIdentity)return child->QueryInterface(id,out);
        }
        return child->GetDevice(id,out);
    }
};
static void uploadChecks(IDXGIFactory4* factory,ID3D12Device* device,bool hardware){
    using namespace worldheap;
    const auto id=device->GetAdapterLuid();
    LUID other=id;other.HighPart^=1;
    DXGI_ADAPTER_DESC1 desc{};
    ComPtr<IDXGIAdapter3> adapter;
    bool fallback=false;
    check(budgetAdapter(factory,factory,id,adapter,desc,fallback)&&!fallback,"by LUID");
    if(hardware){
        adapter.Reset();
        check(budgetAdapter(factory,nullptr,id,adapter,desc,fallback)&&fallback,"factory1 fallback");
    }
    adapter.Reset();
    check(!budgetAdapter(factory,nullptr,other,adapter,desc,fallback),"wrong LUID");
    check(!budgetAdapter(factory,factory,{},adapter,desc,fallback),"unknown LUID");
    for(auto flags:{D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE}){
        Arena a;a.device=device;a.capturedBytes=2*1024*1024;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;
        heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC r={D3D12_RESOURCE_DIMENSION_BUFFER,0,a.capturedBytes,1,1,1,
            DXGI_FORMAT_UNKNOWN,{1,0},D3D12_TEXTURE_LAYOUT_ROW_MAJOR,flags};
        check(SUCCEEDED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&r,
              D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&a.old)))&&a.verify()==2,"old upload");
        void* mapped{};
        check(SUCCEEDED(a.old->Map(0,nullptr,&mapped))&&mapped,"map old");
        a.map=reinterpret_cast<uintptr_t>(mapped);
        const char* step{};
        Candidate next;
        check(SUCCEEDED(next.prepare(a,4,step))&&next.ownership==Ownership::direct&&
              next.map&&next.map!=mapped&&next.resource->GetDesc().Width==4*MiB,"prepare upload");
        UploadChild x{a.old.Get(),E_NOINTERFACE},y{next.resource.Get(),E_NOINTERFACE};
        check(owners(&x,&y,id)==Ownership::typed,"typed proxy");
        check(owners(&x,&y,other)==Ownership::mismatch,"proxy reports different adapter");
        y.unknown=S_OK;
        check(owners(&x,&y,id)==Ownership::typed,"mixed proxy");
        y.wrongIdentity=true;
        check(owners(&x,&y,id)==Ownership::mismatch,"typed fallback cannot override a conflicting ID");
        x.unknown=S_OK;
        check(owners(&x,&y,id)==Ownership::mismatch,"direct conflict on same adapter");
        y.wrongIdentity=false;
        x.unknown=S_FALSE;
        check(owners(&x,&y,id)==Ownership::mismatch,"null identity");
        x.unknown=E_FAIL;
        check(owners(&x,&y,id)==Ownership::mismatch,"query error");
        check(owners(&x,&x,id)==Ownership::mismatch,"resource reused");
        check(a.old->GetDesc().Width==2*MiB,"old retained");
        a.old->Unmap(0,nullptr);
    }
    auto m=worldheap::hardware(device);
    if(hardware)check(m.known,"device budget");
    printf("PASS upload proxies hardware=%d ram=%llu free=%llu commit=%llu shared=%llu local=%llu ceiling=%d\n",
           int(hardware),m.ram,m.free,m.commit,m.sharedFree,m.localFree,choose(m,0).ceiling);
}
static ComPtr<Buffer> makeData(ID3D12Device* device){
    ComPtr<Buffer> data;
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=256;desc.SampleDesc.Count=desc.Height=desc.DepthOrArraySize=desc.MipLevels=1;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check(SUCCEEDED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
          D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&data))),"source");
    unsigned char* p{};
    check(SUCCEEDED(data->Map(0,nullptr,reinterpret_cast<void**>(&p))) && p,"upload");
    for(unsigned i=0;i<256;i++)p[i]=static_cast<unsigned char>(i);
    data->Unmap(0,nullptr);
    return data;
}
static Stream slice(Buffer* p,unsigned offset,unsigned length){
    return {0,0,p,p->GetGPUVirtualAddress()+offset,length,offset,true};
}
int main(int argc,char** argv) try {
    const bool hardware=argc==2 && !strcmp(argv[1],"--hardware");
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D12Device> d;
    ComPtr<Queue> queue;
    D3D12_COMMAND_QUEUE_DESC config{};
    check(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(hardware?factory->EnumAdapters1(0,&adapter):factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) &&
        SUCCEEDED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&d))) &&
        SUCCEEDED(d->CreateCommandQueue(&config,IID_PPV_ARGS(&queue))),"device or queue");
    DXGI_ADAPTER_DESC1 desc{};
    check(SUCCEEDED(adapter->GetDesc1(&desc)) && (!hardware || !(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)),"adapter");
    std::printf("adapter %04x:%04x hardware=%d\n",desc.VendorId,desc.DeviceId,int(hardware));
    uploadChecks(factory.Get(),d.Get(),hardware);
    auto data=makeData(d.Get());
    Layout layout;layout.vb=96;layout.ib=12;
    View original{};
    original.vertex=slice(data.Get(),8,96);
    original.index=slice(data.Get(),160,12);
    auto run=[&](int scenario,bool success) {
        auto v=original;
        v.queue=scenario<0?queue.Get():setupProxy(queue.Get(),d.Get(),scenario);
        if(scenario==7)v.index=slice(data.Get(),16,12);
        if(scenario==8)v.vertex.address++;
        if(scenario==9)v.index=slice(data.Get(),252,12);
        if(scenario==10 || scenario==11)v.index.resource=foreignBuffer(data.Get());
        if(scenario==11)v.vertex.resource=v.index.resource;
        {
            Readback read;
            bool started=read.start(v,layout);
            check(started==success,"unexpected readback decision");
            if(started){
                check(read.queue.Get()==v.queue,"unwrapped the queue");
                check(read.viaChild==(scenario>=0),"wrong device path");
                auto due=GetTickCount64()+10000;
                while(!read.ready() && GetTickCount64()<due)Sleep(1);
                check(read.marked && read.fence->GetCompletedValue()==1,"queue signal");
                unsigned char* p{};
                check(SUCCEEDED(read.dest->Map(0,nullptr,reinterpret_cast<void**>(&p))) && p,"readback");
                for(unsigned i=0;i<layout.total();i++)check(p[i]==(i<96?i+8:i+64),"readback bytes");
                D3D12_RANGE empty{};read.dest->Unmap(0,&empty);
            }
        }
        if(scenario>=0)check(testStats(false)==unsigned(success) && testStats(true)==0,"submission count or leak");
        std::printf("PASS scenario %d submitted=%u bytes=%u\n",scenario,unsigned(success),success?layout.total():0);
    };
    run(-1,true); // plain queue
    run(0,true);  // wrapped device, native resources
    run(1,false); // successful null GetDevice
    run(2,false); // successful null allocation
    run(3,true);  // interface alias, same controlling COM identity
    run(4,false); // alias with a different identity
    run(5,false); // COPY queue
    run(6,false); // null list
    run(7,false); // overlapping slices
    run(8,false); // mismatched VA
    run(9,false); // past end
    run(10,false); // mismatched VB and IB owners
    run(11,false); // both owners wrong, same GPU address and buffer size
    return 0;
} catch(const std::exception& e) {
    std::fprintf(stderr,"FAIL: %s\n",e.what());return 1;
}
