#include "platform/pc/display/Tu104PersistentPlane.hpp"
#include "platform/pc/display/Tu104PersistentPlaneLogic.hpp"

#include "box_stream_protocol.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

#include <libvirt/libvirt.h>
#include <linux/vfio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
constexpr std::uint64_t Bar0Window = 0x1700;
constexpr std::uint64_t PraminOffset = 0x700000;
constexpr std::uint64_t PraminSize = 0x100000;
constexpr std::uint64_t DisplayInstanceRegister = 0x610014;
constexpr std::uint64_t DisplayCapabilitiesBase = 0x640000;
constexpr std::uint64_t WindowMethodBase = 0x690000;
constexpr std::uint64_t CoreUser = 0x680000;
constexpr std::uint64_t WindowUser = 0x690000;
constexpr std::uint64_t ChannelPushBase = 0x610b20;
constexpr std::uint64_t Bar1Block = 0xb80f40;
constexpr std::uint64_t MmuInvalidatePdb = 0xb830a0;
constexpr std::uint64_t MmuInvalidateUpperPdb = 0xb830a4;
constexpr std::uint64_t MmuInvalidate = 0xb830b0;
constexpr std::uint64_t Bar1ApertureBytes = 0x10000000;
constexpr std::uint64_t Page2M = 0x200000;
constexpr std::uint64_t DriverTailGuardBytes = 0x20000;
// A native 2560x1440 A8R8G8B8 surface occupies 0xe10000 bytes and therefore
// spans eight aligned 2 MiB BAR1 entries. Keep this bounded to the largest
// surface currently exercised by the retained backend while allowing its
// advertised native-resolution 1440p path.
constexpr std::size_t MaxSparseBar1Pdes = 8;
constexpr std::size_t MaxBackingAllocations = 4;
// Bit 26 is the window scanout-active indication. Windows normally leaves
// bit 27 set as well, but an externally installed C57E plane is visibly live
// with only bit 26 asserted.
constexpr std::uint32_t WindowScanoutActive = 0x04000000;
// State versions before direct BAR1 stored a host IOVA in this field. Direct
// BAR1 versions retain a distinct tag for backward-compatible cleanup; it is
// never mapped into an IOMMU.
constexpr std::uint64_t DirectBar1StateTag = 0x1000000000ULL;
constexpr std::uint64_t LegacyHostIova = 0x700000000000ULL;
constexpr unsigned WindowCount = 8;

const char *displayExceptionReason(std::uint32_t value) {
    switch (value) {
    case 0:
        return "NONE";
    case 1:
        return "PUSHBUFFER_ERR";
    case 2:
        return "TRAP";
    case 3:
        return "RESERVED_METHOD";
    case 4:
        return "INVALID_ARG";
    case 5:
        return "INVALID_STATE";
    case 7:
        return "UNRESOLVABLE_HANDLE";
    default:
        return "UNKNOWN";
    }
}

std::string displayExceptionDetail(std::uint32_t stat, std::uint32_t data, std::uint32_t code) {
    const auto reason = (stat >> 12) & 7;
    const auto method = (stat & 0xfff) << 2;
    std::ostringstream detail;
    detail << "stat=0x" << std::hex << stat << " reason=0x" << reason << " ("
           << displayExceptionReason(reason) << ") method=0x" << method << " data=0x" << data
           << " code=0x" << code;
    if (code == 0x1d)
        detail << " (NV_ERR_INVALID_ACCESS_TYPE)";
    return detail.str();
}

class PlaneTemporarilyUnavailable : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

class DisplayWindowReclaimed : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

std::string readText(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return {};
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

std::optional<std::uint64_t> parseNumber(std::string value, int base = 0) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
        value.pop_back();
    try {
        std::size_t used = 0;
        const auto number = std::stoull(value, &used, base);
        if (used != value.size())
            return std::nullopt;
        return number;
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

int duplicateRemoteFd(pid_t pid, int remote) {
    const int pidfd = static_cast<int>(syscall(SYS_pidfd_open, pid, 0));
    if (pidfd < 0)
        throw std::runtime_error("pidfd_open: " + std::string(std::strerror(errno)));
    const int local = static_cast<int>(syscall(SYS_pidfd_getfd, pidfd, remote, 0));
    const int saved = errno;
    close(pidfd);
    if (local < 0)
        throw std::runtime_error("pidfd_getfd: " + std::string(std::strerror(saved)));
    return local;
}

pid_t qemuPid(const std::string &domain) {
    if (domain.empty() || domain.find('/') != std::string::npos)
        throw std::runtime_error("invalid domain name");
    const auto number = parseNumber(readText("/run/libvirt/qemu/" + domain + ".pid"));
    if (!number || !*number ||
        *number > static_cast<std::uint64_t>(std::numeric_limits<pid_t>::max()))
        throw std::runtime_error("could not resolve QEMU PID");
    return static_cast<pid_t>(*number);
}

std::uint64_t qemuStartTime(pid_t pid) {
    const std::string stat = readText("/proc/" + std::to_string(pid) + "/stat");
    const auto close = stat.rfind(") ");
    if (close == std::string::npos)
        throw std::runtime_error("could not read QEMU start time");
    std::istringstream fields(stat.substr(close + 2));
    std::string value;
    for (unsigned field = 3; field <= 22; ++field) {
        if (!(fields >> value))
            throw std::runtime_error("could not parse QEMU start time");
    }
    const auto parsed = parseNumber(value);
    if (!parsed)
        throw std::runtime_error("invalid QEMU start time");
    return *parsed;
}

void requireQemuIdentity(const std::string &domain, pid_t expectedPid,
                         std::uint64_t expectedStartTime) {
    if (qemuPid(domain) != expectedPid || qemuStartTime(expectedPid) != expectedStartTime)
        throw std::runtime_error("QEMU restarted during persistent-plane setup");
}

struct RemoteFds {
    int vfio{-1};
    int ram{-1};
    std::uint64_t ramSize{};
};

RemoteFds findRemoteFds(pid_t pid) {
    RemoteFds result;
    std::vector<int> vfio;
    std::vector<std::pair<int, std::uint64_t>> ram;
    const auto root = std::filesystem::path("/proc") / std::to_string(pid) / "fd";
    for (const auto &entry : std::filesystem::directory_iterator(root)) {
        const auto parsed = parseNumber(entry.path().filename().string());
        if (!parsed || *parsed > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
            continue;
        const int number = static_cast<int>(*parsed);
        std::error_code error;
        const std::string target = std::filesystem::read_symlink(entry.path(), error).string();
        if (error)
            continue;
        if (target.find("memfd:memory-backend-memfd") != std::string::npos) {
            const int local = duplicateRemoteFd(pid, number);
            struct stat info{};
            if (fstat(local, &info) == 0 && info.st_size > 0)
                ram.emplace_back(number, static_cast<std::uint64_t>(info.st_size));
            close(local);
        }
    }
    const auto infoRoot = std::filesystem::path("/proc") / std::to_string(pid) / "fdinfo";
    for (const auto &entry : std::filesystem::directory_iterator(infoRoot)) {
        const std::string text = readText(entry.path());
        if (text.find("vfio-device-syspath:") == std::string::npos)
            continue;
        const auto parsed = parseNumber(entry.path().filename().string());
        if (!parsed)
            continue;
        const auto pos = text.find("vfio-device-syspath:");
        const auto end = text.find('\n', pos);
        std::string path = text.substr(pos + 21, end - (pos + 21));
        while (!path.empty() && std::isspace(static_cast<unsigned char>(path.front())))
            path.erase(path.begin());
        const auto vendor = parseNumber(readText(std::filesystem::path(path) / "vendor"));
        const auto cls = parseNumber(readText(std::filesystem::path(path) / "class"));
        if (vendor && cls && *vendor == 0x10de && (*cls >> 16) == 3)
            vfio.push_back(static_cast<int>(*parsed));
    }
    if (vfio.size() != 1 || ram.size() != 1)
        throw std::runtime_error("expected one NVIDIA VFIO fd and RAM memfd");
    result.vfio = vfio.front();
    result.ram = ram.front().first;
    result.ramSize = ram.front().second;
    return result;
}

struct Region {
    std::uint64_t flags{}, size{}, offset{};
};

Region regionInfo(int fd, unsigned index) {
    vfio_region_info info{};
    info.argsz = sizeof(info);
    info.index = index;
    if (ioctl(fd, VFIO_DEVICE_GET_REGION_INFO, &info) != 0)
        throw std::runtime_error("VFIO_DEVICE_GET_REGION_INFO failed");
    return {info.flags, info.size, info.offset};
}

class Hardware {
  public:
    Hardware(pid_t pid, int remoteFd) : fd_(duplicateRemoteFd(pid, remoteFd)) {
        region_ = regionInfo(fd_, VFIO_PCI_BAR0_REGION_INDEX);
        bar1Region_ = regionInfo(fd_, VFIO_PCI_BAR1_REGION_INDEX);
        const auto required = static_cast<std::uint64_t>(
            VFIO_REGION_INFO_FLAG_READ | VFIO_REGION_INFO_FLAG_WRITE | VFIO_REGION_INFO_FLAG_MMAP);
        if ((bar1Region_.flags & required) != required || bar1Region_.size < Bar1ApertureBytes)
            throw std::runtime_error("BAR1 is not a writable mmap aperture");
        bar0_ = static_cast<volatile std::uint8_t *>(
            mmap(nullptr, region_.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, region_.offset));
        if (bar0_ == MAP_FAILED) {
            bar0_ = nullptr;
            throw std::runtime_error("could not map BAR0");
        }
        chipset_ = (read32(0) >> 20) & 0x1ff;
        profile_ = tu104_plane_detail::persistentGpuProfile(chipset_);
        if (!profile_) {
            std::ostringstream message;
            message << "unsupported persistent-plane GPU chipset 0x" << std::hex << chipset_;
            throw std::runtime_error(message.str());
        }
        originalSelector_ = read32(Bar0Window);
        currentSelector_ = originalSelector_;
    }
    ~Hardware() {
        if (bar0_) {
            if (currentSelector_ != originalSelector_)
                write32(Bar0Window, originalSelector_);
            munmap(const_cast<std::uint8_t *>(bar0_), region_.size);
        }
        if (fd_ >= 0)
            close(fd_);
    }
    std::uint32_t read32(std::uint64_t offset) const {
        if (offset + 4 > region_.size)
            throw std::runtime_error("BAR0 read out of range");
        return *reinterpret_cast<volatile std::uint32_t *>(bar0_ + offset);
    }
    void write32(std::uint64_t offset, std::uint32_t value) {
        if (offset + 4 > region_.size)
            throw std::runtime_error("BAR0 write out of range");
        *reinterpret_cast<volatile std::uint32_t *>(bar0_ + offset) = value;
    }
    std::vector<std::uint8_t> readVram(std::uint64_t address, std::size_t length) {
        std::vector<std::uint8_t> bytes(length);
        transferVram(address, bytes.data(), length, false);
        return bytes;
    }
    void writeVram(std::uint64_t address, const void *data, std::size_t length) {
        transferVram(address, const_cast<void *>(data), length, true);
    }
    void restorePramin() {
        if (currentSelector_ == originalSelector_)
            return;
        write32(Bar0Window, originalSelector_);
        currentSelector_ = read32(Bar0Window);
        if (currentSelector_ != originalSelector_)
            throw std::runtime_error("PRAMIN selector restoration failed");
    }
    int fd() const {
        return fd_;
    }
    const Region &bar1Region() const {
        return bar1Region_;
    }
    std::uint32_t chipset() const {
        return chipset_;
    }
    const tu104_plane_detail::PersistentGpuProfile &profile() const {
        return *profile_;
    }

  private:
    void transferVram(std::uint64_t address, void *data, std::size_t length, bool write) {
        auto *bytes = static_cast<std::uint8_t *>(data);
        for (std::size_t done = 0; done < length;) {
            const std::uint64_t base = address & ~(PraminSize - 1);
            if ((static_cast<std::uint64_t>(currentSelector_ & 0xffffff) << 16) != base) {
                const auto selector = (originalSelector_ & 0x03000000) |
                                      static_cast<std::uint32_t>((base >> 16) & 0xffffff);
                write32(Bar0Window, selector);
                currentSelector_ = read32(Bar0Window);
                if (currentSelector_ != selector)
                    throw std::runtime_error("PRAMIN selector mismatch");
            }
            const std::size_t offset = static_cast<std::size_t>(address - base);
            const std::size_t count = std::min(length - done, PraminSize - offset);
            volatile std::uint8_t *aperture = bar0_ + PraminOffset + offset;
            std::size_t i = 0;
            while (i < count && ((offset + i) & 3)) {
                if (write)
                    aperture[i] = bytes[done + i];
                else
                    bytes[done + i] = aperture[i];
                ++i;
            }
            for (; i + 4 <= count; i += 4) {
                auto *wordAperture = reinterpret_cast<volatile std::uint32_t *>(aperture + i);
                if (write) {
                    std::uint32_t word{};
                    std::memcpy(&word, bytes + done + i, sizeof(word));
                    *wordAperture = word;
                } else {
                    const std::uint32_t word = *wordAperture;
                    std::memcpy(bytes + done + i, &word, sizeof(word));
                }
            }
            for (; i < count; ++i) {
                if (write)
                    aperture[i] = bytes[done + i];
                else
                    bytes[done + i] = aperture[i];
            }
            done += count;
            address += count;
        }
    }
    int fd_{-1};
    Region region_, bar1Region_;
    volatile std::uint8_t *bar0_{};
    std::uint32_t originalSelector_{}, currentSelector_{};
    std::uint32_t chipset_{};
    const tu104_plane_detail::PersistentGpuProfile *profile_{};
};

class PausedDomain {
  public:
    explicit PausedDomain(const std::string &name, Hardware *hardware = nullptr,
                          bool pauseGuest = true)
        : hardware_(hardware), pauseGuest_(pauseGuest) {
        if (!pauseGuest_)
            return;
        connection_ = virConnectOpen("qemu:///system");
        if (!connection_)
            throw std::runtime_error("could not connect to libvirt");
        domain_ = virDomainLookupByName(connection_, name.c_str());
        if (!domain_)
            throw std::runtime_error("could not find domain");
        int state{}, reason{};
        if (virDomainGetState(domain_, &state, &reason, 0) != 0)
            throw std::runtime_error("could not query domain state");
        if (state == VIR_DOMAIN_RUNNING) {
            if (virDomainSuspend(domain_) != 0)
                throw std::runtime_error("could not pause domain");
            resume_ = true;
        } else if (state != VIR_DOMAIN_PAUSED)
            throw std::runtime_error("domain is not running");
    }
    ~PausedDomain() {
        bool selectorRestored = true;
        if (hardware_) {
            try {
                hardware_->restorePramin();
            } catch (const std::exception &error) {
                selectorRestored = false;
                std::cerr << "fatal: could not restore the PRAMIN selector";
                if (resume_)
                    std::cerr << "; leaving VM paused";
                std::cerr << ": " << error.what() << '\n';
            }
        }
        if (resume_ && selectorRestored && virDomainResume(domain_) != 0)
            std::cerr << "fatal: could not resume VM\n";
        if (domain_)
            virDomainFree(domain_);
        if (connection_)
            virConnectClose(connection_);
    }

  private:
    virConnectPtr connection_{};
    virDomainPtr domain_{};
    Hardware *hardware_{};
    bool pauseGuest_{};
    bool resume_{};
};

std::uint32_t load32(const std::vector<std::uint8_t> &bytes, std::size_t offset) {
    std::uint32_t value{};
    if (offset + 4 > bytes.size())
        throw std::runtime_error("short instance block");
    std::memcpy(&value, bytes.data() + offset, 4);
    return value;
}

std::uint64_t load64(const std::vector<std::uint8_t> &bytes, std::size_t offset) {
    std::uint64_t value{};
    if (offset + 8 > bytes.size())
        throw std::runtime_error("short instance block");
    std::memcpy(&value, bytes.data() + offset, 8);
    return value;
}

bool ramhtHandleIsUnbound(const std::vector<std::uint8_t> &instance, std::uint32_t wantedHandle) {
    bool found = false;
    for (std::size_t entry = 0; entry < 0x2000; entry += 8) {
        if (load32(instance, entry) != wantedHandle)
            continue;
        found = true;
        const auto binding = load32(instance, entry + 4);
        if (((binding >> 25) & 0x7f) != 0)
            return false;
    }
    return found;
}

struct Bar1MappingState {
    std::uint64_t instance{}, root{}, leaf{}, vramPage{};
    std::uint32_t pdeIndex{}, pdeCount{1};
    std::array<std::array<std::uint64_t, 2>, MaxSparseBar1Pdes> original{};
};

std::uint64_t pageDirectoryAddress(std::uint64_t entry) {
    return (entry & ~0xffULL) << 4;
}

std::array<std::uint64_t, 3> locateBar1Hierarchy(Hardware &hardware) {
    const auto block = hardware.read32(Bar1Block);
    if (!(block & 0x80000000U))
        throw std::runtime_error("BAR1 is not in virtual mode");
    const std::uint64_t instance = static_cast<std::uint64_t>(block & 0x0fffffffU) << 12;
    const auto instanceState = hardware.readVram(instance + 0x200, 16);
    const auto pdb = load64(instanceState, 0);
    const auto encodedLimit = load64(instanceState, 8);
    const auto decodedSize = tu104_plane_detail::decodeBar1InstanceSize(
        encodedLimit, hardware.bar1Region().size, hardware.profile().zeroBar1LimitUsesAperture);
    if (decodedSize != hardware.bar1Region().size)
        throw std::runtime_error("BAR1 instance limit differs from VFIO aperture");
    const std::uint64_t root = pdb & ~0xfffULL;
    std::uint64_t table = root;
    for (unsigned level = 0; level < 3; ++level) {
        const auto entry = hardware.readVram(table, 8);
        table = pageDirectoryAddress(load64(entry, 0));
        if (!table)
            throw std::runtime_error("BAR1 page-table hierarchy is incomplete");
    }
    return {instance, root, table};
}

std::array<std::uint64_t, 2> readBar1Pde(Hardware &hardware, std::uint64_t leaf,
                                         std::uint32_t index) {
    const auto bytes = hardware.readVram(leaf + static_cast<std::uint64_t>(index) * 16, 16);
    return {load64(bytes, 0), load64(bytes, 8)};
}

void writeBar1Pde(Hardware &hardware, std::uint64_t leaf, std::uint32_t index,
                  const std::array<std::uint64_t, 2> &entry) {
    hardware.writeVram(leaf + static_cast<std::uint64_t>(index) * 16, entry.data(), sizeof(entry));
}

void invalidateBar1(Hardware &hardware, std::uint64_t root) {
    std::atomic_thread_fence(std::memory_order_seq_cst);
    hardware.write32(MmuInvalidatePdb, static_cast<std::uint32_t>(root >> 8));
    hardware.write32(MmuInvalidateUpperPdb, static_cast<std::uint32_t>(root >> 40));
    hardware.write32(MmuInvalidate, 0x80000007U);
    for (unsigned iteration = 0; iteration < 2000000; ++iteration) {
        if (!(hardware.read32(MmuInvalidate) & 0x80000000U))
            return;
        if ((iteration & 0xfffU) == 0)
            std::this_thread::yield();
    }
    throw std::runtime_error("BAR1 TLB invalidation timed out");
}

Bar1MappingState planBar1Mapping(Hardware &hardware, std::uint64_t vramBase, std::uint64_t length) {
    const auto hierarchy = locateBar1Hierarchy(hardware);
    const auto leaf = hardware.readVram(hierarchy[2], Bar1ApertureBytes / Page2M * 16);
    const auto count = tu104_plane_detail::sparseBar1PageCount(vramBase, length, Page2M);
    if (count > MaxSparseBar1Pdes)
        throw std::runtime_error("retained surface needs too many sparse BAR1 PDEs");
    const auto aperturePdes = static_cast<std::uint32_t>(Bar1ApertureBytes / Page2M);
    for (std::uint32_t end = aperturePdes; end >= count; --end) {
        const auto first = end - static_cast<std::uint32_t>(count);
        Bar1MappingState state{hierarchy[0], hierarchy[1],
                               hierarchy[2], vramBase & ~(Page2M - 1),
                               first,        static_cast<std::uint32_t>(count)};
        bool free = true;
        for (std::size_t slot = 0; slot < count; ++slot) {
            const auto offset = static_cast<std::size_t>(first + slot) * 16;
            state.original[slot] = {load64(leaf, offset), load64(leaf, offset + 8)};
            const auto &entry = state.original[slot];
            if ((entry[0] != 0 && entry[0] != 8) || entry[1] != 0) {
                free = false;
                break;
            }
        }
        if (free) {
            hardware.restorePramin();
            return state;
        }
        if (end == count)
            break;
    }
    hardware.restorePramin();
    throw std::runtime_error("no contiguous sparse BAR1 PDE run is available");
}

std::array<std::uint64_t, 2> installedBar1Pde(const Bar1MappingState &state, std::size_t slot = 0) {
    return {((state.vramPage + slot * Page2M) >> 4) | 1, 0};
}

void validateBar1Hierarchy(Hardware &hardware, const Bar1MappingState &state) {
    const auto hierarchy = locateBar1Hierarchy(hardware);
    if (hierarchy[0] != state.instance || hierarchy[1] != state.root || hierarchy[2] != state.leaf)
        throw std::runtime_error("live BAR1 hierarchy changed");
}

void installBar1Mapping(Hardware &hardware, const Bar1MappingState &state) {
    std::size_t written = 0;
    try {
        validateBar1Hierarchy(hardware, state);
        for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
            if (readBar1Pde(hardware, state.leaf, state.pdeIndex + slot) != state.original[slot])
                throw std::runtime_error("selected sparse BAR1 PDE run is no longer free");
        }
        for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
            writeBar1Pde(hardware, state.leaf, state.pdeIndex + slot,
                         installedBar1Pde(state, slot));
            ++written;
        }
        invalidateBar1(hardware, state.root);
        for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
            if (readBar1Pde(hardware, state.leaf, state.pdeIndex + slot) !=
                installedBar1Pde(state, slot))
                throw std::runtime_error("sparse BAR1 PDE run verification failed");
        }
        hardware.restorePramin();
    } catch (...) {
        try {
            for (std::size_t slot = 0; slot < written; ++slot) {
                if (readBar1Pde(hardware, state.leaf, state.pdeIndex + slot) ==
                    installedBar1Pde(state, slot))
                    writeBar1Pde(hardware, state.leaf, state.pdeIndex + slot, state.original[slot]);
            }
            if (written)
                invalidateBar1(hardware, state.root);
            hardware.restorePramin();
        } catch (...) {
        }
        throw;
    }
}

void restoreBar1Mapping(Hardware &hardware, const Bar1MappingState &state) {
    try {
        validateBar1Hierarchy(hardware, state);
        bool changed = false;
        for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
            const auto current = readBar1Pde(hardware, state.leaf, state.pdeIndex + slot);
            if (current == installedBar1Pde(state, slot)) {
                changed = true;
            } else if (current != state.original[slot]) {
                throw std::runtime_error("sparse BAR1 PDE run changed behind the retained plane");
            }
        }
        if (changed) {
            for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
                const auto current = readBar1Pde(hardware, state.leaf, state.pdeIndex + slot);
                if (current == installedBar1Pde(state, slot))
                    writeBar1Pde(hardware, state.leaf, state.pdeIndex + slot, state.original[slot]);
            }
            invalidateBar1(hardware, state.root);
            for (std::size_t slot = 0; slot < state.pdeCount; ++slot) {
                if (readBar1Pde(hardware, state.leaf, state.pdeIndex + slot) !=
                    state.original[slot])
                    throw std::runtime_error("sparse BAR1 PDE run restoration failed");
            }
        }
        hardware.restorePramin();
    } catch (...) {
        try {
            hardware.restorePramin();
        } catch (...) {
        }
        throw;
    }
}

class DirectBar1Surface {
  public:
    DirectBar1Surface(Hardware &hardware, const Bar1MappingState &state, std::uint64_t vramBase,
                      std::uint64_t length) {
        bytes_ = static_cast<volatile std::uint8_t *>(
            mmap(nullptr, Bar1ApertureBytes, PROT_READ | PROT_WRITE, MAP_SHARED, hardware.fd(),
                 static_cast<off_t>(hardware.bar1Region().offset)));
        if (bytes_ == MAP_FAILED) {
            bytes_ = nullptr;
            throw std::runtime_error("could not mmap the sparse BAR1 aperture");
        }
        (void)madvise(const_cast<std::uint8_t *>(bytes_), Bar1ApertureBytes, MADV_DONTFORK);
        (void)madvise(const_cast<std::uint8_t *>(bytes_), Bar1ApertureBytes, MADV_DONTDUMP);
        const auto inPage = vramBase - state.vramPage;
        const auto mappedBytes = static_cast<std::uint64_t>(state.pdeCount) * Page2M;
        if (inPage >= Page2M || length > mappedBytes - inPage) {
            munmap(const_cast<std::uint8_t *>(bytes_), Bar1ApertureBytes);
            bytes_ = nullptr;
            throw std::runtime_error("retained surface exceeds its sparse BAR1 PDE run");
        }
        const auto offset = static_cast<std::uint64_t>(state.pdeIndex) * Page2M + inPage;
        if (offset > Bar1ApertureBytes || length > Bar1ApertureBytes - offset) {
            munmap(const_cast<std::uint8_t *>(bytes_), Bar1ApertureBytes);
            bytes_ = nullptr;
            throw std::runtime_error("retained surface lies outside sparse BAR1 mapping");
        }
        pixels_ = reinterpret_cast<volatile std::uint32_t *>(bytes_ + offset);
    }
    ~DirectBar1Surface() {
        if (bytes_)
            munmap(const_cast<std::uint8_t *>(bytes_), Bar1ApertureBytes);
    }
    volatile std::uint32_t *pixels() const {
        return pixels_;
    }
    void clear(std::uint64_t length) {
        if ((length & 3) != 0)
            throw std::runtime_error("unaligned retained BAR1 clear");
        for (std::uint64_t offset = 0; offset < length; offset += 4)
            pixels_[offset / 4] = 0;
        std::atomic_thread_fence(std::memory_order_seq_cst);
    }

  private:
    volatile std::uint8_t *bytes_{};
    volatile std::uint32_t *pixels_{};
};

struct ContextObject {
    std::uint32_t handle{};
    std::uint32_t offset{};
    std::uint32_t ramhtOffset{};
};

ContextObject contextForHandle(const std::vector<std::uint8_t> &instance, unsigned channel,
                               std::uint32_t wantedHandle) {
    std::vector<ContextObject> matches;
    for (std::size_t entry = 0; entry < 0x2000; entry += 8) {
        const auto handle = load32(instance, entry);
        const auto context = load32(instance, entry + 4);
        if (handle != wantedHandle || ((context >> 25) & 0x7f) != channel)
            continue;
        const auto offset = ((context >> 14) & 0x7ff) << 5;
        if (offset >= 0x2000 && offset + 24 <= instance.size())
            matches.push_back({handle, offset, static_cast<std::uint32_t>(entry)});
    }
    if (matches.size() != 1)
        throw std::runtime_error("display handle does not resolve uniquely");
    return matches.front();
}

ContextObject pciContextFor(const std::vector<std::uint8_t> &instance, unsigned channel) {
    std::vector<ContextObject> matches;
    for (std::size_t entry = 0; entry < 0x2000; entry += 8) {
        const auto handle = load32(instance, entry);
        const auto context = load32(instance, entry + 4);
        if (!handle || ((context >> 25) & 0x7f) != channel)
            continue;
        const auto offset = ((context >> 14) & 0x7ff) << 5;
        if (offset < 0x2000 || offset + 20 > instance.size())
            continue;
        const auto flags = load32(instance, offset);
        const std::uint64_t start =
            ((static_cast<std::uint64_t>(load32(instance, offset + 8) & 0x7f) << 32) |
             load32(instance, offset + 4))
            << 8;
        const std::uint64_t limit =
            (((static_cast<std::uint64_t>(load32(instance, offset + 16) & 0x7f) << 32) |
              load32(instance, offset + 12))
             << 8) |
            0xff;
        if ((flags & 3) == 3 && limit >= start &&
            limit - start + 1 == tu104_plane_detail::RingBytes)
            matches.push_back({handle, offset, static_cast<std::uint32_t>(entry)});
    }
    if (matches.size() != 1)
        throw std::runtime_error("idle window lacks a unique PCI context object");
    return matches.front();
}

class QemuRam {
  public:
    QemuRam(pid_t pid, int remoteFd, std::uint64_t size)
        : fd_(duplicateRemoteFd(pid, remoteFd)), size_(size) {
        bytes_ = static_cast<std::uint8_t *>(
            mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0));
        if (bytes_ == MAP_FAILED) {
            bytes_ = nullptr;
            throw std::runtime_error("could not map QEMU RAM memfd");
        }
    }
    ~QemuRam() {
        if (bytes_)
            munmap(bytes_, size_);
        if (fd_ >= 0)
            close(fd_);
    }
    std::uint8_t *guestPage(std::uint64_t gpa) {
        // Match Q35's validated >= 2816 MiB layout: 2 GiB below
        // 4 GiB, with the rest of the RAMBlock exposed above 4 GiB.
        std::uint64_t offset;
        if (gpa < 0x80000000ULL)
            offset = gpa;
        else if (gpa >= 0x100000000ULL)
            offset = gpa - 0x80000000ULL;
        else
            throw std::runtime_error("push ring is in the q35 PCI hole");
        if ((gpa & (tu104_plane_detail::RingBytes - 1)) ||
            offset + tu104_plane_detail::RingBytes > size_)
            throw std::runtime_error("push ring lies outside QEMU RAM");
        return bytes_ + offset;
    }
    std::vector<std::uint64_t> findAlignedWord(std::uint64_t wanted,
                                               std::size_t maximumHits = 64) const {
        std::vector<std::uint64_t> hits;
        const auto *words = reinterpret_cast<const std::uint64_t *>(bytes_);
        const auto count = size_ / sizeof(*words);
        for (std::uint64_t index = 0; index < count; ++index) {
            if (words[index] != wanted)
                continue;
            if (hits.size() == maximumHits)
                throw std::runtime_error("NVOC metadata pointer has too many guest-RAM matches");
            hits.push_back(index * sizeof(*words));
        }
        return hits;
    }
    std::vector<std::uint8_t> readBackend(std::uint64_t offset, std::size_t length) const {
        if (offset > size_ || length > size_ - offset)
            throw std::runtime_error("QEMU RAM backend read is out of range");
        return std::vector<std::uint8_t>(bytes_ + offset, bytes_ + offset + length);
    }

  private:
    int fd_{-1};
    std::uint64_t size_{};
    std::uint8_t *bytes_{};
};

constexpr std::uint32_t MemoryManagerClassId = 0x22ad47;
constexpr std::uint32_t HeapClassId = 0x556e9a;
constexpr std::uint32_t FreeBlockOwner = 0xffffffffU;
constexpr std::uint64_t ExperimentalAllocatorGuard = 0x200000;
constexpr std::uint64_t ExperimentalAllocatorAlignment = 0x200000;

bool kernelPointer(std::uint64_t value) {
    return value >= 0xffff800000000000ULL;
}

bool modulePointer(const Tu104KernelModule &module, std::uint64_t value) {
    return value >= module.base && value - module.base < module.size;
}

std::vector<std::uint8_t> readKernel(const Tu104KernelAccess &access, std::uint64_t address,
                                     std::size_t length) {
    std::vector<std::uint8_t> bytes(length);
    if (!length || !access.read || !access.read(address, bytes))
        throw std::runtime_error("could not read NVIDIA allocator metadata");
    return bytes;
}

void readKernelList(const Tu104KernelAccess &access, const std::vector<Tu104KernelRead> &reads) {
    if (reads.empty())
        return;
    if (access.readList && access.readList(reads))
        return;

    // A list can fail when just one address changes while the guest allocator
    // is being updated. Re-read every field through the scalar path so callers
    // retain the old per-read failure behavior on that uncommon path.
    for (const auto &read : reads) {
        std::vector<std::uint8_t> bytes(read.size);
        if (!read.bytes || !read.size || !access.read || !access.read(read.address, bytes))
            throw std::runtime_error("could not read NVIDIA allocator metadata");
        std::copy(bytes.begin(), bytes.end(), read.bytes);
    }
}

std::vector<std::uint8_t> readKernelModule(const Tu104KernelAccess &access,
                                           const Tu104KernelModule &module) {
    if (!module.base || module.size < 0x1000 || module.size > 0x20000000)
        throw std::runtime_error("nvlddmkm.sys has an invalid live image range");
    std::vector<std::uint8_t> image(static_cast<std::size_t>(module.size));
    bool readable = false;
    for (std::size_t offset = 0; offset < image.size(); offset += 0x1000) {
        const auto count = std::min<std::size_t>(0x1000, image.size() - offset);
        std::vector<std::uint8_t> page(count);
        if (!access.read(module.base + offset, page))
            continue;
        std::copy(page.begin(), page.end(), image.begin() + static_cast<std::ptrdiff_t>(offset));
        readable = true;
    }
    if (!readable)
        throw std::runtime_error("nvlddmkm.sys live image is unreadable");
    return image;
}

struct NvocClassDefinition {
    std::uint64_t address{};
    std::size_t objectBytes{};
};

NvocClassDefinition findNvocClassDefinition(const std::vector<std::uint8_t> &image,
                                            const Tu104KernelModule &module,
                                            std::uint32_t classId) {
    std::vector<NvocClassDefinition> matches;
    for (std::size_t offset = 0; offset + 40 <= image.size(); offset += 8) {
        const auto size = load32(image, offset);
        const auto encodedClass = load32(image, offset + 4);
        if ((encodedClass & 0xffffffU) != classId || (encodedClass >> 24) != 0 || size < 0x40 ||
            size > 0x20000 || !modulePointer(module, load64(image, offset + 8)) ||
            !modulePointer(module, load64(image, offset + 16)) ||
            !modulePointer(module, load64(image, offset + 24)) ||
            !modulePointer(module, load64(image, offset + 32)))
            continue;
        matches.push_back({module.base + offset, size});
    }
    if (matches.size() != 1)
        throw std::runtime_error("nvlddmkm.sys lacks a unique compatible NVOC class definition");
    return matches.front();
}

std::uint64_t findNvocMetadata(const std::vector<std::uint8_t> &image,
                               const Tu104KernelModule &module,
                               const NvocClassDefinition &classDefinition) {
    std::vector<std::uint64_t> matches;
    for (std::size_t offset = 0; offset + 24 <= image.size(); offset += 8) {
        if (load64(image, offset) == classDefinition.address &&
            modulePointer(module, load64(image, offset + 8)) && load64(image, offset + 16) == 0)
            matches.push_back(module.base + offset);
    }
    if (matches.size() != 1)
        throw std::runtime_error("nvlddmkm.sys lacks unique compatible NVOC metadata");
    return matches.front();
}

class RmHeapMonitor {
  public:
    static std::unique_ptr<RmHeapMonitor>
    discover(const QemuRam &ram, std::shared_ptr<const Tu104KernelAccess> access) {
        if (!access || !access->nvidiaModule || !access->read)
            throw std::runtime_error("unallocated VRAM requires live guest-kernel read access");
        const auto module = access->nvidiaModule();
        if (!module)
            throw PlaneTemporarilyUnavailable("nvlddmkm.sys is not loaded");
        const auto image = readKernelModule(*access, *module);
        const auto memoryManagerClass =
            findNvocClassDefinition(image, *module, MemoryManagerClassId);
        const auto heapClass = findNvocClassDefinition(image, *module, HeapClassId);
        const auto memoryManagerMetadata = findNvocMetadata(image, *module, memoryManagerClass);
        const auto heapMetadata = findNvocMetadata(image, *module, heapClass);

        std::vector<std::uint64_t> objects;
        for (const auto offset : ram.findAlignedWord(memoryManagerMetadata)) {
            const auto pageRemaining = 0x1000 - static_cast<std::size_t>(offset & 0xfff);
            const auto probeBytes = std::min(memoryManagerClass.objectBytes, pageRemaining);
            if (probeBytes < 8)
                continue;
            const auto physical = ram.readBackend(offset, probeBytes);
            for (std::size_t selfOffset = 0; selfOffset + 8 <= physical.size(); selfOffset += 8) {
                const auto object = load64(physical, selfOffset);
                if (!kernelPointer(object))
                    continue;
                try {
                    const auto live = readKernel(*access, object, memoryManagerClass.objectBytes);
                    if (load64(live, 0) == memoryManagerMetadata &&
                        load64(live, selfOffset) == object)
                        objects.push_back(object);
                } catch (const std::exception &) {
                }
            }
        }
        std::sort(objects.begin(), objects.end());
        objects.erase(std::unique(objects.begin(), objects.end()), objects.end());

        struct Candidate {
            std::uint64_t memoryManager{}, heap{};
            tu104_plane_detail::AllocatorHeapLayout layout;
            std::vector<tu104_plane_detail::AllocatorFreeBlock> freeBlocks;
        };
        const auto scanCandidates = [&] {
            std::vector<Candidate> candidates;
            std::string structuralFailure;
            for (const auto memoryManager : objects) {
                const auto object =
                    readKernel(*access, memoryManager, memoryManagerClass.objectBytes);
                for (std::size_t offset = 0; offset + 8 <= object.size(); offset += 8) {
                    const auto heap = load64(object, offset);
                    if (!kernelPointer(heap))
                        continue;
                    bool matchedHeapMetadata = false;
                    try {
                        const auto header = readKernel(*access, heap, heapClass.objectBytes);
                        if (load64(header, 0) != heapMetadata)
                            continue;
                        matchedHeapMetadata = true;
                        const tu104_plane_detail::AllocatorReadCallback reader =
                            [&access](
                                std::uint64_t address,
                                std::size_t length) -> std::optional<std::vector<std::uint8_t>> {
                            try {
                                return readKernel(*access, address, length);
                            } catch (const std::exception &) {
                                return std::nullopt;
                            }
                        };
                        const auto inferred =
                            tu104_plane_detail::inferAllocatorHeapLayout(header, reader);
                        const auto repeatedHeader =
                            readKernel(*access, heap, heapClass.objectBytes);
                        const auto repeated = tu104_plane_detail::readAllocatorFreeBlocks(
                            repeatedHeader, inferred.layout, reader);
                        if (repeated.size() != inferred.freeBlocks.size() ||
                            !std::equal(repeated.begin(), repeated.end(),
                                        inferred.freeBlocks.begin(),
                                        [](const auto &left, const auto &right) {
                                            return left.node == right.node &&
                                                   left.begin == right.begin &&
                                                   left.end == right.end;
                                        }))
                            continue;
                        candidates.push_back(
                            {memoryManager, heap, inferred.layout, inferred.freeBlocks});
                    } catch (const std::exception &error) {
                        if (matchedHeapMetadata)
                            structuralFailure = error.what();
                    }
                }
            }
            std::sort(candidates.begin(), candidates.end(),
                      [](const auto &left, const auto &right) {
                          return std::tie(left.memoryManager, left.heap) <
                                 std::tie(right.memoryManager, right.heap);
                      });
            candidates.erase(std::unique(candidates.begin(), candidates.end(),
                                         [](const auto &left, const auto &right) {
                                             return left.memoryManager == right.memoryManager &&
                                                    left.heap == right.heap;
                                         }),
                             candidates.end());
            return std::make_pair(std::move(candidates), std::move(structuralFailure));
        };
        std::vector<Candidate> candidates;
        std::string structuralFailure;
        constexpr unsigned MaximumDiscoverySnapshots = 4;
        for (unsigned attempt = 0; attempt < MaximumDiscoverySnapshots; ++attempt) {
            std::tie(candidates, structuralFailure) = scanCandidates();
            if (candidates.size() == 1)
                break;
            if (attempt + 1 < MaximumDiscoverySnapshots)
                std::this_thread::yield();
        }
        if (candidates.size() != 1) {
            std::ostringstream detail;
            detail << "could not identify a unique NVIDIA framebuffer heap: managers="
                   << objects.size() << " candidates=" << candidates.size() << " class-sizes=0x"
                   << std::hex << memoryManagerClass.objectBytes << "/0x" << heapClass.objectBytes
                   << std::dec;
            if (!structuralFailure.empty())
                detail << " last-structural-error=" << structuralFailure;
            // The allocator lists can change while this read-only snapshot is
            // assembled.  An empty result is therefore retryable; ambiguity is
            // still a hard failure because choosing between two heaps would be
            // unsafe.
            if (candidates.empty())
                throw PlaneTemporarilyUnavailable(detail.str());
            throw std::runtime_error(detail.str());
        }
        const auto &selected = candidates.front();
        std::cerr << "discovered NVIDIA allocator layout: heap-total@0x" << std::hex
                  << selected.layout.totalOffset << " free-counter@0x"
                  << selected.layout.freeCounterOffset << " block-owner@0x"
                  << selected.layout.blockOwnerOffset << " range@0x"
                  << selected.layout.blockBeginOffset << "/0x" << selected.layout.blockEndOffset
                  << " free-links@0x" << selected.layout.blockFreeLinkAOffset << "/0x"
                  << selected.layout.blockFreeLinkBOffset << std::dec << '\n';
        auto monitor = std::unique_ptr<RmHeapMonitor>(
            new RmHeapMonitor(std::move(access), heapMetadata, heapClass.objectBytes,
                              selected.memoryManager, selected.heap, selected.layout));
        (void)monitor->snapshot();
        return monitor;
    }

    tu104_plane_detail::AllocatorSurfaceRange select(std::uint64_t length) const {
        const auto nodes = snapshot();
        const auto selected = tu104_plane_detail::chooseAllocatorSurfaceRange(
            nodes, length, ExperimentalAllocatorAlignment, ExperimentalAllocatorGuard);
        if (!selected)
            throw PlaneTemporarilyUnavailable(
                "NVIDIA RM has no free block large enough for the guarded display surface");
        return *selected;
    }

    bool rangeStillFree(tu104_plane_detail::AllocatorSurfaceRange &range,
                        std::string *reason = nullptr) noexcept {
        std::string fastFailure;
        try {
            std::vector<std::uint8_t> heap(heapObjectBytes_);
            std::vector<std::uint8_t> first(0x400);
            readKernelList(*access_, {{heap_, heap.data(), heap.size()},
                                      {range.node, first.data(), first.size()}});
            if (load64(heap, 0) != heapMetadata_)
                throw std::runtime_error("NVIDIA heap identity changed");
            if (load32(first, layout_.blockOwnerOffset) != FreeBlockOwner ||
                load64(first, layout_.blockBeginOffset) > range.base ||
                load64(first, layout_.blockEndOffset) < range.base + range.length - 1)
                throw std::runtime_error("selected VRAM range is no longer free");
            const auto previousAddress = load64(first, layout_.blockFreeLinkAOffset);
            const auto nextAddress = load64(first, layout_.blockFreeLinkBOffset);
            if (!kernelPointer(previousAddress) || !kernelPointer(nextAddress))
                throw std::runtime_error("selected free-list node is detached");
            std::vector<std::uint8_t> previous(0x400);
            std::vector<std::uint8_t> next(0x400);
            std::vector<std::uint8_t> second(0x400);
            readKernelList(*access_, {{previousAddress, previous.data(), previous.size()},
                                      {nextAddress, next.data(), next.size()},
                                      {range.node, second.data(), second.size()}});
            if (load64(previous, layout_.blockFreeLinkBOffset) != range.node ||
                load64(next, layout_.blockFreeLinkAOffset) != range.node)
                throw std::runtime_error("selected free-list links changed");
            if (load32(first, layout_.blockOwnerOffset) !=
                    load32(second, layout_.blockOwnerOffset) ||
                load64(first, layout_.blockBeginOffset) !=
                    load64(second, layout_.blockBeginOffset) ||
                load64(first, layout_.blockEndOffset) != load64(second, layout_.blockEndOffset) ||
                load64(first, layout_.blockFreeLinkAOffset) !=
                    load64(second, layout_.blockFreeLinkAOffset) ||
                load64(first, layout_.blockFreeLinkBOffset) !=
                    load64(second, layout_.blockFreeLinkBOffset))
                throw std::runtime_error("selected free-list node changed during validation");
            return true;
        } catch (const std::exception &error) {
            fastFailure = error.what();
        }

        std::string snapshotFailure;
        constexpr unsigned MaximumSnapshotAttempts = 8;
        for (unsigned attempt = 0; attempt < MaximumSnapshotAttempts; ++attempt) {
            try {
                const auto refreshed = refreshSnapshot();
                const auto cover = tu104_plane_detail::allocatorFreeBlockCoveringRange(
                    refreshed.freeBlocks, range.base, range.length);
                if (!cover) {
                    snapshotFailure = "no allocator free block covers the retained VRAM range";
                    break;
                }
                const auto previousNode = range.node;
                layout_ = refreshed.layout;
                range.node = cover->node;
                range.blockBegin = cover->begin;
                range.blockEnd = cover->end;
                if (range.node != previousNode) {
                    std::cerr << "retained plane followed NVIDIA free-node replacement 0x"
                              << std::hex << previousNode << " -> 0x" << range.node << std::dec
                              << "; VRAM span remains free\n";
                }
                return true;
            } catch (const std::exception &error) {
                snapshotFailure = error.what();
                if (attempt + 1 < MaximumSnapshotAttempts)
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }
        if (reason) {
            *reason = snapshotFailure.empty() ? fastFailure : snapshotFailure;
            if (!fastFailure.empty() && *reason != fastFailure)
                *reason += " (fast check: " + fastFailure + ')';
        }
        return false;
    }

    std::uint64_t memoryManager() const {
        return memoryManager_;
    }
    std::uint64_t heap() const {
        return heap_;
    }

  private:
    RmHeapMonitor(std::shared_ptr<const Tu104KernelAccess> access, std::uint64_t heapMetadata,
                  std::size_t heapObjectBytes, std::uint64_t memoryManager, std::uint64_t heap,
                  tu104_plane_detail::AllocatorHeapLayout layout)
        : access_(std::move(access)), heapMetadata_(heapMetadata),
          heapObjectBytes_(heapObjectBytes), memoryManager_(memoryManager), heap_(heap),
          layout_(layout) {}

    std::vector<tu104_plane_detail::AllocatorFreeBlock> snapshot() const {
        const auto heap = readKernel(*access_, heap_, heapObjectBytes_);
        if (load64(heap, 0) != heapMetadata_)
            throw std::runtime_error("NVIDIA heap identity changed");
        const tu104_plane_detail::AllocatorReadCallback reader =
            [this](std::uint64_t address,
                   std::size_t length) -> std::optional<std::vector<std::uint8_t>> {
            try {
                return readKernel(*access_, address, length);
            } catch (const std::exception &) {
                return std::nullopt;
            }
        };
        return tu104_plane_detail::readAllocatorFreeBlocks(heap, layout_, reader);
    }

    tu104_plane_detail::AllocatorHeapSnapshot refreshSnapshot() {
        const auto heap = readKernel(*access_, heap_, heapObjectBytes_);
        if (load64(heap, 0) != heapMetadata_)
            throw std::runtime_error("NVIDIA heap identity changed");
        const tu104_plane_detail::AllocatorReadCallback reader =
            [this](std::uint64_t address,
                   std::size_t length) -> std::optional<std::vector<std::uint8_t>> {
            try {
                return readKernel(*access_, address, length);
            } catch (const std::exception &) {
                return std::nullopt;
            }
        };
        tu104_plane_detail::AllocatorHeapSnapshot refreshed;
        try {
            refreshed = tu104_plane_detail::rediscoverAllocatorFreeBlocks(heap, layout_, reader);
        } catch (const std::exception &) {
            refreshed = tu104_plane_detail::inferAllocatorHeapLayout(heap, reader);
            const auto &candidate = refreshed.layout;
            if (candidate.total != layout_.total || candidate.totalOffset != layout_.totalOffset ||
                candidate.freeCounterOffset != layout_.freeCounterOffset ||
                candidate.blockOwnerOffset != layout_.blockOwnerOffset ||
                candidate.blockBeginOffset != layout_.blockBeginOffset ||
                candidate.blockEndOffset != layout_.blockEndOffset)
                throw std::runtime_error("NVIDIA allocator layout signature changed");
        }

        // Re-read the heap and the newly found list anchor.  This rejects a
        // topology assembled across an in-progress split/merge before the
        // renderer follows the replacement node.
        const auto repeatedHeap = readKernel(*access_, heap_, heapObjectBytes_);
        const auto repeated =
            tu104_plane_detail::readAllocatorFreeBlocks(repeatedHeap, refreshed.layout, reader);
        if (repeated.size() != refreshed.freeBlocks.size() ||
            !std::equal(repeated.begin(), repeated.end(), refreshed.freeBlocks.begin(),
                        [](const auto &left, const auto &right) {
                            return left.node == right.node && left.begin == right.begin &&
                                   left.end == right.end;
                        }))
            throw std::runtime_error("NVIDIA allocator changed during refreshed validation");
        refreshed.freeBlocks = repeated;
        return refreshed;
    }

    std::shared_ptr<const Tu104KernelAccess> access_;
    std::uint64_t heapMetadata_{};
    std::size_t heapObjectBytes_{};
    std::uint64_t memoryManager_{}, heap_{};
    tu104_plane_detail::AllocatorHeapLayout layout_;
};

class RingInjector {
  public:
    RingInjector(Hardware &hardware, QemuRam &ram, std::uint64_t user, unsigned control,
                 bool pauseGuest = true)
        : hardware_(hardware), user_(user), pauseGuest_(pauseGuest) {
        const std::uint64_t poff = static_cast<std::uint64_t>(control) * 0x10;
        const std::uint64_t encoded =
            (static_cast<std::uint64_t>(hardware.read32(ChannelPushBase + poff)) << 32) |
            hardware.read32(ChannelPushBase + poff + 4);
        if ((encoded & 3) != 3)
            throw std::runtime_error("display push ring is not coherent host memory");
        ring_ = ram.guestPage((encoded & ~3ULL) << 8);
    }

    void submitLive(const std::string &domain, pid_t pid, std::uint64_t startTime,
                    const std::vector<std::uint32_t> &commands,
                    const std::function<void()> &beforeSubmit = {}) {
        std::uint32_t original{};
        std::uint32_t end{};
        std::array<std::uint8_t, tu104_plane_detail::RingBytes> saved{};
        {
            PausedDomain paused(domain, &hardware_, pauseGuest_);
            requireQemuIdentity(domain, pid, startTime);
            if (beforeSubmit)
                beforeSubmit();
            original = hardware_.read32(user_) & 0xffc;
            if ((hardware_.read32(user_ + 4) & 0xffc) != original)
                throw std::runtime_error("Windows display ring is not idle");
            std::memcpy(saved.data(), ring_, saved.size());
            end = tu104_plane_detail::installBatch(ring_, original, commands);
            std::atomic_thread_fence(std::memory_order_release);
            hardware_.write32(user_, end);
        }
        try {
            waitGet(end, "batch");
        } catch (...) {
            // If GET never left the original producer position, none of this
            // batch was parsed. Pause before retracting PUT and restoring the
            // exact Windows bytes. A partially consumed batch remains intact.
            try {
                PausedDomain paused(domain, &hardware_, pauseGuest_);
                requireQemuIdentity(domain, pid, startTime);
                if ((hardware_.read32(user_ + 4) & 0xffc) == original) {
                    hardware_.write32(user_, original);
                    std::atomic_thread_fence(std::memory_order_release);
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                    if ((hardware_.read32(user_) & 0xffc) == original &&
                        (hardware_.read32(user_ + 4) & 0xffc) == original) {
                        std::memcpy(ring_, saved.data(), saved.size());
                        std::atomic_thread_fence(std::memory_order_release);
                    }
                }
            } catch (...) {
                // Preserve the original timeout; the state record keeps any
                // associated IOVA pinned for a later guarded recovery.
            }
            throw;
        }

        {
            PausedDomain paused(domain, &hardware_, pauseGuest_);
            requireQemuIdentity(domain, pid, startTime);
            if ((hardware_.read32(user_ + 4) & 0xffc) != end)
                throw std::runtime_error("display ring moved before return setup");
            tu104_plane_detail::installReturnPath(ring_, original, end);
            std::atomic_thread_fence(std::memory_order_release);
            hardware_.write32(user_, original);
        }
        waitGet(original, "return path");
        {
            PausedDomain paused(domain, &hardware_, pauseGuest_);
            requireQemuIdentity(domain, pid, startTime);
            const auto put = hardware_.read32(user_) & 0xffc;
            const auto get = hardware_.read32(user_ + 4) & 0xffc;
            if (put != get)
                throw std::runtime_error("Windows display ring is active before byte restoration");
            if (put == original)
                std::memcpy(ring_, saved.data(), saved.size());
            // If dxgkrnl advanced to a different idle position after our
            // return, preserve the entire ring. Our consumed words are inert;
            // guessing which equal-valued words Windows replaced is unsafe.
            std::atomic_thread_fence(std::memory_order_release);
        }
    }

  private:
    void waitGet(std::uint32_t expected, const char *phase) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < deadline) {
            if ((hardware_.read32(user_ + 4) & 0xffc) == expected)
                return;
            std::this_thread::sleep_for(std::chrono::microseconds(25));
        }
        const auto actual = hardware_.read32(user_ + 4) & 0xffc;
        std::ostringstream message;
        message << "display ring " << phase << " timeout at user=0x" << std::hex << user_
                << ": expected GET=0x" << expected << " actual=0x" << actual << " PUT=0x"
                << (hardware_.read32(user_) & 0xffc);
        throw std::runtime_error(message.str());
    }
    Hardware &hardware_;
    std::uint64_t user_{};
    std::uint8_t *ring_{};
    bool pauseGuest_{};
};

}
namespace {
using tu104_plane_detail::CoreWindowState;
using tu104_plane_detail::WindowMethodState;

struct PlaneState {
    pid_t pid{};
    std::uint64_t startTime{};
    std::uint64_t mappingTag{}, length{};
    unsigned window{};
    std::uint32_t handle{};
    std::uint64_t instanceAddress{};
    std::uint32_t contextOffset{};
    CoreWindowState originalCore{}, installedCore{};
    bool fullCoreState{};
    std::array<std::uint8_t, 24> originalDescriptor{};
    std::array<std::uint8_t, 24> installedDescriptor{};
    std::uint32_t ramhtOffset{};
    std::array<std::uint8_t, 8> originalRamht{};
    std::array<std::uint8_t, 8> installedRamht{};
    bool fullWindowState{};
    WindowMethodState originalWindowState{};
    bool directBar1{};
    Bar1MappingState bar1{};
    bool fullDirectSurfaceState{};
    std::uint64_t vramBase{}, vramLength{};
    std::uint32_t backingHandle{}, secondBackingHandle{};
    std::uint32_t thirdBackingHandle{}, fourthBackingHandle{};
    bool indexedLut{};
    std::uint32_t indexedLutHandle{};
    std::uint64_t indexedLutBase{};
    std::array<std::uint8_t, tu104_plane_detail::IndexedLutBytes> originalIndexedLut{},
        installedIndexedLut{};
    bool driverAllocated{};
    std::uint64_t allocationBase{}, allocationLength{};
    bool allocatorFree{};
    std::uint64_t allocatorMemoryManager{}, allocatorHeap{}, allocatorBlock{};
    std::uint64_t allocatorBlockBegin{}, allocatorBlockEnd{};
};

std::filesystem::path statePath(const std::string &domain) {
    return "/run/vancar-tu104-plane-" + domain + ".state";
}

void writeState(const std::filesystem::path &path, const PlaneState &state) {
    const auto temporary = path.string() + ".tmp-" + std::to_string(getpid());
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output)
            throw std::runtime_error("could not create persistent-plane state");
        output << "v14 " << state.pid << ' ' << state.startTime << ' ' << std::hex
               << state.mappingTag << ' ' << state.length << ' ' << std::dec << state.window << ' '
               << state.originalCore.owner << ' ' << std::hex << state.handle << ' '
               << state.instanceAddress << ' ' << state.contextOffset << ' '
               << state.originalCore.formatBounds << ' ' << state.ramhtOffset;
        for (std::size_t offset = 0; offset < state.originalDescriptor.size(); offset += 4) {
            std::uint32_t value{};
            std::memcpy(&value, state.originalDescriptor.data() + offset, sizeof(value));
            output << ' ' << value;
        }
        for (std::size_t offset = 0; offset < state.installedDescriptor.size(); offset += 4) {
            std::uint32_t value{};
            std::memcpy(&value, state.installedDescriptor.data() + offset, sizeof(value));
            output << ' ' << value;
        }
        for (const auto *bytes : {&state.originalRamht, &state.installedRamht}) {
            for (std::size_t offset = 0; offset < bytes->size(); offset += 4) {
                std::uint32_t value{};
                std::memcpy(&value, bytes->data() + offset, sizeof(value));
                output << ' ' << value;
            }
        }
        output << ' ' << state.originalCore.rotatedFormatBounds << ' '
               << state.originalCore.maxInputScaleFactor << ' ' << state.originalCore.usageBounds
               << ' ' << state.installedCore.owner << ' ' << state.installedCore.formatBounds << ' '
               << state.installedCore.rotatedFormatBounds << ' '
               << state.installedCore.maxInputScaleFactor << ' ' << state.installedCore.usageBounds;
        for (const auto value : state.originalWindowState)
            output << ' ' << value;
        output << ' ' << state.directBar1 << ' ' << state.bar1.instance << ' ' << state.bar1.root
               << ' ' << state.bar1.leaf << ' ' << state.bar1.pdeIndex << ' ' << state.bar1.vramPage
               << ' ' << state.bar1.original[0][0] << ' ' << state.bar1.original[0][1] << ' '
               << state.vramBase << ' ' << state.vramLength << ' ' << state.backingHandle << ' '
               << state.secondBackingHandle << ' ' << state.bar1.pdeCount;
        for (std::size_t slot = 1; slot < state.bar1.pdeCount; ++slot)
            output << ' ' << state.bar1.original[slot][0] << ' ' << state.bar1.original[slot][1];
        output << ' ' << state.thirdBackingHandle << ' ' << state.fourthBackingHandle << ' '
               << state.indexedLut << ' ' << state.indexedLutHandle << ' ' << state.indexedLutBase;
        if (state.indexedLut) {
            for (const auto *bytes : {&state.originalIndexedLut, &state.installedIndexedLut}) {
                for (std::size_t offset = 0; offset < bytes->size(); offset += 8) {
                    std::uint64_t value{};
                    std::memcpy(&value, bytes->data() + offset, sizeof(value));
                    output << ' ' << value;
                }
            }
        }
        output << ' ' << state.driverAllocated << ' ' << state.allocationBase << ' '
               << state.allocationLength << ' ' << state.allocatorFree << ' '
               << state.allocatorMemoryManager << ' ' << state.allocatorHeap << ' '
               << state.allocatorBlock << ' ' << state.allocatorBlockBegin << ' '
               << state.allocatorBlockEnd;
        output << '\n';
        output.flush();
        if (!output)
            throw std::runtime_error("could not write persistent-plane state");
    }
    if (rename(temporary.c_str(), path.c_str()) != 0) {
        unlink(temporary.c_str());
        throw std::runtime_error("could not publish persistent-plane state");
    }
}

std::optional<PlaneState> readState(const std::filesystem::path &path) {
    std::ifstream input(path);
    PlaneState state;
    std::string version;
    unsigned originalOwner{};
    if (!(input >> version) ||
        (version != "v2" && version != "v3" && version != "v4" && version != "v5" &&
         version != "v6" && version != "v7" && version != "v8" && version != "v9" &&
         version != "v10" && version != "v11" && version != "v12" && version != "v13" &&
         version != "v14") ||
        !(input >> state.pid >> state.startTime >> std::hex >> state.mappingTag >> state.length >>
          std::dec >> state.window >> originalOwner >> std::hex >> state.handle >>
          state.instanceAddress >> state.contextOffset))
        return std::nullopt;
    state.originalCore.owner = originalOwner;
    if (version == "v4" || version == "v5" || version == "v6" || version == "v7" ||
        version == "v8" || version == "v9" || version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        if (!(input >> state.originalCore.formatBounds))
            return std::nullopt;
    } else {
        state.originalCore.formatBounds = 0x3b7;
    }
    if (version == "v5" || version == "v6" || version == "v7" || version == "v8" ||
        version == "v9" || version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        if (!(input >> state.ramhtOffset))
            return std::nullopt;
    }
    for (std::size_t offset = 0; offset < state.originalDescriptor.size(); offset += 4) {
        std::uint32_t value{};
        if (!(input >> value))
            return std::nullopt;
        std::memcpy(state.originalDescriptor.data() + offset, &value, sizeof(value));
    }
    if (version == "v3" || version == "v4" || version == "v5" || version == "v6" ||
        version == "v7" || version == "v8" || version == "v9" || version == "v10" ||
        version == "v11" || (version == "v12" || version == "v13" || version == "v14")) {
        for (std::size_t offset = 0; offset < state.installedDescriptor.size(); offset += 4) {
            std::uint32_t value{};
            if (!(input >> value))
                return std::nullopt;
            std::memcpy(state.installedDescriptor.data() + offset, &value, sizeof(value));
        }
    } else {
        try {
            state.installedDescriptor =
                tu104_plane_detail::pciDescriptor(state.mappingTag, state.length);
        } catch (const std::exception &) {
            return std::nullopt;
        }
    }
    if (version == "v5" || version == "v6" || version == "v7" || version == "v8" ||
        version == "v9" || version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        for (auto *bytes : {&state.originalRamht, &state.installedRamht}) {
            for (std::size_t offset = 0; offset < bytes->size(); offset += 4) {
                std::uint32_t value{};
                if (!(input >> value))
                    return std::nullopt;
                std::memcpy(bytes->data() + offset, &value, sizeof(value));
            }
        }
    }
    if (version == "v6" || version == "v7" || version == "v8" || version == "v9" ||
        version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        if (!(input >> state.originalCore.rotatedFormatBounds >>
              state.originalCore.maxInputScaleFactor >> state.originalCore.usageBounds >>
              state.installedCore.owner >> state.installedCore.formatBounds >>
              state.installedCore.rotatedFormatBounds >> state.installedCore.maxInputScaleFactor >>
              state.installedCore.usageBounds))
            return std::nullopt;
        state.fullCoreState = true;
    } else {
        // Older implementations changed only owner and format bounds.
        state.installedCore.owner = 0;
        state.installedCore.formatBounds = 7;
    }
    if (version == "v7" || version == "v8" || version == "v9" || version == "v10" ||
        version == "v11" || (version == "v12" || version == "v13" || version == "v14")) {
        for (auto &value : state.originalWindowState) {
            if (!(input >> value))
                return std::nullopt;
        }
        state.fullWindowState = true;
    }
    if (version == "v8" || version == "v9" || version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        unsigned directBar1{};
        if (!(input >> directBar1 >> state.bar1.instance >> state.bar1.root >> state.bar1.leaf >>
              state.bar1.pdeIndex >> state.bar1.vramPage >> state.bar1.original[0][0] >>
              state.bar1.original[0][1]) ||
            directBar1 > 1)
            return std::nullopt;
        state.directBar1 = directBar1 != 0;
    }
    if (version == "v9" || version == "v10" || version == "v11" ||
        (version == "v12" || version == "v13" || version == "v14")) {
        if (!(input >> state.vramBase >> state.vramLength >> state.backingHandle))
            return std::nullopt;
        if ((version == "v10" || version == "v11" ||
             (version == "v12" || version == "v13" || version == "v14")) &&
            !(input >> state.secondBackingHandle))
            return std::nullopt;
        if (version == "v11" || (version == "v12" || version == "v13" || version == "v14")) {
            if (!(input >> state.bar1.pdeCount) || !state.bar1.pdeCount ||
                state.bar1.pdeCount > MaxSparseBar1Pdes)
                return std::nullopt;
            for (std::size_t slot = 1; slot < state.bar1.pdeCount; ++slot) {
                if (!(input >> state.bar1.original[slot][0] >> state.bar1.original[slot][1]))
                    return std::nullopt;
            }
        }
        if ((version == "v12" || version == "v13" || version == "v14")) {
            unsigned indexedLut{};
            if (!(input >> state.thirdBackingHandle >> state.fourthBackingHandle >> indexedLut >>
                  state.indexedLutHandle >> state.indexedLutBase) ||
                indexedLut > 1)
                return std::nullopt;
            state.indexedLut = indexedLut != 0;
            if (state.indexedLut) {
                for (auto *bytes : {&state.originalIndexedLut, &state.installedIndexedLut}) {
                    for (std::size_t offset = 0; offset < bytes->size(); offset += 8) {
                        std::uint64_t value{};
                        if (!(input >> value))
                            return std::nullopt;
                        std::memcpy(bytes->data() + offset, &value, sizeof(value));
                    }
                }
            }
        }
        if (version == "v13" || version == "v14") {
            unsigned driverAllocated{};
            if (!(input >> driverAllocated >> state.allocationBase >> state.allocationLength) ||
                driverAllocated > 1)
                return std::nullopt;
            state.driverAllocated = driverAllocated != 0;
        }
        if (version == "v14") {
            unsigned allocatorFree{};
            if (!(input >> allocatorFree >> state.allocatorMemoryManager >> state.allocatorHeap >>
                  state.allocatorBlock >> state.allocatorBlockBegin >> state.allocatorBlockEnd) ||
                allocatorFree > 1)
                return std::nullopt;
            state.allocatorFree = allocatorFree != 0;
        }
        state.fullDirectSurfaceState = true;
    }
    if (state.pid <= 0 || !state.startTime ||
        (state.mappingTag != DirectBar1StateTag && state.mappingTag != LegacyHostIova) ||
        !state.length || (state.directBar1 ? (state.length & 3) : (state.length & 0xfff)) ||
        state.window >= WindowCount || state.contextOffset < 0x2000 ||
        state.contextOffset + 24 > 0x10000 || (state.contextOffset & 0x1f) ||
        state.originalCore.owner > 15 || state.installedCore.owner > 15 ||
        (state.ramhtOffset && ((state.ramhtOffset & 7) || state.ramhtOffset >= 0x2000)))
        return std::nullopt;
    if (state.directBar1 &&
        (!state.bar1.instance || (state.bar1.instance & 0xfff) || !state.bar1.root ||
         (state.bar1.root & 0xfff) || !state.bar1.leaf || (state.bar1.leaf & 0xfff) ||
         !state.bar1.pdeCount || state.bar1.pdeCount > MaxSparseBar1Pdes ||
         state.bar1.pdeIndex > Bar1ApertureBytes / Page2M - state.bar1.pdeCount ||
         (state.bar1.vramPage & (Page2M - 1))))
        return std::nullopt;
    if (state.directBar1) {
        for (std::size_t slot = 0; slot < state.bar1.pdeCount; ++slot) {
            if ((state.bar1.original[slot][0] != 0 && state.bar1.original[slot][0] != 8) ||
                state.bar1.original[slot][1] != 0)
                return std::nullopt;
        }
    }
    if (state.fullDirectSurfaceState && state.directBar1 &&
        (!state.vramBase || (state.vramBase & 0xff) || state.vramBase < state.bar1.vramPage ||
         state.vramBase - state.bar1.vramPage >= Page2M || !state.vramLength ||
         (state.vramLength & 3) ||
         state.vramLength > state.bar1.pdeCount * Page2M - (state.vramBase - state.bar1.vramPage) ||
         state.length > state.vramLength || (!state.backingHandle && !state.allocatorFree) ||
         (state.secondBackingHandle && state.secondBackingHandle == state.backingHandle)))
        return std::nullopt;
    const std::array<std::uint32_t, MaxBackingAllocations> backingHandles{
        state.backingHandle, state.secondBackingHandle, state.thirdBackingHandle,
        state.fourthBackingHandle};
    bool sawEmptyBacking = false;
    for (std::size_t index = 0; index < backingHandles.size(); ++index) {
        if (!backingHandles[index]) {
            sawEmptyBacking = true;
            continue;
        }
        if (sawEmptyBacking || std::find(backingHandles.begin(), backingHandles.begin() + index,
                                         backingHandles[index]) != backingHandles.begin() + index)
            return std::nullopt;
    }
    if (state.indexedLut && (!state.ramhtOffset || !state.indexedLutHandle ||
                             !state.indexedLutBase || (state.indexedLutBase & 0xff)))
        return std::nullopt;
    if (state.driverAllocated &&
        (!state.allocationBase || !state.allocationLength ||
         state.vramBase < state.allocationBase ||
         state.vramBase - state.allocationBase > state.allocationLength ||
         state.vramLength > state.allocationLength - (state.vramBase - state.allocationBase) ||
         state.secondBackingHandle || state.thirdBackingHandle || state.fourthBackingHandle))
        return std::nullopt;
    if (state.allocatorFree &&
        (state.driverAllocated || state.backingHandle || state.secondBackingHandle ||
         state.thirdBackingHandle || state.fourthBackingHandle || state.indexedLut ||
         !kernelPointer(state.allocatorMemoryManager) || !kernelPointer(state.allocatorHeap) ||
         !kernelPointer(state.allocatorBlock) ||
         state.allocatorBlockEnd < state.allocatorBlockBegin ||
         state.vramBase < state.allocatorBlockBegin ||
         state.vramBase - state.allocatorBlockBegin >
             state.allocatorBlockEnd - state.allocatorBlockBegin ||
         state.vramLength - 1 > state.allocatorBlockEnd - state.vramBase))
        return std::nullopt;
    return state;
}

struct Selection {
    unsigned width{}, height{}, pitch{}, window{}, channel{};
    unsigned targetHead{}, sourceWindow{}, compositionDepth{};
    bool scalerCapable{};
    CoreWindowState originalCore{}, installedCore{};
    std::uint64_t instanceAddress{};
    ContextObject context;
    ContextObject ilutContext;
    std::uint32_t ilutHandle{};
    std::array<std::uint8_t, 24> originalDescriptor{};
    WindowMethodState originalWindowState{}, templateWindowState{};
};

struct LocalVramObject {
    std::size_t entry{};
    std::uint32_t handle{}, binding{}, objectOffset{}, flags{};
    std::uint64_t base{}, length{};
};

CoreWindowState readCoreWindowState(Hardware &hardware, unsigned window);

std::vector<LocalVramObject> localVramObjects(Hardware &hardware) {
    const auto instanceAddress =
        static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
    const auto instance = hardware.readVram(instanceAddress, 0x10000);
    std::vector<LocalVramObject> objects;
    for (std::size_t entry = 0; entry < 0x2000; entry += 8) {
        const auto handle = load32(instance, entry);
        const auto binding = load32(instance, entry + 4);
        if (!handle)
            continue;
        const auto objectOffset = ((binding >> 14) & 0x7ff) << 5;
        if (objectOffset < 0x2000 || objectOffset + 24 > instance.size())
            continue;
        const auto flags = load32(instance, objectOffset);
        const auto base =
            ((static_cast<std::uint64_t>(load32(instance, objectOffset + 8) & 0x7f) << 32) |
             load32(instance, objectOffset + 4))
            << 8;
        const auto limit =
            (((static_cast<std::uint64_t>(load32(instance, objectOffset + 16) & 0x7f) << 32) |
              load32(instance, objectOffset + 12))
             << 8) |
            0xff;
        if ((flags & 3) != 1 || ((flags >> 20) & 1) || limit < base)
            continue;
        objects.push_back({entry, handle, binding, objectOffset, flags, base, limit - base + 1});
    }
    std::sort(objects.begin(), objects.end(), [](const auto &left, const auto &right) {
        return std::tie(left.base, left.length, left.handle, left.objectOffset) <
               std::tie(right.base, right.length, right.handle, right.objectOffset);
    });
    objects.erase(std::unique(objects.begin(), objects.end(),
                              [](const auto &left, const auto &right) {
                                  return left.base == right.base && left.length == right.length &&
                                         left.handle == right.handle &&
                                         left.objectOffset == right.objectOffset;
                              }),
                  objects.end());
    return objects;
}

bool localVramRangePresent(Hardware &hardware, std::uint32_t handle, std::uint64_t allocationBase,
                           std::uint64_t allocationLength) {
    const auto objects = localVramObjects(hardware);
    return std::any_of(objects.begin(), objects.end(), [&](const LocalVramObject &object) {
        return object.handle == handle && object.base == allocationBase &&
               object.length == allocationLength;
    });
}

struct RetainedSurface {
    unsigned width{}, height{}, outputWidth{}, outputHeight{}, pitch{};
    std::uint32_t storage{}, handle{}, backingHandle{}, secondBackingHandle{};
    std::uint32_t thirdBackingHandle{}, fourthBackingHandle{};
    std::uint64_t base{}, length{};
    std::array<std::uint8_t, 24> descriptor{};
    std::uint32_t format{0xcf};
    bool indexedLut{};
    std::uint32_t indexedLutHandle{}, indexedLutBackingHandle{}, indexedLutRamhtOffset{};
    std::uint32_t indexedLutOffset{};
    std::uint64_t indexedLutBase{};
    std::array<std::uint8_t, 8> originalIndexedLutRamht{}, installedIndexedLutRamht{};
    std::array<std::uint8_t, tu104_plane_detail::IndexedLutBytes> originalIndexedLut{},
        installedIndexedLut{};
    bool driverAllocated{};
    unsigned driverSurfaceWidth{}, driverSurfaceHeight{}, driverSurfacePitch{};
    std::uint32_t driverSurfaceStorage{};
    std::uint64_t driverSurfaceOffset{};
    std::uint64_t allocationBase{}, allocationLength{};
    std::vector<LocalVramObject> driverAllocationPool;
    bool allocatorFree{};
    tu104_plane_detail::AllocatorSurfaceRange allocatorRange{};
    std::uint64_t allocatorMemoryManager{}, allocatorHeap{};
};

std::pair<unsigned, std::uint64_t> unallocatedSurfaceGeometry(const Selection &selection) {
    if (selection.width > (std::numeric_limits<unsigned>::max() - 63U) / 4U)
        throw std::runtime_error("retained-plane output width is too large");
    const unsigned pitch = (selection.width * 4U + 63U) & ~63U;
    const auto surfaceBytes =
        tu104_plane_detail::blockLinearSurfaceBytes(pitch, selection.height, 0);
    return {pitch, surfaceBytes};
}

RetainedSurface selectUnallocatedSurface(Hardware &hardware, const Selection &selection,
                                         RmHeapMonitor &monitor,
                                         tu104_plane_detail::AllocatorSurfaceRange range) {
    const auto [pitch, surfaceBytes] = unallocatedSurfaceGeometry(selection);
    if (range.length != surfaceBytes)
        throw std::runtime_error("retained-plane allocator range has the wrong size");
    std::string rangeError;
    if (!monitor.rangeStillFree(range, &rangeError))
        throw PlaneTemporarilyUnavailable("NVIDIA RM free range changed during selection: " +
                                          rangeError);

    const auto objects = localVramObjects(hardware);
    if (objects.empty())
        throw std::runtime_error("display instance has no local-VRAM descriptor template");
    const auto instanceAddress =
        static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
    const auto instance = hardware.readVram(instanceAddress, 0x10000);
    const auto descriptorSource =
        std::find_if(objects.begin(), objects.end(), [&](const LocalVramObject &object) {
            return object.objectOffset + 24 <= instance.size();
        });
    if (descriptorSource == objects.end())
        throw std::runtime_error("local-VRAM descriptor template lies outside the instance block");
    std::array<std::uint8_t, 24> descriptor{};
    std::copy_n(instance.begin() + descriptorSource->objectOffset, descriptor.size(),
                descriptor.begin());
    const auto &profile = hardware.profile();
    std::memcpy(descriptor.data(), &profile.blockLinearVramFlags,
                sizeof(profile.blockLinearVramFlags));
    const std::uint64_t limit = range.base + range.length - 1;
    const std::uint32_t baseLow = static_cast<std::uint32_t>(range.base >> 8);
    const std::uint32_t limitLow = static_cast<std::uint32_t>(limit >> 8);
    std::uint32_t baseHigh{}, limitHigh{};
    std::memcpy(&baseHigh, descriptor.data() + 8, sizeof(baseHigh));
    std::memcpy(&limitHigh, descriptor.data() + 16, sizeof(limitHigh));
    baseHigh = (baseHigh & ~0x7fU) | static_cast<std::uint32_t>((range.base >> 40) & 0x7f);
    limitHigh = (limitHigh & ~0x7fU) | static_cast<std::uint32_t>((limit >> 40) & 0x7f);
    std::memcpy(descriptor.data() + 4, &baseLow, sizeof(baseLow));
    std::memcpy(descriptor.data() + 8, &baseHigh, sizeof(baseHigh));
    std::memcpy(descriptor.data() + 12, &limitLow, sizeof(limitLow));
    std::memcpy(descriptor.data() + 16, &limitHigh, sizeof(limitHigh));

    RetainedSurface retained;
    retained.width = selection.width;
    retained.height = selection.height;
    retained.outputWidth = selection.width;
    retained.outputHeight = selection.height;
    retained.pitch = pitch;
    retained.handle = selection.context.handle;
    retained.base = range.base;
    retained.length = range.length;
    retained.descriptor = descriptor;
    retained.format = 0xcf;
    retained.allocatorFree = true;
    retained.allocatorRange = range;
    retained.allocatorMemoryManager = monitor.memoryManager();
    retained.allocatorHeap = monitor.heap();
    std::cerr << "experimental retained plane selected NVIDIA RM free node 0x" << std::hex
              << range.node << " [0x" << range.blockBegin << ",0x" << range.blockEnd
              << "] surface=[0x" << range.base << ",0x" << limit << "]" << std::dec << " for "
              << selection.width << 'x' << selection.height << " A8R8G8B8\n";
    return retained;
}

RetainedSurface selectRetainedSurface(Hardware &hardware, const Selection &selection) {
    const auto &profile = hardware.profile();
    const std::uint64_t backingAllocationBytes = profile.backingAllocationBytes;
    constexpr std::uint32_t SurfaceFormat = 0xcf;
    const std::uint64_t instanceAddress =
        static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
    const auto instance = hardware.readVram(instanceAddress, 0x10000);
    std::vector<std::uint32_t> headHandles(profile.headCount);
    for (unsigned head = 0; head < headHandles.size(); ++head)
        headHandles[head] = hardware.read32(0x68a088 + head * 0x400ULL);

    struct Candidate {
        std::size_t entry{};
        std::uint32_t handle{}, objectOffset{};
        std::uint64_t base{}, limit{}, length{};
        bool pristine{};
    };
    std::vector<Candidate> candidates;
    std::vector<std::uint64_t> observedUnboundLocalSizes;
    for (std::size_t entry = 0; entry < 0x2000; entry += 8) {
        const auto handle = load32(instance, entry);
        const auto binding = load32(instance, entry + 4);
        if (!handle || ((binding >> 25) & 0x7f) != 0 ||
            std::find(headHandles.begin(), headHandles.end(), handle) != headHandles.end() ||
            !ramhtHandleIsUnbound(instance, handle))
            continue;
        const auto objectOffset = ((binding >> 14) & 0x7ff) << 5;
        if (objectOffset < 0x2000 || objectOffset + 24 > instance.size())
            continue;
        const auto flags = load32(instance, objectOffset);
        const auto base =
            ((static_cast<std::uint64_t>(load32(instance, objectOffset + 8) & 0x7f) << 32) |
             load32(instance, objectOffset + 4))
            << 8;
        const auto limit =
            (((static_cast<std::uint64_t>(load32(instance, objectOffset + 16) & 0x7f) << 32) |
              load32(instance, objectOffset + 12))
             << 8) |
            0xff;
        if ((flags & 3) != 1 || ((flags >> 20) & 1) != 0 || limit < base)
            continue;
        const auto candidateLength = limit - base + 1;
        observedUnboundLocalSizes.push_back(candidateLength);
        Candidate candidate{entry, handle, objectOffset, base, limit, candidateLength, false};
        if (candidateLength >= backingAllocationBytes)
            candidates.push_back(candidate);
    }
    if (candidates.empty()) {
        std::ostringstream detail;
        detail << "expected an unbound local VRAM allocation of at least 0x" << std::hex
               << backingAllocationBytes << " bytes for " << profile.name
               << "; unbound local pitch-object sizes=[";
        for (std::size_t index = 0; index < observedUnboundLocalSizes.size(); ++index) {
            if (index)
                detail << ',';
            detail << "0x" << std::hex << observedUnboundLocalSizes[index];
        }
        detail << ']';
        throw PlaneTemporarilyUnavailable(detail.str());
    }
    if (selection.width > (std::numeric_limits<unsigned>::max() - 63U) / 4U)
        throw std::runtime_error("retained-plane output width is too large");
    const unsigned fullPitch = (selection.width * 4U + 63U) & ~63U;
    const auto fullSurfaceBytes =
        tu104_plane_detail::blockLinearSurfaceBytes(fullPitch, selection.height, 0);
    // Prefer the smallest pristine RM allocation that can hold the complete
    // output.  It remains a guest-owned local-memory object: BAR1 only exposes
    // the selected physical VRAM range to the host.
    std::vector<Candidate *> fullResolutionCandidates;
    for (auto &candidate : candidates) {
        if (candidate.length >= fullSurfaceBytes)
            fullResolutionCandidates.push_back(&candidate);
    }
    std::sort(
        fullResolutionCandidates.begin(), fullResolutionCandidates.end(),
        [](const Candidate *left, const Candidate *right) { return left->length < right->length; });
    Candidate *fullResolutionSource = nullptr;
    for (auto *candidate : fullResolutionCandidates) {
        const auto pixels = hardware.readVram(candidate->base, fullSurfaceBytes);
        candidate->pristine = std::all_of(pixels.begin(), pixels.end(),
                                          [](std::uint8_t value) { return value == 0; });
        if (candidate->pristine) {
            fullResolutionSource = candidate;
            break;
        }
    }

    for (auto &candidate : candidates) {
        if (candidate.length != backingAllocationBytes || candidate.pristine)
            continue;
        const auto pixels = hardware.readVram(candidate.base, backingAllocationBytes);
        candidate.pristine = std::all_of(pixels.begin(), pixels.end(),
                                         [](std::uint8_t value) { return value == 0; });
    }

    // Prefer an alpha-bearing surface with a private identity LUT.  A pair of
    // adjacent cursor-sized objects can hold a near-540p A1R5G5B5 surface and
    // the LUT in the unused tail of the second object.
    const Candidate *source = fullResolutionSource;
    const Candidate *second = nullptr;
    const Candidate *third = nullptr;
    const Candidate *fourth = nullptr;
    const Candidate *privateLutSource = nullptr;
    if (source) {
        const auto lut = std::find_if(candidates.begin(), candidates.end(), [&](const auto &item) {
            return item.pristine && &item != source &&
                   item.length >= tu104_plane_detail::IndexedLutBytes;
        });
        if (lut != candidates.end())
            privateLutSource = &*lut;
    }
    if (!source) {
        for (const auto &lower : candidates) {
            if (!lower.pristine || lower.length != backingAllocationBytes)
                continue;
            const auto upper =
                std::find_if(candidates.begin(), candidates.end(), [&](const Candidate &candidate) {
                    return candidate.pristine && candidate.length == backingAllocationBytes &&
                           candidate.base == lower.limit + 1 &&
                           (candidate.limit & ~(Page2M - 1)) == (lower.base & ~(Page2M - 1));
                });
            if (upper == candidates.end())
                continue;
            source = &lower;
            second = &*upper;
            privateLutSource = &*upper;
            break;
        }
    }
    if (!source) {
        const auto selected =
            std::find_if(candidates.begin(), candidates.end(), [&](const Candidate &candidate) {
                return candidate.pristine && candidate.length == backingAllocationBytes;
            });
        if (selected != candidates.end())
            source = &*selected;
    }
    if (!source)
        throw std::runtime_error("no retained-plane backing allocation is pristine");

    const std::uint64_t availableBytes = fourth   ? backingAllocationBytes * 4
                                         : second ? backingAllocationBytes * 2
                                                  : source->length;
    struct SurfaceGeometry {
        unsigned width{}, height{}, pitch{};
        std::uint64_t bytes{};
    };
    constexpr std::uint64_t LutAlignment = 256;
    constexpr std::uint64_t LutReserve =
        (tu104_plane_detail::IndexedLutBytes + LutAlignment - 1) & ~(LutAlignment - 1);
    const bool privateLut = privateLutSource != nullptr;
    const bool lutSharesSurfaceBacking = privateLutSource && privateLutSource == second;
    if (lutSharesSurfaceBacking && availableBytes <= LutReserve)
        throw std::runtime_error("retained-plane backing cannot reserve its private LUT");
    const auto surfaceCapacity = availableBytes - (lutSharesSurfaceBacking ? LutReserve : 0);
    const bool compactAlpha = lutSharesSurfaceBacking;
    const unsigned bytesPerPixel = compactAlpha ? 2 : 4;
    const auto fitGeometry = [&](std::uint64_t capacity) {
        for (unsigned height = selection.height; height > 0; --height) {
            const auto width64 =
                (static_cast<std::uint64_t>(height) * selection.width + selection.height - 1) /
                selection.height;
            if (!width64 || width64 > selection.width)
                continue;
            const auto pitch64 = (width64 * bytesPerPixel + 63) & ~UINT64_C(63);
            if (pitch64 > std::numeric_limits<unsigned>::max())
                continue;
            const auto bytes = tu104_plane_detail::blockLinearSurfaceBytes(
                static_cast<unsigned>(pitch64), height, 0);
            if (bytes <= capacity)
                return SurfaceGeometry{static_cast<unsigned>(width64), height,
                                       static_cast<unsigned>(pitch64), bytes};
        }
        throw std::runtime_error("retained-plane backing cannot hold a scaled alpha surface");
    };
    const bool fullResolution = source == fullResolutionSource;
    const auto geometry = fullResolution ? SurfaceGeometry{selection.width, selection.height,
                                                           fullPitch, fullSurfaceBytes}
                                         : fitGeometry(surfaceCapacity);
    const unsigned surfaceWidth = geometry.width;
    const unsigned surfaceHeight = geometry.height;
    const unsigned surfacePitch = geometry.pitch;
    const auto surfaceBytes = geometry.bytes;
    const std::uint64_t vramLength = surfaceBytes;
    if (surfaceBytes > availableBytes)
        throw std::runtime_error("persistent-plane surface exceeds its selected VRAM range");
    constexpr unsigned MaxPrecompUpscale = 4;
    if (selection.width > surfaceWidth * MaxPrecompUpscale ||
        selection.height > surfaceHeight * MaxPrecompUpscale) {
        std::ostringstream detail;
        detail << "active head exceeds the profiled 4x pre-composition "
               << "scaler range for the retained " << surfaceWidth << 'x' << surfaceHeight
               << " surface";
        throw std::runtime_error(detail.str());
    }

    const unsigned backingCount = fourth ? 4 : second ? 2 : 1;
    std::cerr << "retained plane selected " << backingCount << " pristine GPU-local VRAM allocation"
              << (backingCount > 1 ? "s" : "") << " totaling 0x" << std::hex << availableBytes
              << " bytes"
              << " beginning at handle 0x" << source->handle << std::dec << " for " << surfaceWidth
              << 'x' << surfaceHeight << (compactAlpha ? " A1R5G5B5" : " A8R8G8B8") << " from "
              << candidates.size() << " candidates";
    if (privateLut)
        std::cerr << ", private identity LUT in handle 0x" << std::hex << privateLutSource->handle
                  << std::dec;
    std::cerr << '\n';

    std::array<std::uint8_t, 24> descriptor{};
    std::copy_n(instance.begin() + source->objectOffset, descriptor.size(), descriptor.begin());
    std::memcpy(descriptor.data(), &profile.blockLinearVramFlags,
                sizeof(profile.blockLinearVramFlags));
    const std::uint64_t combinedLimit = source->base + vramLength - 1;
    std::uint32_t limitLow = static_cast<std::uint32_t>(combinedLimit >> 8);
    std::uint32_t limitHigh{};
    std::memcpy(&limitHigh, descriptor.data() + 16, sizeof(limitHigh));
    limitHigh = (limitHigh & ~0x7fU) | static_cast<std::uint32_t>((combinedLimit >> 40) & 0x7f);
    std::memcpy(descriptor.data() + 12, &limitLow, sizeof(limitLow));
    std::memcpy(descriptor.data() + 16, &limitHigh, sizeof(limitHigh));

    RetainedSurface retained;
    retained.width = surfaceWidth;
    retained.height = surfaceHeight;
    retained.outputWidth = selection.width;
    retained.outputHeight = selection.height;
    retained.pitch = surfacePitch;
    retained.handle = selection.context.handle;
    retained.backingHandle = source->handle;
    retained.secondBackingHandle = second ? second->handle : 0;
    retained.thirdBackingHandle = third ? third->handle : 0;
    retained.fourthBackingHandle = fourth ? fourth->handle : 0;
    retained.base = source->base;
    retained.length = vramLength;
    retained.descriptor = descriptor;
    retained.format = compactAlpha ? 0xe9 : SurfaceFormat;
    if (privateLut) {
        retained.indexedLut = true;
        retained.indexedLutHandle = selection.ilutHandle;
        retained.indexedLutBackingHandle = privateLutSource->handle;
        retained.indexedLutRamhtOffset = selection.ilutContext.ramhtOffset;
        retained.indexedLutBase = lutSharesSurfaceBacking ? privateLutSource->limit + 1 - LutReserve
                                                          : privateLutSource->base;
        retained.indexedLutOffset = static_cast<std::uint32_t>(
            (retained.indexedLutBase - privateLutSource->base) / LutAlignment);
        std::copy_n(instance.begin() + retained.indexedLutRamhtOffset, 8,
                    retained.originalIndexedLutRamht.begin());
        retained.installedIndexedLutRamht = retained.originalIndexedLutRamht;
        std::uint32_t lutBinding{};
        std::memcpy(&lutBinding, retained.installedIndexedLutRamht.data() + 4, sizeof(lutBinding));
        lutBinding = (lutBinding & ~(0x7ffU << 14)) | ((privateLutSource->objectOffset >> 5) << 14);
        std::memcpy(retained.installedIndexedLutRamht.data() + 4, &lutBinding, sizeof(lutBinding));
        const auto originalLut =
            hardware.readVram(retained.indexedLutBase, tu104_plane_detail::IndexedLutBytes);
        std::copy(originalLut.begin(), originalLut.end(), retained.originalIndexedLut.begin());
        retained.installedIndexedLut = tu104_plane_detail::compensatedIdentity8Lut();
    }
    return retained;
}

CoreWindowState readCoreWindowState(Hardware &hardware, unsigned window) {
    if (window >= WindowCount)
        throw std::runtime_error("invalid C57D window index");
    const auto base = 0x681000 + static_cast<std::uint64_t>(window) * 0x80;
    return {
        hardware.read32(base) & 0xf, hardware.read32(base + 4),    hardware.read32(base + 8),
        hardware.read32(base + 0xc), hardware.read32(base + 0x10),
    };
}

WindowMethodState readWindowMethodState(Hardware &hardware, unsigned window) {
    if (window >= WindowCount)
        throw std::runtime_error("invalid C57E window index");
    WindowMethodState state{};
    const auto base = WindowMethodBase + static_cast<std::uint64_t>(window) * 0x1000;
    for (std::size_t index = 0; index < tu104_plane_detail::WindowStateMethodCount; ++index)
        state[index] = hardware.read32(base + tu104_plane_detail::WindowStateMethodOffsets[index]);
    return state;
}

std::uint64_t contextLength(const std::vector<std::uint8_t> &instance,
                            const ContextObject &context) {
    const std::uint64_t start =
        ((static_cast<std::uint64_t>(load32(instance, context.offset + 8) & 0x7f) << 32) |
         load32(instance, context.offset + 4))
        << 8;
    const std::uint64_t limit =
        (((static_cast<std::uint64_t>(load32(instance, context.offset + 16) & 0x7f) << 32) |
          load32(instance, context.offset + 12))
         << 8) |
        0xff;
    if (limit < start)
        throw std::runtime_error("invalid C57E context range");
    return limit - start + 1;
}

void waitRegister(Hardware &hardware, std::uint64_t address, std::uint32_t mask,
                  std::uint32_t expected, const char *description) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        if ((hardware.read32(address) & mask) == expected)
            return;
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }
    std::ostringstream message;
    message << description << " timeout: expected 0x" << std::hex << expected << " mask 0x" << mask
            << " observed 0x" << (hardware.read32(address) & mask);
    throw std::runtime_error(message.str());
}

Selection selectPlane(Hardware &hardware, std::optional<unsigned> requestedHead = std::nullopt,
                      bool exactSizeSurface = false) {
    const auto &profile = hardware.profile();
    std::uint32_t availableWindows = 0xffffffffU;
    if (profile.capabilitiesClass == 0xc673) {
        // C673 SYS_CAPB reports the implemented windows. Refuse an unknown
        // layout rather than mistake an absent window's zeroed scaler bit for
        // an idle direct pipeline.
        availableWindows = hardware.read32(DisplayCapabilitiesBase + 4);
        const auto profiledWindows = (1U << profile.windowCount) - 1;
        if ((availableWindows & profiledWindows) == 0 ||
            (availableWindows & ~profiledWindows) != 0)
            throw std::runtime_error("unsupported C673 display-window layout");
    }
    std::vector<bool> scalerCapable(profile.windowCount);
    for (unsigned window = 0; window < profile.windowCount; ++window) {
        if ((availableWindows & (1U << window)) == 0)
            continue;
        const auto capabilityA = hardware.read32(DisplayCapabilitiesBase + 0x780 + window * 32ULL);
        scalerCapable[window] = tu104_plane_detail::precompScalerPresent(capabilityA);
    }
    const auto windowOrder =
        tu104_plane_detail::windowSelectionOrder(scalerCapable, exactSizeSurface,
                                                availableWindows);
    // A native-size surface does not need a pre-composition scaler. Prefer the
    // non-scaler half of the window pool because live AD104 evidence shows DWM
    // reprogramming the scaler-equipped windows during desktop transitions
    // while leaving the non-scaler windows idle. Do not fall back to that
    // contested scaler pool: waiting for a direct window is safer than racing
    // the display driver and visibly corrupting a desktop transition.
    if (windowOrder.empty())
        throw std::runtime_error(exactSizeSurface
                                     ? "profiled display capabilities report no direct window"
                                     : "profiled display capabilities report no scaler window");
    struct HeadCandidate {
        unsigned head{}, width{}, height{};
        unsigned sourceWindow{std::numeric_limits<unsigned>::max()};
        unsigned mainDepth{}, referenceDepth{};
        std::uint64_t pixelClock{}, rasterPixels{};
        CoreWindowState coreTemplate{};
        std::vector<unsigned> occupiedDepths;
    };
    std::vector<bool> physicallyRouted(profile.headCount);
    for (unsigned sor = 0; sor < profile.sorCount; ++sor) {
        const auto owners = hardware.read32(0x680300 + sor * 0x20ULL) & 0xff;
        for (unsigned head = 0; head < physicallyRouted.size(); ++head)
            physicallyRouted[head] = physicallyRouted[head] || (owners & (1U << head));
    }
    std::vector<HeadCandidate> heads;
    for (unsigned head = 0; head < physicallyRouted.size(); ++head) {
        if (!physicallyRouted[head])
            continue;
        const auto core = 0x682000 + head * 0x400ULL;
        const auto viewport = hardware.read32(core + 0x58);
        const auto raster = hardware.read32(core + 0x64);
        HeadCandidate candidate;
        candidate.head = head;
        candidate.width = viewport & 0x7fff;
        candidate.height = (viewport >> 16) & 0x7fff;
        const unsigned rasterWidth = raster & 0x7fff;
        const unsigned rasterHeight = (raster >> 16) & 0x7fff;
        candidate.rasterPixels = static_cast<std::uint64_t>(rasterWidth) * rasterHeight;
        candidate.pixelClock = hardware.read32(core + 0x0c) & 0x7fffffff;
        if (!candidate.width || !candidate.height || candidate.width > 16384 ||
            candidate.height > 16384 || !candidate.pixelClock || !candidate.rasterPixels)
            continue;
        for (unsigned window = 0; window < profile.windowCount; ++window) {
            if ((availableWindows & (1U << window)) == 0)
                continue;
            const auto method = WindowMethodBase + static_cast<std::uint64_t>(window) * 0x1000;
            if ((hardware.read32(0x610664 + window * 4ULL) & WindowScanoutActive) == 0 ||
                readCoreWindowState(hardware, window).owner != head ||
                !hardware.read32(method + 0x240) || !hardware.read32(method + 0x2a4))
                continue;
            const unsigned depth = (hardware.read32(method + 0x2ec) >> 4) & 0xff;
            candidate.occupiedDepths.push_back(depth);
            candidate.mainDepth = std::max(candidate.mainDepth, depth);
            const auto format = hardware.read32(method + 0x22c) & 0xff;
            if ((format == 0xcf || format == 0xd1) &&
                hardware.read32(method + 0x444) != 0 &&
                (hardware.read32(method + 0x59c) & 1) != 0 &&
                (candidate.sourceWindow == std::numeric_limits<unsigned>::max() ||
                 depth > candidate.referenceDepth)) {
                candidate.sourceWindow = window;
                candidate.referenceDepth = depth;
            }
        }
        if (candidate.occupiedDepths.empty() ||
            candidate.sourceWindow == std::numeric_limits<unsigned>::max())
            continue;
        candidate.coreTemplate = readCoreWindowState(hardware, candidate.sourceWindow);
        heads.push_back(std::move(candidate));
    }
    if (heads.empty()) {
        std::ostringstream detail;
        detail << "no routed display head with a live main plane; routed=";
        for (const bool routed : physicallyRouted)
            detail << (routed ? '1' : '0');
        throw PlaneTemporarilyUnavailable(detail.str());
    }

    const HeadCandidate *selectedHead = nullptr;
    std::vector<tu104_plane_detail::HeadTiming> timings;
    timings.reserve(heads.size());
    for (const auto &candidate : heads)
        timings.push_back({candidate.head, candidate.width, candidate.height, candidate.pixelClock,
                           candidate.rasterPixels});
    const auto chosen =
        requestedHead ? *requestedHead : tu104_plane_detail::chooseAutomaticHead(timings);
    for (const auto &candidate : heads) {
        if (candidate.head == chosen)
            selectedHead = &candidate;
    }
    if (!selectedHead) {
        std::ostringstream detail;
        detail << "requested display head " << chosen << " is unavailable; active heads:";
        for (const auto &candidate : heads) detail << ' ' << candidate.head << '(' << candidate.width << 'x' << candidate.height << ')';
        detail << "; routed heads:";
        for (unsigned head = 0; head < physicallyRouted.size(); ++head) {
            if (!physicallyRouted[head]) continue;
            const auto core = 0x682000 + head * 0x400ULL;
            const auto viewport = hardware.read32(core + 0x58);
            detail << ' ' << head << '(' << (viewport & 0x7fff) << 'x' << ((viewport >> 16) & 0x7fff) << ')';
            for (unsigned window = 0; window < profile.windowCount; ++window) {
                if ((availableWindows & (1U << window)) == 0 || (hardware.read32(0x610664 + window * 4ULL) & WindowScanoutActive) == 0 || readCoreWindowState(hardware, window).owner != head) continue;
                const auto method = WindowMethodBase + static_cast<std::uint64_t>(window) * 0x1000;
                detail << " w" << window << ":fmt=" << std::hex << (hardware.read32(method + 0x22c) & 0xff) << std::dec;
            }
        }
        throw PlaneTemporarilyUnavailable(detail.str());
    }
    const unsigned compositionDepth = tu104_plane_detail::chooseOverlayDepth(
        selectedHead->mainDepth, selectedHead->occupiedDepths);
    const unsigned planeWidth = selectedHead->width;
    const unsigned planeHeight = selectedHead->height;
    const auto instanceAddress =
        static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
    const auto instance = hardware.readVram(instanceAddress, 0x10000);
    const auto sourceWindow = selectedHead->sourceWindow;
    const auto sourceChannel = sourceWindow + 1;
    const auto sourceMethod = WindowMethodBase + sourceWindow * 0x1000ULL;
    const auto sourceFormat = hardware.read32(sourceMethod + 0x22c) & 0xff;
    if (sourceFormat != 0xcf && sourceFormat != 0xd1) throw std::runtime_error("target-head reference plane format is unsupported");
    const auto sourceWindowState = readWindowMethodState(hardware, sourceWindow);
    const auto ilutHandle = tu104_plane_detail::windowMethodValue(sourceWindowState, 0x444);
    const auto sourceIlutOffset = tu104_plane_detail::windowMethodValue(sourceWindowState, 0x448);
    if (!ilutHandle || !(tu104_plane_detail::windowMethodValue(sourceWindowState, 0x59c) & 1))
        throw std::runtime_error(
            "target-head reference plane lacks a complete display color pipeline");
    const auto sourceIlutContext = contextForHandle(instance, sourceChannel, ilutHandle);
    const auto ilutLength = contextLength(instance, sourceIlutContext);
    constexpr std::uint64_t ContextAddressUnit = 256;
    if (!ilutLength ||
        static_cast<std::uint64_t>(sourceIlutOffset) * ContextAddressUnit >= ilutLength)
        throw std::runtime_error("source C57E ILUT offset is outside its allocation");
    unsigned nonNeutralC67Windows = 0;
    const auto scalerWindows =
        static_cast<unsigned>(std::count(scalerCapable.begin(), scalerCapable.end(), true));
    const auto directWindows = profile.windowCount - scalerWindows;
    unsigned inactiveWindows = 0, compatibleOwnerWindows = 0;
    unsigned idleRingWindows = 0;
    for (const unsigned window : windowOrder) {
        const auto base = WindowMethodBase + static_cast<std::uint64_t>(window) * 0x1000;
        if ((hardware.read32(0x610664 + window * 4ULL) & WindowScanoutActive) != 0)
            continue;
        ++inactiveWindows;
        const auto originalCore = readCoreWindowState(hardware, window);
        // dxgkrnl commonly leaves a disabled window assigned to its previous
        // head instead of returning OWNER to 0xf. It is reusable when it is
        // inactive and still belongs to the head we are composing onto. Other
        // head owners remain strictly off-limits.
        if (originalCore.owner != 0xf && originalCore.owner != selectedHead->head)
            continue;
        ++compatibleOwnerWindows;
        if (profile.c67WindowAbi) {
            constexpr std::uint16_t C67OnlyState[] = {
                0x204, 0x23c, 0x30c, 0x330, 0x334, 0x338, 0x33c,
            };
            const bool neutral = std::all_of(
                std::begin(C67OnlyState), std::end(C67OnlyState),
                [&](std::uint16_t offset) { return hardware.read32(base + offset) == 0; });
            if (!neutral) {
                ++nonNeutralC67Windows;
                continue;
            }
        }
        const unsigned channel = window + 1;
        const auto exceptionState = hardware.read32(0x611020 + channel * 12ULL) & 0xf0000000;
        if (exceptionState == 0x10000000)
            continue;
        const auto user = WindowUser + static_cast<std::uint64_t>(window) * 0x1000;
        if ((hardware.read32(user) & 0xffc) != (hardware.read32(user + 4) & 0xffc))
            continue;
        ++idleRingWindows;
        try {
            const auto context = pciContextFor(instance, channel);
            const auto stagedHandle = hardware.read32(base + 0x240);
            if (stagedHandle != 0 && stagedHandle != context.handle) {
                try {
                    (void)contextForHandle(instance, channel, stagedHandle);
                } catch (const std::exception &) {
                    if (exceptionState != 0x90000000)
                        throw;
                }
            }
            std::array<std::uint8_t, 24> descriptor{};
            std::copy_n(instance.begin() + context.offset, descriptor.size(), descriptor.begin());
            const auto targetIlutContext = contextForHandle(instance, channel, ilutHandle);
            if (!std::equal(instance.begin() + sourceIlutContext.offset,
                            instance.begin() + sourceIlutContext.offset + 20,
                            instance.begin() + targetIlutContext.offset))
                throw std::runtime_error(
                    "target C57E channel does not share the reference ILUT allocation");
            auto templateWindowState = sourceWindowState;
            // The ILUT allocation is shared read-only across every window
            // channel.  Reuse the active source plane's validated slice.
            // Idle window-specific slices are not guaranteed to have been
            // initialized by Windows and can be entirely zero, which maps all
            // overlay colors to black.
            tu104_plane_detail::setWindowMethodValue(templateWindowState, 0x448, sourceIlutOffset);
            const auto originalWindowState = readWindowMethodState(hardware, window);
            auto installedCore = selectedHead->coreTemplate;
            installedCore.owner = selectedHead->head;
            const unsigned primaryFetch = installedCore.usageBounds & 0x7fff;
            const unsigned overfetch =
                primaryFetch > selectedHead->width ? primaryFetch - selectedHead->width : 0;
            installedCore.usageBounds =
                (installedCore.usageBounds & ~0x7fffU) | std::min(0x7fffU, planeWidth + overfetch);
            Selection candidate{
                planeWidth,
                planeHeight,
                (planeWidth * 4 + 63) & ~63U,
                window,
                channel,
                selectedHead->head,
                selectedHead->sourceWindow,
                compositionDepth,
                scalerCapable[window],
                originalCore,
                installedCore,
                instanceAddress,
                context,
                targetIlutContext,
                ilutHandle,
                descriptor,
                originalWindowState,
                templateWindowState,
            };
            return candidate;
        } catch (const std::exception &) {
        }
    }
    std::ostringstream detail;
    detail << "no idle " << (exactSizeSurface ? "direct" : "scaler")
           << " display window with a reusable PCI context for " << profile.name;
    detail << "; scaler=" << scalerWindows << " direct=" << directWindows
           << " inactive=" << inactiveWindows << " owner-compatible=" << compatibleOwnerWindows
           << " ring-idle=" << idleRingWindows;
    if (nonNeutralC67Windows)
        detail << "; " << nonNeutralC67Windows
               << " C67E window(s) retained non-neutral extended state";
    throw PlaneTemporarilyUnavailable(detail.str());
}

void clearStale(const std::string &domain, const std::filesystem::path &path, pid_t pid,
                std::uint64_t startTime, Hardware &hardware, QemuRam &ram, bool pauseGuest) {
    const auto stale = readState(path);
    if (!stale)
        throw std::runtime_error("persistent-plane state is unreadable; refusing unsafe cleanup");
    if (stale->pid != pid || stale->startTime != startTime) {
        std::filesystem::remove(path);
        return;
    }
    if (!stale->directBar1)
        throw std::runtime_error("legacy host-IOVA retained-plane state cannot be recovered by "
                                 "this BAR1-only build; recover it with the pre-BAR1 build first");
    const auto method = WindowMethodBase + stale->window * 0x1000ULL;
    const auto statusAddress = 0x610664 + stale->window * 4ULL;
    bool needsDisable = false;
    bool stalledButNotLive = false;
    bool windowReclaimed = false;
    const auto exception = 0x611020 + (stale->window + 1) * 12ULL;
    {
        PausedDomain paused(domain, &hardware, pauseGuest);
        requireQemuIdentity(domain, pid, startTime);
        if ((hardware.read32(method) & 0xffc) != (hardware.read32(method + 4) & 0xffc)) {
            const auto currentDescriptor =
                hardware.readVram(stale->instanceAddress + stale->contextOffset, 24);
            if ((hardware.read32(statusAddress) & WindowScanoutActive) != 0 ||
                !std::equal(currentDescriptor.begin(), currentDescriptor.end(),
                            stale->originalDescriptor.begin()))
                throw std::runtime_error(
                    "retained-plane window ring is not idle; retaining its mapping");
            stalledButNotLive = true;
        }
        const auto status = hardware.read32(statusAddress);
        const auto activeHandle = hardware.read32(method + 0x240);
        if (activeHandle == stale->handle) {
            // Bit 26 distinguishes a committed/live window from an idle
            // channel with merely staged methods. Bit 27 is not required for
            // an externally installed plane. A rejected UPDATE must have
            // ownership revoked first so the staged state is discarded.
            needsDisable = (status & WindowScanoutActive) != 0;
        } else if (activeHandle == 0) {
            // A previously submitted disable may have cleared the DMA handle
            // before its UPDATE completed. With no resolvable surface left,
            // ownership revocation is the safe next recovery step.
            needsDisable = false;
            windowReclaimed = (status & WindowScanoutActive) != 0;
        } else if (!stalledButNotLive && hardware.read32(method + 0x224) != 0) {
            // dxgkrnl may immediately reuse an idle window after our disable.
            // Its new handle proves the retained surface is no longer staged.
            windowReclaimed = true;
        }
        if ((hardware.read32(exception) & 0xf0000000) == 0x10000000)
            hardware.write32(exception, 0x90000000);
    }
    if (needsDisable) {
        RingInjector window(hardware, ram, WindowUser + stale->window * 0x1000ULL,
                            stale->window + 1, pauseGuest);
        window.submitLive(domain, pid, startTime, tu104_plane_detail::windowDisableBatch(), [&] {
            if (hardware.read32(method + 0x240) != stale->handle)
                throw std::runtime_error("retained-plane handle changed before disable");
        });
    }

    const auto coreAddress = 0x681000 + stale->window * 0x80ULL;
    const auto compatibleCoreTransition = [&stale](const CoreWindowState &current) {
        const auto compatible = [](auto value, auto original, auto installed) {
            return value == original || value == installed;
        };
        if (!compatible(current.owner, stale->originalCore.owner, stale->installedCore.owner) ||
            !compatible(current.formatBounds, stale->originalCore.formatBounds,
                        stale->installedCore.formatBounds))
            return false;
        if (!stale->fullCoreState)
            return true;
        return compatible(current.rotatedFormatBounds, stale->originalCore.rotatedFormatBounds,
                          stale->installedCore.rotatedFormatBounds) &&
               compatible(current.maxInputScaleFactor, stale->originalCore.maxInputScaleFactor,
                          stale->installedCore.maxInputScaleFactor) &&
               compatible(current.usageBounds, stale->originalCore.usageBounds,
                          stale->installedCore.usageBounds);
    };
    bool needsCoreRestore = false;
    if (!windowReclaimed) {
        PausedDomain paused(domain, &hardware, pauseGuest);
        requireQemuIdentity(domain, pid, startTime);
        const auto current = readCoreWindowState(hardware, stale->window);
        if (!compatibleCoreTransition(current)) {
            const auto currentHandle = hardware.read32(method + 0x240);
            if (currentHandle != stale->handle) {
                windowReclaimed = true;
            } else {
                throw std::runtime_error(
                    "retained-plane C57D state changed unexpectedly; refusing cleanup");
            }
        }
        if (!windowReclaimed)
            needsCoreRestore = current.owner != stale->originalCore.owner ||
                               current.formatBounds != stale->originalCore.formatBounds ||
                               (stale->fullCoreState && !tu104_plane_detail::sameCoreWindowState(
                                                            current, stale->originalCore));
    }
    if (needsCoreRestore) {
        RingInjector core(hardware, ram, CoreUser, 0, pauseGuest);
        auto restore = stale->originalCore;
        if (!stale->fullCoreState) {
            const auto current = readCoreWindowState(hardware, stale->window);
            restore.rotatedFormatBounds = current.rotatedFormatBounds;
            restore.maxInputScaleFactor = current.maxInputScaleFactor;
            restore.usageBounds = current.usageBounds;
        }
        core.submitLive(
            domain, pid, startTime,
            tu104_plane_detail::coreWindowStateAndCommitBatch(stale->window, restore), [&] {
                if (!compatibleCoreTransition(readCoreWindowState(hardware, stale->window)))
                    throw std::runtime_error("retained-plane C57D state changed before restore");
            });
        waitRegister(hardware, coreAddress, 0xf, stale->originalCore.owner,
                     "display-window owner restore");
        waitRegister(hardware, coreAddress + 4, 0xffffffff, stale->originalCore.formatBounds,
                     "display-window format-bounds restore");
        if (stale->fullCoreState) {
            waitRegister(hardware, coreAddress + 8, 0xffffffff,
                         stale->originalCore.rotatedFormatBounds,
                         "display-window rotated-bounds restore");
            waitRegister(hardware, coreAddress + 0xc, 0xffffffff,
                         stale->originalCore.maxInputScaleFactor,
                         "display-window scale-bounds restore");
            waitRegister(hardware, coreAddress + 0x10, 0xffffffff, stale->originalCore.usageBounds,
                         "display-window usage-bounds restore");
        }
    }
    if (!windowReclaimed)
        waitRegister(hardware, statusAddress, WindowScanoutActive, 0,
                     "display-window idle transition");
    if (stale->fullWindowState && !windowReclaimed) {
        RingInjector window(hardware, ram, WindowUser + stale->window * 0x1000ULL,
                            stale->window + 1, pauseGuest);
        try {
            window.submitLive(
                domain, pid, startTime,
                tu104_plane_detail::windowStateBatch(stale->originalWindowState), [&] {
                    const auto status = hardware.read32(statusAddress);
                    const auto core = readCoreWindowState(hardware, stale->window);
                    if ((status & WindowScanoutActive) != 0 ||
                        !tu104_plane_detail::sameCoreWindowState(core, stale->originalCore)) {
                        const auto currentHandle = hardware.read32(method + 0x240);
                        if (currentHandle != stale->handle)
                            throw DisplayWindowReclaimed(
                                "dxgkrnl reclaimed the retained display window");
                        throw std::runtime_error(
                            "retained display handle remained active before staged-state restore");
                    }
                });
            PausedDomain paused(domain, &hardware, pauseGuest);
            requireQemuIdentity(domain, pid, startTime);
            if (readWindowMethodState(hardware, stale->window) != stale->originalWindowState)
                throw std::runtime_error("could not restore original staged C57E window state");
        } catch (const DisplayWindowReclaimed &) {
            windowReclaimed = true;
        }
    }
    {
        PausedDomain paused(domain, &hardware, pauseGuest);
        requireQemuIdentity(domain, pid, startTime);
        const auto finalHandle = hardware.read32(method + 0x240);
        const auto expectedFinalHandle =
            stale->fullWindowState
                ? tu104_plane_detail::windowMethodValue(stale->originalWindowState, 0x240)
                : 0;
        if (windowReclaimed) {
            for (unsigned window = 0; window < WindowCount; ++window) {
                const auto liveMethod = WindowMethodBase + window * 0x1000ULL;
                if (hardware.read32(liveMethod + 0x240) == stale->handle)
                    throw std::runtime_error(
                        "a display window still references the retained handle after takeover");
            }
        } else if ((hardware.read32(statusAddress) & WindowScanoutActive) != 0 ||
                   (stale->fullWindowState && finalHandle != expectedFinalHandle) ||
                   (!stale->fullWindowState && !stalledButNotLive && finalHandle != 0 &&
                    finalHandle != stale->handle) ||
                   (hardware.read32(coreAddress) & 0xf) != stale->originalCore.owner ||
                   hardware.read32(coreAddress + 4) != stale->originalCore.formatBounds ||
                   (stale->fullCoreState &&
                    !tu104_plane_detail::sameCoreWindowState(
                        readCoreWindowState(hardware, stale->window), stale->originalCore))) {
            throw std::runtime_error("retained-plane hardware state changed during cleanup");
        }
        const auto currentInstance =
            static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
        if (currentInstance == stale->instanceAddress) {
            const auto address = stale->instanceAddress + stale->contextOffset;
            const auto current = hardware.readVram(address, 24);
            if (std::equal(current.begin(), current.end(), stale->installedDescriptor.begin())) {
                hardware.writeVram(address, stale->originalDescriptor.data(),
                                   stale->originalDescriptor.size());
                const auto restored = hardware.readVram(address, 24);
                if (!std::equal(restored.begin(), restored.end(),
                                stale->originalDescriptor.begin()))
                    throw std::runtime_error("could not restore stale display context descriptor");
            } else if (!std::equal(current.begin(), current.end(),
                                   stale->originalDescriptor.begin())) {
                const auto currentStart =
                    ((static_cast<std::uint64_t>(load32(current, 8) & 0x7f) << 32) |
                     load32(current, 4))
                    << 8;
                if (currentStart == stale->vramBase)
                    throw std::runtime_error(
                        "display context still references the retained-plane range");
            }
            if (stale->ramhtOffset) {
                const auto ramhtAddress = stale->instanceAddress + stale->ramhtOffset;
                const auto currentRamht = hardware.readVram(ramhtAddress, 8);
                if (stale->indexedLut) {
                    const auto currentLut = hardware.readVram(stale->indexedLutBase,
                                                              tu104_plane_detail::IndexedLutBytes);
                    if (std::equal(currentLut.begin(), currentLut.end(),
                                   stale->installedIndexedLut.begin())) {
                        hardware.writeVram(stale->indexedLutBase, stale->originalIndexedLut.data(),
                                           stale->originalIndexedLut.size());
                    } else if (!std::equal(currentLut.begin(), currentLut.end(),
                                           stale->originalIndexedLut.begin())) {
                        throw std::runtime_error(
                            "retained-plane indexed LUT changed during cleanup");
                    }
                }
                if (std::equal(currentRamht.begin(), currentRamht.end(),
                               stale->installedRamht.begin())) {
                    hardware.writeVram(ramhtAddress, stale->originalRamht.data(),
                                       stale->originalRamht.size());
                } else if (!std::equal(currentRamht.begin(), currentRamht.end(),
                                       stale->originalRamht.begin())) {
                    throw std::runtime_error("retained-plane RAMHT binding changed during cleanup");
                }
                if (stale->indexedLut) {
                    const auto restoredLut = hardware.readVram(stale->indexedLutBase,
                                                               tu104_plane_detail::IndexedLutBytes);
                    if (!std::equal(restoredLut.begin(), restoredLut.end(),
                                    stale->originalIndexedLut.begin()))
                        throw std::runtime_error("could not restore retained-plane indexed LUT");
                }
            }
        }
        if ((hardware.read32(exception) & 0xf0000000) == 0x10000000)
            hardware.write32(exception, 0x90000000);
        if (stale->fullDirectSurfaceState) {
            if (currentInstance != stale->instanceAddress)
                throw std::runtime_error(
                    "display instance changed; refusing unsafe retained VRAM clear");
            if (!stale->driverAllocated && !stale->allocatorFree) {
                for (unsigned head = 0; head < hardware.profile().headCount; ++head) {
                    const auto handle = hardware.read32(0x68a088 + head * 0x400ULL);
                    if (handle == stale->backingHandle ||
                        (stale->secondBackingHandle && handle == stale->secondBackingHandle) ||
                        (stale->thirdBackingHandle && handle == stale->thirdBackingHandle) ||
                        (stale->fourthBackingHandle && handle == stale->fourthBackingHandle) ||
                        (stale->indexedLutHandle && handle == stale->indexedLutHandle))
                        throw std::runtime_error("a retained VRAM backing became cursor-bound; "
                                                 "refusing unsafe recovery clear");
                }
            }
            const auto liveInstance = hardware.readVram(currentInstance, 0x2000);
            const bool backingValid =
                stale->allocatorFree ? true
                : stale->driverAllocated
                    ? localVramRangePresent(hardware, stale->backingHandle, stale->allocationBase,
                                            stale->allocationLength)
                    : ramhtHandleIsUnbound(liveInstance, stale->backingHandle) &&
                          (!stale->secondBackingHandle ||
                           ramhtHandleIsUnbound(liveInstance, stale->secondBackingHandle)) &&
                          (!stale->thirdBackingHandle ||
                           ramhtHandleIsUnbound(liveInstance, stale->thirdBackingHandle)) &&
                          (!stale->fourthBackingHandle ||
                           ramhtHandleIsUnbound(liveInstance, stale->fourthBackingHandle)) &&
                          (!stale->indexedLutHandle ||
                           ramhtHandleIsUnbound(liveInstance, stale->indexedLutHandle));
            if (!backingValid)
                throw std::runtime_error(
                    stale->driverAllocated
                        ? "driver-allocated HeadSurface disappeared; refusing unsafe recovery clear"
                        : "a retained VRAM backing became channel-bound; refusing unsafe recovery clear");
            validateBar1Hierarchy(hardware, stale->bar1);
            bool allInstalled = true;
            for (std::size_t slot = 0; slot < stale->bar1.pdeCount; ++slot) {
                const auto current =
                    readBar1Pde(hardware, stale->bar1.leaf, stale->bar1.pdeIndex + slot);
                if (current == stale->bar1.original[slot]) {
                    allInstalled = false;
                } else if (current != installedBar1Pde(stale->bar1, slot)) {
                    throw std::runtime_error("sparse BAR1 PDE run changed before recovery clear");
                }
            }
            if (allInstalled && !stale->allocatorFree) {
                DirectBar1Surface retained(hardware, stale->bar1, stale->vramBase,
                                           stale->vramLength);
                retained.clear(stale->vramLength);
            }
        }
        restoreBar1Mapping(hardware, stale->bar1);
        std::filesystem::remove(path);
    }
    std::cerr << "removed retained-plane state\n";
}

}

struct Tu104PersistentPlane::Impl {
    Impl(const std::string &domainName, std::shared_ptr<const Tu104KernelAccess> suppliedKernelAccess, bool noPause, std::optional<unsigned> requestedHead)
        : domain(domainName), kernelAccess(std::move(suppliedKernelAccess)), pauseGuest(!noPause),
          pid(qemuPid(domain)), startTime(qemuStartTime(pid)), fds(findRemoteFds(pid)),
          hardware(pid, fds.vfio), ram(pid, fds.ram, fds.ramSize), path(statePath(domain)) {
        const std::string commandLine = readText("/proc/" + std::to_string(pid) + "/cmdline");
        if (commandLine.find("q35") == std::string::npos)
            throw std::runtime_error("persistent plane requires the validated q35 RAM layout");

        requireQemuIdentity(domain, pid, startTime);
        if (std::filesystem::exists(path))
            clearStale(domain, path, pid, startTime, hardware, ram, pauseGuest);
        if (useUnallocatedVram)
            rmHeap = RmHeapMonitor::discover(ram, kernelAccess);
        {
            PausedDomain paused(domain, &hardware, pauseGuest);
            requireQemuIdentity(domain, pid, startTime);
            selection = selectPlane(hardware, requestedHead, useUnallocatedVram);
        }
        std::optional<tu104_plane_detail::AllocatorSurfaceRange> freeRange;
        if (useUnallocatedVram) {
            const auto [pitch, surfaceBytes] = unallocatedSurfaceGeometry(selection);
            (void)pitch;
            freeRange = rmHeap->select(surfaceBytes);
        }
        RetainedSurface source;
        {
            PausedDomain paused(domain, &hardware, pauseGuest);
            requireQemuIdentity(domain, pid, startTime);
            source = useUnallocatedVram
                         ? selectUnallocatedSurface(hardware, selection, *rmHeap, *freeRange)
                         : selectRetainedSurface(hardware, selection);
        }
        if (source.outputWidth > source.width || source.outputHeight > source.height)
            selection.installedCore.usageBounds |= 0x01000000;
        if (source.indexedLut) {
            selection.installedCore.formatBounds |= source.format == 0xe9 ? 0x2 : 0x4;
            selection.installedCore.usageBounds |= 0x00010000;
        }
        vramBase = source.base;
        vramLength = source.length;
        length = source.length;
        programHandle = source.handle;
        backingHandle = source.backingHandle;
        secondBackingHandle = source.secondBackingHandle;
        thirdBackingHandle = source.thirdBackingHandle;
        fourthBackingHandle = source.fourthBackingHandle;
        indexedLut = source.indexedLut;
        indexedLutHandle = source.indexedLutHandle;
        indexedLutBackingHandle = source.indexedLutBackingHandle;
        indexedLutRamhtOffset = source.indexedLutRamhtOffset;
        indexedLutBase = source.indexedLutBase;
        installedIndexedLutRamht = source.installedIndexedLutRamht;
        driverAllocated = source.driverAllocated;
        allocationBase = source.allocationBase;
        allocationLength = source.allocationLength;
        driverAllocationPool = source.driverAllocationPool;
        driverSurfaceWidth = source.driverSurfaceWidth;
        driverSurfaceHeight = source.driverSurfaceHeight;
        driverSurfacePitch = source.driverSurfacePitch;
        driverSurfaceStorage = source.driverSurfaceStorage;
        driverSurfaceOffset = source.driverSurfaceOffset;
        allocatorFree = source.allocatorFree;
        allocatorRange = source.allocatorRange;
        allocatorMemoryManager = source.allocatorMemoryManager;
        allocatorHeap = source.allocatorHeap;
        Bar1MappingState bar1Mapping;
        {
            PausedDomain paused(domain, &hardware, pauseGuest);
            requireQemuIdentity(domain, pid, startTime);
            bar1Mapping = planBar1Mapping(hardware, vramBase, vramLength);
        }
        PlaneState state{pid,
                         startTime,
                         DirectBar1StateTag,
                         length,
                         selection.window,
                         programHandle,
                         selection.instanceAddress,
                         selection.context.offset,
                         selection.originalCore,
                         selection.installedCore,
                         true,
                         selection.originalDescriptor,
                         source.descriptor,
                         0,
                         {},
                         {},
                         true,
                         selection.originalWindowState,
                         true,
                         bar1Mapping,
                         true,
                         vramBase,
                         vramLength,
                         backingHandle,
                         secondBackingHandle};
        state.thirdBackingHandle = thirdBackingHandle;
        state.fourthBackingHandle = fourthBackingHandle;
        state.indexedLut = indexedLut;
        state.indexedLutHandle = indexedLutBackingHandle;
        state.indexedLutBase = indexedLutBase;
        state.ramhtOffset = source.indexedLutRamhtOffset;
        state.originalRamht = source.originalIndexedLutRamht;
        state.installedRamht = source.installedIndexedLutRamht;
        state.originalIndexedLut = source.originalIndexedLut;
        state.installedIndexedLut = source.installedIndexedLut;
        state.driverAllocated = driverAllocated;
        state.allocationBase = allocationBase;
        state.allocationLength = allocationLength;
        state.allocatorFree = allocatorFree;
        state.allocatorMemoryManager = allocatorMemoryManager;
        state.allocatorHeap = allocatorHeap;
        state.allocatorBlock = allocatorRange.node;
        state.allocatorBlockBegin = allocatorRange.blockBegin;
        state.allocatorBlockEnd = allocatorRange.blockEnd;
        writeState(path, state);

        try {
            {
                PausedDomain paused(domain, &hardware, pauseGuest);
                requireQemuIdentity(domain, pid, startTime);
                requireAllocatorRangeFree();
                installBar1Mapping(hardware, bar1Mapping);
                directSurface = std::make_unique<DirectBar1Surface>(hardware, bar1Mapping, vramBase,
                                                                    vramLength);
                if (state.indexedLut) {
                    const auto ramhtAddress = state.instanceAddress + state.ramhtOffset;
                    const auto currentRamht = hardware.readVram(ramhtAddress, 8);
                    const auto currentLut = hardware.readVram(state.indexedLutBase,
                                                              tu104_plane_detail::IndexedLutBytes);
                    if (!std::equal(currentRamht.begin(), currentRamht.end(),
                                    state.originalRamht.begin()) ||
                        !std::equal(currentLut.begin(), currentLut.end(),
                                    state.originalIndexedLut.begin()))
                        throw std::runtime_error("indexed LUT allocation changed before setup");
                    hardware.writeVram(state.indexedLutBase, state.installedIndexedLut.data(),
                                       state.installedIndexedLut.size());
                    hardware.writeVram(ramhtAddress, state.installedRamht.data(),
                                       state.installedRamht.size());
                    const auto installedRamht = hardware.readVram(ramhtAddress, 8);
                    if (!std::equal(installedRamht.begin(), installedRamht.end(),
                                    state.installedRamht.begin()))
                        throw std::runtime_error("could not bind indexed LUT to display channel");
                }
                if (!backingIsUnbound())
                    throw std::runtime_error("a retained VRAM backing was claimed during setup");
            }
            if (allocatorFree) {
                // A full native-resolution clear can take long enough to make
                // a suspended guest visibly hitch.  The BAR1 mapping is
                // already private to this process, so initialize it while the
                // guest runs and bracket the write with allocator checks.
                requireAllocatorRangeFree();
                directSurface->clear(vramLength);
                requireAllocatorRangeFree();
            }
            painter = std::make_unique<tu104_plane_detail::PlanePainter>(
                directSurface->pixels(), source.width, source.height, source.pitch, 0,
                source.format == 0x1e   ? 1
                : source.format == 0xe9 ? 2
                                        : 4,
                selection.width, selection.height);
            auto installedWindowState = selection.templateWindowState;
            if (source.indexedLut) {
                tu104_plane_detail::setWindowMethodValue(installedWindowState, 0x440, 0x00010504);
                tu104_plane_detail::setWindowMethodValue(installedWindowState, 0x444,
                                                         source.indexedLutHandle);
                tu104_plane_detail::setWindowMethodValue(installedWindowState, 0x448,
                                                         source.indexedLutOffset);
            }
            const auto method = WindowMethodBase + selection.window * 0x1000ULL;
            const auto coreAddress = 0x681000 + selection.window * 0x80ULL;
            try {
                RingInjector core(hardware, ram, CoreUser, 0, pauseGuest);
                core.submitLive(
                    domain, pid, startTime,
                    tu104_plane_detail::coreWindowStateAndCommitBatch(selection.window,
                                                                      selection.installedCore),
                    [&] {
                        if ((hardware.read32(0x610664 + selection.window * 4ULL) &
                             WindowScanoutActive) != 0 ||
                            (hardware.read32(method) & 0xffc) !=
                                (hardware.read32(method + 4) & 0xffc))
                            throw std::runtime_error("selected display window stopped being idle");
                        if (!tu104_plane_detail::sameCoreWindowState(
                                readCoreWindowState(hardware, selection.window),
                                selection.originalCore))
                            throw std::runtime_error(
                                "selected display-window C57D state changed before install");
                        const auto sourceMethod =
                            WindowMethodBase + selection.sourceWindow * 0x1000ULL;
                        if ((hardware.read32(0x610664 + selection.sourceWindow * 4ULL) &
                             WindowScanoutActive) == 0 ||
                            readCoreWindowState(hardware, selection.sourceWindow).owner !=
                                selection.targetHead ||
                            ((hardware.read32(sourceMethod + 0x2ec) >> 4) & 0xff) <=
                                selection.compositionDepth)
                            throw std::runtime_error(
                                "target-head main plane changed before install");
                    });
            } catch (const std::exception &error) {
                throw std::runtime_error("core owner install failed: " + std::string(error.what()));
            }
            waitRegister(hardware, coreAddress, 0xf, selection.installedCore.owner,
                         "display-window owner install");
            waitRegister(hardware, coreAddress + 4, 0xffffffff,
                         selection.installedCore.formatBounds,
                         "display-window format-bounds install");
            waitRegister(hardware, coreAddress + 8, 0xffffffff,
                         selection.installedCore.rotatedFormatBounds,
                         "display-window rotated-bounds install");
            waitRegister(hardware, coreAddress + 0xc, 0xffffffff,
                         selection.installedCore.maxInputScaleFactor,
                         "display-window scale-bounds install");
            waitRegister(hardware, coreAddress + 0x10, 0xffffffff,
                         selection.installedCore.usageBounds,
                         "display-window usage-bounds install");

            const auto address = selection.instanceAddress + selection.context.offset;
            try {
                RingInjector window(hardware, ram, WindowUser + selection.window * 0x1000ULL,
                                    selection.channel, pauseGuest);
                window.submitLive(
                    domain, pid, startTime,
                    tu104_plane_detail::windowSetupBatch(
                        source.width, source.height, source.pitch, programHandle,
                        selection.compositionDepth, installedWindowState, source.storage,
                        source.outputWidth, source.outputHeight, 0, source.format),
                    [&] {
                        requireAllocatorRangeFree();
                        if (!tu104_plane_detail::sameCoreWindowState(
                                readCoreWindowState(hardware, selection.window),
                                selection.installedCore) ||
                            (hardware.read32(0x610664 + selection.window * 4ULL) &
                             WindowScanoutActive) != 0 ||
                            (hardware.read32(method) & 0xffc) !=
                                (hardware.read32(method + 4) & 0xffc))
                            throw std::runtime_error(
                                "selected display window changed before surface install");
                        hardware.writeVram(address, source.descriptor.data(),
                                           source.descriptor.size());
                    });
                window.submitLive(domain, pid, startTime,
                                  tu104_plane_detail::windowCommitBatch(false, false));
            } catch (const std::exception &error) {
                throw std::runtime_error("window surface install failed: " +
                                         std::string(error.what()));
            }
            const auto expectedSize = source.width | (source.height << 16);
            waitRegister(hardware, method + 0x224, 0xffffffff, expectedSize,
                         "display-window surface install");
            waitRegister(hardware, method + 0x240, 0xffffffff, programHandle,
                         "display-window DMA handle install");
            try {
                waitRegister(hardware, 0x610664 + selection.window * 4ULL, WindowScanoutActive,
                             WindowScanoutActive, "display-window live scanout");
                // Ownership can become active just before C57E validates and
                // begins fetching the image.  Give that validation several
                // scanout intervals, then reject a channel exception instead
                // of reporting a false-positive retained plane.
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                if ((hardware.read32(0x610664 + selection.window * 4ULL) & WindowScanoutActive) ==
                    0)
                    throw std::runtime_error("display-window scanout stopped after activation");
                requireNoChannelException();
            } catch (const std::exception &error) {
                const auto exception = 0x611020 + selection.channel * 12ULL;
                throw std::runtime_error(std::string(error.what()) + "; channel exception " +
                                         displayExceptionDetail(hardware.read32(exception),
                                                                hardware.read32(exception + 4),
                                                                hardware.read32(exception + 8)));
            }
        } catch (...) {
            try {
                clearStale(domain, path, pid, startTime, hardware, ram, pauseGuest);
            } catch (const std::exception &rollbackError) {
                std::cerr << "persistent-plane rollback deferred: " << rollbackError.what() << '\n';
            }
            throw;
        }

        active = true;
        diagnosticStarted = std::chrono::steady_clock::now();
        try {
            activationDiagnostics = displayDiagnosticSnapshot();
        } catch (const std::exception &error) {
            activationDiagnostics = std::string("baseline unavailable: ") + error.what() + '\n';
        }
        const auto &profile = hardware.profile();
        std::cerr << "retained " << profile.name << " VRAM plane active: " << source.width << 'x'
                  << source.height << " output=" << source.outputWidth << 'x' << source.outputHeight
                  << " window=" << selection.window << " head=" << selection.targetHead
                  << " depth=" << selection.compositionDepth
                  << " scaler=" << (selection.scalerCapable ? "yes" : "no") << " vram=0x"
                  << std::hex << vramBase << std::dec
                  << (allocatorFree     ? " NVIDIA-RM-free experimental"
                      : driverAllocated ? " NVIDIA-RM-allocated"
                                        : "")
                  << " classes=0x" << std::hex << profile.coreClass << "/0x" << profile.windowClass
                  << "/0x" << profile.capabilitiesClass << std::dec
                  << (profile.experimental ? " experimental" : "")
                  << "; updates are sparse BAR1 stores\n";
    }

    ~Impl() {
        if (active && !cleanupAttempted) {
            std::string error;
            if (!closePlane(error))
                std::cerr << "retained plane cleanup deferred: " << error << '\n';
        }
    }

    void requireNoChannelException() const {
        const auto exception = 0x611020 + selection.channel * 12ULL;
        const auto stat = hardware.read32(exception);
        if ((stat & 0xf0000000) != 0x10000000)
            return;
        throw PlaneTemporarilyUnavailable("display-window channel exception: " +
                                          displayExceptionDetail(stat,
                                                                 hardware.read32(exception + 4),
                                                                 hardware.read32(exception + 8)));
    }

    // Only sample at activation and on failure. These are existing read-only
    // display-state registers; never inspect VRAM through a remapped aperture
    // or change guest state for diagnostics. Samples are sequential, not atomic.
    std::string displayDiagnosticSnapshot() {
        std::ostringstream out;
        const auto &profile = hardware.profile();
        auto reg = [&](const char *name, std::uint64_t address) {
            out << ' ' << name << "[0x" << std::hex << address << "]=";
            try {
                out << "0x" << hardware.read32(address);
            } catch (const std::exception &error) {
                out << "unreadable(" << error.what() << ')';
            }
        };
        out << "display:";
        reg("instance", DisplayInstanceRegister);
        reg("core-put", CoreUser);
        reg("core-get", CoreUser + 4);
        out << '\n';
        for (unsigned sor = 0; sor < profile.sorCount; ++sor) {
            out << "sor=" << std::dec << sor;
            reg("head-routing", 0x680300 + sor * 0x20ULL);
            out << '\n';
        }
        for (unsigned head = 0; head < profile.headCount; ++head) {
            const auto base = 0x682000 + head * 0x400ULL;
            out << "head=" << std::dec << head;
            reg("pixel-clock", base + 0x0c);
            reg("viewport", base + 0x58);
            reg("raster", base + 0x64);
            out << '\n';
        }
        for (unsigned window = 0; window < profile.windowCount; ++window) {
            const auto core = 0x681000 + window * 0x80ULL;
            const auto method = WindowMethodBase + window * 0x1000ULL;
            const auto exception = 0x611020 + (window + 1) * 12ULL;
            out << "window=" << std::dec << window
                << (window == selection.window ? " [selected]" : "")
                << (window == selection.sourceWindow ? " [source]" : "");
            reg("scanout-status", 0x610664 + window * 4ULL);
            reg("owner-control", core);
            reg("put", method);
            reg("get", method + 4);
            reg("exception-stat", exception);
            reg("exception-data", exception + 4);
            reg("exception-code", exception + 8);
            reg("format-bounds", core + 4);
            reg("rotated-format-bounds", core + 8);
            reg("max-input-scale", core + 0xc);
            reg("usage-bounds", core + 0x10);
            reg("precomp-capability-a", DisplayCapabilitiesBase + 0x780 + window * 32ULL);
            out << '\n' << "  window-methods (absolute-address=value):";
            unsigned column = 0;
            for (const auto offset : tu104_plane_detail::WindowStateMethodOffsets) {
                if (column++ % 8 == 0)
                    out << "\n   ";
                reg("", method + offset);
            }
            if (profile.c67WindowAbi) {
                out << "\n  C67E extended state:";
                for (const auto offset : {0x204, 0x23c, 0x30c, 0x330, 0x334, 0x338, 0x33c})
                    reg("", method + offset);
            }
            out << '\n';
        }
        return out.str();
    }

    void logPlaneFailure(std::uint32_t status, std::uint32_t put, std::uint32_t get,
                         std::uint32_t handle, unsigned owner) noexcept {
        // Failure reporting must not replace the original transition error.
        try {
            std::ostringstream out;
            out << "retained-plane diagnostics BEGIN (before cleanup; non-atomic samples)\n"
                << "profile=" << hardware.profile().name << " domain=" << domain
                << " qemu-pid=" << pid << " window=" << selection.window
                << " source-window=" << selection.sourceWindow
                << " expected-head=" << selection.installedCore.owner << " age-ms="
                << std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - diagnosticStarted)
                       .count()
                << " successful-frames=" << diagnosticFrames << '\n'
                << "trigger: ring-changed=" << (put != get)
                << " scanout-inactive=" << ((status & WindowScanoutActive) == 0)
                << " handle-changed=" << (handle != programHandle)
                << " owner-changed=" << (owner != selection.installedCore.owner) << " status=0x"
                << std::hex << status << " put=0x" << put << " get=0x" << get << " handle=0x"
                << handle << " expected-handle=0x" << programHandle << " owner=0x" << owner
                << " expected-instance=0x" << selection.instanceAddress << " surface-base=0x"
                << vramBase << " surface-bytes=0x" << vramLength << std::dec
                << " size=" << selection.width << 'x' << selection.height
                << " pitch=" << selection.pitch << " depth=" << selection.compositionDepth
                << " allocator-free=" << allocatorFree << " driver-allocated=" << driverAllocated
                << " pause-guest=" << pauseGuest << '\n'
                << "ACTIVATION SNAPSHOT\n"
                << activationDiagnostics << "FAILURE SNAPSHOT\n"
                << displayDiagnosticSnapshot() << "retained-plane diagnostics END\n";
            std::cerr << out.str();
        } catch (...) {
            // The original failure still reaches the normal error logger.
        }
    }

    void requirePlaneActive() {
        const auto status = hardware.read32(0x610664 + selection.window * 4ULL);
        const auto method = WindowMethodBase + selection.window * 0x1000ULL;
        const auto put = hardware.read32(method) & 0xffc;
        const auto get = hardware.read32(method + 4) & 0xffc;
        const auto handle = hardware.read32(method + 0x240);
        const auto owner = hardware.read32(0x681000 + selection.window * 0x80ULL) & 0xf;
        if (put != get || (status & WindowScanoutActive) == 0 || handle != programHandle ||
            owner != selection.installedCore.owner) {
            logPlaneFailure(status, put, get, handle, owner);
            throw PlaneTemporarilyUnavailable(
                put != get ? "display window ring changed during DWM transition"
                           : "retained display plane is no longer active");
        }
    }

    void requireAllocatorRangeFree() {
        if (!allocatorFree)
            return;
        std::string reason;
        if (!rmHeap || !rmHeap->rangeStillFree(allocatorRange, &reason))
            throw PlaneTemporarilyUnavailable("experimental VRAM range lost allocator ownership: " +
                                              reason);
    }

    bool render(const tu104_box_frame &frame, const Vancar::Ui::UiDrawList *ui, std::string &error, bool *temporarilyUnavailable, const Vancar::Ui::UiDrawList *menuUi) noexcept {
        if (temporarilyUnavailable)
            *temporarilyUnavailable = false;
        try {
            if (!active)
                throw std::runtime_error("retained plane is not active");
            // Verify the hardware window before every BAR1 paint so no pixels
            // are written after DWM begins reclaiming this plane. The slower
            // identity check below remains rate-limited.
            requirePlaneActive();
            requireNoChannelException();
            requireAllocatorRangeFree();
            if (livenessCountdown == 0) {
                requireQemuIdentity(domain, pid, startTime);
                if (!backingIsCursorUnbound())
                    throw std::runtime_error(
                        "a retained VRAM backing became bound to a hardware cursor");
                livenessCountdown = 120;
            }
            --livenessCountdown;
            if (!driverAllocationScanoutRetained())
                throw PlaneTemporarilyUnavailable(
                    "driver-allocated HeadSurface is no longer a confined "
                    "display-head scanout");
            if (!backingIsCursorUnbound())
                throw std::runtime_error(
                    "a retained VRAM backing became bound to a hardware cursor");
            tu104_plane_detail::PlanePaintTiming timing;
            if (frame.magic != TU104_BOX_STREAM_MAGIC ||
                frame.version != TU104_BOX_STREAM_VERSION ||
                frame.count > TU104_BOX_STREAM_MAX_BOXES || !painter->render(frame, ui, &timing, menuUi))
                throw std::runtime_error("invalid persistent-plane geometry");
            if (!metricFrames)
                metricStarted = std::chrono::steady_clock::now();
            ++metricFrames;
            ++diagnosticFrames;
            if (timing.changed) {
                ++metricBuilds;
                metricBuildTotalNs += timing.buildNanoseconds;
                metricBuildMaximumNs = std::max(metricBuildMaximumNs, timing.buildNanoseconds);
                metricDrawTotalNs += timing.drawNanoseconds;
                metricDrawMaximumNs = std::max(metricDrawMaximumNs, timing.drawNanoseconds);
            } else {
                ++metricMemoHits;
            }
            return true;
        } catch (const PlaneTemporarilyUnavailable &caught) {
            if (temporarilyUnavailable)
                *temporarilyUnavailable = true;
            error = caught.what();
            return false;
        } catch (const std::exception &caught) {
            error = caught.what();
            return false;
        }
    }

    Tu104PersistentPlaneMetrics metrics() const noexcept {
        const double elapsed =
            metricFrames > 1
                ? std::chrono::duration<double>(std::chrono::steady_clock::now() - metricStarted)
                      .count()
                : 0.0;
        return Tu104PersistentPlaneMetrics{
            metricFrames,
            metricBuilds,
            metricMemoHits,
            metricBuilds,
            elapsed > 0.0 ? static_cast<double>(metricFrames - 1) / elapsed : 0.0,
            metricBuilds ? static_cast<double>(metricBuildTotalNs) / metricBuilds / 1e3 : 0.0,
            static_cast<double>(metricBuildMaximumNs) / 1e3,
            metricBuilds ? static_cast<double>(metricDrawTotalNs) / metricBuilds / 1e3 : 0.0,
            static_cast<double>(metricDrawMaximumNs) / 1e3,
        };
    }

    OverlayViewport viewport() const noexcept {
        return {selection.width, selection.height};
    }

    bool closePlane(std::string &error) noexcept {
        if (!active)
            return true;
        cleanupAttempted = true;
        try {
            {
                PausedDomain paused(domain, &hardware, pauseGuest);
                requireQemuIdentity(domain, pid, startTime);
                if (backingIsUnbound()) {
                    painter->clear();
                } else {
                    std::cerr << (allocatorFree
                                      ? "the experimental VRAM range is no longer allocator-free; "
                                      : "a retained VRAM backing is cursor-bound; ")
                              << "skipping unsafe pixel clear\n";
                }
                hardware.restorePramin();
            }
            clearStale(domain, path, pid, startTime, hardware, ram, pauseGuest);
            active = false;
            return true;
        } catch (const std::exception &caught) {
            error = caught.what();
            return false;
        }
    }

    bool backingIsCursorUnbound() const {
        if (driverAllocated || allocatorFree)
            return true;
        for (unsigned head = 0; head < hardware.profile().headCount; ++head) {
            const auto handle = hardware.read32(0x68a088 + head * 0x400ULL);
            if (handle == backingHandle || (secondBackingHandle && handle == secondBackingHandle) ||
                (thirdBackingHandle && handle == thirdBackingHandle) ||
                (fourthBackingHandle && handle == fourthBackingHandle) ||
                (indexedLutBackingHandle && handle == indexedLutBackingHandle))
                return false;
        }
        return true;
    }

    bool driverAllocationScanoutRetained() {
        if (!driverAllocated)
            return true;
        const auto sourceWindow = selection.sourceWindow;
        const auto status = hardware.read32(0x610664 + sourceWindow * 4ULL);
        const auto method = WindowMethodBase + sourceWindow * 0x1000ULL;
        const auto core = 0x682000 + selection.targetHead * 0x400ULL;
        const auto viewport = hardware.read32(core + 0x58);
        const auto size = hardware.read32(method + 0x224);
        const unsigned width = size & 0xffff;
        const unsigned height = size >> 16;
        const auto storage = hardware.read32(method + 0x228);
        const auto format = hardware.read32(method + 0x22c) & 0xff;
        const unsigned pitch = (hardware.read32(method + 0x230) & 0x1fff) * 64U;
        const auto offset = static_cast<std::uint64_t>(hardware.read32(method + 0x260)) << 8;
        const auto pointIn = hardware.read32(method + 0x290);
        const unsigned inputX = pointIn & 0xffff;
        const unsigned inputY = pointIn >> 16;
        const auto sizeIn = hardware.read32(method + 0x298);
        const unsigned inputWidth = sizeIn & 0xffff;
        const unsigned inputHeight = sizeIn >> 16;
        const auto sizeOut = hardware.read32(method + 0x2a4);
        const unsigned outputWidth = sizeOut & 0xffff;
        const unsigned outputHeight = sizeOut >> 16;
        if (!width || !height || format != 0xcf || (storage & 0x10) || pitch < width * 4U ||
            (storage & 0xf) > 5 || !inputWidth || !inputHeight || inputX || inputY ||
            inputX > width || inputWidth > width - inputX || inputY > height ||
            inputHeight > height - inputY || vramBase < allocationBase)
            return false;
        const auto tailOffset = vramBase - allocationBase;
        const auto bytes =
            tu104_plane_detail::blockLinearSurfaceBytes(pitch, selection.height, storage & 0xf);
        if (offset > tailOffset || bytes > tailOffset - offset ||
            DriverTailGuardBytes > tailOffset - offset - bytes)
            return false;
        const auto activeHandle = hardware.read32(method + 0x240);
        const bool knownHeadSurface = std::any_of(
            driverAllocationPool.begin(), driverAllocationPool.end(),
            [&](const LocalVramObject &object) { return object.handle == activeHandle; });
        return (status & WindowScanoutActive) != 0 && knownHeadSurface &&
               readCoreWindowState(hardware, sourceWindow).owner == selection.targetHead &&
               width == driverSurfaceWidth && height == driverSurfaceHeight &&
               pitch == driverSurfacePitch && storage == driverSurfaceStorage &&
               offset == driverSurfaceOffset && (viewport & 0x7fff) == selection.width &&
               ((viewport >> 16) & 0x7fff) == selection.height && inputWidth >= selection.width &&
               inputHeight >= selection.height && outputWidth >= selection.width &&
               outputHeight >= selection.height;
    }

    bool backingRamhtIsUnbound() {
        const auto currentInstance =
            static_cast<std::uint64_t>(hardware.read32(DisplayInstanceRegister)) << 16;
        if (currentInstance != selection.instanceAddress)
            return false;
        const auto instance = hardware.readVram(currentInstance, 0x2000);
        bool backingValid;
        if (allocatorFree) {
            backingValid = rmHeap && rmHeap->rangeStillFree(allocatorRange);
        } else if (driverAllocated) {
            const auto live = localVramObjects(hardware);
            backingValid =
                !driverAllocationPool.empty() &&
                std::all_of(driverAllocationPool.begin(), driverAllocationPool.end(),
                            [&](const LocalVramObject &wanted) {
                                return std::any_of(live.begin(), live.end(),
                                                   [&](const LocalVramObject &object) {
                                                       return object.handle == wanted.handle &&
                                                              object.base == wanted.base &&
                                                              object.length == wanted.length;
                                                   });
                            });
        } else {
            backingValid =
                ramhtHandleIsUnbound(instance, backingHandle) &&
                (!secondBackingHandle || ramhtHandleIsUnbound(instance, secondBackingHandle)) &&
                (!thirdBackingHandle || ramhtHandleIsUnbound(instance, thirdBackingHandle)) &&
                (!fourthBackingHandle || ramhtHandleIsUnbound(instance, fourthBackingHandle)) &&
                (!indexedLutBackingHandle ||
                 ramhtHandleIsUnbound(instance, indexedLutBackingHandle));
        }
        return backingValid &&
               (!indexedLut || (indexedLutRamhtOffset + 8 <= instance.size() &&
                                std::equal(instance.begin() + indexedLutRamhtOffset,
                                           instance.begin() + indexedLutRamhtOffset + 8,
                                           installedIndexedLutRamht.begin())));
    }

    bool backingIsUnbound() {
        return backingIsCursorUnbound() && backingRamhtIsUnbound();
    }

    std::string domain;
    std::shared_ptr<const Tu104KernelAccess> kernelAccess;
    bool pauseGuest{true};
    const bool useUnallocatedVram{true};
    pid_t pid{};
    std::uint64_t startTime{};
    RemoteFds fds;
    Hardware hardware;
    QemuRam ram;
    std::filesystem::path path;
    Selection selection;
    std::uint64_t length{};
    std::uint64_t vramBase{}, vramLength{};
    std::uint32_t programHandle{};
    std::uint32_t backingHandle{}, secondBackingHandle{};
    std::uint32_t thirdBackingHandle{}, fourthBackingHandle{};
    bool indexedLut{};
    std::uint32_t indexedLutHandle{}, indexedLutBackingHandle{}, indexedLutRamhtOffset{};
    std::uint64_t indexedLutBase{};
    bool driverAllocated{};
    std::uint64_t allocationBase{}, allocationLength{};
    std::vector<LocalVramObject> driverAllocationPool;
    bool allocatorFree{};
    tu104_plane_detail::AllocatorSurfaceRange allocatorRange{};
    std::uint64_t allocatorMemoryManager{}, allocatorHeap{};
    std::unique_ptr<RmHeapMonitor> rmHeap;
    unsigned driverSurfaceWidth{}, driverSurfaceHeight{}, driverSurfacePitch{};
    std::uint32_t driverSurfaceStorage{};
    std::uint64_t driverSurfaceOffset{};
    std::array<std::uint8_t, 8> installedIndexedLutRamht{};
    std::unique_ptr<DirectBar1Surface> directSurface;
    std::unique_ptr<tu104_plane_detail::PlanePainter> painter;
    std::chrono::steady_clock::time_point metricStarted{};
    std::uint64_t metricFrames{}, metricBuilds{}, metricMemoHits{};
    std::uint64_t metricBuildTotalNs{}, metricBuildMaximumNs{};
    std::uint64_t metricDrawTotalNs{}, metricDrawMaximumNs{};
    unsigned livenessCountdown{};
    std::string activationDiagnostics;
    std::chrono::steady_clock::time_point diagnosticStarted{};
    std::uint64_t diagnosticFrames{};
    bool active{};
    bool cleanupAttempted{};
};

Tu104PersistentPlane::Tu104PersistentPlane(std::unique_ptr<Impl> implementation)
    : implementation_(std::move(implementation)) {}

Tu104PersistentPlane::~Tu104PersistentPlane() = default;

std::unique_ptr<Tu104PersistentPlane> Tu104PersistentPlane::create(const std::string &domain, std::string &error, bool *temporarilyUnavailable, std::shared_ptr<const Tu104KernelAccess> kernelAccess, bool noPause, std::optional<unsigned> requestedHead) noexcept {
    if (temporarilyUnavailable)
        *temporarilyUnavailable = false;
    try {
        return std::unique_ptr<Tu104PersistentPlane>(new Tu104PersistentPlane(
            std::make_unique<Impl>(domain, std::move(kernelAccess), noPause, requestedHead)));
    } catch (const PlaneTemporarilyUnavailable &caught) {
        if (temporarilyUnavailable)
            *temporarilyUnavailable = true;
        error = caught.what();
        return nullptr;
    } catch (const std::exception &caught) {
        error = caught.what();
        return nullptr;
    }
}

bool Tu104PersistentPlane::recover(const std::string &domain, std::string &error,
                                   bool noPause) noexcept {
    try {
        const auto pid = qemuPid(domain);
        const auto startTime = qemuStartTime(pid);
        const auto fds = findRemoteFds(pid);
        Hardware hardware(pid, fds.vfio);
        QemuRam ram(pid, fds.ram, fds.ramSize);
        const auto path = statePath(domain);
        if (std::filesystem::exists(path))
            clearStale(domain, path, pid, startTime, hardware, ram, !noPause);
        return true;
    } catch (const std::exception &caught) {
        error = caught.what();
        return false;
    }
}

bool Tu104PersistentPlane::render(const tu104_box_frame &frame, const Vancar::Ui::UiDrawList *ui, std::string &error, bool *temporarilyUnavailable, const Vancar::Ui::UiDrawList *menuUi) noexcept {
    return implementation_ && implementation_->render(frame, ui, error, temporarilyUnavailable, menuUi);
}

Tu104PersistentPlaneMetrics Tu104PersistentPlane::metrics() const noexcept {
    return implementation_ ? implementation_->metrics() : Tu104PersistentPlaneMetrics{};
}

OverlayViewport Tu104PersistentPlane::viewport() const noexcept {
    return implementation_ ? implementation_->viewport() : OverlayViewport{};
}

bool Tu104PersistentPlane::close(std::string &error) noexcept {
    return !implementation_ || implementation_->closePlane(error);
}
