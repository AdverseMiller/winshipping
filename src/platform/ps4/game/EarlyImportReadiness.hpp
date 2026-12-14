#pragma once

#include "platform/ps4/display/ingame/PassiveImportInspection.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Game {

enum class EarlyImportReadinessStatus : std::uint8_t { NotStarted, Waiting, Ready, Rejected, TimedOut, Cancelled, ActivationStarted, ActivationSucceeded, ActivationFailed, WorkerCreateFailed };

struct EarlyImportReadinessSample {
    bool ready{};
    Ingame::PassiveImport which{Ingame::PassiveImport::VideoOutRegister};
    Ingame::PassiveImportFailure failure{Ingame::PassiveImportFailure::None};
    std::uint8_t nativeFailure{};
};

struct EarlyImportReadinessOps {
    void* context{};
    EarlyImportReadinessSample (*probe)(void*){};
    bool (*wait)(void*, std::uint32_t){};
};

struct EarlyImportReadinessResult {
    EarlyImportReadinessStatus status{EarlyImportReadinessStatus::NotStarted};
    EarlyImportReadinessSample sample{};
    std::uint32_t attempts{};
};

constexpr std::uint32_t encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus status, EarlyImportReadinessSample sample = {}) {
    return static_cast<std::uint32_t>(status) | (static_cast<std::uint32_t>(sample.which) << 8u) | (static_cast<std::uint32_t>(sample.failure) << 16u) | (static_cast<std::uint32_t>(sample.nativeFailure) << 24u);
}

EarlyImportReadinessResult waitForEarlyImports(EarlyImportReadinessOps ops, std::uint32_t maximumAttempts, std::uint32_t pauseMicroseconds);

}
