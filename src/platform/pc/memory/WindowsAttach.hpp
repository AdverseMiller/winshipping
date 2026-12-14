#pragma once

#include "platform/pc/memory/Dtb.hpp"
#include "platform/pc/memory/NativeMemory.hpp"

#include <string>
#include <string_view>

namespace Winshipping {
enum class ProcessImageMatch { Exact, Other, Unavailable };

bool attachWindowsKernel(const std::string &domain, GuestPhysicalMemory &physical, Dtb::PhysicalRanges &ranges, WindowsKernel &os, std::string &error);
ProcessImageMatch inspectProcessImage(WindowsKernel &os, const WindowsProcessInfo &info, GuestProcess &process, std::uint64_t imageBase, std::string_view expectedName, std::string *diagnostic = nullptr);
}
