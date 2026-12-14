#pragma once

#include "platform/ps4/display/ingame/GnmMemory.hpp"

namespace Winshipping::Ps4::Ingame {

// Native allocation callbacks for a game-process GnmMemoryLease. The protection
// query must report all 0x33 CPU/GPU bits; a CPU-only report is rejected. This
// only maps memory and does not establish CPU-to-GPU cache visibility or submit GPU work.
GnmMemoryOps makeNativeGnmMemoryOps();

}
