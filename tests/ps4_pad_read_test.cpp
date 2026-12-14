#include "platform/ps4/input/PadInput.hpp"
#include "platform/ps4/input/PadRead.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

namespace {

using namespace Winshipping::Ps4::Input;

struct Fixture {
    std::int32_t userResult{};
    std::int32_t user{0x10000000};
    std::int32_t foregroundResult{};
    std::int32_t foregroundUser{0x10000001};
    std::int32_t handle{9};
    std::int32_t readResult{};
    PadState state{PadButton::Options | PadButton::TouchPad | PadButton::Right | PadButton::Cross, true, 1234};
    int userCalls{};
    int foregroundCalls{};
    int handleCalls{};
    int readCalls{};
};

Fixture* active;

std::int32_t initialUser(std::int32_t* user) {
    ++active->userCalls;
    if (!active->userResult) *user = active->user;
    return active->userResult;
}

std::int32_t foregroundUser(std::int32_t* user) {
    ++active->foregroundCalls;
    if (!active->foregroundResult) *user = active->foregroundUser;
    return active->foregroundResult;
}

std::int32_t getHandle(std::int32_t user, std::uint32_t port, std::uint32_t index) {
    ++active->handleCalls;
    assert(user == active->user && port == StandardPadPort && index == 0);
    return active->handle;
}

std::int32_t readState(std::int32_t handle, PadState* state) {
    ++active->readCalls;
    assert(handle == active->handle);
    if (!active->readResult) *state = active->state;
    return active->readResult;
}

PadReadCallbacks callbacks() { return PadReadCallbacks{initialUser, getHandle, readState}; }

void testPreferredUser() {
    Fixture fixture;
    active = &fixture;
    std::int32_t selected{-1};
    assert(resolvePreferredPadUser(foregroundUser, initialUser, &selected) == 0 && selected == fixture.foregroundUser);
    assert(fixture.foregroundCalls == 1 && fixture.userCalls == 0);

    fixture = Fixture{};
    fixture.foregroundResult = -2;
    assert(resolvePreferredPadUser(foregroundUser, initialUser, &selected) == 0 && selected == fixture.user);
    assert(fixture.foregroundCalls == 1 && fixture.userCalls == 1);

    fixture = Fixture{};
    fixture.foregroundUser = SystemUser;
    assert(resolvePreferredPadUser(foregroundUser, initialUser, &selected) == 0 && selected == fixture.user);
    assert(fixture.foregroundCalls == 1 && fixture.userCalls == 1);

    fixture = Fixture{};
    fixture.foregroundResult = -2;
    fixture.userResult = -3;
    assert(resolvePreferredPadUser(foregroundUser, initialUser, &selected) != 0 && selected == -1);
    assert(fixture.foregroundCalls == 1 && fixture.userCalls == 1);

    fixture = Fixture{};
    assert(resolvePreferredPadUser(nullptr, initialUser, &selected) == 0 && selected == fixture.user);
    assert(fixture.foregroundCalls == 0 && fixture.userCalls == 1);
    assert(resolvePreferredPadUser(foregroundUser, initialUser, nullptr) != 0 && fixture.foregroundCalls == 0 && fixture.userCalls == 1);
    assert(resolvePreferredPadUser(nullptr, nullptr, &selected) != 0 && selected == -1);
}

void testCachedPadHandle() {
    Fixture fixture;
    active = &fixture;
    PadReadSession session;
    assert(session.read(callbacks()));
    assert(session.read(callbacks()));
    assert(fixture.userCalls == 2 && fixture.handleCalls == 1 && fixture.readCalls == 2);

    fixture.user = 0x10000002;
    fixture.handle = 10;
    const auto switched = session.read(callbacks());
    assert(switched && switched.user == fixture.user && switched.handle == fixture.handle);
    assert(fixture.handleCalls == 2 && fixture.readCalls == 3);

    fixture.readResult = -2;
    const auto failed = session.read(callbacks());
    assert(failed.error == PadReadError::ReadFailed && failed.user == fixture.user && failed.handle == fixture.handle);
    fixture.readResult = 0;
    assert(session.read(callbacks()));
    assert(fixture.handleCalls == 3 && fixture.readCalls == 5);

    fixture.state.connected = false;
    const auto disconnected = session.read(callbacks());
    assert(disconnected.error == PadReadError::Disconnected);
    fixture.state.connected = true;
    assert(session.read(callbacks()));
    assert(fixture.handleCalls == 4 && fixture.readCalls == 7);

    fixture.userResult = -1;
    const auto unavailable = session.read(callbacks());
    assert(unavailable.error == PadReadError::UserUnavailable);
    fixture.userResult = 0;
    assert(session.read(callbacks()));
    assert(fixture.handleCalls == 5 && fixture.readCalls == 8);

    session.reset();
    assert(session.read(callbacks()));
    assert(fixture.handleCalls == 6 && fixture.readCalls == 9);
}

}

int main() {
    namespace Key = Winshipping::Platform::Key;
    testPreferredUser();
    testCachedPadHandle();
    Fixture fixture;
    active = &fixture;
    const auto live = readPadOnce(callbacks());
    assert(live && live.user == fixture.user && live.handle == fixture.handle && live.state.timestamp == 1234 && live.state.buttons == fixture.state.buttons);
    assert(live.translated.isDown(Key::Menu) && live.translated.isDown(Key::Right) && live.translated.isDown(Key::Confirm) && !live.translated.pointerAvailable);
    assert(fixture.userCalls == 1 && fixture.handleCalls == 1 && fixture.readCalls == 1);

    const auto missing = readPadOnce(PadReadCallbacks{initialUser, nullptr, readState});
    assert(missing.error == PadReadError::MissingCallback && fixture.userCalls == 1);
    fixture = Fixture{};
    fixture.userResult = -1;
    const auto userError = readPadOnce(callbacks());
    assert(userError.error == PadReadError::UserUnavailable && fixture.userCalls == 1 && fixture.handleCalls == 0 && fixture.readCalls == 0);
    fixture = Fixture{};
    fixture.user = -1;
    const auto invalidUser = readPadOnce(callbacks());
    assert(invalidUser.error == PadReadError::UserUnavailable && fixture.handleCalls == 0);
    fixture = Fixture{};
    fixture.user = SystemUser;
    const auto systemUser = readPadOnce(callbacks());
    assert(systemUser.error == PadReadError::UserUnavailable && fixture.handleCalls == 0);
    fixture = Fixture{};
    fixture.handle = -7;
    const auto handleError = readPadOnce(callbacks());
    assert(handleError.error == PadReadError::HandleUnavailable && fixture.handleCalls == 1 && fixture.readCalls == 0);
    fixture = Fixture{};
    fixture.readResult = -2;
    const auto readError = readPadOnce(callbacks());
    assert(readError.error == PadReadError::ReadFailed && fixture.readCalls == 1 && !readError.translated.isDown(Key::Menu));
    fixture = Fixture{};
    fixture.state.connected = false;
    const auto disconnected = readPadOnce(callbacks());
    assert(disconnected.error == PadReadError::Disconnected && disconnected.state.buttons == fixture.state.buttons && !disconnected.translated.isDown(Key::Menu));
    std::cout << "PS4 pad read tests passed\n";
}
