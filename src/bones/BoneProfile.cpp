#include "bones/BoneProfile.hpp"

#include "Offsets.hpp"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace Winshipping::Bones {
namespace {

constexpr std::uint64_t UserMinimum = 0x10000;
constexpr std::uint64_t UserMaximum = 0x00007fffffffffff;
constexpr std::int32_t MaximumBones = 4096;

struct ArrayHeader {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

struct BoneInfo {
    std::uint32_t encodedName{};
    std::int32_t parent{};
};

static_assert(sizeof(ArrayHeader) == 16);
static_assert(sizeof(BoneInfo) == 8);

enum class ProbeStatus { Failed, DifferentDomain, Matched };

struct ProbeResult {
    ProbeStatus status = ProbeStatus::Failed;
    ArrayHeader rawHeader{};
    ArrayHeader finalHeader{};
    std::vector<BoneInfo> final;
    std::optional<BoneProfile> profile;
};

// Parent prefixes and role bindings were independently verified in the decoded
// 43.00 raw/final maps. Final info directly indexes the component pose; raw info
// payloads may be paged out. Prefixes allow additional trailing bones.
constexpr std::array<std::int32_t, 83> ExtendedArmParents{-1, 0, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 11, 16, 17, 18, 11, 20, 21, 22, 11, 24, 25, 26, 11, 28, 29, 11, 11, 10, 10, 9, 9, 7, 37, 38, 39, 40, 41, 42, 43, 40, 45, 46, 47, 40, 49, 50, 51, 40, 53, 54, 55, 40, 57, 58, 40, 40, 39, 39, 38, 38, 7, 66, 67, 7, 7, 2, 71, 72, 72, 72, 75, 71, 2, 78, 79, 79, 79};
constexpr std::array<std::int32_t, 81> StandardArmParents{-1, 0, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 11, 16, 17, 18, 11, 20, 21, 22, 11, 24, 25, 26, 11, 28, 29, 11, 11, 10, 10, 9, 7, 36, 37, 38, 39, 40, 41, 42, 39, 44, 45, 46, 39, 48, 49, 50, 39, 52, 53, 54, 39, 56, 57, 39, 39, 38, 38, 37, 7, 64, 65, 7, 7, 2, 69, 70, 70, 70, 73, 69, 2, 76, 77, 77, 77};

std::uint64_t parentHash(const std::vector<BoneInfo>& bones, std::size_t count) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (std::size_t index = 0; index < count; ++index) {
        const auto parent = static_cast<std::uint32_t>(bones[index].parent);
        for (unsigned byte = 0; byte < sizeof(parent); ++byte) hash = (hash ^ ((parent >> (byte * 8)) & 0xff)) * 1099511628211ULL;
    }
    return hash;
}

bool sameHeader(const ArrayHeader& a, const ArrayHeader& b) {
    return a.data == b.data && a.count == b.count && a.capacity == b.capacity;
}

bool sameBones(const std::vector<BoneInfo>& a, const std::vector<BoneInfo>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto& x, const auto& y) { return x.encodedName == y.encodedName && x.parent == y.parent; });
}

bool validSpan(std::uint64_t address, std::size_t size) {
    return address >= UserMinimum && address <= UserMaximum && size && size - 1 <= UserMaximum - address;
}

bool validHeader(const ArrayHeader& header) {
    return header.count > 0 && header.count <= header.capacity && header.capacity <= MaximumBones && !(header.data % alignof(std::uint32_t)) && validSpan(header.data, static_cast<std::size_t>(header.count) * sizeof(BoneInfo));
}

bool validTree(const std::vector<BoneInfo>& bones) {
    std::unordered_set<std::uint32_t> names;
    for (std::size_t index = 0; index < bones.size(); ++index) {
        if (!names.insert(bones[index].encodedName).second) return false;
        if (!index) {
            if (bones[index].parent != -1) return false;
        } else if (bones[index].parent < 0 || static_cast<std::size_t>(bones[index].parent) >= index) {
            return false;
        }
    }
    return !bones.empty();
}

template <std::size_t Size> bool matches(const std::vector<BoneInfo>& final, const std::array<std::int32_t, Size>& parents, std::uint64_t expectedHash) {
    return final.size() >= parents.size() && parentHash(final, parents.size()) == expectedHash && std::equal(parents.begin(), parents.end(), final.begin(), [](auto parent, const auto& bone) { return parent == bone.parent; });
}

std::optional<BoneProfile> classify(std::uint64_t asset, const std::vector<BoneInfo>& final, std::size_t rawCount) {
    const bool extended = matches(final, ExtendedArmParents, 0x07864e1b305a835dULL);
    const bool standard = matches(final, StandardArmParents, 0xe71b8dd329f25d93ULL);
    if (extended == standard) return std::nullopt;
    BoneProfile result;
    result.asset = asset;
    result.rawBoneCount = static_cast<std::uint32_t>(rawCount);
    result.finalBoneCount = static_cast<std::uint32_t>(final.size());
    result.head = extended ? 68 : 66;
    result.torso = 3;
    // spine_01, neck_01/02, Head, upperarm/lowerarm/hand L/R, thigh/calf/foot L/R.
    result.joints = extended ? std::array<int, 16>{3, 66, 67, 68, 9, 10, 11, 38, 39, 40, 71, 72, 75, 78, 79, 82} : std::array<int, 16>{3, 64, 65, 66, 9, 10, 11, 37, 38, 39, 69, 70, 73, 76, 77, 80};
    result.parentSignature = extended ? 0x07864e1b305a835dULL : 0xe71b8dd329f25d93ULL;
    return result;
}

bool unchangedHeader(const ReadCallback& read, std::uint64_t address, const ArrayHeader& expected) {
    ArrayHeader actual;
    return read(address, &actual, sizeof(actual)) && sameHeader(actual, expected);
}

bool unchangedAsset(const ReadCallback& read, std::uint64_t asset, const ProbeResult& expected) {
    if (!unchangedHeader(read, asset + Offsets::SkeletalMeshRawBoneInfo, expected.rawHeader) || !unchangedHeader(read, asset + Offsets::SkeletalMeshFinalBoneInfo, expected.finalHeader)) return false;
    std::vector<BoneInfo> final(expected.final.size());
    if (!read(expected.finalHeader.data, final.data(), final.size() * sizeof(BoneInfo)) || !sameBones(expected.final, final)) return false;
    return unchangedHeader(read, asset + Offsets::SkeletalMeshRawBoneInfo, expected.rawHeader) && unchangedHeader(read, asset + Offsets::SkeletalMeshFinalBoneInfo, expected.finalHeader);
}

bool noLeaderPose(const ReadCallback& read, std::uint64_t mesh) {
    std::uint64_t state = 0;
    return read(mesh + Offsets::SkinnedMeshLeaderPoseComponent, &state, sizeof(state)) && !state;
}

ProbeResult probeAsset(const ReadCallback& read, std::uint64_t asset, std::size_t poseCount) {
    ProbeResult result;
    if (asset % alignof(std::uint64_t) || !validSpan(asset, Offsets::SkeletalMeshFinalBoneInfo + sizeof(ArrayHeader))) return result;
    if (!read(asset + Offsets::SkeletalMeshFinalBoneInfo, &result.finalHeader, sizeof(result.finalHeader)) || !validHeader(result.finalHeader)) return result;
    if (!read(asset + Offsets::SkeletalMeshRawBoneInfo, &result.rawHeader, sizeof(result.rawHeader)) || !validHeader(result.rawHeader) || result.rawHeader.count > result.finalHeader.count) return result;
    result.final.resize(result.finalHeader.count);
    if (!read(result.finalHeader.data, result.final.data(), result.final.size() * sizeof(BoneInfo)) || !validTree(result.final) || !unchangedAsset(read, asset, result)) return result;
    if (static_cast<std::size_t>(result.finalHeader.count) != poseCount) {
        result.status = ProbeStatus::DifferentDomain;
        return result;
    }
    const auto profile = classify(asset, result.final, result.rawHeader.count);
    if (!profile) return result;
    result.status = ProbeStatus::Matched;
    result.profile = profile;
    return result;
}

}

std::optional<BoneProfile> resolveBoneProfile(const ReadCallback& read, std::uint64_t mesh, std::size_t poseCount) {
    if (!read || !poseCount || poseCount > static_cast<std::size_t>(MaximumBones) || mesh % alignof(std::uint64_t) || !validSpan(mesh, Offsets::SkinnedMeshLeaderPoseComponent + sizeof(std::uint64_t)) || !noLeaderPose(read, mesh)) return std::nullopt;
    std::uint64_t preferred = 0;
    if (!read(mesh + Offsets::SkinnedMeshSkeletalMesh, &preferred, sizeof(preferred))) return std::nullopt;
    ProbeResult first;
    if (preferred) {
        first = probeAsset(read, preferred, poseCount);
        if (first.status == ProbeStatus::Failed) return std::nullopt;
        if (first.status == ProbeStatus::Matched) {
            std::uint64_t verified = 0;
            if (!read(mesh + Offsets::SkinnedMeshSkeletalMesh, &verified, sizeof(verified)) || verified != preferred || !noLeaderPose(read, mesh)) return std::nullopt;
            return first.profile;
        }
    }
    std::uint64_t fallback = 0;
    if (!read(mesh + Offsets::SkinnedMeshSkinnedAsset, &fallback, sizeof(fallback)) || !fallback || fallback == preferred) return std::nullopt;
    const auto second = probeAsset(read, fallback, poseCount);
    if (second.status != ProbeStatus::Matched) return std::nullopt;
    std::uint64_t verifiedPreferred = 0;
    std::uint64_t verifiedFallback = 0;
    if (!read(mesh + Offsets::SkinnedMeshSkeletalMesh, &verifiedPreferred, sizeof(verifiedPreferred)) || verifiedPreferred != preferred || !read(mesh + Offsets::SkinnedMeshSkinnedAsset, &verifiedFallback, sizeof(verifiedFallback)) || verifiedFallback != fallback) return std::nullopt;
    if ((preferred && !unchangedAsset(read, preferred, first)) || !noLeaderPose(read, mesh)) return std::nullopt;
    return second.profile;
}

}
