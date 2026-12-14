#pragma once

#include "platform/ps4/memory/Ps4debugProcessMemory.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Winshipping::Ps4::Shell {

struct RemoteProcessEntry {
    char name[32];
    std::int32_t pid;
} __attribute__((packed));

struct RemoteProcessInfo {
    std::int32_t pid;
    char name[40];
    char path[64];
    char titleId[16];
    char contentId[64];
} __attribute__((packed));

struct RemoteMapEntry {
    char name[32];
    std::uint64_t begin;
    std::uint64_t end;
    std::uint64_t offset;
    std::uint16_t protection;
} __attribute__((packed));

struct RemoteTargetOps {
    void* context{};
    bool (*list)(void*, RemoteProcessEntry*, std::size_t, std::size_t&){};
    bool (*info)(void*, std::int32_t, RemoteProcessInfo&){};
    bool (*maps)(void*, std::int32_t, RemoteMapEntry*, std::size_t){};
    PidReadMemory read{};
};

struct RemoteTarget {
    std::int32_t pid{};
    std::uint64_t imageBase{};
};

enum class RemoteDiscoveryStage : std::int32_t { Unavailable = 1, Listed = 2, Candidate = 3, Identity = 4, Image = 5, Build = 6, Duplicate = 7, Recheck = 8, Ready = 9 };

std::optional<RemoteTarget> discoverRemoteTarget(const RemoteTargetOps& ops, std::string& error, RemoteDiscoveryStage* stage = nullptr);
bool remoteTargetStillCurrent(const RemoteTargetOps& ops, RemoteTarget target, std::string& error);
RemoteTargetOps nativeRemoteTargetOps();

}
