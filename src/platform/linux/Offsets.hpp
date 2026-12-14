#pragma once

#include <cstdint>

namespace Offsets {

// target build 44.00 CL-61384392 (Windows PE under Wine/Proton).
// Published fields: https://github.com/itsunderscores/Fortnite-Offsets/blob/main/offsets.h
// Name decoding and BuildingContainer were checked in a live 61384392 match; other unverified fields retain their previous values.
inline constexpr bool Complete = false;
inline constexpr std::uint64_t GEngine = 0x1BDD1CC8;
inline constexpr std::uint64_t NamePoolTableRva = 0x1BC84D28;
inline constexpr std::uint64_t BuildingContainerClassRva = 0x18905D00;
// Live pickup actors inherit this native class; name decoding is still unverified.
inline constexpr std::uint64_t PickupClassRva = 0x18EF87E0;
inline constexpr std::uint64_t PickupEffectClassRva = 0x19818C90;
inline constexpr std::uint64_t WorldItemDefinitionClassRva = 0x18F13090;
inline constexpr std::uint64_t WeaponItemDefinitionClassRva = 0x193A5240;
inline constexpr std::uint16_t NameLengthXor = 0x2AD;
inline constexpr unsigned NameLengthShift = 1;
inline constexpr std::uint64_t GameViewport = 0xB70;
inline constexpr std::uint64_t ViewportWorld = 0x78;

inline constexpr std::uint64_t WorldGameState = 0x1D0;
inline constexpr std::uint64_t WorldOwningGameInstance = 0x248;
// Verified against the live GameThread TimerManager on 2026-12-13.
inline constexpr std::uint64_t GameInstanceTimerManager = 0xF0;
inline constexpr std::uint64_t TimerManagerOwningGameInstance = 0xA0;
inline constexpr std::uint64_t WorldCameraLocationPointer = 0x178;
inline constexpr std::uint64_t WorldCameraRotationPointer = 0x188;
inline constexpr std::uint64_t WorldSeconds = 0x198;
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
// Live CL-61384392: the controller inventory actor holds carried item definitions at +0x2B0.
inline constexpr std::uint64_t PlayerControllerWorldInventory = 0x1AE0;
inline constexpr std::uint64_t FortInventoryClassRva = 0x1875DC30;
inline constexpr std::uint64_t FortInventoryItemDefinitions = 0x2B0;
inline constexpr std::uint64_t ItemDefinitionDataList = 0x68;
inline constexpr std::uint64_t PlayerControllerCameraManager = 0x330;
// Live CL-61384392: readable finite rotation while the pawn controls a push cannon; the inherited camera-cache offset is stale.
inline constexpr std::uint64_t ControllerControlRotation = 0x2F0;
inline constexpr std::uint64_t PlayerControllerNetConnection = 0x4B0;
inline constexpr std::uint64_t PlayerControllerRotationInput = 0x4B8;
inline constexpr std::uint64_t PlayerControllerPlayerAimOffset = 0x2410;
inline constexpr std::uint64_t PlayerControllerWeaponRecoilOffset = 0x2428;
inline constexpr std::uint64_t PlayerControllerWeaponOffsetCorrection = 0x2440;
inline constexpr std::uint64_t PlayerCameraManagerDefaultFov = 0x28C;
inline constexpr std::uint64_t PlayerCameraManagerCameraCache = 0x15A0;
inline constexpr std::uint64_t CameraCachePov = 0x10;
inline constexpr std::uint64_t MinimalViewLocation = 0x0;
inline constexpr std::uint64_t MinimalViewRotation = 0x18;
inline constexpr std::uint64_t MinimalViewFov = 0x30;
inline constexpr std::uint64_t PlayerStatePawnPrivate = 0x2F0;
inline constexpr std::uint64_t PlayerStateBotFlags = 0x282;
inline constexpr std::uint8_t PlayerStateBotMask = 1U << 3;
inline constexpr std::uint64_t PlayerStateTeamIndex = 0x1001;
inline constexpr std::uint64_t ActorRootComponent = 0x1B0;
inline constexpr std::uint64_t AthenaSupplyDropSpawnOffsetZ = 0xA50;
// The live CL-61384392 ULevel instances expose their actor array at +0xA0.
inline constexpr std::uint64_t LevelActors = 0xA0;
inline constexpr std::uint64_t BuildingContainerSearchedFlags = 0xD32;
inline constexpr std::uint8_t BuildingContainerSearchedMask = 1U << 4;
inline constexpr std::uint64_t BuildingContainerSearchLootTierGroup = 0xBF0;
inline constexpr std::uint64_t BuildingContainerReplicatedLootTier = 0xC10;
inline constexpr std::uint64_t BuildingContainerChosenRandomUpgrade = 0xC14;
inline constexpr std::uint64_t BuildingContainerBuriedFlags = 0xD33;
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
inline constexpr std::uint64_t ObjectName = 0x18;
inline constexpr std::uint64_t ObjectOuter = 0x10;
inline constexpr std::uint64_t ClassChildren = 0x48;
inline constexpr std::uint64_t UFieldNext = 0x28;
inline constexpr std::uint64_t FunctionPropertyHead = 0x98;
inline constexpr std::uint64_t FunctionEncodedParameterSpan = 0xC0;
inline constexpr std::uint64_t FunctionNativeThunk = 0xE0;
inline constexpr std::uint64_t FieldClass = 0x18;
inline constexpr std::uint64_t FieldNext = 0x20;
inline constexpr std::uint64_t PropertySize = 0x2C;
inline constexpr std::uint64_t PropertyOffset = 0x3C;
inline constexpr std::uint64_t ProcessEventVtableSlot = 0x70;
inline constexpr std::uint64_t BaseProcessEventRva = 0x11A9F8;
inline constexpr std::uint64_t TimerManagerTickRva = 0x45A0DD0;
inline constexpr std::uint64_t TimerManagerTickEndRva = 0x45A1500;
inline constexpr std::uint64_t ExternalCallReturnRva = 0x107E2E;
inline constexpr std::uint64_t ClassDefaultObject = 0x108;
inline constexpr std::uint64_t StructSuper = 0x40;
inline constexpr std::uint64_t PlayerPawnMesh = 0x2F8;
// AFortPawn::bIsDBNO in the published target build 44.00 offset set (0x8A8, bit 0).
inline constexpr std::uint64_t PlayerPawnDbnoFlags = 0x8A8;
inline constexpr std::uint8_t PlayerPawnDbnoMask = 1U << 0;
inline constexpr std::uint64_t PawnCurrentWeapon = 0x9F8;
// Live CL-61384392: nonnull while seated, null after exit; neighboring seat-provider and last-tick pointers match the previous SDK layout.
inline constexpr std::uint64_t PlayerPawnCurrentVehicle = 0x2DB8;
inline constexpr std::uint64_t SkinnedMeshSkeletalMesh = 0x5E8;
inline constexpr std::uint64_t SkinnedMeshSkinnedAsset = 0x5F0;
inline constexpr std::uint64_t SkinnedMeshLeaderPoseComponent = 0x5F8;
inline constexpr std::uint64_t SkeletalMeshRawBoneInfo = 0x280;
inline constexpr std::uint64_t SkeletalMeshFinalBoneInfo = 0x2A0;
inline constexpr std::uint64_t SkeletalMeshComponentToWorld = 0x1E0;
// The root scene component uses the same transform layout; its FVector translation begins at +0x20.
inline constexpr std::uint64_t SceneComponentWorldLocation = SkeletalMeshComponentToWorld + 0x20;
inline constexpr std::uint64_t SceneComponentHiddenFlags = 0x199;
inline constexpr std::uint8_t SceneComponentHiddenMask = 1U << 3;
inline constexpr std::uint64_t SkeletalMeshBoneArray = 0x660;
inline constexpr std::uint64_t SkeletalMeshBoneArrayCache = 0x670;
inline constexpr std::uint64_t PawnPlayerState = 0x298;
inline constexpr std::uint64_t SceneComponentRelativeLocation = 0x138;
inline constexpr std::uint64_t PrimitiveComponentLastRenderTimeOnScreen = 0x32C;
inline constexpr std::uint64_t WeaponData = 0x698;

}
