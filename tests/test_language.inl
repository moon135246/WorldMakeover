// Exercise the actual window procedures on hidden HWNDs. No global input.
namespace languageTest {
void* registered{};
WphLanguageChanged notify{};
HWND mounted{};
unsigned calls{};
uint32_t hostCode=WPH_LANG_EN;
WphResult WINAPI enroll(const WphPluginV1* p,WphHandle* out){
    registered=p->context;*out=87;return WPH_OK;
}
WphResult WINAPI release(WphHandle h){
    if(h!=87 || mounted)return WPH_INVALID;
    registered=nullptr;notify=nullptr;return WPH_OK;
}
uint32_t WINAPI current(){return hostCode;}
WphResult WINAPI bind(WphHandle h,const WphLocalizationV1* app){
    if(!registered || h!=87 || !app || app->abi!=1 || app->size!=sizeof(*app) ||
        !app->on_change || wcscmp(app->name_zh,L"外观管理器") || wcscmp(app->name_en,L"World Makeover") ||
        !*app->description_zh || !*app->description_en)return WPH_INVALID;
    if(++calls==1)return WPH_BUSY;
    notify=app->on_change;
    notify(h,current(),mounted,registered);
    return WPH_OK;
}
const WphApiV1* registry(){
    static const WphApiV1 api{sizeof(api),1,enroll,release};
    return &api;
}
WphLanguageApiV1 extension{sizeof(extension),1,current,bind};
const WphLanguageApiV1* languages(){return &extension;}
const WphLanguageApiV1* legacy(){return nullptr;}
bool visibleBit(HWND w){return w && (GetWindowLongPtrW(w,GWL_STYLE)&WS_VISIBLE);}
void send(uint32_t code){
    hostCode=code;
    notify(87,code,mounted,registered);
    MSG msg{};
    while(mounted && PeekMessageW(&msg,mounted,LanguageChanged,LanguageChanged,PM_REMOVE))DispatchMessageW(&msg);
}
std::wstring text(HWND w){
    wchar_t value[256]{};
    GetWindowTextW(w,value,256);
    return value;
}
std::wstring item(HWND box,int index){
    auto len=SendMessageW(box,CB_GETLBTEXTLEN,index,0);
    require(len>=0 && len<1024,"valid dropdown entry");
    std::wstring value(size_t(len)+1,0);
    value.resize(size_t(SendMessageW(box,CB_GETLBTEXT,index,LPARAM(value.data()))));
    return value;
}
void check(){
    auto lang=settingsDir/L"language.txt";
    auto previousRules=rules.load();
    LanguagePreference missing;
    require(!missing.get() && !fs::exists(lang),"default language and no write on startup");
    std::ofstream(lang)<<"english";
    require(!LanguagePreference().get(),"invalid language fallback");
    fs::remove(lang);
    auto owner=CreateWindowExW(0,L"STATIC",L"hidden language host",WS_POPUP,0,0,1,1,nullptr,nullptr,module,nullptr);
    require(owner && !IsWindowVisible(owner),"hidden");
    Panels p;
    auto& service=p.service;
    auto& b=service.hub;
    service.scan(0);
    auto& solo=p.popup;
    require(solo.create(owner) && !IsWindowVisible(solo.panel),"standalone");
    require(!solo.english && text(solo.language)==L"English" && visibleBit(solo.language),"named destination");
    SetWindowTextW(solo.filter,L"DireWOLF");
    require(solo.v.count()==1 && solo.v.rows[0].model==L"pl105_0000","English in Chinese");
    SendMessageW(solo.panel,WM_COMMAND,MAKEWPARAM(LanguageId,BN_CLICKED),LPARAM(solo.language));
    require(solo.english && text(solo.language)==L"中文" && !fs::exists(lang) &&
            text(solo.filter)==L"DireWOLF" && solo.v.count()==1,"local switch preserves search and defers save");
    service.drain();
    require(LanguagePreference().get() && fileText(lang)=="en\n","local persistence");
    SetWindowTextW(solo.filter,L"浴场");
    require(solo.v.count()==1 && solo.v.rows[0].model==L"pl106_0000","Chinese in English");
    SetWindowTextW(solo.filter,L"pl");
    solo.v.first=6;
    require(DestroyWindow(solo.panel)!=FALSE,"standalone closes");

    auto& host=p.hosted;
    auto poll=[&](int t,auto lookup){b.poll(t,false,createPage,&host,registry,hostLanguageChanged,lookup);};
    poll(0,legacy);
    mounted=createPage(owner,&host);
    require(mounted && MoveWindow(mounted,0,0,650,418,FALSE),"mount old host");
    require(host.english && !host.managed && visibleBit(host.language) && host.layout.localSwitch,"legacy fallback");
    require(item(host.combo,0)==L"My hunter" && item(host.costumes,16)==L"Cute Demoness","English native captions");
    require(host.v.first==6 && host.query==L"pl","resume");
    extension.abi=2;poll(1000,languages);
    extension.abi=1;extension.size--;poll(2000,languages);
    extension.size++;poll(3000,languages);
    require(calls==1 && !b.localized && !host.managed,"bad API and busy fallback");
    auto selected=host.v.target;
    auto rows=host.v.rows.data();
    auto width=host.layout.selector().w;
    poll(4000,languages);
    require(calls==2 && b.localized && notify,"retry successful");
    MSG initial{};
    require(PeekMessageW(&initial,mounted,LanguageChanged,LanguageChanged,PM_REMOVE)!=FALSE,"initial callback posted");
    DispatchMessageW(&initial);
    require(host.managed && host.english && !visibleBit(host.language),"initial callback hides switch without changing language");
    send(WPH_LANG_ZH);
    require(host.managed && !visibleBit(host.language) && !host.layout.localSwitch &&
            host.layout.selector().w>width && !host.english && item(host.combo,0)==L"本地猎人","Hub has sole control");
    SendMessageW(mounted,WM_COMMAND,MAKEWPARAM(LanguageId,BN_CLICKED),LPARAM(host.language));
    require(!host.english,"hidden local action blocked");
    for(int i=0;i<40;i++){
        send(i%2?WPH_LANG_ZH:WPH_LANG_EN);
        require(host.english==!(i%2) && host.managed && !visibleBit(host.language),"live language");
        require(text(mounted)==(host.english?L"World Makeover":L"外观管理器") &&
                text(host.themes[1])==(host.english?L"Dark":L"深色"),"window captions");
        require(host.v.first==6 && host.query==L"pl" && host.v.rows.data()==rows &&
                selected==host.v.target && service.incoming.empty(),"no edits, row rebuild or lost state");
    }
    require(DestroyWindow(mounted)!=FALSE,"destroy child");
    mounted=nullptr;send(WPH_LANG_EN);
    mounted=createPage(owner,&host);
    require(mounted && host.english && host.managed && !visibleBit(host.language),"honor unmounted callback");
    send(WPH_LANG_ZH);
    require(DestroyWindow(mounted)!=FALSE,"close hosted page");
    mounted=nullptr;b.retiring=true;poll(5000,languages);
    require(!b.active() && !b.localized && !notify && !b.language,"unregistered");
    require(solo.create(owner) && visibleBit(solo.language) && solo.english,"return to independent setting");
    service.drain();
    require(fileText(lang)=="en\n" && rules.load()==previousRules,"host never writes independent preference");
    DestroyWindow(solo.panel);
    DestroyWindow(owner);
    fs::remove(lang);
    pass("standalone, legacy and busy fallback, 40 live switches, remount, unregister, session and settings");
}
void names(){
    auto translated=[](std::wstring_view source){
        auto en=ui::englishLabel(source);
        require(!en.empty() && en.find(L'<')==en.npos &&
                std::none_of(en.begin(),en.end(),[](wchar_t c){return c>=0x4e00 && c<=0x9fff;}),"incomplete game translation");
        return en;
    };
    for(auto& suit:suits){
        require(translated(suit.name)==translated(shortName(suit)),"consistent names");
    }
    for(auto& outfit:handlerCostumes)translated(outfit.title);
    const std::pair<const char*,const wchar_t*> actors[]={
#include "../src/NpcNames.inc"
    };
    for(auto& [key,_]:actors)translated(npcLabel(key));
    require(translated(npcLabel("npc710"))==L"Pub Lass npc710" &&
            translated(npcLabel("npc251"))==L"Apple Enthusiast npc251" &&
            translated(npcLabel("npc252"))==L"Engaged Fiver npc252","role IDs disambiguate Chinese names");
    require(translated(L"NPC 调查员 npc252_010 · 模型规则")==L"Engaged Fiver npc252_010 · Model rule","model suffix");
    require(translated(L"【冰狼】服装")==L"Direwolf+" && translated(L"【浴场】服装")==L"Thermae","native names");
    require(translated(L"过场 · 已应用 · 原生骨架绑定 · 差分 5 件 · 预设不匹配").ends_with(L"Preset mismatch"),"composed NPC status");
    require(translated(L"已应用 · 差分 1 件")==L"Applied · Matched 1 part","one matching part");
    pass("267 armor models, 122 actor IDs, 17 Handler outfits and compound status");
}
}
