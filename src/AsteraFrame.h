// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace wm::astera {
using Callback = void(__cdecl*)(uint64_t);
using Bind = uint32_t(__cdecl*)(Callback);
inline constexpr wchar_t moduleName[]=L"world_makeover_frame.dll";
inline constexpr char bindName[]="WorldMakeoverBindFrameV1";
// Astera loads its plugins before stracker_compat loads nativePC. Select a
// single clock for the process, including if the DLSS worker never arms.
enum class Clock { native, astera, unavailable };
constexpr Clock choose(bool asteraLoaded, bool dlssLoaded, bool adapterLoaded, bool canBind) {
    if(adapterLoaded && canBind && asteraLoaded)return Clock::astera;
    if(asteraLoaded || dlssLoaded || adapterLoaded)return Clock::unavailable;
    return Clock::native;
}
}
