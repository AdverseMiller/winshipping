#include "platform/ps4/ReadPlan.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace Winshipping::Ps4 {

std::optional<std::vector<ReadGroup>> planReadGroups(std::vector<ReadSpan> spans, const std::function<bool(std::uint64_t, std::size_t)>& readable, std::size_t maximumBytes, std::size_t maximumGap) {
    std::sort(spans.begin(), spans.end(), [](const ReadSpan& left, const ReadSpan& right) { return left.address < right.address; });
    std::vector<ReadGroup> groups;
    for (const ReadSpan& span : spans) {
        if (!span.size) continue;
        if (span.address > std::numeric_limits<std::uint64_t>::max() - span.size) return std::nullopt;
        const std::uint64_t end = span.address + span.size;
        if (!groups.empty()) {
            ReadGroup& current = groups.back();
            const std::uint64_t mergedEnd = std::max(current.end, end);
            const bool nearby = span.address <= current.end || span.address - current.end <= maximumGap;
            if (nearby && mergedEnd - current.begin <= maximumBytes && readable(current.begin, static_cast<std::size_t>(mergedEnd - current.begin))) {
                current.end = mergedEnd;
                current.requests.push_back(span.requestIndex);
                continue;
            }
        }
        groups.push_back(ReadGroup{span.address, end, {span.requestIndex}});
    }
    return groups;
}

bool executeReadGroups(const std::vector<ReadGroup>& groups, MutableReadRequests requests, const std::function<bool(std::uint64_t, MutableBytes)>& read) {
    for (const ReadGroup& group : groups) {
        if (group.end <= group.begin || group.requests.empty()) return false;
        if (group.end - group.begin > CoalescedReadLimit) {
            for (const std::size_t index : group.requests) {
                if (index >= requests.size() || !read(requests.data()[index].address, requests.data()[index].data)) return false;
            }
            continue;
        }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(group.end - group.begin));
        if (!read(group.begin, MutableBytes{bytes})) {
            for (const std::size_t index : group.requests) {
                if (index >= requests.size() || !read(requests.data()[index].address, requests.data()[index].data)) return false;
            }
            continue;
        }
        for (const std::size_t index : group.requests) {
            if (index >= requests.size()) return false;
            const ReadRequest& request = requests.data()[index];
            if (request.address < group.begin || request.address > group.end || request.data.size() > group.end - request.address || (request.data.size() && !request.data.data())) return false;
            std::memcpy(request.data.data(), bytes.data() + request.address - group.begin, request.data.size());
        }
    }
    return true;
}

}
