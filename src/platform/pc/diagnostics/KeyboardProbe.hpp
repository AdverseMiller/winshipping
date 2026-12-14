#pragma once

#include <iosfwd>

class WindowsKernel;

namespace Winshipping::Diagnostics {

bool probeKeyboard(WindowsKernel& os, std::ostream& output);

}
