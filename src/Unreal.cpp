#include "Unreal.hpp"
#include "math/Finite.hpp"
#include "aim/AimBonePolicy.hpp"
#include "aim/AimFov.hpp"
#include "bones/BoneProfile.hpp"
#include "items/AmmoPickup.hpp"
#include "items/ItemBlacklist.hpp"
#include "items/ItemKeywordWhitelist.hpp"
#include "items/ItemTracerProjection.hpp"
#include "items/ItemRarityFilter.hpp"
#include "items/InventoryFilter.hpp"
#include "overlay/Projection.hpp"
#include "world/WorldObjectPolicy.hpp"
#include "items/PickupClassFilter.hpp"
#include "items/WeaponDefinitionClassifier.hpp"

#include "Config.hpp"
#include "Offsets.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

struct RemoteArray {
    std::uint64_t data;
    std::int32_t count;
    std::int32_t capacity;
};

using Vector3 = Winshipping::Overlay::Vector3;
using Rotator = Winshipping::Overlay::Rotator;
using CameraView = Winshipping::Overlay::CameraView;
using CameraRelativePoint = Winshipping::Overlay::CameraRelativePoint;
using Winshipping::Overlay::cameraRelativePoint;
using Winshipping::Overlay::worldToScreen;

struct Quaternion {
    double x;
    double y;
    double z;
    double w;
};

struct Transform {
    Quaternion rotation;
    Vector3 translation;
    std::array<std::uint8_t, 8> translationPadding;
    Vector3 scale;
    std::array<std::uint8_t, 8> scalePadding;
};

struct ResolvedBone {
    Vector3 position;
    int index;
};

static_assert(sizeof(Transform) == 0x60);
static_assert(offsetof(Transform, translation) == 0x20);

std::atomic<std::uint64_t> sessionEpoch{1};

bool plausiblePointer(std::uint64_t address) {
    return address >= 0x10000 && address <= 0x00007FFFFFFFFFFF && (address & 0x7) == 0;
}

template <typename T>
std::optional<T> read(ProcessMemory& memory, std::uint64_t address) {
    T value{};
    auto* bytes = reinterpret_cast<std::uint8_t*>(&value);
    if (memory.read(address, MutableBytes(reinterpret_cast<char*>(bytes), sizeof(T))) != 0) return std::nullopt;
    return value;
}

template <typename T>
bool write(ProcessMemory& memory, std::uint64_t address, const T& value) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&value);
    return memory.write(address, ConstBytes(reinterpret_cast<const char*>(bytes), sizeof(T))) == 0;
}

template <typename T>
void addRead(std::vector<ReadRequest>& reads, std::uint64_t address, T& value) {
    auto* bytes = reinterpret_cast<std::uint8_t*>(&value);
    reads.push_back(ReadRequest{address, MutableBytes(reinterpret_cast<char*>(bytes), sizeof(T))});
}

bool runReads(ProcessMemory& memory, std::vector<ReadRequest>& reads) {
    return reads.empty() || memory.readBatch(MutableReadRequests(reads)) == 0;
}

std::unordered_set<std::uint64_t> failedReads(ProcessMemory& memory, std::vector<ReadRequest>& reads) {
    if (runReads(memory, reads)) return {};
    std::unordered_set<std::uint64_t> failed;
    const auto recover = [&](const auto& self, std::size_t begin, std::size_t end) -> void {
        if (memory.readBatch(MutableReadRequests(reads.data() + begin, end - begin)) == 0) return;
        if (end - begin == 1) {
            failed.insert(reads[begin].address);
            return;
        }
        const std::size_t middle = begin + (end - begin) / 2;
        self(self, begin, middle);
        self(self, middle, end);
    };
    recover(recover, 0, reads.size());
    return failed;
}

std::string lowercaseAscii(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (const unsigned char character : value) result.push_back(static_cast<char>(std::tolower(character)));
    return result;
}

bool appendUtf8(std::string& output, std::uint32_t codePoint) {
    if (codePoint <= 0x7F) output.push_back(static_cast<char>(codePoint));
    else if (codePoint <= 0x7FF) {
        output.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else if (codePoint <= 0xFFFF) {
        if (codePoint >= 0xD800 && codePoint <= 0xDFFF) return false;
        output.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else if (codePoint <= 0x10FFFF) {
        output.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
    } else return false;
    return true;
}

std::optional<std::string> readTextData(ProcessMemory& memory, std::uint64_t textData, std::uint64_t stringOffset, std::uint64_t lengthOffset) {
    const auto stringAddress = read<std::uint64_t>(memory, textData + stringOffset);
    const auto length = read<std::int32_t>(memory, textData + lengthOffset);
    if (!stringAddress.has_value() || !plausiblePointer(*stringAddress) || !length.has_value() || *length < 1 || *length > 256) return std::nullopt;

    std::vector<char16_t> characters(static_cast<std::size_t>(*length));
    auto* bytes = reinterpret_cast<std::uint8_t*>(characters.data());
    if (memory.read(*stringAddress, MutableBytes(reinterpret_cast<char*>(bytes), characters.size() * sizeof(char16_t))) != 0) return std::nullopt;
    while (!characters.empty() && characters.back() == u'\0') characters.pop_back();
    if (characters.empty()) return std::nullopt;

    std::string result;
    result.reserve(characters.size());
    for (std::size_t index = 0; index < characters.size(); ++index) {
        std::uint32_t codePoint = characters[index];
        if (codePoint >= 0xD800 && codePoint <= 0xDBFF) {
            if (++index >= characters.size()) return std::nullopt;
            const std::uint32_t low = characters[index];
            if (low < 0xDC00 || low > 0xDFFF) return std::nullopt;
            codePoint = 0x10000 + ((codePoint - 0xD800) << 10) + (low - 0xDC00);
        } else if (codePoint >= 0xDC00 && codePoint <= 0xDFFF) return std::nullopt;
        if (codePoint < 0x20 || codePoint == 0x7F) return std::nullopt;
        if (!appendUtf8(result, codePoint)) return std::nullopt;
    }
    return result;
}

std::optional<std::string> readItemName(ProcessMemory& memory, std::uint64_t definition) {
    const auto textData = read<std::uint64_t>(memory, definition + Offsets::ItemDefinitionItemName);
    if (!textData.has_value() || !plausiblePointer(*textData)) return std::nullopt;
    const auto sdkLayout = readTextData(memory, *textData, Offsets::TextDataSdkString, Offsets::TextDataSdkLength);
    if (sdkLayout.has_value()) return sdkLayout;
    const auto legacyLayout = readTextData(memory, *textData, Offsets::TextDataString, Offsets::TextDataLength);
    if (legacyLayout.has_value()) return legacyLayout;
    for (std::uint64_t stringOffset = 0; stringOffset <= 0x48; stringOffset += sizeof(std::uint64_t)) {
        if (stringOffset == Offsets::TextDataString || stringOffset == Offsets::TextDataSdkString) continue;
        const auto candidate = readTextData(memory, *textData, stringOffset, stringOffset + sizeof(std::uint64_t));
        if (candidate.has_value()) return candidate;
    }
    return std::nullopt;
}

std::optional<Unreal::WeaponCategory> weaponCategoryFromName(std::string_view name) {
    const std::string normalized = lowercaseAscii(name);
    if (normalized.find("sniper") != std::string::npos) return Unreal::WeaponCategory::Sniper;
    if (normalized.find("shotgun") != std::string::npos) return Unreal::WeaponCategory::Shotgun;
    if (normalized.find("submachine") != std::string::npos || normalized.find("smg") != std::string::npos) return Unreal::WeaponCategory::Smg;
    if (normalized.find("pistol") != std::string::npos || normalized.find("revolver") != std::string::npos || normalized.find("hand cannon") != std::string::npos) return Unreal::WeaponCategory::Pistol;
    if (normalized.find("launcher") != std::string::npos) return Unreal::WeaponCategory::Launcher;
    if (normalized.find("minigun") != std::string::npos) return Unreal::WeaponCategory::Minigun;
    if (normalized.find("bow") != std::string::npos) return Unreal::WeaponCategory::Bow;
    if (normalized.find("rifle") != std::string::npos || normalized.find("dmr") != std::string::npos) return Unreal::WeaponCategory::Rifle;
    if (normalized.find("pickaxe") != std::string::npos || normalized.find("harvesting tool") != std::string::npos) return Unreal::WeaponCategory::Melee;
    return std::nullopt;
}

double normalizedAngle(double angle) {
    return std::remainder(angle, 360.0);
}

std::optional<double> resolveControllerFov(ProcessMemory& memory, std::uint64_t controller) {
    if (!plausiblePointer(controller)) return std::nullopt;
    const auto factor = read<float>(memory, controller + Offsets::PlayerControllerCameraLodFactor);
    const auto manager = read<std::uint64_t>(memory, controller + Offsets::PlayerControllerCameraManager);
    if (!factor || !Winshipping::Math::isFinite(*factor) || *factor < 0.25F || *factor > 4.0F || !manager || !plausiblePointer(*manager)) return std::nullopt;
    const auto defaultFov = read<float>(memory, *manager + Offsets::PlayerCameraManagerDefaultFov);
    if (!defaultFov || !Winshipping::Math::isFinite(*defaultFov) || *defaultFov < 20.0F || *defaultFov > 170.0F) return std::nullopt;
    // The controller caches current POV FOV divided by the manager's DefaultFOV.
    const double fov = static_cast<double>(*factor) * static_cast<double>(*defaultFov);
    if (!Winshipping::Math::isFinite(fov) || fov < 20.0 || fov > 170.0) return std::nullopt;
    return fov;
}

std::optional<double> resolveCameraFov(ProcessMemory& memory, std::uint64_t manager, const Vector3& decodedLocation, const Rotator& decodedRotation) {
    if (!plausiblePointer(manager)) return std::nullopt;
    struct FovLayout {
        std::uint64_t locationOffset{};
        std::uint64_t rotationDelta{};
        std::uint64_t fovDelta{};
        double fov{};
    };
    static std::uint64_t cachedManager = 0;
    static FovLayout cached{};
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        cachedManager = 0;
        cached = {};
        cachedEpoch = sessionEpoch;
    }
    const auto validate = [&](const FovLayout& layout) -> std::optional<double> {
        const auto location = read<Vector3>(memory, manager + layout.locationOffset);
        const auto rotation = read<Rotator>(memory, manager + layout.locationOffset + layout.rotationDelta);
        const auto fov = read<float>(memory, manager + layout.locationOffset + layout.fovDelta);
        if (!location.has_value() || !rotation.has_value() || !fov.has_value() || !Winshipping::Math::isFinite(*fov) || *fov < 20.0F || *fov > 170.0F) return std::nullopt;
        const double locationError = std::hypot(std::hypot(location->x - decodedLocation.x, location->y - decodedLocation.y), location->z - decodedLocation.z);
        const double pitchError = std::abs(normalizedAngle(rotation->pitch - decodedRotation.pitch));
        const double yawError = std::abs(normalizedAngle(rotation->yaw - decodedRotation.yaw));
        if (!Winshipping::Math::isFinite(locationError) || locationError > 2.0 || pitchError > 1.0 || yawError > 1.0) return std::nullopt;
        return *fov;
    };
    if (cachedManager == manager && cached.locationOffset != 0) {
        const auto fov = validate(cached);
        if (fov.has_value()) return fov;
        cached = {};
    }

    std::vector<FovLayout> candidates;
    for (std::uint64_t locationOffset = 0x100; locationOffset < 0x3000; locationOffset += 8) {
        const auto location = read<Vector3>(memory, manager + locationOffset);
        if (!location.has_value()) continue;
        const double locationError = std::hypot(std::hypot(location->x - decodedLocation.x, location->y - decodedLocation.y), location->z - decodedLocation.z);
        if (!Winshipping::Math::isFinite(locationError) || locationError > 2.0) continue;
        for (const auto [rotationDelta, fovDelta] : {std::pair<std::uint64_t, std::uint64_t>{0x18, 0x30}, {0x28, 0x50}}) {
            const auto rotation = read<Rotator>(memory, manager + locationOffset + rotationDelta);
            const auto fov = read<float>(memory, manager + locationOffset + fovDelta);
            if (!rotation.has_value() || !fov.has_value() || !Winshipping::Math::isFinite(*fov) || *fov < 20.0F || *fov > 170.0F) continue;
            const double pitchError = std::abs(normalizedAngle(rotation->pitch - decodedRotation.pitch));
            const double yawError = std::abs(normalizedAngle(rotation->yaw - decodedRotation.yaw));
            if (pitchError > 1.0 || yawError > 1.0) continue;
            candidates.push_back(FovLayout{locationOffset, rotationDelta, fovDelta, *fov});
        }
    }
    if (candidates.empty()) return std::nullopt;
    const double value = candidates.front().fov;
    if (std::any_of(candidates.begin(), candidates.end(), [value](const FovLayout& candidate) { return std::abs(candidate.fov - value) >= 0.01; })) return std::nullopt;
    cachedManager = manager;
    cached = candidates.front();
    return value;
}

void printFovCandidates(ProcessMemory& memory, std::string_view label, std::uint64_t base, std::uint64_t size) {
    if (!plausiblePointer(base)) return;
    std::cerr << "box FOV candidates " << label << " base=0x" << std::hex << base << std::dec << ':';
    std::size_t printed = 0;
    for (std::uint64_t offset = 0; offset + sizeof(float) <= size && printed < 80; offset += 4) {
        const auto value = read<float>(memory, base + offset);
        if (!value.has_value() || !Winshipping::Math::isFinite(*value) || *value < 20.0F || *value > 170.0F) continue;
        std::cerr << " +0x" << std::hex << offset << std::dec << "=" << *value;
        ++printed;
    }
    std::cerr << '\n';
}

void printCameraValueCandidates(ProcessMemory& memory, std::uint64_t base, const Vector3& location, const Rotator& rotation) {
    if (!plausiblePointer(base)) return;
    std::cerr << "box camera-value candidates:";
    for (std::uint64_t offset = 0; offset + sizeof(double) <= 0x3000; offset += 8) {
        const auto value = read<double>(memory, base + offset);
        if (!value.has_value() || !Winshipping::Math::isFinite(*value)) continue;
        const char* label = nullptr;
        if (std::abs(*value - location.x) < 2.0) label = "lx";
        else if (std::abs(*value - location.y) < 2.0) label = "ly";
        else if (std::abs(*value - location.z) < 2.0) label = "lz";
        else if (std::abs(normalizedAngle(*value - rotation.pitch)) < 0.2) label = "pitch";
        else if (std::abs(normalizedAngle(*value - rotation.yaw)) < 0.2) label = "yaw";
        if (label) std::cerr << " +0x" << std::hex << offset << std::dec << '=' << label << '(' << *value << ')';
    }
    std::cerr << '\n';
}

std::optional<Rotator> lookAt(const Vector3& origin, const Vector3& target) {
    const double dx = target.x - origin.x;
    const double dy = target.y - origin.y;
    const double dz = target.z - origin.z;
    const double horizontal = std::hypot(dx, dy);
    if (!Winshipping::Math::isFinite(horizontal) || horizontal < 0.001) return std::nullopt;

    constexpr double radiansToDegrees = 57.295779513082320876;
    const Rotator result{std::atan2(dz, horizontal) * radiansToDegrees, std::atan2(dy, dx) * radiansToDegrees, 0.0};
    if (!Winshipping::Math::isFinite(result.pitch) || !Winshipping::Math::isFinite(result.yaw)) return std::nullopt;
    return result;
}

std::optional<CameraView> readCamera(ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot) {
    static bool cameraDiagnosticPrinted = false;
    std::uint64_t cameraManagerAddress = 0;
    double cameraFov = resolveControllerFov(memory, snapshot.localController).value_or(0.0);
    if (plausiblePointer(snapshot.localController)) {
        const auto manager = read<std::uint64_t>(memory, snapshot.localController + Offsets::PlayerControllerCameraManager);
        if (manager.has_value() && plausiblePointer(*manager)) {
            cameraManagerAddress = *manager;
            const auto fov = read<float>(memory, cameraManagerAddress + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov + Offsets::MinimalViewFov);
            if (fov.has_value() && Winshipping::Math::isFinite(*fov) && *fov >= 20.0F && *fov <= 170.0F) cameraFov = *fov;
            if (!cameraDiagnosticPrinted && std::getenv("WINSHIPPING_BOX_DEBUG") != nullptr) {
                std::cerr << "box camera: controller=0x" << std::hex << snapshot.localController << " manager=0x" << cameraManagerAddress << " pov=0x" << (cameraManagerAddress + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov) << std::dec << " fov=" << (fov.has_value() ? std::to_string(*fov) : std::string("unreadable")) << '\n';
            }
        }
    }
    if (plausiblePointer(snapshot.cameraLocationPointer) && plausiblePointer(snapshot.cameraRotationPointer)) {
        double encodedA{};
        double encodedB{};
        double encodedC{};
        Vector3 location{};
        std::vector<ReadRequest> reads;
        reads.reserve(4);
        addRead(reads, snapshot.cameraRotationPointer + Offsets::EncodedCameraRotationA, encodedA);
        addRead(reads, snapshot.cameraRotationPointer + Offsets::EncodedCameraRotationB, encodedB);
        addRead(reads, snapshot.cameraRotationPointer + Offsets::EncodedCameraRotationC, encodedC);
        addRead(reads, snapshot.cameraLocationPointer, location);
        if (runReads(memory, reads) && Winshipping::Math::isFinite(encodedA) && Winshipping::Math::isFinite(encodedB) && Winshipping::Math::isFinite(encodedC) && std::abs(encodedA) <= 1.1 && std::abs(encodedB) <= 1.1 && std::abs(encodedC) <= 1.001 && std::hypot(encodedA, encodedB) >= 0.1 && Winshipping::Math::isFinite(location.x) && Winshipping::Math::isFinite(location.y) && Winshipping::Math::isFinite(location.z) && std::max({std::abs(location.x), std::abs(location.y), std::abs(location.z)}) >= 0.0001) {
            constexpr double radiansToDegrees = 57.295779513082320876;
            const Rotator rotation{std::asin(std::clamp(encodedC, -1.0, 1.0)) * radiansToDegrees, std::atan2(-encodedA, encodedB) * radiansToDegrees, 0.0};
            if (!Winshipping::Math::isFinite(cameraFov) || cameraFov < 20.0 || cameraFov > 170.0) cameraFov = resolveCameraFov(memory, cameraManagerAddress, location, rotation).value_or(cameraFov);
            if (!cameraDiagnosticPrinted && std::getenv("WINSHIPPING_BOX_DEBUG") != nullptr) {
                std::cerr << "box camera resolved: location=(" << location.x << ',' << location.y << ',' << location.z << ") rotation=(" << rotation.pitch << ',' << rotation.yaw << ") fov=" << cameraFov << '\n';
                if (!Winshipping::Math::isFinite(cameraFov) || cameraFov < 20.0 || cameraFov > 170.0) {
                    const auto factor = read<float>(memory, snapshot.localController + Offsets::PlayerControllerCameraLodFactor);
                    const auto defaultFov = read<float>(memory, cameraManagerAddress + Offsets::PlayerCameraManagerDefaultFov);
                    std::cerr << "box FOV controller factor=" << (factor ? std::to_string(*factor) : "unreadable") << " manager default=" << (defaultFov ? std::to_string(*defaultFov) : "unreadable") << '\n';
                    printFovCandidates(memory, "world", snapshot.world, 0x300);
                    printFovCandidates(memory, "controller", snapshot.localController, 0x1000);
                    printFovCandidates(memory, "manager", cameraManagerAddress, 0x3000);
                    printCameraValueCandidates(memory, cameraManagerAddress, location, rotation);
                    printFovCandidates(memory, "camera-location", snapshot.cameraLocationPointer, 0x400);
                    printFovCandidates(memory, "camera-rotation", snapshot.cameraRotationPointer, 0x400);
                }
                cameraDiagnosticPrinted = true;
            }
            return CameraView{location, rotation, cameraFov};
        }
    }

    if (!plausiblePointer(snapshot.localController) || !plausiblePointer(cameraManagerAddress)) return std::nullopt;
    const std::uint64_t pov = cameraManagerAddress + Offsets::PlayerCameraManagerCameraCache + Offsets::CameraCachePov;
    CameraView view{};
    view.fov = cameraFov;
    std::vector<ReadRequest> reads;
    reads.reserve(2);
    addRead(reads, pov + Offsets::MinimalViewLocation, view.location);
    addRead(reads, snapshot.localController + Offsets::ControllerControlRotation, view.rotation);
    if (!runReads(memory, reads)) return std::nullopt;
    if (!Winshipping::Math::isFinite(view.rotation.pitch) || !Winshipping::Math::isFinite(view.rotation.yaw)) {
        const auto rotation = read<Rotator>(memory, pov + Offsets::MinimalViewRotation);
        if (!rotation.has_value()) return std::nullopt;
        view.rotation = *rotation;
    }
    if (!Winshipping::Math::isFinite(view.location.x) || !Winshipping::Math::isFinite(view.location.y) || !Winshipping::Math::isFinite(view.location.z)) return std::nullopt;
    if (std::max({std::abs(view.location.x), std::abs(view.location.y), std::abs(view.location.z)}) < 0.0001) return std::nullopt;
    if (!Winshipping::Math::isFinite(view.rotation.pitch) || !Winshipping::Math::isFinite(view.rotation.yaw)) return std::nullopt;
    return view;
}

bool isVisible(const Unreal::ActorPosition& actor, double worldSeconds) {
    return plausiblePointer(actor.mesh) && Winshipping::Math::isFinite(actor.lastRenderTime) && worldSeconds - static_cast<double>(actor.lastRenderTime) <= 0.06;
}

bool plausibleTransform(const Transform& transform) {
    const double quaternionNorm = transform.rotation.x * transform.rotation.x + transform.rotation.y * transform.rotation.y + transform.rotation.z * transform.rotation.z + transform.rotation.w * transform.rotation.w;
    if (!Winshipping::Math::isFinite(quaternionNorm) || quaternionNorm < 0.5 || quaternionNorm > 1.5) return false;
    if (!Winshipping::Math::isFinite(transform.translation.x) || !Winshipping::Math::isFinite(transform.translation.y) || !Winshipping::Math::isFinite(transform.translation.z)) return false;
    if (!Winshipping::Math::isFinite(transform.scale.x) || !Winshipping::Math::isFinite(transform.scale.y) || !Winshipping::Math::isFinite(transform.scale.z)) return false;
    return std::abs(transform.translation.x) < 10000000.0 && std::abs(transform.translation.y) < 10000000.0 && std::abs(transform.translation.z) < 10000000.0;
}

bool plausibleWorldLocation(const Vector3& location) {
    return Winshipping::Math::isFinite(location.x) && Winshipping::Math::isFinite(location.y) && Winshipping::Math::isFinite(location.z) && std::abs(location.x) < 10000000.0 && std::abs(location.y) < 10000000.0 && std::abs(location.z) < 10000000.0;
}

Vector3 invalidWorldLocation() {
    const double invalid = std::numeric_limits<double>::quiet_NaN();
    return Vector3{invalid, invalid, invalid};
}

Vector3 rotateVector(const Quaternion& rotation, const Vector3& vector) {
    const Vector3 doubledCross{
        2.0 * (rotation.y * vector.z - rotation.z * vector.y),
        2.0 * (rotation.z * vector.x - rotation.x * vector.z),
        2.0 * (rotation.x * vector.y - rotation.y * vector.x)
    };
    return Vector3{
        vector.x + rotation.w * doubledCross.x + rotation.y * doubledCross.z - rotation.z * doubledCross.y,
        vector.y + rotation.w * doubledCross.y + rotation.z * doubledCross.x - rotation.x * doubledCross.z,
        vector.z + rotation.w * doubledCross.z + rotation.x * doubledCross.y - rotation.y * doubledCross.x
    };
}

std::optional<Vector3> boneWorldPosition(ProcessMemory& memory, std::uint64_t boneArray, int index, const Transform& componentToWorld) {
    const auto bone = read<Transform>(memory, boneArray + static_cast<std::uint64_t>(index) * sizeof(Transform));
    if (!bone.has_value() || !plausibleTransform(*bone)) return std::nullopt;
    const Vector3 scaled{
        bone->translation.x * componentToWorld.scale.x,
        bone->translation.y * componentToWorld.scale.y,
        bone->translation.z * componentToWorld.scale.z
    };
    const Vector3 rotated = rotateVector(componentToWorld.rotation, scaled);
    return Vector3{rotated.x + componentToWorld.translation.x, rotated.y + componentToWorld.translation.y, rotated.z + componentToWorld.translation.z};
}

bool plausibleMeshBone(const Transform& componentToWorld, const Vector3& position) {
    const double distance = std::hypot(std::hypot(position.x - componentToWorld.translation.x, position.y - componentToWorld.translation.y), position.z - componentToWorld.translation.z);
    return Winshipping::Math::isFinite(distance) && distance <= 500.0;
}

bool plausiblePoseArray(const RemoteArray& array) {
    return plausiblePointer(array.data) && array.count > 0 && array.capacity >= array.count && array.capacity <= 4096;
}

bool samePoseArray(const RemoteArray& a, const RemoteArray& b) {
    return a.data == b.data && a.count == b.count && a.capacity == b.capacity;
}

std::optional<Winshipping::Bones::BoneProfile> meshBoneProfile(ProcessMemory& memory, std::uint64_t mesh, const RemoteArray& pose) {
    if (!plausiblePoseArray(pose)) return std::nullopt;
    return Winshipping::Bones::resolveBoneProfile([&memory](std::uint64_t address, void* data, std::size_t size) { return memory.read(address, MutableBytes(reinterpret_cast<char*>(data), size)) == 0; }, mesh, static_cast<std::size_t>(pose.count));
}

std::optional<ResolvedBone> actorBoneWorldPosition(ProcessMemory& memory, const Unreal::ActorPosition& actor, Winshipping::Aim::Target target) {
    if (!plausiblePointer(actor.mesh)) return std::nullopt;
    Transform componentToWorld{};
    std::array<RemoteArray, 2> boneArrays{};
    constexpr std::array<std::uint64_t, 2> arrayOffsets{Offsets::SkeletalMeshBoneArray, Offsets::SkeletalMeshBoneArrayCache};
    std::vector<ReadRequest> reads;
    reads.reserve(3);
    addRead(reads, actor.mesh + Offsets::SkeletalMeshComponentToWorld, componentToWorld);
    addRead(reads, actor.mesh + Offsets::SkeletalMeshBoneArray, boneArrays[0]);
    addRead(reads, actor.mesh + Offsets::SkeletalMeshBoneArrayCache, boneArrays[1]);
    if (!runReads(memory, reads) || !plausibleTransform(componentToWorld)) return std::nullopt;
    for (std::size_t slot = 0; slot < boneArrays.size(); ++slot) {
        const RemoteArray& pose = boneArrays[slot];
        const auto profile = meshBoneProfile(memory, actor.mesh, pose);
        if (!profile.has_value()) continue;
        const int index = target == Winshipping::Aim::Target::Head ? profile->head : profile->torso;
        if (index < 0 || index >= pose.count) continue;
        const auto position = boneWorldPosition(memory, pose.data, index, componentToWorld);
        if (!position.has_value() || !plausibleMeshBone(componentToWorld, *position)) continue;
        const auto verified = read<RemoteArray>(memory, actor.mesh + arrayOffsets[slot]);
        if (!verified.has_value() || !samePoseArray(pose, *verified)) continue;
        return ResolvedBone{*position, index};
    }
    return std::nullopt;
}

std::optional<std::uint64_t> resolveWorld(ProcessMemory& memory, std::uint64_t imageBase) {
    static std::uint64_t cachedImageBase = 0;
    static std::uint64_t cachedViewport = 0;
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        cachedImageBase = 0;
        cachedViewport = 0;
        cachedEpoch = sessionEpoch;
    }
    if (cachedImageBase != imageBase) {
        cachedImageBase = imageBase;
        cachedViewport = 0;
    }
    if (plausiblePointer(cachedViewport)) {
        const auto world = read<std::uint64_t>(memory, cachedViewport + Offsets::ViewportWorld);
        if (world.has_value() && plausiblePointer(*world)) return world;
        cachedViewport = 0;
    }
    const auto engine = read<std::uint64_t>(memory, imageBase + Offsets::GEngine);
    if (!engine.has_value() || !plausiblePointer(*engine)) return std::nullopt;
    const auto viewport = read<std::uint64_t>(memory, *engine + Offsets::GameViewport);
    if (!viewport.has_value() || !plausiblePointer(*viewport)) return std::nullopt;
    cachedViewport = *viewport;
    const auto world = read<std::uint64_t>(memory, cachedViewport + Offsets::ViewportWorld);
    if (world.has_value() && plausiblePointer(*world)) return world;
    return std::nullopt;
}

std::optional<std::vector<std::uint64_t>> readPointerArray(ProcessMemory& memory, const RemoteArray& array) {
    if (array.count < 0 || array.capacity < array.count || static_cast<std::size_t>(array.count) > Config::MaximumActorCount) return std::nullopt;
    if (array.count == 0) return std::vector<std::uint64_t>{};
    if (!plausiblePointer(array.data)) return std::nullopt;

    std::vector<std::uint64_t> pointers(static_cast<std::size_t>(array.count));
    auto* bytes = reinterpret_cast<std::uint8_t*>(pointers.data());
    const std::size_t byteCount = pointers.size() * sizeof(std::uint64_t);
    if (memory.read(array.data, MutableBytes(reinterpret_cast<char*>(bytes), byteCount)) != 0) return std::nullopt;
    return pointers;
}

std::vector<Unreal::LlamaPosition> llamaTargets(ProcessMemory& memory, const Unreal::ActorSnapshot& snapshot, std::ostream* probe = nullptr) {
    static std::uint64_t cachedWorld = 0;
    static std::uint64_t cachedClass = 0;
    static std::vector<std::uint64_t> cachedActors;
    static std::chrono::steady_clock::time_point nextRefresh{};
    static std::chrono::steady_clock::time_point lastSuccessfulDiscovery{};
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        cachedWorld = 0;
        cachedClass = 0;
        cachedActors.clear();
        nextRefresh = {};
        lastSuccessfulDiscovery = {};
        cachedEpoch = sessionEpoch;
    }
    const auto now = std::chrono::steady_clock::now();
    if (cachedWorld != snapshot.world) {
        cachedWorld = snapshot.world;
        cachedClass = 0;
        cachedActors.clear();
        nextRefresh = now;
        lastSuccessfulDiscovery = {};
    }
    if (now >= nextRefresh) {
        const auto gameState = read<std::uint64_t>(memory, snapshot.world + Offsets::WorldGameState);
        const auto mapInfo = gameState.has_value() && plausiblePointer(*gameState) ? read<std::uint64_t>(memory, *gameState + Offsets::GameStateMapInfo) : std::nullopt;
        const auto llamaClass = mapInfo.has_value() && plausiblePointer(*mapInfo) ? read<std::uint64_t>(memory, *mapInfo + Offsets::MapInfoLlamaClass) : std::nullopt;
        const auto classDefaultObject = llamaClass.has_value() && plausiblePointer(*llamaClass) ? read<std::uint64_t>(memory, *llamaClass + Offsets::ClassDefaultObject) : std::nullopt;
        const auto defaultObjectClass = classDefaultObject.has_value() && plausiblePointer(*classDefaultObject) ? read<std::uint64_t>(memory, *classDefaultObject + Offsets::ObjectClass) : std::nullopt;
        const bool validClass = llamaClass.has_value() && plausiblePointer(*llamaClass) && defaultObjectClass.has_value() && *defaultObjectClass == *llamaClass;
        if (probe) *probe << "llama probe: map_info=0x" << std::hex << mapInfo.value_or(0) << " class=0x" << llamaClass.value_or(0) << std::dec << " class_valid=" << validClass << '\n';
        if (validClass) {
            if (cachedClass != *llamaClass) {
                cachedClass = *llamaClass;
                cachedActors.clear();
            }
            const auto levelsArray = read<RemoteArray>(memory, snapshot.world + Offsets::WorldLevels);
            const auto levels = levelsArray.has_value() ? readPointerArray(memory, *levelsArray) : std::nullopt;
            if (probe) *probe << "llama probe: levels=" << (levels.has_value() ? levels->size() : 0) << '\n';
            std::vector<std::uint64_t> worldActors;
            std::unordered_set<std::uint64_t> visitedActors;
            if (levels.has_value()) {
                for (const std::uint64_t level : *levels) {
                    if (!plausiblePointer(level)) continue;
                    const auto actorArray = read<RemoteArray>(memory, level + Offsets::LevelActors);
                    const auto actors = actorArray.has_value() ? readPointerArray(memory, *actorArray) : std::nullopt;
                    if (!actors.has_value()) continue;
                    for (const std::uint64_t actor : *actors) {
                        if (plausiblePointer(actor) && visitedActors.insert(actor).second) worldActors.push_back(actor);
                    }
                }
            }
            if (probe) *probe << "llama probe: world_actors=" << worldActors.size() << '\n';
            struct ActorClass {
                std::uint64_t actor{};
                std::uint64_t actorClass{};
            };
            std::vector<ActorClass> actorClasses(worldActors.size());
            std::vector<ReadRequest> classReads;
            classReads.reserve(actorClasses.size());
            for (std::size_t index = 0; index < worldActors.size(); ++index) {
                actorClasses[index].actor = worldActors[index];
                addRead(classReads, worldActors[index] + Offsets::ObjectClass, actorClasses[index].actorClass);
            }
            const bool classReadsOkay = runReads(memory, classReads);
            if (probe) *probe << "llama probe: class_batch_ok=" << classReadsOkay << '\n';
            if (!classReadsOkay) {
                for (ActorClass& actor : actorClasses) actor.actorClass = read<std::uint64_t>(memory, actor.actor + Offsets::ObjectClass).value_or(0);
            }
            std::vector<std::uint64_t> discoveredActors;
            std::size_t classMatches = 0;
            for (const ActorClass& actor : actorClasses) {
                if (actor.actorClass != *llamaClass) continue;
                ++classMatches;
                const auto spawnOffset = read<float>(memory, actor.actor + Offsets::AthenaSupplyDropSpawnOffsetZ);
                if (!spawnOffset.has_value() || !Winshipping::Math::isFinite(*spawnOffset) || *spawnOffset < Config::LlamaMinimumSpawnOffset || *spawnOffset > Config::LlamaMaximumSpawnOffset) continue;
                const auto root = read<std::uint64_t>(memory, actor.actor + Offsets::ActorRootComponent);
                if (!root.has_value() || !plausiblePointer(*root)) continue;
                const auto position = read<Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation);
                if (!position.has_value() || !Winshipping::Math::isFinite(position->x) || !Winshipping::Math::isFinite(position->y) || !Winshipping::Math::isFinite(position->z)) continue;
                discoveredActors.push_back(actor.actor);
                if (probe) *probe << "llama probe: actor=0x" << std::hex << actor.actor << std::dec << " pos=" << position->x << ',' << position->y << ',' << position->z << " spawn_offset=" << *spawnOffset << '\n';
            }
            if (probe) *probe << "llama probe: class_matches=" << classMatches << " verified_actors=" << discoveredActors.size() << '\n';
            if (!discoveredActors.empty()) {
                cachedActors = std::move(discoveredActors);
                lastSuccessfulDiscovery = now;
            }
        }
        if (!cachedActors.empty() && lastSuccessfulDiscovery != std::chrono::steady_clock::time_point{} && now - lastSuccessfulDiscovery >= Config::LlamaStaleGrace) cachedActors.clear();
        nextRefresh = now + (cachedActors.empty() ? Config::LlamaDiscoveryRetryInterval : Config::LlamaDiscoveryRefreshInterval);
    }

    std::vector<Unreal::LlamaPosition> targets;
    targets.reserve(cachedActors.size());
    for (const std::uint64_t actor : cachedActors) {
        const auto actorClass = read<std::uint64_t>(memory, actor + Offsets::ObjectClass);
        if (!actorClass.has_value() || *actorClass != cachedClass) continue;
        const auto root = read<std::uint64_t>(memory, actor + Offsets::ActorRootComponent);
        if (!root.has_value() || !plausiblePointer(*root)) continue;
        const auto position = read<Vector3>(memory, *root + Offsets::SceneComponentRelativeLocation);
        if (!position.has_value() || !Winshipping::Math::isFinite(position->x) || !Winshipping::Math::isFinite(position->y) || !Winshipping::Math::isFinite(position->z)) continue;
        targets.push_back(Unreal::LlamaPosition{actor, position->x, position->y, position->z + Config::LlamaMarkerHeight});
    }
    if (probe) *probe << "llama probe: cached_actors=" << cachedActors.size() << " targets=" << targets.size() << '\n';
    return targets;
}

Unreal::GroundItemSnapshot groundItemTargets(ProcessMemory& memory, std::uint64_t imageBase, const Unreal::ActorSnapshot& snapshot) {
    struct DefinitionName {
        std::string display;
        std::optional<bool> weapon;
    };
    struct PickupMetadata {
        bool pickup{};
        bool transient{};
        std::uint64_t definition{};
        std::chrono::steady_clock::time_point checked{};
    };
    struct PickupProbe {
        std::uint64_t actor{};
        std::uint8_t flags{};
        std::uint64_t definition{};
        std::uint64_t parentPickup{};
        std::int32_t rarityLevel{-1};
        bool flagsValid{};
        bool definitionValid{};
        bool parentValid{};
        bool rarityValid{};
    };
    struct RetainedPickup {
        Unreal::GroundItemPosition position;
        std::chrono::steady_clock::time_point lastValidated{};
    };
    static std::uint64_t cachedWorld = 0;
    static std::chrono::steady_clock::time_point nextRefresh{};
    static bool scanIncomplete = false;
    static Unreal::GroundItemSnapshot cachedSnapshot{};
    static std::unordered_map<std::uint64_t, DefinitionName> definitionNames;
    static std::unordered_map<std::uint64_t, PickupMetadata> actorMetadata;
    static std::unordered_map<std::uint64_t, Unreal::ItemRarity> pickupRarities;
    static std::unordered_map<std::uint64_t, RetainedPickup> retainedPickups;
    static Winshipping::Items::PickupClassFilter pickupClasses;
    static Winshipping::Items::WeaponDefinitionClassifier weaponDefinitions;
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        cachedWorld = 0;
        nextRefresh = {};
        scanIncomplete = false;
        cachedSnapshot = {};
        definitionNames.clear();
        actorMetadata.clear();
        pickupRarities.clear();
        retainedPickups.clear();
        pickupClasses.reset();
        weaponDefinitions.reset();
        cachedEpoch = sessionEpoch;
    }

    const auto now = std::chrono::steady_clock::now();
    if (cachedWorld == snapshot.world && now < nextRefresh) return cachedSnapshot;
    if (cachedWorld != snapshot.world) {
        definitionNames.clear();
        actorMetadata.clear();
        pickupRarities.clear();
        retainedPickups.clear();
        pickupClasses.reset();
        weaponDefinitions.reset();
    }
    cachedWorld = snapshot.world;
    nextRefresh = now + Config::GroundItemRefreshInterval;
    cachedSnapshot = Unreal::GroundItemSnapshot{};

    const auto publishRetained = [&]() {
        for (auto iterator = retainedPickups.begin(); iterator != retainedPickups.end();) {
            if (now - iterator->second.lastValidated > Config::GroundItemStaleGraceInterval) {
                actorMetadata.erase(iterator->first);
                pickupRarities.erase(iterator->first);
                iterator = retainedPickups.erase(iterator);
            } else {
                cachedSnapshot.positions.push_back(iterator->second.position);
                ++iterator;
            }
        }
    };

    const auto levelsArray = read<RemoteArray>(memory, snapshot.world + Offsets::WorldLevels);
    if (!levelsArray.has_value()) {
        nextRefresh = now + std::chrono::milliseconds(100);
        publishRetained();
        return cachedSnapshot;
    }
    const auto levels = readPointerArray(memory, *levelsArray);
    if (!levels.has_value()) {
        nextRefresh = now + std::chrono::milliseconds(100);
        publishRetained();
        return cachedSnapshot;
    }

    std::unordered_set<std::uint64_t> visitedActors;
    std::vector<std::uint64_t> worldActors;
    for (const std::uint64_t level : *levels) {
        if (!plausiblePointer(level)) continue;
        const auto actorArray = read<RemoteArray>(memory, level + Offsets::LevelActors);
        if (!actorArray.has_value()) continue;
        const auto actorPointers = readPointerArray(memory, *actorArray);
        if (!actorPointers.has_value()) continue;
        cachedSnapshot.scannedActors += actorPointers->size();

        for (const std::uint64_t actor : *actorPointers) {
            if (!plausiblePointer(actor) || !visitedActors.insert(actor).second) continue;
            worldActors.push_back(actor);
        }
    }

    std::vector<std::uint64_t> candidates;
    candidates.reserve(worldActors.size());
    for (const std::uint64_t actor : worldActors) {
        const auto known = actorMetadata.find(actor);
        if (known != actorMetadata.end() && (known->second.pickup || now - known->second.checked < (known->second.transient ? std::chrono::seconds(1) : Config::NegativePickupCacheLifetime))) continue;
        candidates.push_back(actor);
    }
    std::vector<PickupProbe> probes;
#if defined(WINSHIPPING_LINUX)
    constexpr std::size_t fallbackProbeBudget = 256;
#else
    constexpr std::size_t fallbackProbeBudget = Config::GroundItemProbeBudget;
#endif
    probes.reserve(std::min<std::size_t>(candidates.size(), fallbackProbeBudget));
    std::size_t pendingActors = 0;
    cachedSnapshot.pickupClassVerified = pickupClasses.initialize(memory, imageBase);
    cachedSnapshot.weaponClassVerified = weaponDefinitions.initialize(memory, imageBase);
    if (cachedSnapshot.pickupClassVerified) {
        struct CandidateClass {
            std::uint64_t actor{};
            std::uint64_t actorClass{};
            bool valid{};
        };
        const std::size_t count = std::min(candidates.size(), Config::GroundItemClassProbeBudget);
        std::vector<CandidateClass> typed(count);
        for (std::size_t index = 0; index < count; ++index) typed[index].actor = candidates[index];
        for (std::size_t start = 0; start < typed.size(); start += 256) {
            const std::size_t end = std::min(start + 256, typed.size());
            std::vector<ReadRequest> classReads;
            classReads.reserve(end - start);
            for (std::size_t index = start; index < end; ++index) addRead(classReads, typed[index].actor + Offsets::ObjectClass, typed[index].actorClass);
            const bool batchRead = runReads(memory, classReads);
            for (std::size_t index = start; index < end; ++index) {
                if (batchRead) { typed[index].valid = true; continue; }
                const auto actorClass = read<std::uint64_t>(memory, typed[index].actor + Offsets::ObjectClass);
                if (actorClass) { typed[index].actorClass = *actorClass; typed[index].valid = true; }
            }
        }
        pendingActors = candidates.size() - count;
        for (const CandidateClass& candidate : typed) {
            const auto kind = candidate.valid ? pickupClasses.classify(memory, candidate.actorClass) : Winshipping::Items::PickupActorKind::Unknown;
            if (kind == Winshipping::Items::PickupActorKind::Pickup) {
                if (probes.size() < Config::GroundItemProbeBudget) probes.push_back(PickupProbe{candidate.actor});
                else ++pendingActors;
            } else if (kind == Winshipping::Items::PickupActorKind::Effect) {
                const auto parent = read<std::uint64_t>(memory, candidate.actor + Offsets::PickupEffectParentPickupActor);
                const auto rarity = read<std::int32_t>(memory, candidate.actor + Offsets::PickupsParentRarityLevel);
                if (parent && rarity && plausiblePointer(*parent) && *rarity >= 0 && *rarity <= static_cast<std::int32_t>(Unreal::ItemRarity::Unattainable)) pickupRarities[*parent] = static_cast<Unreal::ItemRarity>(*rarity);
                actorMetadata[candidate.actor] = PickupMetadata{false, !parent || !rarity, 0, now};
            } else if (kind == Winshipping::Items::PickupActorKind::Other) actorMetadata[candidate.actor] = PickupMetadata{false, false, 0, now};
            else { actorMetadata[candidate.actor] = PickupMetadata{false, true, 0, now}; ++pendingActors; }
        }
    } else {
        for (const std::uint64_t actor : candidates) {
            if (probes.size() >= fallbackProbeBudget) { ++pendingActors; continue; }
            probes.push_back(PickupProbe{actor});
        }
    }
    scanIncomplete = pendingActors != 0;
    std::vector<ReadRequest> probeReads;
    probeReads.reserve(probes.size() * 4);
    for (PickupProbe& probe : probes) {
        addRead(probeReads, probe.actor + Offsets::PickupFlags, probe.flags);
        addRead(probeReads, probe.actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, probe.definition);
        addRead(probeReads, probe.actor + Offsets::PickupEffectParentPickupActor, probe.parentPickup);
        addRead(probeReads, probe.actor + Offsets::PickupsParentRarityLevel, probe.rarityLevel);
    }
    const bool probesRead = runReads(memory, probeReads);
    for (PickupProbe& probe : probes) {
        if (probesRead) {
            probe.flagsValid = true;
            probe.definitionValid = true;
            probe.parentValid = true;
            probe.rarityValid = true;
            continue;
        }
        const auto flags = read<std::uint8_t>(memory, probe.actor + Offsets::PickupFlags);
        const auto definition = read<std::uint64_t>(memory, probe.actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition);
        const auto parent = read<std::uint64_t>(memory, probe.actor + Offsets::PickupEffectParentPickupActor);
        const auto rarity = read<std::int32_t>(memory, probe.actor + Offsets::PickupsParentRarityLevel);
        if (flags) { probe.flags = *flags; probe.flagsValid = true; }
        if (definition) { probe.definition = *definition; probe.definitionValid = true; }
        if (parent) { probe.parentPickup = *parent; probe.parentValid = true; }
        if (rarity) { probe.rarityLevel = *rarity; probe.rarityValid = true; }
    }
    for (const PickupProbe& probe : probes) {
        if (probe.parentValid && probe.rarityValid && plausiblePointer(probe.parentPickup) && probe.rarityLevel >= 0 && probe.rarityLevel <= static_cast<std::int32_t>(Unreal::ItemRarity::Unattainable)) pickupRarities[probe.parentPickup] = static_cast<Unreal::ItemRarity>(probe.rarityLevel);
        if (!probe.flagsValid || !probe.definitionValid) {
            if (actorMetadata.find(probe.actor) == actorMetadata.end()) actorMetadata[probe.actor] = PickupMetadata{false, true, 0, now};
            continue;
        }
        PickupMetadata metadata{false, false, 0, now};
        if ((probe.flags & Offsets::PickupPickedUpMask) == 0 && plausiblePointer(probe.definition)) {
            const auto itemKind = cachedSnapshot.weaponClassVerified ? weaponDefinitions.classify(memory, probe.definition) : std::optional<bool>{};
            if (!cachedSnapshot.weaponClassVerified || itemKind.has_value()) {
                auto knownName = definitionNames.find(probe.definition);
                if (knownName == definitionNames.end()) {
                    const auto resolvedName = readItemName(memory, probe.definition);
                    if (resolvedName && !resolvedName->empty()) knownName = definitionNames.emplace(probe.definition, DefinitionName{*resolvedName, std::nullopt}).first;
                }
                if (knownName != definitionNames.end()) metadata = PickupMetadata{true, false, probe.definition, now};
                else metadata.transient = true;
            }
        }
        if (!metadata.pickup) retainedPickups.erase(probe.actor);
        actorMetadata[probe.actor] = metadata;
    }
    cachedSnapshot.pendingActors = pendingActors;
    if (cachedSnapshot.weaponClassVerified) {
        for (auto& [definition, name] : definitionNames) {
            if (!name.weapon.has_value()) name.weapon = weaponDefinitions.classify(memory, definition);
        }
    }

    struct MatchedPickup {
        std::uint64_t actor{};
        std::uint64_t definition{};
        const DefinitionName* name{};
        std::optional<Unreal::ItemRarity> rarity;
        std::uint64_t root{};
        std::uint64_t currentDefinition{};
        std::uint8_t flags{};
        Vector3 position{};
        bool rootValid{};
        bool flagsValid{};
        bool definitionValid{};
        bool positionValid{};
    };
    std::vector<MatchedPickup> matches;
    for (const auto& [actor, metadata] : actorMetadata) {
        if (!metadata.pickup) continue;
        const auto name = definitionNames.find(metadata.definition);
        if (name == definitionNames.end()) continue;
        const auto knownRarity = pickupRarities.find(actor);
        const std::optional<Unreal::ItemRarity> matchedRarity = knownRarity == pickupRarities.end() ? std::nullopt : std::optional<Unreal::ItemRarity>{knownRarity->second};
        matches.push_back(MatchedPickup{actor, metadata.definition, &name->second, matchedRarity});
    }

    std::vector<ReadRequest> rootReads;
    rootReads.reserve(matches.size() * 3);
    for (MatchedPickup& match : matches) {
        addRead(rootReads, match.actor + Offsets::ActorRootComponent, match.root);
        addRead(rootReads, match.actor + Offsets::PickupFlags, match.flags);
        addRead(rootReads, match.actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition, match.currentDefinition);
    }
    const bool rootsRead = runReads(memory, rootReads);
    for (MatchedPickup& match : matches) {
        if (rootsRead) {
            match.rootValid = true;
            match.flagsValid = true;
            match.definitionValid = true;
            continue;
        }
        const auto root = read<std::uint64_t>(memory, match.actor + Offsets::ActorRootComponent);
        const auto flags = read<std::uint8_t>(memory, match.actor + Offsets::PickupFlags);
        const auto definition = read<std::uint64_t>(memory, match.actor + Offsets::PickupPrimaryItemEntry + Offsets::ItemEntryItemDefinition);
        if (root) { match.root = *root; match.rootValid = true; }
        if (flags) { match.flags = *flags; match.flagsValid = true; }
        if (definition) { match.currentDefinition = *definition; match.definitionValid = true; }
    }
    std::vector<ReadRequest> locationReads;
    locationReads.reserve(matches.size());
    for (MatchedPickup& match : matches) {
        if (match.rootValid && match.flagsValid && match.definitionValid && (match.flags & Offsets::PickupPickedUpMask) == 0 && match.currentDefinition == match.definition && plausiblePointer(match.root)) addRead(locationReads, match.root + Offsets::SceneComponentRelativeLocation, match.position);
    }
    const bool locationsRead = runReads(memory, locationReads);
    for (MatchedPickup& match : matches) {
        if (!match.rootValid || !match.flagsValid || !match.definitionValid || (match.flags & Offsets::PickupPickedUpMask) != 0 || match.currentDefinition != match.definition) continue;
        if (!plausiblePointer(match.root)) continue;
        if (locationsRead) { match.positionValid = true; continue; }
        const auto position = read<Vector3>(memory, match.root + Offsets::SceneComponentRelativeLocation);
        if (position) { match.position = *position; match.positionValid = true; }
    }
    for (const MatchedPickup& match : matches) {
        if (match.flagsValid && match.definitionValid && ((match.flags & Offsets::PickupPickedUpMask) != 0 || match.currentDefinition != match.definition)) {
            actorMetadata.erase(match.actor);
            pickupRarities.erase(match.actor);
            retainedPickups.erase(match.actor);
            continue;
        }
        if (!match.positionValid || !Winshipping::Math::isFinite(match.position.x) || !Winshipping::Math::isFinite(match.position.y) || !Winshipping::Math::isFinite(match.position.z)) continue;
        retainedPickups.insert_or_assign(match.actor, RetainedPickup{Unreal::GroundItemPosition{match.actor, match.definition, match.name->display, match.rarity, match.position.x, match.position.y, match.position.z, match.name->weapon.value_or(false)}, now});
    }

    for (auto iterator = actorMetadata.begin(); iterator != actorMetadata.end();) {
        if (!iterator->second.pickup && visitedActors.find(iterator->first) == visitedActors.end()) iterator = actorMetadata.erase(iterator);
        else if (iterator->second.pickup && retainedPickups.find(iterator->first) == retainedPickups.end() && visitedActors.find(iterator->first) == visitedActors.end()) iterator = actorMetadata.erase(iterator);
        else ++iterator;
    }
    for (auto iterator = pickupRarities.begin(); iterator != pickupRarities.end();) {
        if (visitedActors.find(iterator->first) == visitedActors.end() && retainedPickups.find(iterator->first) == retainedPickups.end()) iterator = pickupRarities.erase(iterator);
        else ++iterator;
    }
    publishRetained();
    if (scanIncomplete) nextRefresh = now + std::chrono::milliseconds(50);
    return cachedSnapshot;
}

}

namespace Unreal {

std::optional<std::string> itemDefinitionName(ProcessMemory& memory, std::uint64_t definition) { return readItemName(memory, definition); }

void resetSessionCaches() {
    ++sessionEpoch;
}

bool probeGameWorld(ProcessMemory& memory, std::uint64_t imageBase) {
    const auto engine = read<std::uint64_t>(memory, imageBase + Offsets::GEngine);
    if (!engine || !plausiblePointer(*engine)) return false;
    const auto viewport = read<std::uint64_t>(memory, *engine + Offsets::GameViewport);
    if (!viewport || !plausiblePointer(*viewport)) return false;
    const auto world = read<std::uint64_t>(memory, *viewport + Offsets::ViewportWorld);
    if (!world || !plausiblePointer(*world)) return false;
    const auto gameState = read<std::uint64_t>(memory, *world + Offsets::WorldGameState);
    if (!gameState || !plausiblePointer(*gameState)) return false;
    const auto players = read<RemoteArray>(memory, *gameState + Offsets::GameStatePlayerArray);
    if (!players || players->count < 0 || players->capacity < players->count || static_cast<std::size_t>(players->count) > Config::MaximumActorCount) return false;
    return players->count == 0 || plausiblePointer(players->data);
}

std::optional<ActorSnapshot> actorPositions(ProcessMemory& memory, std::uint64_t imageBase, bool excludeBots) {
    const auto world = resolveWorld(memory, imageBase);
    if (!world.has_value()) return std::nullopt;

    ActorSnapshot snapshot{};
    snapshot.world = *world;
    std::uint64_t gameInstance{};
    std::vector<ReadRequest> worldReads;
    worldReads.reserve(5);
    addRead(worldReads, *world + Offsets::WorldGameState, snapshot.gameState);
    addRead(worldReads, *world + Offsets::WorldOwningGameInstance, gameInstance);
    addRead(worldReads, *world + Offsets::WorldCameraLocationPointer, snapshot.cameraLocationPointer);
    addRead(worldReads, *world + Offsets::WorldCameraRotationPointer, snapshot.cameraRotationPointer);
    addRead(worldReads, *world + Offsets::WorldSeconds, snapshot.worldSeconds);
    if (!runReads(memory, worldReads) || !plausiblePointer(snapshot.gameState)) return std::nullopt;

    const auto playerArray = read<RemoteArray>(memory, snapshot.gameState + Offsets::GameStatePlayerArray);
    if (!playerArray.has_value()) return std::nullopt;
    const auto playerStates = readPointerArray(memory, *playerArray);
    if (!playerStates.has_value()) return std::nullopt;

    snapshot.rawCount = static_cast<std::size_t>(playerArray->count);
    snapshot.positions.reserve(playerStates->size());

    struct PlayerFields {
        std::uint64_t playerState{};
        std::uint64_t pawn{};
        std::uint8_t botFlags{};
        std::uint8_t team{0xFF};
    };
    std::vector<PlayerFields> playerFields(playerStates->size());
    std::vector<ReadRequest> playerReads;
    playerReads.reserve(playerStates->size() * 3);
    for (std::size_t index = 0; index < playerStates->size(); ++index) {
        PlayerFields& fields = playerFields[index];
        fields.playerState = (*playerStates)[index];
        if (!plausiblePointer(fields.playerState)) continue;
        addRead(playerReads, fields.playerState + Offsets::PlayerStatePawnPrivate, fields.pawn);
        addRead(playerReads, fields.playerState + Offsets::PlayerStateTeamIndex, fields.team);
        if (excludeBots) addRead(playerReads, fields.playerState + Offsets::PlayerStateBotFlags, fields.botFlags);
    }
    const auto failedPlayerReads = failedReads(memory, playerReads);
    snapshot.readFaultCount += failedPlayerReads.size();
    if (!failedPlayerReads.empty()) {
        for (PlayerFields& fields : playerFields) {
            if (!plausiblePointer(fields.playerState)) continue;
            if (failedPlayerReads.count(fields.playerState + Offsets::PlayerStatePawnPrivate)) fields.pawn = 0;
            if (failedPlayerReads.count(fields.playerState + Offsets::PlayerStateTeamIndex)) fields.team = 0xFF;
            if (excludeBots && failedPlayerReads.count(fields.playerState + Offsets::PlayerStateBotFlags)) fields.pawn = 0;
        }
    }

    struct PawnFields {
        std::uint64_t playerState{};
        std::uint64_t pawn{};
        std::uint64_t root{};
        std::uint64_t mesh{};
        std::uint8_t team{0xFF};
        std::uint8_t dbnoFlags{};
    };
    std::vector<PawnFields> pawns;
    pawns.reserve(playerFields.size());
    for (const PlayerFields& fields : playerFields) {
        if (!plausiblePointer(fields.playerState)) continue;
        if (excludeBots && (fields.botFlags & Offsets::PlayerStateBotMask) != 0) {
            ++snapshot.filteredBotCount;
            continue;
        }
        ++snapshot.reportedCount;
        if (!plausiblePointer(fields.pawn)) {
            ++snapshot.missingPawnCount;
            continue;
        }
        pawns.push_back(PawnFields{fields.playerState, fields.pawn, 0, 0, fields.team});
    }

    std::vector<ReadRequest> pawnReads;
    pawnReads.reserve(pawns.size() * 3);
    for (PawnFields& fields : pawns) {
        addRead(pawnReads, fields.pawn + Offsets::ActorRootComponent, fields.root);
        addRead(pawnReads, fields.pawn + Offsets::PlayerPawnMesh, fields.mesh);
        addRead(pawnReads, fields.pawn + Offsets::PlayerPawnDbnoFlags, fields.dbnoFlags);
    }
    const auto failedPawnReads = failedReads(memory, pawnReads);
    snapshot.readFaultCount += failedPawnReads.size();
    if (!failedPawnReads.empty()) {
        for (PawnFields& fields : pawns) {
            if (failedPawnReads.count(fields.pawn + Offsets::ActorRootComponent)) fields.root = 0;
            if (failedPawnReads.count(fields.pawn + Offsets::PlayerPawnMesh)) fields.mesh = 0;
            if (failedPawnReads.count(fields.pawn + Offsets::PlayerPawnDbnoFlags)) fields.dbnoFlags = 0;
        }
    }

    struct ComponentFields {
        Vector3 location{invalidWorldLocation()};
        float lastRenderTime{std::numeric_limits<float>::lowest()};
    };
    std::vector<ComponentFields> components(pawns.size());
    std::vector<ReadRequest> componentReads;
    componentReads.reserve(pawns.size() * 2);
    for (std::size_t index = 0; index < pawns.size(); ++index) {
        if (plausiblePointer(pawns[index].root)) addRead(componentReads, pawns[index].root + Offsets::SceneComponentWorldLocation, components[index].location);
        if (plausiblePointer(pawns[index].mesh)) addRead(componentReads, pawns[index].mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen, components[index].lastRenderTime);
    }
    const auto failedComponentReads = failedReads(memory, componentReads);
    snapshot.readFaultCount += failedComponentReads.size();
    if (!failedComponentReads.empty()) {
        for (std::size_t index = 0; index < pawns.size(); ++index) {
            if (plausiblePointer(pawns[index].root) && failedComponentReads.count(pawns[index].root + Offsets::SceneComponentWorldLocation)) components[index].location = invalidWorldLocation();
            if (plausiblePointer(pawns[index].mesh) && failedComponentReads.count(pawns[index].mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen)) components[index].lastRenderTime = std::numeric_limits<float>::lowest();
        }
    }

    for (std::size_t index = 0; index < pawns.size(); ++index) {
        const PawnFields& fields = pawns[index];
        const ComponentFields& component = components[index];
        if (!plausiblePointer(fields.root)) {
            ++snapshot.missingRootCount;
            continue;
        }
        if (!plausibleWorldLocation(component.location)) {
            ++snapshot.invalidLocationCount;
            continue;
        }
        snapshot.positions.push_back(ActorPosition{fields.pawn, fields.playerState, fields.root, fields.mesh, fields.team, component.lastRenderTime, component.location.x, component.location.y, component.location.z, (fields.dbnoFlags & Offsets::PlayerPawnDbnoMask) != 0});
    }

    if (plausiblePointer(gameInstance)) {
        const auto localPlayers = read<RemoteArray>(memory, gameInstance + Offsets::GameInstanceLocalPlayers);
        if (localPlayers.has_value() && localPlayers->count > 0 && plausiblePointer(localPlayers->data)) {
            const auto localPlayer = read<std::uint64_t>(memory, localPlayers->data);
            if (localPlayer.has_value() && plausiblePointer(*localPlayer)) {
                const auto controller = read<std::uint64_t>(memory, *localPlayer + Offsets::LocalPlayerPlayerController);
                if (controller.has_value() && plausiblePointer(*controller)) {
                    snapshot.localController = *controller;
                    const auto acknowledgedPawn = read<std::uint64_t>(memory, *controller + Offsets::PlayerControllerAcknowledgedPawn);
                    const std::uint64_t localPawn = acknowledgedPawn.value_or(0);
                    if (plausiblePointer(localPawn)) {
                        snapshot.localPawn = localPawn;
                        const auto local = std::find_if(snapshot.positions.begin(), snapshot.positions.end(), [&snapshot](const ActorPosition& position) { return position.actor == snapshot.localPawn; });
                        if (local != snapshot.positions.end()) {
                            snapshot.localTeam = local->team;
                            snapshot.hasLocalPosition = true;
                            snapshot.localX = local->x;
                            snapshot.localY = local->y;
                            snapshot.localZ = local->z;
                        } else {
                            const auto localPlayerState = read<std::uint64_t>(memory, snapshot.localPawn + Offsets::PawnPlayerState);
                            if (localPlayerState.has_value() && plausiblePointer(*localPlayerState)) {
                                const auto team = read<std::uint8_t>(memory, *localPlayerState + Offsets::PlayerStateTeamIndex);
                                if (team.has_value()) snapshot.localTeam = *team;
                            }
                            const auto root = read<std::uint64_t>(memory, snapshot.localPawn + Offsets::ActorRootComponent);
                            if (root.has_value() && plausiblePointer(*root)) {
                                const auto location = read<Vector3>(memory, *root + Offsets::SceneComponentWorldLocation);
                                if (location.has_value() && plausibleWorldLocation(*location)) {
                                    snapshot.hasLocalPosition = true;
                                    snapshot.localX = location->x;
                                    snapshot.localY = location->y;
                                    snapshot.localZ = location->z;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return snapshot;
}

GroundItemSnapshot findGroundItems(ProcessMemory& memory, std::uint64_t imageBase, const ActorSnapshot& snapshot) {
    return groundItemTargets(memory, imageBase, snapshot);
}

std::optional<std::uint64_t> currentVehicle(ProcessMemory& memory, const ActorSnapshot& snapshot) {
    if (!plausiblePointer(snapshot.localPawn)) return std::nullopt;
    const auto vehicle = read<std::uint64_t>(memory, snapshot.localPawn + Offsets::PlayerPawnCurrentVehicle);
    if (!vehicle.has_value()) return std::nullopt;
    if (*vehicle != 0 && !plausiblePointer(*vehicle)) return std::nullopt;
    return *vehicle;
}

std::string_view weaponCategoryName(WeaponCategory category) {
    switch (category) {
        case WeaponCategory::Unknown: return "unknown";
        case WeaponCategory::Pistol: return "pistol";
        case WeaponCategory::Shotgun: return "shotgun";
        case WeaponCategory::Rifle: return "rifle";
        case WeaponCategory::Smg: return "smg";
        case WeaponCategory::Sniper: return "sniper";
        case WeaponCategory::Launcher: return "launcher";
        case WeaponCategory::Bow: return "bow";
        case WeaponCategory::Minigun: return "minigun";
        case WeaponCategory::Melee: return "melee";
        case WeaponCategory::Utility: return "utility";
        case WeaponCategory::Unarmed: return "unarmed";
        case WeaponCategory::Count: break;
    }
    return "unknown";
}

std::optional<WeaponSnapshot> currentWeapon(ProcessMemory& memory, const ActorSnapshot& snapshot) {
    if (!plausiblePointer(snapshot.localPawn)) return std::nullopt;
    const auto weapon = read<std::uint64_t>(memory, snapshot.localPawn + Offsets::PawnCurrentWeapon);
    if (!weapon.has_value()) return std::nullopt;
    const std::uint64_t weaponActor = *weapon;
    if (weaponActor == 0) return WeaponSnapshot{0, 0, {}, WeaponCategory::Unarmed};
    if (!plausiblePointer(weaponActor)) return std::nullopt;
    const auto definitionRead = read<std::uint64_t>(memory, weaponActor + Offsets::WeaponData);
    const std::uint64_t definition = definitionRead.value_or(0);
    std::string name;
    if (plausiblePointer(definition)) {
        const auto resolvedName = readItemName(memory, definition);
        if (resolvedName.has_value()) name = *resolvedName;
    }
    const auto nameCategory = weaponCategoryFromName(name);
    return WeaponSnapshot{weaponActor, plausiblePointer(definition) ? definition : 0, std::move(name), nameCategory.value_or(WeaponCategory::Unknown)};
}

std::optional<double> cameraHorizontalFov(ProcessMemory& memory, const ActorSnapshot& snapshot) {
    const auto camera = readCamera(memory, snapshot);
    if (!camera.has_value() || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) return std::nullopt;
    return camera->fov;
}

std::optional<AimResult> aimAtNearestPawn(ProcessMemory& memory, const ActorSnapshot& snapshot, double smoothing, double headAimRangeMeters, std::uint16_t aimFovDegrees, bool activationDown, bool ignoreTeams, bool writeMemory, bool forceHead, bool ignoreDowned) {
    static bool wasAiming = false;
    static bool activationWasDown = false;
    static std::uint64_t previousController = 0;
    static std::uint64_t lockedTarget = 0;
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        wasAiming = false;
        activationWasDown = false;
        previousController = 0;
        lockedTarget = 0;
        cachedEpoch = sessionEpoch;
    }
    const std::uint64_t currentController = snapshot.localController;

    const auto clearAimState = [&memory, &currentController]() {
        bool cleared = true;
        if (wasAiming && plausiblePointer(currentController)) cleared = write(memory, currentController + Offsets::PlayerControllerRotationInput, Rotator{});
        if (wasAiming && plausiblePointer(previousController) && previousController != currentController) cleared = write(memory, previousController + Offsets::PlayerControllerRotationInput, Rotator{}) && cleared;
        wasAiming = false;
        previousController = 0;
        return cleared;
    };

    if (!activationDown) {
        activationWasDown = false;
        lockedTarget = 0;
        if (!wasAiming) return AimResult{false, true, snapshot.localPawn, 0, snapshot.localTeam, 0xFF, -1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        const bool cleared = clearAimState();
        return AimResult{false, cleared, snapshot.localPawn, 0, snapshot.localTeam, 0xFF, -1, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    }

    if (!plausiblePointer(currentController) || !plausiblePointer(snapshot.localPawn)) return std::nullopt;

    const auto camera = readCamera(memory, snapshot);
    if (!camera.has_value() || !Winshipping::Math::isFinite(snapshot.worldSeconds)) return std::nullopt;
    const Vector3& cameraLocation = camera->location;
    const Rotator& cameraRotation = camera->rotation;
    const std::uint8_t localTeam = snapshot.localTeam;
    if (ignoreDowned && lockedTarget != 0) {
        const std::uint64_t targetToCheck = lockedTarget;
        const auto locked = std::find_if(snapshot.positions.begin(), snapshot.positions.end(), [targetToCheck](const ActorPosition& candidate) { return candidate.actor == targetToCheck; });
        if (locked != snapshot.positions.end() && locked->downed) lockedTarget = 0;
    }

    const ActorPosition* bestTarget = nullptr;
    Rotator bestDesired{};
    int bestTargetBone = -1;
    double bestTargetDistance = 0.0;
    double bestDistanceSquared = std::numeric_limits<double>::max();
    for (const ActorPosition& candidate : snapshot.positions) {
        if (candidate.actor == snapshot.localPawn) continue;
        if (!ignoreTeams && localTeam != 0xFF && candidate.team != 0xFF && candidate.team == localTeam) continue;
        if (ignoreDowned && candidate.downed) continue;
        if (!isVisible(candidate, snapshot.worldSeconds)) continue;
        if (activationDown && activationWasDown && lockedTarget != 0 && candidate.actor != lockedTarget) continue;

        const double targetDistance = std::hypot(std::hypot(candidate.x - cameraLocation.x, candidate.y - cameraLocation.y), candidate.z - cameraLocation.z);
        if (!Winshipping::Math::isFinite(targetDistance)) continue;
        const auto targetBone = Winshipping::Aim::requestedTarget(targetDistance, headAimRangeMeters, forceHead);
        const auto targetPosition = actorBoneWorldPosition(memory, candidate, targetBone);
        if (!targetPosition.has_value()) continue;
        const auto desired = lookAt(cameraLocation, targetPosition->position);
        if (!desired.has_value()) continue;
        const double angularDistance = Winshipping::Aim::angularDistanceDegrees(cameraRotation.pitch, cameraRotation.yaw, desired->pitch, desired->yaw);
        if (!Winshipping::Math::isFinite(angularDistance)) continue;
        const double distanceSquared = angularDistance * angularDistance;
        if (activationDown && lockedTarget == 0 && !Winshipping::Aim::withinFov(angularDistance, aimFovDegrees)) continue;
        if (distanceSquared >= bestDistanceSquared) continue;
        bestDistanceSquared = distanceSquared;
        bestTarget = &candidate;
        bestDesired = *desired;
        bestTargetBone = targetPosition->index;
        bestTargetDistance = targetDistance;
    }

    if (bestTarget == nullptr) {
        const bool cleared = clearAimState();
        lockedTarget = 0;
        if (activationDown) activationWasDown = true;
        return AimResult{activationDown, cleared, snapshot.localPawn, 0, localTeam, 0xFF, -1, 0.0, 0.0, cameraRotation.pitch, cameraRotation.yaw, 0.0, 0.0, 0.0, 0.0};
    }

    if (!activationWasDown || lockedTarget == 0) lockedTarget = bestTarget->actor;
    activationWasDown = true;

    const double pitchDelta = normalizedAngle(bestDesired.pitch - cameraRotation.pitch);
    const double yawDelta = normalizedAngle(bestDesired.yaw - cameraRotation.yaw);
    const Rotator rotationInput{pitchDelta / smoothing, yawDelta / smoothing, 0.0};
    if (!writeMemory) {
        if (wasAiming) clearAimState();
        return AimResult{true, false, snapshot.localPawn, bestTarget->actor, localTeam, bestTarget->team, bestTargetBone, bestTargetDistance / 100.0, std::sqrt(bestDistanceSquared), cameraRotation.pitch, cameraRotation.yaw, bestDesired.pitch, bestDesired.yaw, rotationInput.pitch, rotationInput.yaw};
    }
    if (wasAiming && previousController != currentController && plausiblePointer(previousController)) write(memory, previousController + Offsets::PlayerControllerRotationInput, Rotator{});
    const bool wrote = write(memory, currentController + Offsets::PlayerControllerRotationInput, rotationInput);
    previousController = currentController;
    wasAiming = true;
    return AimResult{true, wrote, snapshot.localPawn, bestTarget->actor, localTeam, bestTarget->team, bestTargetBone, bestTargetDistance / 100.0, std::sqrt(bestDistanceSquared), cameraRotation.pitch, cameraRotation.yaw, bestDesired.pitch, bestDesired.yaw, rotationInput.pitch, rotationInput.yaw};
}

void probeLlamas(ProcessMemory& memory, const ActorSnapshot& snapshot, std::ostream& output) {
    llamaTargets(memory, snapshot, &output);
}

std::vector<LlamaPosition> llamaPositions(ProcessMemory& memory, const ActorSnapshot& snapshot) {
    return llamaTargets(memory, snapshot);
}

std::vector<LlamaMarker> projectLlamaMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<LlamaPosition>& llamas, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    std::vector<LlamaMarker> markers;
    if (!screenWidth || !screenHeight || llamas.empty()) return markers;
    const auto camera = readCamera(memory, snapshot);
    if (!camera.has_value() || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) return markers;
    markers.reserve(llamas.size());
    for (const LlamaPosition& llama : llamas) {
        const auto projected = worldToScreen(Vector3{llama.x, llama.y, llama.z}, *camera, screenWidth, screenHeight);
        if (!projected.has_value()) continue;
        if (projected->first < -28.0 || projected->first > screenWidth + 28.0 || projected->second < 0.0 || projected->second > screenHeight + 65.0) continue;
        markers.push_back(LlamaMarker{llama.actor, static_cast<int>(std::lround(projected->first)), static_cast<int>(std::lround(projected->second))});
    }
    return markers;
}

std::vector<ItemMarker> projectItemMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const GroundItemSnapshot& items, double maxDistanceMeters, bool includeAmmo, std::optional<ItemRarity> minimumRarity, bool excludeSelectedRarityWeapons, std::uint16_t screenWidth, std::uint16_t screenHeight, const std::vector<std::string>& itemBlacklist, const std::vector<std::string>& itemKeywords, bool keywordTracers, const Winshipping::Items::InventoryFilter* inventoryFilter) {
    std::vector<ItemMarker> markers;
    if (!screenWidth || !screenHeight || items.positions.empty()) return markers;
    const auto camera = readCamera(memory, snapshot);
    if (!camera.has_value() || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) return markers;
    const auto blacklistKeys = Winshipping::Items::blacklistKeys(itemBlacklist);
    for (const GroundItemPosition& item : items.positions) {
        if (Winshipping::Items::blacklisted(blacklistKeys, item.name)) continue;
        if (!Winshipping::Items::shouldDisplayPickup(item.name, includeAmmo)) continue;
        if (!Winshipping::Items::meetsLootRarityFilter(item.rarity, minimumRarity, excludeSelectedRarityWeapons, item.isWeapon)) continue;
        if (inventoryFilter && !inventoryFilter->shouldShow(item.name, item.rarity)) continue;
        const Vector3 world{item.x, item.y, item.z};
        const double dx = world.x - camera->location.x;
        const double dy = world.y - camera->location.y;
        const double dz = world.z - camera->location.z;
        const double distance = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0;
        if (!Winshipping::Math::isFinite(distance)) continue;
        const bool keywordMatched = Winshipping::Items::itemMatchesKeyword(itemKeywords, item.name);
        if (!Winshipping::Items::itemVisibleAtDistance(distance, maxDistanceMeters, keywordMatched)) continue;
        const auto screen = worldToScreen(world, *camera, screenWidth, screenHeight);
        const bool iconVisible = screen && screen->first >= 25.0 && screen->first <= screenWidth - 25.0 && screen->second >= 55.0 && screen->second <= screenHeight - 25.0;
        if (iconVisible) {
            markers.push_back(ItemMarker{item.name, item.rarity, distance, static_cast<int>(std::lround(screen->first)), static_cast<int>(std::lround(screen->second)), item.actor, keywordMatched, false});
            continue;
        }
        if (!keywordMatched || !keywordTracers) continue;
        const CameraRelativePoint relative = cameraRelativePoint(world, *camera);
        const auto edge = Winshipping::Items::itemTracerEdge(relative.horizontal, relative.vertical, screenWidth, screenHeight);
        if (!edge) continue;
        markers.push_back(ItemMarker{item.name, item.rarity, distance, edge->first, edge->second, item.actor, true, true});
    }
    std::sort(markers.begin(), markers.end(), [](const ItemMarker& left, const ItemMarker& right) { return left.keywordMatched != right.keywordMatched ? left.keywordMatched : left.distanceMeters < right.distanceMeters; });
    const auto ordinary = std::find_if(markers.begin(), markers.end(), [](const ItemMarker& marker) { return !marker.keywordMatched; });
    if (markers.end() - ordinary > 128) markers.erase(ordinary + 128, markers.end());
    std::stable_partition(markers.begin(), markers.end(), [](const ItemMarker& marker) { return !marker.keywordMatched; });
    return markers;
}

std::vector<WorldObjectMarker> projectWorldObjectMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<WorldObjectPosition>& objects, bool vendingEnabled, std::optional<ItemRarity> vendingMinimumRarity, double vendingMaxDistanceMeters, bool closestVehicleEnabled, const Winshipping::World::VehicleTypeMask& vehicleTypesEnabled, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    std::vector<WorldObjectMarker> markers;
    if (!screenWidth || !screenHeight || objects.empty()) return markers;
    const auto camera = readCamera(memory, snapshot);
    if (!camera || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) return markers;
    const auto selected = Winshipping::World::select(objects, camera->location.x, camera->location.y, camera->location.z, vendingEnabled, vendingMinimumRarity, vendingMaxDistanceMeters, closestVehicleEnabled, vehicleTypesEnabled);
    for (const auto& entry : selected) {
        const WorldObjectPosition& object = *entry.object;
        const Vector3 world{object.x, object.y, object.z};
        const auto screen = worldToScreen(world, *camera, screenWidth, screenHeight);
        if (!screen || screen->first < 20.0 || screen->first > screenWidth - 20.0 || screen->second < 30.0 || screen->second > screenHeight - 20.0) continue;
        markers.push_back({object.actor, object.kind, object.rarity, entry.distanceMeters, static_cast<int>(std::lround(screen->first)), static_cast<int>(std::lround(screen->second)), object.vehicleType});
    }
    return markers;
}

std::vector<PlayerBoxTarget> playerBoxTargets(ProcessMemory& memory,
                                               const ActorSnapshot& snapshot,
                                               const std::vector<PlayerBoxTarget>& previousTargets,
                                               bool ignoreTeams) {
    std::vector<PlayerBoxTarget> targets;
    targets.reserve(std::max(snapshot.positions.size(), previousTargets.size()));
    std::unordered_map<std::uint64_t, const PlayerBoxTarget*> previousByActor;
    previousByActor.reserve(previousTargets.size());
    for (const PlayerBoxTarget& previous : previousTargets)
        previousByActor.emplace(previous.actor, &previous);
    std::unordered_set<std::uint64_t> emittedActors;
    std::unordered_set<std::uint64_t> blockedActors;
    emittedActors.reserve(previousTargets.size() + snapshot.positions.size());
    blockedActors.reserve(snapshot.positions.size());

    const auto retainPrevious = [&](const PlayerBoxTarget& previous) {
        if (previous.missedRebuilds >= Config::BoxTargetGraceRebuilds) return;
        PlayerBoxTarget retained = previous;
        ++retained.missedRebuilds;
        targets.push_back(retained);
        emittedActors.insert(retained.actor);
    };

    for (const ActorPosition& candidate : snapshot.positions) {
        if (candidate.actor == snapshot.localPawn ||
            (!ignoreTeams && snapshot.localTeam != 0xFF &&
             candidate.team != 0xFF && candidate.team == snapshot.localTeam)) {
            blockedActors.insert(candidate.actor);
            continue;
        }
        const auto previousIterator = previousByActor.find(candidate.actor);
        const PlayerBoxTarget* previous = previousIterator != previousByActor.end()
            ? previousIterator->second : nullptr;
        const bool matchingIdentity = previous != nullptr &&
            previous->root == candidate.root && previous->mesh == candidate.mesh;
        if (!plausiblePointer(candidate.root) || !plausiblePointer(candidate.mesh)) {
            if (matchingIdentity) retainPrevious(*previous);
            else blockedActors.insert(candidate.actor);
            continue;
        }
        if (matchingIdentity) {
            PlayerBoxTarget refreshed = *previous;
            refreshed.visible = isVisible(candidate, snapshot.worldSeconds);
            refreshed.downed = candidate.downed;
            refreshed.missedRebuilds = 0;
            targets.push_back(refreshed);
            emittedActors.insert(candidate.actor);
            continue;
        }
        const auto rootWorld = read<Vector3>(memory, candidate.root + Offsets::SceneComponentWorldLocation);
        if (!rootWorld.has_value() || !plausibleWorldLocation(*rootWorld)) {
            blockedActors.insert(candidate.actor);
            continue;
        }
        targets.push_back(PlayerBoxTarget{candidate.actor, candidate.root, candidate.mesh, rootWorld->x, rootWorld->y, rootWorld->z, isVisible(candidate, snapshot.worldSeconds), candidate.downed, 0});
        emittedActors.insert(candidate.actor);
    }

    for (const PlayerBoxTarget& previous : previousTargets) {
        if (emittedActors.find(previous.actor) != emittedActors.end() ||
            blockedActors.find(previous.actor) != blockedActors.end())
            continue;
        retainPrevious(previous);
    }
    return targets;
}

bool refreshPlayerBoxTargets(ProcessMemory& memory,
                             std::vector<PlayerBoxTarget>& targets,
                             double worldSeconds) {
    struct TargetUpdate {
        Vector3 location{invalidWorldLocation()};
        Transform meshWorld{};
        float lastRenderTime{std::numeric_limits<float>::lowest()};
    };
    struct MotionSample {
        Vector3 root{};
        Vector3 mesh{};
        bool initialized{};
    };
    static std::unordered_map<std::uint64_t, MotionSample> previousMotion;
    static auto diagnosticStart = std::chrono::steady_clock::now();
    static std::uint64_t diagnosticPolls = 0;
    static std::uint64_t diagnosticRootChanges = 0;
    static std::uint64_t diagnosticMeshChanges = 0;
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        previousMotion.clear();
        diagnosticStart = std::chrono::steady_clock::now();
        diagnosticPolls = 0;
        diagnosticRootChanges = 0;
        diagnosticMeshChanges = 0;
        cachedEpoch = sessionEpoch;
    }
    const bool diagnoseMotion = std::getenv("WINSHIPPING_BOX_DEBUG_MOTION") != nullptr;
    std::vector<TargetUpdate> updates(targets.size());
    std::vector<ReadRequest> reads;
    reads.reserve(targets.size() * (diagnoseMotion ? 3 : 2));
    for (std::size_t index = 0; index < targets.size(); ++index) {
        if (plausiblePointer(targets[index].root)) addRead(reads, targets[index].root + Offsets::SceneComponentWorldLocation, updates[index].location);
        if (diagnoseMotion && plausiblePointer(targets[index].mesh)) addRead(reads, targets[index].mesh + Offsets::SkeletalMeshComponentToWorld, updates[index].meshWorld);
        if (plausiblePointer(targets[index].mesh)) addRead(reads, targets[index].mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen, updates[index].lastRenderTime);
    }
    const bool readsSucceeded = runReads(memory, reads);
    if (!readsSucceeded) {
        for (std::size_t index = 0; index < targets.size(); ++index) {
            if (plausiblePointer(targets[index].root)) {
                const auto location = read<Vector3>(memory, targets[index].root + Offsets::SceneComponentWorldLocation);
                updates[index].location = location.value_or(invalidWorldLocation());
            }
            if (diagnoseMotion && plausiblePointer(targets[index].mesh)) {
                const auto meshWorld = read<Transform>(memory, targets[index].mesh + Offsets::SkeletalMeshComponentToWorld);
                updates[index].meshWorld = meshWorld.value_or(Transform{});
            }
            if (plausiblePointer(targets[index].mesh)) {
                const auto lastRenderTime = read<float>(memory, targets[index].mesh + Offsets::PrimitiveComponentLastRenderTimeOnScreen);
                updates[index].lastRenderTime = lastRenderTime.value_or(std::numeric_limits<float>::lowest());
            }
        }
    }
    for (std::size_t index = 0; index < targets.size(); ++index) {
        const TargetUpdate& update = updates[index];
        const bool validRoot = plausibleWorldLocation(update.location);
        const bool validMesh = diagnoseMotion && plausibleTransform(update.meshWorld);
        targets[index].anchorValid = validRoot;
        if (diagnoseMotion && (validRoot || validMesh)) {
            MotionSample& previous = previousMotion[targets[index].actor];
            if (previous.initialized) {
                if (validRoot && std::hypot(
                        std::hypot(update.location.x - previous.root.x,
                                   update.location.y - previous.root.y),
                        update.location.z - previous.root.z) > 0.001)
                    ++diagnosticRootChanges;
                if (validMesh && std::hypot(
                        std::hypot(update.meshWorld.translation.x - previous.mesh.x,
                                   update.meshWorld.translation.y - previous.mesh.y),
                        update.meshWorld.translation.z - previous.mesh.z) > 0.001)
                    ++diagnosticMeshChanges;
            }
            if (validRoot) previous.root = update.location;
            if (validMesh) previous.mesh = update.meshWorld.translation;
            previous.initialized = true;
        }
        if (validRoot) {
            targets[index].rootX = update.location.x;
            targets[index].rootY = update.location.y;
            targets[index].rootZ = update.location.z;
        }
        targets[index].visible = Winshipping::Math::isFinite(update.lastRenderTime) &&
            Winshipping::Math::isFinite(worldSeconds) &&
            worldSeconds - static_cast<double>(update.lastRenderTime) <= 0.06;
    }
    if (diagnoseMotion) {
        ++diagnosticPolls;
        const auto now = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(
            now - diagnosticStart).count();
        if (seconds >= 1.0) {
            std::cerr << "box motion samples: seconds=" << seconds
                      << " polls=" << diagnosticPolls
                      << " root_changes=" << diagnosticRootChanges
                      << " mesh_changes=" << diagnosticMeshChanges << '\n';
            diagnosticStart = now;
            diagnosticPolls = 0;
            diagnosticRootChanges = 0;
            diagnosticMeshChanges = 0;
        }
    }
    return readsSucceeded;
}

std::string_view boxProjectionFailureName(BoxProjectionFailure failure) {
    switch (failure) {
        case BoxProjectionFailure::None: return "none";
        case BoxProjectionFailure::AnchorUnavailable: return "anchor-unavailable";
        case BoxProjectionFailure::CameraUnavailable: return "camera-unavailable";
        case BoxProjectionFailure::BehindCamera: return "behind-camera";
        case BoxProjectionFailure::InvalidProjection: return "invalid-projection";
        case BoxProjectionFailure::InvalidExtent: return "invalid-extent";
        case BoxProjectionFailure::Offscreen: return "offscreen";
    }
    return "unknown";
}

std::vector<PlayerBox> projectPlayerBoxes(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<PlayerBoxTarget>& targets, std::uint16_t screenWidth, std::uint16_t screenHeight, BoxProjectionDebug* debug) {
    struct SmoothedExtent {
        double halfWidth;
        double halfHeight;
        std::chrono::steady_clock::time_point updated;
    };
    static std::unordered_map<std::uint64_t, SmoothedExtent> smoothedExtents;
    static std::uint64_t cachedEpoch = 0;
    if (cachedEpoch != sessionEpoch) {
        smoothedExtents.clear();
        cachedEpoch = sessionEpoch;
    }
    constexpr double capsuleHalfHeight = 90.0;
    constexpr double capsuleRadius = 42.0;
    constexpr double smoothingTimeSeconds = 0.020;

    std::vector<PlayerBox> boxes;
    const auto camera = readCamera(memory, snapshot);
    if (debug != nullptr) {
        debug->cameraValid = camera.has_value() && Winshipping::Math::isFinite(camera->fov) && camera->fov >= 20.0 && camera->fov <= 170.0;
        debug->targetCount = targets.size();
        debug->projectedCount = 0;
        debug->players.clear();
        debug->players.reserve(targets.size());
        if (camera.has_value()) {
            debug->cameraX = camera->location.x;
            debug->cameraY = camera->location.y;
            debug->cameraZ = camera->location.z;
            debug->cameraPitch = camera->rotation.pitch;
            debug->cameraYaw = camera->rotation.yaw;
            debug->cameraFov = camera->fov;
        }
    }
    if (!camera.has_value() || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) {
        if (debug != nullptr) {
            for (const PlayerBoxTarget& candidate : targets) {
                debug->players.push_back(PlayerBoxDebug{
                    candidate.actor, candidate.root, candidate.mesh,
                    candidate.rootX, candidate.rootY, candidate.rootZ, 0.0,
                    candidate.visible, false,
                    BoxProjectionFailure::CameraUnavailable, {}});
            }
        }
        return boxes;
    }
    const auto now = std::chrono::steady_clock::now();
    std::unordered_set<std::uint64_t> seenActors;
    boxes.reserve(targets.size());
    seenActors.reserve(targets.size());
    for (const PlayerBoxTarget& candidate : targets) {
        PlayerBoxDebug playerDebug{
            candidate.actor, candidate.root, candidate.mesh,
            candidate.rootX, candidate.rootY, candidate.rootZ,
            std::numeric_limits<double>::max(), candidate.visible,
            false, BoxProjectionFailure::None, {}};
        if (!candidate.anchorValid) {
            playerDebug.failure = BoxProjectionFailure::AnchorUnavailable;
            if (debug != nullptr) debug->players.push_back(playerDebug);
            continue;
        }
        double rawLeft = std::numeric_limits<double>::max();
        double rawTop = std::numeric_limits<double>::max();
        double rawRight = -std::numeric_limits<double>::max();
        double rawBottom = -std::numeric_limits<double>::max();
        bool projected = true;
        bool behindCamera = false;
        for (const double zOffset : {-capsuleHalfHeight, capsuleHalfHeight}) {
            for (const double xOffset : {-capsuleRadius, capsuleRadius}) {
                for (const double yOffset : {-capsuleRadius, capsuleRadius}) {
                    std::optional<double> depth;
                    const auto point = worldToScreen(Vector3{candidate.rootX + xOffset, candidate.rootY + yOffset, candidate.rootZ + zOffset}, *camera, screenWidth, screenHeight, &depth);
                    if (depth.has_value() && Winshipping::Math::isFinite(*depth)) playerDebug.minimumDepth = std::min(playerDebug.minimumDepth, *depth);
                    if (!point.has_value()) {
                        if (depth.has_value() && Winshipping::Math::isFinite(*depth) && *depth <= 1.0) behindCamera = true;
                        projected = false;
                        break;
                    }
                    rawLeft = std::min(rawLeft, point->first);
                    rawTop = std::min(rawTop, point->second);
                    rawRight = std::max(rawRight, point->first);
                    rawBottom = std::max(rawBottom, point->second);
                }
                if (!projected) break;
            }
            if (!projected) break;
        }
        if (!projected) {
            playerDebug.failure = behindCamera
                ? BoxProjectionFailure::BehindCamera
                : BoxProjectionFailure::InvalidProjection;
            if (debug != nullptr) debug->players.push_back(playerDebug);
            continue;
        }

        const double centerX = (rawLeft + rawRight) * 0.5;
        const double centerY = (rawTop + rawBottom) * 0.5;
        const double rawHalfWidth = (rawRight - rawLeft) * 0.5;
        const double rawHalfHeight = (rawBottom - rawTop) * 0.5;
        if (!Winshipping::Math::isFinite(rawHalfWidth) || !Winshipping::Math::isFinite(rawHalfHeight) ||
            rawHalfWidth < 2.0 || rawHalfHeight < 4.0 ||
            rawHalfHeight > static_cast<double>(screenHeight)) {
            playerDebug.failure = BoxProjectionFailure::InvalidExtent;
            if (debug != nullptr) debug->players.push_back(playerDebug);
            continue;
        }

        seenActors.insert(candidate.actor);
        auto [extentIterator, inserted] = smoothedExtents.try_emplace(
            candidate.actor, SmoothedExtent{rawHalfWidth, rawHalfHeight, now});
        SmoothedExtent& extent = extentIterator->second;
        if (!inserted) {
            const double elapsed = std::chrono::duration<double>(now - extent.updated).count();
            const double alpha = std::clamp(
                1.0 - std::exp(-elapsed / smoothingTimeSeconds), 0.05, 1.0);
            extent.halfWidth += (rawHalfWidth - extent.halfWidth) * alpha;
            extent.halfHeight += (rawHalfHeight - extent.halfHeight) * alpha;
            extent.updated = now;
        }
        const double left = centerX - extent.halfWidth;
        const double top = centerY - extent.halfHeight;
        const double right = centerX + extent.halfWidth;
        const double bottom = centerY + extent.halfHeight;
        if (right <= 0.0 || bottom <= 0.0 || left >= screenWidth || top >= screenHeight) {
            playerDebug.failure = BoxProjectionFailure::Offscreen;
            if (debug != nullptr) debug->players.push_back(playerDebug);
            continue;
        }
        const double clippedLeft = std::clamp(left, 0.0, static_cast<double>(screenWidth - 1));
        const double clippedTop = std::clamp(top, 0.0, static_cast<double>(screenHeight - 1));
        const double clippedRight = std::clamp(right, clippedLeft + 1.0, static_cast<double>(screenWidth));
        const double clippedBottom = std::clamp(bottom, clippedTop + 1.0, static_cast<double>(screenHeight));
        const PlayerBox box{candidate.actor, static_cast<std::uint16_t>(std::lround(clippedLeft)), static_cast<std::uint16_t>(std::lround(clippedTop)), static_cast<std::uint16_t>(std::max(1.0, std::round(clippedRight - clippedLeft))), static_cast<std::uint16_t>(std::max(1.0, std::round(clippedBottom - clippedTop))), candidate.visible, candidate.downed};
        boxes.push_back(box);
        if (debug != nullptr) {
            playerDebug.projected = true;
            playerDebug.box = box;
            debug->players.push_back(playerDebug);
            ++debug->projectedCount;
        }
    }
    for (auto iterator = smoothedExtents.begin(); iterator != smoothedExtents.end();) {
        if (seenActors.find(iterator->first) == seenActors.end())
            iterator = smoothedExtents.erase(iterator);
        else
            ++iterator;
    }
    return boxes;
}

bool clearAimOffsets(ProcessMemory& memory, std::uint64_t world) {
    const auto gameInstance = read<std::uint64_t>(memory, world + Offsets::WorldOwningGameInstance);
    if (!gameInstance.has_value() || !plausiblePointer(*gameInstance)) return false;
    const auto localPlayers = read<RemoteArray>(memory, *gameInstance + Offsets::GameInstanceLocalPlayers);
    if (!localPlayers.has_value() || localPlayers->count < 1 || !plausiblePointer(localPlayers->data)) return false;
    const auto localPlayer = read<std::uint64_t>(memory, localPlayers->data);
    if (!localPlayer.has_value() || !plausiblePointer(*localPlayer)) return false;
    const auto controller = read<std::uint64_t>(memory, *localPlayer + Offsets::LocalPlayerPlayerController);
    if (!controller.has_value() || !plausiblePointer(*controller)) return false;
    return write(memory, *controller + Offsets::PlayerControllerRotationInput, Rotator{});
}

std::vector<BoneSnapshot> probeBones(ProcessMemory& memory, const ActorSnapshot& snapshot) {
    constexpr std::array<std::uint64_t, 2> arrayOffsets{Offsets::SkeletalMeshBoneArray, Offsets::SkeletalMeshBoneArrayCache};
    std::vector<BoneSnapshot> snapshots;
    for (const ActorPosition& actor : snapshot.positions) {
        const auto mesh = read<std::uint64_t>(memory, actor.actor + Offsets::PlayerPawnMesh);
        if (!mesh.has_value() || !plausiblePointer(*mesh)) continue;
        const auto componentToWorld = read<Transform>(memory, *mesh + Offsets::SkeletalMeshComponentToWorld);
        if (!componentToWorld.has_value() || !plausibleTransform(*componentToWorld)) continue;

        std::uint64_t previousArray = 0;
        for (std::size_t slot = 0; slot < arrayOffsets.size(); ++slot) {
            const auto pose = read<RemoteArray>(memory, *mesh + arrayOffsets[slot]);
            if (!pose.has_value() || pose->data == previousArray) continue;
            const auto profile = meshBoneProfile(memory, *mesh, *pose);
            if (!profile.has_value()) continue;
            std::array<int, 17> sampleIndices{};
            std::copy(profile->joints.begin(), profile->joints.end(), sampleIndices.begin() + 1);
            const auto source = slot == 0 ? BoneArraySource::Primary : BoneArraySource::Cache;
            BoneSnapshot boneSnapshot{actor.actor, *mesh, pose->data, source, pose->count, actor.x, actor.y, actor.z, {}};
            for (const int index : sampleIndices) {
                if (index < 0 || index >= pose->count) continue;
                const auto position = boneWorldPosition(memory, pose->data, index, *componentToWorld);
                if (!position.has_value()) continue;
                const double distance = std::hypot(std::hypot(position->x - actor.x, position->y - actor.y), position->z - actor.z);
                if (!Winshipping::Math::isFinite(distance) || distance > 1000.0) continue;
                boneSnapshot.positions.push_back(BonePosition{index, position->x, position->y, position->z});
            }
            const auto verified = read<RemoteArray>(memory, *mesh + arrayOffsets[slot]);
            if (!verified.has_value() || !samePoseArray(*pose, *verified)) continue;
            previousArray = pose->data;
            if (!boneSnapshot.positions.empty()) snapshots.push_back(std::move(boneSnapshot));
        }
    }
    return snapshots;
}

std::vector<PlayerSkeleton> playerSkeletons(ProcessMemory& memory, const std::vector<PlayerBoxTarget>& targets) {
    constexpr std::array<std::uint64_t, 2> arrayOffsets{Offsets::SkeletalMeshBoneArray, Offsets::SkeletalMeshBoneArrayCache};
    std::vector<PlayerSkeleton> skeletons;
    skeletons.reserve(targets.size());
    for (const PlayerBoxTarget& target : targets) {
        if (!target.anchorValid || !plausiblePointer(target.actor) || !plausiblePointer(target.mesh)) continue;
        const auto mesh = read<std::uint64_t>(memory, target.actor + Offsets::PlayerPawnMesh);
        if (!mesh.has_value() || *mesh != target.mesh) continue;
        const auto component = read<Transform>(memory, target.mesh + Offsets::SkeletalMeshComponentToWorld);
        if (!component.has_value() || !plausibleTransform(*component)) continue;
        for (const std::uint64_t offset : arrayOffsets) {
            const auto header = read<RemoteArray>(memory, target.mesh + offset);
            if (!header.has_value()) continue;
            const auto profile = meshBoneProfile(memory, target.mesh, *header);
            if (!profile.has_value()) continue;
            const auto& indices = profile->joints;
            if (std::any_of(indices.begin(), indices.end(), [&header](int index) { return index < 0 || index >= header->count; })) continue;
            std::array<Transform, 16> transforms{};
            std::vector<ReadRequest> reads;
            reads.reserve(indices.size());
            for (std::size_t index = 0; index < indices.size(); ++index) addRead(reads, header->data + static_cast<std::uint64_t>(indices[index]) * sizeof(Transform), transforms[index]);
            if (!runReads(memory, reads)) continue;
            const auto verified = read<RemoteArray>(memory, target.mesh + offset);
            if (!verified.has_value() || !samePoseArray(*header, *verified)) continue;
            const auto verifiedComponent = read<Transform>(memory, target.mesh + Offsets::SkeletalMeshComponentToWorld);
            if (!verifiedComponent.has_value() || !plausibleTransform(*verifiedComponent)) continue;
            const double componentMotion = std::hypot(std::hypot(component->translation.x - verifiedComponent->translation.x, component->translation.y - verifiedComponent->translation.y), component->translation.z - verifiedComponent->translation.z);
            const double rotationDot = std::abs(component->rotation.x * verifiedComponent->rotation.x + component->rotation.y * verifiedComponent->rotation.y + component->rotation.z * verifiedComponent->rotation.z + component->rotation.w * verifiedComponent->rotation.w);
            if (!Winshipping::Math::isFinite(componentMotion) || componentMotion > 10.0 || !Winshipping::Math::isFinite(rotationDot) || rotationDot < 0.95) continue;
            PlayerSkeleton skeleton{};
            skeleton.actor = target.actor;
            skeleton.mesh = target.mesh;
            skeleton.visible = target.visible;
            skeleton.downed = target.downed;
            bool valid = true;
            for (std::size_t index = 0; index < indices.size(); ++index) {
                const Transform& bone = transforms[index];
                if (!plausibleTransform(bone)) {
                    valid = false;
                    break;
                }
                const Vector3 scaled{bone.translation.x * component->scale.x, bone.translation.y * component->scale.y, bone.translation.z * component->scale.z};
                const Vector3 rotated = rotateVector(component->rotation, scaled);
                const Vector3 world{rotated.x + component->translation.x, rotated.y + component->translation.y, rotated.z + component->translation.z};
                const double fromRoot = std::hypot(std::hypot(world.x - target.rootX, world.y - target.rootY), world.z - target.rootZ);
                if (!Winshipping::Math::isFinite(fromRoot) || fromRoot > 350.0) {
                    valid = false;
                    break;
                }
                skeleton.joints[index] = BonePosition{indices[index], world.x, world.y, world.z};
            }
            if (!valid || skeleton.joints[3].z < skeleton.joints[0].z + 35.0 || skeleton.joints[3].z > skeleton.joints[0].z + 250.0) continue;
            skeletons.push_back(std::move(skeleton));
            break;
        }
    }
    return skeletons;
}

std::vector<SkeletonLine> projectPlayerSkeletons(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<PlayerSkeleton>& skeletons, std::uint16_t screenWidth, std::uint16_t screenHeight) {
    constexpr std::array<std::pair<std::size_t, std::size_t>, 15> links{{{0, 1}, {1, 2}, {2, 3}, {2, 4}, {4, 5}, {5, 6}, {2, 7}, {7, 8}, {8, 9}, {0, 10}, {10, 11}, {11, 12}, {0, 13}, {13, 14}, {14, 15}}};
    std::vector<SkeletonLine> lines;
    const auto camera = readCamera(memory, snapshot);
    if (!camera.has_value() || !Winshipping::Math::isFinite(camera->fov) || camera->fov < 20.0 || camera->fov > 170.0) return lines;
    lines.reserve(skeletons.size() * links.size());
    for (const PlayerSkeleton& skeleton : skeletons) {
        std::array<std::optional<std::pair<double, double>>, 16> projected{};
        for (std::size_t index = 0; index < skeleton.joints.size(); ++index) {
            const BonePosition& joint = skeleton.joints[index];
            projected[index] = worldToScreen(Vector3{joint.x, joint.y, joint.z}, *camera, screenWidth, screenHeight);
        }
        for (const auto& [start, end] : links) {
            if (!projected[start].has_value() || !projected[end].has_value()) continue;
            const BonePosition& first = skeleton.joints[start];
            const BonePosition& second = skeleton.joints[end];
            const double length = std::hypot(std::hypot(first.x - second.x, first.y - second.y), first.z - second.z);
            if (!Winshipping::Math::isFinite(length) || length < 0.5 || length > 140.0) continue;
            const auto& firstScreen = *projected[start];
            const auto& secondScreen = *projected[end];
            const double limitX = static_cast<double>(screenWidth) * 3.0;
            const double limitY = static_cast<double>(screenHeight) * 3.0;
            if (std::abs(firstScreen.first) > limitX || std::abs(secondScreen.first) > limitX || std::abs(firstScreen.second) > limitY || std::abs(secondScreen.second) > limitY) continue;
            lines.push_back(SkeletonLine{static_cast<int>(std::lround(firstScreen.first)), static_cast<int>(std::lround(firstScreen.second)), static_cast<int>(std::lround(secondScreen.first)), static_cast<int>(std::lround(secondScreen.second)), skeleton.visible, skeleton.downed});
        }
    }
    return lines;
}

}
