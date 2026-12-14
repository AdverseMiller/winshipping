#pragma once

#include <cstdint>

namespace Offsets {

// target build 43.11 CL-60803671: GEngine is reached by repeated live-image references.
inline constexpr bool Complete = true;
inline constexpr std::uint64_t GEngine = 0x1C14F058;
inline constexpr std::uint64_t NamePoolTableRva = 0x1BFFC250;
inline constexpr std::uint64_t BuildingContainerClassRva = 0x18EDCD50;
inline constexpr std::uint64_t PickupClassRva = 0x194AB8B0;
inline constexpr std::uint64_t PickupEffectClassRva = 0x194ABBF0;
inline constexpr std::uint64_t WorldItemDefinitionClassRva = 0x194B6760;
inline constexpr std::uint64_t WeaponItemDefinitionClassRva = 0x1990FB40;
inline constexpr std::uint16_t NameLengthXor = 0x246;
inline constexpr unsigned NameLengthShift = 6;
inline constexpr std::uint64_t GameViewport = 0xB70;
inline constexpr std::uint64_t ViewportWorld = 0x78;

inline constexpr std::uint64_t WorldGameState = 0x1D0;
inline constexpr std::uint64_t WorldOwningGameInstance = 0x248;
inline constexpr std::uint64_t WorldCameraLocationPointer = 0x170;
inline constexpr std::uint64_t WorldCameraRotationPointer = 0x180;
inline constexpr std::uint64_t WorldSeconds = 0x7B8;
inline constexpr std::uint64_t PlayerControllerCameraLodFactor = 0x37C;
inline constexpr std::uint64_t WorldLevels = 0x1E8;
inline constexpr std::uint64_t EncodedCameraRotationA = 0x0;
inline constexpr std::uint64_t EncodedCameraRotationB = 0x20;
inline constexpr std::uint64_t EncodedCameraRotationC = 0x1D0;
inline constexpr std::uint64_t GameStatePlayerArray = 0x290;
inline constexpr std::uint64_t GameStateMapInfo = 0x2138;
inline constexpr std::uint64_t MapInfoLlamaClass = 0x3D8;
inline constexpr std::uint64_t GameInstanceLocalPlayers = 0x38;
inline constexpr std::uint64_t LocalPlayerPlayerController = 0x30;
inline constexpr std::uint64_t PlayerControllerAcknowledgedPawn = 0x320;
inline constexpr std::uint64_t PlayerControllerCameraManager = 0x330;
inline constexpr std::uint64_t ControllerControlRotation = 0x2F0;
inline constexpr std::uint64_t PlayerControllerNetConnection = 0x4B0;
inline constexpr std::uint64_t PlayerControllerRotationInput = 0x4B8;
inline constexpr std::uint64_t PlayerControllerPlayerAimOffset = 0x23A0;
inline constexpr std::uint64_t PlayerControllerWeaponRecoilOffset = 0x23B8;
inline constexpr std::uint64_t PlayerControllerWeaponOffsetCorrection = 0x23D0;
inline constexpr std::uint64_t PlayerCameraManagerDefaultFov = 0x28C;
inline constexpr std::uint64_t PlayerCameraManagerCameraCache = 0x15A0;
inline constexpr std::uint64_t CameraCachePov = 0x10;
inline constexpr std::uint64_t MinimalViewLocation = 0x0;
inline constexpr std::uint64_t MinimalViewRotation = 0x18;
inline constexpr std::uint64_t MinimalViewFov = 0x30;
inline constexpr std::uint64_t PlayerStatePawnPrivate = 0x2F0;
inline constexpr std::uint64_t PlayerStateBotFlags = 0x282;
inline constexpr std::uint8_t PlayerStateBotMask = 1U << 3;
inline constexpr std::uint64_t PlayerStateTeamIndex = 0xF81;
inline constexpr std::uint64_t ActorRootComponent = 0x1B0;
inline constexpr std::uint64_t AthenaSupplyDropSpawnOffsetZ = 0xA50;
inline constexpr std::uint64_t LevelActors = 0x208;
inline constexpr std::uint64_t BuildingContainerSearchedFlags = 0xD2A;
inline constexpr std::uint8_t BuildingContainerSearchedMask = 1U << 4;
inline constexpr std::uint64_t BuildingContainerBuriedFlags = 0xD2B;
inline constexpr std::uint8_t BuildingContainerBuriedMask = 1U << 3;
inline constexpr std::uint64_t PickupFlags = 0x294;
inline constexpr std::uint8_t PickupPickedUpMask = 1U << 2;
inline constexpr std::uint64_t PickupPrimaryItemEntry = 0x370;
inline constexpr std::uint64_t ItemEntryItemDefinition = 0x10;
inline constexpr std::uint64_t ItemDefinitionItemName = 0x38;
inline constexpr std::uint64_t ItemDefinitionItemType = 0x98;
inline constexpr std::uint64_t PickupEffectParentPickupActor = 0x298;
inline constexpr std::uint64_t PickupsParentRarityLevel = 0x384;
inline constexpr std::uint64_t TextDataString = 0x20;
inline constexpr std::uint64_t TextDataLength = 0x28;
inline constexpr std::uint64_t TextDataSdkString = 0x28;
inline constexpr std::uint64_t TextDataSdkLength = 0x30;
inline constexpr std::uint64_t ObjectClass = 0x20;
inline constexpr std::uint64_t ObjectName = 0x8;
inline constexpr std::uint64_t ClassDefaultObject = 0xF8;
inline constexpr std::uint64_t StructSuper = 0x50;
inline constexpr std::uint64_t PlayerPawnMesh = 0x2F8;
// AFortPawn::bIsDBNO in the bundled target build 43.00 SDK (0x0892, bit 7).
inline constexpr std::uint64_t PlayerPawnDbnoFlags = 0x892;
inline constexpr std::uint8_t PlayerPawnDbnoMask = 1U << 7;
inline constexpr std::uint64_t PawnCurrentWeapon = 0xA18;
inline constexpr std::uint64_t PlayerPawnCurrentVehicle = 0x2CE0;
inline constexpr std::uint64_t SkinnedMeshSkeletalMesh = 0x5E8;
inline constexpr std::uint64_t SkinnedMeshSkinnedAsset = 0x5F0;
inline constexpr std::uint64_t SkinnedMeshLeaderPoseComponent = 0x5F8;
inline constexpr std::uint64_t SkeletalMeshRawBoneInfo = 0x280;
inline constexpr std::uint64_t SkeletalMeshFinalBoneInfo = 0x2A0;
inline constexpr std::uint64_t SkeletalMeshComponentToWorld = 0x1E0;
// The root scene component uses the same transform layout; its FVector translation begins at +0x20.
inline constexpr std::uint64_t SceneComponentWorldLocation = SkeletalMeshComponentToWorld + 0x20;
inline constexpr std::uint64_t SkeletalMeshBoneArray = 0x660;
inline constexpr std::uint64_t SkeletalMeshBoneArrayCache = 0x670;
inline constexpr std::uint64_t PawnPlayerState = 0x298;
inline constexpr std::uint64_t SceneComponentRelativeLocation = 0x140;
inline constexpr std::uint64_t PrimitiveComponentLastRenderTimeOnScreen = 0x294;
inline constexpr std::uint64_t WeaponData = 0x658;

}
