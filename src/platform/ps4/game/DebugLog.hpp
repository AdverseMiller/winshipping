#pragma once

#include <orbis/libkernel.h>

#include <cstdarg>
#include <cstdio>

namespace Winshipping::Ps4::Game {

inline void debugLogf(const char* format, ...) __attribute__((format(printf, 1, 2)));

inline void debugLogf(const char* format, ...) {
    char line[1024];
    std::va_list args;
    va_start(args, format);
    const int length = std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length < 0) return;
    if (static_cast<unsigned>(length) >= sizeof(line)) {
        line[sizeof(line) - 2] = '\n';
        line[sizeof(line) - 1] = '\0';
    }
    sceKernelDebugOutText(0, line);
}

}
