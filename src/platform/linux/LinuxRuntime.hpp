#pragma once

#include <sys/types.h>

#include <string>

namespace Winshipping::Linux {

struct RuntimeOptions {
    pid_t pid{};
    unsigned long window{};
    std::string processName{"FortniteClient-Win64-Shipping.exe"};
    std::string windowTitle{"Fortnite"};
    bool overlayOnly{};
    bool debug{};
};

int run(const RuntimeOptions& options);

}
