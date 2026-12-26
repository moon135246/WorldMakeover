// Hidden HWND lifetime test. No input, focus changes or game files. No Hub DLL loaded.
#include "Fixture.h"
#include <chrono>
using namespace fixture;
namespace {
unsigned retires{};
WphResult WINAPI mockRemove(WphHandle id){
    if(id!=0x518)return WPH_INVALID;
    return ++retires==1?WPH_BUSY:WPH_OK;
}
WphResult WINAPI mockRegister(const WphPluginV1* p,WphHandle* out){
    if(!p || p->create_page!=createPage || !p->context)return WPH_INVALID;
    *out=0x518;return WPH_OK;
}
const WphApiV1* fake(){
    static const WphApiV1 a{sizeof(a),WPH_ABI_V1,mockRegister,mockRemove};
    return &a;
}
void checkPreference(){
    auto path=settingsDir/L"theme.txt";
    auto prepared=path;prepared+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    fs::remove(path);
    auto initial=fileText(settingsDir/L"rules.txt");
    ThemePreference missing;
    require(missing.get()==Theme::Light && !missing.failed() && !missing.select(Theme::Light),"default light");
    missing.flush();
    require(!fs::exists(path),"no file created on open");
    for(const char* invalid:{"","dar","dark nonsense","DARK","dark                                ","light\r\n"}){
        std::ofstream(path,std::ios::binary)<<invalid;
        ThemePreference loaded;
        require(loaded.get()==Theme::Light,"corrupt or unknown theme fallback");loaded.flush();
        require(fs::file_size(path)==std::strlen(invalid),"reading must not rewrite");
    }
    std::ofstream(path,std::ios::binary)<<"\xEF\xBB\xBF" " dark \t\r\n";
    ThemePreference pref;
    require(pref.get()==Theme::Classic && !pref.select(Theme::Classic),"read persisted legacy palette");
    for(int i=0;i<201;i++)require(pref.select(i%2?Theme::Classic:Theme::Light),"fast alternating selection");
    require(ThemePreference().get()==Theme::Classic,"worker owns all I/O");
    pref.flush();require(!pref.failed() && fileText(path)=="light\n" && ThemePreference().get()==Theme::Light,"coalesced writes");
    require(!fs::exists(prepared),"no leftover temp");
    std::ofstream(prepared)<<"owned";
    require(pref.select(Theme::Classic),"switch before failure");
    pref.flush();require(pref.failed() && pref.get()==Theme::Classic && fileText(path)=="light\n" && fileText(prepared)=="owned","failed save retains valid file");
    fs::remove(prepared);
    require(pref.select(Theme::Classic) && !pref.failed(),"retry same selection");
    pref.flush();require(!pref.failed() && fileText(path)=="dark\n" && ThemePreference().get()==Theme::Classic,"retry succeeded");
    HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(lock!=INVALID_HANDLE_VALUE && pref.select(Theme::Light),"open destination");
    pref.flush();CloseHandle(lock);
    require(pref.failed() && fileText(path)=="dark\n" && !fs::exists(prepared),"locked destination");
    require(pref.select(Theme::Classic) && !pref.failed(),"old error suppressed after new choice");pref.flush();
    require(!pref.failed() && fileText(path)=="dark\n" && !fs::exists(prepared) && fileText(settingsDir/L"rules.txt")==initial,"isolated preference");
    fs::remove(path);
    pass("default light, no writes on open, BOM and invalid input, 201 rapid selections, worker, lock, retry and clean restart");
}
// DestroyWindow removes our controls synchronously. A process-wide USER
// count sampled immediately afterward can still fluctuate in either direction.
// Measure both endpoints at rest. A persistent extra handle still fails.
std::pair<DWORD,DWORD> settledGuiCounts(){
    auto sample=[](){
        HANDLE process=GetCurrentProcess();
        return std::pair{GetGuiResources(process,GR_USEROBJECTS),GetGuiResources(process,GR_GDIOBJECTS)};
    };
    auto last=sample();
    unsigned same=0;
    for(int i=0;i<50;i++){
        Sleep(10);
        auto next=sample();
        require(next.first && next.second,"GUI resource query failed");
        if(next==last){
            if(++same==5)return next;
        }else{
            same=0;
            last=next;
        }
    }
    throw std::runtime_error("GUI resource counts did not settle");
}
#include "test_language.inl"
#include "test_hot_catalog.inl"
void checkLifecycle(){
    HWND parent=CreateWindowExW(0,L"STATIC",L"WMP hidden test",WS_POPUP,0,0,1,1,nullptr,nullptr,module,nullptr);
    require(parent && !IsWindowVisible(parent),"hidden parent");
    Panels p;
    auto& service=p.service;auto& binding=service.hub;
    service.scan(0);
    auto tick=[&](ULONGLONG time){binding.poll(time,false,createPage,&p.hosted,fake);};
    tick(0);require(binding.active(),"fake registration");
    // The callback must reject a parent from another thread even in the same process.
    bool rejected=false;
    std::thread foreign([&](){rejected=createPage(parent,&p.hosted)==nullptr;});
    foreign.join();
    require(rejected && !binding.pageLive && !binding.retiring,"foreign parent rejected");
    auto remount=[&](int i){
        HWND page=createPage(parent,&p.hosted);
        require(page && binding.pageLive && IsChild(parent,page),"create real hidden page");
        wchar_t title[64]{};
        require(GetWindowTextW(page,title,64)==5 && !wcscmp(title,L"外观管理器"),"exact embedded caption");
        require(!createPage(parent,&p.hosted) && binding.pageLive && !binding.retiring,"duplicate page rejected");
        int w=(i%2)?1200:468,h=(i%2)?660:330;
        require(MoveWindow(page,0,0,w,h,FALSE)!=FALSE,"resize");
        require(p.hosted.client.right==w && p.hosted.client.bottom==h,"page resized");
        auto oldCombo=p.hosted.combo,oldFilter=p.hosted.filter;
        require(oldCombo && oldFilter && GetParent(oldCombo)==page && !IsWindowVisible(page),"children created on hidden page");
        if(!i){hotCatalog(p.hosted);SetWindowTextW(oldFilter,L"冰狼");}
        require(p.hosted.query==L"冰狼" && p.hosted.v.rows.size()==1,"real search and session");
        auto sun=GetDlgItem(page,LightId),moon=GetDlgItem(page,DarkId);
        require(sun && moon && p.hosted.themes[0]==sun && p.hosted.themes[1]==moon &&
                SendMessageW(i%2?moon:sun,BM_GETCHECK,0,0)==BST_CHECKED,"remount theme");
        auto rulesBefore=rules.load();
        auto selection=p.hosted.v.target;
        auto rows=p.hosted.v.rows.data();
        HWND option=i%2?sun:moon;
        SendMessageW(page,WM_COMMAND,MAKEWPARAM(i%2?LightId:DarkId,BN_CLICKED),reinterpret_cast<LPARAM>(option));
        require(SendMessageW(option,BM_GETCHECK,0,0)==BST_CHECKED &&
                SendMessageW(i%2?moon:sun,BM_GETCHECK,0,0)==BST_UNCHECKED &&
                p.hosted.theme==(i%2?Theme::Light:Theme::Classic) && service.theme.get()==p.hosted.theme,"live theme on existing window");
        require(rules.load()==rulesBefore && p.hosted.v.target==selection && p.hosted.v.rows.data()==rows &&
                p.hosted.query==L"冰狼" && service.incoming.empty(),"theme has no equipment or navigation side effects");
        if(!i){
            p.hosted.apply(Action::Equip,-1,&p.hosted.v.rows.front());
            require(rules.load()->self==follow,"editing never writes in callback");
        }
        require(DestroyWindow(page)!=FALSE,"page closes");
        require(!IsWindow(page) && !IsWindow(oldCombo) && !IsWindow(oldFilter) && !binding.pageLive && !p.hosted.panel &&
              !p.hosted.normal && !p.hosted.fieldBrush && !p.hosted.filter && !p.hosted.combo &&
              !IsWindow(sun) && !IsWindow(moon) && !p.hosted.themes[0] && !p.hosted.themes[1] && !panelShown,"window resources detached");
        if(!i){
            service.drain();require(rules.load()->self==Slots{300,300,300,300,300},"in-flight edit survives destroy");
            require(service.send({{"self",L"本地猎人"},Action::Follow}),"restore queued");
            service.drain();require(rules.load()->self==follow,"restore");
        }
    };
    for(int i=0;i<8;i++)remount(i);
    const auto [gu,gg]=settledGuiCounts();
    std::vector<double> ms;
    for(int i=8;i<136;i++){
        auto t=std::chrono::steady_clock::now();
        remount(i);
        ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
    }
    const auto [gu2,gg2]=settledGuiCounts();
    std::sort(ms.begin(),ms.end());
    printf("hidden lifecycle n=128 USER=%lu->%lu GDI=%lu->%lu p50=%.3fms p95=%.3fms (excludes paint, game and host)\n",
        gu,gu2,gg,gg2,ms[63],ms[121]);
    require(gu2==gu && gg2==gg,"handle count changed");
    service.drain();require(ThemePreference().get()==Theme::Light,"last click persisted");
    pass("136 theme changes, control state, query and selected target preserved, no outfit changes");
    pass("foreign parent, redundant page, native controls, Chinese query, queued rule across teardown and no resource growth");
    // Simulate a failed class creation after a successful registration.
    require(UnregisterClassW(hub::PageClass,module)!=FALSE,"release our page class for failure injection");
    WNDCLASSW blocked{};blocked.hInstance=module;blocked.lpfnWndProc=DefWindowProcW;blocked.lpszClassName=hub::PageClass;
    require(RegisterClassW(&blocked)!=0,"set up conflicting class");
    require(!createPage(parent,&p.hosted) && binding.retiring && !binding.pageLive,"creation failure retires");
    tick(1000);require(binding.active() && retires==1 && !p.hotkey,"busy keeps standalone off");
    require(!createPage(parent,&p.hosted),"no new mounts during retirement");
    tick(1100);require(binding.active() && retires==1,"retry throttled");
    tick(2000);require(!binding.active() && retires==2 && !binding.pageLive,"retired after busy");
    tick(4000);require(!binding.active() && retires==2,"can't re-register terminal failure");
    pass("creation failure, busy unregister, retained callback lifetime and clean fallback");
    service.stopping=true;
    require(!service.send({{"self",L"本地猎人"},Action::Follow}) && !createPage(parent,&p.hosted),"stopping rejects work");
    DestroyWindow(parent);
}
}
int wmain(int argc,wchar_t** argv)try{
    require(argc==3 && fs::path(argv[1]).is_absolute() && fs::path(argv[2]).is_absolute(),"absolute paths");
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_WIN95_CLASSES};require(InitCommonControlsEx(&init)!=FALSE,"controls");
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token{};
    require(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"GDI+");
    setup(fs::path(argv[1])/L"lifetime");checkPreference();checkLifecycle();
    setup(fs::path(argv[1])/L"language");languageTest::names();languageTest::check();
    Gdiplus::GdiplusShutdown(token);
    pass("hidden native page stress and fault tests");return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<" "<<GetLastError()<<std::endl;return 1;}
