#pragma once
#include "Wardrobe.h"
#include "PanelArt.h"
#include "LinkInspect.h"

namespace wm::wardrobe {
using namespace art;
inline std::wstring hunterLabel(int seat){
    return ui::english?L"Hunter "+std::to_wstring(seat+1):seatName(seat)+L"猎人";
}
constexpr float leftW=548, leftH=828, rightW=348, rightH=505, peerH=728;
constexpr float gridY=239, rowH=53, gridH=visibleRows*rowH;
constexpr float slotsX=228, colW=57;
constexpr Box closeBox{482,12,45,36}, targetBox{85,68,442,37};
constexpr Box popupLanguage{299,14,103,34};
inline Box popupTheme(int i){return {395.f+i*66,targetBox.y,65,targetBox.h};}
inline Box popupSelector(){return {targetBox.x,targetBox.y,302,targetBox.h};}
constexpr Box restore{18,443,312,42}, backSet{18,443,150,42}, followOnly{179,443,151,42};
constexpr Box track{518,gridY,13,gridH};
inline Box tabBox(int n,bool npc) {
    float width=(leftW-40)/(npc?5.f:4.f);
    return {20+width*n,163,width-3,36};
}
inline Box gender(int male) {return {351.f+90*male,116,86,37};}
inline Box sourceRow(int at) {return {18,gridY+rowH*at,497,rowH};}
inline Box iconBox(int at,int i) {return {slotsX+i*colW+7,gridY+rowH*at+5,43,43};}
inline Box currentRow(int i) {return {18,70.f+55*i,312,55};}
enum class Hit { None, Close, Source, Clear, Search, Gender, Category, Track, Slot, ResetSet, Reset, Inherit, Native, Copy, Switch, HandlerMode, Link, NextInstance, LocalFace, Heap, HeapMode };
inline Hit modeHit(int a){return a==0?Hit::Inherit:a==1?Hit::Native:Hit::Copy;}
inline int modeValue(int a){return a==0?inheritPeer:a==1?-1:copyLocal;}
inline Box peerRow(int i){return {18,92.f+92*i,312,91};}
inline Box modeBox(int i,int action,bool single) {
    auto w=single?104.f:156.f;
    return {20+w*(action-(single?0:1)),i<0?588.f:peerRow(i).y+55,w-4,i<0?39.f:29.f};
}
struct Cursor {
    Hit hit{};
    int at{-1},slot{-1};
    bool operator==(const Cursor&) const=default;
};
struct HandlerBar {
    Box box;
    float unit() const {return std::clamp(box.w*.202f,74.f,101.f);}
    Box mode(int i) const {return {box.x+unit()*i,box.y,unit()-2,box.h};}
    Box choices() const {float d=2*unit()+7;return {box.x+d,box.y,box.w-d,box.h};}
    Cursor hit(float x,float y) const {
        for(int i=0;i<2;i++)if(mode(i).has(x,y))return {Hit::HandlerMode,i};
        return {};
    }
};
inline HandlerBar popupBar(){return {{20,116,507,37}};}
inline Box handlerReset(Box zone,bool mixed,int i) {
    float w=(zone.w+5)/(mixed?3:2);
    return {zone.x+w*i,zone.y,w-5,zone.h};
}
inline Cursor handlerHit(Box zone,const Wearing& worn,float x,float y){
    if(handlerReset(zone,worn.mixed(),0).has(x,y))return worn.custom?Cursor{Hit::Inherit}:Cursor{};
    if(handlerReset(zone,worn.mixed(),1).has(x,y))return {Hit::Reset};
    if(worn.mixed() && handlerReset(zone,true,2).has(x,y))return {Hit::ResetSet};
    return {};
}
inline Box linkButton(float,float,float,float);
inline Box nextInstanceBox(Box);
inline Box localFaceBox(Box b){
    auto h=std::min(34.f,b.h*.125f);
    return {b.x,b.y+b.h-h,b.w,h};
}
constexpr Box popupLink{18,62,312,432};
struct View {
    Target target{"self",L"本地猎人"};
    NpcStatus state{};
    Tab tab{};
    bool male{},filtering{},showLink{},heapVisible{};
    Box searchBox() const {
        return {20,116,(target.npc()?320.f:507.f)-(heapVisible?95.f:0.f),37};
    }
    unsigned instance{},instances{},diffBits{},fileBits{};
    Subject subject;
    std::shared_ptr<const Reading> reading;
    std::array<Extension,6> extensions{};
    // Pin the selected appearance, not its ordinal in the latest roster.
    struct Focus {uintptr_t actor{};uint64_t generation{};unsigned npc{};bool scene{};} focus;
    bool departed() const {return showLink && focus.actor && !subject.actor;}
    bool canCycle() const {return instances>1 || (departed() && instances);}
    void resetFocus(){focus={};instance=0;}
    void nextInstance(){
        if(!instances)return;
        instance=departed()?0:(instance+1)%instances;
        focus={};
    }
    Subject chooseInstance(unsigned& count){
        count=0;
        if(!showLink)resetFocus();
        const Subject *initial=nullptr,*chosen=nullptr;
        for(auto& item:state.instances){
            if(target.separate() && target.bodyKey()!=item.body)continue;
            if(!initial)initial=&item;
            if(focus.actor?(item.actor==focus.actor && item.generation==focus.generation &&
               item.npc==focus.npc && item.scene==focus.scene):count==instance){
                chosen=&item;instance=count;
            }
            ++count;
        }
        if(!chosen && !focus.actor){chosen=initial;instance=0;}
        if(!chosen)return {};
        if(showLink)focus={chosen->actor,chosen->generation,chosen->npc,chosen->scene};
        return *chosen;
    }
    std::vector<Row> rows;
    int first{},pageSize{visibleRows};
    Cursor cursor;
    std::wstring message;
    bool peers() const {return target.group() || target.personal();}
    float height() const {return peers()?peerH:rightH;}
    int count() const {return int(rows.size());}
    int end() const {return std::min(first+pageSize,count());}
    int maxFirst() const {return std::max(0,count()-pageSize);}
    float extra() const {return target.handler()?rowH:0;}
    Box thumb() const {
        if(!maxFirst()) return {0,0,0,0};
        float avail=gridH-extra(),h=std::max(30.f,avail*pageSize/count());
        return {track.x+4,gridY+extra()+(avail-h)*first/maxFirst(),5,h};
    }
    Cursor hit(float x,float y,float right) const {
        const bool npc=target.npc();
        if(x>=right) {
            x-=right;
            if(linkButton(18,10,312,40).has(x,y))return {target.group()?Hit::LocalFace:Hit::Link};
            if(showLink){
                if(target.key!="self" && localFaceBox(popupLink).has(x,y))return {Hit::LocalFace};
                if(canCycle() && nextInstanceBox(popupLink).has(x,y))return {Hit::NextInstance};
                return {};
            }
            if(peers()){
                bool single=target.personal();
                for(int i=-1;i<5;i++){
                    for(int a=single?0:1;a<3;a++)
                        if(modeBox(i,a,single).has(x,y))return {modeHit(a),i};
                    if(i>=0 && peerRow(i).has(x,y) && y<peerRow(i).y+54)return {Hit::Slot,i};
                }
                return {};
            }
            for(int i=0;i<5;i++) if(currentRow(i).has(x,y)) return {Hit::Slot,i};
            if(restore.has(x,y)) {
                auto c=rules.load();
                if(target.separate() && c)return handlerHit(restore,Wearing(target,state,*c),x,y);
                if(c && Wearing(target,state,*c).mixed()) {
                    if(backSet.has(x,y)) return {Hit::ResetSet};
                    if(followOnly.has(x,y)) return {Hit::Reset};
                    return {};
                }
                return {Hit::Reset};
            }
            return {};
        }
        if(closeBox.has(x,y)) return {Hit::Close};
        if(target.handler()){
            if(y<searchBox().y+extra())return popupBar().hit(x,y);
            if(y>=gridY+gridH)return {};
            y-=extra();
        }
        auto box=searchBox();
        if(box.has(x,y)) return {filtering && x>box.x+box.w-33?Hit::Clear:Hit::Search};
        if(npc) for(int i=0;i<2;i++) if(gender(i).has(x,y)) return {Hit::Gender,i};
        for(int i=0;i<(npc?5:4);i++) if(tabBox(i,npc).has(x,y)) return {Hit::Category,i};
        if(maxFirst() && track.has(x,y)) return {Hit::Track};
        for(int i=first;i<end();i++) if(sourceRow(i-first).has(x,y)) {
            if(rows[i].suit) for(int j=0;j<5;j++)
                if(iconBox(i-first,j).inset(-3).has(x,y)) return {Hit::Source,i,j};
            return {Hit::Source,i,-1};
        }
        return {};
    }
};
#include "LinkView.inl"
inline void button(Brushwork& p,Box b,std::wstring_view label,bool hover,bool selected=false,bool enabled=true) {
    if(p.light){p.control(b,label,17,selected,hover,enabled);return;}
    if(hover && enabled) p.glow(b);
    else {
        p.fade(b,selected?0xff645333:0xff273338,selected?0xff392e1b:0xff192225);
        p.border(b.inset(.65f),selected?0xffcaa567:0xff495556);
    }
    p.text(b,label,17,!enabled?p.colors.hint:hover?p.colors.positive:selected?p.colors.title:p.colors.text,Center,selected);
}
inline void magnifier(Brushwork& p,float x,float y) {
    auto ink=p.tone(p.colors.secondary,blue);
    p.ring(x,y,6.8f,ink,2);p.line(x+5,y+5,x+11,y+11,ink,2.5f);
}
inline void cross(Brushwork& p,Box b,bool hover) {
    float x=b.x+b.w/2,y=b.y+b.h/2,r=b.h*.168f;
    Ink ink=hover?p.tone(p.colors.positive,blue):p.colors.secondary;
    p.line(x-r,y-r,x+r,y+r,ink,2);
    p.line(x-r,y+r,x+r,y-r,ink,2);
}
// The closed selector is narrower than the drop-down. Preserve the NPC
// identifier when two similar role names do not both fit at the normal size.
inline void targetCaption(Brushwork& p,Box box,const Target& target,float size){
    auto caption=ui::label(target.label);
    std::wstring_view label=caption;
    auto at=label.find(L" npc");
    if(!target.npc() || at==label.npos){
        p.text(box,label,size,p.colors.text);
        return;
    }
    auto measure=[&](std::wstring_view text,float fontSize){
        Font font(&p.family,fontSize,FontStyleRegular,UnitPixel);
        RectF extent;
        p.g.MeasureString(text.data(),int(text.size()),&font,PointF(0,0),StringFormat::GenericTypographic(),&extent);
        return std::ceil(extent.Width)+2;
    };
    const float minimum=std::max(12.f,size*.91f);
    while(size>minimum && measure(label,size)>box.w)size=std::max(minimum,size-.5f);
    if(measure(label,size)<=box.w){
        p.text(box,label,size,p.colors.text);
        return;
    }
    auto prefix=label.substr(0,at);
    auto suffix=label.substr(at+1);
    float width=std::min(measure(suffix,size),box.w-31);
    p.text({box.x,box.y,box.w-width-4,box.h},prefix,size,p.colors.text);
    p.text({box.x+box.w-width,box.y,width,box.h},suffix,size,p.colors.text,Right);
}
inline void paintTarget(Brushwork& p,float w,float h,const Target& t,bool focused) {
    p.fill({0,0,w,h},p.colors.input);
    p.border({.8f,.8f,w-1.6f,h-1.6f},focused?p.tone(p.colors.positive,blue):p.colors.divider,1.4f);
    targetCaption(p,{12,0,w-50,h},t,17);
    p.polygon({{w-27,h/2-3},{w-13,h/2-3},{w-20,h/2+4}},p.colors.accent);
}
inline std::wstring costumeName(const NpcStatus& state) {
    int i=handlerIndex(state.body);
    return i>=0?ui::label(handlerCostumes[i].title):L"";
}
inline void handlerSummary(const View& v,const Wearing& worn,std::wstring& summary,std::wstring& status){
    if(!v.target.handler())return;
    if(v.target.separate()){
        summary=std::wstring(worn.custom?ui::tr(L"单独设置 · ",L"Custom · "):ui::tr(L"沿用统一 · ",L"Shared · "))+ui::label(handlerCostumes[v.target.costume].title);
        if(worn.editingOther)status=ui::tr(L"游戏换到这套衣装时应用",L"Applies when this outfit is worn");
    }
    if(v.state.preview && !worn.editingOther) status=ui::tr(L"管家试衣保留原装，出场时应用",L"Original in preview, applied in game");
}
inline void paintModes(Brushwork& p,const View& v,const HandlerBar& bar,float size) {
    for(int i=0;i<2;i++){
        auto b=bar.mode(i);
        bool on=v.target.separate()==bool(i),over=v.cursor==Cursor{Hit::HandlerMode,i};
        auto text=i?ui::tr(L"分衣装",L"Per outfit"):ui::tr(L"统一换装",L"Shared");
        if(p.light)p.control(b,text,size,on,over,true);
        else {
            if(over)p.glow(b);
            else {p.fade(b,on?0xff355950:0xff263338,on?0xff203932:0xff1b2429);p.border(b.inset(.55f),on?0xff6fa48f:0xff475657);}
            p.text(b,text,size,on?p.colors.positive:p.colors.text,Center,on);
        }
    }
    if(!v.target.separate()){
        auto label=costumeName(v.state);
        p.text(bar.choices(),label.empty()?ui::tr(L"所有衣装共用这套搭配",L"One look for all outfits"):(v.state.preview?ui::tr(L"试衣 · ",L"Preview · "):ui::tr(L"当前 · ",L"Wearing · "))+label,
               size-1,p.colors.secondary,Center);
    }
}
inline void paintHandlerActions(Brushwork& p,const View& v,const Wearing& worn,Box zone,float size){
    const wchar_t* labels[]{ui::tr(L"沿用统一",L"Shared"),ui::tr(L"跟随游戏",L"Original"),ui::tr(L"还原整套",L"Reset set")};
    constexpr Hit actions[]{Hit::Inherit,Hit::Reset,Hit::ResetSet};
    for(int i=0;i<(worn.mixed()?3:2);i++){
        auto b=handlerReset(zone,worn.mixed(),i);
        bool over=v.cursor.hit==actions[i],active=i || worn.custom;
        if(p.light)p.control(b,labels[i],size,false,over,active);
        else button(p,b,labels[i],over,false,active);
    }
}
inline std::wstring hoverHint(const View& v,const Wearing& worn) {
    auto [kind,n,i]=v.cursor;
    if(kind==Hit::Link)return v.showLink?ui::tr(L"返回当前外观与部位操作",L"Back to outfit and parts"):ui::tr(L"查看实际装配、形态键与物理资源",L"Check models, shape keys and physics");
    if(kind==Hit::LocalFace)return v.target.personal()?ui::tr(L"换装后使用本机脸和发型，点击切换，仅本次出场",L"Use my face and hair for this visit"):ui::tr(L"换装时使用本机脸和发型，自带脸和头发优先",L"Use my face and hair unless included");
    if(kind==Hit::NextInstance)return ui::tr(L"查看同编号的下一位角色",L"Show the next actor with this ID");
    if(kind==Hit::HandlerMode)return n?ui::tr(L"按原生衣装分别设置，保留统一搭配",L"Edit each outfit. Keep shared settings."):ui::tr(L"所有衣装共用一套，保留分衣装设置",L"Share one look. Keep outfit settings.");
    if(v.target.separate()){
        if(kind==Hit::Inherit)return ui::tr(L"清除此衣装的设置，重新沿用统一搭配",L"Clear this override and use shared settings");
        if(kind==Hit::Reset)return ui::tr(L"仅此衣装保留游戏原装",L"Keep this outfit as it is");
        if(kind==Hit::None)return ui::tr(L"仅编辑　",L"Editing only  ")+std::wstring(ui::label(handlerCostumes[v.target.costume].title));
    }
    if(v.peers()){
        auto piece=std::wstring(n>=0 && n<5?ui::part(n):ui::tr(L"整套",L"Set"));
        if(kind==Hit::Copy)return piece+ui::tr(L"随本机已装好的外观更新",L" · Match my equipped look");
        if(kind==Hit::Native)return piece+ui::tr(L"使用猎人自己的原装",L" · Keep the original look");
        if(kind==Hit::Inherit)return piece+ui::tr(L"撤销个人设置，继承全体规则",L" · Clear override and inherit group settings");
        if(kind==Hit::Slot)return piece+(v.target.personal()?ui::tr(L"恢复继承全体",L" · Restore group settings"):ui::tr(L"恢复各自的原装",L" · Restore original look"));
    }
    if(kind==Hit::Source && n>=0 && n<v.count()) {
        auto& row=v.rows[n];
        if(!row.allows(i)) return i<0?ui::tr(L"此系列不齐全，请选可用部位",L"Incomplete set. Choose a part."):ui::tr(L"此系列没有",L"Missing part · ")+std::wstring(ui::part(i));
        if(i>=0 && v.target.npc() && (!worn.base || !worn.base->suit)) return ui::tr(L"先点系列名换上整套，再选单件",L"Equip a set before choosing a part");
        if(!row.suit) return row.keyed?ui::tr(L"独立模型带形态键",L"Model includes shape keys"):ui::tr(L"换上独立模型",L"Equip this model");
        if(i<0 && (row.keyed || row.faceKeys)){
            std::wstring text=ui::tr(L"形态键",L"Shape keys");
            for(int k=0;k<5;k++)if(row.keyed&(1u<<k))text+=L"  "+std::wstring(ui::part(k));
            if(row.faceKeys)text+=ui::tr(L"  独立脸",L"  Face");
            return text+ui::tr(L"  ·  点系列换整套",L"  ·  Equip set");
        }
        if(i>=0 && !worn.on(row,i)){
            if(row.keyed&(1u<<i))return std::wstring(ui::part(i))+ui::tr(L"带形态键  ·  点击替换",L" · Equip with shape keys");
            if(keyed(v.extensions[i]) && !worn.editingOther)return ui::tr(L"换掉",L"Replacing ")+std::wstring(ui::part(i))+ui::tr(L"会移除原部位形态键",L" removes its shape keys");
        }
        if(i<0) return ui::tr(L"整套替换　",L"Equip set  ")+shortName(*row.suit);
        auto part=std::wstring(ui::part(i));
        if(worn.on(row,i)) {
            if(v.target.personal()){
                auto own=personalRule(v.target.seat,v.target.generation);
                return own[i]>=0 && suitById(i,own[i])==row.suit?part+ui::tr(L"撤销个人设置",L" · Clear personal override"):part+ui::tr(L"固定为个人外观",L" · Pin to this hunter");
            }
            if(v.target.npc() && !worn.mixed(i)) return part+ui::tr(L"已穿戴基础套装",L" · Already using the base set");
            return v.target.npc()?part+ui::tr(L"还原为 ",L" · Restore ")+shortName(*worn.base->suit):part+ui::tr(L"恢复跟随游戏",L" · Follow game");
        }
        return ui::tr(L"只换",L"Replace only ")+part+L"　"+shortName(*row.suit);
    }
    if(kind==Hit::Slot && n>=0 && n<5 && worn.series[n]) {
        if(!v.target.npc() || worn.mixed(n))
            return std::wstring(ui::part(n))+(v.target.npc()?ui::tr(L"还原为基础套装",L" · Restore base set"):ui::tr(L"恢复跟随游戏",L" · Follow game"));
    }
    if(kind==Hit::ResetSet) return ui::tr(L"取消混搭，保留基础套装",L"Undo individual changes and keep the base set");
    if(kind==Hit::Reset) return ui::tr(L"取消此目标的换装，恢复跟随游戏",L"Remove this override and follow the game");
    if(v.tab==Tab::Keys)return ui::tr(L"「键」标出带形态键的部位",L"K marks parts with shape keys");
    if(v.tab==Tab::Singles) return ui::tr(L"独立模型只能整体替换",L"Models can only be equipped as a whole");
    return ui::tr(L"点系列名换整套，点部位图标换单件",L"Name for full set · Icon for one part");
}
inline void paintLeft(Brushwork& p,const View& v,const Wearing& worn) {
    const auto npc=v.target.npc();
    p.frame(leftW,leftH);
    p.emblem(42,31);
    if(ui::english)p.heading({68,5,225,48},L"World Makeover",22,p.colors.accent);
    else{
        p.heading({69,6,130,48},PluginDisplayName,23,p.colors.accent);
        p.text({200,11,91,40},L"WMP  "+std::wstring(WMP_VERSION_W),13,p.colors.secondary,Left,true);
    }
    p.border({413,18,59,26},p.colors.divider);
    p.text({413,18,59,26},L"PgUp",15,p.colors.text,Center);
    cross(p,closeBox,v.cursor.hit==Hit::Close);
    p.text({19,65,66,42},ui::tr(L"目标",L"Target"),18,p.colors.accent);
    auto leftState=p.g.Save();
    if(v.target.handler()){
        paintModes(p,v,popupBar(),16);
        p.g.TranslateTransform(0,v.extra());
    }
    auto s=v.searchBox();
    p.fill(s,p.colors.input);p.border(s.inset(.5f),p.colors.divider);
    magnifier(p,s.x+18,s.y+17);
    if(v.filtering) cross(p,{s.x+s.w-33,s.y,33,s.h},v.cursor.hit==Hit::Clear);
    if(npc) for(int i=0;i<2;i++)
        button(p,gender(i),i?ui::tr(L"男装",L"Male"):ui::tr(L"女装",L"Female"),v.cursor==Cursor{Hit::Gender,i},v.male==bool(i),
               v.tab!=Tab::Singles);
    const wchar_t* names[]={ui::tr(L"全部",L"All"),ui::tr(L"已安装",L"Installed"),ui::tr(L"差分预设",L"Presets"),ui::tr(L"形态键",L"Shape keys"),ui::tr(L"独立模型",L"Models")};
    for(int i=0;i<(npc?5:4);i++) {
        auto b=tabBox(i,npc);
        bool on=i==int(v.tab),over=v.cursor==Cursor{Hit::Category,i};
        if(p.light){p.tab(b,names[i],on,over,16.5f);continue;}
        if(on) p.fade(b,0xff273735,0xff354f48);
        else p.fill(b,over?0xff263834:0xff1e292c);
        p.line(b.x+1,b.y+b.h,b.x+b.w-1,b.y+b.h,on?p.colors.accent:p.colors.divider,on?2.3f:1.f);
        p.text(b,names[i],16.5f,over?p.colors.positive:on?p.colors.accent:p.colors.secondary,Center,on);
    }
    bool singles=v.tab==Tab::Singles;
    p.fill({18,208,497,29},p.tone(0xff0d1518,0xffedf3ff));
    p.text({28,208,191,29},singles?ui::tr(L"独立模型",L"Models"):ui::tr(L"系列  /  整套",L"Armor set"),15.5f,p.colors.accent);
    if(!singles) for(int j=0;j<5;j++)
        p.text({slotsX+j*colW,208,colW,29},ui::part(j),15.5f,p.colors.accent,Center);
    for(int n=v.first;n<v.end();n++) {
        auto& r=v.rows[n]; int at=n-v.first;
        auto b=sourceRow(at);
        bool focus=v.cursor.hit==Hit::Source && v.cursor.at==n;
        bool whole=focus && v.cursor.slot<0;
        if(whole && r.allows(-1)) p.glow(b.inset(1));
        else if(n%2==0) p.fill(b.inset(1),p.tone(0xff151d20,0xfff8faff));
        if(!whole) p.line(b.x,b.y+b.h,b.x+b.w,b.y+b.h,p.tone(0xff313a39,0xffd9e2f2));
        if(!r.suit) {
            p.name({29,b.y,411,rowH},ui::label(r.title),17,p.colors.title);
            if(worn.on(r,-1)) p.equipped(493,b.y+26);
            if(r.keyed)keyMark(p,{402,b.y+5,38,38});
            if(r.preset) p.text({440,b.y,40,rowH},ui::tr(L"差分",L"Preset"),14,p.colors.accent,Right);
            continue;
        }
        p.name({22,b.y+1,205,29},ui::label(r.title),17.5f,p.colors.title);
        p.text({30,b.y+27,114,22},r.model,14,p.colors.secondary);
        p.text({139,b.y+27,80,22},r.badge(),13.5f,r.faceKeys || r.preset?p.colors.accent:p.colors.secondary);
        for(int i=0;i<5;i++) {
            auto cell=iconBox(at,i);
            p.icon(cell,i,focus && v.cursor.slot==i,worn.on(r,i),!r.allows(i));
            if(r.keyed&(1u<<i))keyMark(p,cell);
            if(r.installed!=31 && (r.installed&(1u<<i))) p.jewel(cell.x+4,cell.y+4,3.8f,p.colors.accent,p.colors.page);
        }
    }
    p.g.Restore(leftState);
    if(v.maxFirst()) {
        p.fill({522.5f,gridY+v.extra(),3,gridH-v.extra()},p.tone(0xff343b3b,0xffd3def0));
        auto b=v.thumb();
        p.fill(b,v.cursor.hit==Hit::Track?p.tone(p.colors.positive,blue):p.tone(0xffaca591,0xff6b8ad4));
    }
    if(v.rows.empty()) {
        p.jewel(leftW/2,405,15,p.colors.page,p.colors.divider);
        p.text({18,432,512,37},ui::tr(L"没有符合条件的外观",L"No matching outfits"),21,p.colors.text,Center);
        p.text({18,476,512,32},ui::tr(L"更改筛选条件，或切换到「全部」",L"Change the filter or select All"),16,p.colors.secondary,Center);
    }
    p.rule(leftW,728);
    p.text({24,738,375,32},v.message.empty()?hoverHint(v,worn):ui::label(v.message),17,v.message.empty()?p.colors.text:p.colors.warning);
    auto page=v.count()?std::to_wstring(v.first+1)+L" – "+std::to_wstring(v.end())+L" / "+std::to_wstring(v.count()):L"0 / 0";
    p.text({389,738,134,32},page,15.5f,p.colors.secondary,Right);
    p.equipped(32,791);
    p.text({47,774,117,34},v.peers()?ui::tr(L"目标外观",L"Target"):ui::tr(L"已穿戴",L"Equipped"),15,p.colors.secondary);
    p.text({142,774,377,34},ui::tr(L"滚轮 翻页      方向键 选择      F 确认      Esc 关闭",L"Scroll   ·   Arrows to select   ·   F Apply   ·   Esc Close"),14.5f,p.colors.secondary,Right);
}
#include "PeerView.inl"
inline void paintRight(Brushwork& p,const View& v,const Wearing& worn) {
    if(v.peers()){paintPeers(p,v);return;}
    p.frame(rightW,rightH);
    p.ornament(33,31);
    p.heading({52,8,183,45},v.target.separate()?ui::tr(L"衣装设置",L"Outfit"):ui::tr(L"当前外观",L"Current"),21.5f,p.colors.accent);
    auto npc=v.target.npc();
    bool here=npc && !v.state.body.empty();
    std::wstring stamp=npc?(v.state.preview?ui::tr(L"试衣",L"Preview"):worn.editingOther?ui::tr(L"未穿戴",L"Inactive"):here?ui::tr(L"在场",L"Here"):ui::tr(L"未在场",L"Away")):ui::tr(L"本地",L"Local");
    linkControl(p,linkButton(18,10,312,40),v.showLink?ui::tr(L"‹  返回外观",L"‹  Back"):stamp+ui::tr(L" · 联动详情 ›",L" · Details  ›"),v.cursor.hit==Hit::Link);
    if(v.showLink){linkPage(p,v,popupLink);return;}
    bool single=worn.base && !worn.base->suit;
    if(single) {
        p.emblem(rightW/2,141);
        p.text({28,176,rightW-56,48},ui::label(worn.base->label),18,p.colors.title,Center);
        p.text({28,234,rightW-56,30},ui::tr(L"此模型无法拆分",L"This model is a single piece"),16,p.colors.secondary,Center);
        p.text({28,266,rightW-56,30},ui::tr(L"先选择整套外观，即可分部位替换",L"Equip a set to change individual parts"),16,p.colors.secondary,Center);
    } else for(int i=0;i<5;i++) {
        auto b=currentRow(i);
        const auto suit=worn.series[i];
        auto d=worn.sources[i];
        bool undo=suit && (!npc || worn.mixed(i));
        bool focus=undo && v.cursor==Cursor{Hit::Slot,i};
        if(focus) p.glow(b.inset(1));
        if(!focus && worn.mixed(i)) {
            p.fade(b.inset(1),p.tone(0xff304235,0xffe4edff),p.tone(0xff1a2625,white),true);
            p.fill({b.x,b.y+3,3,b.h-6},p.tone(p.colors.positive,blue));
        }
        p.icon({26,b.y+8,39,39},i,false,false);
        if(!worn.editingOther && keyed(v.extensions[i]))keyMark(p,{26,b.y+8,39,39});
        p.text({ui::english?70.f:76.f,b.y,49,b.h},ui::part(i),ui::english?14.5f:16.5f,p.colors.text);
        if(suit) {
            p.name({117,b.y+2,undo?173.f:205.f,29},shortName(*suit),17.5f,p.colors.title);
            std::wstring note=d?sex(d)+L"   ":L"";
            if(d && ui::english)note=d->path.starts_with("set:m:")?L"M  ":L"F  ";
            note+=wide(suit->model);
            if(npc && !worn.editingOther && v.state.applied && (v.state.matched&(1u<<i))) note+=ui::tr(L"  差分",L"  Preset");
            p.text({125,b.y+28,undo?178.f:200.f,23},note,13.5f,p.colors.secondary);
            if(undo) p.back(313,b.y+27,focus?p.colors.positive:p.colors.accent);
        } else p.text({125,b.y,190,b.h},ui::tr(L"跟随游戏",L"Original"),16.5f,p.colors.secondary);
        p.line(b.x,b.y+b.h,b.x+b.w,b.y+b.h,p.tone(0xff3d4544,0xffd9e3f4));
    }
    std::wstring summary,status;
    if(npc) {
        if(worn.base && worn.base->suit)
            summary=(worn.inherited?ui::tr(L"继承模型　",L"From model  "):ui::tr(L"基础套装　",L"Base set  "))+shortName(*worn.base->suit)+L"  "+sex(worn.base);
        else summary=single?ui::tr(L"独立模型",L"Models"):ui::tr(L"点左侧系列名，先换上整套外观",L"Choose a set on the left to begin");
        status=ui::label(v.state.text);
    } else {
        if(auto snap=hunterViews.load();snap && v.target.current(*snap)){
            auto& h=*v.target.current(*snap);
            summary=(snap->scene==SceneKind::Preview?ui::tr(L"存档预览  ",L"Preview  "):ui::tr(L"已就绪 ",L"Ready  "))+std::to_wstring(std::popcount(h.finished))+ui::tr(L" / 5 件",L" / 5");
            if(h.failed)status=ui::tr(L"资源失败，正在自动重试",L"Resource failed. Retrying…");
            else if(h.restoring)status=ui::tr(L"正在恢复原装",L"Restoring the original look…");
            else if(h.loading || h.pending)status=ui::tr(L"正在核对实际装配的模型",L"Checking equipped models…");
            else if(h.unsupported)status=ui::tr(L"缺少对应性别的部件，已保留原装",L"No matching model. Kept original.");
            else {
                status=diffSummary(v,std::popcount(h.matched));
                if(h.expected)status+=ui::tr(L"  ·  隐藏核验 ",L"  ·  Hidden ")+std::to_wstring(std::popcount(h.verified))+
                    L"/"+ui::partCount(std::popcount(h.expected));
            }
        } else {
        summary=ui::tr(L"再次点选已穿戴的单件即可卸下",L"Select a worn part again to remove it");
        status=!hunterReady?ui::tr(L"当前版本的猎人装配入口未就绪",L"Hunter equipment unavailable"):v.target.key=="self"?
            ui::tr(L"仅改变外观，保留装备属性",L"Visual only. Stats are unchanged."):ui::tr(L"仅改变队友在本机的外观",L"Only changes how others appear to you");
        }
    }
    handlerSummary(v,worn,summary,status);
    p.text({22,352,304,34},summary,16,p.colors.accent,Center);
    p.text({23,386,302,49},status,15,p.colors.secondary,Center,false,true);
    if(v.target.separate())paintHandlerActions(p,v,worn,restore,16);
    else if(worn.mixed()) {
        button(p,backSet,ui::tr(L"还原整套",L"Reset set"),v.cursor.hit==Hit::ResetSet);
        button(p,followOnly,ui::tr(L"跟随游戏",L"Original"),v.cursor.hit==Hit::Reset);
    } else button(p,restore,ui::tr(L"恢复跟随游戏",L"Follow game"),v.cursor.hit==Hit::Reset);
}
}
