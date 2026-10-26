#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

template <typename T> class MutableSpan {
  public:
    MutableSpan() = default;
    MutableSpan(T *data, std::size_t size) : data_(data), size_(size) {}
    MutableSpan(char *data, std::size_t bytes)
        : data_(reinterpret_cast<T *>(data)), size_(bytes / sizeof(T)) {}
    template <std::size_t N>
    MutableSpan(std::array<T, N> &values) : data_(values.data()), size_(N) {}
    MutableSpan(std::vector<T> &values) : data_(values.data()), size_(values.size()) {}

    T *data() const {
        return data_;
    }
    std::size_t size() const {
        return size_;
    }
    bool empty() const {
        return size_ == 0;
    }

  private:
    T *data_{};
    std::size_t size_{};
};

template <typename T> class ConstSpan {
  public:
    ConstSpan() = default;
    ConstSpan(const T *data, std::size_t size) : data_(data), size_(size) {}
    ConstSpan(const char *data, std::size_t bytes)
        : data_(reinterpret_cast<const T *>(data)), size_(bytes / sizeof(T)) {}
    template <std::size_t N, typename U = T,
              std::enable_if_t<std::is_same_v<U, std::uint8_t>, int> = 0>
    ConstSpan(const char (&values)[N])
        : data_(reinterpret_cast<const T *>(values)), size_(N ? N - 1 : 0) {}
    template <std::size_t N>
    ConstSpan(const std::array<T, N> &values) : data_(values.data()), size_(N) {}
    ConstSpan(const std::vector<T> &values) : data_(values.data()), size_(values.size()) {}

    const T *data() const {
        return data_;
    }
    std::size_t size() const {
        return size_;
    }
    bool empty() const {
        return size_ == 0;
    }

  private:
    const T *data_{};
    std::size_t size_{};
};

using MutableBytes = MutableSpan<std::uint8_t>;
using ConstBytes = ConstSpan<std::uint8_t>;

bool windowsProcessNameMatches(std::string_view actual, std::string_view requested);

struct ReadRequest {
    std::uint64_t address{};
    MutableBytes data{};
};
using MutableReadRequests = MutableSpan<ReadRequest>;

struct GuestPhysicalMemoryMetadata {
    std::uint64_t max_address{std::numeric_limits<std::uint64_t>::max()};
    std::uint64_t real_size{};
    bool readonly{true};
};

class NativePhysicalMemory;
class GuestProcess;
class WindowsKernel;

class GuestPhysicalMemory {
  public:
    GuestPhysicalMemory() = default;

    static GuestPhysicalMemory openQemu(const std::string &guest, std::string &error);
    explicit operator bool() const {
        return static_cast<bool>(memory_);
    }

    int read(std::uint64_t address, MutableBytes output) const;
    int readBatch(MutableReadRequests reads) const;
    int write(std::uint64_t address, ConstBytes input) const;
    GuestPhysicalMemoryMetadata metadata() const;

  private:
    explicit GuestPhysicalMemory(std::shared_ptr<NativePhysicalMemory> memory)
        : memory_(std::move(memory)) {}
    std::shared_ptr<NativePhysicalMemory> memory_;

    friend class GuestProcess;
    friend class WindowsKernel;
};

constexpr std::uint64_t Address_INVALID = std::numeric_limits<std::uint64_t>::max();

struct WindowsProcessInfo {
    std::uint64_t address{};
    std::uint32_t pid{};
    std::string name;
    std::uint64_t dtb1{};
    std::uint64_t dtb2{Address_INVALID};
};

struct WindowsModuleInfo {
    std::uint64_t address{};
    std::uint64_t base{};
    std::uint64_t size{};
    std::string name;
    std::string path;
};

class NativeVirtualMemory {
  public:
    struct TranslationCache;

    NativeVirtualMemory() = default;
    NativeVirtualMemory(GuestPhysicalMemory physical, std::uint64_t dtb);

    int read(std::uint64_t address, MutableBytes output) const;
    int readBatch(MutableReadRequests reads) const;
    int write(std::uint64_t address, ConstBytes input) const;
    std::uint64_t dtb() const {
        return dtb_;
    }

  private:
    GuestPhysicalMemory physical_;
    std::uint64_t dtb_{};
    std::shared_ptr<TranslationCache> cache_;
};

class GuestProcess {
  public:
    GuestProcess() = default;

    int read(std::uint64_t address, MutableBytes output) {
        return memory_.read(address, output);
    }
    int readBatch(MutableReadRequests reads) {
        return memory_.readBatch(reads);
    }
    int write(std::uint64_t address, ConstBytes input) {
        return memory_.write(address, input);
    }
    int primary_module(WindowsModuleInfo *module) const {
        if (!module || !sectionBase_)
            return -1;
        *module = WindowsModuleInfo{0, sectionBase_, 0, info_.name, info_.name};
        return 0;
    }
    const WindowsProcessInfo &info() const {
        return info_;
    }

  private:
    NativeVirtualMemory memory_;
    WindowsProcessInfo info_;
    std::uint64_t sectionBase_{};

    friend class WindowsKernel;
};

class GuestKeyboardState {
  public:
    bool is_down(int virtualKey) const {
        if (virtualKey < 0 || virtualKey > 255)
            return false;
        const auto key = static_cast<unsigned>(virtualKey);
        return (bytes_[key / 4] & (1U << ((key % 4) * 2))) != 0;
    }

  private:
    std::array<std::uint8_t, 64> bytes_{};
    friend class GuestKeyboard;
};

class GuestKeyboard {
  public:
    bool is_down(int virtualKey) {
        GuestKeyboardState current;
        return state(&current) == 0 && current.is_down(virtualKey);
    }
    int state(GuestKeyboardState *state) {
        if (!state || !keyStateAddress_)
            return -1;
        return memory_.read(keyStateAddress_, MutableBytes(state->bytes_));
    }

  private:
    NativeVirtualMemory memory_;
    std::uint64_t keyStateAddress_{};
    friend class WindowsKernel;
};

struct GuestCursorPosition {
    std::int32_t x{};
    std::int32_t y{};
};

class GuestCursor {
  public:
    int position(GuestCursorPosition *position) {
        if (!position || !positionAddress_)
            return -1;
        return memory_.read(positionAddress_,
                            MutableBytes(reinterpret_cast<std::uint8_t *>(position),
                                         sizeof(*position)));
    }

  private:
    NativeVirtualMemory memory_;
    std::uint64_t positionAddress_{};
    friend class WindowsKernel;
};

class WindowsKernel {
  public:
    WindowsKernel() = default;

    static bool create(const GuestPhysicalMemory &physical, std::uint64_t dtb,
                       std::uint64_t kernelBase, WindowsKernel &result, std::string &error);

    int read(std::uint64_t address, MutableBytes output) {
        return memory_.read(address, output);
    }
    int write(std::uint64_t address, ConstBytes input) {
        return memory_.write(address, input);
    }
    int readBatch(MutableReadRequests reads) {
        return memory_.readBatch(reads);
    }
    void process_info_list_callback(const std::function<bool(WindowsProcessInfo)> &callback) const;
    int process_info_by_pid(std::uint32_t pid, WindowsProcessInfo *info) const;
    int process_by_info(const WindowsProcessInfo &info, GuestProcess *process) const;
    int module_by_name(ConstBytes name, WindowsModuleInfo *module) const;
    int keyboard(GuestKeyboard *keyboard) const;
    int cursor(GuestCursor *cursor) const;

    std::uint64_t kernelBase() const {
        return kernelBase_;
    }
    std::uint64_t kernelDtb() const {
        return memory_.dtb();
    }

  private:
    struct ProcessOffsets {
        std::uint32_t pid{};
        std::uint32_t links{};
        std::uint32_t name{};
        std::uint32_t peb{};
        std::uint32_t sectionBase{};
        std::uint32_t directoryTableBase{0x28};
    };

    bool refreshProcesses(std::string &error);
    bool refreshModules(std::string &error);

    GuestPhysicalMemory physical_;
    NativeVirtualMemory memory_;
    std::uint64_t kernelBase_{};
    std::uint64_t systemProcess_{};
    std::uint32_t buildNumber_{};
    ProcessOffsets offsets_;
    std::vector<WindowsProcessInfo> processes_;
    std::vector<WindowsModuleInfo> modules_;
};
