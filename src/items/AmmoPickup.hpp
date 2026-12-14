#pragma once

#include <string_view>

namespace Winshipping::Items {

std::string_view ammoPickupCatalogName(std::string_view displayName);
bool shouldDisplayPickup(std::string_view displayName, bool includeAmmo);

}
