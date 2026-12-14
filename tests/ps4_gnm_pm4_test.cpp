#include "platform/ps4/display/ingame/GnmPm4.hpp"

#include <cassert>
#include <cstdint>

using namespace Winshipping::Ps4::Ingame;

int main() {
    GnmPm4Input input{};
    assert(buildGnmPm4(input).error == Pm4Error::UnsupportedSubmissionPath);
    input.submissionPath = GnmSubmissionPath::DecoupledVideoOutFlip;
    input.destinationAddress = 0x20c0000000ull;
    input.destinationBytes = 1920ull * 1088u * 4u;
    input.shaderAddress = 0x2100000000ull;
    input.shaderBytes = 512;
    input.tableAddress = 0x2100010000ull;
    input.tableBytes = 0x230;
    input.fenceAddress = 0x2100011000ull;
    input.fenceBytes = 16;
    input.ticket = {0, 17, 7};
    input.dispatchGroupsX = 3;
    input.dispatchGroupsY = 2;
    input.shaderRsrc1 = 0x002c0082u;
    input.shaderRsrc2 = 0x00000184u;

    const Pm4Result accepted = buildGnmPm4(input);
    assert(accepted && accepted.stream.wordCount == 89);
    assert(accepted.stream.wordCount < sizeof(accepted.stream.words) / sizeof(accepted.stream.words[0]));
    const std::uint32_t* words = accepted.stream.words;
    assert(words[0] == 0xc0004600u && words[1] == 0x2eu && words[2] == 0xc0004600u && words[3] == 0x407u);
    assert(words[4] == 0xc0044700u && words[6] == static_cast<std::uint32_t>(input.fenceAddress + 8u) && words[8] == 17u && words[9] == 7u);
    assert(words[10] == 0xc0053c00u && words[12] == words[6] && words[14] == 17u && words[15] == 0xffffffffu);
    assert(words[17] == 0xc0055800u && words[18] == 0x82003fc0u && words[19] == input.destinationBytes / 256u);
    assert(words[38] == 0xc0037602u && words[39] == 0x207u && words[40] == 64u);
    assert(words[43] == 0xc0027602u && words[44] == 0x240u && words[45] == static_cast<std::uint32_t>(input.tableAddress));
    assert(words[47] == 0xc0027602u && words[48] == 0x20cu && words[49] == input.shaderAddress / 256u);
    assert(words[51] == 0xc0027602u && words[52] == 0x212u && words[53] == input.shaderRsrc1 && words[54] == input.shaderRsrc2);
    assert(words[55] == 0xc0031502u && words[56] == 3u && words[57] == 2u && words[58] == 1u && words[59] == 1u);
    assert(words[60] == 0xc0004600u && words[61] == 0x407u && words[62] == 0xc0055800u && words[63] == 0x80400000u);
    assert(words[69] == 0xc0044700u && words[71] == static_cast<std::uint32_t>(input.fenceAddress) && words[73] == 17u && words[74] == 7u);
    assert(words[75] == 0xc0053c00u && words[77] == words[71] && words[79] == 17u);
    assert(words[82] == 0xc0055800u && words[83] == 0x80c40000u && words[88] == 0x0au);

    input.submissionPath = GnmSubmissionPath::IntegratedSubmitAndFlip;
    assert(buildGnmPm4(input).error == Pm4Error::UnsupportedSubmissionPath);
    input.submissionPath = GnmSubmissionPath::DecoupledVideoOutFlip;

    input.ticket.sequence = 0;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidTicket);
    input.ticket.sequence = 17;
    input.ticket.generation = 0;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidTicket);
    input.ticket.generation = 7;
    input.dispatchGroupsX = 0;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidDispatch);
    input.dispatchGroupsX = 3;
    input.shaderRsrc1 = 0;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidShaderResources);
    input.shaderRsrc1 = 0x002c0082u;
    input.shaderAddress = input.destinationAddress + 0x1000u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.shaderAddress = 0x2100000000ull;
    input.tableAddress = input.destinationAddress + 0x1000u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.tableAddress = 0x2100010000ull;
    input.fenceAddress = input.destinationAddress + 0x1000u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.fenceAddress = 0x2100011000ull;
    input.tableAddress = input.shaderAddress + 0x100u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.tableAddress = 0x2100010000ull;
    input.fenceAddress = input.shaderAddress + 0x100u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.fenceAddress = input.tableAddress + 0x100u;
    assert(buildGnmPm4(input).error == Pm4Error::OverlappingRanges);
    input.fenceAddress = 0x2100011000ull;
    input.destinationBytes -= 4u;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidSpan);
    input.destinationBytes += 4u;
    input.destinationBytes = 0x100000000ull << 8;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidSpan);
    input.destinationBytes = 1920ull * 1088u * 4u;
    input.fenceAddress++;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidAddress);
    input.fenceAddress--;
    input.shaderAddress = 1ull << 48;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidAddress);
    input.shaderAddress = (1ull << 48) - 256u;
    assert(buildGnmPm4(input).error == Pm4Error::InvalidAddress);
    return 0;
}
