#pragma once

#include <cstdint>
#include <string_view>

namespace Offsets {

// PS4 target build 43.11 CL-60687381, CUSA07022. These members were checked against
// the generated SDK and a live read-only pointer chain on 2026-11-28. Fields not
// listed here remain unvalidated; common scanner compilation must fail closed.
inline constexpr bool Complete = false;
inline constexpr std::uint64_t BuildStringRva = 0xD4C119C;
inline constexpr std::string_view BuildString = "++Fortnite+Release-43.11-CL-60687381";
inline constexpr std::uint64_t GEngine = 0x1533DF48;
inline constexpr std::uint64_t GNames = 0x1525DAC8;
inline constexpr std::uint64_t GObjects = 0x152ADFC0;
inline constexpr std::uint64_t ProcessEvent = 0x00BAEF90;
inline constexpr std::uint32_t ProcessEventIndex = 0x48;
inline constexpr std::uint64_t AthenaControllerProcessEvent = 0x01C8AE0A;
inline constexpr std::uint64_t ObjectClass = 0x10;
inline constexpr std::uint64_t ObjectInternalIndex = 0x0C;
inline constexpr std::uint64_t ObjectName = 0x18;
inline constexpr std::uint64_t ObjectOuter = 0x20;
inline constexpr std::uint64_t StructSuper = 0x40;
inline constexpr std::uint64_t FunctionParameterSpan = 0x58;
inline constexpr std::uint32_t FortPickupName = 0x388B7;
inline constexpr std::uint32_t FortPickupEffectName = 0x152964;
inline constexpr std::uint32_t FortPickupsParentName = 0x1529F7;
inline constexpr std::uint32_t FortAthenaVehicleName = 0x968A3;
inline constexpr std::uint32_t BuildingContainerName = 0x130B99;
inline constexpr std::uint32_t BuildingPropVendingMachineName = 0x133F1F;
inline constexpr std::uint64_t ClassDefaultObject = 0x118;
inline constexpr std::uint64_t GameViewport = 0xB70;
inline constexpr std::uint64_t ViewportWorld = 0x70;
inline constexpr std::uint64_t WorldGameState = 0x1A8;
inline constexpr std::uint64_t WorldOwningGameInstance = 0x220;
inline constexpr std::uint64_t WorldLevels = 0x1C0;
inline constexpr std::uint64_t GameStatePlayerArray = 0x280;
inline constexpr std::uint64_t GameStateMapInfo = 0x2108;
inline constexpr std::uint64_t MapInfoLlamaClass = 0x3C8;
inline constexpr std::uint64_t GameInstanceLocalPlayers = 0x38;
inline constexpr std::uint64_t LocalPlayerPlayerController = 0x30;
inline constexpr std::uint64_t ControllerPlayerState = 0x270;
inline constexpr std::uint64_t PlayerControllerAcknowledgedPawn = 0x310;
inline constexpr std::uint64_t PlayerControllerInteractionComponent = 0x2928;
inline constexpr std::uint64_t PossibleInteractContextInfo = 0x268;
inline constexpr std::uint64_t InteractionResponse = 0x270;
inline constexpr std::uint64_t InteractContextReceivingActor = 0x120;
inline constexpr std::uint64_t InteractContextComponent = 0x130;
inline constexpr std::uint64_t InteractContextOptionalObjectData = 0x178;
inline constexpr std::uint64_t InteractContextAttempted = 0x1A8;
inline constexpr std::uint64_t InteractContextRequiredDuration = 0x1AC;
inline constexpr std::uint64_t PlayerControllerCameraManager = 0x320;
inline constexpr std::uint64_t PlayerCameraManagerCameraCache = 0x1550;
inline constexpr std::uint64_t CameraCachePov = 0x10;
inline constexpr std::uint64_t MinimalViewLocation = 0x0;
inline constexpr std::uint64_t MinimalViewRotation = 0x18;
inline constexpr std::uint64_t MinimalViewFov = 0x30;
inline constexpr std::uint64_t PlayerStatePawnPrivate = 0x2E0;
// SDK candidate only; a failed runtime read leaves bot classification unknown.
inline constexpr std::uint64_t PlayerStateBotFlags = 0x272;
inline constexpr std::uint8_t PlayerStateBotMask = 1U << 3;
inline constexpr std::uint64_t PlayerStateTeamIndex = 0xF51;
inline constexpr std::uint64_t ActorRootComponent = 0x1B0;
inline constexpr std::uint64_t SceneComponentAttachParent = 0xC8;
inline constexpr std::uint64_t SceneComponentRelativeLocation = 0x138;
inline constexpr std::uint64_t SceneComponentRelativeRotation = 0x150;
// 43.11 SDK and live PushCannon_C root confirmed on 2026-12-02.
inline constexpr std::uint64_t PrimitiveComponentBodyInstance = 0x380;
inline constexpr std::uint64_t BodyInstanceAngularDamping = 0xC4;
inline constexpr std::uint64_t BodyInstanceWorldStaticResponse = 0x60;
inline constexpr std::uint64_t SceneComponentRelativeScale = 0x168;
inline constexpr std::uint64_t PlayerPawnMesh = 0x2E8;
inline constexpr std::uint64_t CharacterCapsuleComponent = 0x2F8;
inline constexpr std::uint64_t CapsuleHalfHeight = 0x57C;
inline constexpr std::uint64_t CapsuleRadius = 0x580;
inline constexpr std::uint64_t PlayerPawnDbnoFlags = 0x8A2;
inline constexpr std::uint8_t PlayerPawnDbnoMask = 1U << 7;
inline constexpr std::uint64_t PawnCurrentWeapon = 0x9F0;
inline constexpr std::uint64_t PlayerPawnCurrentVehicle = 0x2CF0;
inline constexpr std::uint64_t SkinnedMeshSkeletalMesh = 0x5D0;
inline constexpr std::uint64_t SkinnedMeshSkinnedAsset = 0x5D8;
inline constexpr std::uint64_t SkinnedMeshLeaderPoseComponent = 0x5E0;
inline constexpr std::uint64_t SkinnedMeshRenderFlags = 0x7C9;
inline constexpr std::uint8_t SkinnedMeshRecentlyRenderedMask = 1U << 1;
inline constexpr std::uint8_t SkinnedMeshUseScreenRenderStateMask = 1U << 5;
// SDK candidates for the read-only mesh-bounds diagnostic; not used by production boxes.
inline constexpr std::uint64_t SkinnedMeshBoundsFlags = 0x7CA;
inline constexpr std::uint8_t SkinnedMeshWorldBoundsValidMask = 1U << 7;
inline constexpr std::uint64_t SkinnedMeshCachedWorldOrLocalBounds = 0x820;
inline constexpr std::uint64_t SkeletalMeshCachedBoneSpaceTransforms = 0x9B8;
inline constexpr std::uint64_t SkeletalMeshCachedComponentSpaceTransforms = 0x9C8;
inline constexpr std::uint64_t LevelActors = 0xA0;
inline constexpr std::uint64_t PickupFlags = 0x284;
inline constexpr std::uint8_t PickupPickedUpMask = 1U << 2;
inline constexpr std::uint64_t PickupPrimaryItemEntry = 0x360;
inline constexpr std::uint64_t ItemEntryItemDefinition = 0x10;
inline constexpr std::uint64_t ItemDefinitionItemName = 0x38;
inline constexpr std::uint64_t ItemDefinitionDataList = 0x68;
inline constexpr std::uint64_t TextDataString = 0x28;
inline constexpr std::uint64_t PickupEffectParentPickupActor = 0x288;
inline constexpr std::uint64_t PickupsParentRarityLevel = 0x374;
inline constexpr std::uint64_t BuildingContainerSearchedFlags = 0xD12;
inline constexpr std::uint8_t BuildingContainerSearchedMask = 1U << 4;
inline constexpr std::uint64_t ActorDamageFlags = 0x5A;
inline constexpr std::uint8_t ActorCanBeDamagedMask = 1U << 2;
inline constexpr std::uint64_t ActorDestroyFlags = 0x5D;
inline constexpr std::uint8_t ActorBeingDestroyedMask = 1U << 1;
inline constexpr std::uint64_t BuildingInvulnerableFlags = 0x43C;
inline constexpr std::uint8_t BuildingInvulnerableMask = 1U << 1;
inline constexpr std::uint64_t BuildingDestructionFlags = 0x43E;
inline constexpr std::uint8_t BuildingDestroyedMask = 1U << 6;
inline constexpr std::uint8_t BuildingIndestructibleMask = 1U;
inline constexpr std::uint64_t BuildingContainerBuriedFlags = 0xD13;
inline constexpr std::uint8_t BuildingContainerBuriedMask = 1U << 3;
inline constexpr std::uint64_t AthenaSupplyDropSpawnOffsetZ = 0xA40;
inline constexpr std::uint64_t AthenaVehicleOccupancyFlags = 0x852;
inline constexpr std::uint8_t AthenaVehicleHasDriverMask = 1U << 6;
inline constexpr std::uint8_t AthenaVehicleHasPassengersMask = 1U << 7;

}
