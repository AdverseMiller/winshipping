#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

using Clock = std::chrono::steady_clock;

template <typename Action> bool measure(std::string_view name, Action action) {
    constexpr std::size_t warmup = 200;
    constexpr std::size_t samples = 2000;
    std::vector<std::uint64_t> elapsed;
    elapsed.reserve(samples);
    for (std::size_t index = 0; index < warmup + samples; ++index) {
        const auto start = Clock::now();
        if (action() != 0) { std::cerr << name << " failed at sample " << index << '\n'; return false; }
        const auto duration = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        if (index >= warmup) elapsed.push_back(static_cast<std::uint64_t>(duration));
    }
    std::sort(elapsed.begin(), elapsed.end());
    std::cout << name << " p50_ns=" << elapsed[samples / 2] << " p95_ns=" << elapsed[samples * 95 / 100] << " p99_ns=" << elapsed[samples * 99 / 100] << '\n';
    return true;
}

int main() {
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize < static_cast<long>(256 * sizeof(std::uint64_t))) return 2;
    void* page = mmap(nullptr, static_cast<std::size_t>(pageSize), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) return 2;
    auto* source = static_cast<std::uint64_t*>(page);
    for (std::size_t index = 0; index < 256; ++index) source[index] = 0xA5A5000000000000ULL + index;
    std::string error;
    auto memory = Winshipping::Platform::Linux::LinuxDirectMemory::attach(getpid(), error);
    if (!memory) { std::cerr << error << '\n'; munmap(page, static_cast<std::size_t>(pageSize)); return 2; }
    std::uint64_t single{};
    std::array<std::uint64_t, 256> results{};
    std::array<ReadRequest, 256> requests{};
    for (std::size_t index = 0; index < requests.size(); ++index) requests[index] = ReadRequest{reinterpret_cast<std::uint64_t>(&source[index]), MutableBytes(reinterpret_cast<char*>(&results[index]), sizeof(results[index]))};
    bool passed = measure("single_8_bytes", [&]() { return memory->read(reinterpret_cast<std::uint64_t>(&source[0]), MutableBytes(reinterpret_cast<char*>(&single), sizeof(single))); });
    for (const std::size_t count : {std::size_t{8}, std::size_t{64}, std::size_t{256}}) {
        const std::string name = "batch_" + std::to_string(count) + "x8_bytes";
        passed = measure(name, [&]() { return memory->readBatch(MutableReadRequests(requests.data(), count)); }) && passed;
    }
    for (std::size_t index = 0; index < results.size(); ++index) {
        if (results[index] != source[index]) { std::cerr << "read mismatch at " << index << '\n'; passed = false; break; }
    }
    if (single != source[0]) { std::cerr << "single read mismatch\n"; passed = false; }
    memory->detach();
    if (munmap(page, static_cast<std::size_t>(pageSize)) != 0) return 2;
    return passed ? 0 : 1;
}
