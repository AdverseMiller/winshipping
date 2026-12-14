#include "ui/ItemIconCatalog.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

namespace Winshipping::Ui {
namespace {

constexpr unsigned IconSize = 40;
constexpr std::size_t IconBytes = IconSize * IconSize * 4;
constexpr unsigned char BundleMagic[8] = {'W', 'S', 'I', 'C', 'O', 'N', 'S', '1'};

std::uint16_t read16(const unsigned char* bytes) { return static_cast<std::uint16_t>(bytes[0] | (static_cast<unsigned>(bytes[1]) << 8)); }
std::uint32_t read32(const unsigned char* bytes) { return bytes[0] | (static_cast<std::uint32_t>(bytes[1]) << 8) | (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24); }

std::shared_ptr<const Vancar::Ui::UiBitmap> decodeRgba(const unsigned char* bytes) {
    auto bitmap = std::make_shared<Vancar::Ui::UiBitmap>();
    bitmap->width = IconSize;
    bitmap->height = IconSize;
    bitmap->pixels.resize(IconSize * IconSize);
    for (std::size_t pixel = 0; pixel < bitmap->pixels.size(); ++pixel) {
        const unsigned red = bytes[pixel * 4];
        const unsigned green = bytes[pixel * 4 + 1];
        const unsigned blue = bytes[pixel * 4 + 2];
        const unsigned alpha = (static_cast<unsigned>(bytes[pixel * 4 + 3]) * 3U + 127U) / 255U;
        bitmap->pixels[pixel] = (alpha << 30U) | ((red * 1023U / 255U) << 20U) | ((green * 1023U / 255U) << 10U) | (blue * 1023U / 255U);
    }
    return bitmap;
}

}

ItemIconCatalog::ItemIconCatalog(std::filesystem::path directory) {
    if (directory.empty()) {
        std::error_code error;
        const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
        if (!error) directory = executable.parent_path().parent_path() / "assets" / "item-icons";
        else directory = "assets/item-icons";
    }
    directory_ = std::move(directory);
    std::ifstream catalog(directory_ / "catalog.tsv");
    std::string line;
    while (std::getline(catalog, line)) {
        if (line.empty() || line[0] == '#') continue;
        const std::size_t first = line.find('\t');
        const std::size_t second = first == std::string::npos ? first : line.find('\t', first + 1);
        if (first == std::string::npos || second == std::string::npos) continue;
        const std::string name = normalize(line.substr(0, first));
        const std::string file = line.substr(first + 1, second - first - 1);
        if (name.empty() || file.find('/') != std::string::npos || file.find("..") != std::string::npos) continue;
        files_.emplace(name, file);
    }
}

ItemIconCatalog::ItemIconCatalog(const unsigned char* bundle, std::size_t bundleSize) {
    if (!bundle || bundleSize < 16 || !std::equal(BundleMagic, BundleMagic + sizeof(BundleMagic), bundle)) return;
    const std::uint32_t names = read32(bundle + 8);
    const std::uint32_t icons = read32(bundle + 12);
    if (!names || !icons || names > 10000 || icons > 10000) return;
    std::size_t cursor = 16;
    std::vector<std::pair<std::string, std::uint16_t>> entries;
    entries.reserve(names);
    for (std::uint32_t index = 0; index < names; ++index) {
        if (cursor > bundleSize || bundleSize - cursor < 4) return;
        const std::uint16_t length = read16(bundle + cursor);
        const std::uint16_t icon = read16(bundle + cursor + 2);
        cursor += 4;
        if (!length || icon >= icons || cursor > bundleSize || length > bundleSize - cursor) return;
        const std::string key = normalize(std::string_view(reinterpret_cast<const char*>(bundle + cursor), length));
        if (key.empty()) return;
        entries.emplace_back(key, icon);
        cursor += length;
    }
    if (cursor > bundleSize || icons > (bundleSize - cursor) / IconBytes || bundleSize - cursor != static_cast<std::size_t>(icons) * IconBytes) return;
    for (const auto& entry : entries) embedded_.emplace(entry.first, bundle + cursor + static_cast<std::size_t>(entry.second) * IconBytes);
}

std::string ItemIconCatalog::normalize(std::string_view name) {
    std::string key;
    key.reserve(name.size());
    bool space = false;
    for (unsigned char character : name) {
        if (std::isalnum(character)) {
            if (space && !key.empty()) key += ' ';
            key += static_cast<char>(std::tolower(character));
            space = false;
        } else space = true;
    }
    return key;
}

std::shared_ptr<const Vancar::Ui::UiBitmap> ItemIconCatalog::find(std::string_view name) {
    const std::string key = normalize(name);
    const auto cached = loaded_.find(key);
    if (cached != loaded_.end()) return cached->second;
    const auto embedded = embedded_.find(key);
    if (embedded != embedded_.end()) {
        auto bitmap = decodeRgba(embedded->second);
        loaded_[key] = bitmap;
        return bitmap;
    }
    const auto entry = files_.find(key);
    if (entry == files_.end()) return {};
    std::array<unsigned char, IconBytes> bytes{};
    std::ifstream input(directory_ / entry->second, std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || input.peek() != std::char_traits<char>::eof()) return {};
    auto bitmap = decodeRgba(bytes.data());
    loaded_[key] = bitmap;
    return bitmap;
}

}
