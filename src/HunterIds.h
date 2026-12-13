#pragma once
#include "Makeover.h"
#include <algorithm>
#include <cstring>

// Controller IDs are per part.  Many different native numbers share one mesh.
// Keep the installed ID for undo; use a model name only to look up a series.
namespace wm {
struct ArmorId { int part,id; unsigned sex; const char* model; };
inline constexpr ArmorId armorIds[]={
#include "ArmorIds.inc"
};
inline const ArmorId* armorId(int part,int id) {
    if(part<0 || part>=5 || id<0 || id==32767 || id>=65535) return nullptr;
    const int key=(part<<16)|id;
    auto it=std::lower_bound(std::begin(armorIds),std::end(armorIds),key,
        [](const ArmorId& a,int k){return ((a.part<<16)|a.id)<k;});
    return it!=std::end(armorIds) && it->id==id && it->part==part?it:nullptr;
}
inline const Suit* modelSuit(std::string_view model) {
    auto it=std::lower_bound(std::begin(suits),std::end(suits),model,
        [](const Suit& s,std::string_view key){return s.model<key;});
    return it!=std::end(suits) && it->model==model?it:nullptr;
}
inline const Suit* suitById(int part,int id) {
    auto entry=armorId(part,id);
    return entry?modelSuit(entry->model):nullptr;
}
inline std::string armorPath(const char* model,int part,char sex) {
    const char* key=partKeys[part];
    return std::string("pl\\")+sex+"_equip\\"+model+"\\"+key+"\\mod\\"+sex+"_"+key+(model+2);
}
// Match the whole stem. A similarly named face, placeholder or old resource
// at the same numeric ID is not evidence of a completed equip operation.
inline bool matchesPiece(const ArmorId* id,int part,std::string_view path) {
    if(!id || id->part!=part || path.size()<30) return false;
    auto sex=path[3];
    if(sex!='f' && sex!='m')return false;
    if(!path.starts_with(sex=='f'?"pl\\f_equip\\":"pl\\m_equip\\"))return false;
    path.remove_prefix(11);
    auto take=[&](std::string_view s){
        if(!path.starts_with(s))return false;
        path.remove_prefix(s.size());return true;
    };
    return take(id->model) && take("\\") && take(partKeys[part]) && take("\\mod\\") &&
        take(sex=='f'?"f_":"m_") && take(partKeys[part]) && take(id->model+2) && path.empty();
}
inline bool suitable(const ArmorId* entry,char sex) {
    return entry && (sex=='m'||sex=='f') && (entry->sex & (sex=='m'?1u:2u));
}
inline int followId(int part,int id,char sex) {
    auto entry=armorId(part,id);
    if(!entry)return -1;
    if(auto s=modelSuit(entry->model);s && suitable(armorId(part,s->ids[part]),sex))
        return s->ids[part];
    if(suitable(entry,sex))return id;
    // Some gender-specific equipment has different native numbers per sex.
    for(auto& a:armorIds)if(a.part==part && suitable(&a,sex) && !std::strcmp(a.model,entry->model))return a.id;
    return -1;
}
}
