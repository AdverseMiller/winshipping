#include "platform/ps4/game/EarlyImportReadiness.hpp"
#include "platform/ps4/display/ingame/NativePassiveImportFailure.hpp"

namespace Winshipping::Ps4::Game {
namespace {

bool retryableStartupSample(const EarlyImportReadinessSample& sample) {
    if (sample.failure == Ingame::PassiveImportFailure::LibraryModuleMissing && !sample.nativeFailure) return true;
    return sample.failure == Ingame::PassiveImportFailure::IdentityRejected && sample.nativeFailure == static_cast<std::uint8_t>(Ingame::NativePassiveImportFailure::ExecutableGuardRejected);
}

}

EarlyImportReadinessResult waitForEarlyImports(EarlyImportReadinessOps ops, std::uint32_t maximumAttempts, std::uint32_t pauseMicroseconds) {
    EarlyImportReadinessResult result{};
    result.status = EarlyImportReadinessStatus::Rejected;
    if (!ops.probe || !ops.wait || !maximumAttempts || !pauseMicroseconds) return result;
    for (std::uint32_t attempt = 0; attempt < maximumAttempts; ++attempt) {
        result.sample = ops.probe(ops.context);
        result.attempts = attempt + 1u;
        if (result.sample.ready) {
            if (result.sample.failure == Ingame::PassiveImportFailure::None && !result.sample.nativeFailure) result.status = EarlyImportReadinessStatus::Ready;
            return result;
        }
        if (!retryableStartupSample(result.sample)) return result;
        if (result.attempts == maximumAttempts) { result.status = EarlyImportReadinessStatus::TimedOut; return result; }
        if (!ops.wait(ops.context, pauseMicroseconds)) { result.status = EarlyImportReadinessStatus::Cancelled; return result; }
    }
    return result;
}

}
