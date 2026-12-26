// SPDX-License-Identifier: GPL-3.0-only
// Optional Astera Loader plugin. Only AL drives this DLL. It does not load
// WorldMakeover itself, own a game hook or depend on the rendering backend.
#include "AsteraFrame.h"
#include "Version.h"
#include "../third_party/al/al_plugin.h"
#include <atomic>

namespace {
using wm::astera::Callback;
std::atomic<Callback> client{};
std::atomic<bool> subscribed{},stopping{};

void AL_CALL begin(al_plugin_t*,al_frame_event_t event,const al_frame_info_t* frame,void*) {
    if(event!=AL_FRAME_BEGIN || !frame || frame->size<sizeof(*frame) || stopping.load())return;
    auto call=client.load();
    if(!call)return;
    // BEGIN is serialized on AL's frame thread. Do not replay the same
    // frame on re-entry, or count swap-chain presents as game updates.
    static bool busy{},seen{};
    static uint64_t last{};
    if(busy || (seen && last==frame->index))return;
    seen=true;last=frame->index;busy=true;
    call(last);
    busy=false;
}
void AL_CALL phase(al_plugin_t*,al_phase_t when,const void*) {
    if(when==AL_PHASE_EXITING || when==AL_PHASE_SHUTDOWN)stopping.store(true);
}
constexpr al_plugin_info_t info{
    sizeof(al_plugin_info_t), AL_API_VERSION, "world_makeover_frame",
    "World Makeover (frame service)", WMP_VERSION,
    AL_PHASE_BIT(AL_PHASE_EXITING)|AL_PHASE_BIT(AL_PHASE_SHUTDOWN),
    0,nullptr,nullptr,nullptr,phase,nullptr};
}
extern "C" AL_PLUGIN_EXPORT const al_plugin_info_t* AL_CALL al_plugin_info() {
    return &info;
}
extern "C" AL_PLUGIN_EXPORT al_result_t AL_CALL al_plugin_init(const al_api_t* api,const al_init_t* init) {
    if(!api || api->size<sizeof(*api) || !api->get_interface || !init ||
       init->size<sizeof(*init) || !init->self || subscribed.load() || stopping.load())return AL_ERROR;
    auto frames=static_cast<const al_frame_t*>(api->get_interface(init->self,AL_FRAME_INTERFACE,AL_FRAME_VERSION));
    if(!frames || frames->size<sizeof(*frames) || AL_VERSION_MAJOR(frames->version)!=1 ||
       !frames->subscribe || !frames->status)return AL_ERROR;
    al_frame_status_t status{};
    status.size=sizeof(status);
    frames->status(init->self,&status);
    if(status.state!=AL_FRAME_WAITING && status.state!=AL_FRAME_RUNNING)return AL_ERROR;
    if(!frames->subscribe(init->self,AL_FRAME_BEGIN,begin,nullptr))return AL_ERROR;
    subscribed.store(true);
    return AL_OK;
}
extern "C" AL_PLUGIN_EXPORT uint32_t AL_CALL WorldMakeoverBindFrameV1(Callback fn) {
    if(!fn || !subscribed.load() || stopping.load())return 0;
    Callback expected{};
    return client.compare_exchange_strong(expected,fn) || expected==fn;
}
