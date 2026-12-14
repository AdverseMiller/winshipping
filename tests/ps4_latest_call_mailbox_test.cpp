#include "platform/ps4/agent/LatestCallMailbox.hpp"

#include <cassert>

int main() {
    using Winshipping::Ps4::Agent::LatestCallMailbox;
    using Winshipping::Ps4::Agent::ReflectedBatch;
    using Winshipping::Ps4::Agent::ReflectedCall;
    LatestCallMailbox mailbox;
    ReflectedCall first{};
    first.world = 0x10000;
    first.target = 0x20000;
    first.functionIndex = 12;
    first.parameters[0] = 7;
    assert(!mailbox.active() && !mailbox.takeDue(1000000));
    mailbox.publish(first, 1000000);
    assert(mailbox.active());
    const auto initial = mailbox.takeDue(1000000);
    assert(initial && initial->batch.count == 1 && initial->batch.calls[0].parameters[0] == 7);
    assert(!mailbox.takeDue(1015999));
    ReflectedCall replacement = first;
    replacement.parameters[0] = 9;
    mailbox.publish(replacement, 1016000);
    const auto updated = mailbox.takeDue(1016000);
    assert(updated && updated->batch.calls[0].parameters[0] == 9 && updated->generation != initial->generation);
    mailbox.clearIfGeneration(initial->generation);
    assert(mailbox.active());
    assert(!mailbox.takeDue(1166001) && !mailbox.active());
    mailbox.publish(first, 2000000);
    assert(mailbox.takeDue(2000000));
    mailbox.clear();
    ReflectedBatch paired{};
    paired.count = 2;
    paired.calls[0] = first;
    paired.calls[1] = replacement;
    mailbox.publish(paired, 3500000);
    const auto both = mailbox.takeDue(3500000);
    assert(both && both->batch.count == 2 && both->batch.calls[0].parameters[0] == 7 && both->batch.calls[1].parameters[0] == 9);
    mailbox.clear();
    assert(!mailbox.active() && !mailbox.takeDue(2016000));
    mailbox.publish(first, 3000000);
    assert(mailbox.takeDue(3000000));
    mailbox.publish(replacement, 3001000);
    assert(!mailbox.takeDue(3001000));
    ReflectedCall other = replacement;
    other.target = 0x30000;
    mailbox.publish(other, 3002000);
    assert(mailbox.takeDue(3002000));
    mailbox.clear();
    unsigned executions{};
    for (std::uint64_t milliseconds = 0; milliseconds < 1000; ++milliseconds) {
        if (milliseconds % 16 == 0) mailbox.publish(first, 4000000 + milliseconds * 1000);
        if (mailbox.takeDue(4000000 + milliseconds * 1000)) ++executions;
    }
    assert(executions >= 60 && executions <= 63);
    mailbox.clear();
    mailbox.publishOnce(paired, 5000000);
    const auto once = mailbox.takeDue(5000000);
    assert(once && once->batch.count == 2 && !mailbox.active());
    assert(!mailbox.takeDue(5016000));
    mailbox.publishOnce(paired, 5050000);
    assert(mailbox.takeDue(5050000) && !mailbox.takeDue(5100000));
    unsigned onceExecutions{};
    for (std::uint64_t milliseconds = 0; milliseconds < 1000; ++milliseconds) {
        if (milliseconds % 50 == 0) mailbox.publishOnce(paired, 6000000 + milliseconds * 1000);
        if (mailbox.takeDue(6000000 + milliseconds * 1000)) ++onceExecutions;
    }
    assert(onceExecutions == 20);
}
