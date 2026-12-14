#pragma once

#include "world/VehicleTypes.hpp"

#include "memory/ProcessMemory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Winshipping::Items { class InventoryFilter; }

namespace Unreal {
void resetSessionCaches();

struct ActorPosition {
    std::uint64_t actor;
    std::uint64_t playerState;
    std::uint64_t root;
    std::uint64_t mesh;
    std::uint8_t team;
    float lastRenderTime;
    double x;
    double y;
    double z;
    bool downed{};
};

struct ActorSnapshot {
    std::uint64_t world{};
    std::uint64_t gameState{};
    std::uint64_t localController{};
    std::uint64_t localPawn{};
    std::uint64_t cameraLocationPointer{};
    std::uint64_t cameraRotationPointer{};
    std::uint8_t localTeam{0xFF};
    double worldSeconds{};
    std::size_t rawCount{};
    std::size_t filteredBotCount{};
    std::size_t reportedCount{};
    std::size_t missingPawnCount{};
    std::size_t missingRootCount{};
    std::size_t invalidLocationCount{};
    std::size_t readFaultCount{};
    bool hasLocalPosition{};
    double localX{};
    double localY{};
    double localZ{};
    std::vector<ActorPosition> positions;
};

struct AimResult {
    bool activationDown;
    bool inputApplied;
    std::uint64_t localPawn;
    std::uint64_t target;
    std::uint8_t localTeam;
    std::uint8_t targetTeam;
    int targetBone;
    double targetDistanceMeters;
    double angularDistance;
    double cameraPitch;
    double cameraYaw;
    double desiredPitch;
    double desiredYaw;
    double outputPitch;
    double outputYaw;
};

struct PlayerBox {
    std::uint64_t actor;
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t width;
    std::uint16_t height;
    bool visible;
    bool downed{};
};

struct PlayerBoxTarget {
    std::uint64_t actor;
    std::uint64_t root;
    std::uint64_t mesh;
    double rootX;
    double rootY;
    double rootZ;
    bool visible;
    bool downed{};
    std::uint8_t missedRebuilds;
    bool anchorValid{true};
};

enum class BoxProjectionFailure : std::uint8_t {
    None,
    AnchorUnavailable,
    CameraUnavailable,
    BehindCamera,
    InvalidProjection,
    InvalidExtent,
    Offscreen
};

struct PlayerBoxDebug {
    std::uint64_t actor{};
    std::uint64_t root{};
    std::uint64_t mesh{};
    double rootX{};
    double rootY{};
    double rootZ{};
    double minimumDepth{};
    bool visible{};
    bool projected{};
    BoxProjectionFailure failure{BoxProjectionFailure::None};
    PlayerBox box{};
};

struct BoxProjectionDebug {
    bool cameraValid{};
    double cameraX{};
    double cameraY{};
    double cameraZ{};
    double cameraPitch{};
    double cameraYaw{};
    double cameraFov{};
    std::size_t targetCount{};
    std::size_t projectedCount{};
    std::vector<PlayerBoxDebug> players;
};

enum class ItemRarity : std::uint8_t {
    Common,
    Uncommon,
    Rare,
    Epic,
    Legendary,
    Mythic,
    Transcendent,
    Unattainable
};

struct GroundItemPosition {
    std::uint64_t actor;
    std::uint64_t definition;
    std::string name;
    std::optional<ItemRarity> rarity;
    double x;
    double y;
    double z;
    bool isWeapon{};
};

struct GroundItemSnapshot {
    std::size_t scannedActors;
    std::size_t pendingActors;
    std::vector<GroundItemPosition> positions;
    bool pickupClassVerified{};
    bool weaponClassVerified{};
};

struct ItemMarker {
    std::string name;
    std::optional<ItemRarity> rarity;
    double distanceMeters{};
    int x{};
    int y{};
    std::uint64_t actor{};
    bool keywordMatched{};
    bool offscreen{};
};

struct LlamaPosition {
    std::uint64_t actor{};
    double x{};
    double y{};
    double z{};
};

struct LlamaMarker {
    std::uint64_t actor{};
    int x{};
    int y{};
};

enum class WorldObjectKind : std::uint8_t { VendingMachine, Vehicle };

struct WorldObjectPosition {
    std::uint64_t actor{};
    WorldObjectKind kind{};
    std::optional<ItemRarity> rarity;
    double x{};
    double y{};
    double z{};
    bool occupied{};
    Winshipping::World::VehicleType vehicleType{Winshipping::World::VehicleType::Other};
};

struct WorldObjectMarker {
    std::uint64_t actor{};
    WorldObjectKind kind{};
    std::optional<ItemRarity> rarity;
    double distanceMeters{};
    int x{};
    int y{};
    Winshipping::World::VehicleType vehicleType{Winshipping::World::VehicleType::Other};
};

enum class WeaponCategory : std::uint8_t {
    Unknown,
    Pistol,
    Shotgun,
    Rifle,
    Smg,
    Sniper,
    Launcher,
    Bow,
    Minigun,
    Melee,
    Utility,
    Unarmed,
    Count
};

struct WeaponSnapshot {
    std::uint64_t actor;
    std::uint64_t definition;
    std::string name;
    WeaponCategory category;
};

enum class BoneArraySource {
    Primary,
    Cache
};

struct BonePosition {
    int index;
    double x;
    double y;
    double z;
};

struct PlayerSkeleton {
    std::uint64_t actor{};
    std::uint64_t mesh{};
    bool visible{};
    bool downed{};
    std::array<BonePosition, 16> joints{};
};

struct SkeletonLine {
    int x1{};
    int y1{};
    int x2{};
    int y2{};
    bool visible{};
    bool downed{};
};

struct BoneSnapshot {
    std::uint64_t actor;
    std::uint64_t mesh;
    std::uint64_t boneArray;
    BoneArraySource source;
    std::int32_t reportedCount;
    double actorX;
    double actorY;
    double actorZ;
    std::vector<BonePosition> positions;
};

bool probeGameWorld(ProcessMemory& memory, std::uint64_t imageBase);
std::optional<ActorSnapshot> actorPositions(ProcessMemory& memory, std::uint64_t imageBase, bool excludeBots = false);
std::optional<double> cameraHorizontalFov(ProcessMemory& memory, const ActorSnapshot& snapshot);
std::optional<AimResult> aimAtNearestPawn(ProcessMemory& memory, const ActorSnapshot& snapshot, double smoothing, double headAimRangeMeters, std::uint16_t aimFovDegrees, bool activationDown, bool ignoreTeams = false, bool writeMemory = true, bool forceHead = false, bool ignoreDowned = false);
void probeLlamas(ProcessMemory& memory, const ActorSnapshot& snapshot, std::ostream& output);
std::vector<LlamaPosition> llamaPositions(ProcessMemory& memory, const ActorSnapshot& snapshot);
std::vector<LlamaMarker> projectLlamaMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<LlamaPosition>& llamas, std::uint16_t screenWidth, std::uint16_t screenHeight);
GroundItemSnapshot findGroundItems(ProcessMemory& memory, std::uint64_t imageBase, const ActorSnapshot& snapshot);
std::optional<std::string> itemDefinitionName(ProcessMemory& memory, std::uint64_t definition);
std::vector<ItemMarker> projectItemMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const GroundItemSnapshot& items, double maxDistanceMeters, bool includeAmmo, std::optional<ItemRarity> minimumRarity, bool excludeSelectedRarityWeapons, std::uint16_t screenWidth, std::uint16_t screenHeight, const std::vector<std::string>& itemBlacklist = {}, const std::vector<std::string>& itemKeywords = {}, bool keywordTracers = false, const Winshipping::Items::InventoryFilter* inventoryFilter = nullptr);
std::vector<WorldObjectMarker> projectWorldObjectMarkers(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<WorldObjectPosition>& objects, bool vendingEnabled, std::optional<ItemRarity> vendingMinimumRarity, double vendingMaxDistanceMeters, bool closestVehicleEnabled, const Winshipping::World::VehicleTypeMask& vehicleTypesEnabled, std::uint16_t screenWidth, std::uint16_t screenHeight);
std::optional<std::uint64_t> currentVehicle(ProcessMemory& memory, const ActorSnapshot& snapshot);
std::optional<WeaponSnapshot> currentWeapon(ProcessMemory& memory, const ActorSnapshot& snapshot);
std::string_view weaponCategoryName(WeaponCategory category);
std::vector<PlayerBoxTarget> playerBoxTargets(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<PlayerBoxTarget>& previousTargets, bool ignoreTeams = false);
bool refreshPlayerBoxTargets(ProcessMemory& memory, std::vector<PlayerBoxTarget>& targets, double worldSeconds);
std::vector<PlayerBox> projectPlayerBoxes(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<PlayerBoxTarget>& targets, std::uint16_t screenWidth, std::uint16_t screenHeight, BoxProjectionDebug* debug = nullptr);
std::vector<PlayerSkeleton> playerSkeletons(ProcessMemory& memory, const std::vector<PlayerBoxTarget>& targets);
std::vector<SkeletonLine> projectPlayerSkeletons(ProcessMemory& memory, const ActorSnapshot& snapshot, const std::vector<PlayerSkeleton>& skeletons, std::uint16_t screenWidth, std::uint16_t screenHeight);
std::string_view boxProjectionFailureName(BoxProjectionFailure failure);
bool clearAimOffsets(ProcessMemory& memory, std::uint64_t world);
std::vector<BoneSnapshot> probeBones(ProcessMemory& memory, const ActorSnapshot& snapshot);

}
