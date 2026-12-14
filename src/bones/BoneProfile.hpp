#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

namespace Winshipping::Bones {

using ReadCallback = std::function<bool(std::uint64_t, void*, std::size_t)>;

struct BoneProfile {
    std::uint64_t asset{};
    std::uint32_t rawBoneCount{};
    std::uint32_t finalBoneCount{};
    int head = -1;
    int torso = -1;
    std::array<int, 16> joints{};
    std::uint64_t parentSignature{};
};

// No cross-process or negative cache: each result belongs to this reader's
// current asset, pose domain and coherently rechecked reference-bone snapshot.
std::optional<BoneProfile> resolveBoneProfile(const ReadCallback& read, std::uint64_t mesh, std::size_t poseCount);

}
