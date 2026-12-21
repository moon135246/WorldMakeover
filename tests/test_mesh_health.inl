// One triangle at a nonzero submesh offset plus a distant legal vertex.
// Includes four-influence skin data and two bytes of index padding.
static void testMeshHealth(){
    using namespace wm::mesh;
    Block file(588);
    std::memcpy(file.data(),"MOD\0\xed\0",6);
    put(file,6,uint16_t(42));put(file,8,uint16_t(1));put(file,16,3u);put(file,24,180u);
    put(file,72,320ull);put(file,80,400ull);put(file,88,580ull);put(file,96,588ull);
    put(file,322,uint16_t(4));file[334]=36;put(file,336,1u);put(file,352,3u);
    put(file,344,0x3c730760u);
    for(int i=0;i<4;++i){
        auto v=436+36*i;
        put(file,v,i==3?200.f:float(15+i));put(file,v+24,1023u);
        if(i<3)put(file,580+i*2,uint16_t(i+1));
    }
    auto model=decode(file);
    auto inspect=[&](){return model.inspect(Span(file).subspan(400,186));};
    check(inspect().exact,"exact neutral reference");
    put(file,436,500.f);
    auto bad=inspect();
    check(bad.state==Fault::Stretch && bad.offset==36,"sub-limit spike in a triangle");
    auto copy=file;
    auto owned=decode(copy,&copy);
    check(owned.inspect(Span(file).subspan(400,186)).exact,"owned reference excludes prefix and IB padding");
    model.fingerprint(Span(file).subspan(400,186),bad);
    check(bad.window==64 && bad.changed && bad.before!=bad.after,"bounded evidence for changed geometry");
    for(int i=0;i<3;++i)put(file,436+i*36,315.f+i);
    check(!inspect().bad() && !inspect().exact,"large coherent motion is not a torn triangle");
    std::copy(model.reference.begin(),model.reference.end(),file.begin()+400);
    put(file,580,uint16_t(4));
    check(inspect().state==Fault::Link && inspect().original==1,"in-range index forming distant edge");
    put(file,580,uint16_t(3));
    check(!inspect().bad(),"short in-range relink alone is insufficient");
    put(file,580,uint16_t(1));
    file[465]=254;
    check(!inspect().bad(),"zero-influence padding ignored");
    file[467]=254;
    put(file,460,512u|(512u<<10));
    file[465]=0;
    check(!inspect().bad(),"rounded sum cannot underflow into a fourth influence");
    put(file,460,511u|(511u<<10));
    check(inspect().state==Fault::Joint,"positive fourth influence checked");
    file[467]=0;
    put(file,460,1023u);
    file[464]=254;
    check(inspect().state==Fault::Joint && inspect().offset==64,"out-of-rig active joint");
    file[464]=0;
    put(file,436,200.f);
    auto authored=decode(file);
    check(authored.inspect(Span(file).subspan(400,186)).exact,"long edge in the authored reference is legal");

    Watch w;
    w.job.layout=std::make_shared<Layout>(model);
    Record r{{"fixture",800,{{Kind::Npc,2,15,100,101}}}};
    r.change=11;
    auto other=bad;other.offset+=4;other.bits++;
    recovery()={};
    w.report(r,bad,100);
    w.report(r,bad,115);
    check(!recovery().group.model && r.due==285,"same-frame repetition cannot confirm");
    w.report(r,other,300);
    check(!recovery().group.model && r.due==485,"changing bad point gets a prompt third sample");
    w.report(r,bad,500);
    check(recovery().active(500) && w.review.contains("fixture"),"moving fault needs post-reload verification");
    Groups retained{{800,{"",800,{}}}};
    recovery().advance(retained,900);
    check(recovery().active(1100) && !recovery().active(3100),"unready owner prolongs bounded drain");
    recovery()={};
    w.report(r,bad,3200);w.report(r,bad,3400);
    check(w.review.empty() && !recovery().group.model && r.suppressed,"unchanged broken buffer cannot loop");
    w.report(r,{},65000);
    check(!r.suppressed,"clean read rearms");
    w.cooldown.clear();
    r.view.vertex.address=512;r.view.vertex.length=128;
    auto& alias=w.records[900].view.index;
    alias.address=600;alias.length=64;
    w.report(r,bad,66000);w.report(r,bad,66200);
    check(!recovery().group.model,"overlap with another model prevents unsafe partial drain");
    alias.address=640;
    check(!overlaps(alias,r.view.vertex),"adjacent suballocations are independent");
    w.report(r,bad,72000);
    r=Record{r.group,r.view,12};
    w.report(r,bad,72200);
    check(!recovery().group.model,"identical address with a new owner epoch cannot confirm");
    w.report(r,{},72400);
    for(unsigned i=0;i<4;i++){
        auto x=bad;x.row=i%2;
        w.report(r,x,74000+200*i);
    }
    check(!recovery().group.model && !r.first.bad() && r.due==79600,"alternating rows stop after a bounded burst");
}
