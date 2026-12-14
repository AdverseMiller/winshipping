#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Winshipping::Ps4::Ipc {

using WriteSome = std::int32_t (*)(void* context, const void* bytes, std::size_t count);
using ReadSome = std::int32_t (*)(void* context, void* bytes, std::size_t count);

enum class StreamResult { Ok, Io, Length, Frame };

StreamResult writeFrame(WriteSome write, void* context, const std::vector<std::uint8_t>& frame);
StreamResult writeFrame(WriteSome write, void* context, const std::uint8_t* bytes, std::size_t length);
StreamResult readFrame(ReadSome read, void* context, std::uint64_t lastSequence, std::vector<std::uint8_t>& output);

}
