#include "platform/ps4/display/ingame/NativeOneShotRelroInstall.hpp"

#include "platform/ps4/memory/NativeKernelRead.hpp"

#include <orbis/libkernel.h>
#include <unistd.h>

#include <cstdint>

namespace Winshipping::Ps4::Ingame {
namespace {

constexpr std::uint64_t MaximumUserAddress = 1ull << 48;
static_assert(sizeof(void*) == sizeof(std::uint64_t));
static_assert(ORBIS_KERNEL_PROT_CPU_READ == 1 && ORBIS_KERNEL_PROT_CPU_WRITE == 2);
static_assert(__atomic_always_lock_free(sizeof(std::uint64_t), nullptr));

struct Context {
    NativeRelroSystemOps system{};
    NativeOneShotRelroReport report{};
};

bool validAddress(std::uint64_t address, std::size_t bytes) { return address >= 0x10000u && address < MaximumUserAddress && bytes && bytes <= MaximumUserAddress - address; }

bool read(void* raw, std::uint64_t address, void* destination, std::size_t bytes) {
    auto& context = *static_cast<Context*>(raw);
    if (!destination || !validAddress(address, bytes) || bytes > 65536u) return false;
    ++context.report.readCalls;
    context.report.lastReadStatus = context.system.read(context.system.context, address, destination, bytes);
    return context.report.lastReadStatus == 0;
}

bool query(void* raw, std::uint64_t address, ImportRegion& output) {
    auto& context = *static_cast<Context*>(raw);
    if (!validAddress(address, 1u)) return false;
    void* begin{};
    void* end{};
    std::int32_t protection{-1};
    ++context.report.queryCalls;
    context.report.lastQueryStatus = context.system.query(context.system.context, reinterpret_cast<void*>(address), &begin, &end, &protection);
    const std::uint64_t first = reinterpret_cast<std::uint64_t>(begin);
    const std::uint64_t last = reinterpret_cast<std::uint64_t>(end);
    if (context.report.lastQueryStatus != 0 || first < 0x10000u || first > address || last <= address || last > MaximumUserAddress || protection < 0) return false;
    output = {first, last, static_cast<std::uint32_t>(protection)};
    return true;
}

bool protect(void* raw, std::uint64_t page, std::size_t bytes, std::uint32_t protection) {
    auto& context = *static_cast<Context*>(raw);
    const std::uint32_t readOnly = ORBIS_KERNEL_PROT_CPU_READ;
    const std::uint32_t readWrite = ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE;
    if (context.report.pageSize <= 0 || bytes != static_cast<std::size_t>(context.report.pageSize) || (page & (bytes - 1u)) || !validAddress(page, bytes) || (protection != readOnly && protection != readWrite)) return false;
    ++context.report.protectCalls;
    context.report.lastProtectStatus = context.system.protect(context.system.context, reinterpret_cast<const void*>(page), bytes, static_cast<std::int32_t>(protection));
    return context.report.lastProtectStatus == 0;
}

bool compareExchange(void* raw, std::uint64_t slot, std::uint64_t expected, std::uint64_t replacement) {
    auto& context = *static_cast<Context*>(raw);
    if ((slot & 7u) || !validAddress(slot, sizeof(std::uint64_t)) || !validAddress(expected, 1u) || !validAddress(replacement, 1u)) return false;
    ++context.report.compareExchangeCalls;
    return context.system.compareExchange(context.system.context, slot, expected, replacement);
}

std::int32_t nativePageSize(void*) { return getpagesize(); }
std::int32_t nativeRead(void*, std::uint64_t address, void* destination, std::size_t bytes) { return readCurrentProcessSafely(address, destination, bytes); }
std::int32_t nativeQuery(void*, void* address, void** begin, void** end, std::int32_t* protection) { return sceKernelQueryMemoryProtection(address, begin, end, protection); }
std::int32_t nativeProtect(void*, const void* address, std::size_t bytes, std::int32_t protection) { return sceKernelMprotect(address, bytes, protection); }

bool nativeCompareExchange(void*, std::uint64_t slot, std::uint64_t expected, std::uint64_t replacement) {
    if ((slot & 7u) || !validAddress(slot, sizeof(std::uint64_t))) return false;
    return __atomic_compare_exchange_n(reinterpret_cast<std::uint64_t*>(slot), &expected, replacement, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

}

NativeOneShotRelroReport installOneShotRelroThroughSystemOps(const PassiveImportSnapshot& snapshot, NativeRelroSystemOps ops) {
    Context context{};
    if (!ops.pageSize || !ops.read || !ops.query || !ops.protect || !ops.compareExchange) return context.report;
    context.system = ops;
    context.report.pageSize = ops.pageSize(ops.context);
    if (context.report.pageSize <= 0) return context.report;
    context.report.transaction = installOneShotRelro(snapshot, static_cast<std::uint64_t>(context.report.pageSize), {&context, read, query, protect, compareExchange});
    return context.report;
}

NativeOneShotRelroReport installNativeOneShotRelro(const PassiveImportSnapshot& snapshot) { return installOneShotRelroThroughSystemOps(snapshot, {nullptr, nativePageSize, nativeRead, nativeQuery, nativeProtect, nativeCompareExchange}); }

}
