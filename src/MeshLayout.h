#pragma once
#include "MeshRecovery.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <span>

// MOD3 v237 on Steam 421810. Compare geometry, not presentation (material,
// visibility, LOD or appended key data). A byte difference alone is legal.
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
    unsigned weight{}; // validated packed four-weight layout, or unknown
    size_t start()const{return offset+(size_t(sub)+base)*stride;}
};
inline Row rowAt(Addr row) {
    return {get<uint16_t>(row,2),get<uint8_t>(row,14),get<unsigned>(row,16),
        get<unsigned>(row,20),get<unsigned>(row,28),get<unsigned>(row,32),get<unsigned>(row,36)};
}
struct Fault {
    enum State { Clean, Position, Index, Invalid, Stretch, Link, Joint } state=Clean;
    unsigned row{},offset{},bits{};
    unsigned original{};
    bool exact{};
    // Only retain a short fingerprint of the affected data, not raw GPU
    // bytes. Nearby animated attributes must not change the fault identity.
    unsigned window{},changed{},before{},after{};
    bool operator==(const Fault& f)const{
        return state==f.state && row==f.row && offset==f.offset && bits==f.bits && original==f.original;
    }
    bool bad()const{return state!=Clean && state!=Invalid;}
    bool index()const{return state==Index || state==Link;}
};
inline unsigned influence(unsigned weights,unsigned k){
    if(k<3)return (weights>>(k*10))&1023;
    auto sum=(weights&1023)+((weights>>10)&1023)+((weights>>20)&1023);
    return sum<1023 ? 1023-sum : 0; // independent rounding can exceed full weight
}
inline double edge2(Addr a,Addr b){
    double len=0;
    for(unsigned i=0;i<12;i+=4){
        double d=double(get<float>(a,i))-get<float>(b,i);
        len+=d*d;
    }
    return len;
}
struct Layout {
    unsigned vb{},ib{};
    uint64_t stamp{};
    std::vector<Row> rows;
    unsigned joints{};
    Bytes reference; // owned by one asynchronous job, not by each wearer
    unsigned total()const {return vb+ib;}
    void fingerprint(Span data,Fault& fault)const {
        if(!fault.bad() || data.size()!=total() || reference.size()!=total())return;
        unsigned base=fault.index()?vb:0,len=fault.index()?ib:vb;
        if(fault.offset>=len)return;
        unsigned begin=fault.offset>32?fault.offset-32:0;
        fault.window=std::min(len-begin,64u);
        fault.before=fault.after=2166136261u;
        for(unsigned i=0;i<fault.window;++i){
            auto k=base+begin+i;
            fault.changed+=reference[k]!=data[k];
            fault.before=(fault.before^reference[k])*16777619u;
            fault.after=(fault.after^data[k])*16777619u;
        }
    }
    Fault relative(Addr live,unsigned j)const {
        auto& row=rows[j];
        const auto start=row.start();
        auto rest=Addr(reference.data());
        auto vertex=[&](unsigned k){return start+size_t(k-row.sub)*row.stride;};
        auto at=[&](Addr p,unsigned k){return unsigned(get<uint16_t>(p+vb,2ull*k));};
        // All indices and coordinates on both sides have passed the absolute
        // bounds pass. Only consider vertices actually used by a full triangle.
        for(unsigned i=0;i+2<row.indices;i+=3){
            for(unsigned e=0;e<3;++e){
                auto a=row.first+i+e,b=row.first+i+(e+1)%3;
                auto k=at(live,a),l=at(live,b),ka=at(rest,a),lb=at(rest,b);
                auto p=vertex(k),q=vertex(l);
                if(row.weight){
                    auto w=p+row.weight;
                    auto weights=get<unsigned>(live,w);
                    for(unsigned t=0;t<4;++t){
                        auto pos=w+4+t;
                        unsigned id=get<uint8_t>(live,pos);
                        if(id>=joints && influence(weights,t) && get<uint8_t>(rest,pos)<joints)
                            return {Fault::Joint,j,unsigned(pos),id,get<uint8_t>(rest,pos)};
                    }
                }
                // A seam split, expression, rigid displacement or a reordered
                // triangle alone does not imply corruption. Look for a newly
                // long edge compared with this exact authored edge.
                auto len=edge2(live+p,live+q);
                if(len<=32.*32.)continue;
                auto prior=edge2(rest+vertex(ka),rest+vertex(lb));
                if(len<=prior*64.)continue;
                if(k!=ka || l!=lb){
                    // The wrong link must already span distant rest vertices.
                    if(edge2(rest+p,rest+q)>std::max(32.*32.,prior*64.))
                        return k!=ka?Fault{Fault::Link,j,2*a,k,ka}:Fault{Fault::Link,j,2*b,l,lb};
                }else if(len>96.*96.){
                    size_t pos=p;double peak=0;
                    for(auto v:{p,q})for(unsigned x=0;x<12;x+=4){
                        auto delta=std::abs(double(get<float>(live,v+x))-get<float>(rest,v+x));
                        if(delta>peak){peak=delta;pos=v+x;}
                    }
                    return {Fault::Stretch,j,unsigned(pos),get<unsigned>(live,pos),get<unsigned>(rest,pos)};
                }
            }
        }
        return {};
    }
    Fault inspect(Span data)const {
        if(data.size()!=total() || rows.empty())return {Fault::Invalid};
        Addr origin=Addr(data.data());
        auto rest=reference.empty()?Addr{}:Addr(reference.data());
        if(!reference.empty() && reference.size()!=total())return {Fault::Invalid};
        if(rest && !memcmp(data.data(),reference.data(),total()))return {Fault::Clean,0,0,0,0,true};
        for(unsigned j=0;j<rows.size();++j){
            auto& row=rows[j];
            if(!row.indices)continue;
            auto v=row.start();
            for(unsigned i=0;i<row.count;++i,v+=row.stride){
                for(unsigned a=0;a<12;a+=4){
                    float x=get<float>(origin,v+a);
                    if(!std::isfinite(x)||std::abs(x)>row.limit)
                        return {Fault::Position,j,unsigned(v+a),get<unsigned>(origin,v+a),rest?get<unsigned>(rest,v+a):0};
                }
            }
            for(unsigned i=0;i<row.indices;++i){
                unsigned k=2*(row.first+i);
                unsigned index=get<uint16_t>(origin+vb,k);
                if(index<row.sub || index-row.sub>=row.count)
                    return {Fault::Index,j,k,index,rest?unsigned(get<uint16_t>(rest+vb,k)):0};
            }
            if(rest && (memcmp(data.data()+row.start(),reference.data()+row.start(),size_t(row.count)*row.stride) ||
                        memcmp(data.data()+vb+2ull*row.first,reference.data()+vb+2ull*row.first,2ull*row.indices))){
                auto f=relative(origin,j);
                if(f.bad())return f;
            }
        }
        return {};
    }
};
inline Layout decode(Span file,Bytes* owned=nullptr) {
    if(file.size()<320 || memcmp(file.data(),"MOD\0\xed\0",6))return {};
    auto f=Addr(file.data());
    auto count=get<uint16_t>(f,8);
    auto table=get<uint64_t>(f,72),v=get<uint64_t>(f,80),i=get<uint64_t>(f,88),tail=get<uint64_t>(f,96);
    auto indices=2ull*get<unsigned>(f,16);
    if(!count || count>8192 || table<320 || table>v || v>=i || i>=tail || tail>file.size() ||
       uint64_t(count)*80>v-table || tail-v>maxGeometry || !indices || indices>tail-i ||
       tail-i-indices>3 || get<unsigned>(f,24)!=i-v)return {};
    Layout out{unsigned(i-v),unsigned(indices)};
    out.joints=get<uint16_t>(f,6);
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
        auto format=get<unsigned>(f+table+80ull*n,24);
        if(out.joints && out.joints<=255){
            if((format==0x3c730760 && row.stride==36) || (format==0xf637401c && row.stride==32))row.weight=24;
            if(format==0xb2fc0083 && row.stride==40)row.weight=28;
        }
        out.rows.push_back(row);
    }
    if(out.inspect(file.subspan(v,out.total())).state!=Fault::Clean)return {};
    uint64_t id=1469598103934665603ull;
    for(auto b:file.first(tail))id=(id^b)*1099511628211ull;
    out.stamp=id;
    if(owned && owned->data()==file.data() && owned->size()==file.size()){
        std::memmove(owned->data(),owned->data()+v,out.total());
        owned->resize(out.total());
        out.reference=std::move(*owned);
    }else out.reference.assign(file.begin()+v,file.begin()+v+out.total());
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
    return decode(data,&data);
}
} // namespace wm::mesh
