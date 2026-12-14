#pragma once

#include "platform/ps4/display/ingame/NativePassiveImportFailure.hpp"
#include "platform/ps4/display/ingame/PassiveImportInspection.hpp"

#include <orbis/GnmDriver.h>
#include <orbis/VideoOut.h>

namespace Winshipping::Ps4::Ingame {

struct NativePassiveImportDiagnostic {
    PassiveImportFailure inspection{PassiveImportFailure::None};
    NativePassiveImportFailure native{NativePassiveImportFailure::None};
};

// The OpenOrbis declarations fix the callback ABI at each import boundary.
// These entry points only read module, mapping, thunk, and slot state.
bool inspectNativePassiveImport(PassiveImport which, std::uint64_t callbackAddress, PassiveImportSnapshot& output, NativePassiveImportDiagnostic* diagnostic = nullptr);
bool inspectNativeGnmSubmitAndFlipImport(decltype(&sceGnmSubmitAndFlipCommandBuffers) callback, PassiveImportSnapshot& output);
bool inspectNativeVideoOutRegisterImport(decltype(&sceVideoOutRegisterBuffers) callback, PassiveImportSnapshot& output);
bool inspectNativeVideoOutUnregisterImport(decltype(&sceVideoOutUnregisterBuffers) callback, PassiveImportSnapshot& output);
bool inspectNativeVideoOutCloseImport(decltype(&sceVideoOutClose) callback, PassiveImportSnapshot& output);
bool inspectNativeVideoOutRegisterImport(decltype(&sceVideoOutRegisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic);
bool inspectNativeVideoOutUnregisterImport(decltype(&sceVideoOutUnregisterBuffers) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic);
bool inspectNativeVideoOutCloseImport(decltype(&sceVideoOutClose) callback, PassiveImportSnapshot& output, NativePassiveImportDiagnostic& diagnostic);

}
