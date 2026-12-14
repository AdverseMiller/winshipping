#pragma once

#include "platform/ps4/display/ingame/GnmSubmitAdapter.hpp"

#include <array>
#include <cstdint>

namespace Winshipping::Ps4::Ingame {

constexpr std::size_t PassiveGnmTailWords = 64u;

enum class PassiveGnmStatus { MissingOriginal, NotRequested, InvalidArguments, UnreadableArguments, ArgumentsChanged, UnreadableTail, TailChanged, Captured };

struct PassiveGnmObservation {
    std::int32_t originalResult{-1};
    PassiveGnmStatus status{PassiveGnmStatus::MissingOriginal};
    std::uint32_t count{};
    std::uint32_t handle{};
    std::uint32_t index{};
    std::uint32_t flipMode{};
    std::int64_t flipArg{};
    std::uint64_t finalDirectAddress{};
    std::uint32_t finalDirectBytes{};
    std::array<std::uint32_t, PassiveGnmTailWords> before{};
    std::array<std::uint32_t, PassiveGnmTailWords> after{};
};

// Calls the supplied original once with unchanged arguments. Optional capture reads only
// the final 64-dword direct-buffer tail through caller-supplied protected callbacks.
// A captured tail is a stable CPU snapshot, not proof of GPU execution or a flip.
PassiveGnmObservation observePassiveGnmSubmit(const GnmSubmitCall& call, GnmSubmitOriginal original, GnmSubmitReadOps reads, bool capture);

}
