#pragma once

#include <optional>

namespace Winshipping::Ps4::Agent {

inline bool eligibleChestRarity(std::optional<bool> rare, bool avoidRare) { return rare.has_value() && (!avoidRare || !*rare); }

}
