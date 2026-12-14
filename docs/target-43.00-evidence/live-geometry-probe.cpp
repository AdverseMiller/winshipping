#include "Unreal.hpp"
#include "Offsets.hpp"
#include "bones/BoneProfile.hpp"
#include "memory/NativeMemory.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>

template<typename T> T readValue(GuestProcess& process, std::uint64_t address) {
    T value{};
    if (process.read(address, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) != 0) throw std::runtime_error("unreadable diagnostic field");
    return value;
}

int main() {
    std::string error;
    auto physical = GuestPhysicalMemory::openQemu("win-gaming", error);
    if (!physical) { std::cerr << error << '\n'; return 1; }
    WindowsKernel kernel;
    if (!WindowsKernel::create(physical, 0x1ae000, 0xfffff803e9400000, kernel, error)) { std::cerr << error << '\n'; return 1; }
    WindowsProcessInfo info{};
    if (kernel.process_info_by_pid(12424, &info) != 0) return 1;
    info.dtb1 = 0x2b0272000;
    info.dtb2 = Address_INVALID;
    GuestProcess process;
    if (kernel.process_by_info(info, &process) != 0) return 1;
    constexpr std::uint64_t image = 0x7ff722120000;
    if (readValue<std::uint16_t>(process, image) != 0x5a4d) return 1;
    auto snapshot = Unreal::actorPositions(process, image, true);
    if (!snapshot) { std::cerr << "no current actor snapshot\n"; return 1; }
    // The independently identified real lobby pawn is absent from PlayerState.PawnPrivate.
    // Add its read-only world-space record to this host diagnostic only.
    // This lobby pawn is attached, so its relative location is not world space.
    constexpr std::uint64_t pawn = 0x22727390000;
    Unreal::ActorPosition actor{};
    actor.actor = pawn;
    actor.root = readValue<std::uint64_t>(process, pawn + Offsets::ActorRootComponent);
    actor.mesh = readValue<std::uint64_t>(process, pawn + Offsets::PlayerPawnMesh);
    actor.team = 0xff;
    actor.lastRenderTime = readValue<float>(process, actor.mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen);
    const auto position = readValue<std::array<double, 3>>(process, actor.root + Offsets::SkeletalMeshComponentToWorld + 0x20);
    actor.x = position[0];
    actor.y = position[1];
    actor.z = position[2];
    snapshot->positions.push_back(actor);
    std::cout << "profile fields: primary=0x" << std::hex << readValue<std::uint64_t>(process, actor.mesh + Offsets::SkinnedMeshSkeletalMesh) << " fallback=0x" << readValue<std::uint64_t>(process, actor.mesh + Offsets::SkinnedMeshSkinnedAsset) << " leader=0x" << readValue<std::uint64_t>(process, actor.mesh + Offsets::SkinnedMeshLeaderPoseComponent) << std::dec << '\n';
    std::array<std::uint8_t, 1080> refBytes{};
    for (const std::uint64_t address : {0x7fee655ebc00ULL, 0x7feea48cd240ULL}) {
        const int status = process.read(address, MutableBytes(refBytes));
        std::cout << "reference payload=0x" << std::hex << address << std::dec << " status=" << status << '\n';
    }
    const auto profile = Winshipping::Bones::resolveBoneProfile([&process](std::uint64_t address, void* data, std::size_t size) {
        const int status = process.read(address, MutableBytes(reinterpret_cast<char*>(data), size));
        std::cout << "profile read address=0x" << std::hex << address << std::dec << " bytes=" << size << " status=" << status << '\n';
        return status == 0;
    }, actor.mesh, 135);
    std::cout << "profile resolved=" << profile.has_value() << '\n';
    const auto bones = Unreal::probeBones(process, *snapshot);
    const auto targets = Unreal::playerBoxTargets(process, *snapshot, {}, true);
    const auto skeletons = Unreal::playerSkeletons(process, targets);
    const auto lines = Unreal::projectPlayerSkeletons(process, *snapshot, skeletons, 1920, 1080);
    Unreal::BoxProjectionDebug camera{};
    const auto boxes = Unreal::projectPlayerBoxes(process, *snapshot, targets, 1920, 1080, &camera);
    std::cout << "read-only lobby geometry: pawn=0x" << std::hex << pawn << " root=0x" << actor.root << " mesh=0x" << actor.mesh << std::dec << " world_time=" << snapshot->worldSeconds << " screen_render_time=" << actor.lastRenderTime << '\n';
    std::cout << "bone_arrays=" << bones.size() << " targets=" << targets.size() << " skeletons=" << skeletons.size() << " projected_links=" << lines.size() << " projected_boxes=" << boxes.size() << '\n';
    std::cout << "camera_valid=" << camera.cameraValid << " xyz=(" << camera.cameraX << ',' << camera.cameraY << ',' << camera.cameraZ << ") fov=" << camera.cameraFov << "\n";
    for (const auto& bone : bones) {
        std::cout << "bone array samples=" << bone.positions.size() << " count=" << bone.reportedCount << '\n';
        for (const auto& sample : bone.positions) std::cout << " bone[" << sample.index << "]=(" << sample.x << ',' << sample.y << ',' << sample.z << ")\n";
    }
    return !bones.empty() && !targets.empty() && !skeletons.empty() && !lines.empty() && !boxes.empty() && camera.cameraValid ? 0 : 1;
}
