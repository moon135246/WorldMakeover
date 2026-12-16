// Included in wm::wardrobe after the common drawing primitives.
inline std::wstring progress(const HunterView& h,unsigned bit){
    if(h.unreadable)return L"等数据";
    if(h.failed&bit)return L"资源失败";
    if(h.unsupported&bit)return L"不适用";
    if(h.restoring&bit)return L"待还原";
    if(h.waiting&bit)return L"等数据";
    if(h.pending&bit)return L"装配中";
    if(h.loading || !(h.ready&bit))return L"加载中";
    if(h.finished&bit)return L"已就绪";
    return L"待更新";
}
inline std::wstring evidence(const HunterView& h,int i) {
    auto bit=1u<<i;
    if(h.unlisted&bit)return L"未收录";
    if(h.invalid&bit)return L"差分不符";
    if(h.verified&bit)return L"隐藏已核验";
    if(h.partial&bit)return L"部分已核验";
    if(h.expected&bit)return L"待核验隐藏";
    if(h.matched&bit)return L"预设匹配";
    if(h.preset&bit)return L"有预设";
    return {};
}
inline void modeButton(Brushwork& p,Box rect,int action,bool selected,bool hover,bool canEdit){
    constexpr const wchar_t* labels[]={L"继承全体",L"保持原装",L"跟随本机"};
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
    std::wstring title=single?seatName(v.target.seat)+L"猎人":L"全体规则";
    p.heading({51,7,170,46},title,21,p.colors.accent);
    std::wstring status;
    if(left)status=L"已离场";
    else if(!single)status=std::to_wstring(present)+L" 人在场";
    else if(h->unreadable)status=L"等待读取";
    else if(!fresh)status=L"更新中";
    else status=std::to_wstring(std::popcount(h->finished))+L" / 5 件就绪";
    if(single){
        linkControl(p,linkButton(18,10,312,40),v.showLink?L"‹  返回外观":status+L" · 联动 ›",v.cursor.hit==Hit::Link);
        if(v.showLink){linkPage(p,v,popupLink);return;}
    }else p.text({189,8,135,45},status,16,p.colors.text,Right);
    p.text({23,58,302,33},single?(left?L"请重新选择同场猎人":L"仅本次出场  ·  个人规则优先"):
           L"仅本机显示  ·  包含后来入场的猎人",15,p.colors.secondary,Center);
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
        auto label=left?L"—":dest>=0?shortId(i,dest):role==copyLocal?L"等待本机":L"原装";
        p.text({69,b.y+1,44,27},partNames[i],15,p.colors.text);
        p.name({109,b.y+1,145,27},label,16.5f,left?p.colors.hint:p.colors.title);
        std::wstring labelRight=left?L"已离场":single?(fresh?progress(*h,bit):L"更新中"):
            role==copyLocal?L"跟随":role==-1?L"原装":L"指定";
        p.text({250,b.y+1,73,27},labelRight,14.5f,h && ((h->failed|h->unsupported)&bit)?p.colors.warning:
               fresh && (h->finished&bit)?p.colors.positive:p.colors.secondary,Right);
        std::wstring desc,tag;
        if(single && h){
            desc=direct[i]==inheritPeer?L"全体":L"个人";
            desc+=L"  ·  原 "+shortId(i,h->original[i]);
            if(h->original[i]>=0)desc+=L" "+std::to_wstring(h->original[i]);
            if(fresh)tag=evidence(*h,i);
        } else if(!single) {
            desc=role==copyLocal?L"每人使用对应性别的模型":dest>=0?
                std::wstring(L"指定外观  ·  ")+std::to_wstring(dest):L"使用各自的游戏原装";
            if(dest>=0 && role!=copyLocal)if(auto a=armorId(i,dest))tag=wide(a->model);
        }
        p.text({70,b.y+26,tag.empty()?252.f:180.f,25},desc,13.8f,p.colors.secondary);
        p.text({235,b.y+26,88,25},tag,13.2f,h && (h->invalid&bit)?p.colors.warning:p.colors.accent,Right);
        modes(i,left?-99:direct[i]);
        p.line(21,b.y+90,326,b.y+90,p.tone(0xff3f4e4d,0xffd8e1f4));
    }
    p.text({22,554,302,32},L"整套操作",16,p.colors.accent,Center,true);
    int uniform=direct[0];for(int id:direct)if(id!=direct[0])uniform=-99;
    modes(-1,left?-99:uniform);
    p.rule(rightW,639);
    std::wstring info,wdp;
    if(!hunterReady)info=L"猎人装配入口未就绪";
    else if(left)info=L"个人规则已清除，同号新猎人不会继承";
    else if(single){
        matching=std::popcount(h->matched);
        verified=std::popcount(h->verified);expected=std::popcount(h->expected);
        if(h->unreadable)info=L"正在核对同场身份，已暂停装配";
        else if(h->failed)info=L"资源未就绪，将自动重试";
        else if(h->unsupported)info=L"当前性别没有可用的对应部件";
        else if(h->restoring)info=L"等待原装模型完成装配";
        else if(h->waiting)info=L"等待本机外观或原装数据";
        else info=L"点部位行可撤销个人设置";
    }else info=present?std::to_wstring(finished)+L" 人已就绪   ·   "+std::to_wstring(exceptions)+L" 人有个人设置":L"暂无同场猎人，规则已保留";
    if(!left && (!single || (fresh && !h->unreadable))){
        wdp=single?diffSummary(v,matching):matching?L"预设匹配 "+std::to_wstring(matching)+L" 件":L"暂无已核验的预设匹配";
        if(expected)wdp+=L"   ·   隐藏核验 "+std::to_wstring(verified)+L"/"+std::to_wstring(expected)+L" 件";
    }
    p.text({19,649,310,32},info,15,canEdit?p.colors.text:p.colors.warning,Center);
    p.text({19,680,310,30},wdp,14,p.colors.secondary,Center);
}
