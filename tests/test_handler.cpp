// Production logic and painters, only synthetic data in an isolated folder.
#include "Fixture.h"
using namespace fixture;
namespace {
const std::string bath="set:f:pl106_0000",ice="set:f:pl105_0000";
const Target all{"npc002",L"NPC 接待员 npc002",true};
Target outfit(int n){auto t=all;t.costume=n;return t;}
const NpcStatus devil{handlerCostumes[16].body,L"过场 · 已应用 · 差分 5 件",31,{},true};
void persist(Rules& c){
    require(save(c),"save");load();require(*rules.load()==c,"serialization round trip");
}
void logic(){
    auto c=*rules.load();
    auto normal=handlerCostumes[0].body,winter=handlerCostumes[9].body,evil=handlerCostumes[16].body;
    c.npc[normal]={ice};c.npc[winter]={"npc\\npc002\\mod\\npc002"};
    c.npcById["npc002"]={bath};c.npcById["npc710"]={ice};
    persist(c);
    require(fileText(settingsDir/L"rules.txt").find("handler-")==std::string::npos,"legacy format");
    auto original=c;
    {
        Rules uniform=c;uniform.splitHandler=true;
        auto list=targets(uniform);
        int index=0;
        for(auto id:gatheringStaff) {
            require(std::count_if(list.begin(),list.end(),[&](auto& v){return v.key==id && !v.handler() && !v.separate();})==1,"unique staff");
            auto& look=uniform.npcById[id];
            look.base=index++%2?bath:ice;look.overrides[3]=look.base==ice?bath:ice;
        }
        require(index==10,"two hubs");
        persist(uniform);
        for(auto id:gatheringStaff) {
            auto& rule=uniform.npcById.at(id);
            for(auto path:{"npcbs001","npcbs025","npcbs046","npcbs047","npcbs048","npcbs049","npcbs050","npcbs055","npcbs056","npcbs057"}) {
                auto key=std::string("npc\\npcbs\\")+path+"\\"+path;
                uniform.npc[key]={"-"};
                auto result=npcRule(uniform,id,key);
                require(result==&rule && npcSources(*result).size()==5 && result->source(3)!=result->base,"every model uses its owner's mixing rule");
            }
        }
        uniform.npcById["npc710"]={"-"};
        require(npcRule(uniform,"npc710","")->base=="-" && npcRule(uniform,"npc709","")->base!="-","independent restore");
        persist(c);
        pass("10 hub staff listed before arrival, per-person precedence, shared models, mixed waist and restore");
    }
    std::set<std::string> seen;
    for(int i=0;i<handlerCount;i++){
        const auto& costume=handlerCostumes[i];
        require(npcBody(costume.body)&&handlerIndex(costume.body)==i&&seen.insert(costume.body).second,"body mapping");
        require(npcRule(c,"npc002",costume.body)->base==bath,"uniform");
        npcBodies.push_back(costume.body);
    }
    auto roles=targets(c);
    require(std::count_if(roles.begin(),roles.end(),[](auto& r){return r.handler()||r.key.starts_with("npc\\npc002\\");})==1,"single role");
    pass("17 original paths valid, one target, old ID priority preserved");
    auto set=[&](Target target,Action action,int i=-1,std::string model=""){
        auto d=findDonor(model);Row row{d,d?d->suit:nullptr};
        return edit(c,target,devil,action,i,d?&row:nullptr);
    };
    require(set(all,Action::Separate)==EditResult::Changed,"separate mode");
    for(int i=0;i<handlerCount;i++){
        require(npcRule(c,"npc002",handlerCostumes[i].body)->base==bath,"all inherit");
        require(set(outfit(i),Action::Equip,-1,ice)==EditResult::Changed,"write");
        require(npcRule(c,"npc002",handlerCostumes[i].body)->base==ice,"separate");
        require(set(outfit(i),Action::Inherit)==EditResult::Changed,"unset");
    }
    require(set(outfit(9),Action::Follow)==EditResult::Changed && npcRule(c,"npc002",winter)->base=="-","winter original");
    require(npcRule(c,"npc002",normal)->base==bath,"normal body separate");
    require(set(outfit(16),Action::Equip,3,ice)==EditResult::Changed,"mix on inherited");
    auto parts=npcSources(*npcRule(c,"npc002",evil));
    for(int i=0;i<5;i++)require(parts[i]==findDonor(i==3?ice:bath)->pieces[i],"part donor");
    require(npcRule(c,"npc710",evil)->base==ice && npcRule(c,"npc002","npc\\npc002\\mod\\npc002_01")->base==bath,"unrelated and unknown");
    persist(c);
    pass("17 separate looks, explicit native, inherited mix, stable save and ID isolation");
    require(set(outfit(16),Action::RestoreSlot,3)==EditResult::Changed,"undo");
    require(set(outfit(16),Action::Equip,-1,ice)==EditResult::Changed,"different set");
    require(set(outfit(16),Action::Equip,3,bath)==EditResult::Changed,"mix");
    auto saved=c.handlerOutfits;
    require(set(outfit(16),Action::Unified)==EditResult::Changed,"back");
    require(set(outfit(16),Action::Follow)==EditResult::Unavailable && c.handlerOutfits==saved,"stale request blocked");
    persist(c);
    for(auto& d:handlerCostumes)require(npcRule(c,"npc002",d.body)->base==bath,"unified after restart");
    require(set(all,Action::Separate)==EditResult::Changed && c.handlerOutfits==saved,"recover");
    persist(c);
    require(npcRule(c,"npc002",evil)->source(3)==bath && npcRule(c,"npc002",evil)->base==ice,"recovered mix");
    require(c.npc==original.npc && c.npcById==original.npcById,"legacy preserved");
    require(set(outfit(0),Action::Equip,-1,bath)==EditResult::Changed,"pin matching set");
    require(set(outfit(0),Action::Inherit)==EditResult::Changed,"unpin");
    require(set(outfit(16),Action::Inherit)==EditResult::Changed && npcRule(c,"npc002",evil)->base==bath,"inherit");
    require(set(outfit(9),Action::Inherit)==EditResult::Changed,"no winter override");
    require(set(all,Action::Unified)==EditResult::Changed && c==original,"exact restore");
    persist(c);
    pass("toggle twice, pin matching look, stale edit rejection, per-slot undo, exact restore");
}
void hidden(){
    HWND host=CreateWindowExW(0,L"STATIC",L"handler test",WS_POPUP,0,0,1,1,nullptr,nullptr,module,nullptr);
    require(host && !IsWindowVisible(host),"no foreground");
    Panels p;auto& w=p.hosted;auto& service=p.service;
    service.scan(0);require(w.create(host),"hidden child");auto page=w.panel;
    MoveWindow(page,0,0,1185,627,FALSE);
    auto choose=[&](std::string key){
        auto at=std::find_if(w.roles.begin(),w.roles.end(),[&](auto& item){return item.key==key;});
        require(at!=w.roles.end(),"target");w.selectTarget(int(at-w.roles.begin()));
    };
    choose("npc002");
    auto flush=[&](){service.drain();w.refreshStatus();};
    require(w.layout.handlerSpace>0 && SendMessageW(w.costumes,CB_GETCOUNT,0,0)==17,"handler modeBar");
    auto mode=[&](int i){
        auto b=w.layout.bar().mode(i);auto c=w.hit(b.x+5,b.y+5);
        require(c.hit==Hit::HandlerMode && c.at==i,"mode hit");
        w.click(c);flush();require(w.v.target.separate()==bool(i),"mode applied");
    };
    mode(1);
    require(GetWindowLongPtrW(w.costumes,GWL_STYLE)&WS_VISIBLE,"visible on separate");
    SetWindowTextW(w.filter,L"冰狼");
    for(int i=0;i<handlerCount;i++){
        require(SendMessageW(w.costumes,CB_SETCURSEL,i,0)==i,"selection");
        SendMessageW(page,WM_COMMAND,MAKEWPARAM(CostumeId,CBN_SELCHANGE),LPARAM(w.costumes));
        require(w.v.target.costume==i && !w.v.rows.empty(),"selected index");
    }
    require(w.query==L"冰狼" && w.v.rows.size()==1,"kept filter");
    w.apply(Action::Equip,-1,&w.v.rows[0]);flush();
    require(rules.load()->handlerOutfits.at(handlerCostumes[16].body).base==ice,"saved from UI");
    mode(0);mode(1);
    require(w.v.target.costume==16 && w.query==L"冰狼","same page and selection");
    choose("npc709");
    require(!w.layout.handlerSpace && !(GetWindowLongPtrW(w.costumes,GWL_STYLE)&WS_VISIBLE),"hidden elsewhere");
    choose("npc002");MoveWindow(page,0,0,394,339,FALSE);
    w.switchPane(true);require(!(GetWindowLongPtrW(w.costumes,GWL_STYLE)&WS_VISIBLE),"detail");
    w.switchPane(false);require(GetWindowLongPtrW(w.costumes,GWL_STYLE)&WS_VISIBLE,"list");
    require(!IsWindowVisible(page),"still background");
    DestroyWindow(page);DestroyWindow(host);
    pass("hidden Windows child, mode clicks, 17 selections, filter, resize, other NPCs");
}

void render(fs::path dest){
    View v;v.target=outfit(16);v.state=devil;
    Catalog c;c.scan();v.rows=c.rows(true,false,Tab::All,L"");
    auto ruleset=*rules.load();ruleset.handlerOutfits[handlerCostumes[16].body].overrides[3]=bath;
    rules.store(std::make_shared<const Rules>(ruleset));
    for(int w:{391,518,633,634,635,650,790,855,1200})
    for(int h:{312,350,375,418,486,598,821}){
        HubLayout l;l.resize(w,h,96,false,true);
        v.pageSize=l.count;
        auto modeBar=l.bar();
        require(modeBar.choices().w>=166 && modeBar.choices().y+modeBar.choices().h<l.searchBox(true).y,"modeBar space");
        for(int i=0;i<2;i++) {
            auto b=modeBar.mode(i);
            require(l.hit(v,b.x+4,b.y+4)==Cursor{Hit::HandlerMode,i},"button zones");
        }
        for(int i=0;i<l.count && i<v.count();i++){
            auto b=l.row(i);
            require(l.hit(v,b.x+8,b.y+4)==Cursor{Hit::Source,i,-1},"list position");
        }
        l.details=true;
        for(int i=0;i<3;i++){
            auto b=handlerReset(l.reset(false,0),true,i);
            require(l.hit(v,b.x+1,b.y+1).hit==(i==0?Hit::Inherit:i==1?Hit::Reset:Hit::ResetSet),"actions");
        }
    }
    auto draw=[&](std::wstring name,int width,int height,Theme skin,bool detail=false){
        auto cfg=rules.load();Wearing wearing(v.target,v.state,*cfg);
        HubLayout l;l.resize(width,height,144,detail,true);v.pageSize=l.count;
        Bitmap bm(width,height,PixelFormat32bppARGB);
        {Graphics g(&bm);Brushwork p(g,skin);g.ScaleTransform(l.scale,l.scale);
         paintPage(p,l,v,wearing,{36,120});
         auto section=[&](Box b,auto fun){auto state=g.Save();g.TranslateTransform(b.x,b.y);fun(b.w,b.h);g.Restore(state);};
         section(l.selector(),[&](float w,float h){hubTarget(p,w,h,v.target,false);});
         for(int i=0;i<2;i++)section(l.themeBox(i),[&](float w,float h){auto option=i?Theme::Classic:Theme::Light;p.themeButton(w,h,option,skin==option,false,false);});
         if(l.list()){
           auto b=l.searchBox(true);p.text({b.x+29,b.y,b.w-58,b.h},L"搜索套装名或 pl 编号",13.4f,p.colors.hint);
           if(v.target.separate())section(l.bar().choices(),[&](float w,float h){hubTarget(p,w,h,Target{"",handlerCostumes[v.target.costume].title},false);});
         }
        }
        savePng(bm,dest/(name+L".png"));
    };
    draw(L"分衣装",1185,627,Theme::Light);
    draw(L"深色",1185,627,Theme::Classic);
    draw(L"窄窗",832,450,Theme::Light);
    draw(L"窄窗详情",832,450,Theme::Light,true);
    draw(L"紧凑双栏",955,474,Theme::Light);
    v.target=outfit(9);draw(L"冬装继承",1185,627,Theme::Light);
    v.target=all;ruleset.splitHandler=false;rules.store(std::make_shared<const Rules>(ruleset));
    draw(L"统一换装",1185,627,Theme::Light);
    v.target=outfit(16);ruleset.splitHandler=true;rules.store(std::make_shared<const Rules>(ruleset));
    v.pageSize=visibleRows-1;
    for(int j=0;j<v.pageSize;j++){
       auto b=sourceRow(j);require(v.hit(b.x+2,b.y+v.extra()+1,900)==Cursor{Hit::Source,j,-1},"popup");
    }
    for(auto skin:{Theme::Light,Theme::Classic})for(bool en:{false,true}){
    ui::PaintLanguage locale(en);
    Bitmap bm(920,828,PixelFormat32bppARGB);
    {Graphics g(&bm);Brushwork p(g,skin);Wearing wearing(v.target,v.state,ruleset);
     g.Clear(Color(0xffe2e7f0));paintLeft(p,v,wearing);auto state=g.Save();g.TranslateTransform(572,0);paintRight(p,v,wearing);g.Restore(state);
     for(int i=0;i<2;i++){auto b=popupTheme(i);state=g.Save();g.TranslateTransform(b.x,b.y);p.themeButton(b.w,b.h,i?Theme::Classic:Theme::Light,(i!=0)==(skin==Theme::Classic),false,false);g.Restore(state);}
     state=g.Save();g.TranslateTransform(popupLanguage.x,popupLanguage.y);
     p.languageButton(popupLanguage.w,popupLanguage.h,false,false,false);g.Restore(state);
     p.text({56,116+v.extra(),248,37},ui::tr(L"搜索套装名或 pl 编号",L"Search by set or pl ID"),16,p.colors.hint);
     for(int i=0;i<2;i++){auto b=i?popupBar().choices():popupSelector();state=g.Save();g.TranslateTransform(b.x,b.y);paintTarget(p,b.w,b.h,i?Target{"",handlerCostumes[16].title}:all,false);g.Restore(state);}
    }
    savePng(bm,dest/((en?std::wstring(L"en-"):L"")+(skin==Theme::Light?L"独立面板.png":L"独立深色.png")));
    }
    pass("63 responsive layouts, all actions, popup rows and eight GDI+ previews");
}
}
int wmain(int argc,wchar_t** argv)try{
    require(argc==3 && fs::path(argv[1]).is_absolute() && fs::path(argv[2]).is_absolute(),"paths");
    Gdiplus::GdiplusStartupInput in;ULONG_PTR token{};
    require(Gdiplus::GdiplusStartup(&token,&in,nullptr)==Gdiplus::Ok,"GDI+");
    setup(argv[1]);logic();hidden();render(argv[2]);
    Gdiplus::GdiplusShutdown(token);return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
