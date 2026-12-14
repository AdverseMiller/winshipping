#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace Winshipping::Ps4::Ingame {

// OpenOrbis' current module-info ABI is 424 bytes. The pinned v0.5.4 SDK
// declares the export without parameters, so this local type keeps the
// on-console call typed without changing the installed SDK.
struct KernelModuleSegmentInfoAbi {
    void* address{};
    std::uint32_t size{};
    std::int32_t prot{};
};

struct KernelModuleInfoExAbi {
    std::size_t size{};
    char name[256]{};
    std::int32_t id{};
    std::uint32_t tls_index{};
    void* tls_init_addr{};
    std::uint32_t tls_init_size{};
    std::uint32_t tls_size{};
    std::uint32_t tls_offset{};
    std::uint32_t tls_align{};
    void* init_proc_addr{};
    void* fini_proc_addr{};
    std::uint64_t reserved1{};
    std::uint64_t reserved2{};
    void* eh_frame_hdr_addr{};
    void* eh_frame_addr{};
    std::uint32_t eh_frame_hdr_size{};
    std::uint32_t eh_frame_size{};
    KernelModuleSegmentInfoAbi segmentInfo[4]{};
    std::uint32_t segmentCount{};
    std::uint32_t ref_count{};
};

static_assert(sizeof(void*) == 8u);
static_assert(sizeof(KernelModuleSegmentInfoAbi) == 16u);
static_assert(sizeof(KernelModuleInfoExAbi) == 424u);
static_assert(offsetof(KernelModuleInfoExAbi, id) == 264u);
static_assert(offsetof(KernelModuleInfoExAbi, segmentInfo) == 352u);
static_assert(offsetof(KernelModuleInfoExAbi, segmentCount) == 416u);
static_assert(offsetof(KernelModuleInfoExAbi, ref_count) == 420u);
static_assert(std::is_standard_layout_v<KernelModuleInfoExAbi>);

}

// OpenOrbis v0.5.4 has a conflicting untyped declaration for this symbol.
extern "C" std::int32_t winshippingKernelGetModuleInfoFromAddr(void* address, std::uint32_t flags, Winshipping::Ps4::Ingame::KernelModuleInfoExAbi* info) __asm__("sceKernelGetModuleInfoFromAddr");
