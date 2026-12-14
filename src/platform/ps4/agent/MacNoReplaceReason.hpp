#pragma once

#include "platform/ps4/agent/MacCaller.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Agent {

enum class MacNoReplaceReason : std::uint32_t { None, OriginalFailure, NullOutput, NonzeroInterface, ReplacementDisabled, CallerOther };

constexpr MacNoReplaceReason classifyMacNoReplaceReason(bool originalAvailable, std::int32_t originalResult, bool hasOutput, std::int32_t interfaceIndex, bool replacementAllowed, MacCaller caller) {
    if (!originalAvailable || originalResult != 0) return MacNoReplaceReason::OriginalFailure;
    if (!hasOutput) return MacNoReplaceReason::NullOutput;
    if (interfaceIndex != 0) return MacNoReplaceReason::NonzeroInterface;
    if (!replacementAllowed) return MacNoReplaceReason::ReplacementDisabled;
    if (caller == MacCaller::Other) return MacNoReplaceReason::CallerOther;
    return MacNoReplaceReason::None;
}

constexpr bool macNoReplaceMustFailClosed(MacNoReplaceReason reason, MacCaller caller) {
    return caller != MacCaller::Other && (reason == MacNoReplaceReason::NonzeroInterface || reason == MacNoReplaceReason::ReplacementDisabled);
}

}
