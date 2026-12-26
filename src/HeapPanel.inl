// Included in Surface. Keep the target, theme, language and search controls
// in place. Never route a click on this page to the underlying equipment.
    static constexpr int modes[]{192,0,256,320,384,512,1024};
    bool heapOpen{},heapError{};
    int confirmed{-1};
    ULONGLONG confirmUntil{};
    void setHeapVisible(bool visible){
        if(v.heapVisible==visible)return;
        v.heapVisible=visible;
        heapOpen=heapError=false;confirmed=-1;confirmUntil=0;
        pressed={};v.cursor={};
        positionFilter();repaint();
    }
    Box heapButton() const {
        auto b=embedded?layout.searchBox(v):v.searchBox();
        return {b.x+b.w+7,b.y+(embedded?0:v.extra()),embedded?69.f:88.f,b.h};
    }
    Box heapArea() const {
        auto b=heapButton();
        float y=b.y+b.h+5;
        return {embedded?layout.pad:15.f,y,embedded?layout.left-2*layout.pad:leftW-30,
                (embedded?layout.height:leftH)-y-6};
    }
    Box heapChoice(int i) const {
        auto b=heapArea();
        float h=std::min(60.f,(b.h-105)/2);
        float step=(b.w-15)/4;
        return {b.x+10+i%4*step,b.y+59+(i/4)*h,(i==6?2:1)*step-5,h-4};
    }
    Cursor heapHit(float x,float y) const {
        if(!v.heapVisible || (embedded && !layout.list()))return {};
        if(heapButton().has(x,y))return {Hit::Heap};
        if(heapOpen && heapArea().has(x,y)){
            for(int i=0;i<7;i++)if(heapChoice(i).has(x,y))return {Hit::HeapMode,i};
            return {Hit::HeapMode,-1};
        }
        return {};
    }
    void toggleHeap(){
        if(!v.heapVisible)return;
        heapOpen=!heapOpen;heapError=false;confirmed=-1;
        v.cursor={};SetFocus(panel);repaint();
    }
    void chooseHeap(int i){
        if(!v.heapVisible || !heapOpen || i<0 || i>=7)return;
        if(modes[i]==1024 && (confirmed!=i || GetTickCount64()>=confirmUntil)){
            heapError=false;confirmed=i;confirmUntil=GetTickCount64()+10000;repaint();return;
        }
        confirmed=-1;
        heapError=!worldheap::configure(modes[i]);repaint();
    }
    void paintHeap(Brushwork& p) const {
        if(!v.heapVisible || (embedded && !layout.list()))return;
        auto button=heapButton();
        auto overButton=v.cursor.hit==Hit::Heap;
        auto label=heapOpen?ui::tr(L"‹ 返回",L"‹ Back"):ui::tr(L"上传堆",L"Heap");
        hubButton(p,button,label,overButton,heapOpen,true,embedded?13.5f:16.f);
        if(!heapOpen)return;
        auto info=worldheap::status(english);
        auto b=heapArea();
        p.fill(b,p.colors.page);p.border(b.inset(.6f),p.colors.divider);
        auto line=[&](float top,float h,const std::wstring& s,Ink color,float size=13.f){
            p.text({b.x+11,b.y+top,b.w-22,h},s,size,color);
        };
        float title=b.w*.55f;
        p.heading({b.x+11,b.y+3,title,28},ui::tr(L"DX12 上传缓冲",L"DX12 upload heap"),16,p.colors.accent);
        p.text({b.x+title,b.y+3,b.w-title-11,28},info.owner,12.5f,p.colors.secondary,Right);
        auto active=info.actual?std::to_wstring(info.actual)+L" MiB":ui::tr(L"未确认",L"Pending");
        line(29,24,std::wstring(ui::tr(L"本次  ",L"Active  "))+active+ui::tr(L"     推荐  ",L"     Recommended  ")+
              std::to_wstring(info.recommended)+L" MiB",p.colors.text,14);
        for(int i=0;i<7;i++){
            auto rc=heapChoice(i);
            std::wstring text;
            if(i==0)text=ui::tr(L"原版 192",L"Stock 192");
            else if(i==1)text=ui::tr(L"自动",L"Auto");
            else if(confirmed==i)text=ui::tr(L"确认 1024 MiB",L"Confirm 1024 MiB");
            else text=std::to_wstring(modes[i])+(i==6?ui::tr(L" · 实验",L" · Experimental"):L"");
            hubButton(p,rc,text,v.cursor==Cursor{Hit::HeapMode,i},info.mode==modes[i],true,b.w<400?12.f:14.f);
        }
        auto tail=heapChoice(6);
        float y=tail.y+tail.h-b.y+3;
        line(y,20,heapError?ui::tr(L"设置保存失败",L"Could not save settings"):
                confirmed==6?ui::tr(L"再次点击确认，额外占用 832 MiB",L"Click again to confirm +832 MiB"):
                info.restart?ui::tr(L"已保存，重启游戏后生效",L"Saved. Restart the game to apply"):info.reason,
                heapError||confirmed==6?p.colors.warning:info.restart?p.colors.positive:p.colors.accent);
        line(y+20,20,info.restart?info.reason:ui::tr(L"1024 MiB 需额外占用 832 MiB，须再次确认。",L"1024 MiB needs +832 MiB and confirmation."),p.colors.secondary,12);
        if(b.h-y>80){
            p.line(b.x+11,b.y+y+50,b.x+b.w-11,b.y+y+50,p.colors.divider);
            line(y+54,22,ui::tr(L"与 AVM 共用设置，修改后需重启游戏。",L"Shared with AVM. Changes require a restart."),p.colors.secondary);
        }
        if(b.h-y>128){
            line(y+78,22,ui::tr(L"自动档按可用内存和显卡预算选择，最高 384 MiB。",L"Auto checks RAM and GPU budgets, up to 384 MiB."),p.colors.secondary);
            line(y+101,22,ui::tr(L"核显或余量不足时保留原版，换装仍会分批加载。",L"UMA or low memory keeps stock. Staging stays on."),p.colors.secondary);
        }
        if(b.h-y>250){
            p.heading({b.x+11,b.y+y+148,b.w-22,26},ui::tr(L"如何选择",L"Choosing a mode"),15,p.colors.accent);
            line(y+178,21,ui::tr(L"日常使用可选自动。手动档仍会检查余量。",L"Auto is for everyday use. Manual limits still apply."),p.colors.text);
            line(y+201,21,ui::tr(L"512 和 1024 MiB 只供手动选择，不保证更快。",L"512 and 1024 MiB are manual. Speed gains vary."),p.colors.text);
            line(y+224,21,ui::tr(L"如有卡顿或异常，选择原版 192 后重启。",L"For issues, select Stock 192 and restart."),p.colors.text);
        }
    }
