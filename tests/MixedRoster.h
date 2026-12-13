#pragma once
// Extended integration test for the production scheduler. The oracle uses only
// the last user selection, native event history and the requested local outfit.
// Never ask the engine being tested to tell us what its result should be.
namespace {
void mixedLobby(fixture::Game& g) {
    using namespace fixture;
    constexpr int nativeIds[]{508,705,665};
    constexpr int cells[]{-3,-3,-2,-1,300,512};
    constexpr int shared[]{-2,-1,300,512};
    auto localMask=[](unsigned value) {
        Slots ids{};
        for(int i=0;i<5;i++)ids[i]=(value&(1u<<i))?512:300;
        return ids;
    };
    const int save=g.me;
    unsigned checks{},turnover{},nativeChanges{},bursts{},failedPieces{},calls{},departs{};
    for(int local=0;local<16;local++) {
        g.me=local;
        g.reset(bath);
        std::array<Slots,16> original{},individual{};
        std::array<char,16> sex{};
        unsigned seed=0x13bac09du^unsigned(local*12971);
        auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
        for(int k=0;k<16;k++) {
            individual[k]=inheritAll;
            if(k==local){sex[k]='f';original[k]=bath;continue;}
            for(int i=0;i<5;i++)original[k][i]=nativeIds[(k+i+local)%3];
            sex[k]=(k+local)%2?'m':'f';
            g.join(k,original[k],sex[k],k%3!=0,P(100+k));
        }
        g.stable();
        auto resolved=[&](int k) {
            Slots out{};
            for(int i=0;i<5;i++){
                int mine=g.cfg.self[i]<0?original[local][i]:g.cfg.self[i];
                if(k==local){out[i]=mine;continue;}
                int id=individual[k][i]==-3?g.cfg.peers[i]:individual[k][i];
                out[i]=id==-1?original[k][i]:id==-2?mine:id;
            }
            return out;
        };
        auto verify=[&](int round,int except=-1){
            for(int k=0;k<16;k++){
                if(k==except)continue;
                auto expected=resolved(k);
                auto& row=g.view.rows[k];
                auto actual=g.players[k].getIds();
                auto label=" self="+std::to_string(local)+" seat="+std::to_string(k)+" round="+std::to_string(round);
                check(row.local==(k==local) && row.sex==sex[k] && row.finished==31 && !row.failed,"status"+label);
                for(int i=0;i<5;i++){
                    auto about=label+" piece="+std::to_string(i);
                    check(expected[i]==actual[i] && actual[i]==row.actual[i] && row.target[i]==expected[i],
                          "appearance"+about+" expected="+std::to_string(expected[i])+" got="+std::to_string(actual[i]));
                    check(row.original[i]==original[k][i],"wrong saved native"+about);
                    check(g.players[k].models[i].table[15]==sex[k],"wrong gender"+about);
                    ++checks;
                }
            }
        };
        for(int round=0;round<32;round++){
            // One person leaves. Its actor, controller and slot are all reused.
            if(round%8==3){
                int k=(local+round)%16;
                auto old=g.view.rows[k].generation;
                individual[k]=wolf;
                g.edit(k,wolf);g.run(430);
                g.leave(k);rescanHunters=true;g.run(336);
                check(!g.view.rows[k].generation && !(g.scheduler.managed&(1u<<k)),"vacancy not cleared");
                ++departs;
                individual[k]=inheritAll;
                sex[k]=sex[k]=='f'?'m':'f';
                original[k]=all(nativeIds[round%3]);
                g.join(k,original[k],sex[k],false,P(900+round));g.stable();g.run(438);
                check(g.view.rows[k].generation!=old && !changePersonal(k,old,wolf)
                    && g.view.rows[k].personal==inheritAll,"stale personal selection");
                verify(round);++turnover;
            }
            // Actual native waist changed, with metadata arriving before the model.
            if(round%8==5){
                int k=(local+round+4)%16;
                auto& p=g.players[k];
                int newId=original[k][3]==508?705:508;
                original[k][3]=newId;
                p.busy(true);p.equipment(original[k]);rescanHunters=true;g.run(176);
                p.set(3,newId);p.busy(false);g.run(980);
                verify(round);++nativeChanges;
            }
            // The party changes its mind before previous choices have settled.
            // Two intermediate settings are each allowed one real scheduler tick.
            for(int n=0;n<3;n++){
                g.cfg.self=localMask(unsigned(round+n-2)&31);
                for(auto& id:g.cfg.peers)id=shared[next()%4];
                for(int k=0;k<16;k++)if(k!=local){
                    auto& personal=individual[k];
                    for(auto& id:personal)id=cells[next()%6];
                    if(k==(local+1)%16)personal=inheritAll;
                    if(k==(local+2)%16)personal=follow;
                    if(k==(local+3)%16)personal=all(copyLocal);
                    check(changePersonal(k,g.view.rows[k].generation,personal),"personal change rejected");
                }
                g.step();
                ++bursts;
            }
            g.run(1050);verify(round);
            auto before=g.calls.size();g.run(320);
            check(before==g.calls.size(),"stable roster repeated writes");
        }
        // One failed piece must not prevent the 14 remaining players from
        // equipping successfully. Recover after a real backoff, then undo all.
        int bad=(local+5)%16;
        auto& p=g.players[bad];
        g.cfg.self=follow;g.cfg.peers=follow;
        for(int k=0;k<16;k++)if(k!=local){
            individual[k]=inheritAll;
            check(changePersonal(k,g.view.rows[k].generation,inheritAll),"reset personal");
        }
        g.run(900);
        verify(32);
        check(g.clean(),"leaked snapshot before failure");
        p.fail=8;
        g.request(wolf);
        g.run(2660);verify(33,bad);
        check((g.view.rows[bad].failed&8)!=0 && p.getIds()[3]==original[bad][3],"failed waist feedback");
        p.fail=0;g.run(6300);verify(34);++failedPieces;
        g.request(follow);g.run(1010);verify(35);
        check(g.clean() && g.peak<=5,"mixed cleanup or budget");
        calls+=unsigned(g.calls.size());
    }
    g.me=save;g.reset();
    std::cout<<"PASS mixed roster local seat=1..16 mixes=32 bursts="<<bursts
             <<" native changes="<<nativeChanges<<" vacancy/rejoin="<<departs<<"/"<<turnover
             <<" failure recoveries="<<failedPieces<<" verified parts="<<checks<<" issued="<<calls<<"\n";
}
}
