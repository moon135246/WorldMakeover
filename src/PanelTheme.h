#pragma once
#include "Makeover.h"
#include <fstream>
namespace wm {
enum class Theme : uint8_t { Light, Classic };

// The two surfaces share one preference. A revision accompanies each choice,
// so a failed disk operation cannot undo a more recent selection or report it
// as failed. Only the serial plugin worker touches the file.
template<class Value, Value Default, Value Alternate>
class BinaryPreference {
    const std::string_view standard,alternate;
    fs::path path;
    std::atomic<uint64_t> choice{},failure{};
    uint64_t handled{};
    static Value decode(uint64_t word){return word&1?Alternate:Default;}
    Value read(const fs::path& p) const {
        char bytes[32]{};
        std::ifstream input(p,std::ios::binary);
        input.read(bytes,sizeof(bytes));
        if(input.bad() || input.gcount()>=std::streamsize(sizeof(bytes)))return Default;
        std::string_view s(bytes,size_t(input.gcount()));
        if(s.starts_with("\xef\xbb\xbf"))s.remove_prefix(3);
        auto i=s.find_first_not_of(" \t\r\n");
        if(i==s.npos)return Default;
        return s.substr(i,s.find_last_not_of(" \t\r\n")-i+1)==alternate?Alternate:Default;
    }
    bool persist(Value t){
        std::string text(t==Alternate?alternate:standard);
        text+='\n';
        fs::path scratch=path;
        scratch+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        HANDLE h=CreateFileW(scratch.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        DWORD written{};
        bool ok=WriteFile(h,text.data(),DWORD(text.size()),&written,nullptr) && written==text.size() && FlushFileBuffers(h);
        ok=(CloseHandle(h)!=FALSE) && ok;
        if(ok && MoveFileExW(scratch.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING))return true;
        DeleteFileW(scratch.c_str());
        return false;
    }
public:
    BinaryPreference(fs::path file,std::string_view first,std::string_view second):
        standard(first),alternate(second),path(std::move(file)){
        try{handled=read(path)==Alternate?1:0;}catch(...){handled=0;}
        choice=handled;
    }
    Value get() const {return decode(choice.load());}
    uint64_t failed() const {
        auto f=failure.load();return f==choice.load()?f:0;
    }
    // Called by the active window only. Re-selecting after a failed save retries.
    bool select(Value t){
        const auto old=choice.load();
        if(decode(old)==t && !failed())return false;
        choice.store(((old&~uint64_t(1))+2) | (t==Alternate?1:0));
        return true;
    }
    void flush(){
        auto word=choice.load();
        if(word==handled)return;
        bool ok{};
        try{ok=persist(decode(word));}catch(...){ok=false;}
        handled=word;
        failure.store(ok?0:word);
    }
};
struct ThemePreference : BinaryPreference<Theme,Theme::Light,Theme::Classic> {
    explicit ThemePreference(fs::path file=settingsDir/L"theme.txt"):
        BinaryPreference(std::move(file),"light","dark"){}
};
struct LanguagePreference : BinaryPreference<bool,false,true> {
    explicit LanguagePreference(fs::path file=settingsDir/L"language.txt"):
        BinaryPreference(std::move(file),"zh","en"){}
};
}
