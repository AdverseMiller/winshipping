#include "platform/ps4/agent/CannonTarget.hpp"
#include "platform/ps4/agent/CommandRegistry.hpp"
#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/agent/MacCaller.hpp"
#include "platform/ps4/agent/MacNoReplaceReason.hpp"
#include "platform/ps4/agent/ChestSelection.hpp"
#include "platform/ps4/agent/TeleportDelay.hpp"
#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include <cassert>
#include <cmath>
#include <cstdint>

using namespace Winshipping::Ps4::Agent;

namespace {

CallStatus toggle(void*, const Command& command, Reply& reply) {
    reply.executions = command.argument;
    return CallStatus::Ok;
}

}

int main() {
    CommandRegistry registry;
    assert(registry.add(CallId::Ping, toggle));
    assert(!registry.add(CallId::Ping, toggle));
    Command command{};
    command.call = CallId::Ping;
    command.sequence = 1;
    assert(validCommand(command, 0));
    assert(!validCommand(command, 1));
    Reply reply{};
    assert(registry.dispatch(nullptr, command, reply) == CallStatus::Ok);
    assert(validReply(command, reply));
    reply.sequence = 2;
    assert(!validReply(command, reply));
    reply.sequence = 1;
    command.argument = 1;
    assert(!validCommand(command, 0));
    command.argument = 0;
    command.call = static_cast<CallId>(2);
    assert(!validCommand(command, 0));
    command.call = CallId::PublishLatest;
    assert(validCommand(command, 0));
    command.call = CallId::ClearLatest;
    assert(validCommand(command, 0));
    command.call = CallId::PublishLatestBatch;
    assert(validCommand(command, 0));
    command.call = CallId::PublishOnceBatch;
    assert(validCommand(command, 0));
    command.call = static_cast<CallId>(14);
    assert(!validCommand(command, 0));
    command.call = CallId::InvokeReflected;
    assert(validCommand(command, 0));
    command.call = CallId::MacStatus;
    assert(validCommand(command, 0));
    command.call = CallId::Status;
    assert(validCommand(command, 0));
    assert(WireVersion == 8);
    ReflectedBatch batch{};
    batch.count = 2;
    for (ReflectedCall& call : batch.calls) {
        call.imageBase = 0x10000;
        call.world = 0x20000;
        call.controller = 0x30000;
        call.pawn = 0x40000;
        call.target = 0x50000;
        call.guardObject = 0x60000;
        call.guardClass = 0x70000;
        call.functionIndex = 8;
        call.owner[0] = 'A';
        call.function[0] = 'B';
    }
    assert(validReflectedBatch(batch));
    batch.calls[1].world = 0x80000;
    assert(!validReflectedBatch(batch));
    batch.calls[1].world = batch.calls[0].world;
    batch.count = 3;
    assert(!validReflectedBatch(batch));
    assert(sampleTeleportDelay(packTeleportDelay(3000, 4000), 0) == 3000);
    assert(sampleTeleportDelay(packTeleportDelay(3000, 4000), 1000) == 4000);
    assert(sizeof(MacStatus) == 80);
    assert(sizeof(ShellMacStatus) == sizeof(MacStatus));
    assert(offsetof(ShellMacStatus, ebootCalls) == offsetof(MacStatus, ebootCalls));
    assert(offsetof(ShellMacStatus, ebootReplacements) == offsetof(MacStatus, ebootReplacements));
    assert(offsetof(ShellMacStatus, eosCalls) == offsetof(MacStatus, eosCalls));
    assert(offsetof(ShellMacStatus, eosReplacements) == offsetof(MacStatus, eosReplacements));
    assert(MacStatus{}.abiVersion == 2);
    assert(classifyMacCaller(0x1000, 0x1000, 0x2000, 0x3000, 0x4000) == MacCaller::Eboot);
    assert(classifyMacCaller(0x1fff, 0x1000, 0x2000, 0x3000, 0x4000) == MacCaller::Eboot);
    assert(classifyMacCaller(0x2000, 0x1000, 0x2000, 0x3000, 0x4000) == MacCaller::Other);
    assert(classifyMacCaller(0x3000, 0x1000, 0x2000, 0x3000, 0x4000) == MacCaller::Eos);
    assert(classifyMacCaller(0x4000, 0x1000, 0x2000, 0x3000, 0x4000) == MacCaller::Other);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, true, MacCaller::Eboot) == MacNoReplaceReason::None);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, true, MacCaller::Eos) == MacNoReplaceReason::None);
    assert(classifyMacNoReplaceReason(false, 0, true, 0, true, MacCaller::Eboot) == MacNoReplaceReason::OriginalFailure);
    assert(classifyMacNoReplaceReason(true, -1, false, 1, false, MacCaller::Other) == MacNoReplaceReason::OriginalFailure);
    assert(classifyMacNoReplaceReason(true, 0, false, 1, false, MacCaller::Other) == MacNoReplaceReason::NullOutput);
    assert(classifyMacNoReplaceReason(true, 0, true, 1, false, MacCaller::Other) == MacNoReplaceReason::NonzeroInterface);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, false, MacCaller::Other) == MacNoReplaceReason::ReplacementDisabled);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, true, MacCaller::Other) == MacNoReplaceReason::CallerOther);
    command.argument = 1;
    assert(!validCommand(command, 0));
    command.argument = 0;
    ReflectedCall reflected{};
    reflected.imageBase = 0x10000;
    reflected.world = 0x20000;
    reflected.controller = 0x30000;
    reflected.pawn = 0x40000;
    reflected.target = 0x50000;
    reflected.functionIndex = 0xACBE;
    reflected.parameterSize = 0x28;
    __builtin_memcpy(reflected.owner, "FortControllerComponent_Interaction", sizeof("FortControllerComponent_Interaction"));
    __builtin_memcpy(reflected.function, "ServerAttemptInteract", sizeof("ServerAttemptInteract"));
    assert(validReflectedCall(reflected));
    reflected.parameterSize = MaximumReflectedParameters + 1;
    assert(!validReflectedCall(reflected));
    reflected.parameterSize = 0x28;
    __builtin_memset(reflected.function, 'x', sizeof(reflected.function));
    assert(!validReflectedCall(reflected));
    assert(eligibleChestRarity(false, true));
    assert(!eligibleChestRarity(true, true));
    assert(eligibleChestRarity(true, false));
    assert(!eligibleChestRarity(std::nullopt, false));
    command.argument = 0;
    command.call = static_cast<CallId>(999);
    assert(!validCommand(command, 0));
    CannonTarget target{};
    target.imageBase = 0xb0000;
    target.world = 0x10000;
    target.gameState = 0x11000;
    target.viewport = 0x20000;
    target.controller = 0x30000;
    target.pawn = 0x40000;
    target.vehicle = 0x50000;
    target.chest = 0x60000;
    target.vehicleClass = 0x70000;
    target.chestClass = 0x80000;
    target.setLocationFunction = 0x90000;
    assert(validTarget(target));
    target.location.x = __builtin_nan("");
    assert(!validTarget(target));
    target.location.x = 0;
    assert(distanceSquared({0, 0, 0}, {3, 4, 0}) == 25);
    const auto testDestination = testTeleportDestination({1000, 0, 20}, {0, 0, 5});
    assert(testDestination.x == 500 && testDestination.y == 0 && testDestination.z == 5);
    assert(distanceSquared(testDestination, {0, 0, 5}) == 250000);
    const auto coincidentDestination = testTeleportDestination({0, 0, 5}, {0, 0, 5});
    assert(coincidentDestination.x == 500 && coincidentDestination.y == 0 && coincidentDestination.z == 5);
    target.chestLocation.x = __builtin_nan("");
    assert(!validTarget(target));
    target.chestLocation.x = 0;
    target.characterVehicle = true;
    target.vehicle = target.pawn;
    assert(validTarget(target));
}
