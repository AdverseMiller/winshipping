#pragma once

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Agent {

inline constexpr std::uint16_t ControlPort = 35680;
inline constexpr std::uint32_t WireMagic = 0x57534147;
#ifndef WINSHIPPING_WIRE_VERSION
#define WINSHIPPING_WIRE_VERSION 8
#endif
static_assert(WINSHIPPING_WIRE_VERSION == 6 || WINSHIPPING_WIRE_VERSION == 7 || WINSHIPPING_WIRE_VERSION == 8);
inline constexpr std::uint16_t WireVersion = WINSHIPPING_WIRE_VERSION;

enum class CallId : std::uint16_t { Ping = 1, Status = 3, InvokeReflected = 8, MacStatus = 9, PublishLatest = 10, ClearLatest = 11, PublishLatestBatch = 12, PublishOnceBatch = 13 };
enum class CallStatus : std::int32_t { Ok = 0, Flying = 1, Unsupported = -1, Invalid = -2, WrongBuild = -3, NoWorld = -4, NoCannon = -5, NoChest = -6, WaitingForGameThread = -7, CallFailed = -8, Disconnected = -9, AgentUpdateRequired = -10, PlayerNearby = -11, PlayerDataUnavailable = -12, WaitingForDelay = -13, InvalidController = -14, InvalidTarget = -15, InvalidGuard = -16, PhysicsUnavailable = -17, FlightStalled = -18, TeleportRejected = -19 };
enum class MacHookState : std::uint32_t { Unavailable = 0, Discovering = 1, Partial = 2, Active = 3, Failed = 4 };

struct Command {
    std::uint32_t magic{WireMagic};
    std::uint16_t version{WireVersion};
    CallId call{};
    std::uint64_t sequence{};
    std::uint64_t imageBase{};
    std::uint64_t world{};
    std::uint64_t argument{};
};

struct Reply {
    std::uint32_t magic{WireMagic};
    std::uint16_t version{WireVersion};
    CallId call{};
    std::uint64_t sequence{};
    CallStatus status{CallStatus::Disconnected};
    std::uint32_t reserved{};
    std::uint64_t executions{};
    std::uint64_t lastMicroseconds{};
};

struct MacStatus {
    std::uint32_t abiVersion{2};
    MacHookState state{MacHookState::Unavailable};
    std::uint32_t installedMask{};
    std::int32_t lastError{};
    std::uint8_t realAddress[6]{};
    std::uint8_t replacementAddress[6]{};
    std::uint8_t realValid{};
    std::uint8_t replacementValid{};
    std::uint16_t observed{};
    std::uint64_t calls{};
    std::uint64_t replacements{};
    std::uint64_t ebootCalls{};
    std::uint64_t ebootReplacements{};
    std::uint64_t eosCalls{};
    std::uint64_t eosReplacements{};
};

static_assert(sizeof(Command) == 40);
static_assert(sizeof(Reply) == 40);
static_assert(sizeof(MacStatus) == 80);

inline constexpr std::size_t MaximumReflectedParameters = 512;

struct ReflectedCall {
    std::uint64_t imageBase{};
    std::uint64_t world{};
    std::uint64_t controller{};
    std::uint64_t pawn{};
    std::uint64_t target{};
    std::uint64_t guardObject{};
    std::uint64_t guardClass{};
    std::uint32_t guardDistanceCentimeters{};
    std::uint32_t functionIndex{};
    std::uint32_t parameterSize{};
    char owner[96]{};
    char function[128]{};
    std::uint8_t parameters[MaximumReflectedParameters]{};
};

struct ReflectedBatch {
    std::uint32_t count{};
    std::uint32_t reserved{};
    ReflectedCall calls[2]{};
};

bool validReflectedCall(const ReflectedCall& call);
bool validReflectedBatch(const ReflectedBatch& batch);

bool validCommand(const Command& command, std::uint64_t previousSequence);
bool validReply(const Command& command, const Reply& reply);

}
