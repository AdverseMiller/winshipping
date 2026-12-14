#include "platform/ps4/agent/MacInstallPlan.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

using namespace Winshipping::Ps4::Agent;

int main() {
    std::uint32_t installedMask{};
    std::vector<std::uint32_t> attempted;
    const auto early = planMacInstall(MacInstallPhase::SynchronousEboot, Winshipping::Ps4::Mac::MapDiscoveryStatus::EosAbsent, installedMask);
    assert(early.discoveryReady && early.installEboot && !early.installEos);
    assert(executeMacInstallPlan(early, [&](std::uint32_t bit) { attempted.push_back(bit); installedMask |= bit; return true; }) == MacInstallResult::Complete);
    assert(installedMask == 1u && attempted == std::vector<std::uint32_t>{1u});

    attempted.clear();
    const auto waiting = planMacInstall(MacInstallPhase::Background, Winshipping::Ps4::Mac::MapDiscoveryStatus::EosAbsent, installedMask);
    assert(waiting.discoveryReady && !waiting.installEboot && !waiting.installEos);
    assert(executeMacInstallPlan(waiting, [&](std::uint32_t bit) { attempted.push_back(bit); return true; }) == MacInstallResult::Complete);
    assert(attempted.empty() && installedMask == 1u);

    const auto late = planMacInstall(MacInstallPhase::Background, Winshipping::Ps4::Mac::MapDiscoveryStatus::Ready, installedMask);
    assert(late.discoveryReady && !late.installEboot && late.installEos);
    assert(executeMacInstallPlan(late, [&](std::uint32_t bit) { attempted.push_back(bit); installedMask |= bit; return true; }) == MacInstallResult::Complete);
    assert(installedMask == 3u && attempted == std::vector<std::uint32_t>{2u});

    attempted.clear();
    const auto invalid = planMacInstall(MacInstallPhase::SynchronousEboot, Winshipping::Ps4::Mac::MapDiscoveryStatus::GetterMismatch, 0u);
    assert(!invalid.discoveryReady && !invalid.installEboot && !invalid.installEos);
    assert(executeMacInstallPlan(invalid, [&](std::uint32_t bit) { attempted.push_back(bit); return true; }) == MacInstallResult::DiscoveryFailed);
    assert(attempted.empty());

    const auto failedEboot = planMacInstall(MacInstallPhase::SynchronousEboot, Winshipping::Ps4::Mac::MapDiscoveryStatus::EosAbsent, 0u);
    assert(executeMacInstallPlan(failedEboot, [&](std::uint32_t bit) { attempted.push_back(bit); return false; }) == MacInstallResult::EbootFailed);
    assert(attempted == std::vector<std::uint32_t>{1u});

    attempted.clear();
    const auto failedEos = planMacInstall(MacInstallPhase::Background, Winshipping::Ps4::Mac::MapDiscoveryStatus::Ready, 1u);
    assert(executeMacInstallPlan(failedEos, [&](std::uint32_t bit) { attempted.push_back(bit); return false; }) == MacInstallResult::EosFailed);
    assert(attempted == std::vector<std::uint32_t>{2u});
    assert(preserveEbootOnInstallFailure(MacInstallPhase::Background, MacInstallResult::EosFailed, true));
    assert(preserveEbootOnInstallFailure(MacInstallPhase::Background, MacInstallResult::DiscoveryFailed, true));
    assert(!preserveEbootOnInstallFailure(MacInstallPhase::Background, MacInstallResult::EosFailed, false));
    assert(!preserveEbootOnInstallFailure(MacInstallPhase::SynchronousEboot, MacInstallResult::EbootFailed, true));
    assert(!preserveEbootOnInstallFailure(MacInstallPhase::Background, MacInstallResult::EbootFailed, true));
}
