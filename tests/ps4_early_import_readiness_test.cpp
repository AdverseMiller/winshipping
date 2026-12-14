#include "platform/ps4/game/EarlyImportReadiness.hpp"
#include "platform/ps4/display/ingame/NativePassiveImportFailure.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Winshipping::Ps4::Game;
using namespace Winshipping::Ps4::Ingame;

namespace {

struct Fixture {
    std::vector<EarlyImportReadinessSample> samples;
    std::size_t next{};
    std::uint32_t waits{};
    std::uint32_t expectedPause{};
    bool cancel{};

    static EarlyImportReadinessSample probe(void* raw) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(self.next < self.samples.size());
        return self.samples[self.next++];
    }

    static bool wait(void* raw, std::uint32_t pause) {
        auto& self = *static_cast<Fixture*>(raw);
        assert(pause == self.expectedPause);
        ++self.waits;
        return !self.cancel;
    }

    EarlyImportReadinessResult run(std::uint32_t maximumAttempts) { return waitForEarlyImports({this, probe, wait}, maximumAttempts, expectedPause); }
};

EarlyImportReadinessSample missing(PassiveImport which) { return {false, which, PassiveImportFailure::LibraryModuleMissing, 0u}; }
EarlyImportReadinessSample guardRejected() { return {false, PassiveImport::VideoOutRegister, PassiveImportFailure::IdentityRejected, static_cast<std::uint8_t>(NativePassiveImportFailure::ExecutableGuardRejected)}; }
EarlyImportReadinessSample ready() { return {true, PassiveImport::GnmSubmitAndFlip, PassiveImportFailure::None, 0u}; }

}

int main() {
    Fixture delayed{{missing(PassiveImport::VideoOutRegister), missing(PassiveImport::GnmSubmitAndFlip), ready()}, 0u, 0u, 100000u};
    const auto success = delayed.run(5u);
    assert(success.status == EarlyImportReadinessStatus::Ready && success.attempts == 3u && delayed.next == 3u && delayed.waits == 2u);

    Fixture startupGuard{{guardRejected(), ready()}, 0u, 0u, 100000u};
    const auto recoveredGuard = startupGuard.run(5u);
    assert(recoveredGuard.status == EarlyImportReadinessStatus::Ready && recoveredGuard.attempts == 2u && startupGuard.next == 2u && startupGuard.waits == 1u);

    Fixture persistentGuard{{guardRejected(), guardRejected(), guardRejected()}, 0u, 0u, 100000u};
    const auto guardTimedOut = persistentGuard.run(3u);
    assert(guardTimedOut.status == EarlyImportReadinessStatus::TimedOut && guardTimedOut.attempts == 3u && persistentGuard.next == 3u && persistentGuard.waits == 2u);

    Fixture otherIdentityFailure{{{false, PassiveImport::VideoOutRegister, PassiveImportFailure::IdentityRejected, static_cast<std::uint8_t>(NativePassiveImportFailure::InvalidModuleRequest)}}, 0u, 0u, 100000u};
    const auto identityRejected = otherIdentityFailure.run(3u);
    assert(identityRejected.status == EarlyImportReadinessStatus::Rejected && identityRejected.attempts == 1u && otherIdentityFailure.waits == 0u);

    Fixture permanent{{{false, PassiveImport::VideoOutRegister, PassiveImportFailure::CallbackModuleMissing, 0u}}, 0u, 0u, 100000u};
    const auto rejected = permanent.run(5u);
    assert(rejected.status == EarlyImportReadinessStatus::Rejected && rejected.attempts == 1u && permanent.waits == 0u);

    Fixture timeout{{missing(PassiveImport::VideoOutRegister), missing(PassiveImport::VideoOutRegister), missing(PassiveImport::VideoOutRegister)}, 0u, 0u, 100000u};
    const auto timedOut = timeout.run(3u);
    assert(timedOut.status == EarlyImportReadinessStatus::TimedOut && timedOut.attempts == 3u && timeout.waits == 2u);

    Fixture cancelled{{missing(PassiveImport::VideoOutRegister)}, 0u, 0u, 100000u, true};
    const auto stopped = cancelled.run(3u);
    assert(stopped.status == EarlyImportReadinessStatus::Cancelled && stopped.attempts == 1u && cancelled.waits == 1u);

    Fixture invalidReady{{{true, PassiveImport::GnmSubmitAndFlip, PassiveImportFailure::None, 1u}}, 0u, 0u, 100000u};
    assert(invalidReady.run(2u).status == EarlyImportReadinessStatus::Rejected);
    assert(waitForEarlyImports({}, 2u, 100000u).status == EarlyImportReadinessStatus::Rejected);
    assert(waitForEarlyImports({&delayed, Fixture::probe, Fixture::wait}, 0u, 100000u).status == EarlyImportReadinessStatus::Rejected);
    assert(encodeEarlyImportReadinessDiagnostic(EarlyImportReadinessStatus::TimedOut, missing(PassiveImport::VideoOutClose)) == (4u | (3u << 8u) | (27u << 16u)));
    return 0;
}
