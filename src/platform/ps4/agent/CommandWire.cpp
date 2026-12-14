#include "platform/ps4/agent/CommandWire.hpp"

namespace Winshipping::Ps4::Agent {

bool validCommand(const Command& command, std::uint64_t previousSequence) {
    if (command.magic != WireMagic || command.version != WireVersion || command.sequence == 0 || command.sequence <= previousSequence) return false;
    if (command.call != CallId::Ping && command.call != CallId::Status && command.call != CallId::InvokeReflected && command.call != CallId::MacStatus && command.call != CallId::PublishLatest && command.call != CallId::ClearLatest && command.call != CallId::PublishLatestBatch && command.call != CallId::PublishOnceBatch) return false;
    if (command.call == CallId::PublishOnceBatch && WireVersion < 8) return false;
    if (command.imageBase || command.world || command.argument) return false;
    return true;
}

bool validReflectedCall(const ReflectedCall& call) {
    if (!call.imageBase || !call.world || !call.controller || !call.pawn || !call.target || !call.functionIndex || call.parameterSize > MaximumReflectedParameters || call.guardDistanceCentimeters > 10000) return false;
    if (!!call.guardObject != !!call.guardClass || (call.guardDistanceCentimeters && !call.guardObject)) return false;
    if (!call.owner[0] || !call.function[0]) return false;
    if (!__builtin_memchr(call.owner, 0, sizeof(call.owner)) || !__builtin_memchr(call.function, 0, sizeof(call.function))) return false;
    return true;
}

bool validReflectedBatch(const ReflectedBatch& batch) {
    if (!batch.count || batch.count > 2 || batch.reserved) return false;
    for (std::uint32_t index = 0; index < batch.count; ++index) {
        const ReflectedCall& call = batch.calls[index];
        if (!validReflectedCall(call)) return false;
        if (index && (call.imageBase != batch.calls[0].imageBase || call.world != batch.calls[0].world || call.controller != batch.calls[0].controller || call.pawn != batch.calls[0].pawn || call.guardObject != batch.calls[0].guardObject || call.guardClass != batch.calls[0].guardClass)) return false;
    }
    return true;
}

bool validReply(const Command& command, const Reply& reply) {
    return reply.magic == WireMagic && reply.version == WireVersion && reply.call == command.call && reply.sequence == command.sequence && reply.reserved == 0;
}

}
