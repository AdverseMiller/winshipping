#pragma once

#include "platform/ps4/display/ingame/NativePassiveImportInspection.hpp"
#include "platform/ps4/display/ingame/PassiveGnmObserver.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

// Prepares one process-lifetime callback by checking the current eboot import.
// This only records the real library entry; it does not install a hook or change RELRO.
bool prepareNativePassiveGnmCallback(PassiveImportSnapshot& output);
bool requestNativePassiveGnmCapture();
bool takeNativePassiveGnmCapture(PassiveGnmObservation& output);

}

extern "C" std::int32_t winshipping_ps4_passive_gnm_submit(std::uint32_t count, void* direct[], std::uint32_t* directBytes, void* compute[], std::uint32_t* computeBytes, std::uint32_t handle, std::uint32_t index, std::uint32_t flipMode, std::uint64_t flipArg);
