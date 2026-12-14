#pragma once

#include "memory/ProcessMemory.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace Winshipping::Ps4 {

struct ReadSpan {
    std::uint64_t address{};
    std::size_t size{};
    std::size_t requestIndex{};
};

struct ReadGroup {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::vector<std::size_t> requests;
};

inline constexpr std::size_t CoalescedReadLimit = 65536;

std::optional<std::vector<ReadGroup>> planReadGroups(std::vector<ReadSpan> spans, const std::function<bool(std::uint64_t, std::size_t)>& readable, std::size_t maximumBytes = CoalescedReadLimit, std::size_t maximumGap = 128);
bool executeReadGroups(const std::vector<ReadGroup>& groups, MutableReadRequests requests, const std::function<bool(std::uint64_t, MutableBytes)>& read);

}
