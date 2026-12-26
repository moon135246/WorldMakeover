#pragma once
#include "PanelHub.h"
#include "HotFiles.h"
#include "PanelTheme.h"
#include "Wardrobe.h"
#include "LinkInspect.h"
#include <deque>
#include <mutex>
#include <optional>

namespace wm::wardrobe {
// Every published list pins the immutable entries used to build its rows.
// Labels, disk scans, rule saves and application requests belong to the worker.
struct Contents {
    Catalog catalog;
    std::vector<Row> singles;
    std::vector<Target> roles;
    bool sameRows(const Contents& o) const {
        return catalog.donors==o.catalog.donors && catalog.shapes==o.catalog.shapes && catalog.presets==o.catalog.presets && singles==o.singles;
    }
    bool same(const Contents& o) const {return roles==o.roles && sameRows(o);}
};
struct Session {
    Target target{"self",L"本地猎人"};
    Tab tab{};
    int first{};
    bool male{},details{};
    std::wstring query;
};
struct Request {
    Target target;
    Action act{};
    int part{};
    std::optional<Row> row;
    // NPC identity here is the selected number/model rule, never a borrowed HWND or unit.
    NpcStatus state;
};
struct Reply {
    std::string key;
    std::wstring notice;
    bool npcChanged{};
};
struct PanelService {
    hub::Binding hub;
    ThemePreference theme;
    LanguagePreference localEnglish;
    ShapeCache shapeCache;
    LinkService link;
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    std::atomic<bool> rescan{true},stopping{};
    std::atomic<std::shared_ptr<const Contents>> contents;
    std::atomic<std::shared_ptr<const Reply>> last;
    std::mutex workLock;
    std::deque<Request> incoming;
    Session session;
    uint64_t rosterSeen{};
    ULONGLONG nextScan{},changedAt{},scanAfter{};
    std::unique_ptr<hot::Directory> models=std::make_unique<hot::Directory>();
    std::unique_ptr<hot::Directory> presets=std::make_unique<hot::Directory>();
    hot::Paths dirty;
    void observeFiles(ULONGLONG now){
        auto changed=[&]{
            if(!scanAfter)changedAt=now;
            scanAfter=std::min(changedAt+450,now+120);
        };
        models->pollRelative(now,nativeRoot/L"pl",[&](std::wstring_view name){
            auto key=name.empty()?std::string("pl\\"):hot::scope(name);
            if(key.empty())return;
            dirty.insert(std::move(key));changed();
        });
        presets->pollRelative(now,nativeRoot/L"plugins/WorldDiff/Presets",[&](std::wstring_view name){
            if(name.empty() || (name.size()>=4 && !_wcsnicmp(name.data()+name.size()-4,L".wdp",4)))changed();
        });
    }
    ~PanelService(){if(wake)CloseHandle(wake);}
    Session resume() {
        std::lock_guard lock(workLock);
        return session;
    }
    void suspend(Session state){
        std::lock_guard lock(workLock);
        session=std::move(state);
    }
    bool selectTheme(Theme t){
        if(stopping || !theme.select(t))return false;
        if(wake)SetEvent(wake);
        return true;
    }
    void refresh(){
        rescan=true;
        if(wake)SetEvent(wake);
    }
    bool send(Request change){
        {
            std::lock_guard lock(workLock);
            if(stopping || incoming.size()>=128)return false;
            incoming.push_back(std::move(change));
        }
        if(wake)SetEvent(wake);
        return true;
    }
    Reply apply(const Request& command){
        auto& target=command.target;
        auto* row=command.row?&*command.row:nullptr;
        Reply r{target.key};
        if(command.act==Action::Equip && !(target.npc()?npcReady.load():hunterReady.load())){
            r.notice=L"装配入口未就绪，请检查游戏版本";return r;
        }
        auto config=rules.load();
        if(!config){r.notice=L"正在读取配置";return r;}
        if(command.act==Action::LocalFace){
            if(target.personal()){
                int mode=personalFace(target.seat,target.generation);
                int desired=mode<0?int(!config->peerFace):mode==int(config->peerFace)?-1:int(config->peerFace);
                if(!changePersonalFace(target.seat,target.generation,desired))r.notice=L"猎人已离场，请重新选择";
                return r;
            }
            Rules next=*config;
            if(target.group())next.peerFace=!config->peerFace;
            else if(npcId(target.key) || npcBody(target.key)){
                bool on=npcUsesHunterFace(*config,target.key,command.state.body);
                if(npcId(target.key) || on)next.localFaces[target.key]=!on;
                else next.localFaces.erase(target.key);
            }else return r;
            if(!save(std::move(next)))r.notice=L"脸型设置未能保存";
            return r;
        }
        if(target.personal()){
            auto live=hunterViews.load();
            if(!live || !target.current(*live)){r.notice=L"这位猎人已离场，请重新选择";return r;}
            auto slots=personalRule(target.seat,target.generation);
            auto result=peerEdit(slots,true,command.act,command.part,row);
            if(result==EditResult::Unavailable)r.notice=L"此系列不含所选部位";
            else if(result==EditResult::Changed && !changePersonal(target.seat,target.generation,slots))
                r.notice=L"猎人身份已变化，等待刷新";
            else if(command.act==Action::Equip){hot::requested=true;rescanHunters=true;}
            return r;
        }
        Rules next=*config;
        auto result=edit(next,target,command.state,command.act,command.part,row);
        if(result==EditResult::NeedSet)r.notice=L"请先点系列名，换上整套外观";
        else if(result==EditResult::Unavailable)r.notice=L"此系列不含所选部位";
        else if(result==EditResult::Changed || (result==EditResult::Unchanged && command.act==Action::Equip)){
            const bool changed=next!=*config;
            if(changed && !save(std::move(next)))r.notice=L"无法保存，原搭配已保留";
            else {
                if(changed && target.npc())r.npcChanged=true;
                // An intentional re-selection checks for changed assets too.
                // Opening the panel or editing a face preference does not.
                if(target.key=="self" || command.act==Action::Equip){
                    hot::requested=true;rescanHunters=true;
                }
            }
        }
        return r;
    }
    void drain(){
        theme.flush();localEnglish.flush();
        std::deque<Request> queue;
        {std::lock_guard lock(workLock);queue.swap(incoming);}
        for(auto& command:queue){
            try{
                auto response=apply(command);
                if(response.npcChanged || command.act==Action::Equip)rescan=true;
                last.store(std::make_shared<const Reply>(std::move(response)));
            }catch(...){
                last.store(std::make_shared<const Reply>(Reply{command.target.key,L"更新失败，请重试"}));
            }
        }
    }
    void scan(ULONGLONG now) {
        bool open=panelShown.load();
        link.poll(now,open);
        observeFiles(now);
        bool full=rescan.exchange(false) || (scanAfter && now>=scanAfter) || (open && now>=nextScan);
        auto roster=rosterVersion.load();
        auto prior=contents.load();
        if(!full && prior && (!open || roster==rosterSeen))return;
        auto fresh=std::make_shared<Contents>();
        if(full || !prior){
            refreshBodies();refreshNpcLabels();
            fresh->catalog.scan();
            // A restored archive can have identical size and timestamps.
            // Re-read only key envelopes under the changed equipment paths.
            if(!dirty.empty())std::erase_if(shapeCache.files,[&](const auto& item){return hot::matches(dirty,item.first);});
            dirty.clear();scanAfter=0;
            fresh->catalog.shapes=shapeCache.scan(fresh->catalog.donors);
            fresh->singles=fresh->catalog.rows(true,false,Tab::Singles,L"");
            nextScan=now+2500;
        }else{
            fresh->catalog=prior->catalog;
            fresh->singles=prior->singles;
        }
        auto config=rules.load();
        if(!config)return;
        fresh->roles=targets(*config);
        rosterSeen=roster;
        if(!prior || !prior->same(*fresh))contents.store(std::move(fresh));
    }
};
}
