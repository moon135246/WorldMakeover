#include "HunterRoster.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <mutex>
#include <set>

namespace wm {
fs::path nativeRoot, settingsDir;
std::vector<std::string> npcBodies;
std::vector<Donor> donors;
std::atomic<std::shared_ptr<const Rules>> rules;
std::atomic<bool> hunterReady{}, npcReady{};
std::atomic<unsigned> localTicks{}, swaps{}, npcLoads{};
HMODULE module{};
std::wstring wide(const std::string& s) { return {s.begin(),s.end()}; }
void log(const std::string& line) {
    static std::mutex lock;
    std::lock_guard guard(lock);
    std::ofstream f(settingsDir / L"WorldMakeover.log", std::ios::app);
    f << GetTickCount64() << " " << line << '\n';
}
// Only main NPC body stems. Hair, eyes, props and cutscene resources have other names.
bool npcBody(const std::string& path) {
    const bool common=path.starts_with("npc\\npcbs\\npcbs");
    std::string root=common?"npc\\npcbs\\":"npc\\";
    const size_t length=common?8:6;
    if(!path.starts_with(root) || path.size()<root.size()+length) return false;
    auto id=path.substr(root.size(),length);
    if(!id.starts_with(common?"npcbs":"npc") || id.find_first_not_of("0123456789",length-3)!=std::string::npos) return false;
    std::string prefix=root+id+"\\";
    if (!path.starts_with(prefix)) return false;
    auto tail=path.substr(prefix.size());
    if (tail.starts_with("mod\\")) tail.erase(0,4);
    else if (!common) return false;
    auto valid=[&](const std::string& s) {
        return s==id || (s.starts_with(id+"_") && s.size()>length+1 && s.size()<=length+5 &&
                          s.find_first_not_of("0123456789",length+1)==std::string::npos);
    };
    auto slash=tail.find('\\');
    return slash==std::string::npos ? valid(tail) :
        tail.substr(0,slash)==tail.substr(slash+1) && valid(tail.substr(0,slash));
}
static std::mutex bodiesMutex;
static std::set<std::string> observedBodies;
void observeBody(const std::string& key) {
    std::lock_guard lock(bodiesMutex);
    if(observedBodies.size()<1024 && observedBodies.insert(key).second)
        log("NPC body loaded: "+key);
}
void refreshBodies() {
    std::lock_guard lock(bodiesMutex);
    for(auto& key:observedBodies)
        if(std::find(npcBodies.begin(),npcBodies.end(),key)==npcBodies.end()) npcBodies.push_back(key);
    for(auto& [key,donor]:rules.load()->npc)
        if(std::find(npcBodies.begin(),npcBodies.end(),key)==npcBodies.end()) npcBodies.push_back(key);
}
static bool completeBody(fs::path stem) {
    for (auto ext : {L".mod3",L".mrl3",L".ctc",L".ccl"}) {
        fs::path file=stem; file+=ext;
        std::error_code ec;
        if (!fs::is_regular_file(file,ec)) return false;
    }
    return true;
}
bool npcId(const std::string& id) {
    return id.size()==6 && id.starts_with("npc") && id.find_first_not_of("0123456789",3)==id.npos;
}
bool Donor::complete() const {
    return suit && std::none_of(pieces.begin(),pieces.end(),[](const auto& p){return p.empty();});
}
const Donor* findDonor(const std::string& key) {
    auto it=std::lower_bound(donors.begin(),donors.end(),key,
        [](const Donor& d,const std::string& k){return d.path<k;});
    return it!=donors.end() && it->path==key ? &*it : nullptr;
}
const NpcRule* npcRule(const Rules& config,const std::string& id,const std::string& body) {
    if(id=="npc002" && config.splitHandler && !config.handlerOutfits.empty()) {
        auto slot=config.handlerOutfits.find(body);
        if(slot!=config.handlerOutfits.end()) return &slot->second;
    }
    auto specific=config.npcById.find(id);
    if(specific!=config.npcById.end()) return &specific->second;
    auto shared=config.npc.find(body);
    return shared==config.npc.end()?nullptr:&shared->second;
}
std::vector<std::string> npcSources(const NpcRule& rule) {
    auto base=findDonor(rule.base);
    if(!base) return {};
    if(!base->suit) return {base->path};
    if(!base->complete()) return {};
    std::vector<std::string> paths(base->pieces.begin(),base->pieces.end());
    for(size_t i=0;i<paths.size();i++) if(!rule.overrides[i].empty()) {
        auto part=findDonor(rule.overrides[i]);
        if(!part || !part->suit || part->pieces[i].empty()) return {};
        paths[i]=part->pieces[i];
    }
    return paths;
}
EditResult chooseNpc(NpcRule& rule,const Donor& donor,int slot) {
    if(slot==-1) {
        if(donor.suit && !donor.complete()) return EditResult::Unavailable;
        NpcRule next{donor.path};
        if(rule==next) return EditResult::Unchanged;
        rule=std::move(next);
    } else {
        if(slot<0 || slot>=5 || !donor.suit || donor.pieces[slot].empty()) return EditResult::Unavailable;
        auto base=findDonor(rule.base);
        if(!base || !base->complete()) return EditResult::NeedSet;
        auto& part=rule.overrides[slot];
        if(donor.path==rule.base && part.empty()) return EditResult::Unchanged;
        // Repeat a mixed piece to remove only its override. A one-piece NPC
        // body cannot supply an individual native armor slot.
        if(donor.path==rule.base || donor.path==part) part.clear();
        else part=donor.path;
    }
    return EditResult::Changed;
}
void restoreNpc(Rules& config,const std::string& key) {
    if(!npcId(key)) config.npc.erase(key);
    else if(config.npc.empty()) config.npcById.erase(key);
    else config.npcById[key]=NpcRule{"-"};
}
bool chooseHunter(Slots& slots,const Suit& suit,int slot) {
    if(slot==-1) {
        if(std::find(suit.ids.begin(),suit.ids.end(),-1)!=suit.ids.end()) return false;
        slots=suit.ids;
    } else {
        if(slot<0 || slot>=5 || suit.ids[slot]<0) return false;
        slots[slot]=slots[slot]==suit.ids[slot]?-1:suit.ids[slot];
    }
    return true;
}
static void catalog() {
    donors.clear();npcBodies.clear();
    auto npc=nativeRoot/L"npc";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(npc,fs::directory_options::skip_permission_denied,ec),end;
         !ec && it!=end; it.increment(ec)) {
        if (it->path().extension()!=L".mod3") continue;
        auto stem=it->path(); stem.replace_extension();
        auto relative=stem.lexically_relative(nativeRoot).wstring();
        if (relative.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_\\")!=std::wstring::npos) continue;
        std::string key;
        for(wchar_t c:relative) key.push_back(static_cast<char>(c));
        if (!npcBody(key)) continue;
        npcBodies.push_back(key);
        if (completeBody(stem)) donors.push_back({key,npcLabel(key)});
    }
    std::sort(npcBodies.begin(),npcBodies.end());
    npcBodies.erase(std::unique(npcBodies.begin(),npcBodies.end()),npcBodies.end());
    for (auto& suit:suits) for (auto sex:{"f","m"}) {
        std::string model=suit.model;
        std::string key="pl\\"+std::string(sex)+"_equip\\"+model+"\\body\\mod\\"+sex+"_body"+model.substr(2);
        if (completeBody(nativeRoot / key))
            donors.push_back({key,std::wstring(sex[0]=='f'?L"女装胸部  ":L"男装胸部  ")+suit.name+L"  "+wide(model)});
        Donor set{"set:"+std::string(sex)+":"+model,
            std::wstring(sex[0]=='f'?L"女装整套  ":L"男装整套  ")+suit.name+L"  "+wide(model),{},&suit};
        for(size_t i=0;i<set.pieces.size();i++) {
            auto part=partKeys[i];
            std::string piece="pl\\"+std::string(sex)+"_equip\\"+model+"\\"+part+"\\mod\\"+sex+"_"+part+model.substr(2);
            // Loose mods may even supply a part missing from the armor table.
            // Other paths must pass the live game's packed-resource check.
            if(fs::is_regular_file(nativeRoot/(piece+".mod3"),ec)) set.installed|=1u<<i;
            else if(suit.ids[i]<0) continue;
            set.pieces[i]=std::move(piece);
        }
        donors.push_back(std::move(set));
    }
    std::sort(donors.begin(),donors.end(),[](auto& a,auto& b){return a.path<b.path;});
}
static bool validID(int part,int id) {
    return id==-1 || armorId(part,id)!=nullptr;
}
static bool parseSlots(std::istringstream& in, Slots& out,bool peers=false) {
    Slots slots; std::string extra;
    for(int i=0;i<5;i++) if(!(in>>slots[i]) || (!(peers && slots[i]==copyLocal) && !validID(i,slots[i]))) return false;
    if(in>>extra) return false;
    out=slots; return true;
}
void load() {
    fs::create_directories(settingsDir);
    catalog();
    Rules result;
    std::ifstream f(settingsDir/L"rules.txt");
    std::string line;
    std::map<std::string,Parts> overrides,handlerParts;
    while(std::getline(f,line)) {
        std::istringstream in(line); std::string type,src,dst,extra; in>>type;
        if(type=="local-face" && in>>src>>dst && !(in>>extra) && (dst=="0" || dst=="1")){
            if(src=="peers")result.peerFace=dst=="1";
            else if(npcId(src) || npcBody(src))result.localFaces[src]=dst=="1";
        }
        if(type=="self") parseSlots(in,result.self);
        if(type=="peers") parseSlots(in,result.peers,true);
        if((type=="npc" || type=="npc-id") && in>>src>>dst && !(in>>extra) &&
           (type=="npc"?npcBody(src):npcId(src)) && src!=dst) {
            auto d=findDonor(dst);
            if((type=="npc-id" && dst=="-") || (d && (!d->suit || d->complete())))
                (type=="npc"?result.npc:result.npcById)[src]=NpcRule{dst};
        }
        if(type=="handler-mode" && in>>src && !(in>>extra) && (src=="all" || src=="separate"))
            result.splitHandler=src=="separate";
        if(type=="handler-outfit" && in>>src>>dst && !(in>>extra) && handlerIndex(src)>=0 && src!=dst) {
            auto d=findDonor(dst);
            if(dst=="-" || (d && (!d->suit || d->complete()))) result.handlerOutfits[src]=NpcRule{dst};
        }
        if(type=="npc-part" || type=="handler-part") {
            std::string part;
            if(!(in>>src>>part>>dst) || in>>extra || (!npcId(src) && !npcBody(src))) continue;
            if(type=="handler-part" && handlerIndex(src)<0) continue;
            auto donor=findDonor(dst);
            if(!donor || !donor->suit) continue;
            for(int i=0;i<5;i++) if(part==partKeys[i] && !donor->pieces[i].empty())
                (type=="handler-part"?handlerParts:overrides)[src][i]=dst;
        }
        if(type=="npc-name" && in>>src>>dst && !(in>>extra) && result.npc.contains(src))
            rememberNpcOwner(src,dst);
    }
    for(auto* group:{&overrides,&handlerParts}) for(auto& [src,slots]:*group) {
        auto& map=group==&handlerParts?result.handlerOutfits:npcId(src)?result.npcById:result.npc;
        auto it=map.find(src);
        if(it==map.end()) continue;
        auto base=findDonor(it->second.base);
        if(!base || !base->complete()) continue;
        for(size_t i=0;i<slots.size();i++)
            if(slots[i]!=base->path) it->second.overrides[i]=std::move(slots[i]);
    }
    rules.store(std::make_shared<const Rules>(std::move(result)));
}
bool save(Rules value) {
    auto next=settingsDir/L"rules.tmp", dest=settingsDir/L"rules.txt";
    std::ofstream f(next,std::ios::trunc);
    auto line=[&](const char* type,const Slots& slots) {
        f<<type; for(auto id:slots) f<<' '<<id; f<<'\n';
    };
    line("self",value.self); line("peers",value.peers);
    if(!value.peerFace)f<<"local-face peers 0\n";
    for(const auto& [key,enabled]:value.localFaces)
        if(npcId(key) || npcBody(key))f<<"local-face "<<key<<' '<<int(enabled)<<'\n';
    auto outfit=[&](const char* tag,const std::string& key,const NpcRule& dst,const char* partTag="npc-part") {
        f<<tag<<' '<<key<<' '<<dst.base<<'\n';
        for(size_t i=0;i<dst.overrides.size();i++) if(!dst.overrides[i].empty())
            f<<partTag<<' '<<key<<' '<<partKeys[i]<<' '<<dst.overrides[i]<<'\n';
    };
    for(const auto& [id,dst]:value.npcById) outfit("npc-id",id,dst);
    for(auto& [src,dst]:value.npc) {
        outfit("npc",src,dst);
        for(const auto& id:npcOwners(src)) f<<"npc-name "<<src<<' '<<id<<'\n';
    }
    if(value.splitHandler || !value.handlerOutfits.empty())
        f<<"handler-mode "<<(value.splitHandler?"separate":"all")<<'\n';
    for(const auto& [body,dst]:value.handlerOutfits)
        outfit("handler-outfit",body,dst,"handler-part");
    f.close();
    if(!f || !MoveFileExW(next.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return false;
    auto old=rules.load();
    bool hunters=!old || old->self!=value.self || old->peers!=value.peers;
    rules.store(std::make_shared<const Rules>(std::move(value)));
    if(hunters)notifyHunterEdit();
    return true;
}
}
