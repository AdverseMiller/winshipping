#include "platform/ps4/assets/EmbeddedItemIcons.hpp"
#include "ui/ItemOverlay.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    assert(argc == 3);
    const std::filesystem::path source = argv[1];
    const std::filesystem::path bundlePath = argv[2];
    std::ifstream stream(bundlePath, std::ios::binary);
    const std::vector<unsigned char> bundle{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    assert(!stream.bad() && !bundle.empty());
    Winshipping::Ui::ItemIconCatalog files{source};
    auto embedded = Winshipping::Ps4::Assets::embeddedItemIconCatalog();
    assert(files.catalogSize() == embedded.catalogSize() && embedded.catalogSize() >= 750);
    for (const char* name : {"Small Shield Potion", "Tactical Submachine Gun", "Suppressed Submachine Gun", "Pump Shotgun"}) {
        const auto original = files.find(name);
        const auto packed = embedded.find(name);
        assert(original && packed && original->width == packed->width && original->height == packed->height && original->pixels == packed->pixels);
    }
    assert(!embedded.find("A missing item name") && !files.find("A missing item name"));
    Vancar::Ui::UiDrawList fallback;
    Winshipping::Ui::drawItemMarkers(fallback, embedded, {{"Uncatalogued Widget", Unreal::ItemRarity::Rare, 10.0, 70, 90}}, 240, 120);
    assert(std::any_of(fallback.commands().begin(), fallback.commands().end(), [](const auto& command) { return command.type == Vancar::Ui::UiCommandType::Text && std::string_view(command.text.data(), command.textLength) == "UW"; }));
    Winshipping::Ui::ItemIconCatalog truncated{bundle.data(), bundle.size() - 1};
    assert(truncated.catalogSize() == 0 && !truncated.find("Pump Shotgun"));
    std::vector<unsigned char> corrupt = bundle;
    corrupt[0] = 'X';
    Winshipping::Ui::ItemIconCatalog badMagic{corrupt.data(), corrupt.size()};
    assert(badMagic.catalogSize() == 0 && !badMagic.find("Pump Shotgun"));
}
