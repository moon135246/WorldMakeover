// SPDX-License-Identifier: GPL-3.0-only
// Isolated policy and renderer invariants. No game, device or installed plugins.
#include "../src/WorldUploadHeap/WorldUploadHeap.cpp"
#include <stdexcept>
namespace worldheap {
static int checks;
void check(bool ok,const char* name){
    if(!ok)throw std::runtime_error(name);
    ++checks;
}
void policy(){
    Facts desktop{31621,16081,30701,14788,13535,0x1002,false,false,true};
    for(auto vendor:{0x1002u,0x10deu,0x8086u,0xffffu}){
        auto m=desktop;
        m.vendor=vendor;
        check(choose(m,0).recommended==512 && choose(m,0).target==512,"auto cap");
        check(choose(m,stock).target==stock && choose(m,stock).recommended==512,"default stock");
        for(int n:levels)check(choose(m,n).target==n,"discrete manual");
        m.uma=true;
        check(choose(m,0).phase==Phase::sharedMemory,"UMA");
        for(int n:levels)check(choose(m,n).target==stock,"UMA manual");
        m.uma=false;m.software=true;
        check(choose(m,1024).target==stock,"software");
        m.software=false;m.known=false;
        check(choose(m,0).target==stock && choose(m,1024).phase==Phase::unknown,"unknown budget");
    }
    for(auto [ram,target]:{std::pair{8192,192},{11263,192},{11264,256},{16384,256},
                          {19455,256},{19456,320},{24576,320},{28671,320},{28672,512}}){
        auto m=desktop;m.ram=ram;
        check(choose(m,0).target==target,"auto by RAM");
    }
    // A single missing budget must veto the new automatic tier. Lower
    // tiers may still be eligible even when a manual 512 request is refused.
    for(auto [fieldPtr,limit]:{std::pair{&Facts::ram,28672},{&Facts::free,11264},
                                {&Facts::commit,13312},{&Facts::sharedFree,3072},{&Facts::localFree,1024}}){
        auto m=desktop;m.*fieldPtr=limit;
        check(choose(m,0).target==512 && choose(m,512).target==512,"512 inclusive");
        --(m.*fieldPtr);
        int lower=(fieldPtr==&Facts::ram || fieldPtr==&Facts::localFree)?320:384;
        check(choose(m,0).target==lower,"512 auto fallback");
        check(choose(m,512).target==stock,"512 manual refused");
    }
    for(auto [fieldPtr,limit]:{std::pair{&Facts::ram,28672},{&Facts::free,12288},
                                {&Facts::commit,14336},{&Facts::sharedFree,4096},{&Facts::localFree,1024}}){
        auto m=desktop;m.*fieldPtr=limit;
        check(choose(m,1024).target==1024,"one GiB inclusive");
        --(m.*fieldPtr);
        check(choose(m,1024).target==stock && choose(m,1024).phase==Phase::budget,"one GiB refused");
        m.*fieldPtr=0;
        check(choose(m,0).target==stock,"missing headroom");
    }
    check(choose(desktop,2048).phase==Phase::invalid,"unsupported input");
    check(choose(desktop,-1).target==stock,"bad config");
}
void ringChecks(){
    Ring r{};
    check(!consistent(r,0),"no ring");
    r.reserved=65;
    reset(r,0x12340000,192*uint32_t(MiB));
    check(consistent(r,r.base) && !consistent(r,r.base+1),"mapped pointer");
    r.previous=r.base+r.bytes;
    check(!consistent(r,r.base),"cursor overflow");
    r.peak=42;r.spent=23;
    reset(r,0x40000000,1024*uint32_t(MiB));
    check(consistent(r,r.base) && r.bytes==1073741824 && r.base==0x40000000 &&
          r.cursor==r.base && r.previous==r.base && r.submitted==r.base &&
          !r.spent && !r.peak && r.reserved==65,"atomic replacement layout");
    check(idle(100,100,9,8) && !idle(100,104,9,8) && !idle(0,0,9,8),"queue empty");
    check(!idle(100,100,9,7) && !idle(100,100,9,9) && !idle(100,100,9,UINT64_MAX)
          && !idle(100,100,0,0),"in-flight, stale fence, device removed");
}
void settings(const fs::path& fixture){
    check(fixture.is_absolute() && SetEnvironmentVariableW(L"LOCALAPPDATA",fixture.c_str()),"sandbox");
    auto dir=folder();
    check(dir==fixture/L"MHWWorldShared" && load(dir)==stock,"missing setting");
    check(parse("\xef\xbb\xbfUploadHeapMiB=320\r\n")==320,"BOM");
    for(auto bad:{"","UploadHeapMiB=","UploadHeapMiB=-1","UploadHeapMiB=224","UploadHeapMiB=1024a",
                  "UploadHeapMiB=0\nUploadHeapMiB=512","UploadHeapMiB=999999999999999999999"})
        check(parse(bad)==-1,"invalid INI");
    Session s{};
    local.store(&s);
    check(!configure(256) && !status(true).actual,"unpublished mapping");
    s.protocol=1;s.pid=GetCurrentProcessId();s.length=sizeof s;
    s.initial=s.mode=s.target=s.actual=stock;
    s.phase=LONG(Phase::off);s.ready=signature;
    check(compatible(&s),"matching mapping");
    ++s.protocol;
    check(!configure(256),"future protocol");
    --s.protocol;--s.length;
    check(!configure(256),"bad length");
    ++s.length;++s.pid;
    check(!configure(256),"bad process");
    --s.pid;
    for(auto n:{192,0,256,320,384,512,1024}){
        check(configure(n) && load(dir)==n,"INI round trip");
        auto v=status(false);
        check(v.actual==stock && v.mode==n && v.restart==(n!=stock),"only next start changes");
    }
    check(!configure(1280) && load(dir)==1024,"preserve prior selection");
    auto tmp=dir/(L"UploadHeap."+std::to_wstring(GetCurrentProcessId())+L".tmp");
    check(writeNew(tmp,"held") && !configure(256) && load(dir)==1024 && s.mode==1024,"atomic write refusal");
    fs::remove(tmp);
    auto marker=dir/L"UploadHeap.pending";
    s.initial=1024;s.phase=LONG(Phase::previous);
    check(writeNew(marker,"1") && !status(false).restart,"interrupted initialization");
    check(configure(1024) && status(false).restart && !fs::exists(marker),"explicit rearm");
    check(!external(fixture) && !dx12(fixture),"missing game config");
    auto other=fixture/L"nativePC/plugins/LocalWardrobeHeapProbe.dll";
    fs::create_directories(other.parent_path());
    check(writeNew(other,"fixture") && external(fixture),"external owner");
    check(writeNew(fixture/L"config.ini","[GRAPHICS]\r\nEnableDX12=On\r\n") && !dx12(fixture),"only one flag");
    check(writeNew(fixture/L"graphics_option.ini","[GraphicsOption]\r\nDirectX12Enable=ON\r\n") && dx12(fixture),"DX12");
    check(!dx12Active() && load(dir)==1024,"INI and published capacity do not imply a live DX12 renderer");
    local.store(nullptr);
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc<2)return 2;
        worldheap::policy();
        worldheap::ringChecks();
        worldheap::settings(argv[1]);
        printf("PASS %d upload heap checks\n",worldheap::checks);
        return 0;
    }catch(const std::exception& e){
        fprintf(stderr,"FAIL %s\n",e.what());
        return 1;
    }
}
