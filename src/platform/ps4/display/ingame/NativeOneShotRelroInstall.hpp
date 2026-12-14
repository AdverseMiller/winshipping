#pragma once

#include "platform/ps4/display/ingame/OneShotRelroInstall.hpp"

#include <cstddef>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct NativeRelroSystemOps {
    void* context{};
    std::int32_t (*pageSize)(void*){};
    std::int32_t (*read)(void*, std::uint64_t, void*, std::size_t){};
    std::int32_t (*query)(void*, void*, void**, void**, std::int32_t*){};
    std::int32_t (*protect)(void*, const void*, std::size_t, std::int32_t){};
    bool (*compareExchange)(void*, std::uint64_t, std::uint64_t, std::uint64_t){};
};

struct NativeOneShotRelroReport {
    OneShotRelroResult transaction{};
    std::int32_t pageSize{};
    std::int32_t lastReadStatus{};
    std::int32_t lastQueryStatus{};
    std::int32_t lastProtectStatus{};
    std::uint32_t readCalls{};
    std::uint32_t queryCalls{};
    std::uint32_t protectCalls{};
    std::uint32_t compareExchangeCalls{};
};

// The injected form exercises the native syscall boundary in host fixtures.
// Neither form serializes VM-map changes or proves the target permits a RELRO write.
// A result with callbackMayBeReferenced requires retaining the PRX until exit.
NativeOneShotRelroReport installOneShotRelroThroughSystemOps(const PassiveImportSnapshot& snapshot, NativeRelroSystemOps ops);
NativeOneShotRelroReport installNativeOneShotRelro(const PassiveImportSnapshot& snapshot);

}
