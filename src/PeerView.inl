// Included in wm::wardrobe after the common drawing primitives.
inline std::wstring progress(const HunterView& h,unsigned bit){
    if(h.unreadable)return ui::tr(L"等数据",L"Waiting");
    if(h.failed&bit)return ui::tr(L"资源失败",L"Failed");
    if(h.unsupported&bit)return ui::tr(L"不适用",L"N/A");
    if(h.restoring&bit)return ui::tr(L"待还原",L"Restoring");
    if(h.waiting&bit)return ui::tr(L"等数据",L"Waiting");
    if(h.pending&bit)return ui::tr(L"装配中",L"Fitting");
    if(h.loading || !(h.ready&bit))return ui::tr(L"加载中",L"Loading");
    if(h.finished&bit)return ui::tr(L"已就绪",L"Ready");
    return ui::tr(L"待更新",L"Pending");
}
inline std::wstring evidence(const HunterView& h,int i) {
    auto bit=1u<<i;
    if(h.unlisted&bit)return ui::tr(L"未收录",L"Unlisted");
    if(h.invalid&bit)return ui::tr(L"差分不符",L"Mismatch");
    if(h.verified&bit)return ui::tr(L"隐藏已核验",L"Verified");
    if(h.partial&bit)return ui::tr(L"部分已核验",L"Partial");
    if(h.expected&bit)return ui::tr(L"待核验隐藏",L"Verifying");
    if(h.matched&bit)return ui::tr(L"预设匹配",L"Matched");
    if(h.preset&bit)return ui::tr(L"有预设",L"Found");
    return {};
}
inline void modeButton(Brushwork& p,Box rect,int action,bool selected,bool hover,bool canEdit){
    const wchar_t* labels[]={ui::tr(L"继承全体",L"Inherit"),ui::tr(L"保持原装",L"Original"),ui::tr(L"跟随本机",L"Match me")};
    auto r=rect.inset(.5f);
    if(p.light){p.control(r,labels[action],rect.h>30?16.f:14.5f,selected,hover,canEdit);return;}
    if(hover && canEdit)p.glow(r);
    else {
        p.fill(r,selected?0xff28423b:0xff1d292c);
        p.border(r.inset(.55f),selected?0xff619686:0xff3b4749);
    }
    p.text(r,labels[action],rect.h>30?16.f:14.5f,!canEdit?p.colors.hint:hover?p.colors.positive:selected?0xffb2efcb:p.colors.secondary,Center,selected);
}
inline void paintPeers(Brushwork& p,const View& v) {
    auto cfg=rules.load();auto snap=hunterViews.load();
    const bool single=v.target.personal();
    const auto* h=snap?v.target.current(*snap):nullptr;
    bool left=single && !h;
    auto direct=single?personalRule(v.target.seat,v.target.generation):cfg->peers;
    auto policy=single?combine(cfg->peers,direct):direct;
    int present=0,finished=0,matching=0,verified=0,expected=0,exceptions=0;
    if(snap)for(auto& item:snap->rows)if(item.generation && !item.local && !item.unreadable){
        ++present;
        if(item.finished==31)++finished;
        if(item.personal!=inheritAll)++exceptions;
        matching+=std::popcount(item.matched);
        verified+=std::popcount(item.verified);expected+=std::popcount(item.expected);
    }
    bool fresh=h && h->policy==policy && h->personal==direct;
    bool canEdit=!left && hunterReady && (!h || !h->unreadable);
    p.frame(rightW,peerH);
    p.ornament(33,31);
    std::wstring title=single?hunterLabel(v.target.seat):ui::tr(L"全体规则",L"Group");
    p.heading({51,7,170,46},title,21,p.colors.accent);
    std::wstring status;
    if(left)status=ui::tr(L"已离场",L"Left");
    else if(!single)status=std::to_wstring(present)+ui::tr(L" 人在场",L" present");
    else if(h->unreadable)status=ui::tr(L"等待读取",L"Waiting");
    else if(!fresh)status=ui::tr(L"更新中",L"Updating");
    else status=std::to_wstring(std::popcount(h->finished))+ui::tr(L" / 5 件就绪",L" / 5 ready");
    if(single){
        linkControl(p,linkButton(18,10,312,40),v.showLink?ui::tr(L"‹  返回外观",L"‹  Back"):status+ui::tr(L" · 联动 ›",L" · Details ›"),v.cursor.hit==Hit::Link);
        if(v.showLink){linkPage(p,v,popupLink);return;}
    }else faceButton(p,linkButton(18,10,312,40),v);
    p.text({23,58,302,33},single?(left?ui::tr(L"请重新选择同场猎人",L"Reselect a hunter"):ui::tr(L"仅本次出场  ·  个人规则优先",L"This visit only · Overrides take priority")):
           ui::tr(L"仅本机显示  ·  包含后来入场的猎人",L"Local only · Includes new arrivals"),15,p.colors.secondary,Center);
    auto modes=[&](int i,int value) {
        for(int a=single?0:1;a<3;a++){
            auto hit=modeHit(a);
            modeButton(p,modeBox(i,a,single),a,value==modeValue(a),v.cursor==Cursor{hit,i},canEdit);
        }
    };
    for(int i=0;i<5;i++){
        auto b=peerRow(i);unsigned bit=1u<<i;
        auto role=policy[i];
        int dest=role;
        if(role==copyLocal && snap && snap->self>=0)dest=snap->rows[snap->self].actual[i];
        else if(role==-1 && h)dest=h->original[i];
        bool hover=v.cursor==Cursor{Hit::Slot,i};
        if(hover && canEdit)p.glow({b.x,b.y,b.w,54});
        else if(single && direct[i]!=inheritPeer && !left){
            p.fade({b.x,b.y,b.w,54},p.tone(0xff273733,0xffe2ecff),p.tone(0xff192427,white),true);
            p.fill({b.x,b.y+3,2,48},p.tone(0xff79b894,blue));
        }
        p.icon({24,b.y+7,39,39},i,false,false);
        if(keyed(v.extensions[i]))keyMark(p,{24,b.y+7,39,39});
        auto label=left?L"—":dest>=0?shortId(i,dest):role==copyLocal?ui::tr(L"等待本机",L"Waiting for me"):ui::tr(L"原装",L"Original");
        p.text({69,b.y+1,44,27},ui::part(i),15,p.colors.text);
        p.name({109,b.y+1,145,27},label,16.5f,left?p.colors.hint:p.colors.title);
        std::wstring labelRight=left?ui::tr(L"已离场",L"Left"):single?(fresh?progress(*h,bit):ui::tr(L"更新中",L"Updating")):
            role==copyLocal?ui::tr(L"跟随",L"Match"):role==-1?ui::tr(L"原装",L"Original"):ui::tr(L"指定",L"Custom");
        p.text({250,b.y+1,73,27},labelRight,14.5f,h && ((h->failed|h->unsupported)&bit)?p.colors.warning:
               fresh && (h->finished&bit)?p.colors.positive:p.colors.secondary,Right);
        std::wstring desc,tag;
        if(single && h){
            desc=direct[i]==inheritPeer?ui::tr(L"全体",L"Group"):ui::tr(L"个人",L"Personal");
            desc+=ui::tr(L"  ·  原 ",L"  ·  Original ")+shortId(i,h->original[i]);
            if(h->original[i]>=0)desc+=L" "+std::to_wstring(h->original[i]);
            if(fresh)tag=evidence(*h,i);
        } else if(!single) {
            desc=role==copyLocal?ui::tr(L"每人使用对应性别的模型",L"Use each hunter’s model type"):dest>=0?
                std::wstring(ui::tr(L"指定外观  ·  ",L"Custom  ·  "))+std::to_wstring(dest):ui::tr(L"使用各自的游戏原装",L"Use each hunter’s original look");
            if(dest>=0 && role!=copyLocal)if(auto a=armorId(i,dest))tag=wide(a->model);
        }
        p.text({70,b.y+26,tag.empty()?252.f:180.f,25},desc,13.8f,p.colors.secondary);
        p.text({235,b.y+26,88,25},tag,13.2f,h && (h->invalid&bit)?p.colors.warning:p.colors.accent,Right);
        modes(i,left?-99:direct[i]);
        p.line(21,b.y+90,326,b.y+90,p.tone(0xff3f4e4d,0xffd8e1f4));
    }
    p.text({22,554,302,32},ui::tr(L"整套操作",L"Entire set"),16,p.colors.accent,Center,true);
    int uniform=direct[0];for(int id:direct)if(id!=direct[0])uniform=-99;
    modes(-1,left?-99:uniform);
    p.rule(rightW,639);
    std::wstring info,wdp;
    if(!hunterReady)info=ui::tr(L"猎人装配入口未就绪",L"Equipment unavailable");
    else if(left)info=ui::tr(L"个人规则已清除，同号新猎人不会继承",L"Override cleared for this slot");
    else if(single){
        matching=std::popcount(h->matched);
        verified=std::popcount(h->verified);expected=std::popcount(h->expected);
        if(h->unreadable)info=ui::tr(L"正在核对同场身份，已暂停装配",L"Confirming hunter identity…");
        else if(h->failed)info=ui::tr(L"资源未就绪，将自动重试",L"Resources unavailable. Retrying…");
        else if(h->unsupported)info=ui::tr(L"当前性别没有可用的对应部件",L"No part for this model type");
        else if(h->restoring)info=ui::tr(L"等待原装模型完成装配",L"Waiting for original models…");
        else if(h->waiting)info=ui::tr(L"等待本机外观或原装数据",L"Waiting for outfit data…");
        else info=ui::tr(L"点部位行可撤销个人设置",L"Select a part to clear its override");
    }else info=present?std::to_wstring(finished)+ui::tr(L" 人已就绪   ·   ",L" ready  ·  ")+std::to_wstring(exceptions)+ui::tr(L" 人有个人设置",L" custom"):ui::tr(L"暂无同场猎人，规则已保留",L"No other hunters. Settings retained.");
    if(!left && (!single || (fresh && !h->unreadable))){
        wdp=single?diffSummary(v,matching):matching?ui::tr(L"预设匹配 ",L"Matched ")+ui::partCount(matching):ui::tr(L"暂无已核验的预设匹配",L"No verified preset matches");
        if(expected)wdp+=ui::tr(L"   ·   隐藏核验 ",L"  ·  Hidden ")+std::to_wstring(verified)+L"/"+ui::partCount(expected);
    }
    p.text({19,649,310,32},info,15,canEdit?p.colors.text:p.colors.warning,Center);
    p.text({19,680,310,30},wdp,14,p.colors.secondary,Center);
}
