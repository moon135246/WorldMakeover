// Exercise the actual Hub child controls without making a visible window,
// changing focus, or loading a game. Do not poll the game to trigger a scan.
void hotCatalog(Surface& page){
    auto& service=page.service;
    auto before=rules.load();auto saved=page.v.target;
    auto pump=[&](){
        service.scan(GetTickCount64());
        page.refreshList();
    };
    auto tab=[&](Tab t){page.click({Hit::Category,int(t)});pump();};
    auto awaitRows=[&](auto ready,const char* message){
        auto start=GetTickCount64();
        do{
            pump();
            if(ready())return;
            Sleep(15);
        }while(GetTickCount64()-start<1800);
        throw std::runtime_error(message);
    };
    auto empty=[&]{return page.v.rows.empty();};
    auto bath=[&]{return page.v.rows.size()==1 && page.v.rows.front().model==L"pl106_0000";};
    auto root=nativeRoot/"pl/f_equip/pl106_0000";
    auto preset=nativeRoot/"plugins/WorldDiff/Presets/pl106_0000.wdp";
    auto old=nativeRoot.parent_path()/"held-out";
    SetWindowTextW(page.filter,L"浴场");
    tab(Tab::Installed);require(bath(),"initial bath");
    auto previous=service.contents.load();
    auto oldRow=previous->catalog.rows(true,false,Tab::Installed,L"浴场").at(0);
    fs::rename(root,old);fs::rename(preset,old/"previous.wdp");
    awaitRows(empty,"uninstall on open installed page");
    require(oldRow.donor && oldRow.donor->installed==31 &&
            previous->catalog.rows(true,false,Tab::Installed,L"浴场").size()==1 &&
            !findDonor("set:f:pl106_0000")->installed,"snapshot lifetime across uninstall");
    tab(Tab::Keys);require(empty(),"cold keyed page");
    std::string bytes(256,0);
    auto set=[&](size_t off,auto value){std::memcpy(bytes.data()+off,&value,sizeof(value));};
    std::memcpy(bytes.data(),"MOD\0\xed\0",6);set(8,uint16_t(1));set(72,104ull);
    for(unsigned off:{80,88,96})set(off,184ull);
    std::memcpy(bytes.data()+208,"MHWKEYS",7);set(216,2u);set(220,24ull);set(232,1u);
    unsigned crc=~0u;
    for(size_t i=232;i<bytes.size();i++){
        crc^=static_cast<unsigned char>(bytes[i]);
        for(int k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    set(228,~crc);
    auto arm=root/"arm/mod/f_arm106_0000.mod3";
    fs::create_directories(arm.parent_path());
    std::ofstream(arm,std::ios::binary)<<bytes;
    awaitRows(bath,"new arm visible without an equip request");
    require(page.v.rows[0].installed==4 && page.v.rows[0].keyed==4,"one installed arm, one keyed arm");
    auto catalog=service.contents.load();
    require(catalog->catalog.rows(true,true,Tab::Keys,L"浴场").empty() &&
            catalog->catalog.rows(true,false,Tab::Keys,L"浴场").size()==1,"NPC sex filter");
    auto stamp=fs::last_write_time(arm);
    auto overwrite=[&](char first){
        bytes[208]=first;std::ofstream(arm,std::ios::binary)<<bytes;
        fs::last_write_time(arm,stamp);
    };
    overwrite('X');awaitRows(empty,"same-size same-time envelope removed");
    overwrite('M');awaitRows(bath,"same-size same-time envelope restored");
    tab(Tab::Presets);require(empty(),"preset independent from installation");
    fs::rename(old/"previous.wdp",preset);
    awaitRows(bath,"preset copied after the model without equip");
    require(page.v.rows[0].preset && page.v.rows[0].installed==4,"all fields in new snapshot");
    fs::rename(root,nativeRoot.parent_path()/"arm-alone");
    awaitRows([&]{return bath() && !page.v.rows.front().installed && !page.v.rows.front().keyed;},
              "preset remains after model removal");
    tab(Tab::Installed);require(empty(),"preset does not imply loose files");
    fs::rename(old,root);
    awaitRows([&]{return bath() && page.v.rows.front().installed==31;},"full outfit reappears");
    require(page.v.target==saved && page.query==L"浴场" && page.v.tab==Tab::Installed &&
            rules.load()==before && service.incoming.empty(),"refresh preserves filter and rules");
    SetWindowTextW(page.filter,L"pl131_0000");
    tab(Tab::Keys);require(empty(),"before face install");
    auto portrait=nativeRoot/(hunter::facePath('f',4)+".mod3");
    fs::create_directories(portrait.parent_path());
    std::ofstream(portrait,std::ios::binary)<<bytes;
    auto onlyFace=[&]{return page.v.rows.size()==1 && page.v.rows[0].faceKeys && !page.v.rows[0].installed;};
    awaitRows(onlyFace,"install standalone face");
    auto fixed=fs::last_write_time(portrait);
    bytes[208]='X';std::ofstream(portrait,std::ios::binary)<<bytes;
    fs::last_write_time(portrait,fixed);awaitRows(empty,"face keys removed with identical timestamp");
    tab(Tab::Installed);
    require(page.v.rows.size()==1 && !page.v.rows[0].faceKeys && page.v.rows[0].faceInstalled,"ordinary face-only mod");
    bytes[208]='M';std::ofstream(portrait,std::ios::binary)<<bytes;
    fs::last_write_time(portrait,fixed);awaitRows(onlyFace,"restore standalone face");
    fs::rename(portrait.parent_path().parent_path(),nativeRoot.parent_path()/"retired-face");
    awaitRows(empty,"face directory removed");
    require(rules.load()==before && service.incoming.empty(),"passive scan does not equip");
    pass("standalone face add, overwrite, folder removal and key filter on live hidden Hub page");
    tab(Tab::All);pass("live Hub catalog: install, uninstall, same stamp, late preset, gender, query, old row lifetime");
}
