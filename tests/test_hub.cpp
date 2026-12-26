#include "Fixture.h"
using namespace fixture;
namespace {
int addCalls{},removeCalls{};
WphResult outcome=WPH_OK;
WphResult WINAPI enroll(const WphPluginV1* p,WphHandle* out){
    require(p && p->size==sizeof(WphPluginV1) && !std::strcmp(p->id,"world.makeover")
         && !wcscmp(p->name,L"外观管理器") && !wcscmp(p->version,WMP_VERSION_W) &&
        p->create_page && !p->open_window && p->context && !*out,"registration identity");
    ++addCalls;*out=765;
    return outcome;
}
WphResult WINAPI retire(WphHandle h){
    require(h==765,"unregister retains original handle");
    ++removeCalls;return outcome;
}
WphApiV1 api{sizeof(WphApiV1),1,enroll,retire};
const WphApiV1* lookup(){return &api;}
const WphApiV1* absent(){return nullptr;}
void binding(){
    auto ini=nativeRoot/L"plugins/WorldPluginHub/settings.ini";
    auto config=[&](const char* text){std::ofstream(ini)<<"[Hub]\n"<<text<<"\n";};
    config("ToggleVK=36\nToggleVK2=120");
    hub::Binding b;auto tick=[&](uint64_t t){b.poll(t,false,createPage,&b,lookup);};
    b.poll(0,false,createPage,&b,absent);
    require(!b.active() && !addCalls,"no hub");
    b.poll(1000,true,createPage,&b,lookup);
    require(!b.active() && !addCalls,"late host must not interrupt an edit");
    api.abi=2;tick(2000);api.abi=1;api.size=sizeof(api)-1;tick(3000);api.size=sizeof(api);
    require(!b.active() && !addCalls,"incorrect abi");
    outcome=WPH_NOT_READY;tick(4000);tick(4200);
    require(!b.active() && addCalls==1 && !b.retiring,"not ready, stale candidate");
    outcome=WPH_BUSY;tick(5000);require(!b.active() && addCalls==2,"retry on busy");
    outcome=WPH_OK;tick(6000);tick(7000);tick(8000);
    require(b.active() && addCalls==3 && b.current.load()==hub::Keys{36,120},"registered once");
    pass("missing, late, busy, not ready, wrong version, exactly one native registration");
    require(b.current.load().label()==L"Home / F9","default pair");
    config("ToggleVK=36\nToggleVK2=75");tick(9000);
    config("ToggleVK=118\nToggleVK2=75");tick(9125);
    require(b.current.load().label()==L"Home / F9","transient pair");
    tick(9250);require(b.current.load().label()==L"F7 / K","custom pair");
    config("ToggleVK=118\nToggleVK2=0");tick(10400);tick(10550);
    require(b.current.load().label()==L"F7","single");
    config("ToggleVK=116\nToggleVK2=116");tick(11600);tick(11800);
    require(b.current.load().label()==L"F5","de-duplicate");
    for(auto bad:{"ToggleVK=900","ToggleVK2=2","ToggleVK=3X","ToggleVK=27","ToggleVK=118\nToggleVK=112","ToggleVK=118\nToggleVK2="}){
        config(bad);require(!hub::readKeys(ini),"validated header");
    }
    tick(13000);tick(14000);require(b.current.load().label()==L"F5","do not apply malformed pair");
    config("ToggleVK=33");tick(15000);tick(15200);
    require(b.current.load().label()==L"PgUp","custom primary");
    config("Compact=1");tick(16300);tick(16500);
    require(b.current.load().label()==L"F10","legacy default");
    pass("dual keys, staged writes, remove second, legacy, duplicate and invalid values");
    b.retiring=true;outcome=WPH_BUSY;tick(18000);tick(19000);
    require(b.active() && removeCalls==2,"busy held");
    outcome=WPH_OK;tick(20000);tick(21000);require(!b.active() && removeCalls==3 && addCalls==3,"stop");
    for(auto result:{WPH_INVALID,WPH_DUPLICATE_ID,WPH_ERROR}){
        int n=addCalls;hub::Binding failed;
        outcome=result;
        for(int t=0;t<=3000;t+=1000)failed.poll(t,false,createPage,&failed,lookup);
        require(failed.retiring && !failed.active() && addCalls==n+1,"fallback on terminal failure");
    }
    pass("registration rejection, conflict, busy unregister, no registration after retirement");
}
void heapVisibility(){
    Panels panels;
    for(auto page:{&panels.hosted,&panels.popup})
    for(auto target:{Target{"self",L"本地猎人"},bar,Target{"npc002",L"接待员",true}}){
        auto& w=*page;
        w.v.target=target;
        w.layout.resize(975,627,144,false,target.handler());
        auto box=[&](){return w.embedded?w.layout.searchBox(w.v):w.v.searchBox();};
        auto wide=box();
        w.setHeapVisible(true);
        auto narrow=box(),button=w.heapButton();
        auto x=button.x+button.w/2,y=button.y+button.h/2;
        require(w.hit(x,y).hit==Hit::Heap && narrow.w<wide.w,"DX12 heap button");
        require(std::abs(wide.x+wide.w-button.x-button.w)<.01f,"button fits search row");
        w.heapOpen=true;w.chooseHeap(6);
        require(w.confirmed==6,"pending 1024 confirmation");
        w.pressed=w.v.cursor={Hit::HeapMode,6};
        w.setHeapVisible(false);
        require(!w.heapOpen && w.confirmed==-1 && w.pressed.hit==Hit::None &&
                w.v.cursor.hit==Hit::None,"hide cancels confirmation and pointer state");
        w.click({Hit::Heap});w.click({Hit::HeapMode,6});
        require(!w.heapOpen && w.confirmed==-1 && w.hit(x,y).hit==Hit::Search,"DX11 reuses button space");
        w.v.filtering=true;
        require(w.hit(wide.x+wide.w-4,y).hit==Hit::Clear,"clear moved to wide edge");
        w.v.filtering=false;
    }
    pass("DX12 heap visibility and DX11 search, standalone and embedded");
}
void shotStyle(const fs::path& out,const Contents& data,View v,int w,int h,int dpi,bool right,Theme skin){
    HubLayout l;l.resize(w,h,dpi,right);v.pageSize=l.count;
    v.rows=data.catalog.rows(v.target.npc(),v.male,v.tab,L"",&data.singles);
    Bitmap bm(w,h,PixelFormat32bppARGB);
    {
        Graphics g(&bm);g.Clear(Color(palette(skin).page));Brushwork p(g,skin);
        g.ScaleTransform(l.scale,l.scale);
        Wearing worn(v.target,v.state,*rules.load());
        paintPage(p,l,v,worn,{36,120});
        auto state=g.Save();auto target=l.selector();
        g.TranslateTransform(target.x,target.y);hubTarget(p,target.w,target.h,v.target,false);g.Restore(state);
        for(int k=0;k<2;k++){
            auto box=l.themeBox(k);auto option=k?Theme::Classic:Theme::Light;
            auto prev=g.Save();g.TranslateTransform(box.x,box.y);
            p.themeButton(box.w,box.h,option,skin==option,false,false);g.Restore(prev);
        }
        if(l.list()){
            auto f=l.searchBox(v);
            p.text({f.x+29,f.y,f.w-58,f.h},f.w-58<156?ui::tr(L"搜索套装 / pl",L"Search / pl"):ui::tr(L"搜索套装名或 pl 编号",L"Search by set or pl ID"),13.4f,p.colors.hint);
            PanelService service;
            Surface page(service,true);
            page.layout=l;page.v=v;
            page.paintHeap(p);
        }
    }
    savePng(bm,out);
}
void shot(const fs::path& out,const Contents& data,View v,int w,int h,int dpi,bool right=false){
    auto dark=out.parent_path()/L"深色";fs::create_directories(dark);
    shotStyle(out,data,v,w,h,dpi,right,Theme::Light);
    shotStyle(dark/out.filename(),data,v,w,h,dpi,right,Theme::Classic);
    ui::PaintLanguage en(true);
    auto dir=out.parent_path()/"en";
    fs::create_directories(dir);
    shotStyle(dir/out.filename(),data,v,w,h,dpi,right,Theme::Light);
}
void verifyLayouts(const Contents& data){
    size_t probes=0,pages=0;
    for(unsigned dpi:{96u,120u,144u,192u,240u})
    for(int width:{362,392,442,518,620,633,634,635,636,645,650,790,904,1120,1560,1920,2560})
    for(int height:{232,252,301,350,368,375,388,418,486,620,920,1440})
    for(auto target:{bar,gang,peer,Target{"self",L"本地猎人"}}){
        View v;v.target=target;v.state=atBar;
        v.rows.resize(40);for(auto& r:v.rows)r.suit=&suits[0];
        for(bool right:{false,true}){
            HubLayout l;l.resize(MulDiv(width,dpi,96),MulDiv(height,dpi,96),dpi,right);
            if(right && l.split)continue;
            require(!l.split || (l.side>=259.99f && l.left>=369.99f),"invalid split widths");
            v.pageSize=l.count;
            auto inside=[&](Box b){
                require(b.w>0 && b.h>0 && b.x>=0 && b.y>=0 && b.x+b.w<=l.width+.5 && b.y+b.h<=l.height+.5,"hit box outside");
            };
            auto hit=[&](Box b,Hit expected,int at=-1,int part=-1){
                inside(b);
                float x=std::round((b.x+b.w*.5f)*l.scale)/l.scale;
                float y=std::round((b.y+b.h*.5f)*l.scale)/l.scale;
                auto c=l.hit(v,x,y);
                if(c!=Cursor{expected,at,part}){
                    std::cerr<<"layout "<<width<<" "<<height<<" "<<dpi<<" "<<target.key<<" "<<right<<" @ "<<x<<","<<y
                        <<" got="<<int(c.hit)<<" "<<c.at<<" "<<c.slot<<" expected="<<int(expected)<<" "<<at<<" "<<part<<std::endl;
                    require(false,"wrong action");
                }
                ++probes;
            };
            auto select=l.selector(),sun=l.themeBox(0),moon=l.themeBox(1);
            inside(select);inside(sun);inside(moon);
            require(select.w>=170 && select.x+select.w+5<sun.x && sun.x+sun.w<moon.x &&
                moon.x+moon.w<(l.split?l.left:l.changePane().x) && moon.h>=24 && sun.w>=38,
                "theme control clipped or overlaps a neighbor");
            if(!l.split)hit(l.changePane(),Hit::Switch);
            if(l.list()){
                hit(l.searchBox(v),Hit::Search);
                if(v.target.npc())for(int i=0;i<2;i++)hit(l.sexBox(i),Hit::Gender,i);
                for(int i=0;i<(v.target.npc()?5:4);i++)hit(l.tab(i,v.target.npc()),Hit::Category,i);
                for(int start:{0,std::max(0,v.maxFirst())}){
                    v.first=start;
                    for(int i=0;i<v.end()-v.first;i++){
                        auto b=l.row(i);b.w=l.nameWidth();
                        hit(b,Hit::Source,v.first+i);
                        for(int j=0;j<5;j++)hit(l.square(l.cell(i,j)),Hit::Source,v.first+i,j);
                    }
                    if(v.maxFirst())hit(l.knob(v),Hit::Track);
                }
            }
            if(l.detail()){
                bool one=target.personal();
                for(int i=0;i<5;i++){
                    auto b=l.slot(i,v.peers());b.w=28;b.h=std::min(b.h,21.f);
                    hit(b,Hit::Slot,i);
                }
                if(v.peers())for(int i=-1;i<5;i++)for(int j=one?0:1;j<3;j++)
                    hit(l.mode(i,j,one),modeHit(j),i);
                else if(target.npc()){
                    hit(l.reset(true,0),Hit::ResetSet);hit(l.reset(true,1),Hit::Reset);
                }else hit(l.reset(false,0),Hit::Reset);
            }
            ++pages;
        }
    }
    require(data.roles.size()>=8,"targets");
    std::cout<<"PASS responsive layouts="<<pages<<" hit tests="<<probes<<" 96-240 dpi, sidebars, min size and compact detail\n";
}

#include "LinkFixture.inl"
void operations(const fs::path& dest){
    PanelService s;
    s.scan(10);
    auto d=s.contents.load();require(d && d->singles.size()>=5,"publish snapshot");
    auto items=d->catalog.rows(true,false,Tab::All,L"");
    auto mine=d->catalog.rows(false,false,Tab::All,L"");
    require(items[0].model==L"pl105_0000" && items[1].model==L"pl106_0000","catalog fixtures");
    auto start=rules.load();
    auto first=rules.load()->npcById.at("npc709");
    auto issue=[&](Target tg,Action act,int part=-1,std::optional<Row> r={}){
        require(s.send({tg,act,part,r,atBar}),"queue");
    };
    issue(bar,Action::Equip,3,items[1]);s.drain();
    require(!s.last.load()->notice.empty() && start==rules.load(),"NPC requires base");
    issue(bar,Action::Equip,-1,items[0]);issue(bar,Action::Equip,3,items[1]);
    require(start==rules.load(),"UI thread wrote rules");
    s.drain();require(s.last.load()->npcChanged && s.last.load()->notice.empty(),"worker apply NPC");
    auto cfg=rules.load();
    require(cfg->npcById.at("npc710").base=="set:f:pl105_0000" &&
        cfg->npcById.at("npc710").overrides[3]=="set:f:pl106_0000" && cfg->npcById.at("npc709")==first,"isolated waist");
    pass("queued base and waist in order, preserved other NPC, no save in UI callback");
    verifyLayouts(*d);
    View v;v.target=bar;v.state=atBar;v.cursor={Hit::Source,1,3};
    linkFixture(dest,*d,v);
    shot(dest/L"NPC-正常.png",*d,v,975,627,144);
    shot(dest/L"NPC-展开侧栏.png",*d,v,969,627,144);
    auto longName=v;longName.target={"npc709",L"NPC 酒场的斗技场接待员 npc709",true};longName.cursor={};longName.state={};
    shot(dest/L"NPC-长名称.png",*d,longName,951,627,144);
    shot(dest/L"NPC-精简侧栏.png",*d,v,1185,627,144);
    shot(dest/L"NPC-最小列表.png",*d,v,393,238,96);
    shot(dest/L"NPC-最小详情.png",*d,v,393,238,96,true);
    shot(dest/L"NPC-大窗口.png",*d,v,1200,734,96);
    v.cursor={};v.tab=Tab::Singles;
    shot(dest/L"NPC-单体.png",*d,v,650,418,96);
    issue(bar,Action::RestoreSet);s.drain();
    require(rules.load()->npcById.at("npc710").overrides==Parts{},"reset overrides");
    issue(bar,Action::Follow);s.drain();
    require(rules.load()->npcById.find("npc710")==rules.load()->npcById.end(),"remove specific");
    Target self{"self",L"本地猎人"};
    issue(self,Action::Equip,-1,mine[0]);issue(self,Action::Equip,3,mine[1]);s.drain();
    require(rules.load()->self==Slots{300,300,300,512,300},"local mix");
    v={};shot(dest/L"猎人-正常.png",*d,v,650,418,96);
    v.heapVisible=true;
    shot(dest/L"猎人-DX12.png",*d,v,650,418,96);
    v.heapVisible=false;
    issue(gang,Action::Copy);issue(gang,Action::Equip,3,mine[0]);s.drain();
    require(rules.load()->peers==Slots{-2,-2,-2,300,-2},"global copy and fixed waist");
    auto stored=fileText(settingsDir/L"rules.txt");
    issue(peer,Action::Equip,-1,mine[0]);issue(peer,Action::Native,0);issue(peer,Action::Copy,3);issue(peer,Action::Inherit,4);
    s.drain();require(personalRule(4,94)==Slots{-1,300,300,-2,-3},"peer precedence");
    require(stored==fileText(settingsDir/L"rules.txt"),"saved individual");
    auto snap=*hunterViews.load();
    auto& person=snap.rows[4];person.personal=personalRule(4,94);person.policy=combine(rules.load()->peers,person.personal);
    person.actual=person.target={239,300,300,512,300};person.ready=person.finished=31;
    person.matched=30;person.verified=4;person.partial=16;person.expected=20;
    publishHunters(snap);
    v.target=peer;
    shot(dest/L"指定猎人-正常.png",*d,v,975,627,144);
    shot(dest/L"指定猎人-精简.png",*d,v,790,418,96);
    shot(dest/L"指定猎人-大窗口.png",*d,v,1120,710,96);
    shot(dest/L"指定猎人-最小详情.png",*d,v,393,238,96,true);
    shot(dest/L"指定猎人-矮窗.png",*d,v,650,340,96);
    v.target=gang;shot(dest/L"全体猎人.png",*d,v,975,627,144);
    issue(peer,Action::Equip,-1,mine[1]);person.generation++;publishHunters(snap);s.drain();
    require(!s.last.load()->notice.empty() && personalRule(4,95)==inheritAll,"reject stale request");
    v.target=peer;shot(dest/L"猎人已离场.png",*d,v,975,627,144);
    issue(gang,Action::Native);issue(self,Action::Follow);s.drain();
    require(*rules.load()==*start,"restore all");
    auto rulesTmp=settingsDir/L"rules.tmp";fs::create_directories(rulesTmp);
    issue(self,Action::Equip,-1,mine[0]);s.drain();
    require(!s.last.load()->notice.empty() && *rules.load()==*start,"save failure changed active rules");
    fs::remove(rulesTmp);
    pass("self, peers, copy, own, inherit, departure, native reset, write failure, temporary settings only");
    s.suspend({bar,Tab::Presets,3,true,true,L"浴场"});
    auto saved=s.resume();
    require(saved.target==bar && saved.first==3 && saved.tab==Tab::Presets && saved.male && saved.details && saved.query==L"浴场","session restore");
    pass("session keeps NPC, category, gender, pane, query and first row");
}
}
int wmain(int argc,wchar_t** argv)try{
    require(argc==3 && fs::path(argv[1]).is_absolute() && fs::path(argv[2]).is_absolute(),"arguments");
    Gdiplus::GdiplusStartupInput in;ULONG_PTR token{};
    require(Gdiplus::GdiplusStartup(&token,&in,nullptr)==Gdiplus::Ok,"GDI+ init");
    setup(argv[1]);binding();heapVisibility();operations(argv[2]);
    Gdiplus::GdiplusShutdown(token);
    pass("isolated UI and worker");return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
