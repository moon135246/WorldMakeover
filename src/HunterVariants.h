#pragma once
#include "HunterRead.h"
namespace wm::hunter {
// Called once per roster scan. Only stable, requested pieces are eligible.
void updateVariants(Addr base,const std::array<Observation,16>& observed,RosterView& views);
}
