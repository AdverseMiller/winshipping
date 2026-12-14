#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

template <typename T> class MutableSpan {
  public:
    MutableSpan() = default;
    MutableSpan(T *data, std::size_t size) : data_(data), size_(size) {}
    MutableSpan(char *data, std::size_t bytes) : data_(reinterpret_cast<T *>(data)), size_(bytes / sizeof(T)) {}
    template <std::size_t N> MutableSpan(std::array<T, N> &values) : data_(values.data()), size_(N) {}
    MutableSpan(std::vector<T> &values) : data_(values.data()), size_(values.size()) {}
    T *data() const { return data_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

  private:
    T *data_{};
    std::size_t size_{};
};

template <typename T> class ConstSpan {
  public:
    ConstSpan() = default;
    ConstSpan(const T *data, std::size_t size) : data_(data), size_(size) {}
    ConstSpan(const char *data, std::size_t bytes) : data_(reinterpret_cast<const T *>(data)), size_(bytes / sizeof(T)) {}
    template <std::size_t N, typename U = T, std::enable_if_t<std::is_same_v<U, std::uint8_t>, int> = 0> ConstSpan(const char (&values)[N]) : data_(reinterpret_cast<const T *>(values)), size_(N ? N - 1 : 0) {}
    template <std::size_t N> ConstSpan(const std::array<T, N> &values) : data_(values.data()), size_(N) {}
    ConstSpan(const std::vector<T> &values) : data_(values.data()), size_(values.size()) {}
    const T *data() const { return data_; }
    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

  private:
    const T *data_{};
    std::size_t size_{};
};

using MutableBytes = MutableSpan<std::uint8_t>;
using ConstBytes = ConstSpan<std::uint8_t>;

struct ReadRequest {
    std::uint64_t address{};
    MutableBytes data{};
};
using MutableReadRequests = MutableSpan<ReadRequest>;

class ProcessMemory {
  public:
    virtual ~ProcessMemory() = default;
    virtual int read(std::uint64_t address, MutableBytes output) = 0;
    virtual int write(std::uint64_t address, ConstBytes input) = 0;
    virtual int readBatch(MutableReadRequests reads) {
        for (std::size_t index = 0; index < reads.size(); ++index) if (read(reads.data()[index].address, reads.data()[index].data) != 0) return -1;
        return 0;
    }
};
