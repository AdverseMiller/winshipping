#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/WorldProbe.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping::Ps4::Game {

class ExecutableGuardCadence;

struct TargetIdentity {
    std::int32_t pid{};
    std::uint64_t imageBase{};
    WorldProbe world{};
};

struct ExecutableIdentity {
    std::int32_t pid{};
    std::uint64_t imageBase{};
};

std::optional<ExecutableIdentity> guardedExecutable(ProcessMemory& memory, std::string& error);
std::optional<ExecutableIdentity> quickExecutable(std::string& error);
std::optional<ExecutableIdentity> titleExecutable(std::string& error);
std::optional<TargetIdentity> guardedTarget(ProcessMemory& memory, std::string& error);
bool targetStillCurrent(ProcessMemory& memory, const TargetIdentity& target, std::string& error, ExecutableGuardCadence* cadence = nullptr);

}
