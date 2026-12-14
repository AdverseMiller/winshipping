#pragma once

#include "ui/UiDrawList.hpp"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Winshipping::Ui {

class ItemIconCatalog {
  public:
    explicit ItemIconCatalog(std::filesystem::path directory = {});
    ItemIconCatalog(const unsigned char* bundle, std::size_t bundleSize);
    std::shared_ptr<const Vancar::Ui::UiBitmap> find(std::string_view name);
    std::size_t catalogSize() const { return files_.size() + embedded_.size(); }

  private:
    static std::string normalize(std::string_view name);
    std::filesystem::path directory_;
    std::unordered_map<std::string, std::string> files_;
    std::unordered_map<std::string, const unsigned char*> embedded_;
    std::unordered_map<std::string, std::shared_ptr<const Vancar::Ui::UiBitmap>> loaded_;
};

}
