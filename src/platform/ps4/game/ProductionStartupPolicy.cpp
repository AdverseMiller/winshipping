#include "platform/ps4/game/ProductionStartupPolicy.hpp"

namespace Winshipping::Ps4::Game {
namespace {

void report(const ProductionStartupCallbacks& callbacks, ProductionStartupStatus status) { if (callbacks.report) callbacks.report(callbacks.context, status); }

ProductionStartupStatus waitFor(const ProductionStartupCallbacks& callbacks, bool (*ready)(void*), std::uint32_t attempts, std::uint32_t delay, ProductionStartupStatus waiting, ProductionStartupStatus timeout) {
    report(callbacks, waiting);
    for (std::uint32_t attempt = 0; attempt < attempts; ++attempt) {
        if (callbacks.cancelled(callbacks.context)) return ProductionStartupStatus::Cancelled;
        if (!callbacks.quickTarget(callbacks.context)) return ProductionStartupStatus::WrongTitle;
        if (ready(callbacks.context)) return ProductionStartupStatus::Running;
        if (attempt + 1u < attempts && !callbacks.wait(callbacks.context, delay)) return ProductionStartupStatus::Cancelled;
    }
    return timeout;
}

}

ProductionStartupStatus runProductionStartup(ProductionStartupCallbacks callbacks, ProductionStartupLimits limits) {
    if (!callbacks.quickTarget || !callbacks.exactBuild || !callbacks.importsReady || !callbacks.stageFrame || !callbacks.activateRenderer || !callbacks.initialSubmissionReady || !callbacks.startRuntime || !callbacks.cancelled || !callbacks.wait || !limits.buildAttempts || !limits.importAttempts || !limits.displayAttempts || limits.buildAttempts > 6000u || limits.importAttempts > 6000u || limits.displayAttempts > 6000u || limits.retryMicroseconds < 1000u || limits.retryMicroseconds > 1000000u) {
        report(callbacks, ProductionStartupStatus::InvalidCallbacks);
        return ProductionStartupStatus::InvalidCallbacks;
    }
    ProductionStartupStatus result = waitFor(callbacks, callbacks.exactBuild, limits.buildAttempts, limits.retryMicroseconds, ProductionStartupStatus::WaitingForBuild, ProductionStartupStatus::BuildTimeout);
    if (result != ProductionStartupStatus::Running) {
        report(callbacks, result);
        return result;
    }
    result = waitFor(callbacks, callbacks.importsReady, limits.importAttempts, limits.retryMicroseconds, ProductionStartupStatus::WaitingForImports, ProductionStartupStatus::ImportTimeout);
    if (result != ProductionStartupStatus::Running) {
        report(callbacks, result);
        return result;
    }
    if (callbacks.cancelled(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::Cancelled);
        return ProductionStartupStatus::Cancelled;
    }
    report(callbacks, ProductionStartupStatus::StagingFrame);
    if (!callbacks.stageFrame(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::StagingFailed);
        return ProductionStartupStatus::StagingFailed;
    }
    if (callbacks.cancelled(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::Cancelled);
        return ProductionStartupStatus::Cancelled;
    }
    report(callbacks, ProductionStartupStatus::ActivatingRenderer);
    if (!callbacks.activateRenderer(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::ActivationFailed);
        return ProductionStartupStatus::ActivationFailed;
    }
    result = waitFor(callbacks, callbacks.initialSubmissionReady, limits.displayAttempts, limits.retryMicroseconds, ProductionStartupStatus::WaitingForDisplay, ProductionStartupStatus::DisplayTimeout);
    if (result != ProductionStartupStatus::Running) {
        report(callbacks, result);
        return result;
    }
    if (!callbacks.exactBuild(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::BuildChanged);
        return ProductionStartupStatus::BuildChanged;
    }
    if (callbacks.cancelled(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::Cancelled);
        return ProductionStartupStatus::Cancelled;
    }
    report(callbacks, ProductionStartupStatus::StartingRuntime);
    if (!callbacks.startRuntime(callbacks.context)) {
        report(callbacks, ProductionStartupStatus::RuntimeFailed);
        return ProductionStartupStatus::RuntimeFailed;
    }
    report(callbacks, ProductionStartupStatus::Running);
    return ProductionStartupStatus::Running;
}

}
