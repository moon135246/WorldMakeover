#pragma once
#include "MeshWatch.h"
#include <d3d11.h>

// Steam 421810. Publication is a hint for NPC prefetch only. No context,
// GPU readback, repair requests or changes to the game's allocation policy.
namespace wm::mesh {
struct Stream11 {
    Addr wrapper{},backing{};
    ID3D11Buffer* resource{};
    unsigned length{};
    bool operator==(const Stream11&)const=default;
};
struct View11 {
    Addr renderer{},table{};
    unsigned count{};
    IDXGISwapChain* swap{};
    Stream11 vertex,index;
    bool operator==(const View11&)const=default;
};
inline bool stream11(Addr base,Addr model,bool vertex,Stream11& s){
    s.wrapper=get<Addr>(model,vertex?0x110:0x108);
    if(!s.wrapper || get<Addr>(s.wrapper,0)!=base+(vertex?0x354d158:0x354d8b0))return false;
    s.backing=get<Addr>(s.wrapper,0x60);
    if(!s.backing || get<Addr>(s.backing,0)!=base+(vertex?0x35455a8:0x35455f0))return false;
    s.resource=get<ID3D11Buffer*>(s.backing,0x18);
    s.length=get<unsigned>(s.backing,0x10);
    return s.resource && s.length && s.length<=maxGeometry &&
           (vertex?s.length==get<unsigned>(model,0x100):s.length%2==0);
}
inline bool renderer11(Addr base,View11& v) noexcept {
    __try{
        auto singleton=get<Addr>(base,0x51c4480);
        if(!singleton || get<Addr>(singleton,0)!=base+0x31e2e70)return false;
        v.renderer=get<Addr>(singleton,0x78);
        if(!v.renderer || get<Addr>(v.renderer,0x1470))return false;
        auto swapCount=get<unsigned>(v.renderer,0x14a0);
        return swapCount && swapCount<=8 && (v.swap=get<IDXGISwapChain*>(v.renderer,0x1488));
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool snapshot11(Addr base,const std::string& path,Addr model,View11& v) noexcept {
    __try{
        if(!renderer11(base,v))return false;
        char name[128]{};
        if(!model || !hunter::readPath(model,name,sizeof(name)) || path!=name ||
           !(v.count=get<unsigned>(model,0xd0)) || v.count>8192 || !(v.table=get<Addr>(model,0xc8)))return false;
        return stream11(base,model,true,v.vertex) && stream11(base,model,false,v.index) &&
               v.vertex.resource!=v.index.resource;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool valid11(const D3D11_BUFFER_DESC& d,unsigned bytes,unsigned bind){
    return bytes && bytes<=maxGeometry && d.ByteWidth==bytes && (d.BindFlags&bind) &&
           (d.Usage==D3D11_USAGE_IMMUTABLE || d.Usage==D3D11_USAGE_DEFAULT || d.Usage==D3D11_USAGE_DYNAMIC);
}
inline bool owned11(ID3D11Buffer* buffer,ID3D11Device* device,unsigned bytes,unsigned bind){
    D3D11_BUFFER_DESC d{};
    buffer->GetDesc(&d);
    if(!valid11(d,bytes,bind))return false;
    ComPtr<ID3D11Device> owner;
    buffer->GetDevice(&owner);
    return identical(device,owner.Get());
}
inline bool published11(Addr base,const std::string& path,Addr model){
    View11 v,again;
    if(!snapshot11(base,path,model,v))return false;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Buffer> vb,ib;
    ComPtr<ID3D11Device> device;
    return retain(v.swap,swap) && retain(v.vertex.resource,vb) && retain(v.index.resource,ib) &&
           SUCCEEDED(swap->GetDevice(IID_PPV_ARGS(&device))) && device &&
           owned11(vb.Get(),device.Get(),v.vertex.length,D3D11_BIND_VERTEX_BUFFER) &&
           owned11(ib.Get(),device.Get(),v.index.length,D3D11_BIND_INDEX_BUFFER) &&
           snapshot11(base,path,model,again) && again==v;
}
}
