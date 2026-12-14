#pragma once

#include "platform/ps4/display/ingame/GnmResourceOwner.hpp"
#include "platform/ps4/display/ingame/NativeVideoOutInstallationGate.hpp"
#include "platform/ps4/display/ingame/VideoOutRegistrationTracker.hpp"
#include "platform/ps4/game/NativeIngameConsumerEvidence.hpp"

#include <cstdint>
#include <memory>
#include <mutex>

namespace Winshipping::Ps4::Game {

// This interface has no production implementation. An implementation must
// establish GPU/CPU coherence, an exclusive GPU writer, and exact terminal
// completion for the same presenter resources and VideoOut registration.
// Observing a CPU fence value or a copied tail packet is insufficient.
// sequence() must also cover external import-slot mutations that the native
// installer's own epoch cannot observe. It is nonzero and even while stable,
// odd during mutation, and changes on every relevant mutation.
class TrustedGpuCompletionSource {
public:
    virtual ~TrustedGpuCompletionSource() = default;
    virtual std::uint64_t sequence() const noexcept = 0;
    virtual bool availableFor(const Ingame::RegisteredSurface& surface, const Ingame::GnmResourceOwner& owner) const noexcept = 0;
};

// An opt-in bridge from the native installation, registration, and Direct
// resource owners to RuntimeDisplayGate. No default runtime path creates it.
// Its sequence changes whenever an observed fact changes; read contention or
// an unstable source yields sequence zero and fails startup closed.
class NativeIngameConsumerSourceAdapter final : public NativeIngameConsumerSource {
public:
    static std::shared_ptr<NativeIngameConsumerSourceAdapter> create(Ingame::NativeVideoOutInstallationGate installGate, std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations, std::shared_ptr<Ingame::GnmResourceOwner> owner, std::shared_ptr<const TrustedGpuCompletionSource> completion, std::uint32_t handle, std::uint32_t index);

    std::uint64_t sequence() const noexcept override;
    NativeIngameConsumerStatus status() const noexcept override;

private:
    struct Facts {
        NativeIngameConsumerStatus status{};
        Ingame::RegisteredSurface surface{};
        std::uint64_t installSequence{};
        std::uint64_t registrationSequence{};
        std::uint64_t ownerSequence{};
        std::uint64_t completionSequence{};
        bool valid{};
    };
    struct Published {
        NativeIngameConsumerStatus status{};
        std::uint64_t sequence{};
    };

    NativeIngameConsumerSourceAdapter(Ingame::NativeVideoOutInstallationGate installGate, std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations, std::shared_ptr<Ingame::GnmResourceOwner> owner, std::shared_ptr<const TrustedGpuCompletionSource> completion, std::uint32_t handle, std::uint32_t index);
    Facts capture() const noexcept;
    Published publish(const Facts& facts) const noexcept;
    Published snapshot() const noexcept;
    static bool sameFacts(const Facts& first, const Facts& second) noexcept;

    const Ingame::NativeVideoOutInstallationGate installGate_;
    const std::shared_ptr<Ingame::VideoOutRegistrationTracker> registrations_;
    const std::shared_ptr<Ingame::GnmResourceOwner> owner_;
    const std::shared_ptr<const TrustedGpuCompletionSource> completion_;
    const std::uint32_t handle_;
    const std::uint32_t index_;
    mutable std::mutex mutex_;
    mutable Facts last_{};
    mutable std::uint64_t epoch_{2u};
    mutable bool lastValid_{};
};

}
