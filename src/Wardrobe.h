#pragma once
#include "PanelLanguage.h"
#include "HunterRoster.h"
#include "ShapeCatalog.h"
#include <algorithm>
#include <bit>
#include <cwctype>
#include <set>

namespace wm::wardrobe {
enum class Tab { All, Installed, Presets, Keys, Singles };
constexpr int visibleRows=9;
struct Row {
    DonorRef donor;
    const Suit* suit{};
    std::wstring title, model;
    unsigned installed{};
    bool preset{};
    unsigned keyed{},femaleKeys{},maleKeys{};
    bool faceInstalled{},faceKeys{};
    const wchar_t* badge() const {
        if(faceInstalled){
            if(!installed)return faceKeys?ui::tr(L"仅脸带键",L"Face keys"):ui::tr(L"仅脸部",L"Face only");
            if(faceKeys)return preset?ui::tr(L"预设+脸键",L"Keys + preset"):ui::tr(L"脸部带键",L"Face keys");
        }
        return preset?ui::tr(L"差分预设",L"Preset"):installed==31?ui::tr(L"已安装",L"Installed"):installed?ui::tr(L"部分安装",L"Partial"):L"";
    }
    bool operator==(const Row&) const=default;
    bool allows(int i) const {
        if(i<0) return !suit || (donor?donor->complete():
            std::find(suit->ids.begin(),suit->ids.end(),-1)==suit->ids.end());
        return i<5 && suit && (donor?!donor->pieces[i].empty():suit->ids[i]>=0);
    }
};
struct Target {
    std::string key;
    std::wstring label;
    bool live{};
    int seat{-1};
    uint64_t generation{};
    int costume{-1}; // UI selection only. Saved rules always use the exact native body path.
    bool handler() const {return key=="npc002";}
    bool separate() const {return handler() && costume>=0 && costume<handlerCount;}
    const char* bodyKey() const {return separate()?handlerCostumes[costume].body:"";}
    bool operator==(const Target&) const=default;
    bool personal() const {return isPersonal(key);}
    bool group() const {return key=="peers";}
    bool npc() const {return key!="self" && !group() && !personal();}
    const HunterView* current(const RosterView& roster) const {
        if(npc() || group())return nullptr;
        int k=personal()?seat:roster.self;
        if(k<0 || k>=16 || !roster.rows[k].generation)return nullptr;
        const auto& h=roster.rows[k];
        if(personal() && (h.local || h.generation!=generation))return nullptr;
        return &h;
    }
    const NpcRule* effective(const Rules& config,const NpcStatus& state) const {
        if(separate())return npcRule(config,key,bodyKey());
        return npcId(key)?npcRule(config,key,state.body):npcRule(config,"",key);
    }
};
inline std::wstring fold(std::wstring s) {
    for(wchar_t& c:s) c=static_cast<wchar_t>(std::towlower(c));
    return s;
}
inline std::wstring shortName(const Suit& suit) {
    if(ui::english)return ui::englishLabel(suit.name);
    std::wstring name=suit.name;
    if(name.ends_with(L"服装")) name.resize(name.size()-2);
    return name;
}
inline std::wstring sex(const DonorRef& d) {
    return d && d->path.starts_with("set:m:")?ui::tr(L"男装",L"Male"):ui::tr(L"女装",L"Female");
}
inline const Suit* forId(int part,int id) {return suitById(part,id);}
inline Slots hunterSlots(const Rules& c,const Target& target) {
    if(target.personal())return combine(c.peers,personalRule(target.seat,target.generation));
    return target.key=="self"?c.self:c.peers;
}
inline std::wstring seatName(int seat) {
    return std::wstring(seat+1<10?L"0":L"")+std::to_wstring(seat+1)+L" 号";
}
inline const wchar_t* sceneLabel(SceneKind kind) {
    return kind==SceneKind::Gathering?L"集会猎人":kind==SceneKind::Quest?L"任务区域猎人":L"同场猎人";
}
inline std::wstring shortId(int part,int id) {
    if(id<0)return ui::tr(L"等待读取",L"Waiting");
    if(auto suit=forId(part,id))return shortName(*suit);
    if(auto a=armorId(part,id))return wide(a->model);
    return L"#"+std::to_wstring(id);
}
// The same numbered staff can use different shared bodies at each festival.
// List the people once, even before visiting either hub. Felynes are not
// human outfits and must not be added to the roster by their seasonal files.
inline constexpr const char* gatheringStaff[]={
    "npc301","npc302","npc303","npc304",
    "npc708","npc709","npc710","npc711","npc713","npc714"
};
inline std::vector<Target> targets(const Rules& config) {
    std::vector<Target> result{{"self",L"本地猎人"},{"peers",L"全体同场猎人 · 仅本机显示"}};
    if(auto live=hunterViews.load()){
        for(auto& h:live->rows)if(h.generation && !h.local && h.slot>=0 && h.slot!=live->self){
            auto label=std::wstring(sceneLabel(live->scene))+L"  "+seatName(h.slot);
            label+=h.sex=='f'?L" · 女装":h.sex=='m'?L" · 男装":L" · 等待装配";
            if(h.original[1]>=0)label+=L"  "+shortId(1,h.original[1]);
            result.push_back({personKey(h.slot,h.generation),label,true,h.slot,h.generation});
        }
    }
    const auto hunters=result.size();
    std::set<std::string> listed;
    auto add=[&](const std::string& key) {
        // Group the Handler's wardrobe under a single permanent entry.
        if(key.starts_with("npc\\npc002\\mod\\"))return;
        if(listed.insert(key).second) result.push_back({key,npcLabel(key)+(npcId(key)?L"":L" · 模型规则"),
                                                        !npcStatus(key).body.empty()});
    };
    add("npc002");
    for(const auto* id:gatheringStaff) add(id);
    for(const auto& path:npcBodies) {
        if(path.starts_with("npc\\npcbs\\")) {
            auto owners=npcOwners(path);
            for(const auto& id:owners) add(id);
            if(owners.empty() || config.npc.contains(path)) add(path);
        } else {
            auto id=path.substr(4,6),stem=path.substr(path.find_last_of('\\')+1);
            add(id);
            if(stem!=id || config.npc.contains(path)) add(path);
        }
    }
    for(const auto& [id,rule]:config.npcById) add(id);
    for(const auto& [body,rule]:config.npc) add(body);
    auto rank=[&](const Target& t) {
        bool specific=npcId(t.key),saved=config.npcById.contains(t.key) || config.npc.contains(t.key);
        return std::tuple{!t.live,!specific,!saved,t.key};
    };
    std::sort(result.begin()+hunters,result.end(),[&](const Target& a,const Target& b){return rank(a)<rank(b);});
    return result;
}
struct Catalog {
    DonorSnapshot donors=donorSnapshot();
    ShapeIndex shapes;
    std::set<std::wstring> presets;
    // A series file does not establish that this mesh or sex matches it.
    unsigned presetFiles(const Subject& live) const {
        unsigned bits=0;
        for(int i=0;i<5;i++){
            auto& m=live.pieces[i];auto& p=m.path;
            if(m.unit && p.size()>21 && (p.starts_with("pl\\f_equip\\pl") || p.starts_with("pl\\m_equip\\pl")) &&
               p[21]=='\\' && presets.contains(wide(p.substr(11,10))))bits|=1u<<i;
        }
        return bits;
    }
    void scan() {
        donors=refreshEquipment();
        presets.clear();
        std::error_code ec;
        auto root=nativeRoot/L"plugins"/L"WorldDiff"/L"Presets";
        for(fs::directory_iterator i(root,fs::directory_options::skip_permission_denied,ec),end;
            !ec && i!=end;i.increment(ec))
            if(fold(i->path().extension().wstring())==L".wdp" && i->is_regular_file(ec))
                presets.insert(fold(i->path().stem().wstring()));
    }
    std::vector<Row> rows(bool npc,bool male,Tab tab,std::wstring query,const std::vector<Row>* knownSingles=nullptr,char wearer=0) const {
        query=fold(std::move(query));
        std::vector<Row> result;
        auto add=[&](Row r) {
            if(r.suit){
                auto special=npc?nullptr:hunter::costume(r.suit->model);
                char sex=npc?(male?'m':'f'):special?special->sex:wearer;
                r.keyed=sex=='f'?r.femaleKeys:sex=='m'?r.maleKeys:r.femaleKeys|r.maleKeys;
                if(special){
                    auto face=shapes.find(hunter::facePath(sex,special->face));
                    r.faceInstalled=face!=shapes.end();
                    r.faceKeys=r.faceInstalled && keyed(face->second);
                }
            }else if(r.donor && keyed(extensionOf(shapes,r.donor->path)))r.keyed=2;
            if(tab==Tab::Keys && !r.keyed && !r.faceKeys)return;
            if(tab==Tab::Installed && !r.installed && !r.faceInstalled) return;
            if(tab==Tab::Presets && !r.preset) return;
            if(!query.empty() && fold(r.title+L" "+r.model).find(query)==std::wstring::npos &&
               fold(ui::englishLabel(r.title)).find(query)==std::wstring::npos)return;
            result.push_back(std::move(r));
        };
        if(tab==Tab::Singles && npc) {
            // Embedded pages use the worker’s immutable labels. Never read its live NPC owner map.
            if(knownSingles){for(auto& single:*knownSingles)add(single);return result;}
            if(donors)for(const auto& [_,entry]:*donors)if(!entry->suit){
                const auto& d=*entry;
                if(d.path.starts_with("npc\\npcbs\\")) {
                    for(const auto& name:npcChoices(d.path)) add({entry,nullptr,name,L"NPC",1});
                } else if(d.path.starts_with("pl\\")) {
                    std::wstring model=wide(d.path.substr(11,10));
                    add({entry,nullptr,d.label,model,1,presets.contains(model)});
                } else add({entry,nullptr,npcLabel(d.path),L"NPC",1});
            }
            return result;
        }
        for(const auto& s:suits) {
            const auto female=findDonor(donors,"set:f:"+std::string(s.model));
            const auto man=findDonor(donors,"set:m:"+std::string(s.model));
            if(!female || !man) continue;
            const auto d=male?man:female;
            const auto model=wide(s.model);
            auto special=hunter::costume(s.model);
            auto mask=npc?d->installed:special?(special->sex=='f'?female:man)->installed:(female->installed|man->installed);
            add({npc?d:nullptr,&s,s.name,model,mask,
                 presets.contains(model),0,keyedParts(shapes,*female),keyedParts(shapes,*man)});
        }
        // Keep complete installed rows first and preserve the armor table order
        // within each group. A preset may outlive its local mesh files.
        auto rank=[](const Row& r) {
            return r.installed==31?0:(r.installed || r.faceInstalled)?1:r.preset?2:3;
        };
        std::stable_sort(result.begin(),result.end(),[&](const Row& a,const Row& b){return rank(a)<rank(b);});
        return result;
    }
};
struct Wearing {
    DonorRef base;
    std::array<DonorRef,5> sources{};
    std::array<const Suit*,5> series{};
    bool inherited{},custom{},editingOther{};
    bool mixed(int i) const {return sources[i] && sources[i]!=base;}
    bool mixed() const {
        return std::any_of(sources.begin(),sources.end(),[&](auto d){return d && d!=base;});
    }
    bool on(const Row& row,int i) const {
        if(!row.suit) return base==row.donor;
        if(!row.allows(i)) return false;
        if(i<0) {
            for(int n=0;n<5;n++) if(!on(row,n)) return false;
            return true;
        }
        return row.donor?sources[i]==row.donor:(series[i] && series[i]->ids[i]==row.suit->ids[i]);
    }
    Wearing(const Target& t,const NpcStatus& state,const Rules& config) {
        if(t.npc()) {
            custom=t.separate() && config.handlerOutfits.contains(t.bodyKey());
            editingOther=t.separate() && t.bodyKey()!=state.body;
            auto rule=t.effective(config,state);
            if(!rule || rule->base=="-") return;
            auto snapshot=donorSnapshot();
            base=findDonor(snapshot,rule->base);
            inherited=!custom && npcId(t.key) && !config.npcById.contains(t.key);
            if(!base || !base->suit) return;
            for(int i=0;i<5;i++) {
                sources[i]=findDonor(snapshot,rule->source(i));
                if(sources[i]) series[i]=sources[i]->suit;
            }
        } else {
            auto slots=hunterSlots(config,t);auto live=hunterViews.load();
            if(t.personal() && (!live || !t.current(*live)))return;
            for(int i=0;i<5;i++){
                auto code=slots[i];
                if(code==copyLocal && live && live->self>=0)code=live->rows[live->self].actual[i];
                series[i]=forId(i,code);
            }
        }
    }
};
enum class Action { Equip, RestoreSlot, RestoreSet, Follow, Native, Copy, Inherit, Unified, Separate, LocalFace };
inline EditResult peerEdit(Slots& slots,bool personal,Action act,int part,const Row* row=nullptr){
    if(part < -1 || part>=5 || (!personal && act==Action::Inherit))return EditResult::Unavailable;
    auto original=slots;
    if(act==Action::Equip){
        if(!row || !row->suit || !row->allows(part))return EditResult::Unavailable;
        if(part<0)slots=row->suit->ids;
        else if(slots[part]>=0 && suitById(part,slots[part])==row->suit)
            slots[part]=personal?inheritPeer:-1;
        else slots[part]=row->suit->ids[part];
    }else {
        int mode;
        if(act==Action::Copy)mode=copyLocal;
        else if(act==Action::Native || act==Action::Follow)mode=-1;
        else if(act==Action::Inherit || act==Action::RestoreSlot)mode=personal?inheritPeer:-1;
        else return EditResult::Unavailable;
        if(part<0)slots.fill(mode);
        else slots[part]=mode;
    }
    return slots==original?EditResult::Unchanged:EditResult::Changed;
}
inline EditResult edit(Rules& next,const Target& t,const NpcStatus& state,Action act,int i,const Row* row=nullptr) {
    if(act==Action::Unified || act==Action::Separate) {
        if(!t.handler())return EditResult::Unavailable;
        bool split=act==Action::Separate;
        if(next.splitHandler==split)return EditResult::Unchanged;
        next.splitHandler=split;
        return EditResult::Changed;
    }
    // Reject edits queued against a previous mode instead of silently redirecting them.
    if(t.handler() && (next.splitHandler!=t.separate() || t.costume < -1 || t.costume>=handlerCount))
        return EditResult::Unavailable;
    if(t.personal())return EditResult::Unavailable;
    if(t.group())return peerEdit(next.peers,false,act,i,row);
    if(i < -1 || i>=5 || (act==Action::RestoreSlot && i<0) ||
       (act==Action::Equip && (!row || !row->allows(i)))) return EditResult::Unavailable;
    if(t.npc()) {
        if(act==Action::Inherit && t.separate())
            return next.handlerOutfits.erase(t.bodyKey())?EditResult::Changed:EditResult::Unchanged;
        if(act==Action::Follow || (row && row->donor &&
              row->donor->path==(t.separate()?t.bodyKey():t.key))) {
            if(t.separate())next.handlerOutfits[t.bodyKey()]=NpcRule{"-"};
            else restoreNpc(next,t.key);
        } else {
            // A change on one actor must never mutate its inherited body rule.
            auto current=t.effective(next,state);
            NpcRule outfit=current?*current:NpcRule{};
            if(act==Action::Equip) {
                if(!row->donor) return EditResult::Unavailable;
                // A click can be queued across an uninstall. Resolve the same
                // logical source again, including availability of loose parts.
                auto chosen=findDonor(row->donor->path);
                if(!chosen)return EditResult::Unavailable;
                auto result=chooseNpc(outfit,*chosen,i);
                // An explicit same-set selection pins an inherited outfit.
                bool pin=t.separate() && i<0 && !next.handlerOutfits.contains(t.bodyKey());
                if(result!=EditResult::Changed && !(pin && result==EditResult::Unchanged)) return result;
            } else if(act==Action::RestoreSlot) {
                if(outfit.overrides[i].empty()) return EditResult::Unchanged;
                outfit.overrides[i].clear();
            } else {
                if(outfit.overrides==Parts{}) return EditResult::Unchanged;
                outfit.overrides={};
            }
            if(t.separate())next.handlerOutfits[t.bodyKey()]=std::move(outfit);
            else (npcId(t.key)?next.npcById:next.npc)[t.key]=std::move(outfit);
        }
    } else {
        auto& slots=t.key=="self"?next.self:next.peers;
        if(act==Action::Follow) slots=follow;
        else if(act==Action::RestoreSlot) slots[i]=-1;
        else if(act!=Action::Equip || !row->suit || !chooseHunter(slots,*row->suit,i))
            return EditResult::Unavailable;
    }
    return EditResult::Changed;
}
}
