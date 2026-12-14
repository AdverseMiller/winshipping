#include "platform/ps4/memory/Ps4debugProcessMemory.hpp"

#include <limits>

#if !defined(__ORBIS__) && !defined(__PS4__)
#error NativePs4debugRead is only for PS4 builds
#endif

namespace Winshipping::Ps4 {

namespace {

constexpr long Ps4debugProcessReadSyscall = 258;
static_assert(sizeof(void*) == 8);

}

std::int32_t readPs4debugProcess(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    if (pid <= 0 || !destination || !length || length > Ps4debugProcessMemory::MaximumReadBytes || address < 0x10000 || address > std::numeric_limits<std::uint64_t>::max() - length) return -1;
    long result;
    unsigned char failed;
    std::uintptr_t targetPid = static_cast<std::uintptr_t>(pid);
    std::uintptr_t targetAddress = static_cast<std::uintptr_t>(address);
    std::uintptr_t output = reinterpret_cast<std::uintptr_t>(destination);
    register std::uintptr_t requestedLength __asm__("r10") = length;
    register std::uintptr_t readOnly __asm__("r8") = 0;
    __asm__ volatile("syscall; setc %1" : "=a"(result), "=q"(failed), "+D"(targetPid), "+S"(targetAddress), "+d"(output), "+r"(requestedLength), "+r"(readOnly) : "a"(Ps4debugProcessReadSyscall) : "rcx", "r9", "r11", "memory", "cc");
    return failed || result != 0 ? -1 : 0;
}

}
