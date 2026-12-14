#include "items/AmmoPickup.hpp"

#include <cctype>
#include <string>

namespace Winshipping::Items {

std::string_view ammoPickupCatalogName(std::string_view displayName) {
    std::string key;
    key.reserve(displayName.size());
    bool space = false;
    for (unsigned char character : displayName) {
        if (std::isalnum(character)) {
            if (space && !key.empty()) key += ' ';
            key += static_cast<char>(std::tolower(character));
            space = false;
        } else space = true;
    }
    if (key.compare(0, 5, "ammo ") == 0) key.erase(0, 5);
    if (key.size() >= 5 && key.compare(key.size() - 5, 5, " ammo") == 0) key.erase(key.size() - 5);
    if (key == "light bullets" || key == "light") return "Ammo: Light Bullets";
    if (key == "medium bullets" || key == "medium") return "Ammo: Medium Bullets";
    if (key == "heavy bullets" || key == "heavy") return "Ammo: Heavy Bullets";
    if (key == "shells" || key == "shotgun shells" || key == "shotgun") return "Ammo: Shells";
    if (key == "rockets" || key == "rocket") return "Ammo: Rockets";
    if (key == "arrows" || key == "arrow") return "Ammo: Arrows";
    if (key == "energy cells" || key == "energy cell") return "Ammo: Energy Cells";
    return {};
}

bool shouldDisplayPickup(std::string_view displayName, bool includeAmmo) { return includeAmmo || ammoPickupCatalogName(displayName).empty(); }

}
