// Run the production solver against unequal body proportions and colliding
// custom joint IDs. The mock contains only model, bone and CTC data.
#include "../src/NpcPose.h"
#include <DirectXMath.h>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace DirectX;
namespace {
using Bytes=std::vector<unsigned char>;
template<class T> void put(Bytes& bytes,size_t offset,T value) {
    memcpy(bytes.data()+offset,&value,sizeof(value));
}
struct Model {
    static constexpr int count=9;
    Bytes unit=Bytes(0xa40),resource=Bytes(0xd0),info=Bytes(count*24),joints=Bytes(count*192);
    Bytes chain=Bytes(0x110),node=Bytes(112);
    XMFLOAT4X4 local[count]{},inverseBind[count]{};
    int ids[count]={0,2,4,7,11,310,311,248,150};
    int parent[count]={255,0,1,1,1,2,2,2,2};
    uintptr_t address() {return reinterpret_cast<uintptr_t>(unit.data());}
    explicit Model(bool actor) {
        if(actor) parent[6]=parent[7]=3;
        put(unit,0x2a0,resource.data());put(unit,0x4a0,count);put(unit,0x4a8,joints.data());
        put(unit,0x184,1.0f);put(resource,0xb0,count);put(resource,0xa8,info.data());
        put(resource,0xb8,local+0);put(resource,0xc0,inverseBind+0);
        put(unit,0x748,chain.data());put(chain,0xb0,0x435443u);put(chain,0xbc,1u);
        put(chain,0x100,node.data());put(node,0x48,150);
        float x[count]={0,0,0,2,-2,actor?2.f:5.f,3,4,6};
        float y[count]={0,actor?4.f:10.f,actor?6.f:8.f,0,0,0,0,0,0};
        XMMATRIX bind[count];
        for(int i=0;i<count;i++) {
            put(info,i*24,static_cast<uint16_t>(ids[i]));put(info,i*24+2,static_cast<uint8_t>(parent[i]));
            XMMATRIX l=XMMatrixTranslation(x[i],y[i],0);
            XMStoreFloat4x4(&local[i],l);
            bind[i]=parent[i]==255?l:l*bind[parent[i]];
            XMStoreFloat4x4(&inverseBind[i],XMMatrixInverse(nullptr,bind[i]));
            set(i,bind[i]);
        }
    }
    void set(int i,FXMMATRIX m) {XMFLOAT4X4 v;XMStoreFloat4x4(&v,m);put(joints,i*192+32,v);}
    XMFLOAT4X4 get(int i) const {XMFLOAT4X4 v;memcpy(&v,joints.data()+i*192+32,sizeof(v));return v;}
};
void check(bool result,const char* label) {
    if(!result) throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<"\n";
}
bool near(float a,float b) {return std::abs(a-b)<0.0001f;}
}
int main() {
    Model actor(true),part(false);
    auto fit=wm::buildNpcPose(actor.address(),{part.address()},0);
    check(bool(fit),"recognizes a humanoid with custom branches");
    // Source head at Y=10, donor head at Y=18. Source 310 slides three units.
    actor.set(5,XMMatrixTranslation(5,10,0));
    actor.set(8,XMMatrixTranslation(40,10,0));
    for(int i=0;i<5;i++) part.set(i,XMMatrixTranslation(0,i?10.f:0.f,0));
    part.set(5,XMMatrixTranslation(5,10,0));part.set(6,XMMatrixTranslation(3,10,0));
    part.set(7,XMMatrixTranslation(30,-20,0));part.set(8,XMMatrixTranslation(7,10,0));
    check(wm::fitNpcPose(*fit,part.address(),false,false,false),"evaluates replacement pose");
    check(near(part.get(1)._42,10) && near(part.get(2)._42,18),"uses donor spine and neck lengths");
    check(near(part.get(5)._41,8) && near(part.get(5)._42,18),"transfers matching custom joint motion onto donor neutral offset");
    check(near(part.get(6)._41,3) && near(part.get(6)._42,18),"different-parent high ID cannot drive an unrelated chain");
    check(near(part.get(7)._41,4) && near(part.get(7)._42,18),"rejects native wrong-parent copy in the armor mapping range");
    check(near(part.get(8)._41,7) && near(part.get(8)._42,18),"CTC keeps its simulated offset and follows the corrected head");
    auto first=part.joints;wm::fitNpcPose(*fit,part.address(),false,false,false);
    check(first==part.joints,"a second skinning pass does not accumulate offsets");
    put(part.info,2*24,uint16_t{399});
    check(!wm::buildNpcPose(actor.address(),{part.address()},0),"unrecognized head hierarchy keeps native binding");
    put(part.info,2*24,uint16_t{4});put(part.info,1*24+2,uint8_t{2});
    check(!wm::buildNpcPose(actor.address(),{part.address()},0),"invalid cyclic hierarchy keeps native binding");
}
