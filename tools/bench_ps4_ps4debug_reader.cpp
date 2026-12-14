#include "platform/ps4/memory/Ps4debugProcessMemory.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr std::uint64_t BaseAddress = 0x20000000;
constexpr std::size_t BackingBytes = 2 * 1024 * 1024;
constexpr int Repetitions = 5;
constexpr int FramesPerRepetition = 3000;
std::vector<std::uint8_t> backing(BackingBytes);
std::uint64_t readCalls{};
std::uint64_t readBytes{};
volatile std::uint64_t resultSink{};

std::int32_t fakeKernelRead(std::int32_t pid, std::uint64_t address, void* destination, std::size_t length) {
    if (pid != 66 || !destination || address < BaseAddress || length > BackingBytes || address - BaseAddress > BackingBytes - length) return -1;
    ++readCalls;
    readBytes += length;
    std::memcpy(destination, backing.data() + static_cast<std::size_t>(address - BaseAddress), length);
    return 0;
}

struct Measurement {
    double microsecondsPerFrame{};
    double callsPerFrame{};
    double bytesPerFrame{};
};

Measurement measure(std::size_t requestCount, std::size_t stride, bool batch) {
    Winshipping::Ps4::Ps4debugProcessMemory memory{66, fakeKernelRead};
    std::vector<std::uint64_t> values(requestCount);
    std::vector<ReadRequest> requests;
    requests.reserve(requestCount);
    for (std::size_t index = 0; index < requestCount; ++index) requests.push_back(ReadRequest{BaseAddress + index * stride, MutableBytes{reinterpret_cast<std::uint8_t*>(&values[index]), sizeof(values[index])}});
    std::vector<double> timings;
    timings.reserve(Repetitions);
    double calls{};
    double bytes{};
    for (int repetition = 0; repetition < Repetitions; ++repetition) {
        readCalls = 0;
        readBytes = 0;
        const auto started = std::chrono::steady_clock::now();
        for (int frame = 0; frame < FramesPerRepetition; ++frame) {
            if (batch) {
                if (memory.readBatch(MutableReadRequests{requests}) != 0) throw std::runtime_error("batched fake read failed");
            } else {
                for (const ReadRequest& request : requests) {
                    if (memory.read(request.address, request.data) != 0) throw std::runtime_error("individual fake read failed");
                }
            }
            resultSink = resultSink ^ values[static_cast<std::size_t>(frame) % requestCount];
        }
        const auto elapsed = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - started).count();
        timings.push_back(elapsed / FramesPerRepetition);
        calls = static_cast<double>(readCalls) / FramesPerRepetition;
        bytes = static_cast<double>(readBytes) / FramesPerRepetition;
    }
    std::sort(timings.begin(), timings.end());
    return Measurement{timings[timings.size() / 2], calls, bytes};
}

void print(const std::string& name, std::size_t count, std::size_t stride, bool batch) {
    const Measurement result = measure(count, stride, batch);
    std::cout << std::left << std::setw(17) << name << std::setw(12) << (batch ? "batch" : "individual") << std::right << std::setw(10) << std::fixed << std::setprecision(2) << result.microsecondsPerFrame << std::setw(12) << result.callsPerFrame << std::setw(14) << result.bytesPerFrame << '\n';
}

}

int main() {
    for (std::size_t index = 0; index < backing.size(); ++index) backing[index] = static_cast<std::uint8_t>(index * 17u + 3u);
    std::cout << "scenario         mode          us/frame  calls/frame   bytes/frame\n";
    print("packed-48", 128, 48, false);
    print("packed-48", 128, 48, true);
    print("spaced-256", 64, 256, false);
    print("spaced-256", 64, 256, true);
    print("sparse-4096", 128, 4096, false);
    print("sparse-4096", 128, 4096, true);
    return 0;
}
