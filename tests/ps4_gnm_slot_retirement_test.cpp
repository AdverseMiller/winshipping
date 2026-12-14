#include "platform/ps4/display/ingame/GnmSlotRetirement.hpp"

#include <cassert>

using namespace Winshipping::Ps4::Ingame;

int main() {
    GnmSlotRetirement invalid(0, 1);
    assert(!invalid.allRetired());
    assert(invalid.reserve(0).error == GnmSlotError::InvalidSlot);
    GnmSlotRetirement invalidGeneration(1, 0);
    assert(!invalidGeneration.allRetired());
    assert(invalidGeneration.reserve(0).error == GnmSlotError::InvalidGeneration);

    GnmSlotRetirement slots(2, 7);
    assert(slots.allRetired());
    const GnmSlotResult first = slots.reserve(0);
    const GnmSlotResult second = slots.reserve(1);
    assert(first && first.ticket.slot == 0 && first.ticket.sequence == 1 && first.ticket.generation == 7);
    assert(second && second.ticket.slot == 1 && second.ticket.sequence == 2 && second.ticket.generation == 7);
    assert(!slots.allRetired());
    assert(slots.reserve(0).error == GnmSlotError::Busy);
    assert(slots.reserve(2).error == GnmSlotError::InvalidSlot);
    assert(!slots.retire(first.ticket, 0));
    assert(!slots.retire(first.ticket, second.ticket.completionValue()));
    assert(slots.reserve(0).error == GnmSlotError::Busy);
    assert(!slots.retire(first.ticket, first.ticket.sequence));
    assert(slots.retire(first.ticket, first.ticket.completionValue()));
    assert(!slots.retire(first.ticket, first.ticket.completionValue()));
    const GnmSlotResult third = slots.reserve(0);
    assert(third && third.ticket.sequence == 3);
    assert(!slots.retire(first.ticket, first.ticket.completionValue()));
    assert(!slots.retire(third.ticket, first.ticket.sequence));
    assert(slots.retire(third.ticket, third.ticket.completionValue()));
    assert(!slots.allRetired());
    assert(slots.retire(second.ticket, second.ticket.completionValue()));
    assert(slots.allRetired());
    const GnmSlotResult abandoned = slots.reserve(0);
    assert(abandoned && abandoned.ticket.sequence == 4);
    assert(!slots.cancelUnsubmitted(first.ticket));
    assert(slots.cancelUnsubmitted(abandoned.ticket));
    assert(!slots.cancelUnsubmitted(abandoned.ticket));
    assert(slots.allRetired());
    const GnmSlotResult afterAbandon = slots.reserve(0);
    assert(afterAbandon && afterAbandon.ticket.sequence == 5);
    assert(slots.retire(afterAbandon.ticket, afterAbandon.ticket.completionValue()));

    GnmSlotRetirement newerGeneration(1, 8);
    const GnmSlotResult newer = newerGeneration.reserve(0);
    assert(newer && newer.ticket.sequence == first.ticket.sequence);
    assert(!newerGeneration.retire(first.ticket, first.ticket.completionValue()));
    assert(!newerGeneration.retire(newer.ticket, first.ticket.completionValue()));
    assert(newerGeneration.reserve(0).error == GnmSlotError::Busy);
    assert(newerGeneration.retire(newer.ticket, newer.ticket.completionValue()));

    GnmSlotRetirement failedSubmission(1, 9);
    const GnmSlotResult uncertain = failedSubmission.reserve(0);
    assert(uncertain && !failedSubmission.allRetired());
    assert(!failedSubmission.retire(uncertain.ticket, 0));
    assert(failedSubmission.reserve(0).error == GnmSlotError::Busy);
    return 0;
}
