#include "platform/ps4/display/ingame/GnmPm4.hpp"

namespace Winshipping::Ps4::Ingame {
namespace {

// Packet order and constants follow VCFG classic/source/main.c build_dcb_post8 (MIT); see VCFG-LICENSE.txt.
constexpr std::uint64_t GpuAddressLimit = 1ull << 48;

std::uint32_t packet3(std::uint32_t opcode, std::uint32_t bodyWords, std::uint32_t shaderType) { return 0xc0000000u | ((bodyWords - 1u) << 16) | (opcode << 8) | (shaderType << 1); }

bool validRange(std::uint64_t address, std::uint64_t bytes, std::uint64_t alignment) { return address && bytes && !(address & (alignment - 1u)) && address < GpuAddressLimit && bytes <= GpuAddressLimit - address; }

bool overlaps(std::uint64_t first, std::uint64_t firstBytes, std::uint64_t second, std::uint64_t secondBytes) { return first < second + secondBytes && second < first + firstBytes; }

struct Emitter {
    GnmPm4Stream stream{};
    bool valid{true};

    void add(std::uint32_t word) {
        if (stream.wordCount >= sizeof(stream.words) / sizeof(stream.words[0])) {
            valid = false;
            return;
        }
        stream.words[stream.wordCount++] = word;
    }

    void event(std::uint32_t eventId) { add(packet3(0x46u, 1u, 0u)); add(eventId); }

    void eventWriteEop(std::uint64_t address, const GnmSlotTicket& ticket) {
        add(packet3(0x47u, 5u, 0u)); add(0x00000528u); add(static_cast<std::uint32_t>(address)); add(0x40000000u | (static_cast<std::uint32_t>(address >> 32) & 0xffffu)); add(ticket.sequence); add(ticket.generation);
    }

    void wait(std::uint64_t address, std::uint32_t sequence) {
        add(packet3(0x3cu, 6u, 0u)); add(0x13u); add(static_cast<std::uint32_t>(address)); add(static_cast<std::uint32_t>(address >> 32)); add(sequence); add(0xffffffffu); add(0x0au);
    }

    void acquire(std::uint32_t control, std::uint32_t size, std::uint64_t address) {
        add(packet3(0x58u, 6u, 0u)); add(control); add(size); add(0u); add(static_cast<std::uint32_t>(address >> 8)); add(static_cast<std::uint32_t>(address >> 40)); add(0x0au);
    }

    void setShaderRegisters(std::uint32_t first, std::uint32_t second, std::uint32_t third) { add(packet3(0x76u, 3u, 1u)); add(first); add(second); add(third); }
};

}

Pm4Result buildGnmPm4(const GnmPm4Input& input) {
    if (input.submissionPath != GnmSubmissionPath::DecoupledVideoOutFlip) return {{}, Pm4Error::UnsupportedSubmissionPath};
    if (!validRange(input.destinationAddress, input.destinationBytes, 256u) || !validRange(input.shaderAddress, input.shaderBytes, 256u) || !validRange(input.tableAddress, input.tableBytes, 32u) || !validRange(input.fenceAddress, input.fenceBytes, 8u)) return {{}, Pm4Error::InvalidAddress};
    if (input.destinationBytes < 256u || (input.destinationBytes & 255u) || input.destinationBytes >> 8 > 0xffffffffull || input.shaderBytes < 256u || (input.shaderBytes & 255u) || input.tableBytes < 0x230u || input.fenceBytes < 16u) return {{}, Pm4Error::InvalidSpan};
    if (overlaps(input.destinationAddress, input.destinationBytes, input.shaderAddress, input.shaderBytes) || overlaps(input.destinationAddress, input.destinationBytes, input.tableAddress, input.tableBytes) || overlaps(input.destinationAddress, input.destinationBytes, input.fenceAddress, input.fenceBytes) || overlaps(input.shaderAddress, input.shaderBytes, input.tableAddress, input.tableBytes) || overlaps(input.shaderAddress, input.shaderBytes, input.fenceAddress, input.fenceBytes) || overlaps(input.tableAddress, input.tableBytes, input.fenceAddress, input.fenceBytes)) return {{}, Pm4Error::OverlappingRanges};
    if (!input.ticket.sequence || !input.ticket.generation || input.ticket.slot >= 8u) return {{}, Pm4Error::InvalidTicket};
    if (!input.dispatchGroupsX || input.dispatchGroupsX > 512u || !input.dispatchGroupsY || input.dispatchGroupsY > 512u) return {{}, Pm4Error::InvalidDispatch};
    if (!input.shaderRsrc1 || !input.shaderRsrc2) return {{}, Pm4Error::InvalidShaderResources};

    Emitter out{};
    const std::uint64_t startLabel = input.fenceAddress + 8u;
    out.event(0x0000002eu);
    out.event(0x00000407u);
    out.eventWriteEop(startLabel, input.ticket);
    out.wait(startLabel, input.ticket.sequence);
    out.acquire(0x82003fc0u, static_cast<std::uint32_t>(input.destinationBytes >> 8), input.destinationAddress);
    out.acquire(0x80c40000u, 1u, 0u);
    out.acquire(0x88400000u, 1u, 0u);
    out.add(packet3(0x76u, 4u, 1u)); out.add(0x207u); out.add(64u); out.add(1u); out.add(1u);
    out.setShaderRegisters(0x240u, static_cast<std::uint32_t>(input.tableAddress), static_cast<std::uint32_t>(input.tableAddress >> 32));
    out.setShaderRegisters(0x20cu, static_cast<std::uint32_t>(input.shaderAddress >> 8), static_cast<std::uint32_t>(input.shaderAddress >> 40));
    out.setShaderRegisters(0x212u, input.shaderRsrc1, input.shaderRsrc2);
    out.add(packet3(0x15u, 4u, 1u)); out.add(input.dispatchGroupsX); out.add(input.dispatchGroupsY); out.add(1u); out.add(1u);
    out.event(0x00000407u);
    out.acquire(0x80400000u, 1u, 0u);
    out.eventWriteEop(input.fenceAddress, input.ticket);
    out.wait(input.fenceAddress, input.ticket.sequence);
    out.acquire(0x80c40000u, 1u, 0u);
    if (!out.valid) return {{}, Pm4Error::Overflow};
    return {out.stream, Pm4Error::None};
}

Pm4Result buildIntegratedGnmPm4Body(const GnmPm4Input& input) {
    if (input.submissionPath != GnmSubmissionPath::IntegratedSubmitAndFlip) return {{}, Pm4Error::UnsupportedSubmissionPath};
    GnmPm4Input body = input;
    body.submissionPath = GnmSubmissionPath::DecoupledVideoOutFlip;
    // The completion EOP is after our dispatch, but the game's prepareFlip tail is appended after this body.
    return buildGnmPm4(body);
}

}
