#include "platform/pc/memory/NativeMemory.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

namespace {
constexpr std::uint64_t PageSize = 0x1000;
constexpr std::uint64_t PageMask = 0x000ffffffffff000ULL;
constexpr std::uint64_t Q35LowEnd = 0x80000000ULL;
constexpr std::uint64_t Q35HighStart = 0x100000000ULL;
constexpr std::uint64_t HighestUserAddress = 0x00007fffffffffffULL;

bool kernelPointer(std::uint64_t value) {
    return value >= 0xffff800000000000ULL && value != std::numeric_limits<std::uint64_t>::max();
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::vector<std::string> readCmdline(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return {};
    const std::string bytes((std::istreambuf_iterator<char>(input)),
                            std::istreambuf_iterator<char>());
    std::vector<std::string> result;
    for (std::size_t begin = 0; begin < bytes.size();) {
        const auto end = bytes.find('\0', begin);
        if (end == std::string::npos) {
            if (begin != bytes.size())
                result.emplace_back(bytes.substr(begin));
            break;
        }
        if (end != begin)
            result.emplace_back(bytes.substr(begin, end - begin));
        begin = end + 1;
    }
    return result;
}

bool guestMatches(const std::vector<std::string> &arguments, const std::string &guest) {
    const std::string prefix = "guest=" + guest;
    for (std::size_t i = 0; i + 1 < arguments.size(); ++i) {
        if (arguments[i] == "-name" && arguments[i + 1].rfind(prefix, 0) == 0 &&
            (arguments[i + 1].size() == prefix.size() || arguments[i + 1][prefix.size()] == ','))
            return true;
    }
    return false;
}

std::optional<std::uint64_t> ramSize(const std::vector<std::string> &arguments) {
    constexpr std::string_view SizeKey = "\"size\":";
    for (const auto &argument : arguments) {
        if (argument.find("memory-backend-memfd") == std::string::npos)
            continue;
        const auto key = argument.find(SizeKey);
        if (key == std::string::npos)
            continue;
        std::size_t begin = key + SizeKey.size();
        while (begin < argument.size() && std::isspace(static_cast<unsigned char>(argument[begin])))
            ++begin;
        std::size_t end = begin;
        while (end < argument.size() && std::isdigit(static_cast<unsigned char>(argument[end])))
            ++end;
        if (end == begin)
            continue;
        try {
            return std::stoull(argument.substr(begin, end - begin));
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

bool q35Machine(const std::vector<std::string> &arguments) {
    return std::any_of(arguments.begin(), arguments.end(), [](const std::string &argument) {
        return argument.find("q35") != std::string::npos;
    });
}

template <typename T>
bool readValue(const NativeVirtualMemory &memory, std::uint64_t address, T &value) {
    static_assert(std::is_trivially_copyable_v<T>);
    return memory.read(address,
                       MutableBytes(reinterpret_cast<std::uint8_t *>(&value), sizeof(value))) == 0;
}

template <typename T>
std::optional<T> readValue(const NativeVirtualMemory &memory, std::uint64_t address) {
    T value{};
    if (!readValue(memory, address, value))
        return std::nullopt;
    return value;
}

struct PeLayout {
    std::uint32_t imageSize{};
    std::uint32_t exportRva{};
    std::uint32_t exportSize{};
};

std::optional<PeLayout> peLayout(NativeVirtualMemory &memory, std::uint64_t base) {
    std::array<std::uint8_t, 0x1000> header{};
    if (memory.read(base, MutableBytes(header)) != 0 || header[0] != 'M' || header[1] != 'Z')
        return std::nullopt;
    std::uint32_t pe{};
    std::memcpy(&pe, header.data() + 0x3c, sizeof(pe));
    if (pe > 0x800 || pe + 0x90 > header.size() ||
        std::memcmp(header.data() + pe, "PE\0\0", 4) != 0)
        return std::nullopt;
    const std::size_t optional = pe + 24;
    std::uint16_t magic{};
    std::memcpy(&magic, header.data() + optional, sizeof(magic));
    if (magic != 0x20b)
        return std::nullopt;
    PeLayout layout{};
    std::memcpy(&layout.imageSize, header.data() + optional + 0x38, sizeof(layout.imageSize));
    std::memcpy(&layout.exportRva, header.data() + optional + 0x70, sizeof(layout.exportRva));
    std::memcpy(&layout.exportSize, header.data() + optional + 0x74, sizeof(layout.exportSize));
    if (layout.imageSize < 0x1000 || layout.imageSize > 0x40000000 ||
        layout.exportRva >= layout.imageSize || layout.exportSize < 0x28)
        return std::nullopt;
    return layout;
}

std::optional<std::string> readCString(NativeVirtualMemory &memory, std::uint64_t address,
                                       std::size_t maximum = 256) {
    std::string result;
    result.reserve(std::min<std::size_t>(maximum, 64));
    for (std::size_t offset = 0; offset < maximum; offset += 64) {
        std::array<std::uint8_t, 64> bytes{};
        const std::size_t count = std::min(bytes.size(), maximum - offset);
        if (memory.read(address + offset, MutableBytes(bytes.data(), count)) != 0)
            return std::nullopt;
        for (std::size_t i = 0; i < count; ++i) {
            if (!bytes[i])
                return result;
            result.push_back(static_cast<char>(bytes[i]));
        }
    }
    return result;
}

std::optional<std::uint64_t> peExport(NativeVirtualMemory &memory, std::uint64_t base,
                                      std::string_view wanted) {
    const auto layout = peLayout(memory, base);
    if (!layout)
        return std::nullopt;
    std::array<std::uint8_t, 0x28> directory{};
    if (memory.read(base + layout->exportRva, MutableBytes(directory)) != 0)
        return std::nullopt;
    std::uint32_t functions{}, names{}, ordinals{}, numberFunctions{}, numberNames{};
    std::memcpy(&numberFunctions, directory.data() + 20, 4);
    std::memcpy(&numberNames, directory.data() + 24, 4);
    std::memcpy(&functions, directory.data() + 28, 4);
    std::memcpy(&names, directory.data() + 32, 4);
    std::memcpy(&ordinals, directory.data() + 36, 4);
    if (!numberFunctions || !numberNames || numberFunctions > 0x100000 || numberNames > 0x100000)
        return std::nullopt;
    std::vector<std::uint32_t> nameRvas(numberNames);
    std::vector<std::uint16_t> nameOrdinals(numberNames);
    if (memory.read(base + names, MutableBytes(reinterpret_cast<std::uint8_t *>(nameRvas.data()),
                                               nameRvas.size() * sizeof(nameRvas[0]))) != 0 ||
        memory.read(base + ordinals,
                    MutableBytes(reinterpret_cast<std::uint8_t *>(nameOrdinals.data()),
                                 nameOrdinals.size() * sizeof(nameOrdinals[0]))) != 0)
        return std::nullopt;
    for (std::size_t i = 0; i < nameRvas.size(); ++i) {
        const auto name = readCString(memory, base + nameRvas[i], 192);
        if (!name || *name != wanted || nameOrdinals[i] >= numberFunctions)
            continue;
        std::uint32_t functionRva{};
        if (memory.read(base + functions + nameOrdinals[i] * 4,
                        MutableBytes(reinterpret_cast<std::uint8_t *>(&functionRva),
                                     sizeof(functionRva))) != 0)
            return std::nullopt;
        if (functionRva >= layout->exportRva &&
            functionRva < layout->exportRva + layout->exportSize)
            return std::nullopt;
        return base + functionRva;
    }
    return std::nullopt;
}

std::optional<std::uint32_t> memberOffset(NativeVirtualMemory &memory, std::uint64_t function,
                                          bool allowLea) {
    std::array<std::uint8_t, 96> code{};
    if (!function || memory.read(function, MutableBytes(code)) != 0)
        return std::nullopt;
    for (std::size_t i = 0; i + 7 <= code.size(); ++i) {
        if (code[i] != 0x48 || (code[i + 1] != 0x8b && (!allowLea || code[i + 1] != 0x8d)))
            continue;
        const std::uint8_t modrm = code[i + 2];
        if ((modrm & 0xc7U) == 0x81U) {
            std::int32_t displacement{};
            std::memcpy(&displacement, code.data() + i + 3, sizeof(displacement));
            if (displacement >= 0 && displacement < 0x2000)
                return static_cast<std::uint32_t>(displacement);
        } else if ((modrm & 0xc7U) == 0x41U) {
            const auto displacement = static_cast<std::int8_t>(code[i + 3]);
            if (displacement >= 0)
                return static_cast<std::uint32_t>(displacement);
        }
    }
    return std::nullopt;
}

std::optional<std::string> readUnicode(NativeVirtualMemory &memory, std::uint64_t address) {
    struct UnicodeString {
        std::uint16_t length;
        std::uint16_t maximum;
        std::uint32_t padding;
        std::uint64_t buffer;
    } value{};
    if (!readValue(memory, address, value) || !value.buffer || value.length == 0 ||
        value.length > value.maximum || value.length > 0x1000 || (value.length & 1))
        return std::nullopt;
    std::vector<char16_t> text(value.length / 2);
    if (memory.read(value.buffer,
                    MutableBytes(reinterpret_cast<std::uint8_t *>(text.data()), value.length)) != 0)
        return std::nullopt;
    std::string result;
    result.reserve(text.size());
    for (const auto character : text)
        result.push_back(character < 0x80 ? static_cast<char>(character) : '?');
    return result;
}

std::vector<std::uint8_t> readImage(NativeVirtualMemory &memory, std::uint64_t base,
                                    std::size_t size) {
    std::vector<std::uint8_t> image(size);
    for (std::size_t offset = 0; offset < size; offset += PageSize) {
        const std::size_t count = std::min<std::size_t>(PageSize, size - offset);
        (void)memory.read(base + offset, MutableBytes(image.data() + offset, count));
    }
    return image;
}

std::optional<std::uint32_t> findKeyStateOffset(const std::vector<std::uint8_t> &image) {
    for (std::size_t i = 0; i + 15 <= image.size(); ++i) {
        if (image[i] != 0xb9 || image[i + 1] != 0x00 || image[i + 2] != 0x80 ||
            image[i + 3] != 0xff || image[i + 4] != 0xff || image[i + 6] != 0x22 ||
            image[i + 7] != 0xb4 || image[i + 13] != 0x41)
            continue;
        std::uint32_t offset{};
        std::memcpy(&offset, image.data() + i + 9, sizeof(offset));
        if (offset >= 0x1000 && offset < 0x10000)
            return offset;
    }
    return std::nullopt;
}

std::vector<std::uint32_t> findSessionSlots(const std::vector<std::uint8_t> &image,
                                            std::uint32_t build) {
    std::vector<std::uint32_t> result;
    for (std::size_t i = 0; i + 12 <= image.size(); ++i) {
        if (image[i] != 0x48 || image[i + 1] != 0x8b || image[i + 2] != 0x05)
            continue;
        const bool tail = build >= 22632 ? image[i + 7] == 0xff && image[i + 8] == 0xc9
                                         : image[i + 7] == 0x48 && image[i + 8] == 0x8b &&
                                               image[i + 9] == 0x04 && image[i + 10] == 0xc8;
        if (!tail)
            continue;
        std::int32_t relative{};
        std::memcpy(&relative, image.data() + i + 3, sizeof(relative));
        const std::int64_t rva = static_cast<std::int64_t>(i + 7) + relative;
        if (rva >= 0 && static_cast<std::uint64_t>(rva) < image.size())
            result.push_back(static_cast<std::uint32_t>(rva));
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

struct CursorLayout {
    std::uint32_t sensorOffset{};
    std::uint32_t virtualGetterSlot{};
    std::uint32_t xOffset{};
    std::uint32_t yOffset{};
};

std::optional<CursorLayout> decodeCursorLayout(NativeVirtualMemory &memory,
                                               const WindowsModuleInfo &module) {
    const auto function =
        peExport(memory, module.base, "LogicalCursorPosFromDpiAwarenessContext");
    if (!function || *function < module.base || *function >= module.base + module.size)
        return std::nullopt;
    std::array<std::uint8_t, 0x600> code{};
    if (memory.read(*function, MutableBytes(code)) != 0)
        return std::nullopt;

    CursorLayout layout{};
    bool foundSensor = false;
    bool foundPoint = false;
    for (std::size_t i = 0; i + 16 < code.size() && !foundSensor; ++i) {
        if (code[i] != 0x48 || code[i + 1] != 0x8b || code[i + 2] != 0x88)
            continue;
        std::memcpy(&layout.sensorOffset, code.data() + i + 3, sizeof(layout.sensorOffset));
        if (layout.sensorOffset < 0x100 || layout.sensorOffset >= 0x100000)
            continue;
        for (std::size_t j = i + 7; j + 7 < std::min<std::size_t>(i + 48, code.size()); ++j) {
            if (code[j] == 0x48 && code[j + 1] == 0x8b && code[j + 2] == 0x01 &&
                code[j + 3] == 0x48 && code[j + 4] == 0x8b && code[j + 5] == 0x40) {
                layout.virtualGetterSlot = code[j + 6];
                foundSensor = layout.virtualGetterSlot <= 0x80 &&
                              (layout.virtualGetterSlot % sizeof(std::uint64_t)) == 0;
                break;
            }
        }
    }
    for (std::size_t i = 0; i + 16 < code.size() && !foundPoint; ++i) {
        if (code[i] != 0x8b || code[i + 1] != 0x40)
            continue;
        for (std::size_t j = i + 3; j + 3 < std::min<std::size_t>(i + 24, code.size()); ++j) {
            if (code[j] != 0x41 || code[j + 1] != 0x8b || code[j + 2] != 0x40)
                continue;
            layout.xOffset = code[i + 2];
            layout.yOffset = code[j + 3];
            foundPoint = layout.xOffset >= sizeof(std::uint64_t) && layout.xOffset < 0x1000 &&
                         layout.yOffset == layout.xOffset + sizeof(std::int32_t);
            if (foundPoint)
                break;
        }
    }
    if (!foundSensor || !foundPoint)
        return std::nullopt;
    return layout;
}

std::optional<std::uint32_t> decodeCursorProcessorMember(NativeVirtualMemory &memory,
                                                         std::uint64_t function,
                                                         const WindowsModuleInfo &module) {
    for (unsigned depth = 0; depth < 3; ++depth) {
        if (function < module.base || function >= module.base + module.size)
            return std::nullopt;
        std::array<std::uint8_t, 96> code{};
        if (memory.read(function, MutableBytes(code)) != 0)
            return std::nullopt;
        std::size_t begin = 0;
        if (code[0] == 0xf3 && code[1] == 0x0f && code[2] == 0x1e && code[3] == 0xfa)
            begin = 4;
        while (begin < 12 && (code[begin] == 0x90 || code[begin] == 0xcc))
            ++begin;

        bool rbxIsThis = false;
        for (std::size_t i = begin; i + 7 <= code.size(); ++i) {
            if (code[i] == 0x48 && code[i + 1] == 0x8b && code[i + 2] == 0xd9)
                rbxIsThis = true;
            if (code[i] != 0x48 || code[i + 1] != 0x8b)
                continue;
            const auto operand = code[i + 2];
            if (operand == 0x81 || (operand == 0x83 && rbxIsThis)) {
                std::uint32_t offset{};
                std::memcpy(&offset, code.data() + i + 3, sizeof(offset));
                if (offset >= sizeof(std::uint64_t) && offset < 0x100000)
                    return offset;
            }
            if ((operand == 0x41 || (operand == 0x43 && rbxIsThis)) &&
                code[i + 3] >= sizeof(std::uint64_t))
                return code[i + 3];
        }
        if (begin + 5 <= code.size() && code[begin] == 0xe9) {
            std::int32_t relative{};
            std::memcpy(&relative, code.data() + begin + 1, sizeof(relative));
            function = function + begin + 5 + relative;
            continue;
        }
        return std::nullopt;
    }
    return std::nullopt;
}
}

class NativePhysicalMemory {
  public:
    ~NativePhysicalMemory() {
        if (mapping_ && mapping_ != MAP_FAILED)
            munmap(mapping_, static_cast<std::size_t>(size_));
        const auto writeMapping = writeMapping_.load(std::memory_order_acquire);
        if (writeMapping && writeMapping != MAP_FAILED)
            munmap(writeMapping, static_cast<std::size_t>(size_));
        if (fd_ >= 0)
            close(fd_);
    }

    static std::shared_ptr<NativePhysicalMemory> open(const std::string &guest,
                                                      std::string &error) {
        pid_t qemuPid = -1;
        std::uint64_t size = 0;
        bool q35 = false;
        std::error_code directoryError;
        for (std::filesystem::directory_iterator it("/proc", directoryError);
             !directoryError && it != std::filesystem::directory_iterator();
             it.increment(directoryError)) {
            const auto name = it->path().filename().string();
            if (name.empty() || !std::all_of(name.begin(), name.end(),
                                             [](unsigned char c) { return std::isdigit(c); }))
                continue;
            const auto arguments = readCmdline(it->path() / "cmdline");
            if (!guestMatches(arguments, guest))
                continue;
            const auto foundSize = ramSize(arguments);
            if (!foundSize || !*foundSize) {
                error = "QEMU memory-backend-memfd size is unavailable";
                return {};
            }
            qemuPid = static_cast<pid_t>(std::stol(name));
            size = *foundSize;
            q35 = q35Machine(arguments);
            break;
        }
        if (qemuPid < 0) {
            error = "QEMU process for guest '" + guest + "' was not found";
            return {};
        }
        if (size > std::numeric_limits<std::size_t>::max()) {
            error = "QEMU RAM size exceeds the host address space";
            return {};
        }

        std::vector<int> candidateFds;
        const auto fdPath = std::filesystem::path("/proc") / std::to_string(qemuPid) / "fd";
        for (std::filesystem::directory_iterator it(fdPath, directoryError);
             !directoryError && it != std::filesystem::directory_iterator();
             it.increment(directoryError)) {
            std::error_code linkError;
            const auto target = std::filesystem::read_symlink(it->path(), linkError).string();
            if (linkError || target.find("memfd:memory-backend-memfd") == std::string::npos)
                continue;
            try {
                candidateFds.push_back(std::stoi(it->path().filename().string()));
            } catch (...) {
            }
        }
        if (candidateFds.empty()) {
            error = "QEMU has no memory-backend-memfd file descriptor";
            return {};
        }

        const int pidfd = static_cast<int>(syscall(SYS_pidfd_open, qemuPid, 0));
        if (pidfd < 0) {
            error = "pidfd_open for QEMU failed: " + std::string(std::strerror(errno));
            return {};
        }
        int lastError = ENOENT;
        for (const int remoteFd : candidateFds) {
            const int fd = static_cast<int>(syscall(SYS_pidfd_getfd, pidfd, remoteFd, 0));
            if (fd < 0) {
                lastError = errno;
                continue;
            }
            struct stat statBuffer{};
            if (fstat(fd, &statBuffer) != 0 || statBuffer.st_size < 0 ||
                static_cast<std::uint64_t>(statBuffer.st_size) != size) {
                lastError = errno ? errno : EINVAL;
                close(fd);
                continue;
            }
            void *mapping =
                mmap(nullptr, static_cast<std::size_t>(size), PROT_READ, MAP_SHARED, fd, 0);
            lastError = errno;
            if (mapping == MAP_FAILED) {
                close(fd);
                continue;
            }
            close(pidfd);
            auto result = std::shared_ptr<NativePhysicalMemory>(new NativePhysicalMemory);
            result->mapping_ = mapping;
            result->fd_ = fd;
            result->size_ = size;
            result->q35_ = q35 && size >= 2816ULL * 1024 * 1024;
            const int descriptorFlags = fcntl(fd, F_GETFL);
            result->writable_ = descriptorFlags >= 0 && (descriptorFlags & O_ACCMODE) != O_RDONLY;
            return result;
        }
        close(pidfd);
        error =
            "could not duplicate and map QEMU RAM memfd: " + std::string(std::strerror(lastError));
        return {};
    }

    int read(std::uint64_t guestPhysical, std::uint8_t *output, std::size_t size) const {
        return copy(guestPhysical, output, size, false);
    }
    int write(std::uint64_t guestPhysical, const std::uint8_t *input, std::size_t size) const {
        if (!ensureWriteMapping())
            return -1;
        return copy(guestPhysical, const_cast<std::uint8_t *>(input), size, true);
    }
    GuestPhysicalMemoryMetadata metadata() const {
        const std::uint64_t guestEnd = q35_ ? size_ + Q35LowEnd : size_;
        return {guestEnd ? guestEnd - 1 : std::numeric_limits<std::uint64_t>::max(), size_,
                !writable_};
    }

  private:
    bool ensureWriteMapping() const {
        if (!writable_ || fd_ < 0)
            return false;
        auto mapping = writeMapping_.load(std::memory_order_acquire);
        if (mapping && mapping != MAP_FAILED)
            return true;
        std::lock_guard<std::mutex> lock(writeMutex_);
        mapping = writeMapping_.load(std::memory_order_relaxed);
        if (mapping && mapping != MAP_FAILED)
            return true;
        mapping = mmap(nullptr, static_cast<std::size_t>(size_), PROT_READ | PROT_WRITE,
                       MAP_SHARED, fd_, 0);
        if (mapping == MAP_FAILED)
            return false;
        writeMapping_.store(mapping, std::memory_order_release);
        return true;
    }

    int copy(std::uint64_t guestPhysical, std::uint8_t *bytes, std::size_t size, bool write) const {
        while (size) {
            std::uint64_t offset{};
            std::uint64_t available{};
            if (!q35_) {
                if (guestPhysical >= size_)
                    return -1;
                offset = guestPhysical;
                available = size_ - offset;
            } else if (guestPhysical < Q35LowEnd) {
                offset = guestPhysical;
                available = Q35LowEnd - guestPhysical;
            } else if (guestPhysical >= Q35HighStart &&
                       guestPhysical < Q35HighStart + size_ - Q35LowEnd) {
                offset = Q35LowEnd + guestPhysical - Q35HighStart;
                available = size_ - offset;
            } else {
                return -1;
            }
            const std::size_t count = static_cast<std::size_t>(
                std::min<std::uint64_t>(available, static_cast<std::uint64_t>(size)));
            auto *mapped =
                static_cast<std::uint8_t *>(
                    write ? writeMapping_.load(std::memory_order_acquire) : mapping_) +
                offset;
            std::atomic_signal_fence(std::memory_order_acquire);
            if (write)
                std::memcpy(mapped, bytes, count);
            else
                std::memcpy(bytes, mapped, count);
            std::atomic_signal_fence(write ? std::memory_order_release : std::memory_order_acquire);
            guestPhysical += count;
            bytes += count;
            size -= count;
        }
        return 0;
    }

    void *mapping_{};
    mutable std::atomic<void *> writeMapping_{nullptr};
    int fd_{-1};
    std::uint64_t size_{};
    bool q35_{};
    bool writable_{};
    mutable std::mutex writeMutex_;
};

GuestPhysicalMemory GuestPhysicalMemory::openQemu(const std::string &guest, std::string &error) {
    error.clear();
    return GuestPhysicalMemory(NativePhysicalMemory::open(guest, error));
}

bool windowsProcessNameMatches(std::string_view actual, std::string_view requested) {
    if (actual.empty() || requested.empty())
        return false;
    std::string requestedName(requested);
    if (const auto separator = requestedName.find_last_of("/\\"); separator != std::string::npos)
        requestedName.erase(0, separator + 1);
    const std::string actualLower = lower(std::string(actual));
    const std::string requestedLower = lower(std::move(requestedName));
    if (actualLower == requestedLower)
        return true;

    // EPROCESS::ImageFileName has room for 15 bytes. Current Windows builds retain at most
    // 14 name characters plus a terminator, while some builds can fill all 15 bytes.
    constexpr std::size_t MinimumTruncatedLength = 14;
    constexpr std::size_t ImageFileNameBytes = 15;
    return actualLower.size() >= MinimumTruncatedLength &&
           actualLower.size() <= ImageFileNameBytes && requestedLower.size() > actualLower.size() &&
           requestedLower.compare(0, actualLower.size(), actualLower) == 0;
}

int GuestPhysicalMemory::read(std::uint64_t address, MutableBytes output) const {
    return memory_ && (output.empty() || output.data())
               ? memory_->read(address, output.data(), output.size())
               : -1;
}

int GuestPhysicalMemory::readBatch(MutableReadRequests reads) const {
    if (!memory_ || (!reads.empty() && !reads.data()))
        return -1;
    for (std::size_t i = 0; i < reads.size(); ++i)
        if (read(reads.data()[i].address, reads.data()[i].data) != 0)
            return -1;
    return 0;
}

int GuestPhysicalMemory::write(std::uint64_t address, ConstBytes input) const {
    return memory_ && (input.empty() || input.data())
               ? memory_->write(address, input.data(), input.size())
               : -1;
}

GuestPhysicalMemoryMetadata GuestPhysicalMemory::metadata() const {
    return memory_ ? memory_->metadata() : GuestPhysicalMemoryMetadata{};
}

struct NativeVirtualMemory::TranslationCache {
    struct Entry {
        std::uint64_t virtualPage{std::numeric_limits<std::uint64_t>::max()};
        std::uint64_t physicalPage{};
        std::uint32_t generation{};
    };
    static constexpr std::size_t EntryCount = 1U << 16;
    std::array<Entry, EntryCount> entries{};
    std::uint64_t operations{};
    std::uint32_t generation{1};
    std::chrono::steady_clock::time_point lastReset{std::chrono::steady_clock::now()};

    void beginOperations(std::size_t count = 1) {
        const auto previous = operations;
        operations += std::max<std::size_t>(count, 1);
        if ((previous >> 8) == (operations >> 8))
            return;
        const auto now = std::chrono::steady_clock::now();
        if (now - lastReset < std::chrono::milliseconds(250))
            return;
        ++generation;
        if (!generation) {
            for (auto &entry : entries)
                entry.generation = 0;
            generation = 1;
        }
        lastReset = now;
    }

    void beginOperation() { beginOperations(); }
};

NativeVirtualMemory::NativeVirtualMemory(GuestPhysicalMemory physical, std::uint64_t dtb)
    : physical_(std::move(physical)), dtb_(dtb & PageMask),
      cache_(std::make_shared<TranslationCache>()) {}

namespace {
struct TranslationWalkCache {
    struct Entry {
        std::uint64_t address;
        std::uint64_t value;
    };
    static constexpr std::size_t EntryCount = 64;
    std::array<Entry, EntryCount> entries;
    std::uint64_t valid{};
};

std::optional<std::uint64_t> translate(const GuestPhysicalMemory &physical, std::uint64_t dtb,
                                       std::uint64_t address,
                                       NativeVirtualMemory::TranslationCache &cache,
                                       TranslationWalkCache *walkCache) {
    const std::uint64_t virtualPage = address >> 12;
    auto &cached = cache.entries[(virtualPage ^ (virtualPage >> 16)) &
                                 (NativeVirtualMemory::TranslationCache::EntryCount - 1)];
    if (cached.generation == cache.generation && cached.virtualPage == virtualPage)
        return cached.physicalPage + (address & (PageSize - 1));

    const std::array<std::uint64_t, 4> indexes{(address >> 39) & 0x1ff, (address >> 30) & 0x1ff,
                                               (address >> 21) & 0x1ff, (address >> 12) & 0x1ff};
    std::uint64_t entry{};
    auto readEntry = [&](std::uint64_t table, std::uint64_t index) {
        const auto entryAddress = (table & PageMask) + index * 8;
        if (walkCache) {
            const auto cacheIndex = static_cast<std::size_t>(
                ((entryAddress >> 3) ^ (entryAddress >> 12)) &
                (TranslationWalkCache::EntryCount - 1));
            const auto cacheBit = std::uint64_t{1} << cacheIndex;
            auto &cached = walkCache->entries[cacheIndex];
            if ((walkCache->valid & cacheBit) != 0 && cached.address == entryAddress) {
                entry = cached.value;
                return (entry & 1) != 0;
            }
            if (physical.read(entryAddress,
                              MutableBytes(reinterpret_cast<std::uint8_t *>(&entry),
                                           sizeof(entry))) != 0)
                return false;
            cached = {entryAddress, entry};
            walkCache->valid |= cacheBit;
        } else if (physical.read(entryAddress,
                                 MutableBytes(reinterpret_cast<std::uint8_t *>(&entry),
                                              sizeof(entry))) != 0) {
            return false;
        }
        return (entry & 1) != 0;
    };
    if (!readEntry(dtb, indexes[0]) || !readEntry(entry, indexes[1]))
        return std::nullopt;
    std::uint64_t translated{};
    if (entry & (1ULL << 7)) {
        translated = (entry & 0x000fffffc0000000ULL) + (address & 0x3fffffff);
    } else {
        if (!readEntry(entry, indexes[2]))
            return std::nullopt;
        if (entry & (1ULL << 7)) {
            translated = (entry & 0x000fffffffe00000ULL) + (address & 0x1fffff);
        } else {
            if (!readEntry(entry, indexes[3]))
                return std::nullopt;
            translated = (entry & PageMask) + (address & 0xfff);
        }
    }
    cached = {virtualPage, translated & ~(PageSize - 1), cache.generation};
    return translated;
}
}

int NativeVirtualMemory::read(std::uint64_t address, MutableBytes output) const {
    if (!physical_ || !cache_ || (!output.empty() && !output.data()))
        return -1;
    cache_->beginOperation();
    auto *destination = output.data();
    std::size_t remaining = output.size();
    while (remaining) {
        const auto physical = translate(physical_, dtb_, address, *cache_, nullptr);
        if (!physical)
            return -1;
        const std::size_t count = std::min<std::size_t>(remaining, PageSize - (address & 0xfff));
        if (physical_.read(*physical, MutableBytes(destination, count)) != 0)
            return -1;
        address += count;
        destination += count;
        remaining -= count;
    }
    return 0;
}

int NativeVirtualMemory::readBatch(MutableReadRequests reads) const {
    if (!physical_ || !cache_ || (!reads.empty() && !reads.data()))
        return -1;
    if (reads.empty())
        return 0;
    cache_->beginOperations(reads.size());
    TranslationWalkCache walkCache;
    for (std::size_t index = 0; index < reads.size(); ++index) {
        auto address = reads.data()[index].address;
        auto *destination = reads.data()[index].data.data();
        auto remaining = reads.data()[index].data.size();
        if (remaining && !destination)
            return -1;
        while (remaining) {
            const auto physical = translate(physical_, dtb_, address, *cache_, &walkCache);
            if (!physical)
                return -1;
            const auto count =
                std::min<std::size_t>(remaining, PageSize - (address & (PageSize - 1)));
            if (physical_.read(*physical, MutableBytes(destination, count)) != 0)
                return -1;
            address += count;
            destination += count;
            remaining -= count;
        }
    }
    return 0;
}

int NativeVirtualMemory::write(std::uint64_t address, ConstBytes input) const {
    if (!physical_ || !cache_ || (!input.empty() && !input.data()))
        return -1;
    cache_->beginOperation();
    const auto *source = input.data();
    std::size_t remaining = input.size();
    while (remaining) {
        const auto physical = translate(physical_, dtb_, address, *cache_, nullptr);
        if (!physical)
            return -1;
        const std::size_t count = std::min<std::size_t>(remaining, PageSize - (address & 0xfff));
        if (physical_.write(*physical, ConstBytes(source, count)) != 0)
            return -1;
        address += count;
        source += count;
        remaining -= count;
    }
    return 0;
}

bool WindowsKernel::create(const GuestPhysicalMemory &physical, std::uint64_t dtb,
                           std::uint64_t kernelBase, WindowsKernel &result, std::string &error) {
    error.clear();
    WindowsKernel candidate;
    candidate.physical_ = physical;
    candidate.memory_ = NativeVirtualMemory(physical, dtb);
    candidate.kernelBase_ = kernelBase;
    if (!peLayout(candidate.memory_, kernelBase)) {
        error = "kernel DTB does not map a valid PE image at the supplied ntoskrnl base";
        return false;
    }
    const auto systemPointer = peExport(candidate.memory_, kernelBase, "PsInitialSystemProcess");
    if (!systemPointer || !readValue(candidate.memory_, *systemPointer, candidate.systemProcess_) ||
        !kernelPointer(candidate.systemProcess_)) {
        error = "could not resolve PsInitialSystemProcess";
        return false;
    }

    const auto derive = [&](std::string_view exportName, bool allowLea) {
        const auto address = peExport(candidate.memory_, kernelBase, exportName);
        return address ? memberOffset(candidate.memory_, *address, allowLea) : std::nullopt;
    };
    const auto pid = derive("PsGetProcessId", false);
    const auto name = derive("PsGetProcessImageFileName", true);
    const auto section = derive("PsGetProcessSectionBaseAddress", false);
    const auto peb = derive("PsGetProcessPeb", false);
    if (!pid || !name || !section || *pid + 8 >= 0x2000) {
        error = "could not derive current EPROCESS offsets from ntoskrnl exports";
        return false;
    }
    candidate.offsets_.pid = *pid;
    candidate.offsets_.links = *pid + 8;
    candidate.offsets_.name = *name;
    candidate.offsets_.sectionBase = *section;
    candidate.offsets_.peb = peb.value_or(0);
    std::cerr << "  native EPROCESS layout: pid=+0x" << std::hex << candidate.offsets_.pid
              << " links=+0x" << candidate.offsets_.links << " name=+0x" << candidate.offsets_.name
              << " section=+0x" << candidate.offsets_.sectionBase << " peb=+0x"
              << candidate.offsets_.peb << std::dec << '\n';

    std::uint64_t systemDtb{};
    if (readValue(candidate.memory_,
                  candidate.systemProcess_ + candidate.offsets_.directoryTableBase, systemDtb)) {
        NativeVirtualMemory systemMemory(physical, systemDtb);
        if (peLayout(systemMemory, kernelBase))
            candidate.memory_ = std::move(systemMemory);
    }
    if (const auto build = peExport(candidate.memory_, kernelBase, "NtBuildNumber")) {
        std::uint32_t value{};
        if (readValue(candidate.memory_, *build, value))
            candidate.buildNumber_ = value & 0xffffU;
    }
    if (!candidate.refreshProcesses(error) || !candidate.refreshModules(error))
        return false;
    std::cerr << "  native Windows lists: processes=" << candidate.processes_.size()
              << " modules=" << candidate.modules_.size() << " build=" << candidate.buildNumber_
              << '\n';
    result = std::move(candidate);
    return true;
}

bool WindowsKernel::refreshProcesses(std::string &error) {
    processes_.clear();
    const std::uint64_t head = systemProcess_ + offsets_.links;
    std::uint64_t link = head;
    for (std::size_t count = 0; count < 65536; ++count) {
        if (!kernelPointer(link) || link < offsets_.links) {
            error = "EPROCESS list contains an invalid link";
            return false;
        }
        const std::uint64_t process = link - offsets_.links;
        std::uint64_t next{}, previous{}, dtb{};
        std::uint64_t pid64{};
        std::array<char, 15> name{};
        if (!readValue(memory_, link, next) || !readValue(memory_, link + 8, previous) ||
            !readValue(memory_, process + offsets_.pid, pid64) ||
            memory_.read(
                process + offsets_.name,
                MutableBytes(reinterpret_cast<std::uint8_t *>(name.data()), name.size())) != 0 ||
            !readValue(memory_, process + offsets_.directoryTableBase, dtb)) {
            error = "could not read the EPROCESS list";
            return false;
        }
        if (!kernelPointer(next) || !kernelPointer(previous)) {
            error = "EPROCESS list links failed validation";
            return false;
        }
        const auto terminator = std::find(name.begin(), name.end(), '\0');
        if (pid64 <= std::numeric_limits<std::uint32_t>::max() && terminator != name.begin())
            processes_.push_back({process, static_cast<std::uint32_t>(pid64),
                                  std::string(name.begin(), terminator), dtb & PageMask,
                                  Address_INVALID});
        link = next;
        if (link == head)
            return !processes_.empty();
    }
    error = "EPROCESS list exceeded its traversal bound";
    return false;
}

bool WindowsKernel::refreshModules(std::string &error) {
    modules_.clear();
    const auto listExport = peExport(memory_, kernelBase_, "PsLoadedModuleList");
    if (!listExport) {
        error = "could not resolve PsLoadedModuleList";
        return false;
    }
    std::uint64_t link{};
    if (!readValue(memory_, *listExport, link)) {
        error = "could not read PsLoadedModuleList";
        return false;
    }
    for (std::size_t count = 0; count < 65536 && link != *listExport; ++count) {
        if (!kernelPointer(link)) {
            error = "kernel module list contains an invalid link";
            return false;
        }
        std::uint64_t next{}, base{};
        std::uint32_t size{};
        if (!readValue(memory_, link, next) || !readValue(memory_, link + 0x30, base) ||
            !readValue(memory_, link + 0x40, size)) {
            error = "could not read the kernel module list";
            return false;
        }
        const auto fullName = readUnicode(memory_, link + 0x48).value_or(std::string{});
        const auto baseName = readUnicode(memory_, link + 0x58).value_or(std::string{});
        if (kernelPointer(base) && size >= 0x1000 && !baseName.empty())
            modules_.push_back({link, base, size, baseName, fullName});
        link = next;
    }
    if (modules_.empty()) {
        error = "kernel module list was empty";
        return false;
    }
    return true;
}

void WindowsKernel::process_info_list_callback(
    const std::function<bool(WindowsProcessInfo)> &callback) const {
    for (const auto &process : processes_)
        if (!callback(process))
            break;
}

bool WindowsKernel::refreshProcessList(std::string &error) { return refreshProcesses(error); }

int WindowsKernel::process_info_by_pid(std::uint32_t pid, WindowsProcessInfo *info) const {
    const auto found = std::find_if(processes_.begin(), processes_.end(),
                                    [pid](const auto &process) { return process.pid == pid; });
    if (!info || found == processes_.end())
        return -1;
    *info = *found;
    return 0;
}

int WindowsKernel::process_by_info(const WindowsProcessInfo &info, GuestProcess *process) const {
    if (!process || !info.dtb1)
        return -1;
    process->memory_ = NativeVirtualMemory(physical_, info.dtb1);
    process->info_ = info;
    (void)readValue(memory_, info.address + offsets_.sectionBase, process->sectionBase_);
    return 0;
}

int WindowsKernel::module_by_name(ConstBytes name, WindowsModuleInfo *module) const {
    if (!module || (!name.empty() && !name.data()))
        return -1;
    const std::string wanted =
        lower(std::string(reinterpret_cast<const char *>(name.data()), name.size()));
    const auto found = std::find_if(modules_.begin(), modules_.end(), [&](const auto &candidate) {
        return lower(candidate.name) == wanted;
    });
    if (found == modules_.end())
        return -1;
    *module = *found;
    return 0;
}

int WindowsKernel::keyboard(GuestKeyboard *keyboard) const {
    if (!keyboard)
        return -1;
    const auto moduleNamed = [&](std::string_view name) -> const WindowsModuleInfo * {
        const auto wanted = lower(std::string(name));
        const auto found = std::find_if(modules_.begin(), modules_.end(), [&](const auto &module) {
            return lower(module.name) == wanted;
        });
        return found == modules_.end() ? nullptr : &*found;
    };
    const WindowsModuleInfo *baseModule = moduleNamed("win32kbase.sys");
    const WindowsModuleInfo *slotsModule =
        moduleNamed(buildNumber_ >= 22632 ? "win32k.sys" : "win32ksgd.sys");
    if (!baseModule || !slotsModule)
        return -1;

    const std::array<std::string_view, 5> proxyNames{"winlogon.exe", "explorer.exe",
                                                     "taskhostw.exe", "smartscreen.exe", "dwm.exe"};
    for (const auto proxyName : proxyNames) {
        for (const auto &info : processes_) {
            if (lower(info.name) != proxyName || !info.dtb1)
                continue;
            NativeVirtualMemory proxy(physical_, info.dtb1);
            const auto baseImage =
                readImage(proxy, baseModule->base, static_cast<std::size_t>(baseModule->size));
            const auto slotsImage =
                readImage(proxy, slotsModule->base, static_cast<std::size_t>(slotsModule->size));
            const std::uint32_t keyOffset =
                findKeyStateOffset(baseImage).value_or(buildNumber_ >= 22632 ? 0x3808 : 0x36a8);
            auto slotRvas = findSessionSlots(slotsImage, buildNumber_);
            if (slotRvas.empty())
                slotRvas.push_back(buildNumber_ >= 26200   ? 0x86678
                                   : buildNumber_ >= 22632 ? 0x824f0
                                                           : 0x3110);

            std::uint32_t preferredSession = 1;
            if (offsets_.peb) {
                std::uint64_t peb{};
                if (readValue(memory_, info.address + offsets_.peb, peb) && peb >= 0x10000 &&
                    peb <= HighestUserAddress)
                    (void)readValue(proxy, peb + 0x2c0, preferredSession);
            }
            std::vector<std::uint32_t> sessions{preferredSession};
            for (std::uint32_t session = 1; session <= 8; ++session)
                if (std::find(sessions.begin(), sessions.end(), session) == sessions.end())
                    sessions.push_back(session);

            for (const auto slotRva : slotRvas) {
                std::uint64_t slots{};
                if (!readValue(proxy, slotsModule->base + slotRva, slots) || !slots)
                    continue;
                for (const auto session : sessions) {
                    if (!session)
                        continue;
                    std::uint64_t sessionSlot{}, sessionState{};
                    if (!readValue(proxy, slots + (session - 1) * 8, sessionSlot) ||
                        !readValue(proxy, sessionSlot, sessionState) || !sessionState)
                        continue;
                    std::array<std::uint8_t, 64> state{};
                    const std::uint64_t keyAddress = sessionState + keyOffset;
                    if (proxy.read(keyAddress, MutableBytes(state)) != 0)
                        continue;
                    keyboard->memory_ = std::move(proxy);
                    keyboard->slotEntryAddress_ = slots + (session - 1) * 8;
                    keyboard->keyStateOffset_ = keyOffset;
                    return 0;
                }
            }
        }
    }
    return -1;
}

int WindowsKernel::cursor(GuestCursor *cursor) const {
    if (!cursor)
        return -1;
    const auto moduleNamed = [&](std::string_view name) -> const WindowsModuleInfo * {
        const auto wanted = lower(std::string(name));
        const auto found = std::find_if(modules_.begin(), modules_.end(), [&](const auto &module) {
            return lower(module.name) == wanted;
        });
        return found == modules_.end() ? nullptr : &*found;
    };
    const WindowsModuleInfo *baseModule = moduleNamed("win32kbase.sys");
    const WindowsModuleInfo *slotsModule =
        moduleNamed(buildNumber_ >= 22632 ? "win32k.sys" : "win32ksgd.sys");
    if (!baseModule || !slotsModule || baseModule->size > 64 * 1024 * 1024 ||
        slotsModule->size > 64 * 1024 * 1024)
        return -1;

    const std::array<std::string_view, 5> proxyNames{"winlogon.exe", "explorer.exe",
                                                     "taskhostw.exe", "smartscreen.exe", "dwm.exe"};
    for (const auto proxyName : proxyNames) {
        for (const auto &info : processes_) {
            if (lower(info.name) != proxyName || !info.dtb1)
                continue;
            NativeVirtualMemory proxy(physical_, info.dtb1);
            const auto layout = decodeCursorLayout(proxy, *baseModule);
            if (!layout)
                continue;
            const auto slotsImage =
                readImage(proxy, slotsModule->base, static_cast<std::size_t>(slotsModule->size));
            auto slotRvas = findSessionSlots(slotsImage, buildNumber_);
            const std::array<std::uint32_t, 3> fallbackSlotRvas{0x86678, 0x824f0, 0x3110};
            for (const auto fallback : fallbackSlotRvas) {
                if (fallback < slotsModule->size &&
                    std::find(slotRvas.begin(), slotRvas.end(), fallback) == slotRvas.end())
                    slotRvas.push_back(fallback);
            }

            std::uint32_t preferredSession = 1;
            if (offsets_.peb) {
                std::uint64_t peb{};
                if (readValue(memory_, info.address + offsets_.peb, peb) && peb >= 0x10000 &&
                    peb <= HighestUserAddress)
                    (void)readValue(proxy, peb + 0x2c0, preferredSession);
            }
            std::vector<std::uint32_t> sessions{preferredSession};
            for (std::uint32_t session = 1; session <= 32; ++session)
                if (std::find(sessions.begin(), sessions.end(), session) == sessions.end())
                    sessions.push_back(session);

            for (const auto slotRva : slotRvas) {
                std::uint64_t slots{};
                if (!readValue(proxy, slotsModule->base + slotRva, slots) ||
                    !kernelPointer(slots))
                    continue;
                for (const auto session : sessions) {
                    if (!session)
                        continue;
                    std::uint64_t sessionSlot{}, sessionState{}, sensor{}, sensorVtable{}, getter{};
                    std::uint64_t processor{}, processorVtable{};
                    if (!readValue(proxy, slots + (session - 1) * sizeof(std::uint64_t),
                                   sessionSlot) ||
                        !kernelPointer(sessionSlot) || !readValue(proxy, sessionSlot, sessionState) ||
                        !kernelPointer(sessionState) ||
                        !readValue(proxy, sessionState + layout->sensorOffset, sensor) ||
                        !kernelPointer(sensor) || !readValue(proxy, sensor, sensorVtable) ||
                        sensorVtable < baseModule->base ||
                        sensorVtable >= baseModule->base + baseModule->size ||
                        !readValue(proxy, sensorVtable + layout->virtualGetterSlot, getter) ||
                        getter < baseModule->base || getter >= baseModule->base + baseModule->size)
                        continue;
                    const auto processorMember =
                        decodeCursorProcessorMember(proxy, getter, *baseModule);
                    if (!processorMember ||
                        !readValue(proxy, sensor + *processorMember, processor) ||
                        !kernelPointer(processor) ||
                        !readValue(proxy, processor, processorVtable) ||
                        processorVtable < baseModule->base ||
                        processorVtable >= baseModule->base + baseModule->size)
                        continue;
                    GuestCursorPosition position{};
                    const auto positionAddress = processor + layout->xOffset;
                    if (proxy.read(positionAddress,
                                   MutableBytes(reinterpret_cast<std::uint8_t *>(&position),
                                                sizeof(position))) != 0 ||
                        position.x < -1000000 || position.x > 1000000 ||
                        position.y < -1000000 || position.y > 1000000)
                        continue;
                    cursor->memory_ = std::move(proxy);
                    cursor->positionAddress_ = positionAddress;
                    return 0;
                }
            }
        }
    }
    return -1;
}
