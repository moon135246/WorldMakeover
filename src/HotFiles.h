#pragma once
#include "HunterCostume.h"
#include <algorithm>
#include <set>

// The panel worker and frame pass own independent directory handles. Updating
// a catalog must never consume an outstanding change for the next equip.
// The profile workers only see immutable version numbers.
namespace wm::hot {
using Time=ULONGLONG;
using Paths=std::set<std::string,std::less<>>;
inline std::atomic<bool> requested{};
struct Versions {
    uint64_t next{};
    std::map<std::string,uint64_t,std::less<>> data;
};
inline std::atomic<std::shared_ptr<const Versions>> versions;
inline uint64_t revision(std::string_view path){
    auto v=versions.load();
    if(!v || !path.starts_with("pl\\"))return 0;
    uint64_t newest=0;
    for(size_t i=2;i<path.size();++i)if(path[i]=='\\'){
        auto it=v->data.find(path.substr(0,i+1));
        if(it!=v->data.end())newest=std::max(newest,it->second);
    }
    return newest;
}
inline void invalidate(const Paths& changes){
    auto last=versions.load();
    auto v=std::make_shared<Versions>();
    if(last)*v=*last;
    if(v->data.size()+changes.size()>4096){v->data.clear();v->data["pl\\"]=++v->next;}
    else for(auto& p:changes)v->data[p]=++v->next;
    versions.store(v);
}

// Parse relative to nativePC/pl. A file belongs to its sex, series and slot,
// even if its material/physics filename differs from the model stem. Directory
// rename and replacement can arrive with no per-file notifications at all.
inline std::string scope(std::wstring_view leaf){
    std::string path="pl\\";
    for(auto c:leaf){
        if(c=='/')c='\\';
        if(c>='A' && c<='Z')c+=L'a'-L'A';
        path+=c>127?'?':char(c);
    }
    if(path=="pl\\f_face" || path=="pl\\m_face")return path+"\\";
    if(path.starts_with("pl\\f_face\\") || path.starts_with("pl\\m_face\\")){
        // Directory renames can replace an entire model without a file event.
        if(path.size()<17 || path.substr(10,4)!="face" ||
           path.find_first_not_of("0123456789",14)<17)return {};
        if(path.size()==17 || (path.size()==21 && path.ends_with("\\mod")))return path.substr(0,17)+"\\";
        if(path.ends_with(".mod3") && hunter::faceModel(std::string_view(path).substr(0,path.size()-5)))
            return path.substr(0,17)+"\\";
        return {};
    }
    if(path!="pl\\f_equip" && path!="pl\\m_equip" &&
       !path.starts_with("pl\\f_equip\\") && !path.starts_with("pl\\m_equip\\"))return {};
    if(path.size()==10)return path+"\\";
    if(path.size()<21 || path.compare(11,2,"pl") || path[16]!='_' ||
       path.find_first_not_of("0123456789",13)!=16 ||
       path.find_first_not_of("0123456789",17)<21)return {};
    if(path.size()==21)return path+"\\";
    if(path[21]!='\\')return {};
    auto end=path.find('\\',22);
    auto name=path.substr(22,end-22);
    for(auto key:partKeys)if(name==key){
        if(end==path.npos)return path+"\\";
        auto ext=path.rfind('.');
        if(ext!=path.npos && !path.ends_with(".mod3") && !path.ends_with(".mrl3") &&
           !path.ends_with(".ctc") && !path.ends_with(".ccl") && !path.ends_with(".evhl") &&
           !path.ends_with(".tex"))return {};
        return path.substr(0,end+1);
    }
    return {};
}
struct Directory {
    HANDLE dir{INVALID_HANDLE_VALUE};
    OVERLAPPED io{};
    alignas(DWORD) unsigned char buf[65536]{};
    Time retry{};
    Directory()=default;
    Directory(const Directory&)=delete;
    ~Directory(){close();}
    void close(){
        if(dir!=INVALID_HANDLE_VALUE){
            DWORD done{};
            CancelIoEx(dir,&io);
            GetOverlappedResult(dir,&io,&done,TRUE);
            CloseHandle(dir);dir=INVALID_HANDLE_VALUE;
        }
        if(io.hEvent)CloseHandle(io.hEvent);
        io={};
    }
    bool listen(){
        if(!io.hEvent)return false;
        ResetEvent(io.hEvent);
        return ReadDirectoryChangesW(dir,buf,sizeof(buf),TRUE,FILE_NOTIFY_CHANGE_FILE_NAME|
          FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_LAST_WRITE,
          nullptr,&io,nullptr)!=FALSE;
    }
    template<class Mark> void pollRelative(Time now,const fs::path& root,Mark mark,Time retryMs=400){
        // Empty name signals initial connection, overflow, or lost handle.
        if(dir==INVALID_HANDLE_VALUE){
            if(now<retry || nativeRoot.empty())return;
            retry=now+retryMs;
            dir=CreateFileW(root.c_str(),FILE_LIST_DIRECTORY,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OVERLAPPED,nullptr);
            if(dir==INVALID_HANDLE_VALUE)return;
            io.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
            if(!listen()){close();return;}
            mark(std::wstring_view{});
            return;
        }
        if(WaitForSingleObject(io.hEvent,0)!=WAIT_OBJECT_0)return;
        DWORD bytes{};
        if(!GetOverlappedResult(dir,&io,&bytes,FALSE)){
            close();retry=now+500;mark(std::wstring_view{});return;
        }
        if(!bytes)mark(std::wstring_view{});
        constexpr size_t head=offsetof(FILE_NOTIFY_INFORMATION,FileName);
        for(size_t pos=0;pos+head<=bytes;){
            auto e=reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(buf+pos);
            if(e->FileNameLength>bytes-pos-head)break;
            mark(std::wstring_view{e->FileName,e->FileNameLength/sizeof(wchar_t)});
            if(!e->NextEntryOffset || e->NextEntryOffset%4)break;
            pos+=e->NextEntryOffset;
        }
        if(!listen()){close();retry=now+500;mark(std::wstring_view{});}
    }
    template<class Mark> void poll(Time now,Mark mark){
        bool opening=dir==INVALID_HANDLE_VALUE;
        pollRelative(now,nativeRoot/L"pl",[&](std::wstring_view path){
            if(opening){log("hot reload watching nativePC/pl");return;}
            auto p=path.empty()?std::string("pl\\"):scope(path);
            if(!p.empty())mark(std::move(p));
        },2500);
    }
};
inline bool matches(const Paths& keys,std::string_view path){
    if(keys.empty() || !path.starts_with("pl\\"))return false;
    for(size_t i=2;i<path.size();++i)if(path[i]=='\\' && keys.contains(path.substr(0,i+1)))return true;
    return false;
}
}
