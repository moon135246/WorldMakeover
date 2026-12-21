#pragma once
#include "HunterIds.h"

namespace wm::hunter {
// Steam 421810 resolves these by body ID, independent of the unisex
// bit on the armor. Use the actual model family, including aliases and
// the different waist numbering. Do not generalize to all event armor.
struct Costume {
    const char* family;
    char sex;
    int face, hair;
};
inline constexpr Costume costumes[]={
    {"pl069_0000",'m',3,401}, {"pl070_0000",'f',2,402},
    {"pl118_0000",'m',4,403}, {"pl119_0000",'f',3,404},
    {"pl120_0000",'m',5,405}, {"pl130_0000",'m',6,406},
    {"pl131_0000",'f',4,407}, {"pl132_0010",'f',5,408}
};
inline const Costume* costume(int slot,int id){
    if(auto piece=armorId(slot,id))
        for(auto& row:costumes)if(!strcmp(piece->model,row.family))return &row;
    return nullptr;
}

inline char modelSex(int slot,int id,char normal){
    auto row=costume(slot,id);
    return row?row->sex:normal;
}
struct FacePair {
    int face{-1},hair{-1};
    bool valid() const {return face>=0 && hair>=0;}
    bool operator==(const FacePair&)const=default;
};
// Owned by one roster generation, including the title preview. Never
// take the outgoing crossover model as the ordinary hunter's undo pair.
struct HeadChange {
    FacePair original{},applied{};
    bool active()const{return applied.valid();}
    void reconcile(FacePair now){
        if(active() && now.valid() && now!=applied)*this={};
    }
};
inline std::string facePath(char sex,int id){
    char buf[96];
    sprintf_s(buf,"pl\\%c_face\\face%03d\\mod\\%c_face%03d",sex,id,sex,id);
    return buf;
}
inline const Costume* costume(std::string_view family){
    for(auto& row:costumes)if(family==row.family)return &row;
    return nullptr;
}
// All paths passed here have already been normalized by readPath or hot::scope.
inline bool faceModel(std::string_view path){
    if(path.size()!=sizeof(R"(pl\f_face\face000\mod\f_face000)")-1 ||
       (path[3]!='m' && path[3]!='f'))return false;
    auto id=path.substr(14,3);
    return id.find_first_not_of("0123456789")==id.npos &&
        path==facePath(path[3],(id[0]-'0')*100+(id[1]-'0')*10+id[2]-'0');
}
inline std::string hairPath(int id){
    char buf[64];
    sprintf_s(buf,"pl\\hair\\hair%03d\\mod\\hair%03d",id,id);
    return buf;
}
}
