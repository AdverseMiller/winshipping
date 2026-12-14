#pragma once

#include "platform/ps4/mac/MacModuleMaps.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Agent {

enum class MacInstallPhase { SynchronousEboot, Background };
enum class MacInstallResult { Complete, DiscoveryFailed, EbootFailed, EosFailed };

struct MacInstallPlan {
    bool discoveryReady{};
    bool installEboot{};
    bool installEos{};
};

constexpr MacInstallPlan planMacInstall(MacInstallPhase phase, Mac::MapDiscoveryStatus discovery, std::uint32_t installedMask) {
    const bool ready = discovery == Mac::MapDiscoveryStatus::Ready || discovery == Mac::MapDiscoveryStatus::EosAbsent;
    return {ready, ready && !(installedMask & 1u), ready && phase == MacInstallPhase::Background && discovery == Mac::MapDiscoveryStatus::Ready && !(installedMask & 2u)};
}

template <typename Install> MacInstallResult executeMacInstallPlan(const MacInstallPlan& plan, Install&& install) {
    if (!plan.discoveryReady) return MacInstallResult::DiscoveryFailed;
    if (plan.installEboot && !install(1u)) return MacInstallResult::EbootFailed;
    if (plan.installEos && !install(2u)) return MacInstallResult::EosFailed;
    return MacInstallResult::Complete;
}

constexpr bool preserveEbootOnInstallFailure(MacInstallPhase phase, MacInstallResult failure, bool ebootVerified) {
    return phase == MacInstallPhase::Background && ebootVerified && (failure == MacInstallResult::DiscoveryFailed || failure == MacInstallResult::EosFailed);
}

}
