#include "platform/linux/call/ReflectedCallClient.hpp"

#include "platform/linux/call/CallProtocol.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>

namespace Winshipping::Linux::Call {

ReflectedCallClient::ReflectedCallClient(TaskContext context, int device) : context_(std::move(context)), device_(device) {}

ReflectedCallClient::ReflectedCallClient(ReflectedCallClient&& other) noexcept : context_(std::move(other.context_)), device_(other.device_) {
    other.device_ = -1;
}

ReflectedCallClient& ReflectedCallClient::operator=(ReflectedCallClient&& other) noexcept {
    if (this == &other) return *this;
    if (device_ >= 0) close(device_);
    context_ = std::move(other.context_);
    device_ = other.device_;
    other.device_ = -1;
    return *this;
}

ReflectedCallClient::~ReflectedCallClient() {
    if (device_ >= 0) close(device_);
}

std::optional<ReflectedCallClient> ReflectedCallClient::attach(pid_t pid, std::string& error) {
    TaskContext context{};
    if (!readTaskContext(pid, context, error)) return std::nullopt;
    const int device = open("/dev/winshipping_call_bp_probe", O_RDWR | O_CLOEXEC);
    if (device < 0) { error = std::string("open call device: ") + std::strerror(errno); return std::nullopt; }
    return ReflectedCallClient(std::move(context), device);
}

bool ReflectedCallClient::invoke(ProcessMemory& memory, const ReflectedCallRequest& request, ReflectedCallResult& result, std::string& error) {
    using Clock = std::chrono::steady_clock;
    error.clear();
    result = {};
    if (device_ < 0) { error = "call device is closed"; return false; }
    const auto contextStart = Clock::now();
    if (!sameTaskIdentity(context_, error)) return false;
    result.contextNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - contextStart).count();
    CallPlan plan{};
    const auto preflightStart = Clock::now();
    if (!preflightReflectedCall(memory, context_, request, plan, error)) {
        std::string refreshError;
        if (!refreshTaskMappings(context_, refreshError)) { error += "; mapping refresh failed: " + refreshError; return false; }
        bool validated{};
        for (unsigned attempt = 0; attempt < 3; ++attempt) {
            if (preflightReflectedCall(memory, context_, request, plan, error)) { validated = true; break; }
        }
        if (!validated) return false;
    }
    result.preflightNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - preflightStart).count();
    result.plan = plan;
    ws_call_request command{};
    command.abi_version = WSCALL_ABI_VERSION;
    command.abi_size = sizeof(command);
    command.tid = plan.tid;
    command.parameter_size = static_cast<std::uint32_t>(request.parameters.size());
    command.entry = plan.processEvent;
    command.object = request.object;
    command.function = request.function;
    command.safe_rip_start = plan.tick;
    command.safe_rip_end = plan.tickEnd;
    command.expected_manager = plan.timerManager;
    command.expected_world_slot = plan.worldSlot;
    command.expected_world = plan.world;
    command.expected_controller_slot = plan.controllerSlot;
    command.expected_controller = plan.controller;
    command.expected_object_slot = request.expectedObjectSlot;
    command.expected_object_outer = plan.objectOuter;
    command.expected_object_name = plan.objectName;
    command.expected_object_class = plan.objectClass;
    command.expected_object_vtable = plan.objectVtable;
    command.expected_function_outer = request.functionOwner;
    command.expected_function_class = plan.functionClass;
    command.expected_function_native_thunk = plan.functionNativeThunk;
    command.expected_function_name_token = plan.functionNameToken;
    command.expected_function_encoded_parms_size = plan.encodedParameterSpan;
    command.spin = plan.spin;
    command.expected_stack_low = plan.stackLow;
    command.expected_stack_high = plan.stackHigh;
    command.timeout_ms = request.timeoutMs;
    command.flags = WSCALL_ENTRY_BP | WSCALL_RETURN_BP;
    if (!request.parameters.empty()) std::memcpy(command.parameters, request.parameters.data(), request.parameters.size());
    const auto ioctlStart = Clock::now();
    const int ioctlStatus = ioctl(device_, WSCALL_RUN, &command);
    const int ioctlError = errno;
    result.ioctlWallNs = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - ioctlStart).count();
    if (ioctlStatus != 0) {
        error = std::string("call ioctl: ") + std::strerror(ioctlError);
        if (ioctlError == ETIMEDOUT) {
            CallDeviceSnapshot snapshot{};
            std::string statusError;
            if (readCallDeviceStatus(snapshot, statusError)) { result.recoveryStatus = snapshot; error += std::string("; current stage=") + callStageName(snapshot.stage); } else error += "; status query failed: " + statusError;
        }
        return false;
    }
    if (command.abi_version != WSCALL_ABI_VERSION || command.abi_size != sizeof(command)) { error = "call driver ABI mismatch"; return false; }
    result.driverStatus = command.status;
    result.stage = command.stage;
    result.armedNs = command.armed_ns;
    result.entryHitNs = command.entry_hit_ns;
    result.injectedNs = command.injected_ns;
    result.completedNs = command.completed_ns;
    if (command.stage != WS_CALL_DONE || command.status || command.entry_disable_status || command.return_disable_status) {
        error = std::string("call did not complete successfully; stage=") + callStageName(command.stage) + " status=" + std::to_string(command.status) + " entry_disable=" + std::to_string(command.entry_disable_status) + " return_disable=" + std::to_string(command.return_disable_status);
        if (command.stage == WS_CALL_STALLED || command.status == -ETIMEDOUT) {
            CallDeviceSnapshot snapshot{};
            std::string statusError;
            if (readCallDeviceStatus(snapshot, statusError)) {
                result.recoveryStatus = snapshot;
                if (snapshot.stage == WS_CALL_STALLED) error = "call restore stalled; inspect status and use retry";
                else error += std::string("; current stage=") + callStageName(snapshot.stage);
            } else error += "; status query failed: " + statusError;
        }
        return false;
    }
    result.parameters.assign(command.parameters, command.parameters + request.parameters.size());
    return true;
}

}
