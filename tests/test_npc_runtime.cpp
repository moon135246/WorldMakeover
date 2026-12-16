// Standalone regression of the production NPC routing decisions.
// No game process, hooks or live data are needed.
#include "../src/NpcRuntime.cpp"
#include <iostream>
#include <stdexcept>
namespace {
using Block=std::vector<uint8_t>;
uintptr_t addr(Block& b) {return reinterpret_cast<uintptr_t>(b.data());}
template<class T> void put(Block& b,size_t off,T x) {std::memcpy(b.data()+off,&x,sizeof(x));}
void check(bool ok,const char* label) {
    if(!ok) throw std::runtime_error(label);
    std::cout<<"PASS "<<label<<"\n";
}
}
int main() {
    using namespace wm;
    {
        // A small v237 fixture with a nonzero submesh start, six useful
        // index bytes and two padding bytes. No mod data is needed.
        Block file(456);
        std::memcpy(file.data(),"MOD\0\xed\0",6);
        put(file,8,uint16_t(1));put(file,16,3u);put(file,24,48u);
        put(file,72,320ull);put(file,80,400ull);put(file,88,448ull);put(file,96,456ull);
        put(file,322,uint16_t(3));file[334]=12;put(file,336,1u);put(file,352,3u);
        put(file,448,uint16_t(1));put(file,450,uint16_t(2));put(file,452,uint16_t(3));
        file[454]=file[455]=255;
        auto layout=mesh::decode(file);
        auto bytes=mesh::Span(file).subspan(400,54);
        check(layout.rows.size()==1 && layout.inspect(bytes).state==mesh::Fault::Clean,"R16 tail padding");
        put(file,412,-1460.f);
        auto fault=layout.inspect(bytes);
        check(fault.state==mesh::Fault::Position && fault.offset==12,"first active row position");
        check(!mesh::decode(file).rows.empty(),"authored large position allowed");
        put(file,412,0x7fc00000u);
        check(layout.inspect(bytes).bad() && mesh::decode(file).rows.empty(),"nonfinite disk data never eligible");
        put(file,412,0.f);put(file,448,uint16_t(0));
        check(layout.inspect(bytes).state==mesh::Fault::Index && mesh::decode(file).rows.empty(),"lower bound and malformed baseline");
        put(file,448,uint16_t(1));put(file,88,~0ull);
        check(mesh::decode(file).rows.empty(),"invalid range rejected");
        mesh::Watch watch;
        watch.job.layout=std::make_shared<mesh::Layout>(layout);
        mesh::Record rec{{"fixture",800,{{mesh::Kind::Npc,2,15,100,101}}}};
        watch.report(rec,fault,1000);
        check(!mesh::recovery().active(1000)&&rec.due==1185,"single read insufficient");
        watch.report(rec,{},1200);
        check(!mesh::recovery().active(1200)&&!rec.first.bad(),"transient cleared");
        watch.report(rec,fault,1400);
        ++watch.job.layout->stamp;
        watch.report(rec,fault,1600);
        check(!mesh::recovery().active(1600),"different original rejected");
        watch.report(rec,fault,1800);
        auto different=fault;different.offset+=4;
        watch.report(rec,different,2000);
        check(!mesh::recovery().active(2000),"different position rejected");
        watch.report(rec,fault,2200);watch.report(rec,fault,2400);
        check(mesh::recovery().active(2400),"repeated evidence triggers native reload");
        mesh::recovery()={};
        watch.report(rec,fault,3000);watch.report(rec,fault,3200);
        check(!mesh::recovery().active(3200),"same asset cooldown");
        for(unsigned slot=0;slot<5;slot++){
            mesh::Group group{"source",800,{}};
            mesh::Holder h{mesh::Kind::Npc,slot,15,100,101};
            group.holders.push_back(h);
            mesh::Plan plan{group,-1,1000,1000};
            check(plan.release(100,15,800,slot)&&!plan.release(100,16,800,slot)&&
                  !plan.release(102,15,800,slot)&&!plan.release(100,15,801,slot)&&
                  !plan.release(100,15,800,(slot+1)%5),"only affected NPC generation and part");
            Outfit a,b;a.sources=b.sources=a.modelPaths=b.modelPaths=std::vector<std::string>(5,"source");
            for(auto& x:a.parts)x=std::make_unique<MountedPart>();
            a.released=1u<<slot;a.modelPaths[slot].clear();
            unsigned reused=0;
            check(stageParts(b,&a,[&](size_t i,MountedPart&){return i==slot;},reused)==5 &&
                  reused==4,"all NPC slots preserve the other four");
        }
        BathStage stage;
        std::vector<std::string> paths(5);
        check(!stage.defer(paths,false,false),"other torsos do not wait");
        paths[1]=bathBody;paths[2]=bathArm;
        check(!stage.defer(paths,true,true),"already mounted bath set does not wait");
        Outfit before,after;before.sources=before.modelPaths=after.sources=after.modelPaths=paths;
        for(size_t i=0;i<5;++i)before.parts[i]=std::make_unique<MountedPart>();
        auto serial=before.parts[2]->serial;
        before.modelPaths[1].clear();before.released=2;
        unsigned reused=0;
        auto slot=stageParts(after,&before,[](size_t i,MountedPart&){return i==1;},reused);
        check(slot==5 && reused==4 && after.parts[2]->serial==serial,"body repair preserves four other registrations");
    }
    gameBase=0x140000000ull;
    Block owner(0x14000),child(0xb00),face(0xa00),lens(0x540),chain(0x110),node(112),joint(192);
    auto o=addr(owner),p=addr(child),f=addr(face),l=addr(lens);
    put(owner,0,gameBase+0x34a0d70);
    put(owner,0x2a0,uintptr_t{11});put(owner,0x13c88,uintptr_t{12});
    put(owner,0x12608,uint16_t{2});
    put(face,0,gameBase+0x34a7868);put(face,0x998,o);
    put(lens,0,gameBase+0x3505e98);put(lens,0x2a0,uintptr_t{71});
    hidden[o]=Identity{11,12,2,true,p,{}};
    hiddenLenses[l]=71;
    check(hideMesh(o)&&hideMesh(f)&&hideMesh(l),"npc002 body, uPlFace and associated eye layer hidden");
    put(face,0,gameBase+0x3451520);
    check(hideMesh(f),"generic uFacialModel still suppressed");
    put(face,0x998,o+8);
    Block otherLens=lens;
    check(!hideMesh(f)&&!hideMesh(addr(otherLens)),"another actor sharing a lens model stays visible");
    put(face,0x998,o);put(lens,0x2a0,uintptr_t{72});
    check(!hideMesh(l),"reused lens unit with different resource remains visible");
    hidden[o].faceHelm=0;
    check(!hideMesh(f)&&hideMesh(o),"outfit without a replacement face keeps the original face");
    Block hair(0x600),hairResource(256);
    put(hair,0,gameBase+0x349fc20);
    put(hair,0x548,o);put(hair,0x2a0,addr(hairResource));
    const char hairPath[]="pl\\hair\\hair115\\mod\\hair115";
    std::memcpy(hairResource.data()+12,hairPath,sizeof(hairPath));
    std::array<PieceLook,5> looks{};
    hidden[o].cover=coverage(looks);
    check(!hideMesh(addr(hair)) && !hideMesh(f),"stock goggles retain the owner's face and original hair");
    looks[0].placeholder=true;
    looks[1].hair=true;looks[1].hairOnly=true;
    hidden[o].cover=coverage(looks);
    check(hideMesh(addr(hair)) && !hideMesh(f) && hidden[o].cover.checkTorso,
          "a dummy helm alone cannot hide the face and a hair-only torso raises a warning");
    looks[2].face=true;looks[2].body=true;
    hidden[o].cover=coverage(looks);
    check(hideMesh(addr(hair)) && hideMesh(f) && !hidden[o].cover.checkTorso,
          "active arm face and body with body-slot hair suppress both native duplicates");
    looks[1]={};hidden[o].cover=coverage(looks);
    check(!hideMesh(addr(hair)) && hideMesh(f),"face and hair selection are independent");
    hidden[o].cover={};
    put(child,0,gameBase+0x349fc20);put(child,0x548,o);put(child,0x2a0,uintptr_t{23});
    put(child,0x748,addr(chain));put(chain,0xb0,0x435443u);put(chain,0xbc,1u);
    put(chain,0x100,addr(node));put(node,0x48,400);
    auto channels=readNpcChain(p);
    check(channels.accepts(400)&&!channels.accepts(401),"only declared CTC nodes are eligible");
    auto boundaries=channels;boundaries.nodes.set();
    check(!boundaries.accepts(-1)&&!boundaries.accepts(150)&&!boundaries.accepts(200)&&
          boundaries.accepts(201)&&boundaries.accepts(244)&&!boundaries.accepts(245)&&
          !boundaries.accepts(255)&&boundaries.accepts(256)&&boundaries.accepts(511)&&
          !boundaries.accepts(512),"native range, reserved IDs and out-of-range IDs pass through");
    put(chain,0xbc,16385u);
    auto broken=readNpcChain(p);
    check(!broken.accepts(400)&&broken.nodes.all(),"malformed CTC protects pose and cannot enable simulation");
    put(chain,0xbc,1u);put(chain,0x100,uintptr_t{0});
    check(!readNpcChain(p).accepts(400),"missing node table cannot enable simulation");
    put(chain,0x100,addr(node));
    partPhysics[p]=PartPhysics{o,23,channels};
    auto route=[&](unsigned id){
        put(joint,0xa0,id);
        SafetyHookContext c{};c.rbx=addr(joint);c.rdi=p;c.rcx=id;
        dispatchPhysics(c);
        if(at<unsigned>(addr(joint),0xa0)!=id) throw std::runtime_error("joint ID changed");
        return c.rcx;
    };
    check(route(400)==400,"no controller means no change");
    put(joint,8,uintptr_t{1});
    check(route(400)==150&&route(401)==401&&route(300)==300,"only eligible comparison operand changes, joint IDs preserved");
    put(child,0x748,uintptr_t{0});
    check(route(400)==400,"stale CTC binding ignored");
    put(child,0x748,addr(chain));put(owner,0x12608,uint16_t{19});
    check(route(400)==400&&!hideMesh(o),"reused actor with another NPC ID ignored");
    put(owner,0x12608,uint16_t{2});put(owner,0,gameBase+0x34a6d18);
    check(route(400)==400&&!hideMesh(f),"hunter cannot receive NPC routing");
    put(owner,0,gameBase+0x34a0d70);
    hidden.clear();hiddenLenses.clear();partPhysics.clear();
    check(route(400)==400&&!hideMesh(f)&&!hideMesh(o),"restore clears routing and original mesh suppression");
    put(owner,0x12608,uint16_t{710});put(owner,0x4a8,uintptr_t{72});
    put(owner,0x4b0,uintptr_t{73});put(owner,0x4a0,160u);
    hidden[o]=Identity{11,12,710,true,p,{}};
    hidden[o].rig=NativeRig::read(o);
    put(child,12,8u);put(child,0x548,o);
    Outfit staff;staff.sources={"test"};staff.rig=hidden[o].rig;
    staff.parts[0]=std::make_unique<MountedPart>();staff.parts[0]->ref.unit=p;
    staff.parts[0]->physics.model=23;
    check(staff.complete(o,NativeRig::read(o))&&hideMesh(o),"stable hub staff and matching attachment");
    put(owner,0x4a8,uintptr_t{74});
    check(!staff.complete(o,NativeRig::read(o))&&!hideMesh(o),"new rig under same body invalidates appearance");
    put(owner,0x4a8,uintptr_t{72});put(owner,0x4b0,uintptr_t{75});
    check(!staff.complete(o,NativeRig::read(o))&&!hideMesh(o),"new bone map invalidates mount");
    put(owner,0x4b0,uintptr_t{73});put(child,0x548,o+8);
    check(!staff.complete(o,NativeRig::read(o)),"reparented item cannot carry over");
    put(child,0x548,o);put(child,0x2a0,uintptr_t{24});
    check(!staff.complete(o,NativeRig::read(o)),"recycled attachment cannot carry over");
    put(child,0x2a0,uintptr_t{23});hidden.clear();
    // Require a numeric actor body, never a face, crowd model or hunter.
    check(sceneNumber(R"(npc\npc002\mod\npc002_130\npc002_130)")==2 &&
          sceneNumber(R"(npc\npc026\mod\npc026)")==26 &&
          sceneNumber(R"(npc\npc025\mod\npc025_00\npc025_00)")==25,
          "gallery accepts numbered bodies and preserves variants");
    check(!sceneNumber(R"(npc\npcbs\npcbs002\npcbs002)") &&
          !sceneNumber(R"(npc\npc002\mod\npc002_130\npc002_130_face)") &&
          !sceneNumber(R"(npc\npc002\mod\npc026)") &&
          !sceneNumber(R"(npc\npc000\mod\npc000)") &&
          !sceneNumber(R"(pl\f_equip\pl106_0000\body\mod\f_body106_0000)") &&
          !sceneNumber("npc"),"crowd, accessory, invalid and hunter models excluded");
    Block scene(0x550),mirror(0x550),closeup(0x1130);
    auto a=addr(scene),b=addr(mirror),q=addr(closeup);
    for(auto unit:{&scene,&mirror}) {
        put(*unit,0,gameBase+0x3495658);put(*unit,0x2a0,uintptr_t{11});
        put(*unit,0x4a8,uintptr_t{152});
    }
    put(closeup,0,gameBase+0x3494da0);put(closeup,0xb70,a);put(closeup,0x1118,l);
    put(closeup,0x998,q);put(closeup,0x9c8,q);
    check(faceOwner(q,at<Address>(q,0))==a && faceLens(q,at<Address>(q,0))==l,
          "scene facial links are different from uPlFace");
    hidden[a]=Identity{11,152,2,true,p,{}};
    hidden[a].scene=true;hidden[a].rig=NativeRig::read(a);
    put(hair,0x548,a);put(child,0x548,a);
    partPhysics[p]=PartPhysics{a,23,channels};
    check(hideMesh(a)&&hideMesh(q)&&hideMesh(addr(hair))&&!hideMesh(b)&&!hideMesh(o)&&!hideMesh(f)
          &&route(400)==150,"scene mesh, face, hair and physics follow only the mounted actor");
    put(scene,0x4a8,uintptr_t{153});
    check(!hideMesh(a)&&!hideMesh(q)&&route(400)==400,"skeleton recycling invalidates all old scene decisions");
    put(scene,0x4a8,uintptr_t{152});put(scene,0x2a0,uintptr_t{13});
    check(!hideMesh(a)&&!hideMesh(q),"reused actor with different body ignored");
    put(scene,0x2a0,uintptr_t{11});put(closeup,0xb70,b);
    check(!hideMesh(q)&&hideMesh(a),"different actor keeps its face");
    put(closeup,0xb70,a);hidden[a].faceHelm=0;
    check(hideMesh(a)&&!hideMesh(q)&&!hideMesh(addr(hair)),"outfits without a face keep the native scene face");
    hidden.clear();partPhysics.clear();
    check(!hideMesh(a)&&!hideMesh(q)&&!hideMesh(addr(hair))&&route(400)==400,"scene restore clears all routes");
}
