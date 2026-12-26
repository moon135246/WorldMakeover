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
    std::wstring label=active?ui::tr(L"本机脸和发型",L"My face & hair"):ui::tr(L"原有脸和发型",L"Original face & hair");
    if(t.personal() && own<0)label+=ui::tr(L"（继承全体）",L" (group)");
    else if(t.npc())label+=ui::tr(L"（自带脸优先）",L" (model first)");
    if(p.light)p.control(box,label,13,active,over);
    else linkControl(p,box,label,over||active);
}
inline void keyMark(Brushwork& p,Box box){
    float n=std::min(16.f,box.w*.52f);
    Box chip{box.x+box.w-n+1,box.y-1,n,n};
    p.fill(chip,p.tone(0xff36584a,0xff295bc5));
    p.text(chip,ui::tr(L"键",L"K"),std::min(11.8f,n*.78f),white,Center,true);
}
inline const wchar_t* diffLabel(const View& v,unsigned bit){
    if(v.subject.unlisted&bit)return ui::tr(L"未收录",L"Absent");
    if(v.subject.invalid&bit)return ui::tr(L"不符",L"Differs");
    if(v.diffBits&bit)return ui::tr(L"匹配",L"Match");
    return v.fileBits&bit?ui::tr(L"有预设",L"Found"):L"—";
}
inline std::wstring diffSummary(const View& v,unsigned matched){
    if(matched)return ui::tr(L"预设匹配 ",L"Matched ")+ui::partCount(matched);
    if(v.subject.invalid)return ui::tr(L"部分部位与预设不符",L"Some parts do not match the preset");
    if(v.subject.unlisted && !(v.fileBits&~v.subject.unlisted))return ui::tr(L"预设未收录当前部位",L"Part missing from preset");
    return v.fileBits?ui::tr(L"有差分预设 · 尚未核验匹配",L"Preset found · Match unverified"):ui::tr(L"未检测到对应差分预设",L"No matching preset found");
}
inline std::wstring linkStatus(const View& v){
    if(v.departed())return v.instances?ui::tr(L"原角色已离场，请切换角色",L"Actor left. Select another."):ui::tr(L"原角色已离场或正在重新装配",L"Actor left or changing equipment");
    if(v.target.separate() && !v.subject.actor)return ui::tr(L"该衣装当前未装配",L"Outfit not equipped");
    if(!v.subject.actor)return v.target.npc()?ui::tr(L"等待 NPC 穿上替换外观",L"Waiting for NPC outfit…"):ui::tr(L"等待猎人装配就绪",L"Waiting for hunter equipment…");
    if(!v.reading)return ui::tr(L"正在核对形态键",L"Checking shape keys…");
    auto& r=*v.reading;
    switch(r.state){
    case LinkState::Absent:return ui::tr(L"形态键系统未加载",L"Shape Key System not loaded");
    case LinkState::Old:return ui::tr(L"形态键接口版本不兼容",L"Incompatible shape key API");
    case LinkState::Disabled:return ui::tr(L"形态键驱动已暂停",L"Shape keys paused");
    case LinkState::Missing:
        if(std::any_of(v.extensions.begin(),v.extensions.end(),keyed))return ui::tr(L"等待形态键角色匹配",L"Matching character…");
        return ui::tr(L"当前装配未检测到形态键",L"No shape keys detected");
    case LinkState::NoFace:return ui::tr(L"原生表情输入不可用",L"Facial input unavailable");
    case LinkState::Conflict:return ui::tr(L"形态键预设或角色冲突",L"Preset or actor conflict");
    case LinkState::Waiting:return ui::tr(L"等待形态键数据更新",L"Waiting for key data…");
    default:break;
    }
    if(r.faceMissing)return ui::tr(L"无原生表情输入 · 仅装备键",L"No face input · Equipment keys only");
    if(r.manual)return ui::tr(L"检测到手动调节",L"Manual input detected");
    if(r.controlled)return ui::tr(L"差分控制中",L"Controlled by WorldDiff");
    if(r.other)return ui::tr(L"形态键组合或其他驱动",L"Combination or external control");
    return ui::tr(L"已匹配形态键",L"Shape keys matched");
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
    std::wstring title=who.npc?(who.scene?ui::tr(L"过场 NPC ",L"Scene NPC "):ui::tr(L"普通 NPC ",L"NPC "))+std::to_wstring(who.npc):
        v.target.npc()?ui::tr(L"NPC 未装配",L"NPC not equipped"):v.target.personal()?hunterLabel(v.target.seat):who.preview?ui::tr(L"选档预览",L"Save preview"):ui::tr(L"本地猎人",L"My hunter");
    if(v.departed())title=ui::tr(L"等待原角色",L"Waiting for actor");
    if(v.canCycle()){
        if(!v.departed())title+=L"  "+std::to_wstring(v.instance+1)+L"/"+std::to_wstring(v.instances);
        linkControl(p,nextInstanceBox(b),v.departed()?ui::tr(L"切换角色",L"Switch"):ui::tr(L"下一位  ›",L"Next  ›"),v.cursor.hit==Hit::NextInstance);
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
    const wchar_t* headings[]={ui::tr(L"部位",L"Parts"),ui::tr(L"实装",L"Model"),ui::tr(L"差分",L"Preset"),ui::tr(L"形态键",L"Keys"),L"CTC"};
    for(int i=0;i<5;i++)p.text(col(i,bar),headings[i],size,p.colors.accent,Center,true);
    y+=bar;
    for(int i=0;i<(face?6:5);i++){
        const auto& m=i==5?who.face:who.pieces[i];
        const auto* r=v.reading.get();
        const unsigned bit=1u<<i;
        std::wstring name=L"—",key=L"—";
        auto ink=p.colors.secondary;
        if(m.unit){
            if(i==5 && hunter::faceModel(m.path))name=(m.path[3]=='f'?ui::tr(L"女 ",L"F "):ui::tr(L"男 ",L"M "))+wide(m.path.substr(14,3));
            else if(m.path.size()>=21 && m.path[11]=='p')name=wide(m.path.substr(13,8));
            if(r && r->keys[i]){
                ink=p.colors.positive;
                key=(r->manual&bit)?ui::tr(L"手动",L"Manual"):(r->controlled&bit)?ui::tr(L"差分控制",L"Preset"):
                    (r->other&bit)?ui::tr(L"组合驱动",L"Combo"):(r->blending&bit)?ui::tr(L"过渡中",L"Blend"):
                    std::to_wstring(r->keys[i])+ui::tr(L" 键",L" keys");
            }else switch(v.extensions[i]){
                case Extension::V1:key=ui::tr(L"带键 v1",L"Keys v1");break;
                case Extension::V2:key=ui::tr(L"带键 v2",L"Keys v2");break;
                case Extension::Invalid:key=ui::tr(L"格式异常",L"Invalid");ink=p.colors.warning;break;
                case Extension::Waiting:key=ui::tr(L"待读取",L"Pending");break;
                default:break;
            }
        }
        if(i%2==0)p.fill({b.x,y,b.w,h},p.tone(0xff172123,0xfff7f9ff));
        p.text(col(0,h),i==5?ui::tr(L"脸部",L"Face"):ui::part(i),size,p.colors.text,Center);
        p.text(col(1,h),name,size-1,p.colors.secondary,Center);
        p.text(col(2,h),i!=5 && m.unit?diffLabel(v,bit):L"—",size,(who.invalid&bit)?p.colors.warning:p.colors.secondary,Center);
        p.text(col(3,h),key,size,ink,Center);
        p.text(col(4,h),m.chain?ui::tr(L"有",L"Yes"):L"—",size,m.chain?p.colors.positive:p.colors.secondary,Center);
        y+=h;
    }
    p.line(b.x,y,b.x+b.w,y,p.colors.divider);
    float gap=std::min(34.f,(b.y+b.h-y)/3);
    p.text({b.x,y,b.w,gap},linkStatus(v),13,p.colors.accent,Center,true);
    const auto* r=v.reading.get();
    std::wstring subtitle=ui::tr(L"带键表示模型含数据",L"Keys indicate model data");
    if(r && r->state==LinkState::Ready){
        unsigned count=0;
        for(auto n:r->keys)count+=n;
        subtitle=!r->preset.empty()?ui::tr(L"组合  ·  ",L"Combo  ·  ")+r->preset:ui::tr(L"已匹配 ",L"Matched ")+std::to_wstring(count)+ui::tr(L" 个形态键",L" shape keys");
    }
    if((v.fileBits&~v.diffBits&~who.invalid&~who.unlisted) && (!r || r->preset.empty()))
        subtitle=ui::tr(L"有预设 · 尚未核验模型匹配",L"Preset found · Model unverified");
    if(face && r && r->keys[5]){
        subtitle=ui::tr(L"脸部 ",L"Face  ")+std::to_wstring(r->keys[5])+ui::tr(L" 键",L" keys")+(r->preset.empty()?L"":L"  ·  "+r->preset);
    }else if(face && keyed(v.extensions[5]) && r && r->state!=LinkState::Absent &&
             r->state!=LinkState::Old && !r->faceSupported)subtitle=ui::tr(L"当前接口未提供脸部通道",L"No face channel in this API");
    p.text({b.x,y+gap,b.w,gap},subtitle,size,p.colors.secondary,Center);
    p.text({b.x,y+2*gap,b.w,gap},ui::tr(L"CTC 表示检测到物理资源",L"CTC indicates a physics resource"),size,p.colors.secondary,Center);
}
