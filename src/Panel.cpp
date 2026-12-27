#include "PanelService.h"
#include "OptionalStartup.h"
#include "HubWardrobe.h"
#include "WorldUploadHeap/WorldUploadHeap.h"
#include <commctrl.h>
#include <windowsx.h>

namespace wm {
namespace {
using namespace wardrobe;
constexpr int TargetId=101,FilterId=106,LightId=107,DarkId=108,CostumeId=109,LanguageId=110;
constexpr UINT LanguageChanged=WM_APP+82;
constexpr wchar_t family[]=L"Microsoft YaHei UI";
HWND game{};

// Two UI threads may exist, but only one can publish an active surface.
// Each owns its HWNDs and GDI objects. The worker never messages a Hub page.
struct Surface {
    PanelService& service;
    const bool embedded;
    Surface(PanelService& owner,bool isChild):service(owner),embedded(isChild){}
    HWND panel{},combo{},filter{},themes[2]{},costumes{},language{};
    bool english{},managed{};
    uint64_t languageFailure{};
    int selectedCostume{-1};
    Theme theme{Theme::Light};
    int hotTheme{-1};
    uint64_t notedFailure{};
    HFONT normal{};
    HBRUSH fieldBrush{};
    bool shown{},loaded{},loading{},tracking{},drag{},keyboard{},details{},inLayout{};
    float scale=1,rightX=1200,dragY{};
    RECT client{};
    std::shared_ptr<const Contents> data;
    std::shared_ptr<const RosterView> lastSeen;
    std::shared_ptr<const Rules> appearance;
    std::shared_ptr<const Reply> response;
    hub::Keys shortcuts{};
    std::vector<Target> roles;
    View v;
    HubLayout layout;
    Cursor pressed;
    ULONGLONG messageUntil{};
    int wheel{};
    std::wstring query;

    int px(float n) const {return int(std::lround(n*scale));}
    void repaint() {if(panel)InvalidateRect(panel,nullptr,FALSE);}
    void notice(std::wstring text) {
        v.message=std::move(text);messageUntil=GetTickCount64()+2700;repaint();
    }
    void setCursor(Cursor c) {
        if(c!=v.cursor) {v.cursor=c;repaint();}
    }
    void syncLanguage(bool initial=false){
        uint32_t code=embedded?service.hub.language.load():uint32_t(WPH_LANG_NONE);
        bool fromHub=code==WPH_LANG_ZH || code==WPH_LANG_EN;
        bool en=fromHub?code==WPH_LANG_EN:service.localEnglish.get();
        if(!initial && english==en && managed==fromHub)return;
        managed=fromHub;english=en;
        ui::PaintLanguage paintLanguage(en);
        layout.localSwitch=embedded && !managed;
        if(managed && GetFocus()==language)SetFocus(panel);
        ShowWindow(language,managed?SW_HIDE:SW_SHOWNA);
        SetWindowTextW(language,ui::tr(L"English",L"中文"));
        SetWindowTextW(themes[0],ui::tr(L"浅色",L"Light"));
        SetWindowTextW(themes[1],ui::tr(L"深色",L"Dark"));
        SetWindowTextW(panel,ui::tr(PluginDisplayName,hub::EnglishName));
        // Refresh the real strings too (type-to-select, screen readers).
        // No selection commands, rule edits or catalog rescans on a language change.
        auto relabel=[&](HWND w,auto& items,auto title){
            auto selected=SendMessageW(w,CB_GETCURSEL,0,0);
            auto top=SendMessageW(w,CB_GETTOPINDEX,0,0);
            if(SendMessageW(w,CB_GETDROPPEDSTATE,0,0))SendMessageW(w,CB_SHOWDROPDOWN,FALSE,0);
            SendMessageW(w,CB_RESETCONTENT,0,0);
            for(const auto& item:items){
                auto name=ui::label(title(item));
                if(SendMessageW(w,CB_ADDSTRING,0,LPARAM(name.c_str()))<0)throw std::bad_alloc();
            }
            SendMessageW(w,CB_SETCURSEL,selected,0);
            if(top>=0)SendMessageW(w,CB_SETTOPINDEX,top,0);
        };
        bool previous=loading;loading=true;
        if(!initial)relabel(combo,roles,[](auto& role){return role.label;});
        relabel(costumes,handlerCostumes,[](auto& item){return item.title;});
        loading=previous;
        if(initial)return;
        layoutFields();
        RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void changeLanguage(){
        if(service.stopping || managed || (embedded && service.hub.language.load()!=WPH_LANG_NONE))return;
        if(!service.localEnglish.select(!english))return;
        if(service.wake)SetEvent(service.wake);
        if(v.message==L"语言未保存，请重试")v.message.clear();
        syncLanguage();
    }
    void syncTheme(){
        theme=service.theme.get();
        for(int i=0;i<2;i++)
            SendMessageW(themes[i],BM_SETCHECK,(i==1)==(theme==Theme::Classic)?BST_CHECKED:BST_UNCHECKED,0);
        RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void changeTheme(int i){
        if(!service.selectTheme(i?Theme::Classic:Theme::Light))return;
        if(v.message==L"主题未保存，请重选后重试")v.message.clear();
        syncTheme();
    }
    void placeCostumes(){
        if(!costumes || (embedded && layout.width<=0))return;
        bool show=v.target.separate() && (!embedded || layout.list());
        if(!show){
            if(GetFocus()==costumes)SetFocus(panel);
            if(SendMessageW(costumes,CB_GETDROPPEDSTATE,0,0))SendMessageW(costumes,CB_SHOWDROPDOWN,FALSE,0);
            ShowWindow(costumes,SW_HIDE);
            return;
        }
        auto box=(embedded?layout.bar():popupBar()).choices();
        SendMessageW(costumes,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
        SendMessageW(costumes,CB_SETITEMHEIGHT,0,std::max(1,px(embedded?28.f:34.f)));
        SendMessageW(costumes,CB_SETITEMHEIGHT,WPARAM(-1),std::max(1,px(box.h)-6));
        SendMessageW(costumes,CB_SETDROPPEDWIDTH,px(std::max(276.f,box.w)),0);
        SendMessageW(costumes,CB_SETCURSEL,v.target.costume,0);
        MoveWindow(costumes,px(box.x),px(box.y),px(box.w),px(embedded?330.f:425.f),TRUE);
        ShowWindow(costumes,SW_SHOWNA);
        InvalidateRect(costumes,nullptr,FALSE);
    }
    void syncCostume(){
        int index=-1;
        if(v.target.handler() && appearance && appearance->splitHandler) {
            if(selectedCostume<0)selectedCostume=std::max(0,handlerIndex(v.state.body));
            index=selectedCostume;
        }
        if(index!=v.target.costume){
            v.target.costume=index;v.resetFocus();
            placeCostumes();repaint();
        }
    }
    void refreshStatus() {
        if(auto f=service.localEnglish.failed();!managed && f && f!=languageFailure){
            languageFailure=f;notice(L"语言未保存，请重试");
        }
        if(auto f=service.theme.failed();f && f!=notedFailure){
            notedFailure=f;
            notice(L"主题未保存，请重选后重试");
        }
        auto live=hunterViews.load();
        if(!v.target.npc() && live!=lastSeen){
            const auto* old=lastSeen?v.target.current(*lastSeen):nullptr;
            const auto* current=live?v.target.current(*live):nullptr;
            if((current?current->sex:0)!=(old?old->sex:0))fillRows(false);
            lastSeen=live;repaint();
        }
        auto state=v.target.npc()?npcStatus(v.target.key):NpcStatus{};
        if(v.state!=state) {v.state=std::move(state);repaint();}
        Subject active;unsigned count=0,bits=0;
        if(v.target.npc()){
            active=v.chooseInstance(count);
            bits=active.matched;
        }else if(auto* h=live?v.target.current(*live):nullptr){
            active=h->subject;bits=h->matched;active.invalid=h->invalid;active.unlisted=h->unlisted;
        }
        std::array<Extension,6> caps{};
        if(data && active.face.unit)caps[5]=extensionOf(data->catalog.shapes,active.face.path);
        if(data)for(int i=0;i<5;i++)caps[i]=extensionOf(data->catalog.shapes,active.pieces[i].path);
        const unsigned files=data?data->catalog.presetFiles(active):0;
        if(v.subject!=active || v.extensions!=caps || v.diffBits!=bits || v.instances!=count || files!=v.fileBits){
            v.fileBits=files;
            v.subject=std::move(active);v.extensions=caps;v.diffBits=bits;v.instances=count;repaint();
        }
        auto request=service.link.request.load();
        if(v.showLink && v.subject.actor){
            if(!request || *request!=v.subject)
                service.link.request.store(std::make_shared<const Subject>(v.subject));
        }else if(request)service.link.request.store({});
        auto result=service.link.result.load();
        if(!v.showLink || !result || result->subject!=v.subject)result.reset();
        if(result!=v.reading){v.reading=std::move(result);repaint();}
        auto cfg=rules.load();
        if(cfg!=appearance){appearance=std::move(cfg);repaint();}
        syncCostume();
        auto answer=service.last.load();
        if(response!=answer){
            response=std::move(answer);
            if(response && response->key==v.target.key){
                if(!response->notice.empty())notice(response->notice);
                else {
                    v.message.clear();
                    if(response->npcChanged){
                        v.state.matched=0;v.state.applied=false;v.state.hidden={};
                        v.state.text=v.state.body.empty()?L"目标进场后自动应用":L"正在更新外观…";
                    }
                    repaint();
                }
            }
        }
        auto keys=service.hub.current.load();
        if(embedded && keys!=shortcuts){shortcuts=keys;repaint();}
    }
    void fillRows(bool reset){
        if(!data)return;
        if(GetCapture()==panel)ReleaseCapture();
        v.filtering=!query.empty();
        auto live=hunterViews.load();auto* wearer=live?v.target.current(*live):nullptr;
        v.rows=data->catalog.rows(v.target.npc(),v.male,v.tab,query,&data->singles,wearer?wearer->sex:0);
        v.first=reset?0:std::clamp(v.first,0,v.maxFirst());
        v.cursor={};keyboard=false;wheel=0;repaint();
    }
    void positionFilter(){
        if(!filter || (embedded && layout.width<=0))return;
        placeCostumes();
        bool visible=!embedded || layout.list();
        if(!visible && GetFocus()==filter)SetFocus(panel);
        ShowWindow(filter,visible?SW_SHOWNA:SW_HIDE);
        if(!visible)return;
        auto b=embedded?layout.searchBox(v):v.searchBox();
        if(!embedded)b.y+=v.extra();
        float inset=embedded?29.f:36.f;
        float h=embedded?std::min(b.h-3,22.f):25.f;
        MoveWindow(filter,px(b.x+inset),px(b.y+(b.h-h)*.5f+1),px(b.w-inset*2),px(h),TRUE);
    }
    void selectTarget(int index,bool stay=false){
        if(index<0 || index>=int(roles.size()))return;
        auto role=roles[index];
        bool change=role.key!=v.target.key;
        float old=v.height();
        if(change && GetCapture()==panel)ReleaseCapture();
        bool resizeBar=role.handler()!=v.target.handler();
        if(!change)role.costume=v.target.costume;
        else selectedCostume=-1;
        if(change){v.resetFocus();v.showLink=false;}
        v.target=std::move(role);
        if(resizeBar){
            if(embedded)resize();
            else v.pageSize=visibleRows-(v.target.handler()?1:0);
        }
        if(!embedded && old!=v.height() && shown)locate(true);
        refreshStatus();
        if(change){
            if(!v.target.npc() && v.tab==Tab::Singles)v.tab=Tab::All;
            if(v.target.npc()){
                auto cfg=rules.load();
                auto outfit=v.target.effective(*cfg,v.state);
                if(outfit && outfit->base.starts_with("set:"))v.male=outfit->base[4]=='m';
            }
            v.message.clear();
        }
        positionFilter();
        if(change || !stay)fillRows(change);
        else repaint();
        InvalidateRect(combo,nullptr,FALSE);
    }
    void refreshList(bool force=false) {
        auto current=service.contents.load();
        if(!current || (!force && current==data))return;
        bool rowsChanged=force || !data || !current->sameRows(*data);
        data=std::move(current);
        if(force || roles!=data->roles){
            roles=data->roles;
            if(v.target.personal() && std::none_of(roles.begin(),roles.end(),[&](auto& t){return t.key==v.target.key;})){
                auto prior=v.target;prior.live=false;prior.label=seatName(prior.seat)+L"猎人 · 已离场";
                roles.insert(roles.begin()+std::min<size_t>(2,roles.size()),prior);
            }
            loading=true;
            SendMessageW(combo,WM_SETREDRAW,FALSE,0);SendMessageW(combo,CB_RESETCONTENT,0,0);
            int index=0;
            for(int i=0;i<int(roles.size());i++){
                if(roles[i].key==v.target.key)index=i;
                auto label=english?ui::englishLabel(roles[i].label):roles[i].label;
                SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendMessageW(combo,CB_SETCURSEL,index,0);
            SendMessageW(combo,WM_SETREDRAW,TRUE,0);
            loading=false;
            selectTarget(index,true);
        }
        if(rowsChanged)fillRows(false);
    }
    void apply(Action act,int i=-1,const Row* row=nullptr) {
        refreshStatus();
        Request request{v.target,act,i,std::nullopt,v.state};
        if(row)request.row=*row;
        if(!service.send(std::move(request)))notice(L"操作过快，请稍后再试");
        else {v.message.clear();repaint();}
    }
    #include "HeapPanel.inl"
    void deactivate(){
        heapOpen=heapError=false;confirmed=-1;
        if(shown)service.link.request.store({});
        if(GetCapture()==panel)ReleaseCapture();
        if(combo && IsWindow(combo))SendMessageW(combo,CB_SHOWDROPDOWN,FALSE,0);
        if(costumes && IsWindow(costumes))SendMessageW(costumes,CB_SHOWDROPDOWN,FALSE,0);
        if(shown)panelShown=false;
        shown=false;pressed={};drag=false;tracking=false;keyboard=false;v.cursor={};
    }
    void activate(){
        shown=true;panelShown=true;rescanHunters=true;service.refresh();
        setHeapVisible(worldheap::dx12Active());
        refreshList();refreshStatus();repaint();
    }
    void hide(){
        if(embedded)return;
        bool owned=GetForegroundWindow()==panel;
        deactivate();
        ShowWindow(panel,SW_HIDE);
        if(owned && IsWindow(game) && !IsIconic(game))SetForegroundWindow(game);
    }
    void switchPane(bool right){
        if(!embedded || layout.split)return;
        if(right){heapOpen=false;confirmed=-1;}
        details=right;layout.details=right;
        v.cursor={};pressed={};keyboard=false;wheel=0;positionFilter();repaint();
    }
    void click(Cursor c) {
        switch(c.hit) {
        case Hit::LocalFace:apply(Action::LocalFace);break;
        case Hit::Link:v.showLink=!v.showLink;refreshStatus();repaint();break;
        case Hit::NextInstance:if(v.instances){v.nextInstance();refreshStatus();repaint();}break;
        case Hit::HandlerMode:
            if(v.target.handler() && v.target.separate()!=bool(c.at))
                apply(c.at?Action::Separate:Action::Unified);
            break;
        case Hit::Switch:switchPane(!details);break;
        case Hit::Heap:toggleHeap();break;
        case Hit::HeapMode:chooseHeap(c.at);break;
        case Hit::Close:hide();break;
        case Hit::Category:v.tab=Tab(c.at);service.refresh();fillRows(true);break;
        case Hit::Gender:if(v.tab!=Tab::Singles) {v.male=c.at!=0;fillRows(true);}break;
        case Hit::Search:SetFocus(filter);break;
        case Hit::Clear:SetWindowTextW(filter,L"");SetFocus(filter);break;
        case Hit::Source:
            if(c.at>=0 && c.at<v.count()) apply(Action::Equip,c.slot,&v.rows[c.at]);
            break;
        case Hit::Slot:apply(Action::RestoreSlot,c.at);break;
        case Hit::ResetSet:apply(Action::RestoreSet);break;
        case Hit::Reset:apply(Action::Follow);break;
        case Hit::Native:apply(Action::Native,c.at);break;
        case Hit::Inherit:apply(Action::Inherit,c.at);break;
        case Hit::Copy:apply(Action::Copy,c.at);break;
        default:break;
        }
    }
    void scroll(int n) {
        v.first=std::clamp(v.first+n,0,v.maxFirst());
        v.message.clear();keyboard=false;v.cursor={};repaint();
    }

    Cursor hit(float x,float y) const {
        auto c=heapHit(x,y);
        if(c.hit!=Hit::None)return c;
        c=embedded?layout.hit(v,x,y):v.hit(x,y,rightX);
        if(heapOpen && (!embedded || layout.list()) && x<(embedded?layout.left:leftW) && y>=heapButton().y+heapButton().h)return {};
        return c;
    }
    Box thumb() const {return embedded?layout.knob(v):v.thumb();}
    void hover(float x,float y) {
        if(drag) {
            float range=(embedded?layout.gh:gridH-v.extra())-thumb().h;
            float start=embedded?layout.gy:gridY+v.extra();
            if(range>0)scroll(int(std::lround((y-start-dragY)*v.maxFirst()/range))-v.first);
        }else{
            keyboard=false;setCursor(hit(x,y));
        }
    }
    void navigation(WPARAM key) {
        if(!v.count()) return;
        Cursor c=v.cursor.hit==Hit::Source?v.cursor:Cursor{Hit::Source,v.first,-1};
        int slot=c.slot;
        int at=c.at;
        if(key==VK_UP) at--;
        else if(key==VK_DOWN) at++;
        else if(key==VK_LEFT) slot--;
        else if(key==VK_RIGHT) slot++;
        else if(key==VK_HOME) at=0;
        else if(key==VK_END) at=v.count()-1;
        c.at=std::clamp(at,0,v.count()-1);
        c.slot=v.rows[c.at].suit?std::clamp(slot,-1,4):-1;
        v.first=std::clamp(v.first,c.at-v.pageSize+1,c.at);
        v.first=std::min(v.first,v.maxFirst());
        keyboard=true;
        setCursor(c);
    }
    // Buffer only the window client or the two popup rectangles.
    template<typename Painter>
    void buffered(HDC dst,int x,int width,int height,Painter draw) {
        if(width<=0 || height<=0) return;
        HDC dc=CreateCompatibleDC(dst);
        if(!dc) return;
        auto bitmap=CreateCompatibleBitmap(dst,width,height);
        if(bitmap) {
            auto old=SelectObject(dc,bitmap);
            {
                art::Graphics g(dc);Brushwork p(g,theme);
                if(p.light)g.Clear(art::Color(p.colors.input));
                g.ScaleTransform(scale,scale);draw(p);
            }
            BitBlt(dst,x,0,width,height,dc,0,0,SRCCOPY);
            SelectObject(dc,old);DeleteObject(bitmap);
        }
        DeleteDC(dc);
    }

    void paint(HDC dc) {
        ui::PaintLanguage paintLanguage(english);
        auto cfg=rules.load();if(!cfg)return;
        Wearing worn(v.target,v.state,*cfg);
        if(embedded){
            if(!client.right || !client.bottom)return;
            buffered(dc,0,client.right,client.bottom,[&](auto& p){paintPage(p,layout,v,worn,shortcuts);paintHeap(p);});
        }else{
            buffered(dc,0,px(leftW),px(leftH),[&](auto& p){paintLeft(p,v,worn);paintHeap(p);});
            buffered(dc,px(rightX),px(rightW),px(v.height()),[&](auto& p){paintRight(p,v,worn);});
        }
    }
    void layoutFields(){
        if(!combo || !filter || inLayout || (embedded && layout.width<=0))return;
        inLayout=true;
        auto b=embedded?layout.selector():popupSelector();
        auto old=normal;
        normal=CreateFontW(-std::max(1,px(embedded?14.f:16.f)),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,family);
        SendMessageW(filter,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
        SendMessageW(combo,WM_SETFONT,reinterpret_cast<WPARAM>(normal),TRUE);
        if(old)DeleteObject(old);
        SendMessageW(combo,CB_SETITEMHEIGHT,0,std::max(1,px(embedded?29.f:34.f)));
        SendMessageW(combo,CB_SETITEMHEIGHT,WPARAM(-1),std::max(1,px(b.h)-6));
        SendMessageW(combo,CB_SETDROPPEDWIDTH,px(embedded?std::max(b.w,376.f):targetBox.w),0);
        MoveWindow(combo,px(b.x),px(b.y),px(b.w),px(embedded?376.f:473.f),TRUE);
        for(int i=0;i<2;i++){
            auto cell=embedded?layout.themeBox(i):popupTheme(i);
            MoveWindow(themes[i],px(cell.x),px(cell.y),px(cell.w),px(cell.h),TRUE);
        }
        if(!managed){
            auto cell=embedded?layout.languageBox():popupLanguage;
            MoveWindow(language,px(cell.x),px(cell.y),px(cell.w),px(cell.h),TRUE);
        }
        positionFilter();
        inLayout=false;
    }
    void resize(){
        if(!embedded || !panel || inLayout)return;
        RECT area{};
        if(!GetClientRect(panel,&area) || area.right<12 || area.bottom<12)return;
        if(GetCapture()==panel)ReleaseCapture();
        client=area;layout.resize(client.right,client.bottom,GetDpiForWindow(panel),details,v.target.handler());
        scale=layout.scale;rightX=layout.right;
        v.pageSize=layout.count;v.first=std::clamp(v.first,0,v.maxFirst());
        if(v.cursor.hit==Hit::Source && keyboard)
            v.first=std::clamp(v.first,std::max(0,v.cursor.at-v.pageSize+1),std::min(v.maxFirst(),v.cursor.at));
        else v.cursor={};
        layoutFields();repaint();
    }
    bool locate(bool force) {
        if(embedded)return false;
        if(!IsWindow(game) || IsIconic(game)) return false;
        RECT r{};
        if(!GetClientRect(game,&r) || r.right<320 || r.bottom<240) return false;
        POINT origin{};
        if(!ClientToScreen(game,&origin)) return false;
        OffsetRect(&r,origin.x,origin.y);
        if(!force && EqualRect(&client,&r)) return true;
        client=r;
        float w=float(r.right-r.left),h=float(r.bottom-r.top);
        scale=std::min(w/1460.f,h/974.f);
        int margin=px(59);
        int left=r.left+margin,top=r.top+int((h-px(leftH))*.47f);
        int width=int(w)-2*margin;
        rightX=(width-px(rightW))/scale;
        SetWindowPos(panel,nullptr,left,top,width,px(leftH),SWP_NOZORDER|SWP_NOACTIVATE);
        // Keep the actual character and game world visible between the panels.
        auto region=CreateRectRgn(0,0,px(leftW),px(leftH));
        auto side=CreateRectRgn(px(rightX),0,width,px(v.height()));
        CombineRgn(region,region,side,RGN_OR);
        DeleteObject(side);
        if(!SetWindowRgn(panel,region,TRUE)) {DeleteObject(region);return false;}
        layoutFields();
        return true;
    }
    void toggle(){
        if(embedded)return;
        if(shown){hide();return;}
        if(!locate(true))return;
        activate();
        ShowWindow(panel,SW_SHOW);
        SetForegroundWindow(panel);SetFocus(panel);repaint();
    }
    bool keydown(HWND from,WPARAM key,LPARAM flags){
        if(!shown || SendMessageW(combo,CB_GETDROPPEDSTATE,0,0) ||
            SendMessageW(costumes,CB_GETDROPPEDSTATE,0,0))return false;
        bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
        if(ctrl && key=='U' && v.heapVisible){
            if(!(flags&(1UL<<30))){switchPane(false);toggleHeap();}return true;
        }
        if(heapOpen && (!embedded || layout.list()) && from==panel && !ctrl){
            if(key==VK_ESCAPE){toggleHeap();return true;}
            if(key>=VK_LEFT && key<=VK_DOWN){
                int at=v.cursor.hit==Hit::HeapMode && v.cursor.at>=0?v.cursor.at:0;
                int next=key==VK_LEFT?(at+6)%7:key==VK_RIGHT?(at+1)%7:
                         at>=4?at-4:std::min(6,at+4);
                if(next!=confirmed)confirmed=-1;
                setCursor({Hit::HeapMode,next});return true;
            }
            if(key==VK_SPACE || key==VK_RETURN){
                if(!(flags&(1UL<<30)) && v.cursor.hit==Hit::HeapMode)chooseHeap(v.cursor.at);
                return true;
            }
            if(key==VK_HOME || key==VK_END || key=='F')return true;
        }
        if(embedded && (key==VK_ESCAPE || (!ctrl && shortcuts.owns(int(key)) && from!=filter)))return false;
        if(key==VK_ESCAPE){
            if(from==filter)SetFocus(panel);else hide();
            return true;
        }
        if(ctrl && v.target.handler() && (key=='1'||key=='2')){
            if(!(flags&(1UL<<30))) click({Hit::HandlerMode,int(key-'1')});
            return true;
        }
        if(key==VK_TAB){
            bool reverse=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            bool list=!embedded || layout.list();
            HWND selected=themes[theme==Theme::Classic?1:0];
            if(!managed){
                if(!reverse && from==combo){SetFocus(language);return true;}
                if(reverse && from==selected){SetFocus(language);return true;}
                if(from==language){SetFocus(reverse?combo:selected);return true;}
            }
            if(list && v.target.separate()){
                if(from==costumes){SetFocus(reverse?selected:filter);return true;}
                if((reverse && from==filter) || (!reverse && from==selected)){SetFocus(costumes);return true;}
            }
            if(reverse)SetFocus(from==combo?panel:from==panel && list?filter:from==panel || from==filter?selected:combo);
            else SetFocus(from==panel?combo:from==combo?selected:from!=filter && list?filter:panel);
            return true;
        }
        if(key=='F' && ctrl){
            switchPane(false);
            SetFocus(filter);SendMessageW(filter,EM_SETSEL,0,-1);return true;
        }
        if(from==language && !ctrl && (key==VK_RETURN || key==VK_SPACE)){
            if(!(flags&(1UL<<30)))changeLanguage();
            return true;
        }
        if(from==themes[0] || from==themes[1]){
            if(!ctrl && (key==VK_LEFT || key==VK_RIGHT || key==VK_UP || key==VK_DOWN)){
                int i=(key==VK_RIGHT || key==VK_DOWN)?1:0;
                SetFocus(themes[i]);changeTheme(i);return true;
            }
            if(!ctrl && (key==VK_RETURN || key==VK_SPACE)){
                if(!(flags&(1UL<<30)))changeTheme(from==themes[1]?1:0);
                return true;
            }
            return false;
        }
        if(heapOpen && from==filter && (key==VK_RETURN || key==VK_DOWN)){SetFocus(panel);return true;}
        if(from==filter && (key==VK_RETURN || key==VK_DOWN)){
            SetFocus(panel);navigation(VK_HOME);return true;
        }
        if(from!=panel || ctrl || (embedded && !layout.list()))return false;
        if((key>=VK_LEFT && key<=VK_DOWN) || key==VK_HOME || key==VK_END){navigation(key);return true;}
        if(key=='F' || key==VK_RETURN || key==VK_SPACE){
            if(!(flags&(1UL<<30)))click(v.cursor);
            return true;
        }
        return false;
    }
    Target selectedEntry(int i) const {
        Target t;
        if(i>=0 && i<handlerCount)t.label=handlerCostumes[i].title;
        return t;
    }
    void drawField(HWND w,bool target,HDC dc){
        RECT rc{};GetClientRect(w,&rc);
        buffered(dc,0,rc.right,rc.bottom,[&](auto& p){
            if(target) {
                auto entry=w==costumes?selectedEntry(v.target.costume):v.target;
                if(embedded)hubTarget(p,rc.right/scale,rc.bottom/scale,entry,GetFocus()==w);
                else paintTarget(p,rc.right/scale,rc.bottom/scale,entry,GetFocus()==w);
            }else{
                Box b{0,0,rc.right/scale,rc.bottom/scale};
                p.fill(b.inset(-1),p.colors.input);
                p.text(b,embedded && b.w<156?ui::tr(L"搜索套装 / pl",L"Search / pl"):ui::tr(L"搜索套装名或 pl 编号",L"Search by set or pl ID"),embedded?13.4f:16.f,p.colors.hint);
            }
        });
    }
    LRESULT fieldEvent(HWND w,UINT m,WPARAM wp,LPARAM lp,UINT_PTR id){
        ui::PaintLanguage paintLanguage(english);
        bool target=id==TargetId || id==CostumeId;
        bool button=id==LightId || id==DarkId || id==LanguageId;
        if(button){
            int i=id==LightId?0:id==DarkId?1:2;
            if(m==WM_ERASEBKGND)return 1;
            if(m==WM_PAINT || m==WM_PRINTCLIENT){
                RECT rc{};GetClientRect(w,&rc);
                PAINTSTRUCT ps{};
                HDC dc=m==WM_PAINT?BeginPaint(w,&ps):reinterpret_cast<HDC>(wp);
                buffered(dc,0,rc.right,rc.bottom,[&](auto& p){
                    if(id==LanguageId){
                        p.languageButton(rc.right/scale,rc.bottom/scale,hotTheme==i,GetFocus()==w,
                                         (SendMessageW(w,BM_GETSTATE,0,0)&BST_PUSHED)!=0);
                        return;
                    }
                    auto option=i?Theme::Classic:Theme::Light;
                    p.themeButton(rc.right/scale,rc.bottom/scale,option,theme==option,hotTheme==i,GetFocus()==w);
                });
                if(m==WM_PAINT)EndPaint(w,&ps);
                return 0;
            }
            if(m==WM_MOUSEMOVE && hotTheme!=i){
                TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,w,0};
                if(TrackMouseEvent(&leave)){hotTheme=i;InvalidateRect(w,nullptr,FALSE);}
            }
            if(m==WM_MOUSELEAVE && hotTheme==i){hotTheme=-1;InvalidateRect(w,nullptr,FALSE);}
            if(m==WM_GETDLGCODE)return (id==LanguageId?DLGC_BUTTON:DLGC_RADIOBUTTON)|DLGC_WANTARROWS|DLGC_WANTTAB|DLGC_WANTMESSAGE;
            if((m==WM_KEYUP || m==WM_CHAR) && (wp==VK_SPACE || wp==VK_RETURN))return 0;
            if(m==WM_SETFOCUS || m==WM_KILLFOCUS || m==BM_SETSTATE || m==BM_SETCHECK){
                auto result=DefSubclassProc(w,m,wp,lp);
                InvalidateRect(w,nullptr,FALSE);
                return result;
            }
        }
        if(m==WM_PAINT || m==WM_PRINTCLIENT){
            if(target || (GetWindowTextLengthW(w)==0 && GetFocus()!=w)){
                if(m==WM_PRINTCLIENT)drawField(w,target,reinterpret_cast<HDC>(wp));
                else{
                    PAINTSTRUCT ps{};auto dc=BeginPaint(w,&ps);
                    drawField(w,target,dc);EndPaint(w,&ps);
                }
                return 0;
            }
        }
        if(m==WM_SETFOCUS || m==WM_KILLFOCUS)InvalidateRect(w,nullptr,FALSE);
        if(m==WM_MOUSEMOVE && !keyboard)setCursor({});
        if(m==WM_MOUSEWHEEL && (!target || !SendMessageW(w,CB_GETDROPPEDSTATE,0,0)))
            return SendMessageW(panel,m,wp,lp);
        if(m==WM_GETDLGCODE && (wp==VK_TAB || wp==VK_RETURN || wp==VK_DOWN || wp=='F'))
            return DefSubclassProc(w,m,wp,lp)|DLGC_WANTMESSAGE;
        if(m==WM_KEYDOWN && keydown(w,wp,lp))return 0;
        if(m==WM_CHAR && (wp==VK_TAB || wp==6 || (!target && wp==VK_RETURN)))return 0;
        if(m==WM_NCDESTROY)RemoveWindowSubclass(w,fieldProc,id);
        return DefSubclassProc(w,m,wp,lp);
    }
    static LRESULT CALLBACK fieldProc(HWND w,UINT m,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ptr) noexcept {
        auto self=reinterpret_cast<Surface*>(ptr);
        try {return self->fieldEvent(w,m,wp,lp,id);}
        catch(...){self->fail();return 0;}
    }
    void drawItem(const DRAWITEMSTRUCT& item) {
        ui::PaintLanguage paintLanguage(english);
        bool dress=item.CtlID==CostumeId;
        if(dress?item.itemID>=handlerCount:item.CtlID!=TargetId || item.itemID>=roles.size())return;
        RECT r=item.rcItem;
        auto entry=dress?selectedEntry(int(item.itemID)):roles[item.itemID];
        bool selected=(item.itemState&ODS_SELECTED)!=0,edit=(item.itemState&ODS_COMBOBOXEDIT)!=0;
        art::Graphics g(item.hDC);Brushwork p(g,theme);
        g.TranslateTransform(float(r.left),float(r.top));g.ScaleTransform(scale,scale);
        float w=(r.right-r.left)/scale,h=(r.bottom-r.top)/scale;
        if(dress && !edit){
            auto cfg=rules.load();
            auto path=handlerCostumes[item.itemID].body;
            bool own=cfg && cfg->handlerOutfits.contains(path),current=v.state.body==path;
            auto ink=selected?p.tone(p.colors.positive,white):p.colors.text;
            p.fill({0,0,w,h},selected?p.tone(0xff324e37,blue):p.colors.input);
            p.text({10,0,w-92,h},ui::label(entry.label),embedded?13.6f:16.f,ink);
            std::wstring note=current?ui::tr(L"当前  ",L"Now  "):L"";
            if(own)note+=cfg->handlerOutfits.at(path).base=="-"?ui::tr(L"原装",L"Stock"):ui::tr(L"单设",L"Set");
            p.text({w-85,0,75,h},note,embedded?12.2f:14.f,selected?ink:p.colors.accent,Right);
            return;
        }
        if(edit && embedded) {hubTarget(p,w,h,entry,GetFocus()==item.hwndItem);return;}
        if(edit) {paintTarget(p,w,h,entry,GetFocus()==item.hwndItem);return;}
        p.fill({0,0,w,h},selected?p.tone(0xff324e37,blue):p.colors.input);
        p.text({12,0,w-72,h},ui::label(entry.label),embedded?14.2f:16.5f,selected?p.tone(p.colors.positive,white):p.colors.text);
        if(entry.live) p.text({w-62,0,47,h},ui::tr(L"在场",L"Here"),embedded?12.6f:14.f,selected && p.light?white:p.colors.accent,Right);
    }

    bool createControls(){
        fieldBrush=CreateSolidBrush(RGB(17,24,27));
        if(!fieldBrush)return false;
        auto child=[this](int id,LPCWSTR name,DWORD style)->HWND{
            auto w=CreateWindowExW(0,name,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,0,0,10,10,panel,
                reinterpret_cast<HMENU>(INT_PTR(id)),module,nullptr);
            if(!w || !SetWindowSubclass(w,fieldProc,id,reinterpret_cast<DWORD_PTR>(this)))return nullptr;
            return w;
        };
        combo=child(TargetId,L"COMBOBOX",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL);
        costumes=child(CostumeId,L"COMBOBOX",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL);
        if(!costumes)return false;
        ShowWindow(costumes,SW_HIDE);
        language=child(LanguageId,L"BUTTON",BS_PUSHBUTTON|BS_NOTIFY);
        if(!language)return false;
        filter=child(FilterId,L"EDIT",ES_AUTOHSCROLL);
        for(int i=0;i<2;i++){
            themes[i]=child(i?DarkId:LightId,L"BUTTON",BS_RADIOBUTTON|BS_PUSHLIKE|BS_NOTIFY);
            if(!themes[i])return false;
        }
        if(!combo || !filter)return false;
        syncLanguage(true);syncTheme();
        auto state=service.resume();
        v={};v.target=state.target;v.male=state.male;v.tab=state.tab;v.first=state.first;
        details=state.details;query=std::move(state.query);
        loading=true;
        SendMessageW(filter,EM_SETLIMITTEXT,160,0);
        SetWindowTextW(filter,query.c_str());
        loading=false;response=service.last.load();shortcuts=service.hub.current.load();
        // A fresh child starts at 1x1. Do not trim a remembered last page to
        // the standalone nine-row limit before the Hub delivers its first size.
        selectedCostume=v.target.separate()?v.target.costume:-1;
        v.pageSize=embedded?1:visibleRows-(v.target.handler()?1:0);
        refreshList(true);
        resize();
        if(!SetTimer(panel,1,embedded?85:140,nullptr))return false;
        loaded=true;
        return true;
    }
    bool create(HWND parent){
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=module;
        wc.lpszClassName=embedded?hub::PageClass:hub::PopupClass;
        wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc)){
            if(GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
            WNDCLASSW current{};
            if(!GetClassInfoW(module,wc.lpszClassName,&current) || current.lpfnWndProc!=proc)return false;
        }
        DWORD ex=embedded?WS_EX_CONTROLPARENT:WS_EX_TOOLWINDOW;
        DWORD style=(embedded?WS_CHILD|WS_TABSTOP|WS_CLIPSIBLINGS:WS_POPUP)|WS_CLIPCHILDREN;
        auto hwnd=CreateWindowExW(ex,wc.lpszClassName,embedded?PluginDisplayName:L"World Makeover Project",
            style,0,0,1,1,parent,nullptr,module,this);
        return hwnd && hwnd==panel && loaded;
    }
    void detach(){
        KillTimer(panel,1);
        deactivate();
        if(loaded)service.suspend({std::move(v.target),v.tab,v.first,v.male,details,std::move(query)});
        loaded=false;
        if(normal){DeleteObject(normal);normal=nullptr;}
        if(fieldBrush){DeleteObject(fieldBrush);fieldBrush=nullptr;}
        combo=nullptr;costumes=nullptr;selectedCostume=-1;filter=nullptr;panel=nullptr;
        language=nullptr;languageFailure=0;managed=english=false;
        themes[0]=themes[1]=nullptr;hotTheme=-1;notedFailure=0;
        response.reset();data.reset();lastSeen.reset();appearance.reset();
        roles.clear();v={};layout={};wheel=0;scale=1;client={};
        if(embedded)service.hub.pageLive=false;
    }
    void fail() noexcept {
        if(embedded){service.hub.retiring=true;if(service.wake)SetEvent(service.wake);}
    }
    void tick(){
        if(!loaded)return;
        if(embedded){
            bool visible=IsWindowVisible(panel) && !IsIconic(GetAncestor(panel,GA_ROOT));
            if(!visible){if(shown)deactivate();return;}
            if(!shown)activate();
        }else{
            if(!shown)return;
            if(!locate(false)){hide();return;}
        }
        if(!SendMessageW(combo,CB_GETDROPPEDSTATE,0,0) &&
           !SendMessageW(costumes,CB_GETDROPPEDSTATE,0,0) && GetCapture()!=panel)refreshList();
        refreshStatus();
        setHeapVisible(worldheap::dx12Active());
        if(heapOpen){
            if(confirmed>=0 && GetTickCount64()>=confirmUntil)confirmed=-1;
            repaint();
        }
        if(!v.message.empty() && GetTickCount64()>=messageUntil){v.message.clear();repaint();}
    }
    LRESULT event(HWND w,UINT m,WPARAM wp,LPARAM lp) {
        auto x=[&](){return GET_X_LPARAM(lp)/scale;};
        auto y=[&](){return GET_Y_LPARAM(lp)/scale;};
        switch(m){
        case WM_CREATE:return createControls()?0:-1;
        case WM_NCDESTROY:
            SetWindowLongPtrW(w,GWLP_USERDATA,0);detach();break;
        case WM_SIZE:case WM_DPICHANGED_AFTERPARENT:resize();return 0;
        case WM_SHOWWINDOW:
            if(embedded && loaded){
                if(!wp)deactivate();
                else if(!shown)activate();
            }
            break;
        case LanguageChanged:if(loaded)syncLanguage();return 0;
        case WM_TIMER:if(wp==1){if(loaded && embedded)syncLanguage();tick();}return 0;
        case WM_CLOSE:hide();return 0;
        case WM_GETDLGCODE:
            return DLGC_WANTARROWS|DLGC_WANTCHARS|DLGC_WANTTAB|DLGC_WANTMESSAGE;
        case WM_KEYDOWN:if(keydown(w,wp,lp))return 0;break;
        case WM_CHAR:return 0;
        case WM_MEASUREITEM:reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=px(34);return TRUE;
        case WM_DRAWITEM:drawItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));return TRUE;
        case WM_COMMAND: {
            int id=LOWORD(wp),event=HIWORD(wp);
            if(loading || !loaded) return 0;
            if(id==LanguageId && event==BN_CLICKED && HWND(lp)==language)changeLanguage();
            if((id==LightId || id==DarkId) && event==BN_CLICKED && HWND(lp)==themes[id-LightId])
                changeTheme(id-LightId);
            if(id==CostumeId && event==CBN_SELCHANGE && v.target.separate()){
                auto index=int(SendMessageW(costumes,CB_GETCURSEL,0,0));
                if(index>=0 && index<handlerCount){
                    selectedCostume=index;v.target.costume=index;v.resetFocus();refreshStatus();
                    v.cursor={};v.message.clear();keyboard=false;
                    InvalidateRect(costumes,nullptr,FALSE);repaint();
                }
            }
            if(id==CostumeId && event==CBN_CLOSEUP){SetFocus(panel);InvalidateRect(costumes,nullptr,FALSE);}
            if(id==TargetId && event==CBN_SELCHANGE) selectTarget(int(SendMessageW(combo,CB_GETCURSEL,0,0)));
            if(id==TargetId && event==CBN_CLOSEUP) {SetFocus(panel);InvalidateRect(combo,nullptr,FALSE);}
            if(id==FilterId && event==EN_CHANGE) {
                wchar_t buf[161]{};GetWindowTextW(filter,buf,161);query=buf;fillRows(true);
            }
            return 0;
        }
        case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN: {
            HDC dc=reinterpret_cast<HDC>(wp);
            if(theme==Theme::Light){
                SetBkColor(dc,RGB(255,255,255));SetTextColor(dc,RGB(11,19,33));
                return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
            }
            SetBkColor(dc,RGB(17,24,27));SetTextColor(dc,RGB(238,233,217));
            return reinterpret_cast<LRESULT>(fieldBrush);
        }
        case WM_LBUTTONDOWN: {
            if(!shown && embedded && IsWindowVisible(w))activate();
            SetFocus(panel);
            auto c=hit(x(),y());
            if(c.hit==Hit::Track && !thumb().has(x(),y())) {
                scroll(y()<thumb().y?-v.pageSize:v.pageSize);return 0;
            }
            pressed=c;setCursor(c);
            if(c.hit==Hit::Track) {drag=true;dragY=y()-thumb().y;}
            if(pressed.hit!=Hit::None) SetCapture(w);
            return 0;
        }
        case WM_LBUTTONUP: {
            auto c=hit(x(),y());
            bool activate=GetCapture()==w && !drag && pressed==c;
            if(GetCapture()==w) ReleaseCapture();
            if(activate) click(c);
            return 0;
        }
        case WM_CAPTURECHANGED:drag=false;pressed={};return 0;
        case WM_MOUSEWHEEL: {
            if(heapOpen || (embedded && !layout.list()))return 0;
            wheel+=GET_WHEEL_DELTA_WPARAM(wp);
            if(int lines=wheel/WHEEL_DELTA) {scroll(-3*lines);wheel%=WHEEL_DELTA;}
            POINT pt{};GetCursorPos(&pt);ScreenToClient(w,&pt);
            hover(pt.x/scale,pt.y/scale); return 0;
        }
        case WM_MOUSEMOVE: {
            if(!tracking) {
                TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,w,0};
                tracking=TrackMouseEvent(&event)!=FALSE;
            }
            hover(x(),y());return 0;
        }
        case WM_MOUSELEAVE:tracking=false;if(!drag && !keyboard) setCursor({});return 0;

        case WM_ERASEBKGND:return 1;
        case WM_PRINTCLIENT:paint(reinterpret_cast<HDC>(wp));return 0;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(panel,&ps);
            try{paint(dc);}catch(...){EndPaint(panel,&ps);throw;}
            EndPaint(panel,&ps);return 0;
        }
        }
        return DefWindowProcW(w,m,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp) noexcept {
        auto self=reinterpret_cast<Surface*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(m==WM_NCCREATE){
            self=static_cast<Surface*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->panel=w;
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(!self)return DefWindowProcW(w,m,wp,lp);
        try{return self->event(w,m,wp,lp);}
        catch(...){self->fail();return m==WM_CREATE?-1:0;}
    }
};

void WINAPI hostLanguageChanged(WphHandle,uint32_t code,HWND page,void* context) noexcept {
    if(!context || (code!=WPH_LANG_ZH && code!=WPH_LANG_EN))return;
    auto& surface=*static_cast<Surface*>(context);
    if(!surface.embedded || surface.service.hub.retiring)return;
    surface.service.hub.language=code;
    if(page && surface.panel==page)PostMessageW(page,LanguageChanged,0,0);
}
HWND WINAPI createPage(HWND parent,void* context) noexcept {
    if(!parent || !context || !IsWindow(parent) ||
       GetWindowThreadProcessId(parent,nullptr)!=GetCurrentThreadId())return nullptr;
    auto& ui=*static_cast<Surface*>(context);
    auto& host=ui.service;
    if(host.stopping || host.hub.retiring || host.hub.pageLive.exchange(true))return nullptr;
    try {
        if(ui.create(parent))return ui.panel;
    }catch(...){}
    host.hub.pageLive=false;
    ui.fail();
    return nullptr;
}
BOOL CALLBACK findGame(HWND w,LPARAM) {
    DWORD pid{};GetWindowThreadProcessId(w,&pid);
    if(pid!=GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w,GW_OWNER))return TRUE;
    wchar_t title[160]{};GetWindowTextW(w,title,160);
    if(wcsstr(title,L"MONSTER HUNTER: WORLD")){game=w;return FALSE;}
    return TRUE;
}

struct Panels {
    PanelService service;
    Surface hosted{service,true};
    Surface popup{service,false};
    bool hotkey{},announced{};
    ULONGLONG flushAt{},tryKeyAt{};
    void monitorKey(ULONGLONG now) {
        auto fg=GetForegroundWindow();
        bool wanted=!service.hub.active() && !service.stopping && fg && (fg==game || fg==popup.panel);
        if(!wanted && hotkey){UnregisterHotKey(nullptr,1);hotkey=false;}
        if(wanted && !hotkey && now>=tryKeyAt){
            hotkey=RegisterHotKey(nullptr,1,MOD_NOREPEAT,VK_PRIOR)!=FALSE;
            tryKeyAt=hotkey?now:now+1000;
        }
    }
    void shortcut(){
        auto fg=GetForegroundWindow();
        if(!hotkey || service.hub.active() || service.stopping || (fg!=game && fg!=popup.panel))return;
        if(!popup.panel && !popup.create(game)){log("Standalone panel unavailable");return;}
        popup.toggle();
    }
    void worker(){
        auto now=GetTickCount64();
        service.drain();
        if(now>=flushAt){flushHunterLog();flushAt=now+140;}
        if(!service.stopping){
            startup::poll(now);
            service.scan(now);
        }
        // Finish a standalone edit before handing off to a late Hub. Never
        // synchronously call the host while holding any plugin lock.
        if(popup.panel && !popup.shown)DestroyWindow(popup.panel);
        service.hub.poll(now,popup.shown,createPage,&hosted,WphFindApiV1,hostLanguageChanged);
        if(!announced && !service.hub.active()){
            log("Standalone panel ready (PgUp). Waiting for optional Hub.");announced=true;
        }
        monitorKey(now);
    }
    void run(){
        MSG msg{};
        for(;;){
            worker();
            if(service.stopping && !service.hub.active())break;
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT){
                    service.stopping=true;service.hub.retiring=true;service.hub.nextCheck=0;
                    if(popup.panel)DestroyWindow(popup.panel);
                    break;
                }
                if(msg.message==WM_HOTKEY && msg.wParam==1){shortcut();continue;}
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            DWORD delay=service.hub.active()?90:40;
            MsgWaitForMultipleObjects(service.wake?1:0,&service.wake,FALSE,delay,QS_ALLINPUT);
        }
        service.drain();flushHunterLog();
        if(popup.panel)DestroyWindow(popup.panel);
        if(hotkey)UnregisterHotKey(nullptr,1);
        UnregisterClassW(hub::PopupClass,module);
    }
};
}
void panelLoop(){
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    while(!game){
        startup::poll(GetTickCount64());
        EnumWindows(findGame,0);
        if(!game)Sleep(400);
    }
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_WIN95_CLASSES};
    InitCommonControlsEx(&init);
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token{};
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok){log("GDI+ unavailable");return;}
    // Like the game hooks, callbacks normally live until process exit. Do not
    // destroy a registered surface from a global destructor under loader lock.
    auto* panels=new Panels;
    panels->run();
    delete panels;
    Gdiplus::GdiplusShutdown(token);
}
}
