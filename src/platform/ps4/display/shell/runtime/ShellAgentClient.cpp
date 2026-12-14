#include "platform/ps4/display/shell/runtime/ShellAgentClient.h"

#include "platform/ps4/agent/CommandWire.hpp"
#include "platform/ps4/display/shell/runtime/WallClock.hpp"
#include "platform/ps4/ipc/NativeLoopback.hpp"

#include <orbis/libkernel.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>

extern "C" __attribute__((visibility("default"))) ShellAgentStats g_shellAgentStats{0x57534147454e5431ULL, 0, 0, 0, 0, static_cast<std::int32_t>(Winshipping::Ps4::Agent::CallStatus::Disconnected), 0};

namespace {

using Winshipping::Ps4::Agent::CallId;
using Winshipping::Ps4::Agent::CallStatus;
using Winshipping::Ps4::Agent::Command;
using Winshipping::Ps4::Agent::MacStatus;
using Winshipping::Ps4::Agent::MacHookState;
using Winshipping::Ps4::Agent::Reply;
using namespace Winshipping::Ps4::Ipc;

std::atomic<bool> running{false};
std::atomic<bool> legacyDisabledConfirmed{false};
std::atomic<std::int32_t> socket{-1};
std::atomic<std::int32_t> observedGamePid{-1};
std::mutex reflectedMutex;
std::mutex macStatusMutex;
MacStatus observedMacStatus{};
Winshipping::Ps4::Agent::ReflectedCall reflectedRequest{};
Winshipping::Ps4::Agent::ReflectedCall reflectedResult{};
Winshipping::Ps4::Agent::ReflectedBatch latestRequest{};
CallStatus reflectedStatus{CallStatus::Disconnected};
bool reflectedQueued{};
bool reflectedReady{};
bool reflectedBusy{};
bool latestQueued{};
bool latestOnceQueued{};
bool latestClearQueued{};
std::uint64_t reflectedGeneration{};
OrbisPthread thread{};

bool sendExact(std::int32_t connection, const void* bytes, std::size_t length) {
    const auto* cursor = static_cast<const std::uint8_t*>(bytes);
    while (length) {
        const std::int32_t sent = socketWriteSome(&connection, cursor, length);
        if (sent <= 0 || static_cast<std::size_t>(sent) > length) return false;
        cursor += sent;
        length -= static_cast<std::size_t>(sent);
    }
    return true;
}

bool receiveExact(std::int32_t connection, void* bytes, std::size_t length) {
    auto* cursor = static_cast<std::uint8_t*>(bytes);
    while (length) {
        const std::int32_t received = socketReadSome(&connection, cursor, length);
        if (received <= 0 || static_cast<std::size_t>(received) > length) return false;
        cursor += received;
        length -= static_cast<std::size_t>(received);
    }
    return true;
}

void disconnect() {
    legacyDisabledConfirmed.store(false);
    const std::int32_t old = socket.exchange(-1);
    if (old >= 0) { shutdownSocket(old); closeSocket(old); }
    __atomic_store_n(&g_shellAgentStats.connected, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_shellAgentStats.status, static_cast<std::int32_t>(CallStatus::Disconnected), __ATOMIC_RELEASE);
    {
        const std::lock_guard<std::mutex> lock(macStatusMutex);
        observedMacStatus = {};
    }
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    if (reflectedBusy && !reflectedReady) { reflectedStatus = CallStatus::Disconnected; reflectedReady = true; }
    reflectedQueued = false;
    latestQueued = false;
    latestOnceQueued = false;
    latestClearQueued = false;
}

bool exchange(std::int32_t connection, CallId call, std::uint64_t argument, std::uint64_t& sequence, Reply& reply) {
    Command command{};
    command.call = call;
    command.sequence = ++sequence;
    command.argument = argument;
    const auto started = std::chrono::steady_clock::now();
    if (!sendExact(connection, &command, sizeof(command)) || !receiveExact(connection, &reply, sizeof(reply)) || !Winshipping::Ps4::Agent::validReply(command, reply)) {
        __atomic_add_fetch(&g_shellAgentStats.failures, 1, __ATOMIC_RELAXED);
        disconnect();
        return false;
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count();
    __atomic_store_n(&g_shellAgentStats.lastRoundTripMicroseconds, static_cast<std::uint64_t>(elapsed), __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_shellAgentStats.roundTrips, 1, __ATOMIC_RELAXED);
    return true;
}

bool pollMacStatus(std::int32_t connection, std::uint64_t& sequence) {
    Reply reply{};
    if (!exchange(connection, CallId::MacStatus, 0, sequence, reply)) return false;
    MacStatus status{};
    if (reply.status == CallStatus::Ok) {
        if (!receiveExact(connection, &status, sizeof(status)) || status.abiVersion != 2 || status.state > MacHookState::Failed || (status.installedMask & ~3U) || status.realValid > 1 || status.replacementValid > 1 || status.observed > 1) {
            __atomic_add_fetch(&g_shellAgentStats.failures, 1, __ATOMIC_RELAXED);
            disconnect();
            return false;
        }
    }
    if (socket.load() != connection) return false;
    const std::lock_guard<std::mutex> lock(macStatusMutex);
    observedMacStatus = status;
    return true;
}

void* worker(void*) {
    std::uint64_t sequence{};
    auto nextPing = std::chrono::steady_clock::time_point{};
    auto nextMacStatus = std::chrono::steady_clock::time_point{};
    while (running.load()) {
        std::int32_t connection = socket.load();
        if (connection < 0) {
            connection = connectToLoopback(Winshipping::Ps4::Agent::ControlPort);
            if (connection < 0) { sceKernelUsleep(500000); continue; }
            socket.store(connection);
            legacyDisabledConfirmed.store(true);
            __atomic_store_n(&g_shellAgentStats.connected, 1, __ATOMIC_RELEASE);
            __atomic_store_n(&g_shellAgentStats.status, static_cast<std::int32_t>(CallStatus::Ok), __ATOMIC_RELEASE);
            sequence = 0;
            nextPing = {};
            nextMacStatus = {};
        }
        Winshipping::Ps4::Agent::ReflectedCall request{};
        bool haveRequest{};
        std::uint64_t requestGeneration{};
        {
            const std::lock_guard<std::mutex> lock(reflectedMutex);
            if (reflectedQueued) { request = reflectedRequest; requestGeneration = reflectedGeneration; reflectedQueued = false; haveRequest = true; }
        }
        if (haveRequest) {
            Command command{};
            command.call = CallId::InvokeReflected;
            command.sequence = ++sequence;
            Reply reflectedReply{};
            Winshipping::Ps4::Agent::ReflectedCall output{};
            const auto started = std::chrono::steady_clock::now();
            const bool received = sendExact(connection, &command, sizeof(command)) && sendExact(connection, &request, sizeof(request)) && receiveExact(connection, &reflectedReply, sizeof(reflectedReply)) && receiveExact(connection, &output, sizeof(output)) && Winshipping::Ps4::Agent::validReply(command, reflectedReply);
            if (!received) { disconnect(); continue; }
            __atomic_store_n(&g_shellAgentStats.lastRoundTripMicroseconds, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - started).count()), __ATOMIC_RELEASE);
            __atomic_add_fetch(&g_shellAgentStats.roundTrips, 1, __ATOMIC_RELAXED);
            {
                const std::lock_guard<std::mutex> lock(reflectedMutex);
                if (requestGeneration == reflectedGeneration) { reflectedResult = output; reflectedStatus = reflectedReply.status; reflectedReady = true; }
            }
        }
        Winshipping::Ps4::Agent::ReflectedBatch latest{};
        bool clearLatest{};
        bool publishLatest{};
        bool publishOnce{};
        {
            const std::lock_guard<std::mutex> lock(reflectedMutex);
            if (latestClearQueued) { latestClearQueued = false; clearLatest = true; }
            else if (latestQueued) { latest = latestRequest; publishOnce = latestOnceQueued; latestQueued = false; latestOnceQueued = false; publishLatest = true; }
        }
        if (clearLatest) {
            Reply reply{};
            if (!exchange(connection, CallId::ClearLatest, 0, sequence, reply) || reply.status != CallStatus::Ok) { disconnect(); continue; }
        } else if (publishLatest) {
            Command command{};
            command.call = publishOnce ? CallId::PublishOnceBatch : Winshipping::Ps4::Agent::WireVersion >= 7 ? CallId::PublishLatestBatch : CallId::PublishLatest;
            command.sequence = ++sequence;
            Reply reply{};
            const auto started = Winshipping::Ps4::Shell::wallClockNow();
            const bool sent = sendExact(connection, &command, sizeof(command)) && (Winshipping::Ps4::Agent::WireVersion >= 7 ? sendExact(connection, &latest, sizeof(latest)) : sendExact(connection, &latest.calls[0], sizeof(latest.calls[0])));
            if (!sent || !receiveExact(connection, &reply, sizeof(reply)) || !Winshipping::Ps4::Agent::validReply(command, reply)) { disconnect(); continue; }
            __atomic_store_n(&g_shellAgentStats.lastRoundTripMicroseconds, static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(Winshipping::Ps4::Shell::wallClockNow() - started).count()), __ATOMIC_RELEASE);
            __atomic_add_fetch(&g_shellAgentStats.roundTrips, 1, __ATOMIC_RELAXED);
            if (reply.status != CallStatus::Ok) __atomic_store_n(&g_shellAgentStats.status, static_cast<std::int32_t>(reply.status), __ATOMIC_RELEASE);
        }
        const auto now = Winshipping::Ps4::Shell::wallClockNow();
        if (now >= nextPing) {
            Reply reply{};
            if (!exchange(connection, CallId::Ping, 0, sequence, reply) || reply.status != CallStatus::Ok) { disconnect(); continue; }
            __atomic_store_n(&g_shellAgentStats.executions, reply.executions, __ATOMIC_RELEASE);
            nextPing = now + std::chrono::milliseconds(100);
        }
        if (now >= nextMacStatus) {
            if (!pollMacStatus(connection, sequence)) continue;
            nextMacStatus = now + std::chrono::seconds(1);
        }
        sceKernelUsleep(1000);
    }
    disconnect();
    return nullptr;
}

}

extern "C" int shell_agent_start(void) {
    if (running.exchange(true)) return 0;
    if (scePthreadCreate(&thread, nullptr, worker, nullptr, "winship_agent_client") == 0) return 0;
    running.store(false);
    return -1;
}

extern "C" void shell_agent_stop(void) {
    if (!running.exchange(false)) return;
    disconnect();
    (void)scePthreadJoin(thread, nullptr);
}

extern "C" void shell_agent_game_pid_changed(int pid) {
    if (pid < 0) pid = 0;
    if (observedGamePid.exchange(pid) == pid) return;
    const std::int32_t active = socket.load();
    if (active >= 0) shutdownSocket(active);
}

extern "C" int shell_agent_legacy_teleport_disabled(void) { return g_shellAgentStats.connected && legacyDisabledConfirmed.load() ? 1 : 0; }
extern "C" int shell_agent_get_mac_status(ShellMacStatus* status) {
    if (!status) return -1;
    static_assert(sizeof(ShellMacStatus) == sizeof(MacStatus));
    static_assert(offsetof(ShellMacStatus, calls) == offsetof(MacStatus, calls));
    static_assert(offsetof(ShellMacStatus, eosReplacements) == offsetof(MacStatus, eosReplacements));
    const std::lock_guard<std::mutex> lock(macStatusMutex);
    std::memcpy(status, &observedMacStatus, sizeof(*status));
    return 0;
}
extern "C" int shell_agent_submit_reflected(const void* request, size_t length) {
    if (!request || length != sizeof(Winshipping::Ps4::Agent::ReflectedCall)) return -1;
    Winshipping::Ps4::Agent::ReflectedCall value{};
    std::memcpy(&value, request, sizeof(value));
    if (!Winshipping::Ps4::Agent::validReflectedCall(value)) return -1;
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    if (reflectedBusy) return 0;
    reflectedRequest = value;
    ++reflectedGeneration;
    reflectedQueued = true;
    reflectedBusy = true;
    return 1;
}

extern "C" int shell_agent_take_reflected_result(void* result, size_t length, int* status) {
    if (!result || length != sizeof(Winshipping::Ps4::Agent::ReflectedCall) || !status) return -1;
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    if (!reflectedReady) return 0;
    std::memcpy(result, &reflectedResult, sizeof(reflectedResult));
    *status = static_cast<int>(reflectedStatus);
    reflectedReady = false;
    reflectedBusy = false;
    return 1;
}

extern "C" void shell_agent_cancel_reflected(void) {
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    ++reflectedGeneration;
    reflectedQueued = false;
    reflectedReady = false;
    reflectedBusy = false;
}

extern "C" int shell_agent_publish_latest(const void* request, size_t length) {
    if (!request || length != sizeof(Winshipping::Ps4::Agent::ReflectedCall)) return -1;
    Winshipping::Ps4::Agent::ReflectedBatch batch{};
    batch.count = 1;
    std::memcpy(&batch.calls[0], request, length);
    return shell_agent_publish_latest_batch(&batch, sizeof(batch));
}

extern "C" int shell_agent_publish_latest_batch(const void* request, size_t length) {
    if (!request || length != sizeof(Winshipping::Ps4::Agent::ReflectedBatch)) return -1;
    Winshipping::Ps4::Agent::ReflectedBatch value{};
    std::memcpy(&value, request, sizeof(value));
    if (!Winshipping::Ps4::Agent::validReflectedBatch(value) || (Winshipping::Ps4::Agent::WireVersion < 7 && value.count != 1)) return -1;
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    latestRequest = value;
    latestQueued = true;
    latestOnceQueued = false;
    return 1;
}

extern "C" int shell_agent_publish_once_batch(const void* request, size_t length) {
    if (Winshipping::Ps4::Agent::WireVersion < 8 || !request || length != sizeof(Winshipping::Ps4::Agent::ReflectedBatch)) return -1;
    Winshipping::Ps4::Agent::ReflectedBatch value{};
    std::memcpy(&value, request, sizeof(value));
    if (!Winshipping::Ps4::Agent::validReflectedBatch(value)) return -1;
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    latestRequest = value;
    latestQueued = true;
    latestOnceQueued = true;
    return 1;
}

extern "C" void shell_agent_clear_latest(void) {
    const std::lock_guard<std::mutex> lock(reflectedMutex);
    latestQueued = false;
    latestOnceQueued = false;
    latestClearQueued = true;
}
