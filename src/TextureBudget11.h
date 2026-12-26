#pragma once
#include "TextureStage.h"
#include "MeshReady11.h"
#include <dxgi1_4.h>

namespace wm::textures {
// A ceiling for fast loose-file requests. No device allocations, no global
// adapter enumeration and no modification to the shared DX12 heap policy.
inline uint64_t ceiling11(bool discrete,uint64_t dedicated,uint64_t local,
                          uint64_t shared,uint64_t freeRam,uint64_t commit) {
    constexpr auto GiB=1024*MiB;
    if(!discrete || dedicated<4*GiB || local<2*GiB || shared<GiB ||
       freeRam<4*GiB || commit<4*GiB)return batchBytes;
    return dedicated>=8*GiB && local>=4*GiB && freeRam>=8*GiB && commit>=8*GiB
           ? maxBatch11 : 2*batchBytes;
}
inline uint64_t allowance11(uintptr_t base) {
    using mesh::ComPtr;
    mesh::View11 v,again;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Device> device;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter3> adapter3;
    DXGI_ADAPTER_DESC1 desc{};
    D3D11_FEATURE_DATA_D3D11_OPTIONS2 options{};
    MEMORYSTATUSEX ram{sizeof(ram)};
    if(!mesh::renderer11(base,v) || !mesh::retain(v.swap,swap) ||
       FAILED(swap->GetDevice(IID_PPV_ARGS(&device))) || !device ||
       FAILED(device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2,&options,sizeof(options))) ||
       options.UnifiedMemoryArchitecture || FAILED(device.As(&dxgi)) || !dxgi ||
       FAILED(dxgi->GetAdapter(&adapter)) || !adapter || FAILED(adapter.As(&adapter3)) || !adapter3 ||
       FAILED(adapter3->GetDesc1(&desc)) || (desc.Flags&(DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE)) ||
       !GlobalMemoryStatusEx(&ram))return batchBytes;
    auto available=[&](DXGI_MEMORY_SEGMENT_GROUP group)->uint64_t {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if(FAILED(adapter3->QueryVideoMemoryInfo(0,group,&info)) || info.CurrentUsage>=info.Budget)return 0;
        return info.Budget-info.CurrentUsage;
    };
    auto local=available(DXGI_MEMORY_SEGMENT_GROUP_LOCAL);
    auto shared=available(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL);
    if(!mesh::renderer11(base,again) || again!=v)return batchBytes;
    return ceiling11(true,desc.DedicatedVideoMemory,local,shared,ram.ullAvailPhys,ram.ullAvailPageFile);
}
}
