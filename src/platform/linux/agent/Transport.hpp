#pragma once

#include <sys/types.h>

#include <cstddef>

namespace Winshipping::Linux::Agent {

int listen(pid_t pid);
int connect(pid_t pid);
bool readExact(int socket, void* bytes, std::size_t size);
bool writeExact(int socket, const void* bytes, std::size_t size);

}
