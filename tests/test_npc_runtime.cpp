// Standalone regression of the production NPC routing decisions.
// No game process, hooks or live data are needed.
#include "../src/NpcRuntime.cpp"
#include "HunterFixture.h"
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
#include "test_effective_face.inl"
#include "test_mesh_health.inl"
#include "test_astera.inl"
int main() try {
    std::cout<<std::unitbuf;
    test_frame::test();
    testEffectiveFace();
    testMeshHealth();
    {
        using namespace wm::textures;
        constexpr auto gb=1024*MiB;
        check(ceiling11(true,8*gb,4*gb,gb,8*gb,8*gb)==288*MiB &&
              ceiling11(true,4*gb,2*gb,gb,4*gb,4*gb)==192*MiB,"DX11 tiers depend on current headroom");
        check(ceiling11(false,8*gb,4*gb,gb,8*gb,8*gb)==batchBytes &&
              ceiling11(true,8*gb,0,gb,8*gb,8*gb)==batchBytes &&
              ceiling11(true,8*gb,4*gb,0,8*gb,8*gb)==batchBytes &&
              ceiling11(true,8*gb,4*gb,gb,3*gb,8*gb)==batchBytes &&
              ceiling11(true,8*gb,4*gb,gb,8*gb,3*gb)==batchBytes &&
              ceiling11(true,3*gb,4*gb,gb,8*gb,8*gb)==batchBytes,"UMA, unknown or pressured stays conservative");
    }
    {
        using namespace wm::mesh;
        D3D11_BUFFER_DESC d{};
        d.ByteWidth=96;d.BindFlags=9;d.Usage=D3D11_USAGE_IMMUTABLE;
        check(valid11(d,96,D3D11_BIND_VERTEX_BUFFER) && !valid11(d,96,D3D11_BIND_INDEX_BUFFER) &&
              !valid11(d,95,D3D11_BIND_VERTEX_BUFFER),"DX11 requires exact stream size and matching bind bit");
        d.ByteWidth=6;d.BindFlags=10;
        check(valid11(d,6,D3D11_BIND_INDEX_BUFFER),"DX11 small immutable indices with additional flags");
        d.Usage=D3D11_USAGE_STAGING;
        check(!valid11(d,6,D3D11_BIND_INDEX_BUFFER),"DX11 staging data cannot signal publication");
        Block root(8),single(128),renderer(0x14a8),model(0x120),vw(0x68),iw(0x68),vb(32),ib(32);
        auto base=addr(root)-0x51c4480;
        put(root,0,addr(single));put(single,0,base+0x31e2e70);put(single,0x78,addr(renderer));
        put(renderer,0x1488,uintptr_t(1));put(renderer,0x14a0,1u);
        std::memcpy(model.data()+12,"PL/A.mod3",10);
        put(model,0xc8,addr(model));put(model,0xd0,1u);put(model,0x100,96u);
        put(model,0x110,addr(vw));put(model,0x108,addr(iw));
        put(vw,0,base+0x354d158);put(iw,0,base+0x354d8b0);
        put(vw,0x60,addr(vb));put(iw,0x60,addr(ib));
        put(vb,0,base+0x35455a8);put(ib,0,base+0x35455f0);
        put(vb,0x10,96u);put(ib,0x10,6u);
        put(vb,0x18,uintptr_t(2));put(ib,0x18,uintptr_t(3));
        View11 v;
        auto published=[&]{return snapshot11(base,"pl\\a",addr(model),v);};
        check(published() && !snapshot11(base,"pl\\b",addr(model),v),"DX11 validates model path and both wrappers");
        put(renderer,0x1470,uintptr_t(4));
        check(!published(),"DX12 renderer never enters the DX11 probe");
        check(wm::textures::allowance11(base)==wm::textures::batchBytes,"DX12 texture staging unchanged");
        put(renderer,0x1470,uintptr_t(0));put(ib,0x10,7u);
        check(!published(),"DX11 rejects truncated index pairs");
        put(ib,0x10,6u);put(vb,0x18,uintptr_t(0));
        check(!published(),"DX11 waits on absent vertex resources");
        put(vb,0x18,uintptr_t(2));put(ib,0,base+0x3539990);
        check(!published(),"DX11 rejects incompatible backing before COM access");
    }
    using namespace wm;
    {
        // 421810 frame boundary, including the final comparison of the
        // frame-start signature used by MHW-DLSS4 0.9.9.
        uint8_t update[]{
             0x40,0x53,0x48,0x81,0xec,0x80,0,0,0,0x48,0x8b,0xd9,0xe8,0,0,0,0,
             0x48,0x8b,0xcb,0xe8,0,0,0,0,
             0x48,0x8b,0x8b,0x88,0xf8,0x0a,0,0x48,0x8b,0x01,0xff,0x50,0x48,
             0x83,0xbb,0xcc,0,0,0,1,
             0x48,0x8b,0x8b,0x80,0xf8,0x0a,0,0x48,0x8b,0x01,0x48,0x8b,0x50,0x30,0x0f,0x86
        };
        static_assert(framePoint==45 && frameUpdate+framePoint==0x1af2b8d);
        check(supportsFramePoint(update),"frame callback follows the complete Reflex match");
        update[0]=0xe9;
        check(supportsFramePoint(update),"an independent entry hook does not own the frame point");
        for(size_t i=25;i<sizeof(update);++i) {
            update[i]^=1;
            if(supportsFramePoint(update))throw std::runtime_error("unrecognized update accepted");
            update[i]^=1;
        }
        check(supportsFramePoint(update),"frame guard rejects changed comparison, occupied site or branch");
    }
    {
        hot::Cycle c;c.start=1000;c.lastUse=1000;
        const std::string prefix=R"(pl\f_equip\pl105_0000\)";
        c.draining={prefix+"body\\"};
        std::vector<std::string> sources;
        for(int i=0;i<5;i++)sources.push_back(armorPath("pl105_0000",i,'f'));
        auto mount=[&](bool scene){
            auto o=std::make_unique<Outfit>();o->scene=scene;
            o->sources=o->modelPaths=sources;
            o->modelPaths[1]=R"(plugins\worldmakeover\cache\0123456789abcdef)";
            for(int i=0;i<5;++i){
                o->parts[i]=std::make_unique<MountedPart>();o->parts[i]->ref.unit=100+i;
            }
            return o;
        };
        auto detach=[](Outfit& o,size_t i){
            o.parts[i]->ref={};o.modelPaths[i].clear();o.released|=1u<<i;
        };
        for(bool scene:{false,true}){
            auto o=mount(scene);
            auto original=o->parts[3]->serial;
            check(drainChanged(c,o,sources,1150,detach) && o && o->released==2 &&
                  o->unit(3) && !o->unit(1),"only dirty body detached through private alias");
            drainChanged(c,o,sources,1200,detach);
            check(c.lastUse==1150,"repeat NPC check cannot extend drain");
            Outfit next;next.sources=next.modelPaths=sources;unsigned reused=0;
            auto bound=stageParts(next,o.get(),[](size_t i,MountedPart&){return i==1;},reused);
            check(bound==5 && reused==4 && next.parts[3]->serial==original,"keep waist registration and four untouched slots");
        }
        c.draining={prefix};
        auto all=mount(false);
        check(drainChanged(c,all,sources,1300,detach) && !all && c.detached==7,"full drain returns NPC to original, never invisible");
        auto mixed=mount(false);mixed->sources[3]=armorPath("pl106_0000",3,'f');
        check(drainChanged(c,mixed,sources,1450,detach) && mixed && mixed->released==23 && mixed->unit(3),
              "mixed outfit keeps unchanged bath waist");
        c.step(1850,false);check(c.start!=0,"last NPC extends hold");
        c.step(1980,false);check(!c.start && !drainChanged(c,mixed,sources,2100,detach),"resume after last NPC release");
    }
    {
        fixture::Game g;
        gameBase=g.base;
        g.join(5);g.stable();
        auto setup=[&](int slot){
            auto& h=g.players[slot];
            auto& f=h.units[7];auto& hair=h.units[6];
            f.resize(0x1120);hair.resize(0x800);
            put(h.ctrl,portrait::faceSlot,addr(f));put(h.ctrl,portrait::hairSlot,addr(hair));
            put(f,0,gameBase+0x3451520);put(f,12,8u);put(f,0x998,addr(h.actor));
            put(f,0x2a0,uintptr_t{777});put(f,0x2b0,addr(h.models[7].rows));put(f,0x2b8,8u);
            put(f,0x4a8,addr(f)+128);put(f,0x4a0,132u);
            put(f,0xf40,gameBase+0x34514a0);put(f,0xf48,uintptr_t{31});put(f,0xf50,uintptr_t{32});
            put(f,0xf70,addr(f)+512);put(f,0xf78,393u);put(f,0xfbc,-1);put(f,0xfc0,1u);put(f,0x1058,slot);
            put(hair,0,gameBase+0x34a7560);put(hair,12,8u);put(hair,0x548,addr(f));
            put(hair,0x2a0,uintptr_t{888});put(hair,0x2b0,addr(h.models[6].rows));put(hair,0x2b8,3u);
            put(hair,0x4a8,addr(hair)+128);
        };
        setup(g.me);setup(5);
        auto src=g.scheduler.capture[g.me].owner,dst=g.scheduler.capture[5].owner;
        auto a=addr(g.players[g.me].units[7]),b=addr(g.players[5].units[7]);
        auto h=addr(g.players[5].units[6]);
        auto& bind=portrait::active[dst.actor];
        bind.owner=dst.actor;bind.local=src;bind.peer=dst;bind.generation=1;
        bind.donor=portrait::Surface::read(a);bind.face=portrait::Surface::read(b);
        bind.donorHair=portrait::Surface::read(addr(g.players[g.me].units[6]));
        bind.originalHair=h;bind.hair=portrait::Surface::read(h);
        auto faceMaterial=at<uintptr_t>(b,0x2b0),hairMaterial=at<uintptr_t>(h,0x2b0);
        portrait::Input scratch;
        auto edit=b+portrait::editOffset;
        check(bind.valid() && bind.valid(true) && portrait::route(b,777,faceMaterial) &&
              faceMaterial==at<uintptr_t>(a,0x2b0) &&
              at<int>(scratch.select(edit,b),0x118)==g.me && at<int>(b,0x1058)==5,
              "peer uses donor selectors and makeup, private actor data unchanged");
        check(portrait::route(h,888,hairMaterial) && hairMaterial==at<uintptr_t>(bind.donorHair.unit,0x2b0),
              "peer native hair parent is face");
        Block extra=g.players[5].units[6];
        put(extra,0,gameBase+0x349fc20);put(extra,0x548,dst.actor);
        bind.hair=portrait::Surface::read(addr(extra));
        check(!portrait::route(h,888,hairMaterial),"peer hides only own original hair with live replacement");
        put(extra,0x2a0,uintptr_t{11});
        check(portrait::route(h,888,hairMaterial) && !portrait::route(addr(extra),11,hairMaterial),
              "recycled extra hair cannot cover original");
        put(g.roster,fixture::Game::row(5)+8,uintptr_t{321});
        faceMaterial=at<uintptr_t>(b,0x2b0);
        check(scratch.select(edit,b)==edit && portrait::route(b,777,faceMaterial) &&
              faceMaterial==at<uintptr_t>(b,0x2b0),"same peer address but new identity rejects old face");
        put(g.roster,fixture::Game::row(5)+8,dst.token);
        g.leave(g.me);
        check(!bind.valid() && scratch.select(edit,b)==edit,"local departure clears borrowing");
        portrait::active.clear();gameBase=0;
    }
    {
        // Claire's equipment face, a separate portrait, two NPCs and an
        // untouched peer. Shared model pointers must never be hide keys.
        fixture::Game g;gameBase=g.base;
        auto& peer=g.join(4,fixture::all(537));auto& other=g.join(5,fixture::all(537));
        auto& shared=peer.models[7];
        shared.path(hunter::facePath('f',4));
        put(shared.table,0xa8,addr(shared.rows));put(shared.table,0xb0,162u);
        for(auto h:{&peer,&other}){
            auto& f=h->unit(7);f.resize(0x1100);
            put(h->ctrl,0x3f0,addr(f));put(h->ctrl,0x408,4);
            put(f,0,gameBase+0x34a7868);put(f,0x998,addr(h->actor));
            put(f,0x2a0,addr(shared.table));
        }
        g.stable();g.edit(4,fixture::all(535));g.run(400);
        std::array<PieceLook,5> looks{};
        looks[0].placeholder=looks[1].hair=looks[2].face=looks[2].body=true;
        auto pick=hunter::costumeCover(g.scheduler.capture[4],g.view.rows[4],[&](const char* path){
            VariantPiece v;
            if(path==armorPath("pl131_0000",0,'f'))v.head={true,true,true};
            if(path==armorPath("pl131_0000",2,'f')){
                v.look=looks[2];v.looseModel=true;v.faceMesh={1,0,150,50,0,0,0};
            }
            return v;
        },GetTickCount64());
        check(bool(pick),"equivalent remote Claire is recognized by the draw path");
        auto table=std::make_shared<hunter::CostumeCovers>();
        table->items.push_back(*pick);hunter::coveredPortraits.store(table);
        Block npc(0x14000),head(0x1100),arm(0x600),model(256);
        put(npc,0,gameBase+0x34a0d70);put(npc,0x2a0,uintptr_t{11});
        put(npc,0x13c88,uintptr_t{12});put(npc,0x12608,uint16_t{710});
        put(head,0,gameBase+0x3451520);put(head,0x998,addr(npc));put(head,0x2a0,addr(shared.table));
        put(arm,0,gameBase+0x349fc20);put(arm,0x548,addr(npc));put(arm,0x2a0,addr(model));
        auto path=armorPath("pl131_0000",2,'f');
        std::memcpy(model.data()+12,path.c_str(),path.size()+1);
        Block neighbor=npc,neighborFace=head;
        put(neighbor,0x12608,uint16_t{709});put(neighborFace,0x998,addr(neighbor));
        hidden[addr(npc)]=Identity{11,12,710,true,0,{},coverage(looks)};
        check(hideMesh(addr(npc)) && hideMesh(addr(head)) && !hideMesh(addr(arm)) &&
              !hideMesh(addr(neighbor)) && !hideMesh(addr(neighborFace)) &&
              hideMesh(addr(peer.unit(7))) && !hideMesh(addr(other.unit(7))),
              "only the selected NPC and peer lose native geometry, equipment face stays visible");
        hidden[addr(neighbor)]=Identity{11,12,709,true,0,{},coverage(looks)};
        hidden.erase(addr(npc));g.leave(4);
        check(hideMesh(addr(neighborFace)) && !hideMesh(addr(head)) && !hideMesh(addr(npc)) &&
              !hideMesh(addr(peer.unit(7))),"independent NPC undo and peer departure with shared resources");
        hidden.clear();hunter::coveredPortraits.store({});gameBase=0;
    }
    {
        uint8_t header[100]={1,16,9,24,'E','V','H','L',37,0,0,0,0,0,128,127};
        header[94]=66;
        check(headPolicy(header,49798).hideFace,"EVHL hidden head protects existing mods");
        check(headPolicy(header,49797).keepNative && headPolicy({header,32},49798).keepNative,"EVHL truncated");
        header[94]=27;header[15]=63;header[93]=1;
        check(!headPolicy(header,20431).hideFace && headPolicy(header,20431).hideHair && !headPolicy(header,20431).keepNative,"EVHL normal native face on same armor");
        HunterView v;v.ready=v.finished=31;v.generation=2;
        check(!hunter::followsFace(v,true,-1),"unmodified peer keeps face");
        v.policy[4]=copyLocal;
        check(hunter::followsFace(v,true,-1) && !hunter::followsFace(v,true,0) &&
              hunter::followsFace(v,false,1),"partial outfit and personal face policy");
        v.pending=2;check(!hunter::followsFace(v,true,1),"pending peer protected");
        v.pending=0;v.local=true;check(!hunter::followsFace(v,true,1),"never replace own face");
        Block target(portrait::editSize,7),donor(portrait::editSize,9);
        portrait::Input edit;
        auto copy=edit.substitute(addr(target),addr(donor));
        for(size_t i=0;i<target.size();i++){
            bool picked=(i>=0x10c && i<0x10e) || (i>=0x112 && i<0x114) || (i>=0x118 && i<0x120);
            if(target[i]!=7 || donor[i]!=9 || at<uint8_t>(copy,i)!=(picked?9:7))
                throw std::runtime_error("face scratch overflow or changed input");
        }
        check(true,"only cosmetic selectors borrowed, actor and animation inputs intact");
    }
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
        check(!mesh::recovery().active(1600) && rec.hits==1 && rec.since==1600,
              "different original restarts observation");
        // The 1600 sample is already the first read of the new baseline.
        // A second identical read would legitimately start recovery.
        auto different=fault;different.offset+=4;
        watch.report(rec,different,1800);
        check(!mesh::recovery().active(1800) && rec.due==1985,"different position needs confirmation");
        watch.report(rec,{},2000);
        watch.report(rec,fault,2200);
        check(!mesh::recovery().active(2200) && rec.hits==1,"clean sample breaks the sequence");
        watch.report(rec,fault,2400);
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
        struct Ref {Address value=1;Ref(Address,int,const std::string&,const char*){}};
        ModelStage<Ref> stage;
        std::vector<std::string> paths{"helm","body","arm","wst","leg"};
        std::array<VariantPiece,5> variants{};
        auto ready=[](auto&,Address){return true;};
        auto busy=[](auto&,Address){return false;};
        stage.begin(100);
        check(!stage.defer(paths,variants,0,ready),"packed resources do not wait");
        for(auto& v:variants)v.looseModel=true;
        ModelStage<Ref> cold;
        cold.begin(100);
        check(cold.defer(paths,variants,0,ready,[](size_t i){return i==1;}) &&
              !cold.batch.contains("body") && cold.batch.contains("helm") && cold.batch.contains("arm"),
              "unready texture set defers only its own model without spending a mount");
        cold.finish();cold.begin(100);
        check(cold.defer(paths,variants,90,ready,[](size_t){return false;}) &&
              cold.batch.contains("body"),"model admitted after native texture warmup");
        for(int t=0;t<3;++t){
            stage.begin(100);
            for(int i=0;i<5;++i)check(stage.defer(paths,variants,t*100,ready),"all wearers wait for the last batch");
            stage.finish();
            check(stage.batch.size()==std::min<size_t>(2*(t+1),5),"each shared model requested once");
        }
        stage.begin(100);
        check(stage.defer(paths,variants,300,busy),"published descriptors required");
        stage.finish();stage.begin(100);
        check(!stage.defer(paths,variants,400,ready),"all published models may mount");
        stage.finish();
        check(stage.batch.empty(),"release prefetch references on mount");
        stage.begin(100);stage.mounted.insert(paths.begin(),paths.end());
        check(!stage.defer(paths,variants,500,busy),"existing models need no preload");
        stage.begin(100);stage.defer(paths,variants,600,busy);stage.finish();
        stage.begin(100);stage.finish();
        check(stage.batch.empty(),"cancelled change releases outstanding references");
        for(int t=0;t<3;++t){stage.begin(100);stage.defer(paths,variants,700+t*100,busy);stage.finish();}
        stage.begin(100);check(!stage.defer(paths,variants,1550,busy),"unknown or unavailable streams cannot stall outfit indefinitely");
        stage.finish();
        auto mix=paths;
        mix[1]="other";
        stage.begin(100);stage.defer(paths,variants,1600,ready);stage.finish();
        stage.begin(100);stage.defer(mix,variants,1700,ready);stage.finish();
        check(!stage.batch.contains("body") && stage.batch.contains("other") &&
              stage.batch.at("helm").began==1600,"change only releases obsolete preloads");
        stage.begin(101);
        check(stage.batch.empty(),"new resource manager invalidates outstanding preloads");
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
    return 0;
} catch(const std::exception& e){
    std::cerr<<"FAIL "<<e.what()<<'\n';
    return 1;
}
