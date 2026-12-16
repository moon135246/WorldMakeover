#pragma once
#include "MeshRecovery.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <span>

// MOD3 v237 on Steam 421810. Only physical positions and effective
// indices are checked. A material, visibility flag, animated attribute,
// LOD, size of the shape-key extension or byte difference is not a fault.
namespace wm::mesh {
using Bytes=std::vector<unsigned char>;
using Span=std::span<const unsigned char>;
constexpr unsigned maxGeometry=96u*1024*1024;
template<class T> inline T get(Addr p,size_t off) {
    T value;std::memcpy(&value,reinterpret_cast<const void*>(p+off),sizeof(T));return value;
}
struct Row {
    unsigned count{},stride{},sub{},offset{},first{},indices{},base{};
    float limit{};
    size_t start()const{return offset+(size_t(sub)+base)*stride;}
};
inline Row rowAt(Addr row) {
    return {get<uint16_t>(row,2),get<uint8_t>(row,14),get<unsigned>(row,16),
        get<unsigned>(row,20),get<unsigned>(row,28),get<unsigned>(row,32),get<unsigned>(row,36)};
}
struct Fault {
    enum State { Clean, Position, Index, Invalid } state=Clean;
    unsigned row{},offset{},bits{};
    bool operator==(const Fault&)const=default;
    bool bad()const{return state==Index || state==Position;}
};
struct Layout {
    unsigned vb{},ib{};
    uint64_t stamp{};
    std::vector<Row> rows;
    unsigned total()const {return vb+ib;}
    Fault inspect(Span data)const {
        if(data.size()!=total() || rows.empty())return {Fault::Invalid};
        Addr origin=Addr(data.data());
        for(unsigned j=0;j<rows.size();++j){
            auto& row=rows[j];
            if(!row.indices)continue;
            auto v=row.start();
            for(unsigned i=0;i<row.count;++i,v+=row.stride){
                for(unsigned a=0;a<12;a+=4){
                    float x=get<float>(origin,v+a);
                    if(!std::isfinite(x)||std::abs(x)>row.limit)
                        return {Fault::Position,j,unsigned(v+a),get<unsigned>(origin,v+a)};
                }
            }
            for(unsigned i=0;i<row.indices;++i){
                unsigned k=2*(row.first+i);
                unsigned index=get<uint16_t>(origin+vb,k);
                if(index<row.sub || index-row.sub>=row.count)return {Fault::Index,j,k,index};
            }
        }
        return {};
    }
};
inline Layout decode(Span file) {
    if(file.size()<320 || memcmp(file.data(),"MOD\0\xed\0",6))return {};
    auto f=Addr(file.data());
    auto count=get<uint16_t>(f,8);
    auto table=get<uint64_t>(f,72),v=get<uint64_t>(f,80),i=get<uint64_t>(f,88),tail=get<uint64_t>(f,96);
    auto indices=2ull*get<unsigned>(f,16);
    if(!count || count>8192 || table<320 || table>v || v>=i || i>=tail || tail>file.size() ||
       uint64_t(count)*80>v-table || tail-v>maxGeometry || !indices || indices>tail-i ||
       tail-i-indices>3 || get<unsigned>(f,24)!=i-v)return {};
    Layout out{unsigned(i-v),unsigned(indices)};
    unsigned long long work=0;
    for(unsigned n=0;n<count;++n){
        Row row=rowAt(f+table+80ull*n);
        if(!row.count || row.stride<12 || row.sub>65535 || row.base>0x7fffffff ||
           row.start()+size_t(row.count)*row.stride>out.vb ||
           (uint64_t(row.first)+row.indices)*2>out.ib)return {};
        work+=size_t(row.count)*row.stride+2ull*row.indices;
        if(work>4ull*out.total())return {};
        float peak=0;
        auto pos=row.start();
        for(unsigned j=0;j<row.count;++j,pos+=row.stride)for(unsigned a=0;a<12;a+=4){
            float value=get<float>(f+v,pos+a);
            if(!std::isfinite(value))return {};
            peak=std::max(peak,std::abs(value));
        }
        // A large authored accessory is legal. Leave a wide margin for
        // normal expression/cloth deformation relative to its own neutral row.
        row.limit=std::max(1024.f,peak*8.f+128.f);
        out.rows.push_back(row);
    }
    if(out.inspect(file.subspan(v,out.total())).state!=Fault::Clean)return {};
    uint64_t id=1469598103934665603ull;
    for(auto b:file.first(tail))id=(id^b)*1099511628211ull;
    out.stamp=id;
    return out;
}
inline bool allowedPath(std::string_view name){
    if(name.size()>100 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_\\")!=name.npos)return false;
    constexpr std::string_view prefix="plugins\\worldmakeover\\cache\\";
    if(name.starts_with(prefix))
        return name.size()==prefix.size()+16 && name.substr(prefix.size()).find_first_not_of("0123456789abcdef")==name.npos;
    return name.starts_with("pl\\f_equip\\pl") || name.starts_with("pl\\m_equip\\pl");
}
inline Layout loadLayout(const fs::path& root,const std::string& name) {
    if(!allowedPath(name))return {};
    std::ifstream f(root/(name+".mod3"),std::ios::binary|std::ios::ate);
    if(!f || f.tellg()<320)return {};
    const uint64_t size=uint64_t(f.tellg());
    f.seekg(96);uint64_t tail{};
    if(!f.read(reinterpret_cast<char*>(&tail),8) || tail<320 || tail>size || tail>maxGeometry+16ull*1024*1024)return {};
    Bytes data(size_t(tail),0);f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(data.data()),std::streamsize(tail)))return {};
    return decode(data);
}
} // namespace wm::mesh
