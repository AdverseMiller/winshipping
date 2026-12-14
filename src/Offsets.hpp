#pragma once

#if defined(WINSHIPPING_PS4)
#include "platform/ps4/Offsets.hpp"
#elif defined(WINSHIPPING_LINUX)
#include "platform/linux/Offsets.hpp"
#else
#include "platform/pc/Offsets.hpp"
#endif
