#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

struct GnmSlotTicket {
    std::uint32_t slot{};
    std::uint32_t sequence{};
    std::uint32_t generation{};
    std::uint64_t completionValue() const { return (static_cast<std::uint64_t>(generation) << 32) | sequence; }
};

enum class GnmSlotError {
    None,
    InvalidSlot,
    InvalidGeneration,
    Busy,
    SequenceExhausted,
};

struct GnmSlotResult {
    GnmSlotTicket ticket{};
    GnmSlotError error{GnmSlotError::InvalidSlot};
    explicit operator bool() const { return error == GnmSlotError::None; }
};

// Tracks ownership only. A caller must prove that its coherent label follows all GPU work using the lease.
// The integrated overlay EOP precedes the game's prepareFlip tail and is insufficient for this state machine.
class GnmSlotRetirement {
public:
    GnmSlotRetirement(std::uint32_t slotCount, std::uint32_t generation);
    GnmSlotResult reserve(std::uint32_t slot);
    // Only before any GPU submission was attempted; an uncertain submit must wait for completion.
    bool cancelUnsubmitted(const GnmSlotTicket& ticket);
    bool retire(const GnmSlotTicket& ticket, std::uint64_t observedCompletionLabel);
    bool allRetired() const;

private:
    std::uint32_t slotCount_{};
    std::uint32_t generation_{};
    std::uint32_t nextSequence_{1};
    std::uint32_t pendingSequence_[8]{};
};

}
