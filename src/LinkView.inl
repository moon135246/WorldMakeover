// Shared by the popup and both sizes of the Hub child page.
inline Box linkButton(float x,float y,float w,float h){
    float width=std::min(148.f,w*.51f);
    return {x+w-width,y+2,width,h-4};
}
inline void linkControl(Brushwork& p,Box b,const std::wstring& label,bool over){
    if(p.light)p.control(b,label,13,false,over);
    else{
        p.fill(b,over?0xff2c433e:0xff1c292c);
        p.border(b.inset(.5f),over?p.colors.positive:p.colors.divider);
        p.text(b,label,13,over?p.colors.positive:p.colors.accent,Center,true);
    }
}
inline void faceButton(Brushwork& p,Box box,const View& v){
    auto cfg=rules.load();
    if(!cfg)return;
    const auto& t=v.target;
    bool over=v.cursor.hit==Hit::LocalFace;
    int own=t.personal()?personalFace(t.seat,t.generation):-1;
    bool active=t.npc()?npcUsesHunterFace(*cfg,t.key,v.state.body):own>=0?own!=0:cfg->peerFace;
    std::wstring label=active?L"本机脸和发型":L"原有脸和发型";
    if(t.personal() && own<0)label+=L"（继承全体）";
    else if(t.npc())label+=L"（自带脸优先）";
    if(p.light)p.control(box,label,13,active,over);
    else linkControl(p,box,label,over||active);
}
inline void keyMark(Brushwork& p,Box box){
    float n=std::min(16.f,box.w*.52f);
    Box chip{box.x+box.w-n+1,box.y-1,n,n};
    p.fill(chip,p.tone(0xff36584a,0xff295bc5));
    p.text(chip,L"键",std::min(11.8f,n*.78f),white,Center,true);
}
inline const wchar_t* diffLabel(const View& v,unsigned bit){
    if(v.subject.unlisted&bit)return L"未收录";
    if(v.subject.invalid&bit)return L"不符";
    if(v.diffBits&bit)return L"匹配";
    return v.fileBits&bit?L"有预设":L"—";
}
inline std::wstring diffSummary(const View& v,unsigned matched){
    if(matched)return L"预设匹配 "+std::to_wstring(matched)+L" 件";
    if(v.subject.invalid)return L"部分部位与预设不符";
    if(v.subject.unlisted && !(v.fileBits&~v.subject.unlisted))return L"预设未收录当前部位";
    return v.fileBits?L"有差分预设 · 尚未核验匹配":L"未检测到对应差分预设";
}
inline std::wstring linkStatus(const View& v){
    if(v.departed())return v.instances?L"原角色已离场，请切换角色":L"原角色已离场或正在重新装配";
    if(v.target.separate() && !v.subject.actor)return L"该衣装当前未装配";
    if(!v.subject.actor)return v.target.npc()?L"等待 NPC 穿上替换外观":L"等待猎人装配就绪";
    if(!v.reading)return L"正在核对形态键";
    auto& r=*v.reading;
    switch(r.state){
    case LinkState::Absent:return L"形态键系统未加载";
    case LinkState::Old:return L"形态键接口版本不兼容";
    case LinkState::Disabled:return L"形态键驱动已暂停";
    case LinkState::Missing:
        if(std::any_of(v.extensions.begin(),v.extensions.end(),keyed))return L"等待形态键角色匹配";
        return L"当前装配未检测到形态键";
    case LinkState::NoFace:return L"原生表情输入不可用";
    case LinkState::Conflict:return L"形态键预设或角色冲突";
    case LinkState::Waiting:return L"等待形态键数据更新";
    default:break;
    }
    if(r.faceMissing)return L"无原生表情输入 · 仅装备键";
    if(r.manual)return L"检测到手动调节";
    if(r.controlled)return L"差分控制中";
    if(r.other)return L"形态键组合或其他驱动";
    return L"已匹配形态键";
}
inline Box nextInstanceBox(Box b){
    return {b.x+b.w-84,b.y+2,84,std::min(29.f,b.h*.104f)};
}
inline void linkPage(Brushwork& p,const View& v,Box b){
    if(v.target.key!="self"){
        auto toggle=localFaceBox(b);
        faceButton(p,toggle,v);b.h-=toggle.h+3;
    }
    bool face=!v.target.npc() && v.subject.face.unit &&
        (!v.subject.face.path.ends_with("000") || v.extensions[5]!=Extension::None || (v.reading && v.reading->keys[5]));
    float h=std::min(53.f,b.h*(face?.098f:.112f));
    float y=b.y;
    auto& who=v.subject;
    std::wstring title=who.npc?(who.scene?L"过场 NPC ":L"普通 NPC ")+std::to_wstring(who.npc):
        v.target.npc()?L"NPC 未装配":v.target.personal()?seatName(v.target.seat)+L"猎人":who.preview?L"选档预览":L"本地猎人";
    if(v.departed())title=L"等待原角色";
    if(v.canCycle()){
        if(!v.departed())title+=L"  "+std::to_wstring(v.instance+1)+L"/"+std::to_wstring(v.instances);
        linkControl(p,nextInstanceBox(b),v.departed()?L"切换角色":L"下一位  ›",v.cursor.hit==Hit::NextInstance);
    }
    p.text({b.x+3,y,b.w-(v.canCycle()?88:6),h},title,13.6f,p.colors.title,Left,true);
    float size=b.w<245?11.6f:12.5f;
    y+=h;
    float bar=std::min(29.f,h*.82f);
    p.fill({b.x,y,b.w,bar},p.tone(0xff132123,0xffeaf1ff));
    auto col=[&](int i,float line){
        constexpr float edges[]={0,.15f,.41f,.595f,.855f,1.f};
        return Box{b.x+b.w*edges[i],y,b.w*(edges[i+1]-edges[i]),line};
    };
    constexpr const wchar_t* headings[]={L"部位",L"实装",L"差分",L"形态键",L"CTC"};
    for(int i=0;i<5;i++)p.text(col(i,bar),headings[i],size,p.colors.accent,Center,true);
    y+=bar;
    for(int i=0;i<(face?6:5);i++){
        const auto& m=i==5?who.face:who.pieces[i];
        const auto* r=v.reading.get();
        const unsigned bit=1u<<i;
        std::wstring name=L"—",key=L"—";
        auto ink=p.colors.secondary;
        if(m.unit){
            if(i==5 && hunter::faceModel(m.path))name=(m.path[3]=='f'?L"女 ":L"男 ")+wide(m.path.substr(14,3));
            else if(m.path.size()>=21 && m.path[11]=='p')name=wide(m.path.substr(13,8));
            if(r && r->keys[i]){
                ink=p.colors.positive;
                key=(r->manual&bit)?L"手动":(r->controlled&bit)?L"差分控制":
                    (r->other&bit)?L"组合驱动":(r->blending&bit)?L"过渡中":
                    std::to_wstring(r->keys[i])+L" 键";
            }else switch(v.extensions[i]){
                case Extension::V1:key=L"带键 v1";break;
                case Extension::V2:key=L"带键 v2";break;
                case Extension::Invalid:key=L"格式异常";ink=p.colors.warning;break;
                case Extension::Waiting:key=L"待读取";break;
                default:break;
            }
        }
        if(i%2==0)p.fill({b.x,y,b.w,h},p.tone(0xff172123,0xfff7f9ff));
        p.text(col(0,h),i==5?L"脸部":partNames[i],size,p.colors.text,Center);
        p.text(col(1,h),name,size-1,p.colors.secondary,Center);
        p.text(col(2,h),i!=5 && m.unit?diffLabel(v,bit):L"—",size,(who.invalid&bit)?p.colors.warning:p.colors.secondary,Center);
        p.text(col(3,h),key,size,ink,Center);
        p.text(col(4,h),m.chain?L"有":L"—",size,m.chain?p.colors.positive:p.colors.secondary,Center);
        y+=h;
    }
    p.line(b.x,y,b.x+b.w,y,p.colors.divider);
    float gap=std::min(34.f,(b.y+b.h-y)/3);
    p.text({b.x,y,b.w,gap},linkStatus(v),13,p.colors.accent,Center,true);
    const auto* r=v.reading.get();
    std::wstring subtitle=L"带键表示模型含数据";
    if(r && r->state==LinkState::Ready){
        unsigned count=0;
        for(auto n:r->keys)count+=n;
        subtitle=!r->preset.empty()?L"组合  ·  "+r->preset:L"已匹配 "+std::to_wstring(count)+L" 个形态键";
    }
    if((v.fileBits&~v.diffBits&~who.invalid&~who.unlisted) && (!r || r->preset.empty()))
        subtitle=L"有预设 · 尚未核验模型匹配";
    if(face && r && r->keys[5]){
        subtitle=L"脸部 "+std::to_wstring(r->keys[5])+L" 键"+(r->preset.empty()?L"":L"  ·  "+r->preset);
    }else if(face && keyed(v.extensions[5]) && r && r->state!=LinkState::Absent &&
             r->state!=LinkState::Old && !r->faceSupported)subtitle=L"当前接口未提供脸部通道";
    p.text({b.x,y+gap,b.w,gap},subtitle,size,p.colors.secondary,Center);
    p.text({b.x,y+2*gap,b.w,gap},L"CTC 表示检测到物理资源",size,p.colors.secondary,Center);
}
