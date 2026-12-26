#pragma once
#include "Makeover.h"
#include <algorithm>

namespace wm::ui {
// One language per paint pass, including nested Win32 callbacks. Never
// change the catalog, rule identifiers or engine messages on a language flip.
inline thread_local bool english{};
struct PaintLanguage {
    const bool previous=english;
    explicit PaintLanguage(bool en){english=en;}
    ~PaintLanguage(){english=previous;}
};
inline const wchar_t* tr(const wchar_t* zh,const wchar_t* en) {return english?en:zh;}
inline std::wstring partCount(unsigned count){
    return std::to_wstring(count)+tr(L" 件",count==1?L" part":L" parts");
}
inline const wchar_t* part(int n){
    constexpr const wchar_t* en[]={L"Head",L"Body",L"Arms",L"Waist",L"Legs"};
    return tr(partNames[n],en[n]);
}

// Only for our own labels (possibly joined with a part ID, seat or count).
// Free text such as searches, file paths and user preset names bypass this.
inline std::wstring englishLabel(std::wstring_view value){
    using Phrase=std::pair<std::wstring_view,std::wstring_view>;
    static const auto phrases=[]{
        constexpr Phrase entries[]={
#include "EnglishNames.inc"
#include "EnglishLabels.inc"
        };
        std::map<wchar_t,std::vector<Phrase>> groups;
        for(auto pair:entries){
            auto& group=groups[pair.first.front()];
            group.push_back(pair);
            // The compact current-outfit and roster labels omit the suffix.
            if(pair.first.starts_with(L"【") && pair.first.ends_with(L"】服装")){
                pair.first.remove_suffix(2);
                group.push_back(pair);
            }
        }
        for(auto& [_,group]:groups)
            std::sort(group.begin(),group.end(),[](auto a,auto b){return a.first.size()>b.first.size();});
        return groups;
    }();
    std::wstring out;
    while(!value.empty()){
        auto it=phrases.find(value.front());
        if(it!=phrases.end()){
            auto& group=it->second;
            auto hit=std::find_if(group.begin(),group.end(),[&](auto pair){return value.starts_with(pair.first);});
            if(hit!=group.end()){
                out+=hit->second;
                value.remove_prefix(hit->first.size());
                continue;
            }
        }
        out+=value.front();
        value.remove_prefix(1);
    }
    return out;
}
inline std::wstring label(std::wstring_view s){
    return english?englishLabel(s):std::wstring(s);
}
}
