#pragma once
#include "HunterCostume.h"
#include <algorithm>
#include <fstream>
#include <cstring>
#include <set>

namespace wm::wardrobe {
enum class Extension : unsigned char { None, V1, V2, Invalid, Waiting };
inline bool keyed(Extension v){return v==Extension::V1 || v==Extension::V2;}
using ShapeIndex=std::map<std::string,Extension,std::less<>>;
inline Extension extensionOf(const ShapeIndex& index,std::string_view path){
    auto i=index.find(path);
    return i==index.end()?Extension::None:i->second;
}
inline unsigned keyedParts(const ShapeIndex& index,const Donor& d){
    unsigned bits=0;
    for(unsigned i=0;i<5;i++)if(keyed(extensionOf(index,d.pieces[i])))bits|=1u<<i;
    return bits;
}
// Inspect the extension envelope at the MOD3 tail, never search text in materials.
// This indicates authored data only. Runtime evaluation is reported separately.
inline Extension readExtension(std::istream& input,uintmax_t length){
    if(length<104 || length>512ull*1024*1024)return Extension::Invalid;
    char header[104]{};
    if(!input.read(header,sizeof(header)))return Extension::Waiting;
    auto get=[]<class T>(const char* p,T& v){std::memcpy(&v,p,sizeof(v));};
    uint16_t count{};uint64_t table{},vb{},ib{},tail{};
    get(header+8,count);get(header+72,table);get(header+80,vb);get(header+88,ib);get(header+96,tail);
    if(std::memcmp(header,"MOD\0\xed\0",6)||table>vb||vb>ib||ib>tail||tail>length||
       uint64_t(count)*80>vb-table)return Extension::Invalid;
    if(length-tail<32)return Extension::None;
    char ext[24]{};
    input.seekg(std::streamoff(tail+24));
    if(!input.read(ext,8))return Extension::Waiting;
    if(std::memcmp(ext,"MHWKEYS\0",8))return Extension::None;
    if(length-tail<52||!input.read(ext+8,16))return Extension::Invalid;
    uint32_t version{},expected{};uint64_t size{};
    get(ext+8,version);get(ext+12,size);get(ext+20,expected);
    if((version!=1 && version!=2)||size!=length-tail-48)return Extension::Invalid;
    static constexpr auto tableCrc=[]{
        std::array<uint32_t,256> result{};
        for(uint32_t i=0;i<256;++i){
            uint32_t c=i;
            for(int j=0;j<8;j++)c=(c>>1)^((c&1)?0xedb88320u:0);
            result[i]=c;
        }
        return result;
    }();
    uint32_t crc=~0u,records=0;
    std::array<char,32768> block;
    for(uint64_t left=size;left;){
        size_t take=size_t(std::min<uint64_t>(left,block.size()));
        if(!input.read(block.data(),take))return Extension::Waiting;
        if(left==size){
            get(block.data(),records);
            if(records>count || (records && size<4ull+records*20ull))return Extension::Invalid;
        }
        for(size_t i=0;i<take;i++)crc=tableCrc[(crc^uint8_t(block[i]))&255]^(crc>>8);
        left-=take;
    }
    if((~crc)!=expected)return Extension::Invalid;
    if(!records)return Extension::None;
    return version==1?Extension::V1:Extension::V2;
}
struct ShapeCache {
    struct File {fs::file_time_type time;uintmax_t bytes;Extension value;};
    std::map<std::string,File> files;
    ShapeIndex scan(const DonorSnapshot& donors){
        ShapeIndex out;
        auto visit=[&](const std::string& path,bool optional=false){
            if(path.empty() || out.contains(path))return;
            auto file=nativeRoot/(path+".mod3");
            std::error_code ec;
            auto last=fs::last_write_time(file,ec);
            if(ec){if(!optional)out[path]=Extension::Waiting;return;}
            auto len=fs::file_size(file,ec);
            if(ec){out[path]=Extension::Waiting;return;}
            auto& saved=files[path];
            if(saved.time!=last || saved.bytes!=len || saved.value==Extension::Waiting || !len){
                std::ifstream in(file,std::ios::binary);
                auto state=in?readExtension(in,len):Extension::Waiting;
                if(fs::last_write_time(file,ec)!=last || ec || fs::file_size(file,ec)!=len || ec)state=Extension::Waiting;
                saved={last,len,state};
            }
            out[path]=saved.value;
        };
        if(donors)for(auto& [_,entry]:*donors)if(entry->suit && entry->installed)for(int i=0;i<5;i++)
            if(entry->installed&(1u<<i))visit(entry->pieces[i]);
        for(auto& row:hunter::costumes)visit(hunter::facePath(row.sex,row.face),true);
        // A generic face can have keys but is never evidence of an installed suit.
        for(char sex:{'f','m'})visit(hunter::facePath(sex,0),true);
        std::erase_if(files,[&](const auto& f){return !out.contains(f.first);});
        return out;
    }
};
}
