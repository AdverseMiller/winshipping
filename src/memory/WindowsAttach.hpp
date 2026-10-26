#pragma once

#include "memory/Dtb.hpp"
#include "memory/NativeMemory.hpp"

#include <string>
#include <string_view>

namespace Winshipping {
bool attachWindowsKernel(const std::string &domain, GuestPhysicalMemory &physical, Dtb::PhysicalRanges &ranges, WindowsKernel &os, std::string &error);
bool matchesProcessImage(WindowsKernel &os, const WindowsProcessInfo &info, GuestProcess &process, std::uint64_t imageBase, std::string_view expectedName);
}
