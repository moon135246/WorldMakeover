#pragma once
#include "Makeover.h"
#include "../third_party/world-plugin-hub/WorldPluginHubLanguage.h"
#include <algorithm>
#include <optional>
#include <string_view>

namespace wm::hub {
inline constexpr wchar_t PageClass[]=L"WorldMakeover.Hub.Wardrobe.v1";
inline constexpr wchar_t PopupClass[]=L"WorldMakeoverPanel";
inline constexpr char PluginId[]="world.makeover";
inline constexpr wchar_t Description[]=L"为本地猎人、同场猎人和 NPC 更换整套外观或单件，搭配差分预设。";
inline constexpr wchar_t EnglishName[]=L"World Makeover";
inline constexpr wchar_t EnglishDescription[]=L"Customize outfits and individual armor pieces for your hunter, other hunters and NPCs with WorldDiff presets.";
struct Keys {
    int first{},second{};
    bool operator==(const Keys&) const=default;
    bool owns(int key) const {return key && (first==key || second==key);}
    static std::wstring name(int key){
        if(!key)return {};
        if(key>=VK_F1 && key<=VK_F24)return L"F"+std::to_wstring(key-VK_F1+1);
        if((key>='A' && key<='Z') || (key>='0' && key<='9'))return std::wstring(1,wchar_t(key));
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)return L"Num "+std::to_wstring(key-VK_NUMPAD0);
        switch(key){
        case VK_HOME:return L"Home";case VK_END:return L"End";
        case VK_PRIOR:return L"PgUp";case VK_NEXT:return L"PgDn";
        case VK_INSERT:return L"Insert";case VK_DELETE:return L"Delete";
        case VK_RETURN:return L"Enter";case VK_SPACE:return L"Space";
        case VK_TAB:return L"Tab";case VK_BACK:return L"Backspace";
        case VK_LEFT:return L"Left";case VK_RIGHT:return L"Right";
        case VK_UP:return L"Up";case VK_DOWN:return L"Down";
        }
        wchar_t text[64]{};
        auto sc=MapVirtualKeyW(key,MAPVK_VK_TO_VSC_EX);
        if(sc && GetKeyNameTextW(LONG((sc&255)<<16)|((sc&0xff00)?1<<24:0),text,64)>0)return text;
        return L"VK "+std::to_wstring(key);
    }
    std::wstring label() const {
        return !first?L"平台设置":second?name(first)+L" / "+name(second):name(first);
    }
};
inline bool allowedKey(int v){
    return (v>='A' && v<='Z') || (v>='0' && v<='9') || (v>=VK_F1 && v<=VK_F24)
        || (v>=VK_NUMPAD0 && v<=VK_DIVIDE && v!=VK_SEPARATOR) || (v>=VK_PRIOR && v<=VK_DOWN)
        || (v>=VK_OEM_1 && v<=VK_OEM_3) || (v>=VK_OEM_4 && v<=VK_OEM_7)
        || v==VK_OEM_102 || v==VK_INSERT || v==VK_DELETE || v==VK_SPACE || v==VK_PAUSE
        || v==VK_SCROLL || v==VK_CAPITAL || v==VK_TAB || v==VK_RETURN || v==VK_BACK;
}
// ABI v1 has no key query. The host migrates its INI before publishing the API.
// Read both values together. Only the Hub is allowed to change these bindings.
inline std::optional<Keys> readKeys(const fs::path& file) {
    wchar_t section[4096]{};
    DWORD n=GetPrivateProfileSectionW(L"Hub",section,DWORD(std::size(section)),file.c_str());
    if(!n || n>=std::size(section)-2)return std::nullopt;
    int a=-1,b=-1;
    for(auto line=section;*line;line+=wcslen(line)+1){
        auto eq=wcschr(line,L'=');
        if(!eq)continue;
        int* dest=nullptr;
        if(eq-line==8 && !_wcsnicmp(line,L"ToggleVK",8))dest=&a;
        if(eq-line==9 && !_wcsnicmp(line,L"ToggleVK2",9))dest=&b;
        if(!dest)continue;
        if(*dest!=-1 || !eq[1])return std::nullopt;
        *dest=0;
        for(auto c:std::wstring_view(eq+1)) {
            if(c<L'0' || c>L'9')return std::nullopt;
            *dest=10*(*dest)+int(c-L'0');
            if(*dest>255)return std::nullopt;
        }
    }
    if(a<0 && b<0)return Keys{VK_F10,0};
    if(!allowedKey(a) || (b>0 && !allowedKey(b)))return std::nullopt;
    return Keys{a,b<=0 || a==b?0:b};
}

struct Binding {
    std::atomic<Keys> current{};
    std::atomic<bool> retiring{};
    std::atomic<bool> pageLive{};
    std::atomic<uint32_t> language{WPH_LANG_NONE};
    // The remaining members belong only to the serial plugin worker.
    WphHandle handle{};
    ULONGLONG nextCheck{};
    std::optional<Keys> proposal;
    WphResult lastError=WPH_OK;
    bool active() const {return handle!=0;}
    void refreshKeys(ULONGLONG now,bool first=false) {
        auto values=readKeys(nativeRoot/L"plugins/WorldPluginHub/settings.ini");
        // Pre-0.4 installations can legitimately have no INI yet.
        if(first)current.store(values.value_or(Keys{VK_F10,0}));
        else if(values && *values!=current.load()){
            if(!proposal || proposal!=values){
                proposal=values;nextCheck=now+120;return;
            }
            current.store(*values);
        }
        proposal.reset();
    }
    void error(WphResult result,const char* what) {
        if(result!=lastError)log(std::string("Hub ")+what+" status="+std::to_string(result));
        lastError=result;
    }
    // Binding delivers the initial language synchronously on the Hub UI
    // thread. Do not follow it with a get_language() that could race a change.
    bool localized{};
    void localize(WphLanguageChanged notify,const WphLanguageApiV1* (*lookup)()){
        if(!notify || localized || retiring)return;
        const auto* api=lookup();
        if(!api || api->size<sizeof(*api) || api->abi!=WPH_LANGUAGE_ABI_V1 ||
           !api->bind || !api->get_language)return;
        const WphLocalizationV1 captions{sizeof(WphLocalizationV1),WPH_LANGUAGE_ABI_V1,
            PluginDisplayName,EnglishName,Description,EnglishDescription,notify};
        auto result=api->bind(handle,&captions);
        if(result==WPH_OK){
            localized=true;
            lastError=WPH_OK;
            log("Hub language bound to world.makeover.");
        }else error(result,"language");
    }
    // Synchronous calls stay outside window callbacks and all mailbox locks.
    void poll(ULONGLONG now,bool popupVisible,WphCreatePage create,void* context,
              const WphApiV1* (*find)()=WphFindApiV1,WphLanguageChanged notify=nullptr,
              const WphLanguageApiV1* (*languages)()=WphFindLanguageApiV1){
        if(now<nextCheck)return;
        nextCheck=now+1000;
        if(retiring && !handle)return;
        if(!handle && popupVisible)return;
        if(handle && !retiring){refreshKeys(now);localize(notify,languages);return;}
        auto* api=find();
        if(!api || api->abi!=WPH_ABI_V1 || api->size<sizeof(*api) ||
           !api->register_plugin || !api->unregister_plugin)return;
        if(retiring){
            auto r=api->unregister_plugin(handle);
            if(r!=WPH_OK){error(r,"unregister");return;}
            handle=0;localized=false;language=WPH_LANG_NONE;
            current.store({});proposal.reset();
            UnregisterClassW(PageClass,module);
            log("Hub page unregistered. Standalone PgUp available.");
            return;
        }
        WphPluginV1 item{};
        item.size=sizeof(item);item.id=PluginId;item.name=PluginDisplayName;item.version=WMP_VERSION_W;
        item.description=Description;
        item.context=context;item.create_page=create;
        WphHandle candidate{};
        auto r=api->register_plugin(&item,&candidate);
        if(r==WPH_OK && candidate){
            handle=candidate;lastError=r;refreshKeys(now,true);
            log("Hub registered: world.makeover, ABI 1, child page. PgUp suspended.");
            localize(notify,languages);
        }else {
            error(r,"register");
            if(r!=WPH_NOT_READY && r!=WPH_BUSY)retiring=true;
        }
    }
};
}
