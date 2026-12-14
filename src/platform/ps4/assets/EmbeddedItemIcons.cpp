#include "platform/ps4/assets/EmbeddedItemIcons.hpp"

#include <cstddef>

extern "C" const unsigned char _binary_item_icons_bundle_start[];
extern "C" const unsigned char _binary_item_icons_bundle_end[];

namespace Winshipping::Ps4::Assets {

Ui::ItemIconCatalog embeddedItemIconCatalog() {
    return Ui::ItemIconCatalog{_binary_item_icons_bundle_start, static_cast<std::size_t>(_binary_item_icons_bundle_end - _binary_item_icons_bundle_start)};
}

}
