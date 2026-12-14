#include "bones/BoneProfile.hpp"
#include "Offsets.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Winshipping::Bones::BoneProfile;
using Winshipping::Bones::resolveBoneProfile;

struct NamedBone { const char* name; std::int32_t parent; };
// Independently decoded 43.00 maps from winshipping43-reference-bone-proof.json.
// FName IDs below are synthesized separately, so no session IDs enter the test.
const std::vector<NamedBone> ExtendedBones{
    {"Root", -1},
    {"attach", 0},
    {"pelvis", 0},
    {"spine_01", 2},
    {"spine_02", 3},
    {"spine_03", 4},
    {"spine_04", 5},
    {"spine_05", 6},
    {"clavicle_l", 7},
    {"upperarm_l", 8},
    {"lowerarm_l", 9},
    {"hand_l", 10},
    {"index_metacarpal_l", 11},
    {"index_01_l", 12},
    {"index_02_l", 13},
    {"index_03_l", 14},
    {"middle_metacarpal_l", 11},
    {"middle_01_l", 16},
    {"middle_02_l", 17},
    {"middle_03_l", 18},
    {"pinky_metacarpal_l", 11},
    {"pinky_01_l", 20},
    {"pinky_02_l", 21},
    {"pinky_03_l", 22},
    {"ring_metacarpal_l", 11},
    {"ring_01_l", 24},
    {"ring_02_l", 25},
    {"ring_03_l", 26},
    {"thumb_01_l", 11},
    {"thumb_02_l", 28},
    {"thumb_03_l", 29},
    {"weapon_l", 11},
    {"hand_attach_l", 11},
    {"lowerarm_twist_01_l", 10},
    {"lowerarm_twist_02_l", 10},
    {"upperarm_twist_01_l", 9},
    {"upperarm_twist_02_l", 9},
    {"clavicle_r", 7},
    {"upperarm_r", 37},
    {"lowerarm_r", 38},
    {"hand_r", 39},
    {"index_metacarpal_r", 40},
    {"index_01_r", 41},
    {"index_02_r", 42},
    {"index_03_r", 43},
    {"middle_metacarpal_r", 40},
    {"middle_01_r", 45},
    {"middle_02_r", 46},
    {"middle_03_r", 47},
    {"pinky_metacarpal_r", 40},
    {"pinky_01_r", 49},
    {"pinky_02_r", 50},
    {"pinky_03_r", 51},
    {"ring_metacarpal_r", 40},
    {"ring_01_r", 53},
    {"ring_02_r", 54},
    {"ring_03_r", 55},
    {"thumb_01_r", 40},
    {"thumb_02_r", 57},
    {"thumb_03_r", 58},
    {"weapon_r", 40},
    {"hand_attach_r", 40},
    {"lowerarm_twist_01_r", 39},
    {"lowerarm_twist_02_r", 39},
    {"upperarm_twist_01_r", 38},
    {"upperarm_twist_02_r", 38},
    {"neck_01", 7},
    {"neck_02", 66},
    {"Head", 67},
    {"attach_backpack", 7},
    {"attach_cape", 7},
    {"thigh_l", 2},
    {"calf_l", 71},
    {"calf_twist_01_l", 72},
    {"calf_twist_02_l", 72},
    {"foot_l", 72},
    {"ball_l", 75},
    {"thigh_twist_01_l", 71},
    {"thigh_r", 2},
    {"calf_r", 78},
    {"calf_twist_01_r", 79},
    {"calf_twist_02_r", 79},
    {"foot_r", 79},
    {"ball_r", 82},
    {"thigh_twist_01_r", 78},
    {"ik_foot_root", 0},
    {"ik_foot_l", 85},
    {"ik_foot_r", 85},
    {"ik_hand_root", 0},
    {"ik_hand_gun", 88},
    {"ik_hand_l", 89},
    {"ik_hand_r", 89},
    {"attach_emote_01", 0},
    {"attach_emote_02", 0},
    {"attach_emote_03", 0},
    {"warp_point_01", 0},
    {"warp_point_02", 0},
    {"warp_point_03", 0},
    {"root_fp", 0},
    {"camera_root", 98},
    {"Camera", 99},
    {"attach_fp", 98},
    {"root_simspace", 0},
    {"root_ground", 0},
    {"root_gravity", 0},
    {"VB spine_05_weapon_r", 7},
    {"VB VB spine_05_weapon_r_ik_hand_gun", 105},
    {"VB VB spine_05_weapon_r_ik_hand_l", 105},
    {"VB spine_05_upperarm_r", 7},
    {"VB VB spine_05_upperarm_r_lowerarm_r", 108},
    {"VB VB VB spine_05_upperarm_r_lowerarm_r_hand_r", 109},
    {"VB ik_foot_root_weapon_l", 85},
    {"VB root_prop", 0},
    {"VB head_fx", 68},
    {"VB Root_hand_l", 0},
    {"VB Root_hand_r", 0},
    {"VB attach_ik_hand_gun", 1},
    {"VB VB attach_ik_hand_gun_ik_hand_l", 116},
    {"VB VB attach_ik_hand_gun_ik_hand_r", 116},
    {"VB spine_05_hand_attach_r", 7},
    {"VB VB spine_05_hand_attach_r_ik_hand_gun", 119},
    {"VB VB spine_05_hand_attach_r_ik_hand_l", 119},
    {"VB pelvis_hand_attach_r", 2},
    {"VB ik_foot_root_weapon_r", 85},
    {"VB ik_hand_root_ik_hand_l", 88},
    {"VB attach_ik_foot_l", 1},
    {"VB attach_ik_foot_r", 1},
    {"VB pelvis_ik_hand_gun", 2},
    {"VB pelvis_ik_hand_r", 2},
    {"VB pelvis_ik_hand_l", 2},
    {"VB pelvis_attach_emote_01", 2},
    {"VB pelvis_attach_emote_02", 2},
    {"VB pelvis_attach_emote_03", 2},
    {"VB ik_foot_root_hand_attach_l", 85},
    {"VB ik_foot_root_hand_attach_r", 85},
};

const std::vector<NamedBone> StandardBones{
    {"Root", -1},
    {"attach", 0},
    {"pelvis", 0},
    {"spine_01", 2},
    {"spine_02", 3},
    {"spine_03", 4},
    {"spine_04", 5},
    {"spine_05", 6},
    {"clavicle_l", 7},
    {"upperarm_l", 8},
    {"lowerarm_l", 9},
    {"hand_l", 10},
    {"index_metacarpal_l", 11},
    {"index_01_l", 12},
    {"index_02_l", 13},
    {"index_03_l", 14},
    {"middle_metacarpal_l", 11},
    {"middle_01_l", 16},
    {"middle_02_l", 17},
    {"middle_03_l", 18},
    {"pinky_metacarpal_l", 11},
    {"pinky_01_l", 20},
    {"pinky_02_l", 21},
    {"pinky_03_l", 22},
    {"ring_metacarpal_l", 11},
    {"ring_01_l", 24},
    {"ring_02_l", 25},
    {"ring_03_l", 26},
    {"thumb_01_l", 11},
    {"thumb_02_l", 28},
    {"thumb_03_l", 29},
    {"weapon_l", 11},
    {"hand_attach_l", 11},
    {"lowerarm_twist_01_l", 10},
    {"lowerarm_twist_02_l", 10},
    {"upperarm_twist_01_l", 9},
    {"clavicle_r", 7},
    {"upperarm_r", 36},
    {"lowerarm_r", 37},
    {"hand_r", 38},
    {"index_metacarpal_r", 39},
    {"index_01_r", 40},
    {"index_02_r", 41},
    {"index_03_r", 42},
    {"middle_metacarpal_r", 39},
    {"middle_01_r", 44},
    {"middle_02_r", 45},
    {"middle_03_r", 46},
    {"pinky_metacarpal_r", 39},
    {"pinky_01_r", 48},
    {"pinky_02_r", 49},
    {"pinky_03_r", 50},
    {"ring_metacarpal_r", 39},
    {"ring_01_r", 52},
    {"ring_02_r", 53},
    {"ring_03_r", 54},
    {"thumb_01_r", 39},
    {"thumb_02_r", 56},
    {"thumb_03_r", 57},
    {"weapon_r", 39},
    {"hand_attach_r", 39},
    {"lowerarm_twist_01_r", 38},
    {"lowerarm_twist_02_r", 38},
    {"upperarm_twist_01_r", 37},
    {"neck_01", 7},
    {"neck_02", 64},
    {"Head", 65},
    {"attach_backpack", 7},
    {"attach_cape", 7},
    {"thigh_l", 2},
    {"calf_l", 69},
    {"calf_twist_01_l", 70},
    {"calf_twist_02_l", 70},
    {"foot_l", 70},
    {"ball_l", 73},
    {"thigh_twist_01_l", 69},
    {"thigh_r", 2},
    {"calf_r", 76},
    {"calf_twist_01_r", 77},
    {"calf_twist_02_r", 77},
    {"foot_r", 77},
    {"ball_r", 80},
    {"thigh_twist_01_r", 76},
    {"ik_foot_root", 0},
    {"ik_foot_l", 83},
    {"ik_foot_r", 83},
    {"ik_hand_root", 0},
    {"ik_hand_gun", 86},
    {"ik_hand_l", 87},
    {"ik_hand_r", 87},
    {"attach_emote_01", 0},
    {"attach_emote_02", 0},
    {"attach_emote_03", 0},
    {"warp_point_01", 0},
    {"warp_point_02", 0},
    {"warp_point_03", 0},
    {"root_fp", 0},
    {"camera_root", 96},
    {"Camera", 97},
    {"attach_fp", 96},
    {"root_simspace", 0},
    {"root_ground", 0},
    {"root_gravity", 0},
    {"VB spine_05_weapon_r", 7},
    {"VB VB spine_05_weapon_r_ik_hand_gun", 103},
    {"VB VB spine_05_weapon_r_ik_hand_l", 103},
    {"VB spine_05_upperarm_r", 7},
    {"VB VB spine_05_upperarm_r_lowerarm_r", 106},
    {"VB VB VB spine_05_upperarm_r_lowerarm_r_hand_r", 107},
    {"VB ik_foot_root_weapon_l", 83},
    {"VB root_prop", 0},
    {"VB head_fx", 66},
    {"VB Root_hand_l", 0},
    {"VB Root_hand_r", 0},
    {"VB attach_ik_hand_gun", 1},
    {"VB VB attach_ik_hand_gun_ik_hand_l", 114},
    {"VB VB attach_ik_hand_gun_ik_hand_r", 114},
    {"VB spine_05_hand_attach_r", 7},
    {"VB VB spine_05_hand_attach_r_ik_hand_gun", 117},
    {"VB VB spine_05_hand_attach_r_ik_hand_l", 117},
    {"VB pelvis_hand_attach_r", 2},
    {"VB ik_foot_root_weapon_r", 83},
    {"VB ik_hand_root_ik_hand_l", 86},
    {"VB attach_ik_foot_l", 1},
    {"VB attach_ik_foot_r", 1},
    {"VB pelvis_ik_hand_gun", 2},
    {"VB pelvis_ik_hand_r", 2},
    {"VB pelvis_ik_hand_l", 2},
    {"VB pelvis_attach_emote_01", 2},
    {"VB pelvis_attach_emote_02", 2},
    {"VB pelvis_attach_emote_03", 2},
    {"VB ik_foot_root_hand_attach_l", 83},
    {"VB ik_foot_root_hand_attach_r", 83},
};

void require(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

struct BoneInfo { std::uint32_t encoded; std::int32_t parent; };
struct Header { std::uint64_t data; std::int32_t count; std::int32_t capacity; };

struct Fixture {
    struct Asset {
        std::uint64_t address;
        std::uint64_t rawData;
        std::uint64_t finalData;
        std::vector<BoneInfo> raw;
        std::vector<BoneInfo> final;
    };
    static constexpr std::uint64_t Mesh = 0x100000;
    std::map<std::uint64_t, std::vector<std::uint8_t>> memory;
    std::function<bool(std::uint64_t, std::size_t)> reject;
    std::function<void(std::uint64_t, std::size_t)> afterRead;
    std::uint64_t nextAsset = 0x200000;
    std::size_t reads = 0;

    Fixture() { memory[Mesh].resize(0x800); }

    template <class T> void store(std::uint64_t address, const T& value) {
        auto found = memory.upper_bound(address);
        require(found != memory.begin(), "fixture store without allocation");
        --found;
        const std::size_t offset = address - found->first;
        require(offset <= found->second.size() && sizeof(value) <= found->second.size() - offset, "fixture store crosses allocation");
        std::memcpy(found->second.data() + offset, &value, sizeof(value));
    }

    bool read(std::uint64_t address, void* output, std::size_t size) {
        ++reads;
        if (reject && reject(address, size)) return false;
        auto found = memory.upper_bound(address);
        if (found == memory.begin()) return false;
        --found;
        const std::uint64_t offset = address - found->first;
        if (offset > found->second.size() || size > found->second.size() - offset) return false;
        std::memcpy(output, found->second.data() + offset, size);
        if (afterRead) afterRead(address, size);
        return true;
    }

    void publish(const Asset& asset) {
        memory[asset.rawData].resize(asset.raw.size() * sizeof(BoneInfo));
        memory[asset.finalData].resize(asset.final.size() * sizeof(BoneInfo));
        std::memcpy(memory[asset.rawData].data(), asset.raw.data(), memory[asset.rawData].size());
        std::memcpy(memory[asset.finalData].data(), asset.final.data(), memory[asset.finalData].size());
        store(asset.address + Offsets::SkeletalMeshRawBoneInfo, Header{asset.rawData, static_cast<std::int32_t>(asset.raw.size()), static_cast<std::int32_t>(asset.raw.size() + 9)});
        store(asset.address + Offsets::SkeletalMeshFinalBoneInfo, Header{asset.finalData, static_cast<std::int32_t>(asset.final.size()), static_cast<std::int32_t>(asset.final.size() + 17)});
    }

    Asset add(bool extended, std::uint32_t salt = 0x13570000) {
        const auto& named = extended ? ExtendedBones : StandardBones;
        const std::size_t rawCount = extended ? 105 : 103;
        Asset asset{nextAsset, nextAsset + 0x1000, nextAsset + 0x3000, {}, {}};
        nextAsset += 0x10000;
        memory[asset.address].resize(0x400);
        for (std::size_t index = 0; index < named.size(); ++index) asset.final.push_back({salt + static_cast<std::uint32_t>(index * 37), named[index].parent});
        asset.raw.assign(asset.final.begin(), asset.final.begin() + rawCount);
        publish(asset);
        return asset;
    }

    void preferred(const Asset& asset) { store(Mesh + Offsets::SkinnedMeshSkeletalMesh, asset.address); }
    void fallback(const Asset& asset) { store(Mesh + Offsets::SkinnedMeshSkinnedAsset, asset.address); }

    std::optional<BoneProfile> resolve(std::size_t count) {
        return resolveBoneProfile([this](std::uint64_t address, void* output, std::size_t size) { return read(address, output, size); }, Mesh, count);
    }
};

void namedRolesAndIndependentSignatures() {
    const std::array<const char*, 16> names{"spine_01", "neck_01", "neck_02", "Head", "upperarm_l", "lowerarm_l", "hand_l", "upperarm_r", "lowerarm_r", "hand_r", "thigh_l", "calf_l", "foot_l", "thigh_r", "calf_r", "foot_r"};
    for (const bool extended : {true, false}) {
        Fixture fixture;
        const auto asset = fixture.add(extended);
        fixture.preferred(asset);
        const auto profile = fixture.resolve(asset.final.size());
        require(profile.has_value(), "decoded rig fixture did not resolve");
        const auto& map = extended ? ExtendedBones : StandardBones;
        require(profile->asset == asset.address && profile->rawBoneCount == asset.raw.size() && profile->finalBoneCount == asset.final.size(), "profile identity or pose counts wrong");
        require(std::string(map.at(profile->head).name) == "Head" && profile->head == (extended ? 68 : 66), "head points at virtual/hand bone");
        require(profile->torso == 3 && std::string(map.at(profile->torso).name) == "spine_01", "torso role changed");
        for (std::size_t slot = 0; slot < names.size(); ++slot) require(std::string(map.at(profile->joints[slot]).name) == names[slot], "skeleton joint does not match decoded named proof");
        std::uint64_t hash = 14695981039346656037ULL;
        const std::size_t prefixCount = extended ? 83 : 81;
        for (std::size_t index = 0; index < prefixCount; ++index) {
            const auto parent = static_cast<std::uint32_t>(map[index].parent);
            for (unsigned shift = 0; shift < 32; shift += 8) hash = (hash ^ ((parent >> shift) & 255)) * 1099511628211ULL;
        }
        require(profile->parentSignature == hash, "profile signature does not match independent parent map");
        require(std::string(map.at(110).name).find("VB ") == 0, "fixture lost the original index110 regression");
    }
}

void preferredAssetOverridesStaleSkinnedAsset() {
    Fixture fixture;
    const auto active = fixture.add(true);
    const auto stale = fixture.add(false);
    fixture.preferred(active);
    fixture.fallback(stale);
    const auto profile = fixture.resolve(135);
    require(profile && profile->asset == active.address && profile->head == 68, "stale SkinnedAsset displaced the active135 rig");
    require(!fixture.resolve(134), "mismatched pose count accepted");
    Fixture sameCount;
    const auto primary = sameCount.add(true);
    auto alternate = sameCount.add(false);
    alternate.final.push_back({0xabcdef01, 0});
    alternate.final.push_back({0xabcdef02, 0});
    sameCount.publish(alternate);
    sameCount.preferred(primary);
    sameCount.fallback(alternate);
    const auto preferred = sameCount.resolve(135);
    require(preferred && preferred->asset == primary.address && preferred->head == 68, "same-count fallback ignored preferred asset identity");
}

void fallbackRequiresProvedPoseDomain() {
    Fixture fixture;
    const auto alternate = fixture.add(false);
    fixture.fallback(alternate);
    const auto profile = fixture.resolve(133);
    require(profile && profile->asset == alternate.address && profile->head == 66, "null preferred asset did not permit valid fallback");
    require(!fixture.resolve(135), "fallback accepted a different final-count pose domain");
    const auto different = fixture.add(true);
    fixture.preferred(different);
    const auto current = fixture.resolve(133);
    require(current && current->asset == alternate.address, "readable different preferred domain did not allow matching fallback");
    fixture.reject = [&](std::uint64_t address, std::size_t) { return address == different.address + Offsets::SkeletalMeshFinalBoneInfo; };
    require(!fixture.resolve(133), "unreadable preferred domain was silently replaced by fallback");
}

void unknownPreferredCannotUseSameCountFallback() {
    Fixture fixture;
    auto unknown = fixture.add(true);
    auto known = fixture.add(false);
    known.final.push_back({0xabcdef01, 0});
    known.final.push_back({0xabcdef02, 0});
    fixture.publish(known);
    unknown.raw[36].parent = 8;
    unknown.final[36].parent = 8;
    fixture.publish(unknown);
    fixture.preferred(unknown);
    fixture.fallback(known);
    require(!fixture.resolve(135), "unknown same-domain preferred rig was replaced by another asset");
}

void trailingRawAndVirtualBonesDoNotChangeRoles() {
    for (const bool extended : {true, false}) {
        Fixture fixture;
        auto asset = fixture.add(extended);
        const std::size_t oldRaw = asset.raw.size();
        const auto oldFinal = asset.final;
        for (unsigned index = 0; index < 5; ++index) asset.raw.push_back({0xeee00000 + index, 0});
        asset.final = asset.raw;
        for (std::size_t index = oldRaw; index < oldFinal.size(); ++index) {
            auto bone = oldFinal[index];
            if (bone.parent >= static_cast<std::int32_t>(oldRaw)) bone.parent += 5;
            asset.final.push_back(bone);
        }
        for (unsigned index = 0; index < 7; ++index) asset.final.push_back({0xfff00000 + index, 0});
        fixture.publish(asset);
        fixture.preferred(asset);
        const auto profile = fixture.resolve(asset.final.size());
        require(profile && profile->head == (extended ? 68 : 66), "valid trailing raw/final extensions changed required role bindings");
        require(profile->rawBoneCount == oldRaw + 5 && profile->finalBoneCount == oldFinal.size() + 12, "extension counts were hardcoded to original captures");
    }
}

void completeFinalTreeAndRawInventoryAreRequired() {
    for (const unsigned mode : {0U, 1U, 2U, 3U, 4U, 5U}) {
        Fixture fixture;
        auto asset = fixture.add(true);
        if (mode == 0) asset.final.back().parent = static_cast<std::int32_t>(asset.final.size() - 1);
        if (mode == 1) asset.final.back().parent = -1;
        if (mode == 2) asset.final.back().encoded = asset.final.front().encoded;
        if (mode == 4) asset.final[9].encoded = asset.final.front().encoded;
        if (mode == 5) asset.final[9].parent = 0;
        fixture.publish(asset);
        if (mode == 3) fixture.store(asset.address + Offsets::SkeletalMeshRawBoneInfo, Header{asset.rawData, 136, 145});
        fixture.preferred(asset);
        require(!fixture.resolve(135), "malformed final tree, duplicate names, unknown rig or invalid raw inventory accepted");
    }
}

void encodedNamesAreSessionDataAndNeverCached() {
    Fixture fixture;
    auto asset = fixture.add(true, 0x10000000);
    fixture.preferred(asset);
    require(fixture.resolve(135).has_value(), "initial name IDs failed");
    for (auto& bone : asset.raw) bone.encoded ^= 0xabcdef00;
    for (auto& bone : asset.final) bone.encoded ^= 0xabcdef00;
    fixture.publish(asset);
    require(fixture.resolve(135).has_value(), "stable renumbered FName IDs were treated as profile constants");
    asset.final.back().parent = static_cast<std::int32_t>(asset.final.size());
    fixture.publish(asset);
    require(!fixture.resolve(135), "previous successful profile was cached across changed payload");
    asset.final.back().parent = 85;
    fixture.publish(asset);
    require(fixture.resolve(135).has_value(), "failed profile was negatively cached after repair");
}

void headerAssetAndPayloadChangesRejectWholeResult() {
    for (const unsigned mode : {0U, 1U, 2U, 3U}) {
        Fixture fixture;
        const auto asset = fixture.add(true);
        const auto replacement = fixture.add(true, 0x98760000);
        fixture.preferred(asset);
        bool changed = false;
        fixture.afterRead = [&](std::uint64_t address, std::size_t) {
            if (changed || address != asset.finalData) return;
            changed = true;
            if (mode == 0) fixture.store(asset.address + Offsets::SkeletalMeshFinalBoneInfo, Header{asset.finalData, 135, 153});
            if (mode == 1) fixture.store(Fixture::Mesh + Offsets::SkinnedMeshSkeletalMesh, replacement.address);
            if (mode == 2) fixture.store(asset.address + Offsets::SkeletalMeshRawBoneInfo, Header{asset.rawData + 8, 105, 114});
            if (mode == 3) fixture.store(asset.finalData + 9 * sizeof(BoneInfo), BoneInfo{0x12345678, 8});
        };
        require(!fixture.resolve(135), "changing inventory header, selected asset or final name ID yielded a partial profile");
    }
    Fixture fallback;
    const auto asset = fallback.add(false);
    fallback.fallback(asset);
    fallback.afterRead = [&](std::uint64_t address, std::size_t) {
        if (address == asset.finalData) fallback.store(Fixture::Mesh + Offsets::SkinnedMeshSkinnedAsset, std::uint64_t{0});
    };
    require(!fallback.resolve(133), "changing fallback asset pointer yielded a profile");
    Fixture domain;
    const auto preferred = domain.add(true);
    const auto current = domain.add(false);
    domain.preferred(preferred);
    domain.fallback(current);
    domain.afterRead = [&](std::uint64_t address, std::size_t) {
        if (address == current.finalData) domain.store(preferred.address + Offsets::SkeletalMeshFinalBoneInfo, Header{preferred.finalData, 133, 152});
    };
    require(!domain.resolve(133), "preferred asset changed into the active pose domain while fallback was validated");
}

void failedReadsAndBoundsFailClosed() {
    for (const unsigned mode : {0U, 1U, 2U, 3U}) {
        Fixture fixture;
        const auto asset = fixture.add(true);
        fixture.preferred(asset);
        const std::array<std::uint64_t, 4> targets{Fixture::Mesh + Offsets::SkinnedMeshSkeletalMesh, asset.address + Offsets::SkeletalMeshRawBoneInfo, asset.address + Offsets::SkeletalMeshFinalBoneInfo, asset.finalData};
        fixture.reject = [address = targets[mode]](std::uint64_t target, std::size_t) { return target == address; };
        require(!fixture.resolve(135), "failed required read yielded a profile");
    }
    Fixture fixture;
    auto asset = fixture.add(true);
    fixture.preferred(asset);
    fixture.store(asset.address + Offsets::SkeletalMeshRawBoneInfo, Header{asset.rawData, 105, 104});
    require(!fixture.resolve(135), "count greater than capacity accepted");
    fixture.publish(asset);
    fixture.store(asset.address + Offsets::SkeletalMeshFinalBoneInfo, Header{0x00007ffffffffffc, 135, 135});
    require(!fixture.resolve(135), "overflowing array span accepted");
    require(!resolveBoneProfile({}, Fixture::Mesh, 135), "empty callback accepted");
    require(!fixture.resolve(0) && !fixture.resolve(5000), "unbounded pose count accepted");
}

void unsupportedLeaderPoseFailsClosed() {
    for (const bool useFallback : {false, true}) {
        Fixture fixture;
        const auto asset = fixture.add(true);
        if (useFallback) fixture.fallback(asset); else fixture.preferred(asset);
        fixture.store(Fixture::Mesh + Offsets::SkinnedMeshLeaderPoseComponent, std::uint64_t{0x0000000700000020});
        require(!fixture.resolve(135), "leader-pose weak reference accepted without remapping");
        fixture.store(Fixture::Mesh + Offsets::SkinnedMeshLeaderPoseComponent, std::uint64_t{0});
        fixture.reject = [](std::uint64_t address, std::size_t) { return address == Fixture::Mesh + Offsets::SkinnedMeshLeaderPoseComponent; };
        require(!fixture.resolve(135), "unreadable leader-pose state accepted");
        fixture.reject = {};
        fixture.afterRead = [&](std::uint64_t address, std::size_t) {
            if (address == asset.finalData) fixture.store(Fixture::Mesh + Offsets::SkinnedMeshLeaderPoseComponent, std::uint64_t{0x100000001});
        };
        require(!fixture.resolve(135), "leader-pose state changed during reference reads without rejection");
    }
    Fixture unreadableAtFinish;
    const auto asset = unreadableAtFinish.add(true);
    unreadableAtFinish.preferred(asset);
    unsigned leaderReads = 0;
    unreadableAtFinish.reject = [&](std::uint64_t address, std::size_t) { return address == Fixture::Mesh + Offsets::SkinnedMeshLeaderPoseComponent && ++leaderReads > 1; };
    require(!unreadableAtFinish.resolve(135), "leader-pose final confirmation read failed without rejection");
}

void mismatchedPrimaryMustBeStructurallyValidAndStable() {
    for (const unsigned mode : {0U, 1U, 2U, 3U, 4U, 5U}) {
        Fixture fixture;
        auto preferred = fixture.add(true);
        const auto fallback = fixture.add(false);
        fixture.preferred(preferred);
        fixture.fallback(fallback);
        if (mode == 1) preferred.final.back().encoded = preferred.final.front().encoded;
        if (mode == 2) preferred.final[9].parent = 9;
        fixture.publish(preferred);
        if (mode == 0) fixture.store(preferred.address + Offsets::SkeletalMeshRawBoneInfo, Header{preferred.rawData, 136, 145});
        if (mode == 3) fixture.reject = [&](std::uint64_t address, std::size_t) { return address == preferred.address + Offsets::SkeletalMeshRawBoneInfo; };
        if (mode == 4) fixture.reject = [&](std::uint64_t address, std::size_t) { return address == preferred.finalData; };
        if (mode == 5) {
            fixture.afterRead = [&](std::uint64_t address, std::size_t) {
                if (address != fallback.finalData) return;
                fixture.store(preferred.rawData + 9 * sizeof(BoneInfo), BoneInfo{0x12345678, 8});
                fixture.store(preferred.finalData + 9 * sizeof(BoneInfo), BoneInfo{0x12345678, 8});
            };
        }
        require(!fixture.resolve(133), "corrupt, unreadable or changed mismatched primary silently permitted fallback");
    }
    Fixture unknownDifferentDomain;
    auto preferred = unknownDifferentDomain.add(true);
    const auto fallback = unknownDifferentDomain.add(false);
    preferred.raw[36].parent = 8;
    preferred.final[36].parent = 8;
    unknownDifferentDomain.publish(preferred);
    unknownDifferentDomain.preferred(preferred);
    unknownDifferentDomain.fallback(fallback);
    const auto profile = unknownDifferentDomain.resolve(133);
    require(profile && profile->asset == fallback.address, "structurally valid different-domain primary incorrectly blocked known matching fallback");
}

void coldOrDifferentRawPayloadDoesNotInvalidateFinalPose() {
    for (const bool extended : {true, false}) {
        for (const bool corruptRaw : {false, true}) {
            Fixture fixture;
            auto asset = fixture.add(extended);
            if (corruptRaw) {
                asset.raw.front().parent = 0;
                asset.raw[9].encoded = asset.raw.front().encoded;
                fixture.publish(asset);
            }
            fixture.preferred(asset);
            unsigned rawReads = 0;
            fixture.reject = [&](std::uint64_t address, std::size_t) {
                if (address < asset.rawData || address >= asset.rawData + asset.raw.size() * sizeof(BoneInfo)) return false;
                ++rawReads;
                return true;
            };
            const auto profile = fixture.resolve(asset.final.size());
            require(profile && profile->head == (extended ? 68 : 66), "cold raw payload blocked a verified authoritative final pose");
            require(!rawReads, "resolver still attempted to read the raw reference payload");
        }
    }
    Fixture fallback;
    const auto preferred = fallback.add(true);
    const auto current = fallback.add(false);
    fallback.preferred(preferred);
    fallback.fallback(current);
    fallback.reject = [&](std::uint64_t address, std::size_t) { return address == preferred.rawData || address == current.rawData; };
    const auto profile = fallback.resolve(133);
    require(profile && profile->asset == current.address, "cold raw payload blocked validated different-domain fallback");
    Fixture inventory;
    const auto asset = inventory.add(true);
    inventory.preferred(asset);
    inventory.store(asset.address + Offsets::SkeletalMeshRawBoneInfo, Header{asset.rawData, 80, 114});
    const auto finalOnly = inventory.resolve(135);
    require(finalOnly && finalOnly->head == 68 && finalOnly->rawBoneCount == 80, "raw inventory count was incorrectly used to identify the final pose rig");
}

}

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{{"actual named roles and independent parent hashes", namedRolesAndIndependentSignatures}, {"active SkeletalMesh wins over stale SkinnedAsset", preferredAssetOverridesStaleSkinnedAsset}, {"fallback requires a verified matching pose domain", fallbackRequiresProvedPoseDomain}, {"unknown preferred rig cannot use another same-count asset", unknownPreferredCannotUseSameCountFallback}, {"trailing raw and virtual bone extensions", trailingRawAndVirtualBonesDoNotChangeRoles}, {"complete final tree, unique names and raw inventory", completeFinalTreeAndRawInventoryAreRequired}, {"session name IDs and absence of positive/negative cache", encodedNamesAreSessionDataAndNeverCached}, {"header, asset and payload changes reject whole result", headerAssetAndPayloadChangesRejectWholeResult}, {"read failures and bounded domains", failedReadsAndBoundsFailClosed}, {"unsupported leader pose and raced state", unsupportedLeaderPoseFailsClosed}, {"mismatched primary structure and coherence", mismatchedPrimaryMustBeStructurallyValidAndStable}, {"cold raw payload is not a final-pose dependency", coldOrDifferentRawPayloadDoesNotInvalidateFinalPose}};
    std::size_t passed = 0;
    for (const auto& [name, test] : tests) {
        try {
            test();
            ++passed;
            std::cout << "PASS " << name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "FAIL " << name << ": " << error.what() << '\n';
            return 1;
        }
    }
    std::cout << passed << '/' << tests.size() << " bone-profile fixtures passed\n";
    return 0;
}
