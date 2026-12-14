#include "platform/linux/memory/LinuxDirectMemory.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

int main() {
    const long pageSize = sysconf(_SC_PAGESIZE);
    assert(pageSize > 0);
    void* page = mmap(nullptr, static_cast<std::size_t>(pageSize), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(page != MAP_FAILED);
    auto* values = static_cast<std::uint64_t*>(page);
    values[0] = 0x123456789ABCDEF0ULL;
    values[1] = 0x0FEDCBA987654321ULL;
    std::string error;
    auto memory = Winshipping::Platform::Linux::LinuxDirectMemory::attach(getpid(), error);
    if (!memory) { std::cerr << error << '\n'; return 1; }

    std::array<std::uint64_t, 2> results{};
    std::array<ReadRequest, 2> reads{{{reinterpret_cast<std::uint64_t>(&values[0]), MutableBytes(reinterpret_cast<char*>(&results[0]), sizeof(results[0]))}, {reinterpret_cast<std::uint64_t>(&values[1]), MutableBytes(reinterpret_cast<char*>(&results[1]), sizeof(results[1]))}}};
    assert(memory->readBatch(MutableReadRequests(reads)) == 0);
    assert(results[0] == values[0] && results[1] == values[1]);

    const std::uint64_t replacement = 0xA55A55A55A55A55AULL;
    assert(memory->write(reinterpret_cast<std::uint64_t>(&values[0]), ConstBytes(reinterpret_cast<const char*>(&replacement), sizeof(replacement))) == 0);
    assert(values[0] == replacement);

    assert(munmap(page, static_cast<std::size_t>(pageSize)) == 0);
    page = mmap(page, static_cast<std::size_t>(pageSize), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    assert(page != MAP_FAILED);
    values = static_cast<std::uint64_t*>(page);
    values[0] = 0x1122334455667788ULL;
    std::uint64_t fresh{};
    assert(memory->read(reinterpret_cast<std::uint64_t>(&values[0]), MutableBytes(reinterpret_cast<char*>(&fresh), sizeof(fresh))) == 0);
    assert(fresh == values[0]);
    assert(munmap(page, static_cast<std::size_t>(pageSize)) == 0);
    std::cout << "direct memory read, batch, write, and remap passed\n";
    return 0;
}
