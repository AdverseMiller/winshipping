#include "platform/ps4/display/ingame/GnmSlotRetirement.hpp"

namespace Winshipping::Ps4::Ingame {

GnmSlotRetirement::GnmSlotRetirement(std::uint32_t slotCount, std::uint32_t generation) : slotCount_(slotCount >= 1 && slotCount <= 8 ? slotCount : 0), generation_(generation) {}

GnmSlotResult GnmSlotRetirement::reserve(std::uint32_t slot) {
    if (slot >= slotCount_) return {{}, GnmSlotError::InvalidSlot};
    if (!generation_) return {{}, GnmSlotError::InvalidGeneration};
    if (pendingSequence_[slot]) return {{}, GnmSlotError::Busy};
    if (!nextSequence_) return {{}, GnmSlotError::SequenceExhausted};
    const std::uint32_t sequence = nextSequence_++;
    pendingSequence_[slot] = sequence;
    return {{slot, sequence, generation_}, GnmSlotError::None};
}

bool GnmSlotRetirement::cancelUnsubmitted(const GnmSlotTicket& ticket) {
    if (ticket.slot >= slotCount_ || !ticket.sequence || ticket.generation != generation_ || pendingSequence_[ticket.slot] != ticket.sequence) return false;
    pendingSequence_[ticket.slot] = 0;
    return true;
}

bool GnmSlotRetirement::retire(const GnmSlotTicket& ticket, std::uint64_t observedCompletionLabel) {
    if (ticket.slot >= slotCount_ || !ticket.sequence || ticket.generation != generation_ || pendingSequence_[ticket.slot] != ticket.sequence || observedCompletionLabel != ticket.completionValue()) return false;
    pendingSequence_[ticket.slot] = 0;
    return true;
}

bool GnmSlotRetirement::allRetired() const {
    if (!slotCount_ || !generation_) return false;
    for (std::uint32_t slot = 0; slot < slotCount_; ++slot) {
        if (pendingSequence_[slot]) return false;
    }
    return true;
}

}
