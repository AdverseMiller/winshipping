#include "platform/ps4/agent/MacNoReplaceReason.hpp"

#include <cassert>

using namespace Winshipping::Ps4::Agent;

int main() {
    assert(classifyMacNoReplaceReason(true, 0, true, 0, true, MacCaller::Eboot) == MacNoReplaceReason::None);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, true, MacCaller::Eos) == MacNoReplaceReason::None);
    assert(macNoReplaceMustFailClosed(MacNoReplaceReason::ReplacementDisabled, MacCaller::Eboot));
    assert(macNoReplaceMustFailClosed(MacNoReplaceReason::ReplacementDisabled, MacCaller::Eos));
    assert(macNoReplaceMustFailClosed(MacNoReplaceReason::NonzeroInterface, MacCaller::Eboot));
    assert(macNoReplaceMustFailClosed(MacNoReplaceReason::NonzeroInterface, MacCaller::Eos));
    assert(!macNoReplaceMustFailClosed(MacNoReplaceReason::OriginalFailure, MacCaller::Eboot));
    assert(!macNoReplaceMustFailClosed(MacNoReplaceReason::NullOutput, MacCaller::Eboot));
    assert(!macNoReplaceMustFailClosed(MacNoReplaceReason::ReplacementDisabled, MacCaller::Other));
    assert(!macNoReplaceMustFailClosed(MacNoReplaceReason::NonzeroInterface, MacCaller::Other));
    assert(classifyMacNoReplaceReason(true, 0, true, 1, false, MacCaller::Eboot) == MacNoReplaceReason::NonzeroInterface);
    assert(classifyMacNoReplaceReason(true, -1, true, 0, false, MacCaller::Eboot) == MacNoReplaceReason::OriginalFailure);
    assert(classifyMacNoReplaceReason(true, 0, true, 0, false, MacCaller::Other) == MacNoReplaceReason::ReplacementDisabled);
}
