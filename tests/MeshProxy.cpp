// Offline only. The queue returns a wrapped device. Its allocations are real
// WARP resources with a different IUnknown. Never load a third party overlay.
#define CINTERFACE
#include <d3d12.h>
#pragma comment(lib,"dxguid.lib")
#pragma comment(lib,"uuid.lib")

namespace {
ID3D12CommandQueueVtbl methods{};
ID3D12DeviceVtbl deviceMethods{};
ID3D12CommandQueue proxy{&methods},alias{&methods};
ID3D12Device proxyDevice{&deviceMethods},foreignDevice{&deviceMethods};
ID3D12CommandQueue* q{};
ID3D12Device* d{};
unsigned refs{},submits{},mode{};
using Queue=ID3D12CommandQueue;
using Device=ID3D12Device;
}
extern "C" unsigned testStats(bool objects){return objects?refs:submits;}
extern "C" Queue* setupProxy(Queue* queue,Device* device,unsigned scenario) {
    q=queue; d=device; mode=scenario; submits=0;
    methods.QueryInterface=[](Queue* self,REFIID id,void** out)->HRESULT{
        *out=nullptr;
        if(id==IID_IUnknown)*out=mode==4?self:&proxy;
        if(id==IID_ID3D12CommandQueue)*out=mode==3 || mode==4?&alias:&proxy;
        if(!*out)return E_NOINTERFACE;
        ++refs;return S_OK;
    };
    methods.AddRef=[](Queue*)->ULONG{return ++refs;};
    methods.Release=[](Queue*)->ULONG{return --refs;};
    methods.GetDesc=[](Queue*,D3D12_COMMAND_QUEUE_DESC* out){
        q->lpVtbl->GetDesc(q,out);
        if(mode==5)out->Type=D3D12_COMMAND_LIST_TYPE_COPY;
        return out;
    };
    methods.GetDevice=[](Queue*,REFIID id,void** out)->HRESULT{
        *out=nullptr;
        if(id!=IID_ID3D12Device)return E_NOINTERFACE;
        if(mode==1)return S_OK;
        *out=&proxyDevice;++refs;return S_OK;
    };
    methods.ExecuteCommandLists=[](Queue* self,UINT n,ID3D12CommandList*const* lists){
        submits+=self==&proxy?1:100;
        q->lpVtbl->ExecuteCommandLists(q,n,lists);
    };
    methods.Signal=[](Queue*,ID3D12Fence* fence,UINT64 value){return q->lpVtbl->Signal(q,fence,value);};
    deviceMethods.QueryInterface=[](Device* self,REFIID id,void** out)->HRESULT{
        *out=nullptr;
        if(id!=IID_IUnknown && id!=IID_ID3D12Device)return E_NOINTERFACE;
        *out=self;++refs;return S_OK;
    };
    deviceMethods.AddRef=[](Device*)->ULONG{return ++refs;};
    deviceMethods.Release=[](Device*)->ULONG{return --refs;};
    deviceMethods.CreateCommittedResource=[](Device*,const D3D12_HEAP_PROPERTIES* props,
        D3D12_HEAP_FLAGS flags,const D3D12_RESOURCE_DESC* desc,D3D12_RESOURCE_STATES state,
        const D3D12_CLEAR_VALUE* clear,REFIID id,void** out)->HRESULT{
        if(mode==2){*out=nullptr;return S_OK;}
        return d->lpVtbl->CreateCommittedResource(d,props,flags,desc,state,clear,id,out);
    };
    deviceMethods.CreateCommandAllocator=[](Device*,D3D12_COMMAND_LIST_TYPE type,REFIID id,void** out){
        return d->lpVtbl->CreateCommandAllocator(d,type,id,out);
    };
    deviceMethods.CreateCommandList=[](Device*,UINT node,D3D12_COMMAND_LIST_TYPE type,ID3D12CommandAllocator* a,
                                        ID3D12PipelineState* p,REFIID id,void** out)->HRESULT{
        if(mode==6){*out=nullptr;return S_OK;}
        return d->lpVtbl->CreateCommandList(d,node,type,a,p,id,out);
    };
    deviceMethods.CreateFence=[](Device*,UINT64 value,D3D12_FENCE_FLAGS flags,REFIID id,void** out){
        return d->lpVtbl->CreateFence(d,value,flags,id,out);
    };
    deviceMethods.GetDeviceRemovedReason=[](Device*){return d->lpVtbl->GetDeviceRemovedReason(d);};
    return &proxy;
}

// Used only for rejection tests. This buffer claims the same description
// and virtual address, but its COM device identity is unrelated.
extern "C" ID3D12Resource* foreignBuffer(ID3D12Resource* source){
    using Buffer=ID3D12Resource;
    static ID3D12ResourceVtbl table{};
    static Buffer foreign{&table};
    static Buffer* real{};
    real=source;
    table.QueryInterface=[](Buffer* self,REFIID id,void** out)->HRESULT{
        *out=nullptr;
        if(id!=IID_IUnknown && id!=IID_ID3D12Resource)return E_NOINTERFACE;
        *out=self;++refs;return S_OK;
    };
    table.AddRef=[](Buffer*)->ULONG{return ++refs;};
    table.Release=[](Buffer*)->ULONG{return --refs;};
    table.GetDevice=[](Buffer*,REFIID id,void** out){
        return deviceMethods.QueryInterface(&foreignDevice,id,out);
    };
    table.GetDesc=[](Buffer*,D3D12_RESOURCE_DESC* out){return real->lpVtbl->GetDesc(real,out);};
    table.GetGPUVirtualAddress=[](Buffer*){return real->lpVtbl->GetGPUVirtualAddress(real);};
    return &foreign;
}
