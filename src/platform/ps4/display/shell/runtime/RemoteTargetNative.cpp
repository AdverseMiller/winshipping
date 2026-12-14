#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"

#include <cstdint>

#if !defined(__ORBIS__) && !defined(__PS4__)
#error RemoteTargetNative is only for PS4 builds
#endif

namespace Winshipping::Ps4::Shell {
namespace {

constexpr long ProcessListSyscall = 257;
constexpr long ProcessCommandSyscall = 259;
constexpr std::uintptr_t ProcessMapsCommand = 4;
constexpr std::uintptr_t ProcessInfoCommand = 8;

struct MapArguments {
    RemoteMapEntry* maps;
    std::uint64_t count;
} __attribute__((packed));

static_assert(sizeof(RemoteProcessEntry) == 36);
static_assert(sizeof(RemoteProcessInfo) == 188);
static_assert(sizeof(RemoteMapEntry) == 58);
static_assert(sizeof(MapArguments) == 16);

long ps4Syscall2(long number, std::uintptr_t first, std::uintptr_t second) {
    long result;
    unsigned char carry;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(first), "+S"(second) : "a"(number) : "rcx", "rdx", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

long ps4Syscall3(long number, std::uintptr_t first, std::uintptr_t second, std::uintptr_t third) {
    long result;
    unsigned char carry;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(carry), "+D"(first), "+S"(second), "+d"(third) : "a"(number) : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
    return carry ? -1 : result;
}

bool nativeList(void*, RemoteProcessEntry* entries, std::size_t capacity, std::size_t& count) {
    if (!entries || !capacity) return false;
    std::uint64_t available{};
    if (ps4Syscall2(ProcessListSyscall, 0, reinterpret_cast<std::uintptr_t>(&available)) != 0 || available == 0 || available > capacity) return false;
    std::uint64_t requested = available;
    if (ps4Syscall2(ProcessListSyscall, reinterpret_cast<std::uintptr_t>(entries), reinterpret_cast<std::uintptr_t>(&requested)) != 0 || requested != available) return false;
    count = static_cast<std::size_t>(available);
    return true;
}

bool nativeInfo(void*, std::int32_t pid, RemoteProcessInfo& info) {
    if (pid <= 0) return false;
    return ps4Syscall3(ProcessCommandSyscall, static_cast<std::uintptr_t>(pid), ProcessInfoCommand, reinterpret_cast<std::uintptr_t>(&info)) == 0;
}

bool nativeMaps(void*, std::int32_t pid, RemoteMapEntry* entries, std::size_t count) {
    if (pid <= 0 || !entries || !count || count > 32) return false;
    MapArguments args{entries, static_cast<std::uint64_t>(count)};
    return ps4Syscall3(ProcessCommandSyscall, static_cast<std::uintptr_t>(pid), ProcessMapsCommand, reinterpret_cast<std::uintptr_t>(&args)) == 0;
}

}

RemoteTargetOps nativeRemoteTargetOps() {
    return RemoteTargetOps{nullptr, nativeList, nativeInfo, nativeMaps, readPs4debugProcess};
}

}
