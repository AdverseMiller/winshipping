#pragma once

#include "platform/linux/memory/driver/DirectMemoryProtocol.h"

namespace Winshipping::Platform::Linux::DirectMemoryProtocol {

inline constexpr const char* DevicePath = "/dev/winshipping_mem";
inline constexpr unsigned MaximumBatchEntries = WSMEM_MAX_BATCH;
inline constexpr unsigned MaximumTransfer = WSMEM_MAX_TRANSFER;
using Span = wsmem_span;
using Batch = wsmem_batch;
inline constexpr unsigned long Bind = WSMEM_BIND;
inline constexpr unsigned long Read = WSMEM_READ;
inline constexpr unsigned long Write = WSMEM_WRITE;

}
