#include "Makeover.h"
#include "NpcVariants.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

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
// A MOD's slot name is not a guarantee of what it actually draws. Some sets
// put the hair in body, the face and torso in arm, and a dummy triangle in helm.
// Inspect only geometry that survives the item's own WDP, on the worker thread.
PieceLook appearance(const Bytes& bytes,const Geometry& g) {
    PieceLook look;
    auto table=field<uint64_t>(bytes,0x40);
    bool sizable=false,onlyHair=true;
    for(size_t i=0;i<g.meshes.size();i++) {
        auto& m=g.meshes[i];
        if(m.vertices<=3 || !field<uint32_t>(bytes,g.offset+80*i+32)) continue;
        sizable=true;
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
        bool hair=token("hair",true);
        if(m.vertices>=64 && hair && !token("hairpin",true) && !token("hairclip",true) &&
           !token("hairband",true) && !token("hairtie",true)) look.hair=true;
        if(m.vertices>=128 && token("face") && !token("mask",true) &&
           !token("paint",true) && !token("decal",true) && !token("guard",true)) look.face=true;
        if(m.vertices>=1000 && token("body")) look.body=true;
        if(!hair && !token("headdress",true) && !token("ear",true)) onlyHair=false;
    }
    look.placeholder=!sizable;
    look.hairOnly=look.hair && onlyHair;
    return look;
}
// When there is no matching preset we only need the two small header tables.
// No texture, vertex or index buffers are copied onto the game's frame thread.
PieceLook readAppearance(const fs::path& file,uintmax_t size) {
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
    return appearance(bytes,geometry(bytes));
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
    Ruleset working;
};
struct Profile {
    uint64_t stamp{};
    bool source{},document{};
    std::map<unsigned,std::array<unsigned,4>> bindings;
    std::map<uint64_t,Group> groups;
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
Profile readProfile(std::istream& input,const std::string& scope,const std::string& path) {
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
        if(!format){
            constexpr unsigned known[]={104,107,108,109,110,115,117,122,128,140,141,142,143,144,149};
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
            constexpr unsigned known[]={103,104,107,108,109,110,115,117,122,128,142,143,144,149};
            require((tag=="WorldDiffEquipment"||tag=="WorldDiffInternal")&&bool(row>>doc)&&std::find(std::begin(known),std::end(known),doc)!=std::end(known));
            if(tag=="WorldDiffEquipment"){
                std::string marker,extra;
                if(row>>marker)require(marker=="ROWS" && bool(row>>expected) && expected &&
                    expected<=200000 && !(row>>extra));
            }
        }else if(tag=="GROUP"){
            uint64_t id,selected,def;Group g;
            require(bool(row>>id>>std::quoted(name)>>std::quoted(model)>>g.main>>g.global>>selected>>def) && model==scope);
            if(doc>=142)require(bool(row>>g.motion) && g.motion<=(doc>=149?3u:2u));
            if(doc>=149){
                int motionId{};
                require(bool(row>>motionId) && (g.motion==3?(motionId>=0 && motionId<=65535):motionId==-1));
            }
            require(!g.motion || (!g.main && !g.global));
            require(id && p.groups.size()<2048 && p.groups.emplace(id,std::move(g)).second);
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
                // WorldDiff writes an applied preset, including unsaved manual changes, as working rules (ID 0).
                if(preset || model!=path)continue;
                if(mesh)(shown?g.working.shownMeshes:g.working.hiddenMeshes).insert(value);
                else if(!shown)g.working.hiddenMaterials.insert(value);
            }
        }
    }
    require((!expected || entries==expected) && input.eof()&&p.source&&p.document&&doc&&std::count_if(p.groups.begin(),p.groups.end(),[](auto& v){return v.second.main;})==1);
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
struct Revision {FileTime profile,model,material;bool enabled{};bool operator==(const Revision&) const=default;};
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
VariantPiece prepare(const std::string& path,const fs::path& wdp,const Revision& revision) {
    if(!revision.enabled)return {{},VariantState::Paused};
    if(!revision.profile.present)return {};
    if(!revision.model.present)return {{},VariantState::Mismatch};
    require(revision.profile.size>0 && revision.profile.size<=8*1024*1024);
    std::ifstream input(wdp,std::ios::binary);require(bool(input));
    auto profile=readProfile(input,scopeOf(path),path);
    auto original=nativeRoot/(path+".mod3");
    require(revision.model.present&&revision.model.size<=512u*1024*1024);
    Bytes bytes(static_cast<size_t>(revision.model.size));
    std::ifstream file(original,std::ios::binary);require(bool(file.read(reinterpret_cast<char*>(bytes.data()),bytes.size())));
    auto g=geometry(bytes);
    if(!profile.matches(g))return {{},VariantState::Mismatch};
    unsigned hidden=0;
    for(unsigned i=0;i<g.meshes.size();i++){
        if(profile.hides(i,g.materials[g.meshes[i].material],g.stamp)){
            // Each MOD3 row owns its index count. Keep all buffers, offsets, bones and material IDs intact.
            std::fill_n(bytes.begin()+g.offset+i*80+32,4,static_cast<unsigned char>(0));hidden++;
        }
    }
    const auto look=appearance(bytes,g);
    if(!hidden)return {{},VariantState::Matched,0,look};
    uint64_t digest=hashBytes(bytes.data(),bytes.size());
    auto materialTime=revision.material.stamp.time_since_epoch().count();
    digest=hashBytes(&materialTime,sizeof(materialTime),digest);
    digest=hashBytes(path.data(),path.size(),digest);
    std::ostringstream id;id<<std::hex<<std::setw(16)<<std::setfill('0')<<digest;
    // MT resource names have a fixed-sized name field. Never append the original
    // equipment hierarchy to this path; the short alias also works for packed MRL3s.
    std::string alias=std::string(prefix)+id.str();
    static_assert(sizeof(prefix)+16+5<64);
    {std::lock_guard guard(companionLock);companions.try_emplace(alias,path);}
    const auto dest=nativeRoot/(alias+".mod3");
    fs::create_directories(dest.parent_path());
    if(revision.material.present){
        auto destMaterial=nativeRoot/(alias+".mrl3");auto srcMaterial=nativeRoot/(path+".mrl3");
        if(!fs::exists(destMaterial))fs::copy_file(srcMaterial,destMaterial,fs::copy_options::skip_existing);
    }
    // A streaming load must only see complete assets.
    if(!fs::exists(dest)||fs::file_size(dest)!=bytes.size())writeModel(dest,bytes);
    return {alias,VariantState::Matched,hidden,look};
}
struct Cached {VariantPiece value{{},VariantState::Loading};Revision revision{};bool scanned{};ULONGLONG requested{};};
std::mutex cacheLock;
std::map<std::string,Cached> cache;
void watch() {
    const auto root=nativeRoot/L"plugins/WorldDiff";
    for(;;){
        std::vector<std::string> paths;
        {std::lock_guard guard(cacheLock);auto now=GetTickCount64();
         for(auto& [p,c]:cache)if(now-c.requested<3000)paths.push_back(p);}
        struct Update {std::string path;Revision revision;VariantPiece piece;};
        std::vector<Update> updates;
        const bool active=enabled(root);
        for(auto& p:paths){
            auto wdp=root/L"Presets"/(scopeOf(p)+".wdp");
            Revision rev{fileTime(wdp),fileTime(nativeRoot/(p+".mod3")),fileTime(nativeRoot/(p+".mrl3")),active};
            {std::lock_guard guard(cacheLock);auto& item=cache.at(p);if(item.scanned&&item.revision==rev)continue;}
            VariantPiece next;
            try{next=prepare(p,wdp,rev);}
            catch(const std::exception&){next.state=VariantState::Error;}
            catch(const BadData&){next.state=VariantState::Error;}
            if(next.state!=VariantState::Matched && rev.model.present) {
                try{next.look=readAppearance(nativeRoot/(p+".mod3"),rev.model.size);}
                catch(const std::exception&){} catch(const BadData&){}
            }
            if(fileTime(wdp)!=rev.profile || fileTime(nativeRoot/(p+".mod3"))!=rev.model)continue;
            updates.push_back({p,rev,next});
            log("NPC WDP "+p+" state="+std::to_string(int(next.state))+" hidden="+std::to_string(next.hidden));
        }
        {std::lock_guard guard(cacheLock);
         for(auto& update:updates){auto& item=cache.at(update.path);item.value=std::move(update.piece);
             item.revision=update.revision;item.scanned=true;}}
        Sleep(650);
    }
}
}
// Decode the live name and 80-byte mesh tables through the same verified
// signature path as the private NPC resources. Only the two small tables
// are copied. No skeleton, vertices, materials or shared mesh flags are written.
HunterProfile resolveProfile(const std::string& path,const std::string& preset,
                             const std::vector<unsigned char>& names,const std::vector<unsigned char>& rows) {
    HunterProfile result;
    try {
        auto scope=scopeOf(path);
        if(scope.empty() || preset.empty())return result;
        require(preset.size()<=8*1024*1024 && !names.empty() && !rows.empty() &&
            names.size()%128==0 && rows.size()%80==0 && names.size()/128<=65535 && rows.size()/80<=65535);
        std::istringstream text(preset);
        auto profile=readProfile(text,scope,path);
        const uint64_t begin=320,table=begin+names.size();
        Bytes bytes(table+rows.size());
        auto write=[&](size_t offset,auto value){std::memcpy(bytes.data()+offset,&value,sizeof(value));};
        std::memcpy(bytes.data(),"MOD",3);
        write(4,uint16_t(237));write(8,uint16_t(rows.size()/80));write(10,uint16_t(names.size()/128));
        write(0x40,begin);write(0x48,table);
        std::memcpy(bytes.data()+begin,names.data(),names.size());
        std::memcpy(bytes.data()+table,rows.data(),rows.size());
        auto g=geometry(bytes);result.stamp=g.stamp;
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
VariantPiece npcVariant(const std::string& path) {
    if(scopeOf(path).empty())return {};
    std::lock_guard guard(cacheLock);auto& item=cache[path];item.requested=GetTickCount64();
    static const bool started=[](){std::thread(watch).detach();return true;}();
    (void)started;return item.value;
}
const char* variantCompanion(const char* path) {
    if(!path||strncmp(path,prefix,sizeof(prefix)-1))return nullptr;
    std::lock_guard guard(companionLock);
    auto it=companions.find(path);return it==companions.end()?nullptr:it->second.c_str();
}
}
