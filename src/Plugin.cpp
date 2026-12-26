// SPDX-License-Identifier: GPL-3.0-only
#include "Makeover.h"
#include "WorldUploadHeap/WorldUploadHeap.h"
#include "NpcVariants.h"
namespace {
DWORD WINAPI start(void*) {
    using namespace wm;
    wchar_t path[32768]{};
    if(!GetModuleFileNameW(nullptr,path,32768) ||
       _wcsicmp(fs::path(path).filename().c_str(),L"MonsterHunterWorld.exe")) return 0;
    try {
        worldheap::start("WorldMakeover");
        nativeRoot=fs::path(path).parent_path()/L"nativePC";
        settingsDir=nativeRoot/L"plugins"/L"WorldMakeover";
        load();
        log("World Makeover " WMP_VERSION " pid="+std::to_string(GetCurrentProcessId()));
        beginVariantSession();
        install();
        panelLoop();
    } catch(const std::exception& e) { log(e.what()); }
    return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,void*) {
    if(reason==DLL_PROCESS_ATTACH) {
        wm::module=h;
        DisableThreadLibraryCalls(h);
        auto worker=CreateThread(nullptr,0,start,nullptr,0,nullptr);
        if(worker) CloseHandle(worker);
    }
    return TRUE;
}
