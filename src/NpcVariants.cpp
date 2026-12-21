#include "HotFiles.h"
#include "Makeover.h"
#include "NpcVariants.h"
#include "NpcLive.h"
#include "WorldDiffParts.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <string_view>

namespace wm {
namespace {
constexpr char prefix[]="plugins\\worldmakeover\\cache\\";
using Bytes=std::vector<unsigned char>;

std::string scopeOf(const std::string& path) {
    if(!(path.starts_with("pl\\f_equip\\pl") || path.starts_with("pl\\m_equip\\pl")) ||
       path.size()<=21 || path[21]!='\\') return {};
    auto scope=path.substr(11,10);
    if(scope[5]!='_' || scope.substr(2,3).find_first_not_of("0123456789")!=scope.npos ||
       scope.find_first_not_of("0123456789",6)!=scope.npos) return {};
    return scope;
}
std::mutex companionLock;
// Node strings remain valid for the entire game session, including async loads.
std::map<std::string,std::string> companions;
struct BadData {};
void require(bool yes) { if(!yes) throw BadData{}; }
uint64_t hashBytes(const void* data,size_t size,uint64_t seed=1469598103934665603ull) {
    const auto* b=static_cast<const unsigned char*>(data);
    for(size_t i=0;i<size;i++) seed=(seed^b[i])*1099511628211ull;
    return seed;
}
uint32_t nameHash(const std::string& name) {
    uint32_t crc=0xffffffff;
    for(unsigned char c:name) {crc^=c;for(int i=0;i<8;i++) crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));}
    return crc;
}
struct Mesh {uint16_t vertices,group,material,lod;uint32_t indices;};
struct Geometry {
    size_t offset{};
    std::vector<uint32_t> materials;
    std::vector<Mesh> meshes;
    uint64_t stamp{};
};
template<class T>T field(const Bytes& bytes,size_t at) {
    require(at<=bytes.size() && sizeof(T)<=bytes.size()-at);
    T v;memcpy(&v,bytes.data()+at,sizeof(v));return v;
}
Geometry geometry(const Bytes& bytes) {
    require(bytes.size()>=320 && !memcmp(bytes.data(),"MOD\0",4) && field<uint16_t>(bytes,4)==237);
    auto count=field<uint16_t>(bytes,8),names=field<uint16_t>(bytes,10);
    auto table=field<uint64_t>(bytes,0x40),rows=field<uint64_t>(bytes,0x48);
    require(count && names && table>=320 && rows>=320 && table<=bytes.size() && rows<=bytes.size() &&
            names<=(bytes.size()-table)/128 && count<=(bytes.size()-rows)/80);
    Geometry g;g.offset=rows;
    std::ostringstream signature;
    for(unsigned i=0;i<names;i++) {
        const char* p=reinterpret_cast<const char*>(bytes.data()+table+128*i);
        size_t len=strnlen_s(p,128);require(len<128);
        std::string name(p,len);auto hash=nameHash(name);g.materials.push_back(hash);
        signature<<std::quoted(name)<<' '<<hash<<'\n';
    }
    for(unsigned i=0;i<count;i++) {
        size_t p=rows+i*80;
        Mesh m{field<uint16_t>(bytes,p+2),field<uint16_t>(bytes,p+4),field<uint16_t>(bytes,p+6),
               field<uint16_t>(bytes,p+8),field<uint32_t>(bytes,p+32)};
        require(m.material<names);g.meshes.push_back(m);
        signature<<i<<' '<<m.material<<' '<<m.group<<' '<<m.vertices<<' '<<m.indices<<' '<<m.lod<<'\n';
    }
    auto text=signature.str();g.stamp=hashBytes(text.data(),text.size());return g;
}
// Some authors reuse a single MRL3 across the entire outfit and give MOD3
// materials numbered names. Follow just the bound color texture of each
// material. The texture list alone says nothing about which part owns a face.
using TextureHints=std::map<uint32_t,uint8_t>;
uint8_t textureHint(std::string_view path) {
    const auto split=path.find_last_of("\\/");
    std::string leaf(path.substr(split==path.npos?0:split+1));
    for(auto& c:leaf)if(c>='A' && c<='Z')c=char(c+('a'-'A'));
    std::string_view key=leaf;
    if(key.ends_with(".tex"))key.remove_suffix(4);
    for(std::string_view suffix:{"_bm","_alb","_albedo","_basecolor","_diffuse"}){
        if(key.ends_with(suffix)){key.remove_suffix(suffix.size());break;}
    }
    if(key=="face")return VariantGeometry::Face;
    if(key=="hair")return VariantGeometry::Hair;
    if(key=="body")return VariantGeometry::Body;
    return 0;
}
TextureHints parseMaterialHints(const Bytes& bytes) {
    require(bytes.size()>=40 && !memcmp(bytes.data(),"MRL\0",4) && field<uint32_t>(bytes,4)==12);
    const auto materials=field<uint32_t>(bytes,16),textures=field<uint32_t>(bytes,20);
    const auto textureTable=field<uint64_t>(bytes,24),materialTable=field<uint64_t>(bytes,32);
    require(materials && materials<=8192 && textures && textures<=32768 &&
            textureTable>=40 && textureTable<=bytes.size() && textures<=(bytes.size()-textureTable)/272 &&
            materialTable>=textureTable+272ull*textures && materialTable<=bytes.size() &&
            materials<=(bytes.size()-materialTable)/56);
    TextureHints hints;
    for(unsigned i=0;i<materials;++i){
        const auto row=materialTable+56ull*i;
        const auto hash=field<uint32_t>(bytes,row+4);
        const auto size=field<uint32_t>(bytes,row+16);
        const auto bindings=8u*field<uint16_t>(bytes,row+22);
        const auto offset=field<uint64_t>(bytes,row+48);
        uint8_t hint=0;
        if(bindings && bindings%16==0 && bindings<=size && bindings<=16384 &&
           offset>=materialTable+56ull*materials && offset<=bytes.size() && size<=bytes.size()-offset){
            for(unsigned j=0;j<bindings;j+=16){
                const auto p=offset+j;
                // Texture resource (type 2), base color slot, one-based index.
                if((bytes[p]&15)!=2 || field<uint32_t>(bytes,p+4)!=0x52ad9000u)continue;
                if(hint){hint=0;break;}
                const auto index=field<uint32_t>(bytes,p+8);
                if(!index || index>textures)break;
                const auto raw=reinterpret_cast<const char*>(bytes.data()+textureTable+272ull*(index-1)+16);
                const size_t n=strnlen_s(raw,256);
                if(n<256)hint=textureHint({raw,n});
                if(!hint)break;
            }
        }
        auto [it,fresh]=hints.emplace(hash,hint);
        if(!fresh && it->second!=hint)it->second=0;
    }
    return hints;
}
TextureHints materialHints(const fs::path& file) {
    // Optional metadata. Never reject a working MOD3 or WDP on a missing,
    // packed, incomplete or unsupported material library.
    std::ifstream f(file,std::ios::binary|std::ios::ate);
    if(!f)return {};
    const std::streamoff size=f.tellg();
    if(size<40 || size>16*1024*1024)return {};
    Bytes bytes(static_cast<size_t>(size));
    if(!f.seekg(0).read(reinterpret_cast<char*>(bytes.data()),size))return {};
    try{return parseMaterialHints(bytes);}catch(const BadData&){return {};}
}
// A MOD's slot name is not a guarantee of what it actually draws. Some sets
// put the hair in body, the face and torso in arm, and a dummy triangle in helm.
// Inspect only geometry that survives the item's own WDP, on the worker thread.
VariantGeometry inspectGeometry(const Bytes& bytes,const Geometry& g,const TextureHints& textures) {
    VariantGeometry info{g.stamp,std::vector<uint8_t>(g.meshes.size())};
    auto table=field<uint64_t>(bytes,0x40);
    using F=VariantGeometry;
    for(size_t i=0;i<g.meshes.size();i++) {
        auto& m=g.meshes[i];
        if(m.vertices<=3 || !field<uint32_t>(bytes,g.offset+80*i+32)) continue;
        auto& flags=info.traits[i];flags=F::Large;
        auto raw=reinterpret_cast<const char*>(bytes.data()+table+128*m.material);
        std::string name(raw,strnlen_s(raw,128));
        std::string lower=name;
        for(auto& c:lower) if(c>='A' && c<='Z') c=char(c+('a'-'A'));
        auto token=[&](std::string_view word,bool prefixOnly=false) {
            size_t pos=lower.find(word);
            if(pos==lower.npos) return false;
            auto letter=[&](size_t k) {return lower[k]>='a' && lower[k]<='z';};
            size_t end=pos+word.size();
            return (!pos || !letter(pos-1) || (name[pos]!=lower[pos] && name[pos-1]==lower[pos-1])) &&
                (prefixOnly || end==name.size() || !letter(end) || name[end]!=lower[end]);
        };
        const auto binding=textures.find(g.materials[m.material]);
        const unsigned hint=binding==textures.end()?0:binding->second;
        const bool hair=token("hair",true) || hint==F::Hair;
        if(m.vertices>=64 && hair && !token("hairpin",true) && !token("hairclip",true) &&
           !token("hairband",true) && !token("hairtie",true)) flags|=F::Hair;
        if(m.vertices>=128 && (token("face") || hint==F::Face) && !token("mask",true) &&
           !token("paint",true) && !token("decal",true) && !token("guard",true)) flags|=F::Face;
        if(m.vertices>=1000 && (token("body") || hint==F::Body)) flags|=F::Body;
        if(!hair && !token("headdress",true) && !token("ear",true)) flags|=F::Other;
    }
    return info;
}
// When there is no matching preset we only need the two small header tables.
// No texture, vertex or index buffers are copied onto the game's frame thread.
Bytes readTables(const fs::path& file,uintmax_t size) {
    require(size>=320);
    std::ifstream in(file,std::ios::binary);
    Bytes bytes(320);
    require(bool(in.read(reinterpret_cast<char*>(bytes.data()),bytes.size())));
    const auto tb=field<uint64_t>(bytes,0x40),mesh=field<uint64_t>(bytes,0x48);
    constexpr size_t limit=16*1024*1024;
    require(tb<=limit && mesh<=limit);
    auto len=std::max(tb+128ull*field<uint16_t>(bytes,10),mesh+80ull*field<uint16_t>(bytes,8));
    require(len>=320 && len<=size && len<=limit);
    bytes.resize(static_cast<size_t>(len));
    require(bool(in.read(reinterpret_cast<char*>(bytes.data())+320,len-320)));
    return bytes;
}
FaceMesh visibleFace(const Geometry& g,const VariantGeometry& info,std::span<const uint8_t> mask){
    if(g.meshes.size()!=info.traits.size() || (!mask.empty() && mask.size()!=g.meshes.size()))return {};
    for(unsigned i=0;i<g.meshes.size();i++){
        if(!(info.traits[i]&VariantGeometry::Face) || (!mask.empty() && mask[i]))continue;
        auto& m=g.meshes[i];
        return {unsigned(g.meshes.size()),i,m.indices,m.vertices,m.group,m.material,m.lod};
    }
    return {};
}
PieceLook readAppearance(const fs::path& file,uintmax_t size,FaceMesh* face=nullptr) {
    auto bytes=readTables(file,size);
    auto material=file;material.replace_extension(".mrl3");
    auto g=geometry(bytes);
    auto info=inspectGeometry(bytes,g,materialHints(material));
    if(face)*face=visibleFace(g,info,{});
    return info.look({});
}
struct Ruleset {
    std::set<unsigned> hiddenMeshes,shownMeshes,hiddenMaterials;
    bool hides(unsigned index,unsigned material) const {
        return !shownMeshes.contains(index)&&(hiddenMeshes.contains(index)||hiddenMaterials.contains(material));
    }
};
struct Group {
    bool main{},global{};unsigned motion{};
    uint64_t stamp{};
    std::set<unsigned> members;
    uint64_t defaultId{};
    bool hasDefault{};
    Ruleset working,defaults;
};
struct Profile {
    uint64_t stamp{};
    bool source{},document{};
    std::map<unsigned,std::array<unsigned,4>> bindings;
    std::map<uint64_t,Group> groups;
    // A valid set preset can intentionally omit a piece, notably an empty helmet.
    bool listed() const { return stamp || !bindings.empty(); }
    bool matches(const Geometry& g) const {
        if(stamp)return stamp==g.stamp;
        if(bindings.size()!=g.meshes.size())return false;
        for(unsigned i=0;i<g.meshes.size();i++){
            auto& m=g.meshes[i];auto it=bindings.find(i);
            if(it==bindings.end()||it->second!=std::array<unsigned,4>{g.materials[m.material],m.vertices,m.indices,m.lod})return false;
        }
        return !bindings.empty();
    }
    bool hides(unsigned index,unsigned material,uint64_t modelStamp) const {
        const Group *main=nullptr,*owner=nullptr,*motion=nullptr;
        for(auto& [id,g]:groups){
            if(g.main)main=&g;
            else if(g.motion){if(g.stamp==modelStamp&&g.members.contains(index))motion=&g;}
            else if(g.members.contains(material)){
                if(g.global){if(g.working.hides(index,material))return true;}
                else owner=&g;
            }
        }
        const auto* effective=motion?motion:owner?owner:main;
        return effective && effective->working.hides(index,material);
    }
};
Profile readProfile(std::istream& input,const std::string& scope,const std::string& path,bool startup=false) {
    Profile p;std::string line,tag,model,name;
    unsigned format=0,doc=0,expected=0,entries=0;
    while(std::getline(input,line)){
        require(line.size()<=1048576);
        std::istringstream row(line);
        if(!(row>>tag))continue;
        if(doc){
            require(++entries<=200000);
            // WorldDiff equipment snapshots with a ROWS header are committed
            // only once all declared non-empty records have a final newline.
            if(expected)require(entries<=expected && !input.eof());
        }
        // Formats 150/151 add shape libraries and shape members only.
        // Count those rows for snapshot integrity. WorldDiff owns their values.
        if(!format){
            constexpr unsigned known[]={104,107,108,109,110,115,117,122,128,140,141,142,143,144,149,150,151};
            require(tag=="WorldDiffProfile" && bool(row>>format) && std::find(std::begin(known),std::end(known),format)!=std::end(known));
        }else if(!p.document){
            if(tag=="SOURCE"){require(!p.source && bool(row>>std::quoted(name)) && name==scope);p.source=true;}
            else if(tag=="STAMP"){uint64_t stamp;require(bool(row>>std::quoted(model)>>stamp));if(model==path){require(!p.stamp&&stamp);p.stamp=stamp;}}
            else if(tag=="MESH"){
                unsigned index,hash,ordinal,vertices,indices,lod;
                require(bool(row>>std::quoted(model)>>index>>hash>>ordinal>>vertices>>indices>>lod));
                if(model==path)require(p.bindings.emplace(index,std::array<unsigned,4>{hash,vertices,indices,lod}).second);
            }else if(tag=="DOCUMENT")p.document=true;
        }else if(!doc){
            constexpr unsigned known[]={103,104,107,108,109,110,115,117,122,128,142,143,144,149,150,151};
            require((tag=="WorldDiffEquipment"||tag=="WorldDiffInternal")&&bool(row>>doc)&&std::find(std::begin(known),std::end(known),doc)!=std::end(known));
            if(tag=="WorldDiffEquipment"){
                std::string marker,extra;
                if(row>>marker)require(marker=="ROWS" && bool(row>>expected) && expected &&
                    expected<=200000 && !(row>>extra));
            }
        }else if(tag=="GROUP"){
            uint64_t id,selected,def;Group g;
            require(bool(row>>id>>std::quoted(name)>>std::quoted(model)>>g.main>>g.global>>selected>>def) && model==scope);
            g.defaultId=def;
            if(doc>=142)require(bool(row>>g.motion) && g.motion<=(doc>=149?3u:2u));
            if(doc>=149){
                int motionId{};
                require(bool(row>>motionId) && (g.motion==3?(motionId>=0 && motionId<=65535):motionId==-1));
            }
            require(!g.motion || (!g.main && !g.global));
            require(id && p.groups.size()<2048 && p.groups.emplace(id,std::move(g)).second);
        }else if(tag=="PRESET"){
            uint64_t id,preset;
            require(bool(row>>id>>preset>>std::quoted(name)) && preset && p.groups.contains(id));
            auto& group=p.groups.at(id);
            if(preset==group.defaultId){require(!group.hasDefault);group.hasDefault=true;}
        }else if(tag=="MEMBER"||tag=="MESHSTAMP"||tag=="RULE"){
            uint64_t id;require(bool(row>>id)&&p.groups.contains(id));
            auto& g=p.groups.at(id);
            if(tag=="MEMBER"){
                unsigned member;bool mesh=false;
                require(bool(row>>std::quoted(model)>>member));if(doc>=142)require(bool(row>>mesh));
                if(model==path){require(mesh==(g.motion!=0));g.members.insert(member);}
            }else if(tag=="MESHSTAMP"){
                uint64_t stamp;require(bool(row>>std::quoted(model)>>stamp));if(model==path)g.stamp=stamp;
            }else{
                uint64_t preset;bool shown,mesh;unsigned value;
                require(bool(row>>preset>>shown>>mesh>>std::quoted(model)>>value));
                if(model!=path || (preset && (!startup || preset!=g.defaultId)))continue;
                auto& target=preset?g.defaults:g.working;
                if(mesh)(shown?target.shownMeshes:target.hiddenMeshes).insert(value);
                else if(!shown)target.hiddenMaterials.insert(value);
            }
        }
    }
    require((!expected || entries==expected) && input.eof()&&p.source&&p.document&&doc&&std::count_if(p.groups.begin(),p.groups.end(),[](auto& v){return v.second.main;})==1);
    // WorldDiff ReadDocument applies each group's declared startup preset,
    // even if it contains no RULE for this part. Missing IDs keep working rules.
    if(startup)for(auto& [id,g]:p.groups)if(g.hasDefault)std::swap(g.working,g.defaults);
    return p;
}

struct FileTime {
    fs::file_time_type stamp{};uintmax_t size{};bool present{};
    bool operator==(const FileTime&) const=default;
};
FileTime fileTime(const fs::path& p) {
    std::error_code ec;auto stamp=fs::last_write_time(p,ec);
    if(ec)return {};
    auto size=fs::file_size(p,ec);return ec?FileTime{}:FileTime{stamp,size,true};
}
// Capture at plugin startup, never at first NPC appearance. A preset can
// be edited minutes before the NPC wearing its equipment is first loaded.
std::map<std::string,FileTime> initialProfiles;
bool initial(const std::string& scope,const FileTime& revision){
    auto it=initialProfiles.find(scope);
    return it!=initialProfiles.end() && revision.present && it->second==revision;
}
std::atomic<bool> refreshPending{};
struct Revision {FileTime profile,model,material;bool enabled{},bridge{};HeadPolicy head{};uint64_t outfit{};bool customPortrait{};bool operator==(const Revision&) const=default;};
bool enabled(const fs::path& root) {
    std::ifstream in(root/L"Settings.cfg");if(!in)return true;
    std::string magic,tag;unsigned version;bool active;
    return bool(in>>magic>>version>>tag>>active)&&magic=="WorldDiffSettings"&&tag=="SET"&&active;
}
void writeModel(const fs::path& target,const Bytes& bytes) {
    auto temp=target;temp+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    {std::ofstream out(temp,std::ios::binary|std::ios::trunc);
     out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());out.close();require(bool(out));}
    if(!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        std::error_code ec;fs::remove(temp,ec);throw BadData{};
    }
}
using Mask=std::vector<unsigned char>;
struct Plan {
    Geometry geometry;
    std::shared_ptr<const VariantGeometry> info;
    Mask saved,previous;
    // Only the static clothing choice follows the hunter. Leave the
    // actor-specific motion groups and their conditions to WorldDiff.
    Mask fixed;
};
VariantPiece planFor(const std::string& path,const fs::path& wdp,const Revision& rev,Plan& plan) {
    if(!rev.enabled)return {{},VariantState::Paused};
    if(!rev.profile.present)return {};
    if(!rev.model.present)return {{},VariantState::Mismatch};
    require(rev.profile.size && rev.profile.size<=8*1024*1024 && rev.model.size<=512u*1024*1024);
    std::ifstream input(wdp,std::ios::binary);require(bool(input));
    auto scope=scopeOf(path);
    const bool boot=initial(scope,rev.profile);
    auto profile=readProfile(input,scope,path,boot);
    auto bytes=readTables(nativeRoot/(path+".mod3"),rev.model.size);
    auto g=geometry(bytes);
    if(!profile.listed())return {{},VariantState::Unlisted};
    if(!profile.matches(g))return {{},VariantState::Mismatch};
    for(unsigned i=0;i<g.meshes.size();i++){
        plan.saved.push_back(profile.hides(i,g.materials[g.meshes[i].material],g.stamp));
        plan.fixed.push_back(std::any_of(profile.groups.begin(),profile.groups.end(),[&](auto& pair){
            auto& group=pair.second;
            return group.motion && group.stamp==g.stamp && group.members.contains(i);
        }));
    }
    if(boot){
        for(auto& [id,group]:profile.groups)if(group.hasDefault)std::swap(group.working,group.defaults);
        for(unsigned i=0;i<g.meshes.size();i++)
            plan.previous.push_back(profile.hides(i,g.materials[g.meshes[i].material],g.stamp));
        if(plan.previous==plan.saved)plan.previous.clear();
    }
    auto hints=rev.material.present?materialHints(nativeRoot/(path+".mrl3")):TextureHints{};
    plan.info=std::make_shared<VariantGeometry>(inspectGeometry(bytes,g,hints));
    auto look=plan.info->look({});
    plan.geometry=std::move(g);
    return {{},VariantState::Matched,0,look};
}
// Consume a decision only for this exact local piece. Never dereference
// game pointers on the worker. Keep saved decisions for unobserved meshes.
Mask liveMask(const std::string& path,const Plan& plan,const npcLive::Local& local,
              const npcLive::Shared* shared,DWORD now,bool confirmed=false){
    const auto& fallback=confirmed && !plan.previous.empty()?plan.previous:plan.saved;
    auto result=fallback;
    if(!shared || !shared->enabled || !npcLive::fresh(*shared,now) || shared->overflow || result.empty())return result;
    const auto& g=plan.geometry;
    const auto source=std::find_if(local.parts.begin(),local.parts.end(),[&](const auto& p){
        return p.path==path && p.resource && p.rows && p.count==result.size();
    });
    if(source==local.parts.end())return result;
    LONG count=shared->rowCount;
    if(count<1 || count>8192)return result;
    Mask seen(result.size());
    for(LONG j=0;j<count;++j){
        const auto& r=shared->rows[j];
        if(r.ready!=1 || r.resource!=source->resource || r.index>=source->count || plan.fixed[r.index])continue;
        DWORD tick=DWORD(r.lastTick);
        if(!r.hits || DWORD(now-tick)>220 || !r.originalVisible || r.query!=source->rows+80ull*r.index ||
           r.count!=source->count || r.materials!=g.materials.size() || std::strncmp(r.path,path.c_str(),sizeof(r.path)))continue;
        const auto& m=g.meshes[r.index];
        if(m.material!=r.material || m.group!=r.group || m.lod!=r.lod || r.hash!=g.materials[m.material])continue;
        const bool off=r.hide!=0;
        if(r.ready!=1 || DWORD(r.lastTick)!=tick)continue;
        // A slot transition can briefly leave two rows with the same resource.
        if(seen[r.index])result[r.index]=fallback[r.index];
        else result[r.index]=off;
        seen[r.index]=1;
    }
    return result;
}
VariantPiece render(const std::string& path,const Revision& revision,const Plan& plan,const Mask& mask) {
    auto original=nativeRoot/(path+".mod3");
    Bytes bytes(static_cast<size_t>(revision.model.size));
    std::ifstream file(original,std::ios::binary);require(bool(file.read(reinterpret_cast<char*>(bytes.data()),bytes.size())));
    auto g=geometry(bytes);
    require(g.stamp==plan.geometry.stamp && mask.size()==g.meshes.size());
    unsigned hidden=0;
    for(unsigned i=0;i<g.meshes.size();i++){
        if(mask[i]){
            // Each MOD3 row owns its index count. Keep all buffers, offsets, bones and material IDs intact.
            std::fill_n(bytes.begin()+g.offset+i*80+32,4,static_cast<unsigned char>(0));hidden++;
        }
    }
    // Keep the private-model path consistent with the live WorldDiff path.
    require(plan.info && plan.info->traits.size()==mask.size());
    const auto look=plan.info->look(mask);
    if(!hidden)return {{},VariantState::Matched,0,look};
    uint64_t digest=hashBytes(bytes.data(),bytes.size());
    // Archive extractors often restore the original timestamps. Include
    // the bytes we will actually publish, including an unchanged-size MRL3.
    Bytes material;
    if(revision.material.present){
        require(revision.material.size && revision.material.size<=64*1024*1024);
        material.resize(size_t(revision.material.size));
        std::ifstream in(nativeRoot/(path+".mrl3"),std::ios::binary);
        require(bool(in.read(reinterpret_cast<char*>(material.data()),material.size())));
        digest=hashBytes(material.data(),material.size(),digest);
    }
    digest=hashBytes(path.data(),path.size(),digest);
    std::ostringstream id;id<<std::hex<<std::setw(16)<<std::setfill('0')<<digest;
    // MT resource names have a fixed-sized name field. Never append the original
    // equipment hierarchy to this path; the short alias also works for packed MRL3s.
    std::string alias=std::string(prefix)+id.str();
    static_assert(sizeof(prefix)+16+5<64);
    {std::lock_guard guard(companionLock);companions.try_emplace(alias,path);}
    const auto dest=nativeRoot/(alias+".mod3");
    fs::create_directories(dest.parent_path());
    auto publishFile=[](const fs::path& target,const Bytes& data){
        if(fs::exists(target) && fs::file_size(target)==data.size()){
            std::ifstream in(target,std::ios::binary);
            std::array<unsigned char,16384> block;
            size_t pos=0;
            while(pos<data.size()){
                auto n=std::min(data.size()-pos,block.size());
                if(!in.read(reinterpret_cast<char*>(block.data()),n) ||
                   std::memcmp(data.data()+pos,block.data(),n))break;
                pos+=n;
            }
            if(pos==data.size())return;
        }
        writeModel(target,data);
    };
    if(!material.empty())publishFile(nativeRoot/(alias+".mrl3"),material);
    publishFile(dest,bytes);
    return {alias,VariantState::Matched,hidden,look};
}
struct Cached {VariantPiece value{{},VariantState::Loading};ULONGLONG requested{};uint64_t outfit{};};
std::mutex cacheLock;
std::map<std::string,Cached> cache;
struct Watch {
    Revision rev{};
    bool valid{},failed{};
    ULONGLONG checked{},retry{},seen{};
    Plan plan;
    Mask applied,candidate;
    VariantPiece value;
};
struct Update {std::string path;VariantPiece piece;uint64_t outfit{};};
HeadPolicy headVeto(const std::string& path){
    if(path.find("\\helm\\")==std::string::npos)return {};
    std::ifstream file(nativeRoot/(path+".evhl"),std::ios::binary|std::ios::ate);
    if(!file)return {};
    auto length=file.tellg();
    uint8_t header[100]{};
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(header),sizeof(header)))return {false,false,true};
    return headPolicy(header,static_cast<uint64_t>(length));
}
struct Watcher {
    const fs::path root=nativeRoot/L"plugins/WorldDiff";
    std::map<std::string,Watch> watched;
    // Reapplying the previous session's choice can produce identical WDP
    // bytes. WorldDiff skips that write. Keep a verified match in memory
    // across off-screen periods, never across a new game process.
    std::set<std::string> confirmed;
    npcLive::Connection connection;
    ULONGLONG nextDisk{};
    bool enabledDisk=true;
    Revision revision(const std::string& path,const fs::path& preset,bool active) const {
        Revision r{fileTime(preset),fileTime(nativeRoot/(path+".mod3")),fileTime(nativeRoot/(path+".mrl3")),active,active && parts::supported(path),headVeto(path),hot::revision(path)};
        if(r.head.hideFace)if(auto row=hunter::costume(scopeOf(path))){
            // Dedicated face replacements (including keyed ones) own that slot.
            std::error_code ec;
            r.customPortrait=fs::exists(nativeRoot/(hunter::facePath(row->sex,row->face)+".mod3"),ec) || bool(ec);
        }
        return r;
    }
    void poll(const std::vector<std::string>& paths,ULONGLONG now,const npcLive::Shared* live,const npcLive::Local& local) {
        if(now>=nextDisk){enabledDisk=enabled(root);nextDisk=now+90;}
        bool active=live?live->enabled!=0:enabledDisk;
        std::vector<Update> changes;
        for(const auto& path:paths){
            auto& w=watched[path];w.seen=now;
            if(w.failed && now<w.retry)continue;
            auto scope=scopeOf(path);
            auto preset=root/L"Presets"/(scope+".wdp");
            bool check=!w.valid || w.failed || w.rev.enabled!=active || now-w.checked>=75;
            auto rev=check?revision(path,preset,active):w.rev;
            if(check)w.checked=now;
            bool changed=!w.valid || w.failed || w.rev!=rev;
            // Distinguish a short replace window from deliberate removal.
            if(changed && !w.failed && w.valid && w.rev.profile.present && !rev.profile.present){
                w.failed=true;w.retry=now+110;continue;
            }
            try{
                Plan next;
                auto piece=changed?planFor(path,preset,rev,next):w.value;
                const Plan& plan=changed?next:w.plan;
                // The renderer needs intact index ranges for both sides of a transition.
                // Its authority is the final target, never the temporary visibility
                // of a mesh admitted for a fade-out.
                auto mask=rev.bridge?plan.saved:liveMask(path,plan,local,live,DWORD(now),confirmed.contains(path));
                if(!changed && mask==w.applied){w.candidate.clear();continue;}
                // Avoid baking a half-drawn frame while a preset is switching.
                if(!changed && mask!=w.candidate){w.candidate=std::move(mask);continue;}
                if(piece.state==VariantState::Matched){
                    if(rev.bridge){
                        piece.model.clear();
                        piece.hidden=unsigned(std::count(mask.begin(),mask.end(),uint8_t(1)));
                        piece.geometry=plan.info;
                        piece.baseline=std::make_shared<const Mask>(mask);
                        piece.look=plan.info->look(mask);
                    }else if(changed && w.valid && !w.rev.bridge && w.value.state==VariantState::Matched && mask==w.applied &&
                       w.rev.outfit==rev.outfit && w.rev.model==rev.model && w.rev.material==rev.material && w.plan.geometry.stamp==plan.geometry.stamp)
                        piece=w.value;
                    else if(!changed || std::find(mask.begin(),mask.end(),1)!=mask.end())
                        piece=render(path,rev,plan,mask);
                    if(plan.info)piece.faceMesh=visibleFace(plan.geometry,*plan.info,mask);
                }else if(rev.model.present){
                    try{piece.look=readAppearance(nativeRoot/(path+".mod3"),rev.model.size,&piece.faceMesh);}
                    catch(const std::exception&){} catch(const BadData&){}
                }
                if(revision(path,preset,active)!=rev){w.checked=0;continue;}
                piece.head=rev.head;
                piece.customPortrait=rev.customPortrait;
                piece.looseModel=rev.model.present;
                const bool publish=!w.valid || w.rev.outfit!=rev.outfit || piece.head!=w.value.head || piece.model!=w.value.model || piece.state!=w.value.state ||
                    piece.hidden!=w.value.hidden || piece.look!=w.value.look || piece.baseline!=w.value.baseline ||
                    piece.looseModel!=w.value.looseModel || piece.faceMesh!=w.value.faceMesh ||
                    piece.customPortrait!=w.value.customPortrait;
                if(!initial(scope,rev.profile) || (piece.state==VariantState::Matched && mask==plan.saved))
                    confirmed.erase(path);
                else if(!changed && !plan.previous.empty() && mask==plan.previous)
                    confirmed.insert(path);
                if(changed)w.plan=std::move(next);
                w.rev=rev;w.failed=false;w.valid=true;w.value=piece;
                w.applied=std::move(mask);w.candidate.clear();
                if(publish){
                    changes.push_back({path,piece,rev.outfit});
                    auto source=!changed || w.applied!=w.plan.saved?"live":initial(scope,rev.profile)?"startup":"working";
                    log("NPC WDP "+path+" state="+std::to_string(int(piece.state))+" hidden="+std::to_string(piece.hidden)+
                        " source="+source+" face="+std::to_string(piece.look.face)+" hair="+std::to_string(piece.look.hair)+" evhlHide="+std::to_string(piece.head.hideFace)+" hairHide="+std::to_string(piece.head.hideHair));
                }
            }catch(...){
                // Never publish partial files or turn a temporary read failure
                // into a permanent revision. Retain the last good outfit.
                if(!w.failed)log("NPC WDP retry "+path);
                if((!w.valid || w.rev.outfit!=rev.outfit) && !w.failed)changes.push_back({path,{{},VariantState::Error},rev.outfit});
                w.failed=true;w.retry=now+200;
            }
        }
        std::erase_if(watched,[&](auto& item){return now-item.second.seen>4000;});
        if(!changes.empty()){
            std::lock_guard guard(cacheLock);
            for(auto& update:changes){
                auto& dst=cache[update.path];
                dst.value=std::move(update.piece);dst.outfit=update.outfit;
            }
            refreshPending.store(true,std::memory_order_release);
        }
    }
};
void watch() {
    Watcher worker;
    for(;;){
        auto now=GetTickCount64();
        std::vector<std::string> paths;
        {std::lock_guard guard(cacheLock);
         for(auto& [p,c]:cache)if(now<=c.requested+3000)paths.push_back(p);}
        if(paths.empty()){worker.watched.clear();Sleep(85);continue;}
        npcLive::wanted.store(now+3200,std::memory_order_relaxed);
        auto live=worker.connection.read(now);
        worker.poll(paths,now,live,npcLive::snapshot(now));
        Sleep(live?20:45);
    }
}
}
// Decode the live name and 80-byte mesh tables through the same verified
// signature path as the private NPC resources. Only the two small tables
// are copied. No skeleton, vertices, materials or shared mesh flags are written.
HunterProfile resolveProfile(const std::string& path,const std::string& preset,
                             const std::vector<unsigned char>& names,const std::vector<unsigned char>& rows,bool startup) {
    HunterProfile result;
    try {
        auto scope=scopeOf(path);
        if(scope.empty() || preset.empty())return result;
        require(preset.size()<=8*1024*1024 && !names.empty() && !rows.empty() &&
            names.size()%128==0 && rows.size()%80==0 && names.size()/128<=65535 && rows.size()/80<=65535);
        std::istringstream text(preset);
        auto profile=readProfile(text,scope,path,startup);
        const uint64_t begin=320,table=begin+names.size();
        Bytes bytes(table+rows.size());
        auto write=[&](size_t offset,auto value){std::memcpy(bytes.data()+offset,&value,sizeof(value));};
        std::memcpy(bytes.data(),"MOD",3);
        write(4,uint16_t(237));write(8,uint16_t(rows.size()/80));write(10,uint16_t(names.size()/128));
        write(0x40,begin);write(0x48,table);
        std::memcpy(bytes.data()+begin,names.data(),names.size());
        std::memcpy(bytes.data()+table,rows.data(),rows.size());
        auto g=geometry(bytes);result.stamp=g.stamp;
        if(!profile.listed()){result.state=VariantState::Unlisted;return result;}
        if(!profile.matches(g)){result.state=VariantState::Mismatch;return result;}
        result.state=VariantState::Matched;
        result.meshes.reserve(g.meshes.size());
        result.materialNames.reserve(g.materials.size());
        for(size_t i=0;i<g.materials.size();++i)
            result.materialNames.emplace_back(reinterpret_cast<const char*>(names.data()+128*i));
        for(unsigned i=0;i<g.meshes.size();i++){
            auto& m=g.meshes[i];
            bool hide=profile.hides(i,g.materials[m.material],g.stamp);
            result.meshes.push_back({m.vertices,m.group,m.material,m.lod,m.indices,hide});
            if(hide)++result.hidden;
        }
    }catch(const BadData&){result.state=VariantState::Error;result.meshes.clear();}
    catch(const std::exception&){result.state=VariantState::Error;result.meshes.clear();}
    return result;
}
void beginVariantSession() {
    initialProfiles.clear();
    const auto root=nativeRoot/L"plugins/WorldDiff/Presets";
    std::error_code ec;
    for(fs::directory_iterator it(root,ec),end;!ec && it!=end;it.increment(ec)){
        const auto& file=it->path();
        auto name=file.filename().wstring();
        if(name.size()!=14 || _wcsnicmp(name.c_str(),L"pl",2) || name[5]!=L'_' ||
           _wcsicmp(name.c_str()+10,L".wdp") || name.find_first_not_of(L"0123456789",2)!=5 ||
           name.find_first_not_of(L"0123456789",6)!=10)continue;
        std::string scope="pl";
        for(size_t i=2;i<10;i++)scope+=static_cast<char>(name[i]);
        initialProfiles.emplace(scope,fileTime(file));
    }
}
bool startupProfile(const std::string& scope){
    return initial(scope,fileTime(nativeRoot/L"plugins/WorldDiff/Presets"/(scope+".wdp")));
}
bool npcVariantsChanged(){return refreshPending.exchange(false,std::memory_order_acq_rel);}
VariantPiece npcVariant(const std::string& path) {
    if(scopeOf(path).empty())return {};
    std::lock_guard guard(cacheLock);auto& item=cache[path];item.requested=GetTickCount64();
    static const bool started=[](){std::thread(watch).detach();return true;}();
    (void)started;
    if(item.outfit!=hot::revision(path))return {{},VariantState::Loading};
    return item.value;
}
const char* variantCompanion(const char* path) {
    if(!path||strncmp(path,prefix,sizeof(prefix)-1))return nullptr;
    std::lock_guard guard(companionLock);
    auto it=companions.find(path);return it==companions.end()?nullptr:it->second.c_str();
}
}
