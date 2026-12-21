#pragma once
#include "../src/HunterSchedule.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <iomanip>
#include <optional>
#include <map>
#include <vector>
#include <numeric>

namespace fixture {
using namespace wm;
using namespace wm::hunter;
using Bytes=std::vector<uint8_t>;
using P=uintptr_t;
template<class T> void put(Bytes& b,size_t off,T value){
    if(off+sizeof(T)>b.size())throw std::runtime_error("fixture offset");
    std::memcpy(b.data()+off,&value,sizeof(T));
}
inline P address(Bytes& b){return P(b.data());}
inline void check(bool ok,std::string label) {
    if(!ok)throw std::runtime_error(std::move(label));
}
inline void passed(const char* label){std::cout<<"PASS "<<label<<'\n';}
inline Slots all(int id){Slots r;r.fill(id);return r;}
inline constexpr Slots bath={512,512,512,512,512},wolf={300,300,300,300,300};
struct Model {
    Bytes table=Bytes(0x500),rows=Bytes(80),names=Bytes(128);
    Model(){
        put(table,0xc8,address(rows));put(table,0xd0,1u);
        put(table,0x400,address(names));put(table,0xe4,1u);
        put(rows,2,uint16_t(50));put(rows,32,150u);
    }
    void path(const std::string& path){
        check(path.size()<72,"path length");
        std::memset(table.data()+12,0,72);
        std::memcpy(table.data()+12,path.c_str(),path.size());
    }
};
struct Hunter {
    Bytes actor=Bytes(0x12700),work=Bytes(0x300),ctrl=Bytes(0x500),gear=Bytes(0x400);
    std::array<Bytes,8> units,poses;
    std::array<Model,8> models;
    char sex='f';
    int index{};
    unsigned fail{},defer{},echo{};
    Slots pending=follow;
    Bytes& unit(int i){return i==1?actor:units[i];}
    void init(P base,int k,char newSex,Slots original,bool fields,bool self) {
        put(actor,0x7624,static_cast<unsigned char>(newSex=='f'));
        sex=newSex;index=k;fail=defer=echo=0;pending=follow;
        put(actor,0,base+0x34a6d18);put(actor,0x12610,address(work));put(actor,0x126c8,address(ctrl));
        put(actor,0xc928,address(gear));put(ctrl,0x60,address(actor));put(gear,0,address(actor));
        put(work,8,address(actor));put(work,0x10,self?0:1);busy(false);
        for(int i=0;i<8;i++){
            if(i!=1)units[i].resize(0x800);
            put(unit(i),12,uint8_t(8));put(ctrl,0x70+i*0x80,address(unit(i)));
            poses[i].resize(192*162);
            put(unit(i),0x4a0,162u);put(unit(i),0x4a8,address(poses[i]));
            put(unit(i),0x748,i==1?P{}:address(units[i])+0x680);
            put(unit(i),0x2a0,address(models[i].table));
            put(ctrl,0x88+i*0x80,-1);
            if(i>=5)continue;
            put(gear,i?size_t(i-1)*0x80:0x300,address(unit(i?i:7)));
            set(i,original[i]);
        }
        put(gear,0x300,address(unit(7)));put(ctrl,0x88+6*0x80,55);put(ctrl,0x88+7*0x80,7);
        models[7].path("pl\\f_face\\face000\\mod\\f_face000");
        equipment(fields?original:follow);layered(follow);
    }
    void busy(bool on){put(work,0x2a0,uint8_t(on));}
    void set(int i,int id,std::string path={}){
        put(ctrl,0x88+i*0x80,id);
        auto entry=armorId(i,id);
        if(path.empty() && entry)path=armorPath(entry->model,i,sex);
        models[i].path(path);
        put(unit(i),12,uint8_t(8));
        put(ctrl,0x70+i*0x80,address(unit(i)));
        put(unit(i),0x2a0,address(models[i].table));
    }
    void set(Slots ids){for(int i=0;i<5;i++)set(i,ids[i]);}
    void equipment(Slots ids){for(int i=0;i<5;i++)put(work,0xcc+4*i,ids[i]);}
    void layered(Slots ids){for(int i=0;i<5;i++)put(work,0xe4+4*i,ids[i]);}
    Slots getIds(){
        Slots ids;
        for(int i=0;i<5;i++)ids[i]=hunter::get<int>(address(ctrl),0x88+0x80*i);
        return ids;
    }
    void finish(){
        for(int i=0;i<5;i++)if(pending[i]>=0)set(i,pending[i]);
        pending=follow;defer=echo=0;
    }
};
struct Call {int seat,part,id;Time now;};
struct Game {
    inline static Game* active=nullptr;
    Bytes globals=Bytes(0x51c4650),manager=Bytes(0x60),roster=Bytes(0x7500);
    P base=address(globals);
    std::array<Hunter,16> players{};
    int me=3;
    Time now=10000,lastScan{};
    Scheduler scheduler{};
    std::vector<Call> calls;
    unsigned extra{};
    std::string deny;
    Rules cfg;
    RosterView view;
    int peak{};
    bool helm{},slow{};
    void (*onFace)(Hunter&){};
    Game(){active=this;reset();}
    static size_t row(int k){return 0x40+k*0x740;}
    void reset(Slots mine=bath){
        scheduler.clear();scheduler.next=0;scheduler.cursor=0;
        deny.clear();cfg={};view={};peak=0;calls.clear();extra=0;now+=1500;helm=slow=false;onFace=nullptr;
        hunterViews.store({});prioritySeat=-1;rescanHunters=true;panelShown=false;
        std::fill(roster.begin(),roster.end(),uint8_t{});
        put(globals,0x50139a0,address(manager));put(globals,0x500eca0,address(roster));
        put(roster,0,base+0x33fe5b0);put(manager,0x50,address(players[me].actor));
        join(me,mine);
    }
    Hunter& join(int k,Slots original=all(508),char sex='f',bool fields=true,P token=99){
        auto& p=players[k];
        p.init(base,k,sex,original,fields,k==me);
        put(roster,row(k),base+0x33fe588);put(roster,row(k)+8,token);put(roster,row(k)+0x18,address(p.actor));
        return p;
    }
    void leave(int k){put(roster,row(k)+0x18,P{});}
    static void issue(P ctrl,int part,int id) {
        auto& g=*active;
        for(auto& p:g.players)if(address(p.ctrl)==ctrl) {
            if(part==6 || part==7){
                put(p.ctrl,0x88+0x80*part,id);
                auto sex=hunter::get<unsigned char>(address(p.actor),0x7624)?'f':'m';
                p.models[part].path(part==7?facePath(sex,id):hairPath(id));
                return;
            }
            check(part>=0 && part<5 && armorId(part,id),"invalid setter request");
            check(hunter::get<P>(address(g.roster),row(p.index)+0x18)==address(p.actor),"stale owner");
            g.calls.push_back({p.index,part,id,g.now});
            if(g.slow)std::this_thread::sleep_for(std::chrono::milliseconds(3));
            auto bit=1u<<part;
            if(p.fail&bit)return;
            if((p.echo|p.defer)&bit){
                p.pending[part]=id;
                if(p.echo&bit)put(p.ctrl,0x88+0x80*part,id);
                return;
            }
            auto sex=hunter::get<unsigned char>(address(p.actor),0x7624)?'f':'m';
            p.set(part,id,armorPath(armorId(part,id)->model,part,sex));
            return;
        }
        throw std::runtime_error("unknown controller");
    }
    static void accessoryCall(P ctrl,int part,int){
        check(part==6 || part==7,"bad accessory");
        ++active->extra;
        if(part==7 && active->onFace)for(auto& p:active->players)
            if(address(p.ctrl)==ctrl){active->onFace(p);break;}
    }
    void scan(){
        lastScan=now;
        Batch batch{now};batch.equip=issue;batch.extra=accessoryCall;
        batch.hasModel=[](const std::string& path){
            return active->deny.empty() || path.find(active->deny)==path.npos;
        };
        batch.focus=prioritySeat.exchange(-1);batch.helmFace=helm;
        auto n=calls.size();
        view=scheduler.poll(base,cfg,batch);
        publishHunters(view);
        peak=std::max(peak,int(calls.size()-n));
        check(peak<=maxBatch,"excess dispatches per frame");
    }
    void step(unsigned duration=16){
        now+=duration;
        if(rescanHunters.exchange(false) || now>=scheduler.next)scan();
    }
    void run(unsigned duration=320){
        auto end=now+duration;while(now<end)step();
    }
    void request(Slots shared){cfg.peers=shared;rescanHunters=true;step();}
    void edit(int slot,Slots value){
        check(changePersonal(slot,view.rows[slot].generation,value),"personal rule edit");
        step();
    }
    void wait(unsigned ms=320){run(ms);}
    void stable(){rescanHunters=true;step();run(135);}
    bool clean(){return scheduler.managed==0;}
};
}
