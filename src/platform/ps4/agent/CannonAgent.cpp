#include "platform/ps4/agent/CannonAgent.hpp"

#include "platform/ps4/Offsets.hpp"
#include "platform/ps4/agent/MacHook.hpp"
#include "platform/ps4/agent/LatestCallMailbox.hpp"
#include "platform/ps4/agent/ReflectedCallExecutor.hpp"
#include "platform/ps4/game/TargetGuard.hpp"
#include "platform/ps4/ipc/NativeLoopback.hpp"
#include "platform/ps4/memory/NativeKernelRead.hpp"
#include "platform/ps4/memory/NativeProcessMemory.hpp"

#include <orbis/libkernel.h>

#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Agent::AgentStats g_winshippingAgentStats{};

namespace Winshipping::Ps4::Agent {
namespace {

std::atomic<bool> running{};
std::atomic<std::int32_t> listener{-1};
std::atomic<std::int32_t> connection{-1};
std::atomic<std::uint32_t> inHook{};
std::atomic_flag dispatching = ATOMIC_FLAG_INIT;
std::atomic<bool> hookInstalled{};
std::atomic<int> invocationState{};
std::mutex invocationMutex;
std::mutex hookMutex;
ReflectedCall invocation{};
CallStatus invocationResult{CallStatus::Disconnected};
LatestCallMailbox latestCalls;
ProcessEvent eventOriginal{};
struct EventSlot { std::uint64_t* address{}; std::int32_t protection{}; };
std::array<EventSlot, 8> eventSlots{};
std::size_t eventSlotCount{};
OrbisPthread serverThread{};
OrbisPthread maintenanceThread{};

template <typename T> bool read(NativeProcessMemory& memory, std::uint64_t address, T& value) { return memory.read(address, MutableBytes{reinterpret_cast<std::uint8_t*>(&value), sizeof(value)}) == 0; }
std::uint64_t nowMicros() {
    const std::uint64_t frequency = sceKernelGetTscFrequency();
    if (frequency < 1000000 || frequency > 100000000000ULL) return sceKernelGetProcessTime();
    const std::uint64_t ticks = sceKernelReadTsc();
    return (ticks / frequency) * 1000000ULL + (ticks % frequency) * 1000000ULL / frequency;
}
void status(CallStatus value) { __atomic_store_n(&g_winshippingAgentStats.status, static_cast<std::int32_t>(value), __ATOMIC_RELEASE); }

void executePendingCall() {
    if (invocationState.load(std::memory_order_acquire) != 1 || !invocationMutex.try_lock()) return;
    if (invocationState.load(std::memory_order_relaxed) == 1) {
        NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
        const std::uint64_t started = nowMicros();
        invocationResult = executeReflectedCall(memory, invocation, reinterpret_cast<ProcessEvent>(invocation.imageBase + Offsets::ProcessEvent));
        __atomic_store_n(&g_winshippingAgentStats.lastCallMicroseconds, nowMicros() - started, __ATOMIC_RELEASE);
        __atomic_add_fetch(&g_winshippingAgentStats.calls, 1, __ATOMIC_RELAXED);
        if (invocationResult == CallStatus::Ok) __atomic_add_fetch(&g_winshippingAgentStats.executions, 1, __ATOMIC_RELAXED);
        invocationState.store(2, std::memory_order_release);
    }
    invocationMutex.unlock();
}

void executeLatestCall() {
    const auto due = latestCalls.takeDue(nowMicros());
    if (!due) return;
    NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
    for (std::uint32_t index = 0; index < due->batch.count; ++index) {
        ReflectedCall call = due->batch.calls[index];
        const std::uint64_t started = nowMicros();
        const CallStatus result = executeReflectedCall(memory, call, reinterpret_cast<ProcessEvent>(call.imageBase + Offsets::ProcessEvent));
        __atomic_store_n(&g_winshippingAgentStats.lastCallMicroseconds, nowMicros() - started, __ATOMIC_RELEASE);
        __atomic_add_fetch(&g_winshippingAgentStats.calls, 1, __ATOMIC_RELAXED);
        if (result == CallStatus::Ok) __atomic_add_fetch(&g_winshippingAgentStats.executions, 1, __ATOMIC_RELAXED);
        else { latestCalls.clearIfGeneration(due->generation); break; }
    }
}

void eventHook(void* object, void* function, void* arguments) {
    inHook.fetch_add(1);
    __atomic_add_fetch(&g_winshippingAgentStats.hookEntries, 1, __ATOMIC_RELAXED);
    eventOriginal(object, function, arguments);
    if ((invocationState.load(std::memory_order_acquire) == 1 || latestCalls.active()) && !dispatching.test_and_set()) {
        char threadName[64]{};
        if (scePthreadGetname(scePthreadSelf(), threadName) == 0 && std::memcmp(threadName, "GameThread", 10) == 0) {
            __atomic_add_fetch(&g_winshippingAgentStats.gameThreadDispatches, 1, __ATOMIC_RELAXED);
            if (invocationState.load(std::memory_order_acquire) == 1) executePendingCall();
            else executeLatestCall();
        }
        dispatching.clear();
    }
    inHook.fetch_sub(1);
}

bool verifyHookCode(std::uint64_t imageBase, NativeProcessMemory& memory) {
    if (eventOriginal) return true;
    const std::uint64_t original = imageBase + Offsets::AthenaControllerProcessEvent;
    constexpr std::array<std::uint8_t, 16> expectedCode{{0xf6, 0x86, 0xb1, 0x00, 0x00, 0x00, 0x04, 0x75, 0x07, 0x83, 0x7e, 0x68, 0x00, 0x75, 0x01, 0xc3}};
    std::array<std::uint8_t, expectedCode.size()> actualCode{};
    if (memory.read(original, MutableBytes{actualCode}) != 0 || actualCode != expectedCode) return false;
    constexpr std::array<std::uint8_t, 17> expectedBase{{0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xe4, 0xe0}};
    std::array<std::uint8_t, expectedBase.size()> actualBase{};
    if (memory.read(imageBase + Offsets::ProcessEvent, MutableBytes{actualBase}) != 0 || actualBase != expectedBase) return false;
    void* codeBegin{};
    void* codeEnd{};
    std::int32_t codeProtection{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(original), &codeBegin, &codeEnd, &codeProtection) != 0 || (codeProtection & (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) != (ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_EXEC)) return false;
    eventOriginal = reinterpret_cast<ProcessEvent>(original);
    return true;
}

bool installEventSlot(std::uint64_t imageBase, std::uint64_t object, NativeProcessMemory& memory) {
    if (!object) return false;
    std::uint64_t vtable{};
    std::uint64_t original{};
    if (!read(memory, object, vtable) || !vtable) return false;
    const std::uint64_t slotAddress = vtable + static_cast<std::uint64_t>(Offsets::ProcessEventIndex) * 8;
    for (std::size_t index = 0; index < eventSlotCount; ++index) {
        if (reinterpret_cast<std::uint64_t>(eventSlots[index].address) != slotAddress) continue;
        return read(memory, slotAddress, original) && original == reinterpret_cast<std::uint64_t>(&eventHook);
    }
    if (eventSlotCount == eventSlots.size() || !read(memory, slotAddress, original) || original != imageBase + Offsets::AthenaControllerProcessEvent || !verifyHookCode(imageBase, memory)) return false;
    void* mappedBegin{};
    void* mappedEnd{};
    std::int32_t protection{};
    if (sceKernelQueryMemoryProtection(reinterpret_cast<void*>(slotAddress), &mappedBegin, &mappedEnd, &protection) != 0 || !(protection & ORBIS_KERNEL_PROT_CPU_READ) || slotAddress + sizeof(std::uint64_t) > reinterpret_cast<std::uint64_t>(mappedEnd)) return false;
    const std::uint64_t page = slotAddress & ~0x3fffULL;
    if (sceKernelMprotect(reinterpret_cast<void*>(page), 0x4000, protection | ORBIS_KERNEL_PROT_CPU_WRITE) != 0) return false;
    auto* slot = reinterpret_cast<std::uint64_t*>(slotAddress);
    std::uint64_t expected = original;
    const bool installed = __atomic_compare_exchange_n(slot, &expected, reinterpret_cast<std::uint64_t>(&eventHook), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    const bool restoredProtection = sceKernelMprotect(reinterpret_cast<void*>(page), 0x4000, protection) == 0;
    if (installed) { eventSlots[eventSlotCount++] = EventSlot{slot, protection}; hookInstalled.store(true); }
    return installed && restoredProtection;
}

bool installHook(const ReflectedCall& request, NativeProcessMemory& memory) {
    const std::lock_guard<std::mutex> lock(hookMutex);
    if (!installEventSlot(request.imageBase, request.controller, memory)) return false;
    (void)installEventSlot(request.imageBase, request.pawn, memory);
    if (request.guardObject && request.guardObject != request.pawn) (void)installEventSlot(request.imageBase, request.guardObject, memory);
    return true;
}

bool receiveExact(std::int32_t socket, void* bytes, std::size_t size) {
    auto* cursor = static_cast<std::uint8_t*>(bytes);
    while (size && running.load()) {
        const std::int32_t count = Ipc::socketReadSome(&socket, cursor, size);
        if (count <= 0 || static_cast<std::size_t>(count) > size) return false;
        cursor += count;
        size -= static_cast<std::size_t>(count);
    }
    return size == 0;
}

bool sendExact(std::int32_t socket, const void* bytes, std::size_t size) {
    const auto* cursor = static_cast<const std::uint8_t*>(bytes);
    while (size && running.load()) {
        const std::int32_t count = Ipc::socketWriteSome(&socket, cursor, size);
        if (count <= 0 || static_cast<std::size_t>(count) > size) return false;
        cursor += count;
        size -= static_cast<std::size_t>(count);
    }
    return size == 0;
}

void* maintenanceWorker(void*) {
    while (running.load()) { tickMacHook(); sceKernelUsleep(250000); }
    return nullptr;
}

void* serveWorker(void*) {
    const std::int32_t opened = Ipc::listenOnLoopback(ControlPort);
    listener.store(opened);
    if (opened < 0) { status(CallStatus::Disconnected); return nullptr; }
    while (running.load()) {
        std::int32_t timeoutError{};
        __atomic_add_fetch(&g_winshippingAgentStats.acceptCalls, 1, __ATOMIC_RELAXED);
        const std::int32_t accepted = Ipc::acceptOnLoopback(opened, &timeoutError);
        if (accepted < 0) { __atomic_add_fetch(&g_winshippingAgentStats.acceptErrors, 1, __ATOMIC_RELAXED); continue; }
        __atomic_add_fetch(&g_winshippingAgentStats.acceptedSockets, 1, __ATOMIC_RELAXED);
        if (timeoutError) __atomic_add_fetch(&g_winshippingAgentStats.timeoutErrors, 1, __ATOMIC_RELAXED);
        connection.store(accepted);
        __atomic_store_n(&g_winshippingAgentStats.connected, 1, __ATOMIC_RELEASE);
        std::uint64_t sequence{};
        NativeProcessMemory memory{sceKernelQueryMemoryProtection, ORBIS_KERNEL_PROT_CPU_READ, readCurrentProcessSafely};
        while (running.load()) {
            Command command{};
            if (!receiveExact(accepted, &command, sizeof(command))) break;
            __atomic_add_fetch(&g_winshippingAgentStats.commandsReceived, 1, __ATOMIC_RELAXED);
            if (!validCommand(command, sequence)) { __atomic_add_fetch(&g_winshippingAgentStats.rejected, 1, __ATOMIC_RELAXED); break; }
            sequence = command.sequence;
            Reply reply{};
            reply.call = command.call;
            reply.sequence = command.sequence;
            if (command.call == CallId::InvokeReflected || command.call == CallId::PublishLatest) {
                ReflectedCall request{};
                if (!receiveExact(accepted, &request, sizeof(request))) break;
                if (!validReflectedCall(request)) reply.status = CallStatus::Invalid;
                else {
                    std::string error;
                    const auto executable = Game::titleExecutable(error);
                    if (!executable || executable->imageBase != request.imageBase || !installHook(request, memory)) reply.status = CallStatus::WrongBuild;
                    else if (command.call == CallId::PublishLatest) { latestCalls.publish(request, nowMicros()); reply.status = CallStatus::Ok; }
                    else {
                        {
                            const std::lock_guard<std::mutex> lock(invocationMutex);
                            invocation = request;
                            invocationResult = CallStatus::WaitingForGameThread;
                            invocationState.store(1, std::memory_order_release);
                        }
                        const std::uint64_t deadline = nowMicros() + 250000;
                        while (running.load() && invocationState.load(std::memory_order_acquire) == 1 && nowMicros() < deadline) sceKernelUsleep(1000);
                        const std::lock_guard<std::mutex> lock(invocationMutex);
                        reply.status = invocationState.load(std::memory_order_relaxed) == 2 ? invocationResult : CallStatus::WaitingForGameThread;
                        if (reply.status == CallStatus::WaitingForGameThread) __atomic_add_fetch(&g_winshippingAgentStats.gameThreadTimeouts, 1, __ATOMIC_RELAXED);
                        request = invocation;
                        invocationState.store(0, std::memory_order_release);
                    }
                }
                if (!sendExact(accepted, &reply, sizeof(reply))) break;
                if (command.call == CallId::InvokeReflected && !sendExact(accepted, &request, sizeof(request))) break;
                continue;
            }
            if (command.call == CallId::PublishLatestBatch || command.call == CallId::PublishOnceBatch) {
                ReflectedBatch batch{};
                if (!receiveExact(accepted, &batch, sizeof(batch))) break;
                if (!validReflectedBatch(batch)) reply.status = CallStatus::Invalid;
                else {
                    std::string error;
                    const auto executable = Game::titleExecutable(error);
                    if (!executable || executable->imageBase != batch.calls[0].imageBase || !installHook(batch.calls[0], memory)) reply.status = CallStatus::WrongBuild;
                    else {
                        if (command.call == CallId::PublishOnceBatch) latestCalls.publishOnce(batch, nowMicros()); else latestCalls.publish(batch, nowMicros());
                        reply.status = CallStatus::Ok;
                    }
                }
                if (!sendExact(accepted, &reply, sizeof(reply))) break;
                continue;
            }
            if (command.call == CallId::ClearLatest) {
                latestCalls.clear();
                reply.status = CallStatus::Ok;
                if (!sendExact(accepted, &reply, sizeof(reply))) break;
                continue;
            }
            if (command.call == CallId::MacStatus) {
                reply.status = command.imageBase || command.world || command.argument ? CallStatus::Invalid : CallStatus::Ok;
                if (!sendExact(accepted, &reply, sizeof(reply))) break;
                if (reply.status == CallStatus::Ok) {
                    const MacStatus mac = macHookStatus();
                    if (!sendExact(accepted, &mac, sizeof(mac))) break;
                }
                continue;
            }
            reply.status = command.call == CallId::Ping || command.call == CallId::Status ? CallStatus::Ok : CallStatus::Unsupported;
            reply.executions = __atomic_load_n(&g_winshippingAgentStats.executions, __ATOMIC_ACQUIRE);
            reply.lastMicroseconds = __atomic_load_n(&g_winshippingAgentStats.lastCallMicroseconds, __ATOMIC_ACQUIRE);
            if (!sendExact(accepted, &reply, sizeof(reply))) break;
        }
        const std::int32_t old = connection.exchange(-1);
        if (old >= 0) Ipc::closeSocket(old);
        latestCalls.clear();
        invocationState.store(0, std::memory_order_release);
        status(CallStatus::Disconnected);
        __atomic_store_n(&g_winshippingAgentStats.connected, 0, __ATOMIC_RELEASE);
    }
    const std::int32_t old = listener.exchange(-1);
    if (old >= 0) Ipc::closeSocket(old);
    return nullptr;
}

}

int startAgent() {
    if (!macHookTitleAllowed()) { status(CallStatus::WrongBuild); return agentStartFailureResult(-3, macHookCanUnload()); }
    if (running.exchange(true)) return 0;
    startMacHook();
    if (scePthreadCreate(&serverThread, nullptr, serveWorker, nullptr, "winship_agent_ipc") != 0) { running.store(false); return agentStartFailureResult(-1, macHookCanUnload()); }
    if (scePthreadCreate(&maintenanceThread, nullptr, maintenanceWorker, nullptr, "winship_agent_maint") != 0) {
        running.store(false);
        const std::int32_t old = listener.exchange(-1);
        if (old >= 0) Ipc::closeSocket(old);
        (void)scePthreadJoin(serverThread, nullptr);
        return agentStartFailureResult(-2, macHookCanUnload());
    }
    if (!macHookEbootActive()) (void)installEbootMacHookSynchronously(MacInstallOrigin::PluginLoad);
    return 0;
}

int stopAgent() {
    if (!macHookCanUnload()) return -10;
    if (!running.exchange(false)) return 0;
    latestCalls.clear();
    const std::int32_t client = connection.exchange(-1);
    if (client >= 0) Ipc::closeSocket(client);
    const std::int32_t server = listener.exchange(-1);
    if (server >= 0) Ipc::closeSocket(server);
    (void)scePthreadJoin(serverThread, nullptr);
    (void)scePthreadJoin(maintenanceThread, nullptr);
    if (stopMacHook() != 0) return -10;
    if (hookInstalled.exchange(false)) {
        for (std::size_t index = eventSlotCount; index > 0; --index) {
            const EventSlot& slot = eventSlots[index - 1];
            const std::uint64_t page = reinterpret_cast<std::uint64_t>(slot.address) & ~0x3fffULL;
            if (sceKernelMprotect(reinterpret_cast<void*>(page), 0x4000, slot.protection | ORBIS_KERNEL_PROT_CPU_WRITE) != 0) return -3;
            std::uint64_t expected = reinterpret_cast<std::uint64_t>(&eventHook);
            const bool restored = __atomic_compare_exchange_n(slot.address, &expected, reinterpret_cast<std::uint64_t>(eventOriginal), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
            const bool protectedAgain = sceKernelMprotect(reinterpret_cast<void*>(page), 0x4000, slot.protection) == 0;
            if (!restored || !protectedAgain) return -4;
        }
        for (unsigned wait = 0; wait < 1000 && inHook.load(); ++wait) sceKernelUsleep(1000);
        if (inHook.load()) return -5;
        eventSlotCount = 0;
        eventOriginal = nullptr;
    }
    return 0;
}

}
