#pragma once

#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"

namespace Winshipping::Ps4::Ingame {

// Uses the current process's protected read service and checks complete command ranges
// against CPU-readable mappings. The check is a snapshot, not a lifetime guarantee.
GnmSubmitReadOps makeNativeGnmSubmitReadOps();

}
