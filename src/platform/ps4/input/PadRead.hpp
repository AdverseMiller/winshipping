#pragma once

#include "platform/InputState.hpp"

#include <cstdint>

namespace Winshipping::Ps4::Input {

inline constexpr std::uint32_t StandardPadPort = 0;
inline constexpr std::int32_t SystemUser = 0xFF;

struct PadState {
    std::uint32_t buttons{};
    bool connected{};
    std::uint64_t timestamp{};
};

struct PadReadCallbacks {
    std::int32_t (*selectUser)(std::int32_t*){};
    std::int32_t (*getHandle)(std::int32_t, std::uint32_t, std::uint32_t){};
    std::int32_t (*readState)(std::int32_t, PadState*){};
};

enum class PadReadError {
    None,
    MissingCallback,
    UserUnavailable,
    HandleUnavailable,
    ReadFailed,
    Disconnected
};

struct PadReadResult {
    PadReadError error{PadReadError::MissingCallback};
    std::int32_t user{-1};
    std::int32_t handle{-1};
    PadState state{};
    Platform::InputState translated{};

    explicit operator bool() const { return error == PadReadError::None; }
};

class PadReadSession {
    public:
        PadReadResult read(const PadReadCallbacks& callbacks);
        void reset();

    private:
        std::int32_t user_{-1};
        std::int32_t handle_{-1};
};

PadReadResult readPadOnce(const PadReadCallbacks& callbacks);
std::int32_t resolvePreferredPadUser(std::int32_t (*foregroundUser)(std::int32_t*), std::int32_t (*initialUser)(std::int32_t*), std::int32_t* output);

}
