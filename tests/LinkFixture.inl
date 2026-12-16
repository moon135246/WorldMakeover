#include <sstream>
void linkFixture(const fs::path& dest,Contents data,View v){
    using namespace wm::wardrobe;
    for(unsigned ver:{1u,2u}){
        std::string bytes(104+80+24+24+24,0);
        auto set=[&](size_t off,auto val){std::memcpy(bytes.data()+off,&val,sizeof(val));};
        std::memcpy(bytes.data(),"MOD\0\xed\0",6);set(8,uint16_t(1));set(72,104ull);
        for(unsigned off:{80,88,96})set(off,184ull);
        std::memcpy(bytes.data()+208,"MHWKEYS",7);set(216,ver);set(220,24ull);set(232,1u);
        unsigned crc=~0u;
        for(size_t i=232;i<bytes.size();i++){
            crc^=static_cast<unsigned char>(bytes[i]);
            for(int n=0;n<8;n++)crc=crc&1?(crc>>1)^0xedb88320u:crc>>1;
        }
        set(228,~crc);
        auto read=[&]{std::istringstream f(bytes);return readExtension(f,bytes.size());};
        require(read()==(ver==1?Extension::V1:Extension::V2),"MOD3 envelope");
        bytes.back()=1;require(!keyed(read()),"bad checksum rejected");
        set(96,UINT64_MAX);require(!keyed(read()),"bad tail rejected");
    }
    auto ice=findDonor("set:f:pl105_0000");auto bath=findDonor("set:f:pl106_0000");
    require(ice&&bath,"fixture sets");
    for(auto d:{ice,bath})data.catalog.shapes[d->pieces[2]]=Extension::V1;
    auto updated=data;
    updated.catalog.shapes.erase(ice->pieces[2]);
    require(!updated.sameRows(data) && !updated.same(data),"refresh only changed shape catalog");
    auto list=data.catalog.rows(true,false,Tab::Keys,L"");
    require(list.size()==2 && list[0].keyed==4 && data.catalog.rows(true,true,Tab::Keys,L"").empty(),"per sex and part");
    require(data.catalog.rows(false,false,Tab::Keys,L"",nullptr,'m').empty(),"male hunter filter");
    v.tab=Tab::Keys;v.cursor={};v.subject.actor=7;v.subject.npc=710;
    for(int i=0;i<5;i++)v.subject.pieces[i]={uintptr_t(10+i),uintptr_t(20+i),(i==3?bath:ice)->pieces[i],i>1};
    data.catalog.presets={L"pl105_0000"};
    v.fileBits=data.catalog.presetFiles(v.subject);
    require(v.fileBits==23 && diffSummary(v,0).find(L"尚未核验")!=std::wstring::npos,"series only");
    v.subject.invalid=4;require(std::wstring(diffLabel(v,4))==L"不符","mismatched mesh");v.subject.invalid=0;
    require(std::wstring(diffLabel(v,4))==L"有预设","no false native visibility");
    v.subject.unlisted=1;
    require(std::wstring(diffLabel(v,1))==L"未收录","unlisted helmet");
    v.instances=2;v.extensions[2]=Extension::V1;v.diffBits=30;
    static WSK_Actor actor{};actor={};actor.actor=7;actor.npc=710;actor.kind=WSK_NPC;actor.keyCount=1;
    actor.target={42,2};strcpy_s(actor.preset,"月辰组合");
    static WSK_Key key{};key={};key.id=1;key.attachment=12;key.model=22;key.part=2;
    strcpy_s(key.owner,"WorldDiff");strcpy_s(key.path,ice->pieces[2].c_str());
    static WSK_Claim claim{};claim={};claim.op=WSK_VALUE;claim.key=1;claim.remainingMs=300;
    strcpy_s(claim.owner,"WorldDiff");
    WSK_API reader{WSK_ABI,sizeof(WSK_API),255,0,sizeof(actor),sizeof(key),sizeof(WSK_Entry),sizeof(WSK_Edit),sizeof(WSK_Result),sizeof(WSK_Target)};
    reader.claimSize=sizeof(claim);reader.revision=[]()->uint64_t{return 2;};
    reader.actors=[](WSK_Actor* p,unsigned n){if(n)*p=actor;return 1;};
    reader.keys=[](WSK_Target,WSK_Key* p,unsigned n){if(n)*p=key;return 1;};
    reader.claims=[](WSK_Target,WSK_Claim* p,unsigned n){if(n)*p=claim;return 1;};
    auto check=[&]{Reading out;out.subject=v.subject;inspect(reader,out);return out;};
    auto sample=check();require(sample.controlled==4 && sample.preset==L"月辰组合","live control and UTF8");
    reader.size=0;require(check().state==LinkState::Old,"old ABI");reader.size=sizeof(reader);
    ++key.model;require(!check().controlled,"reused model");--key.model;
    ++key.attachment;require(!check().controlled,"reused slot");--key.attachment;
    actor.kind=WSK_CINEMATIC;require(!check().controlled,"cinematic separation");actor.kind=WSK_NPC;
    actor.target.revision=0;require(!check().controlled,"revision");actor.target.revision=2;
    claim.status=WSK_CONFLICT;require(!check().controlled,"lost ownership");claim.status=WSK_OK;
    actor.status=WSK_DISABLED;require(check().state==LinkState::Disabled && !check().controlled,"disabled actor");actor.status=WSK_OK;
    auto peerSubject=v.subject;peerSubject.npc=0;peerSubject.remote=true;peerSubject.record=91;peerSubject.token=1001;peerSubject.seat=3;
    auto slot=actor;slot.kind=WSK_PEER;slot.slot=3;slot.record=91;slot.token=1001;
    require(sameActor(peerSubject,slot),"peer slot and token");++slot.record;
    require(!sameActor(peerSubject,slot),"recycled peer");--slot.record;slot.slot=4;
    require(!sameActor(peerSubject,slot),"changed peer slot");
    key.flags=WSK_MANUAL;require(check().manual==4,"manual status");
    actor.status=WSK_PARTIAL;key.flags=noFaceFlag;require(!check().controlled && check().state==LinkState::NoFace,"unavailable face");
    key.flags|=equipmentFlag;require(check().controlled==4 && check().faceMissing,"equipment only");
    key.status=WSK_UNAVAILABLE;require(!check().controlled,"negative key status");key.status=WSK_OK;
    actor.status=WSK_UNAVAILABLE;require(!check().controlled,"unavailable actor");
    v.reading=std::make_shared<Reading>(sample);
    shot(dest/L"形态键筛选.png",data,v,975,627,144);
    v.showLink=true;
    shot(dest/L"联动详情.png",data,v,975,627,144);
    shot(dest/L"联动小窗.png",data,v,393,238,96,true);
    require(v.hit(1220,22,1000).hit==Hit::Link && v.hit(1045,261,1000).hit==Hit::None,"inspect must not undo");
    pass("shape envelope, filtering, ownership, manual/partial states, actor and mount changes, localized details");
}
