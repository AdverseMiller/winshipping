#include "platform/ps4/Ps4ProcessMemory.hpp"
#include "platform/ps4/display/VideoOutHostCommand.hpp"
#include "platform/ps4/display/trace/GnmImportHostCommand.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::string host;
    std::string titleId{"CUSA07022"};
    std::uint16_t port{744};
    bool benchmark{};
    bool videoOutManager{};
    bool gnmSubmitImport{};
    for (int index = 1; index < argc; ++index) {
        const std::string option = argv[index];
        if (option == "--host" && index + 1 < argc) host = argv[++index];
        else if (option == "--title" && index + 1 < argc) titleId = argv[++index];
        else if (option == "--port" && index + 1 < argc) {
            const long value = std::strtol(argv[++index], nullptr, 10);
            if (value <= 0 || value > 65535) { std::cerr << "invalid port\n"; return 2; }
            port = static_cast<std::uint16_t>(value);
        } else if (option == "--bench-reads") benchmark = true;
        else if (option == "--videoout-manager") videoOutManager = true;
        else if (option == "--gnm-import-slot") gnmSubmitImport = true;
        else { std::cerr << "usage: winshipping-ps4-probe --host ADDRESS [--title CUSA07022] [--port 744] [--bench-reads | --videoout-manager | --gnm-import-slot]\n"; return 2; }
    }
    if (host.empty()) { std::cerr << "PS4 host is required\n"; return 2; }
    if (static_cast<int>(benchmark) + static_cast<int>(videoOutManager) + static_cast<int>(gnmSubmitImport) > 1) { std::cerr << "choose one PS4 probe mode per run\n"; return 2; }
    if (videoOutManager && titleId != "CUSA07022") { std::cerr << "VideoOut manager probe is pinned to CUSA07022\n"; return 2; }
    if (gnmSubmitImport && titleId != "CUSA07022") { std::cerr << "GNM submit import probe is pinned to CUSA07022\n"; return 2; }
    std::string error;
    auto memory = Winshipping::Ps4::Ps4ProcessMemory::attachForeground(host, port, titleId, error);
    if (!memory) { std::cerr << error << '\n'; return 1; }
    if (videoOutManager) {
        const auto read = [](void* context, std::uint64_t address, void* output, std::size_t length) { return static_cast<Winshipping::Ps4::Ps4ProcessMemory*>(context)->read(address, MutableBytes{static_cast<std::uint8_t*>(output), length}) == 0; };
        const auto verify = [](void* context, std::string& message) { return static_cast<Winshipping::Ps4::Ps4ProcessMemory*>(context)->verifyIdentity(message); };
        if (!Winshipping::Ps4::Display::printVideoOutManagerCandidate(memory->process(), memory->imageBase(), {memory.get(), read, verify}, std::cout, error)) { std::cerr << error << '\n'; return 1; }
        return 0;
    }
    if (gnmSubmitImport) {
        const auto read = [](void* context, std::uint64_t address, void* output, std::size_t length) { return static_cast<Winshipping::Ps4::Ps4ProcessMemory*>(context)->read(address, MutableBytes{static_cast<std::uint8_t*>(output), length}) == 0; };
        const auto verify = [](void* context, std::string& message) { return static_cast<Winshipping::Ps4::Ps4ProcessMemory*>(context)->verifyIdentity(message); };
        const auto maps = [](void* context, std::vector<Winshipping::Ps4::MemoryMap>& output) { output = static_cast<Winshipping::Ps4::Ps4ProcessMemory*>(context)->maps(); return true; };
        if (!Winshipping::Ps4::Display::Trace::printGnmSubmitImportCandidate(memory->process(), memory->imageBase(), memory->imageSize(), {memory.get(), read, verify, maps}, std::cout, error)) { std::cerr << error << '\n'; return 1; }
        return 0;
    }
    std::array<std::uint8_t, 32> sample{};
    if (memory->read(memory->imageBase(), MutableBytes{sample}) != 0) { std::cerr << memory->lastError() << '\n'; return 1; }
    if (!memory->verifyIdentity(error)) { std::cerr << error << '\n'; return 1; }
    std::cout << "PS4 title=" << memory->process().titleId << " pid=" << memory->process().pid << " name=" << memory->process().name << " base=0x" << std::hex << memory->imageBase() << " size=0x" << memory->imageSize() << " first32=";
    for (std::uint8_t byte : sample) std::cout << std::setw(2) << std::setfill('0') << static_cast<unsigned>(byte);
    std::cout << std::dec << '\n';
    if (benchmark) {
        std::array<std::array<std::uint8_t, 8>, 64> individual{};
        std::array<std::array<std::uint8_t, 8>, 64> batched{};
        std::vector<ReadRequest> requests;
        requests.reserve(individual.size());
        const auto individualStart = std::chrono::steady_clock::now();
        for (std::size_t index = 0; index < individual.size(); ++index) {
            if (memory->read(memory->imageBase() + 0x1000 + index * 16, MutableBytes{individual[index]}) != 0) { std::cerr << memory->lastError() << '\n'; return 1; }
        }
        const auto individualTime = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - individualStart);
        for (std::size_t index = 0; index < batched.size(); ++index) requests.push_back(ReadRequest{memory->imageBase() + 0x1000 + index * 16, MutableBytes{batched[index]}});
        const auto batchStart = std::chrono::steady_clock::now();
        if (memory->readBatch(MutableReadRequests{requests}) != 0) { std::cerr << memory->lastError() << '\n'; return 1; }
        const auto batchTime = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - batchStart);
        if (individual != batched) { std::cerr << "PS4 batched read differed from individual reads\n"; return 1; }
        std::cout << "PS4 read benchmark: 64 individual=" << individualTime.count() << "us batched=" << batchTime.count() << "us identical=yes\n";
    }
    return 0;
}
