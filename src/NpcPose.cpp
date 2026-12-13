#include "NpcPose.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstring>

namespace wm {
namespace {
using namespace DirectX;
using Address=uintptr_t;
using Matrix=XMFLOAT4X4;
constexpr unsigned limit=255;
constexpr int none=-1, head=4;
template<class T> T field(Address a,size_t off) {return *reinterpret_cast<const T*>(a+off);}
XMMATRIX load(const Matrix& m) {return XMLoadFloat4x4(&m);}
Matrix store(FXMMATRIX m) {Matrix v;XMStoreFloat4x4(&v,m);return v;}
XMMATRIX inverse(FXMMATRIX m) {return XMMatrixInverse(nullptr,m);}
bool usable(FXMMATRIX m) {
    if(XMMatrixIsNaN(m) || XMMatrixIsInfinite(m)) return false;
    float det=XMVectorGetX(XMMatrixDeterminant(m));
    return std::isfinite(det) && std::abs(det)>1e-8f;
}
XMMATRIX rotation(FXMMATRIX m) {
    XMVECTOR x=XMVector3Normalize(m.r[0]);
    XMVECTOR z=XMVector3Normalize(XMVector3Cross(x,m.r[1]));
    return XMMATRIX(x,XMVector3Cross(z,x),z,XMVectorSet(0,0,0,1));
}
bool bodyChannel(int id) {return id>=0 && id<150;}
// uNpcCombineArmor evaluates these channels locally, even when a MOD3
// provides unpowered links between its CTC chains.
bool localChain(int id) {return id>=150 && id<=200;}
struct Bone {
    int id{}, parent{}, chainRoot=none;
    Matrix local{}, bind{};
};
struct Rig {
    Address resource{};
    std::vector<Bone> bones;
    std::vector<int> order;
    std::array<int,512> byId;
    int index(int id) const {return id>=0 && id<512?byId[id]:none;}
    bool descends(int id,int ancestor) const {
        for(int i=index(id);i>=0;i=bones[i].parent) if(bones[i].id==ancestor) return true;
        return false;
    }
    bool humanoid() const {
        return descends(head,2) && descends(2,0) &&
            ((descends(7,2) && descends(11,2)) || (descends(15,0) && descends(19,0)));
    }
    bool read(Address model) {
        resource=field<Address>(model,0x2a0);
        if(!resource) return false;
        unsigned n=field<unsigned>(resource,0xb0);
        if(!n || n>limit || n!=field<unsigned>(model,0x4a0)) return false;
        auto info=field<Address>(resource,0xa8);
        auto locals=field<const Matrix*>(resource,0xb8);
        auto inverseBinds=field<const Matrix*>(resource,0xc0);
        if(!info || !locals || !inverseBinds) return false;
        bones.resize(n);byId.fill(none);order.clear();
        std::bitset<512> seen;
        for(unsigned i=0;i<n;i++) {
            auto& b=bones[i];
            b.id=field<uint16_t>(info,24*i);b.parent=field<uint8_t>(info,24*i+2);
            if(b.parent==255) b.parent=none;
            else if(unsigned(b.parent)>=n || unsigned(b.parent)==i) return false;
            if(b.id<512) {
                byId[b.id]=seen.test(b.id)?none:int(i);
                seen.set(b.id);
            }
            if(!usable(load(locals[i])) || !usable(load(inverseBinds[i]))) return false;
            b.local=locals[i];b.bind=store(inverse(load(inverseBinds[i])));
        }
        // Modded MOD3 files can store a child before its parent.
        std::bitset<limit> done;
        while(order.size()<n) {
            auto before=order.size();
            for(unsigned i=0;i<n;i++) if(!done[i] && (bones[i].parent<0 || done[bones[i].parent])) {
                auto& b=bones[i];
                if(localChain(b.id)) {
                    int root=b.parent<0?none:bones[b.parent].chainRoot;
                    b.chainRoot=root<0?b.id:root;
                }
                done.set(i);order.push_back(int(i));
            }
            if(order.size()==before) return false;
        }
        return true;
    }
    Address joints(Address model) const {
        if(field<Address>(model,0x2a0)!=resource || field<unsigned>(model,0x4a0)!=bones.size()) return 0;
        return field<Address>(model,0x4a8);
    }
};
bool sameBranch(const Rig& a,int i,const Rig& b,int j) {
    while(i>=0 && j>=0) {
        const auto& x=a.bones[i];const auto& y=b.bones[j];
        if(x.id!=y.id || a.index(x.id)!=i || b.index(y.id)!=j) return false;
        if(x.id<=21) return true;
        i=x.parent;j=y.parent;
    }
    return false;
}

// IDs in the native controller range are reused by unrelated accessories.
// An identical path up to the head is not sufficient: a short earring and
// a long fringe can start with exactly the same IDs. Compare the whole
// branch in both directions, once at equip time. Ignore storage order.
std::bitset<512> incompatibleChains(const Rig& outfit,const Rig& actor) {
    std::bitset<512> reject;
    auto check=[&](const Rig& a,const Rig& b) {
        for(int i:a.order) {
            const auto& x=a.bones[i];
            if(x.chainRoot<0 || reject.test(x.chainRoot)) continue;
            int j=b.index(x.id);
            if(j<0 || !sameBranch(a,i,b,j)) {
                reject.set(x.chainRoot);
                continue;
            }
            // Compare authored transforms in parent space, not live world
            // positions. Only tolerate float roundoff on shared rest poses.
            auto u=load(x.local),v=load(b.bones[j].local);
            for(int row=0;row<4;row++) {
                if(!XMVector4NearEqual(u.r[row],v.r[row],XMVectorReplicate(1e-4f))) {
                    reject.set(x.chainRoot);
                    break;
                }
            }
        }
    };
    check(outfit,actor);
    check(actor,outfit);
    return reject;
}
}
// Explicit CTC nodes take precedence over a coincident function number on the NPC.
NpcChain readNpcChain(uintptr_t child) {
    NpcChain result;
    Address chain=field<Address>(child,0x748);
    if(!chain) return result;
    unsigned count=field<unsigned>(chain,0xbc);
    Address nodes=field<Address>(chain,0x100);
    if(count>16384 || (count && !nodes) || field<unsigned>(chain,0xb0)!=0x435443) {
        result.nodes.set();
        return result;
    }
    result.resource=chain;
    for(unsigned i=0;i<count;i++) {
        int id=field<int>(nodes,112*i+0x48);
        if(id>=0 && id<512) result.nodes.set(id);
    }
    return result;
}
namespace {
struct Extra {
    int source=none,parent=none;
    Matrix neutralOffset{};
    bool restFallback{};
};
struct Sample {
    std::vector<Matrix> raw,last;
    bool wrote{};
    bool capture(Address joints,size_t count) {
        raw.resize(count);last.resize(count);
        for(size_t i=0;i<count;i++) {
            auto& matrix=*reinterpret_cast<const Matrix*>(joints+i*0xc0+0x20);
            // Some passes bake the same model twice between animation updates.
            if(!wrote || memcmp(&matrix,&last[i],sizeof(Matrix))) raw[i]=matrix;
            auto w=load(raw[i]);
            if(XMMatrixIsNaN(w) || XMMatrixIsInfinite(w)) {wrote=false;return false;}
        }
        return true;
    }
    void publish(Address joints) {
        for(size_t i=0;i<last.size();i++)
            memcpy(reinterpret_cast<void*>(joints+i*0xc0+0x20),&last[i],sizeof(Matrix));
        wrote=true;
    }
};
struct Part {
    Address unit{};
    Rig rig;
    Sample pose;
    std::vector<int> anchor;
    std::vector<Extra> extra;
    std::vector<Matrix> delta, faceRest;
    std::bitset<512> physics;
};
struct DriverBone {
    int source=none;
    bool anchor{};
    Matrix orientation{};
    Matrix parentBasis{};
    bool translateHelper{};
};
struct Accessory {
    Address unit{};
    Rig rig;
    Sample pose;
    bool prepare(Address object) {
        if(unit!=object || rig.resource!=field<Address>(object,0x2a0)) {
            unit=0;pose.wrote=false;
            if(!rig.read(object)) return false;
            unit=object;
        }
        return true;
    }
};
}

struct NpcPose {
    Address owner{};
    size_t body{};
    Rig source;
    std::vector<Part> parts;
    std::vector<DriverBone> drive;
    std::vector<Matrix> previousSource,bodyWorld;
    bool ready{};
    bool integratedFace{};
    float scale{};
    Accessory face,hair;
    std::array<Matrix,512> expression{};
    std::bitset<512> expressionValid;

    bool updateBody() {
        Address joints=source.joints(owner);
        if(!joints) return false;
        auto& rig=parts[body].rig;
        float actorScale=field<float>(owner,0x184);
        if(!std::isfinite(actorScale) || actorScale<=0) return false;
        bool changed=!ready || actorScale!=scale;
        for(int i:rig.order) {
            int s=drive[i].source;
            if(s<0) continue;
            auto& live=*reinterpret_cast<const Matrix*>(joints+s*0xc0+0x20);
            if(!ready || memcmp(&live,&previousSource[i],sizeof(Matrix))) {
                previousSource[i]=live;changed=true;
            }
        }
        if(!changed) return true;
        scale=actorScale;ready=false;
        for(int i:rig.order) {
            const Bone& b=rig.bones[i];
            XMMATRIX w=load(b.local);
            if(b.parent>=0) w=w*load(bodyWorld[b.parent]);
            const auto& d=drive[i];
            bool validDriver=d.source>=0 && usable(load(previousSource[i]));
            if(!validDriver && i==rig.index(0)) return false;
            if(validDriver) {
                XMMATRIX animated=load(previousSource[i]);
                auto position=b.parent<0?animated.r[3]:w.r[3];
                if(d.translateHelper && usable(load(previousSource[b.parent]))) {
                    XMVECTOR srcLocal=XMVector3TransformCoord(animated.r[3],inverse(load(previousSource[b.parent])));
                    auto displacement=srcLocal-load(source.bones[d.source].local).r[3];
                    auto donorOffset=XMVector3TransformNormal(displacement,load(d.parentBasis));
                    position+=XMVector3TransformNormal(donorOffset,load(bodyWorld[b.parent]));
                }
                w=XMMatrixScaling(scale,scale,scale)*load(d.orientation)*rotation(animated);
                w.r[3]=position;
            }
            if(!usable(w)) return false;
            bodyWorld[i]=store(w);
        }
        return ready=true;
    }
    bool accessory(Address object,Accessory& a,bool captureExpressions,bool moveWithHead) {
        if(!a.prepare(object)) return false;
        auto j=a.rig.joints(object);
        int root=a.rig.index(head);
        if(!j || root<0 || !a.pose.capture(j,a.rig.bones.size())) return false;
        if(!usable(load(a.pose.raw[root]))) return false;
        XMMATRIX fromHead=inverse(load(a.pose.raw[root]));
        XMMATRIX toHead=load(bodyWorld[parts[body].rig.index(head)]);
        XMMATRIX correction=fromHead*toHead;
        if(captureExpressions) {
            expressionValid.reset();
            XMMATRIX restHead=load(a.rig.bones[root].bind);
            for(int i:a.rig.order) {
                const auto& b=a.rig.bones[i];
                if(b.id<300 || a.rig.index(b.id)!=i) continue;
                // Delta from the NPC's own neutral face, expressed in head space.
                expression[b.id]=store(restHead*inverse(load(b.bind))*load(a.pose.raw[i])*fromHead);
                expressionValid.set(b.id);
            }
        }
        if(moveWithHead) {
            for(int i:a.rig.order) a.pose.last[i]=store(load(a.pose.raw[i])*correction);
            a.pose.publish(j);
        }
        return true;
    }
    bool apply(Part& part,bool faceHelm) {
        Address j=part.rig.joints(part.unit);
        if(!j || !part.pose.capture(j,part.rig.bones.size())) return false;
        Address src=source.joints(owner);
        if(!src) return false;
        const auto& raw=part.pose.raw;
        auto& out=part.pose.last;
        const auto fittedHead=load(bodyWorld[parts[body].rig.index(head)]);
        for(int i:part.rig.order) {
            const auto& b=part.rig.bones[i];
            auto core=part.anchor[i],ancestor=b.parent;
            const auto& extra=part.extra[i];
            XMMATRIX w=load(raw[i]);
            bool independent=false;
            bool ownFace=faceHelm && b.id>=300 && b.id<512 && !part.physics.test(b.id) &&
                         expressionValid.test(b.id) && part.rig.index(b.id)==i;
            if(core>=0) w=load(bodyWorld[core]);
            else if(ownFace) w=load(part.faceRest[i])*load(expression[b.id])*fittedHead;
            else if(ancestor>=0) {
                w=w*load(part.delta[ancestor]);
                // Keep a native controller's output local to its model.
                // A controller can be attached after the pose was built.
                if(extra.source>=0 && (!faceHelm || b.id<300 || integratedFace) &&
                   (b.chainRoot<0 || (!field<Address>(j,i*0xc0+8) &&
                                      !field<Address>(src,extra.source*0xc0+8)))) {
                    XMMATRIX parent=load(field<Matrix>(src,extra.parent*0xc0+0x20));
                    XMMATRIX pose=load(field<Matrix>(src,extra.source*0xc0+0x20));
                    if(usable(parent) && !XMMatrixIsNaN(pose) && !XMMatrixIsInfinite(pose)) {
                        w=load(extra.neutralOffset)*pose*inverse(parent)*load(out[ancestor]);
                        independent=true;
                    }
                } else if(extra.restFallback) {
                    w=load(b.local)*load(out[ancestor]);
                    independent=true;
                }
            }
            out[i]=store(w);
            if((core>=0 || ownFace || independent) && usable(load(raw[i]))) part.delta[i]=store(inverse(load(raw[i]))*w);
            else if(ancestor>=0) part.delta[i]=part.delta[ancestor];
            else part.delta[i]=store(XMMatrixIdentity());
        }
        part.pose.publish(j);
        return true;
    }
};

std::shared_ptr<NpcPose> buildNpcPose(uintptr_t owner,const std::vector<uintptr_t>& units,size_t body) {
    if(body>=units.size()) return {};
    auto fit=std::make_shared<NpcPose>();
    fit->owner=owner;fit->body=body;
    if(!fit->source.read(owner)) return {};
    fit->parts.resize(units.size());
    for(size_t i=0;i<units.size();i++) {
        fit->parts[i].unit=units[i];
        if(!fit->parts[i].rig.read(units[i])) return {};
    }
    auto& master=fit->parts[body].rig;
    auto& source=fit->source;
    if(!master.humanoid() || !source.humanoid()) return {};
    fit->integratedFace=source.descends(300,head) && source.descends(314,head) &&
                        source.descends(340,head) && source.descends(374,head);
    int root=master.index(0);
    if(master.bones[root].parent>=0) return {};
    fit->drive.resize(master.bones.size());fit->bodyWorld.resize(master.bones.size());
    fit->previousSource.resize(master.bones.size());
    std::vector<bool> underRoot(master.bones.size());
    for(int i:master.order) {
        const auto& b=master.bones[i];
        underRoot[i]=(i==root) || (b.parent>=0 && underRoot[b.parent]);
        auto& d=fit->drive[i];
        if(!underRoot[i] || !bodyChannel(b.id) || master.index(b.id)!=i) continue;
        d.anchor=true;
        int s=source.index(b.id);
        if(s<0) continue;
        const auto& sb=source.bones[s];
        // Numbered equipment helpers can mean different things in different NPCs.
        // A helper on another parent follows the donor hierarchy.
        if(b.id>21 && !sameBranch(master,i,source,s)) continue;
        d.source=s;
        d.orientation=store(rotation(load(b.bind))*XMMatrixTranspose(rotation(load(sb.bind))));
        if(b.id>21 && b.parent>=0 && sb.parent>=0 && fit->drive[b.parent].source==sb.parent) {
            d.translateHelper=true;
            d.parentBasis=store(rotation(load(source.bones[sb.parent].bind))*
                                XMMatrixTranspose(rotation(load(master.bones[b.parent].bind))));
        }
    }
    if(!fit->drive[master.index(head)].anchor) return {};
    for(auto& p:fit->parts) {
        auto n=p.rig.bones.size();
        p.anchor.assign(n,none);p.extra.resize(n);p.delta.resize(n);p.faceRest.resize(n);
        p.physics=readNpcChain(p.unit).nodes;
        const auto localOnly=incompatibleChains(p.rig,source);
        int h=p.rig.index(head);
        XMMATRIX fromHead=h<0?XMMatrixIdentity():inverse(load(p.rig.bones[h].bind));
        for(int i:p.rig.order) {
            auto& b=p.rig.bones[i];int m=master.index(b.id);
            p.faceRest[i]=store(load(b.bind)*fromHead);
            if(b.id>=512 || p.rig.index(b.id)!=i || (b.id>21 && p.physics.test(b.id))) continue;
            // Retain the donor's native pose plus its corrected parent.
            // Never pin the hair to the head or overwrite live physics.
            if(b.chainRoot>=0 && localOnly.test(b.chainRoot)) continue;
            if(m>=0 && fit->drive[m].anchor && (b.id<=21 || sameBranch(p.rig,i,master,m))) {
                p.anchor[i]=m;
                continue;
            }
            int s=source.index(b.id);
            if(s<0 || b.parent<0 || b.id<=21) continue;
            auto& e=p.extra[i];
            if(sameBranch(p.rig,i,source,s)) {
                e.source=s;e.parent=source.bones[s].parent;
                e.neutralOffset=store(load(b.local)*inverse(load(source.bones[s].local)));
            } else if(b.id<300 && (b.id<150 || b.id>200)) {
                // In this range native armor can copy an unrelated joint by ID.
                e.restFallback=true;
            }
        }
    }
    return fit;
}
bool fitNpcPose(NpcPose& fit,uintptr_t model,bool originalFace,bool faceHelm,bool visibleHair) {
    auto it=std::find_if(fit.parts.begin(),fit.parts.end(),[&](const Part& p){return p.unit==model;});
    if(!originalFace && !visibleHair && it==fit.parts.end()) return false;
    if(!fit.updateBody()) return false;
    if(originalFace) return fit.accessory(model,fit.face,true,!faceHelm);
    if(visibleHair) return fit.accessory(model,fit.hair,false,true);
    return fit.apply(*it,faceHelm);
}
}
