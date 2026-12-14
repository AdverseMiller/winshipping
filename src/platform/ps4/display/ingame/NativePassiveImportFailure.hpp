#pragma once

#include <cstdint>

namespace Winshipping::Ps4::Ingame {

enum class NativePassiveImportFailure : std::uint8_t { None, ExecutableGuardRejected, InvalidModuleRequest, ModuleListRejected, ModuleListTooLarge, RequiredModuleInvalid, RequiredSegmentInvalid, ProtectedReadRejected, QueryRejected, QueryInvalid, AddressTargetInvalid, AddressModuleInfoRejected, AddressModuleInvalid, AddressMetadataMismatch, AddressFingerprintMissing };

}
