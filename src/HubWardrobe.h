#pragma once
#include "WardrobeView.h"
#include "PanelHub.h"
#include <cmath>

namespace wm::wardrobe {
// One set of rectangles for Win32 controls, painting and hit tests. Height
// controls row count instead of shrinking the original 828px popup to fit.
struct HubLayout {
    float scale{1},width{},height{},left{},right{},side{},head{},pad{},step{},gy{},gh{},lo{};
    bool split{},details{},shortPage{},roomy{};
    int count{};
    float handlerSpace{};
    HandlerBar bar() const {return {{pad,head+6,left-2*pad,inputH()}};}
    bool list() const {return split || !details;}
    bool detail() const {return split || details;}
    void resize(int w,int h,unsigned dpi,bool showDetail,bool handler=false) {
        float base=std::max(.75f,dpi/96.f);
        float fill=std::min(w/932.f,h/593.f);
        scale=std::max(.01f,std::min({std::max(base,fill),w/391.f,h/312.f}));
        width=w/scale;height=h/scale;
        split=width>=634;
        details=showDetail;
        shortPage=height<375;
        roomy=height>=486;
        pad=shortPage?11.f:14.f;
        head=shortPage?42.f:49.f;
        // At the split threshold reserve 374 logical pixels for the left panel
        // plus the gap. The upper bound must never be below the lower bound.
        side=split?std::clamp(width*.394f,260.f,width-374.f):width;
        left=split?width-side-4:width;
        right=split?width-side:0;
        handlerSpace=handler?inputH()+6:0;
        gy=head+handlerSpace+(shortPage?82:roomy?108:96);
        lo=height-(roomy?58:shortPage?31:36);
        gh=lo-gy-2;
        count=std::max(2,int(gh/(roomy?48.f:shortPage?37.f:41.f)));
        step=gh/count;
    }
    bool localSwitch{};
    float controlsEnd() const {return left-pad-(split?0.f:98.f);}
    Box languageBox() const {return {controlsEnd()-50,10,50,head-17};}
    float topEnd() const {return controlsEnd()-(localSwitch?55.f:0.f);}
    float titleWidth() const {return topEnd()>=365?79.f:topEnd()>=310?48.f:pad;}
    Box themeBox(int i) const {
        float last=topEnd();
        float cell=last>=416?62.f:last>=340?45.f:40.f;
        return {last-(2-i)*cell,10,cell-1,head-17};
    }
    Box selector() const {
        float x=titleWidth();
        return {x,10,themeBox(0).x-7-x,head-17};
    }
    Box changePane() const {return {left-pad-91,10,91,head-17};}
    float inputH() const {return shortPage?24.f:roomy?35.f:30.f;}
    Box searchBox(const View& v) const {
        return {pad,head+handlerSpace+7,left-2*pad-(v.target.npc()?128:0)-(v.heapVisible?76:0),inputH()};
    }
    Box sexBox(int i) const {
        return {left-pad-121+62*i,head+handlerSpace+7,59,inputH()};
    }
    Box tab(int n,bool npc) const {
        float w=(left-2*pad+3)/(npc?5.f:4.f);
        return {pad+n*w,head+handlerSpace+12+inputH(),w-3,shortPage?22.f:roomy?30.f:26.f};
    }
    Box row(int index) const {return {pad,gy+index*step,left-pad*2-10,step};}
    float nameWidth() const {return std::clamp(row(0).w*.425f,147.f,310.f);}
    float span() const {return (row(0).w-nameWidth())/5;}
    Box cell(int index,int part) const {
        return {pad+nameWidth()+part*span(),gy+index*step,span(),step};
    }
    static Box square(Box b) {
        float size=std::min({b.w-5,b.h-5,53.f});
        return {b.x+(b.w-size)*.5f,b.y+(b.h-size)*.5f,size,size};
    }
    Box rail() const {return {left-pad-8,gy,12,gh};}
    Box knob(const View& v) const {
        if(!v.maxFirst())return {};
        float h=std::max(23.f,gh*count/v.count());
        return {rail().x+3.5f,gy+(gh-h)*v.first/v.maxFirst(),5,h};
    }
    float section() const {return split?head:head+(shortPage?28:35);}
    float bodyY() const {return section()+4;}
    float actionY() const {return height-(shortPage?39:roomy?54:46);}
    float slotH(bool peers) const {
        float bottom=peers?height-(shortPage?67:roomy?128:94):actionY()-(shortPage?38:roomy?82:58);
        return (bottom-bodyY())/5;
    }
    Box slot(int i,bool peers) const {
        float pitch=slotH(peers);
        return {right+pad,bodyY()+i*pitch,side-2*pad,pitch};
    }
    Box reset(bool pair,int i) const {
        float w=(side-2*pad-(pair?6:0))/(pair?2:1);
        return {right+pad+i*(w+6),actionY(),w,height-actionY()-pad};
    }
    bool inlineMode() const {return slotH(true)<49.f;}
    bool peerSubline()const{return !inlineMode() && slotH(true)>=65.f;}
    Box mode(int i,int a,bool single) const {
        Box b=slot(i<0?4:i,true);
        int n=single?3:2,index=single?a:a-1;
        if(i<0){
            float x=roomy?0.f:shortPage?31.f:39.f;
            float w=(b.w-x+3)/n;
            return {b.x+x+index*w,b.y+b.h+(roomy?31:6),w-3,shortPage?23.f:roomy?33.f:27.f};
        }
        if(inlineMode()){
            float w=std::min(single?48.f:69.f,b.w*.56f/n);
            return {b.x+b.w-(n-index)*w,b.y+(b.h-std::min(b.h-4,28.f))*.5f,w-2,std::min(b.h-4,28.f)};
        }
        float h=std::clamp(b.h*(peerSubline()?.32f:.43f),21.f,32.f);
        float w=(b.w+3)/n;
        return {b.x+index*w,b.y+b.h-h-4,w-3,h};
    }
    Box linkBox() const {
        float y=split?4:head+1;
        return linkButton(right+pad,y,side-pad*2,section()-y-1);
    }
    Box linkBody() const {return {right+pad,bodyY(),side-pad*2,height-bodyY()-7};}
    Cursor hit(const View& v,float x,float y) const {
        if(!split && changePane().has(x,y))return {Hit::Switch};
        if(detail() && x>=right){
            if(linkBox().has(x,y))return {v.target.group()?Hit::LocalFace:Hit::Link};
            if(v.showLink){
                if(v.target.key!="self" && localFaceBox(linkBody()).has(x,y))return {Hit::LocalFace};
                if(v.canCycle() && nextInstanceBox(linkBody()).has(x,y))return {Hit::NextInstance};
                return {};
            }
            if(v.peers()){
                bool single=v.target.personal();
                for(int i=-1;i<5;i++){
                    for(int a=single?0:1;a<3;a++)if(mode(i,a,single).has(x,y))return {modeHit(a),i};
                    if(i>=0 && slot(i,true).has(x,y)){
                        auto first=mode(i,single?0:1,single);
                        if(inlineMode()?x<first.x:y<first.y)return {Hit::Slot,i};
                    }
                }
            }else{
                auto cfg=rules.load();
                if(!cfg)return {};
                Wearing worn(v.target,v.state,*cfg);
                if(!worn.base || worn.base->suit)
                    for(int i=0;i<5;i++)if(slot(i,false).has(x,y))return {Hit::Slot,i};
                if(v.target.separate())return handlerHit(reset(false,0),worn,x,y);
                bool pair=worn.mixed();
                if(reset(pair,0).has(x,y))return {pair?Hit::ResetSet:Hit::Reset};
                if(pair && reset(true,1).has(x,y))return {Hit::Reset};
            }
            return {};
        }
        if(!list() || x<0 || x>=left || y<0 || y>=height)return {};
        bool npc=v.target.npc();
        if(v.target.handler() && bar().box.has(x,y))return bar().hit(x,y);
        auto filter=searchBox(v);
        if(filter.has(x,y))return {v.filtering && x>filter.x+filter.w-27?Hit::Clear:Hit::Search};
        if(npc && v.tab!=Tab::Singles)for(int i=0;i<2;i++)if(sexBox(i).has(x,y))return {Hit::Gender,i};
        for(int i=0;i<(npc?5:4);i++)if(tab(i,npc).has(x,y))return {Hit::Category,i};
        if(v.maxFirst() && rail().has(x,y))return {Hit::Track};
        for(int n=v.first;n<v.end();n++){
            if(!row(n-v.first).has(x,y))continue;
            if(v.rows[n].suit)for(int i=0;i<5;i++)
                if(square(cell(n-v.first,i)).inset(-2).has(x,y))return {Hit::Source,n,i};
            return {Hit::Source,n,-1};
        }
        return {};
    }
};

inline void hubButton(Brushwork& p,Box b,std::wstring_view text,bool over,bool on=false,
                      bool active=true,float size=14.f) {
    if(p.light){p.control(b,text,size,on,over,active);return;}
    if(over && active)p.glow(b);
    else {
        p.fade(b,on?0xff355950:0xff263338,on?0xff203932:0xff182327);
        p.border(b.inset(.55f),on?0xff6fa48f:0xff475657);
    }
    p.text(b,text,size,!active?p.colors.hint:over?p.colors.positive:on?0xffbef3d4:p.colors.text,Center,on);
}
inline void hubSelector(Brushwork& p,const HubLayout& l) {
    if(l.titleWidth()>=79){
        auto state=p.g.Save();
        p.g.TranslateTransform(ui::english?18.f:30.f,l.head*.52f);
        p.g.ScaleTransform(.84f,.84f);p.emblem(0,0);p.g.Restore(state);
    }
    if(l.titleWidth()>=48){
        if(ui::english)p.heading({l.titleWidth()-43,4,43,l.head-6},L"Target",11.2f,p.colors.accent);
        else p.heading({l.titleWidth()-31,4,35,l.head-6},L"目标",13.7f,p.colors.accent);
    }
}
inline void hubTarget(Brushwork& p,float w,float h,const Target& t,bool focused){
    p.fill({0,0,w,h},p.colors.input);
    p.border({.6f,.6f,w-1.2f,h-1.2f},focused?p.tone(p.colors.positive,blue):p.colors.divider,1.25f);
    targetCaption(p,{7,0,w-29,h},t,w<214?13.1f:14.2f);
    p.polygon({{w-20,h/2-2},{w-9,h/2-2},{w-14.5f,h/2+3.5f}},p.colors.accent);
}
inline void hubList(Brushwork& p,const HubLayout& l,const View& v,const Wearing& worn,hub::Keys keys) {
    bool npc=v.target.npc(),single=v.tab==Tab::Singles;
    if(v.target.handler())paintModes(p,v,l.bar(),13.3f);
    auto s=l.searchBox(v);
    p.fill(s,p.colors.input);p.border(s.inset(.65f),p.colors.divider);
    magnifier(p,s.x+14,s.y+s.h*.48f);
    if(v.filtering)cross(p,{s.x+s.w-27,s.y,27,s.h},v.cursor.hit==Hit::Clear);
    if(npc)for(int i=0;i<2;i++)
        hubButton(p,l.sexBox(i),i?ui::tr(L"男装",L"Male"):ui::tr(L"女装",L"Female"),v.cursor==Cursor{Hit::Gender,i},
                  v.male==bool(i),!single,13.5f);
    const wchar_t* names[]={ui::tr(L"全部",L"All"),ui::tr(L"已安装",L"Installed"),ui::tr(L"差分预设",L"Presets"),ui::tr(L"形态键",l.tab(3,npc).w<88?L"Keys":L"Shape keys"),ui::tr(L"独立模型",L"Models")};
    for(int i=0;i<(npc?5:4);i++){
        auto b=l.tab(i,npc);
        bool on=i==int(v.tab),over=v.cursor==Cursor{Hit::Category,i};
        if(p.light){p.tab(b,names[i],on,over,13.8f);continue;}
        if(on)p.fade(b,0xff2d433f,0xff345b52);
        else p.fill(b,over?0xff263834:0xff1e292c);
        p.line(b.x+.75f,b.y+b.h,b.x+b.w-.75f,b.y+b.h,on?p.colors.accent:p.colors.divider,on?2.f:1.f);
        p.text(b,names[i],13.8f,over?p.colors.positive:on?p.colors.accent:p.colors.secondary,Center,on);
    }
    auto t=l.tab(0,npc);
    float y=t.y+t.h+4,h=l.gy-y;
    auto row=l.row(0);
    p.fill({l.pad,y,row.w,h},p.tone(0xff0c1518,0xffedf3ff));
    p.text({l.pad+8,y,l.nameWidth()-10,h},single?ui::tr(L"独立模型",L"Models"):ui::tr(L"系列  /  整套",L"Armor set"),13,p.colors.accent);
    if(!single)for(int i=0;i<5;i++){
        auto b=l.cell(0,i);p.text({b.x,y,b.w,h},ui::part(i),13,p.colors.accent,Center);
    }
    for(int n=v.first;n<v.end();n++){
        int j=n-v.first;
        auto b=l.row(j);auto& r=v.rows[n];
        bool over=v.cursor.hit==Hit::Source && v.cursor.at==n,whole=over && v.cursor.slot<0;
        if(whole && r.allows(-1))p.glow(b.inset(1));
        else if(n%2==0)p.fill(b.inset(1),p.tone(0xff151d20,0xfff8faff));
        if(!whole)p.line(b.x,b.y+b.h,b.x+b.w,b.y+b.h,p.tone(0xff313a39,0xffd9e2f2));
        if(!r.suit){
            p.name({b.x+5,b.y,b.w-76,b.h},ui::label(r.title),14.3f,p.colors.title);
            if(worn.on(r,-1))p.equipped(b.x+b.w-12,b.y+b.h/2);
            if(r.keyed)keyMark(p,{b.x+b.w-102,b.y+3,32,32});
            if(r.preset)p.text({b.x+b.w-70,b.y,45,b.h},ui::tr(L"差分",L"Preset"),12.5f,p.colors.accent,Right);
            continue;
        }
        float point=l.roomy?15.5f:14.2f;
        p.name({b.x+1,b.y+1,l.nameWidth()-4,b.h*.53f},ui::label(r.title),point,p.colors.title);
        p.text({b.x+7,b.y+b.h*.50f,86,b.h*.45f},r.model,12.1f,p.colors.secondary);
        p.text({b.x+92,b.y+b.h*.50f,l.nameWidth()-94,b.h*.45f},r.badge(),12.f,
            r.faceKeys || r.preset?p.colors.accent:p.colors.secondary);
        for(int i=0;i<5;i++){
            auto a=HubLayout::square(l.cell(j,i));
            p.icon(a,i,over && v.cursor.slot==i,worn.on(r,i),!r.allows(i));
            if(r.keyed&(1u<<i))keyMark(p,a);
            if(r.installed!=31 && (r.installed&(1u<<i)))p.jewel(a.x+3,a.y+3,3.2f,p.colors.accent,p.colors.page);
        }
    }
    if(v.maxFirst()){
        auto rail=l.rail();p.fill({rail.x+5,rail.y,2,rail.h},p.tone(0xff374345,0xffd3def0));
        p.fill(l.knob(v),v.cursor.hit==Hit::Track?p.tone(p.colors.positive,blue):p.tone(0xffaca591,0xff6b8ad4));
    }
    if(v.rows.empty()){
        float center=l.gy+l.gh*.5f;
        if(p.light)p.compass(l.left/2,center-38,14);else p.jewel(l.left/2,center-38,10,p.colors.page,p.colors.trim);
        p.text({8,center-17,l.left-16,29},ui::tr(L"没有符合条件的外观",L"No matching outfits"),17,p.colors.text,Center,true);
        p.text({8,center+15,l.left-16,25},ui::tr(L"更改筛选条件，或切换到「全部」",L"Change the filter or select All"),13,p.colors.secondary,Center);
    }
    p.rule(l.left,l.lo);
    auto page=v.count()?std::to_wstring(v.first+1)+L" – "+std::to_wstring(v.end())+L" / "+std::to_wstring(v.count()):L"0 / 0";
    auto message=v.message.empty()?hoverHint(v,worn):ui::label(v.message);
    float bottom=l.roomy?27:l.height-l.lo-7;
    p.text({l.pad+4,l.lo+1,l.left-2*l.pad-100,bottom},message,13.1f,v.message.empty()?p.colors.text:p.colors.warning);
    p.text({l.left-l.pad-107,l.lo+1,104,bottom},page,12.6f,p.colors.secondary,Right);
    if(l.roomy){
        p.equipped(l.pad+9,l.height-20);
        p.text({l.pad+20,l.height-32,79,24},v.peers()?ui::tr(L"目标外观",L"Target"):ui::tr(L"已穿戴",L"Equipped"),12.6f,p.colors.secondary);
        bool arrows=keys.owns(VK_UP) || keys.owns(VK_DOWN) || keys.owns(VK_LEFT) || keys.owns(VK_RIGHT);
        auto confirm=!keys.owns(VK_RETURN)?L"Enter":!keys.owns('F')?L"F":L"Space";
        std::wstring guide=ui::label(keys.label())+ui::tr(L"  开关 Hub",L"  Toggle Hub");
        if(arrows || l.left<(ui::english?455:401) || guide.size()>24)guide+=ui::tr(L"   ·   Ctrl+F  搜索",L"  ·  Ctrl+F  Search");
        else guide+=std::wstring(ui::tr(L"   ·   方向键选择  ",L"  ·  Arrows  Select   "))+confirm+ui::tr(L" 确认",L" Apply");
        p.text({l.pad+88,l.height-32,l.left-2*l.pad-88,24},guide,12.2f,p.colors.secondary,Right);
    }
}

inline void hubHeading(Brushwork& p,const HubLayout& l,const std::wstring& label,
                       const std::wstring& status,Ink color) {
    float y=l.split?4:l.head+1,h=l.section()-y-1;
    float x=l.right+l.pad;
    if(p.light){
        p.sparkle(x+11,y+h/2,8,blue);p.sparkle(x+17,y+h/2-6,3.1f,blue);
    }else{
        p.jewel(x+12,y+h/2,7,p.colors.page,p.colors.trim);
        p.jewel(x+12,y+h/2,3.5f,p.colors.accent);
    }
    p.heading({x+26,y,l.side*.51f-28,h},label,l.split?17.5f:15.f,p.colors.accent);
    if(!status.empty())p.text({x+l.side*.48f,y,l.side*.52f-l.pad*2-4,h},status,13.6f,color,Right);
    if(!l.split)p.line(x,l.section(),l.width-l.pad,l.section(),p.colors.divider);
}
inline void hubCurrent(Brushwork& p,const HubLayout& l,const View& v,const Wearing& worn) {
    bool npc=v.target.npc(),here=npc && !v.state.body.empty();
    hubHeading(p,l,v.showLink?ui::tr(L"联动详情",L"Details"):v.target.separate()?ui::tr(L"衣装设置",L"Outfit"):ui::tr(L"当前外观",L"Current"),L"",p.colors.secondary);
    std::wstring stamp=npc?(v.state.preview?ui::tr(L"试衣",L"Preview"):worn.editingOther?ui::tr(L"未穿戴",L"Inactive"):here?ui::tr(L"在场",L"Here"):ui::tr(L"未在场",L"Away")):ui::tr(L"本地",L"Local");
    linkControl(p,l.linkBox(),v.showLink?ui::tr(L"‹  返回外观",L"‹  Back"):stamp+ui::tr(L" · 联动 ›",L" · Details ›"),v.cursor.hit==Hit::Link);
    if(v.showLink){linkPage(p,v,l.linkBody());return;}
    bool single=worn.base && !worn.base->suit;
    float x=l.right+l.pad,w=l.side-2*l.pad;
    if(single){
        float cx=x+w/2,cy=l.bodyY()+2.45f*l.slotH(false);
        p.emblem(cx,cy-44);
        p.text({x,cy-20,w,33},ui::label(worn.base->label),15,p.colors.title,Center);
        p.text({x,cy+12,w,24},ui::tr(L"此模型无法拆分",L"This model is a single piece"),13.6f,p.colors.secondary,Center);
        p.text({x,cy+34,w,24},ui::tr(L"先选整套外观，再替换部位",L"Equip a set to change parts"),13.6f,p.colors.secondary,Center);
    }else for(int i=0;i<5;i++){
        auto b=l.slot(i,false);auto suit=worn.series[i];auto donor=worn.sources[i];
        bool undo=suit && (!npc || worn.mixed(i));
        bool focus=undo && v.cursor==Cursor{Hit::Slot,i};
        if(focus)p.glow(b.inset(1));
        else if(worn.mixed(i)){
            p.fade(b.inset(1),p.tone(0xff304235,0xffe4edff),p.tone(0xff192729,white),true);
            p.fill({b.x,b.y+3,3,b.h-6},p.tone(p.colors.positive,blue));
        }
        float size=std::min(43.f,b.h-6);
        p.icon({b.x+6,b.y+(b.h-size)*.5f,size,size},i,false,false);
        if(!worn.editingOther && keyed(v.extensions[i]))keyMark(p,{b.x+6,b.y+(b.h-size)*.5f,size,size});
        p.text({b.x+size+12,b.y,37,b.h},ui::part(i),ui::english?12.3f:14.f,p.colors.text);
        float label=b.x+size+(ui::english?56.f:49.f),textW=b.x+b.w-label-(undo?22:3);
        if(suit){
            std::wstring note=donor?sex(donor)+L"  ":L"";
            if(donor && ui::english)note=donor->path.starts_with("set:m:")?L"M  ":L"F  ";
            note+=wide(suit->model);
            bool matched=npc && !worn.editingOther && v.state.applied && (v.state.matched&(1u<<i));
            if(matched)note+=ui::tr(L"  差分",L"  WDP");
            p.name({label-4,b.y+1,textW+4,b.h*.53f},shortName(*suit),14.8f,p.colors.title);
            p.text({label,b.y+b.h*.51f,textW+(undo?19:0),b.h*.43f},note,12,matched?p.colors.accent:p.colors.secondary);
            if(undo)p.back(b.x+b.w-12,b.y+std::max(11.f,b.h*.29f),focus?p.colors.positive:p.colors.accent);
        }else p.text({label,b.y,textW,b.h},ui::tr(L"跟随游戏",L"Original"),14,p.colors.secondary);
        p.line(b.x,b.y+b.h,b.x+b.w,b.y+b.h,p.tone(0xff384646,0xffd9e3f4));
    }
    std::wstring summary,status;
    Ink accent=p.colors.accent;
    if(npc){
        if(worn.base && worn.base->suit)
            summary=(worn.inherited?ui::tr(L"继承模型　",L"From model  "):ui::tr(L"基础套装　",L"Base set  "))+shortName(*worn.base->suit)+L"  "+sex(worn.base);
        else summary=single?ui::tr(L"独立模型",L"Models"):ui::tr(L"点系列名，先换上整套外观",L"Choose a set to begin");
        status=ui::label(v.state.text);
        if(status.empty())status=ui::tr(L"目标进场后自动应用",L"Applies when this actor appears");
    }else if(auto snap=hunterViews.load();snap && v.target.current(*snap)){
        auto& h=*v.target.current(*snap);
        summary=(snap->scene==SceneKind::Preview?ui::tr(L"存档预览  ",L"Preview  "):ui::tr(L"已就绪 ",L"Ready  "))+std::to_wstring(std::popcount(h.finished))+ui::tr(L" / 5 件",L" / 5");
        if(h.failed){accent=p.colors.warning;status=ui::tr(L"资源失败，正在自动重试",L"Resource failed. Retrying…");}
        else if(h.restoring)status=ui::tr(L"正在恢复原装",L"Restoring the original look…");
        else if(h.loading || h.pending)status=ui::tr(L"正在核对实际装配的模型",L"Checking equipped models…");
        else if(h.unsupported)status=ui::tr(L"缺少对应性别的部件，已保留原装",L"No matching model. Kept original.");
        else{
            status=diffSummary(v,std::popcount(h.matched));
            if(h.expected)status+=ui::tr(L"  ·  隐藏核验 ",L"  ·  Hidden ")+std::to_wstring(std::popcount(h.verified))+
                L"/"+ui::partCount(std::popcount(h.expected));
        }
    }else{
        summary=ui::tr(L"再次点选单件即可卸下",L"Select a part again to remove it");
        status=hunterReady?ui::tr(L"仅改变外观，保留装备属性",L"Visual only. Stats are unchanged."):ui::tr(L"当前版本的猎人装配入口未就绪",L"Hunter equipment unavailable");
    }
    handlerSummary(v,worn,summary,status);
    float after=l.bodyY()+5*l.slotH(false);
    float gap=l.actionY()-after;
    if(!l.split && !v.message.empty()){summary=ui::label(v.message);accent=p.colors.warning;}
    p.text({x,after,w,gap*.48f},summary,l.shortPage?13.1f:14.f,accent,Center);
    p.text({x,after+gap*.44f,w,gap*.54f},status,12.4f,p.colors.secondary,Center,false,gap>65);
    if(v.target.separate())paintHandlerActions(p,v,worn,l.reset(false,0),13.5f);
    else if(worn.mixed()){
        hubButton(p,l.reset(true,0),ui::tr(L"还原整套",L"Reset set"),v.cursor.hit==Hit::ResetSet);
        hubButton(p,l.reset(true,1),ui::tr(L"跟随游戏",L"Original"),v.cursor.hit==Hit::Reset);
    }else hubButton(p,l.reset(false,0),ui::tr(L"恢复跟随游戏",L"Follow game"),v.cursor.hit==Hit::Reset);
}

inline void hubPeers(Brushwork& p,const HubLayout& l,const View& v){
    auto cfg=rules.load();auto snap=hunterViews.load();
    const bool single=v.target.personal();
    const auto* h=snap?v.target.current(*snap):nullptr;
    bool left=single && !h;
    auto direct=single?personalRule(v.target.seat,v.target.generation):cfg->peers;
    auto policy=single?combine(cfg->peers,direct):direct;
    bool fresh=h && h->policy==policy && h->personal==direct;
    bool canEdit=!left && hunterReady && (!h || !h->unreadable);
    int present=0,finished=0,matching=0,verified=0,expected=0,exceptions=0;
    if(snap)for(auto& r:snap->rows)if(r.generation && !r.local && !r.unreadable){
        ++present;
        if(r.finished==31)++finished;
        if(r.personal!=inheritAll)++exceptions;
        matching+=std::popcount(r.matched);
        verified+=std::popcount(r.verified);expected+=std::popcount(r.expected);
    }
    std::wstring title=single?hunterLabel(v.target.seat):ui::tr(L"全体规则",L"Group");
    std::wstring status;
    if(left)status=ui::tr(L"已离场",L"Left");
    else if(!single)status=std::to_wstring(present)+ui::tr(L" 人在场",L" present");
    else if(h->unreadable)status=ui::tr(L"等待读取",L"Waiting");
    else if(!fresh)status=ui::tr(L"更新中",L"Updating");
    else status=std::to_wstring(std::popcount(h->finished))+ui::tr(L" / 5 件就绪",L" / 5 ready");
    hubHeading(p,l,v.showLink?ui::tr(L"联动详情",L"Details"):title,L"",p.colors.text);
    if(!single)faceButton(p,l.linkBox(),v);
    if(single){
        linkControl(p,l.linkBox(),v.showLink?ui::tr(L"‹  返回外观",L"‹  Back"):(fresh?std::to_wstring(std::popcount(h->finished))+L"/5":status)+ui::tr(L" · 联动 ›",L" · Details ›"),v.cursor.hit==Hit::Link);
        if(v.showLink){linkPage(p,v,l.linkBody());return;}
    }
    auto modes=[&](int i,int value){
        const wchar_t* normalLabels[]={ui::tr(L"继承全体",L"Inherit"),ui::tr(L"保持原装",L"Original"),ui::tr(L"跟随本机",L"Match me")};
        const wchar_t* tinyLabels[]={ui::tr(L"继承",L"Inherit"),ui::tr(L"原装",L"Original"),ui::tr(L"跟随",L"Match")};
        for(int a=single?0:1;a<3;a++){
            auto b=l.mode(i,a,single);
            hubButton(p,b,b.w>=(ui::english?73.f:57.f)?normalLabels[a]:tinyLabels[a],v.cursor==Cursor{modeHit(a),i},
                      value==modeValue(a),canEdit,b.h>25?13.2f:12.2f);
        }
    };
    float x=l.right+l.pad,w=l.side-2*l.pad;
    std::wstring detail,tag;
    for(int i=0;i<5;i++){
        auto b=l.slot(i,true);unsigned bit=1u<<i;
        auto role=policy[i];int dest=role;
        if(role==copyLocal && snap && snap->self>=0)dest=snap->rows[snap->self].actual[i];
        else if(role==-1 && h)dest=h->original[i];
        auto m=l.mode(i,single?0:1,single);
        bool over=v.cursor==Cursor{Hit::Slot,i};
        float lineH=l.inlineMode()?b.h:m.y-b.y;
        float infoW=l.inlineMode()?m.x-x-2:w;
        Box infoBox{x,b.y,infoW,lineH};
        if(over && canEdit)p.glow(infoBox.inset(.7f));
        else if(single && direct[i]!=inheritPeer && !left){
            p.fade(infoBox,p.tone(0xff293e38,0xffe2ecff),p.tone(0xff182528,white),true);
            p.fill({x,b.y+2,2,lineH-3},p.tone(0xff79b894,blue));
        }
        auto label=left?L"—":dest>=0?shortId(i,dest):role==copyLocal?ui::tr(L"等待本机",L"Waiting for me"):ui::tr(L"原装",L"Original");
        std::wstring signal=left?ui::tr(L"已离场",L"Left"):single?(fresh?progress(*h,bit):ui::tr(L"更新中",L"Updating")):
                            role==copyLocal?ui::tr(L"跟随",L"Match"):role==-1?ui::tr(L"原装",L"Original"):ui::tr(L"指定",L"Custom");
        bool failed=h && ((h->failed|h->unsupported)&bit);
        bool sub=l.peerSubline();
        bool mini=l.inlineMode() && infoW<178;
        float glyph=std::clamp(lineH-4,20.f,37.f);
        float lead=mini?4:glyph+9;
        if(!mini)p.icon({x+4,b.y+(lineH-glyph)*.5f,glyph,glyph},i,false,false);
        if(!mini && keyed(v.extensions[i]))keyMark(p,{x+4,b.y+(lineH-glyph)*.5f,glyph,glyph});
        float titleH=sub?lineH*.54f:lineH;
        float space=ui::english?41.f:30.f;
        p.text({x+lead,b.y,space,titleH},ui::part(i),ui::english?12.2f:13.3f,p.colors.text);
        p.name({x+lead+space,b.y,infoW-lead-space-(mini?2:61),titleH},label,13.6f,left?p.colors.hint:p.colors.title);
        if(!mini)p.text({x+infoW-61,b.y,58,titleH},signal,12.1f,failed?p.colors.warning:
                       fresh && (h->finished&bit)?p.colors.positive:p.colors.secondary,Right);
        std::wstring origin,proof;
        if(single && h){
            origin=direct[i]==inheritPeer?ui::tr(L"全体",L"Group"):ui::tr(L"个人",L"Personal");
            origin+=ui::tr(L" · 原 ",L" · Original ")+shortId(i,h->original[i]);
            if(h->original[i]>=0)origin+=L" "+std::to_wstring(h->original[i]);
            if(fresh)proof=evidence(*h,i);
        }else if(!single){
            origin=role==copyLocal?ui::tr(L"按目标性别跟随",L"Match each hunter’s model"):dest>=0?
                ui::tr(L"指定编号 ",L"Armor ID ")+std::to_wstring(dest):ui::tr(L"使用各自的游戏原装",L"Use each hunter’s original look");
            if(dest>=0 && role!=copyLocal)if(auto a=armorId(i,dest))proof=wide(a->model);
        }
        if(sub){
            auto gap=proof.empty()?2.f:74.f;
            p.text({x+lead,b.y+titleH,infoW-lead-gap,lineH-titleH},origin,12.1f,p.colors.secondary);
            p.text({x+infoW-76,b.y+titleH,74,lineH-titleH},proof,12.f,h && (h->invalid&bit)?p.colors.warning:p.colors.accent,Right);
        }
        if(v.cursor.at==i && (over || v.cursor.hit==Hit::Copy || v.cursor.hit==Hit::Native || v.cursor.hit==Hit::Inherit)){
            detail=origin;tag=signal+(proof.empty()?L"":L"  ·  "+proof);
        }
        modes(i,left?-99:direct[i]);
        p.line(x,b.y+b.h,x+w,b.y+b.h,p.tone(0xff3a4646,0xffd8e1f4));
    }
    float bottom=l.bodyY()+5*l.slotH(true);
    auto base=l.mode(-1,single?0:1,single);
    if(l.roomy)p.text({x,bottom,w,30},ui::tr(L"整套操作",L"Entire set"),14,p.colors.accent,Center,true);
    else p.text({x,base.y,base.x-x,base.h},ui::tr(L"整套",L"Set"),12.7f,p.colors.accent);
    int uniform=direct[0];for(int id:direct)if(id!=direct[0])uniform=-99;
    modes(-1,left?-99:uniform);
    std::wstring info,wdp;
    if(!hunterReady)info=ui::tr(L"猎人装配入口未就绪",L"Equipment unavailable");
    else if(left)info=ui::tr(L"个人规则已清除，请重新选择猎人",L"Override cleared. Reselect a hunter.");
    else if(single){
        matching=std::popcount(h->matched);verified=std::popcount(h->verified);expected=std::popcount(h->expected);
        if(h->unreadable)info=ui::tr(L"正在核对同场身份，已暂停装配",L"Confirming hunter identity…");
        else if(h->failed)info=ui::tr(L"资源未就绪，将自动重试",L"Resources unavailable. Retrying…");
        else if(h->unsupported)info=ui::tr(L"当前性别没有可用的对应部件",L"No part for this model type");
        else if(h->restoring)info=ui::tr(L"等待原装模型完成装配",L"Waiting for original models…");
        else if(h->waiting)info=ui::tr(L"等待本机外观或原装数据",L"Waiting for outfit data…");
        else info=ui::tr(L"仅本次出场  ·  个人规则优先",L"This visit · Personal rules first");
    }else info=present?std::to_wstring(finished)+ui::tr(L" 人已就绪   ·   ",L" ready  ·  ")+std::to_wstring(exceptions)+ui::tr(L" 人有个人设置",L" custom"):ui::tr(L"暂无同场猎人，规则已保留",L"No other hunters. Settings retained.");
    if(!left && (!single || (fresh && !h->unreadable))){
        wdp=single?diffSummary(v,matching):matching?ui::tr(L"预设匹配 ",L"Matched ")+ui::partCount(matching):ui::tr(L"暂无已核验的预设匹配",L"No verified preset matches");
        if(expected)wdp+=ui::tr(L"  ·  隐藏核验 ",L"  ·  Hidden ")+std::to_wstring(verified)+L"/"+ui::partCount(expected);
    }
    if(!detail.empty()){info=detail;wdp=tag;}
    if(!l.split && !v.message.empty()){info=ui::label(v.message);wdp.clear();}
    float y=base.y+base.h+5;
    float remaining=l.height-y-7;
    if(remaining<35){
        if(!wdp.empty() && !detail.empty())info+=L"  ·  "+wdp;
        p.text({x,y,w,remaining},info,12.1f,canEdit?p.colors.text:p.colors.warning,Center);
    }else{
        p.text({x,y,w,remaining*.52f},info,13.1f,canEdit?p.colors.text:p.colors.warning,Center);
        p.text({x,y+remaining*.5f,w,remaining*.48f},wdp,12.5f,p.colors.secondary,Center);
    }
}
inline void paintPage(Brushwork& p,const HubLayout& l,const View& v,const Wearing& worn,hub::Keys keys) {
    p.fill({0,0,l.width+2,l.height+2},p.colors.page);
    p.frame(l.left,l.height,l.head);
    hubSelector(p,l);
    if(l.split){
        auto state=p.g.Save();p.g.TranslateTransform(l.right,0);
        p.frame(l.side,l.height,l.head);
        p.g.Restore(state);
    }else hubButton(p,l.changePane(),l.details?ui::tr(L"‹  选择套装",L"‹  Sets"):v.peers()?ui::tr(L"猎人规则  ›",L"Hunters  ›"):ui::tr(L"当前外观  ›",L"Outfit  ›"),
                    v.cursor.hit==Hit::Switch,true,true,13.4f);
    if(p.light && l.detail() && !v.peers() && !worn.base && !worn.series[0] && !worn.series[1]){
        auto state=p.g.Save();
        p.g.SetClip(RectF(l.right+3,l.bodyY()+2,l.side-6,l.slotH(false)*5-4));
        float r=std::min(l.side*.31f,l.slotH(false)*1.8f);
        p.compass(l.right+l.side-5,l.bodyY()+3.62f*l.slotH(false),r,true);
        p.g.Restore(state);
    }
    if(l.list())hubList(p,l,v,worn,keys);
    if(l.detail()){
        if(v.peers())hubPeers(p,l,v);
        else hubCurrent(p,l,v,worn);
    }
}
}
