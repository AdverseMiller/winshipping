#include "platform/linux/call/CallPreflight.hpp"

#include "names/UnrealNamePool.hpp"
#include "platform/linux/Offsets.hpp"

#include <array>
#include <cstring>
#include <unordered_set>

namespace Winshipping::Linux::Call {
namespace {

bool pointer(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL && (value & 7) == 0; }
bool address(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL; }

template <typename T> bool read(ProcessMemory& memory, std::uint64_t location, T& value) { return address(location) && memory.read(location, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) == 0; }

bool mapped(const TaskContext& context, std::uint64_t address, std::uint64_t size, bool readable, bool writable, bool executable) {
    if (!address || !size || address + size < address) return false;
    for (const Mapping& mapping : context.mappings) {
        if (mapping.start <= address && mapping.end >= address + size && mapping.readable == readable && mapping.writable == writable && mapping.executable == executable) return true;
    }
    return false;
}

bool mappedReadableData(const TaskContext& context, std::uint64_t address, std::uint64_t size) {
    if (!address || !size || address + size < address) return false;
    for (const Mapping& mapping : context.mappings) {
        if (mapping.start <= address && mapping.end >= address + size && mapping.readable && !mapping.executable) return true;
    }
    return false;
}

bool validPeImage(ProcessMemory& memory, std::uint64_t base) {
    std::array<std::uint8_t, 0x1000> header{};
    if (!pointer(base) || memory.read(base, MutableBytes(header)) != 0 || header[0] != 'M' || header[1] != 'Z') return false;
    std::uint32_t peOffset{};
    std::memcpy(&peOffset, header.data() + 0x3C, sizeof(peOffset));
    return peOffset <= 0x800 && peOffset + 4 <= header.size() && std::memcmp(header.data() + peOffset, "PE\0\0", 4) == 0;
}

bool matchesCode(ProcessMemory& memory, std::uint64_t address, const std::uint8_t* expected, std::size_t size) {
    std::array<std::uint8_t, 12> actual{};
    return size <= actual.size() && memory.read(address, MutableBytes(actual.data(), size)) == 0 && std::memcmp(actual.data(), expected, size) == 0;
}

bool validClassChain(ProcessMemory& memory, Names::UnrealNamePool& names, std::uint64_t object, std::uint64_t owner) {
    std::uint64_t klass{};
    if (!read(memory, object + Offsets::ObjectClass, klass) || !pointer(klass)) return false;
    bool foundOwner{};
    std::unordered_set<std::uint64_t> seen;
    for (unsigned depth = 0; depth < 64 && pointer(klass) && seen.insert(klass).second; ++depth) {
        std::uint32_t encodedName{};
        if (!read(memory, klass + Offsets::ObjectName, encodedName)) return false;
        const auto className = names.resolve(encodedName);
        if (!className || className->empty() || className->size() > 96) return false;
        if (klass == owner) foundOwner = true;
        std::uint64_t parent{};
        if (!read(memory, klass + Offsets::StructSuper, parent)) return false;
        if (!parent) return *className == "Object" && foundOwner;
        klass = parent;
    }
    return false;
}

bool validProperties(ProcessMemory& memory, const ReflectedCallRequest& request) {
    std::uint64_t field{};
    if (!read(memory, request.function + Offsets::FunctionPropertyHead, field)) return false;
    for (const PropertyExpectation& expected : request.properties) {
        std::uint64_t fieldClass{};
        std::uint32_t size{};
        std::uint32_t offset{};
        std::uint64_t next{};
        if (!pointer(field) || !pointer(expected.fieldClass) || !expected.size || expected.offset + expected.size < expected.offset || expected.offset + expected.size > request.parameters.size()) return false;
        if (!read(memory, field + Offsets::FieldClass, fieldClass) || fieldClass != expected.fieldClass || !read(memory, field + Offsets::PropertySize, size) || size != expected.size || !read(memory, field + Offsets::PropertyOffset, offset) || offset != expected.offset || !read(memory, field + Offsets::FieldNext, next)) return false;
        field = next;
    }
    return field == 0;
}

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

}

bool preflightReflectedCall(ProcessMemory& memory, const TaskContext& context, const ReflectedCallRequest& request, CallPlan& plan, std::string& error) {
    error.clear();
    plan = {};
    if (context.pid <= 0 || context.tid <= 0 || !context.processStartTime || !context.threadStartTime || !pointer(request.imageBase) || !pointer(request.object) || !pointer(request.function) || !pointer(request.functionOwner) || !request.functionNameToken || !address(request.expectedProcessEvent) || !address(request.expectedNativeThunk) || request.ownerName.empty() || request.ownerName.size() > 96 || request.functionName.empty() || request.functionName.size() > 128 || request.parameters.size() > 1024 || request.properties.size() > 4 || request.timeoutMs == 0 || request.timeoutMs > 5000) { error = "invalid call identity or bounds"; return false; }
    if (!validPeImage(memory, request.imageBase)) { error = "invalid target PE image"; return false; }
    if (context.stackLow >= context.stackHigh || !mapped(context, context.stackLow, context.stackHigh - context.stackLow, true, true, false)) { error = "PE stack is not writable and nonexecutable"; return false; }
    const std::uint64_t tick = request.imageBase + Offsets::TimerManagerTickRva;
    const std::uint64_t tickEnd = request.imageBase + Offsets::TimerManagerTickEndRva;
    const std::uint64_t spin = request.imageBase + Offsets::ExternalCallReturnRva;
    constexpr std::array<std::uint8_t, 4> tickBytes{0x41, 0x57, 0x41, 0x56};
    constexpr std::array<std::uint8_t, 2> spinBytes{0xEB, 0xFE};
    if (tickEnd <= tick || !mapped(context, tick, tickEnd - tick, true, false, true) || !mapped(context, spin, spinBytes.size(), true, false, true) || !matchesCode(memory, tick, tickBytes.data(), tickBytes.size()) || !matchesCode(memory, spin, spinBytes.data(), spinBytes.size())) { error = "call safe point or return code changed"; return false; }
    std::uint64_t engine{};
    std::uint64_t viewport{};
    std::uint64_t world{};
    std::uint64_t gameInstance{};
    std::uint64_t timerManager{};
    std::uint64_t managerOwner{};
    if (!read(memory, request.imageBase + Offsets::GEngine, engine) || !pointer(engine) || !read(memory, engine + Offsets::GameViewport, viewport) || !pointer(viewport) || !read(memory, viewport + Offsets::ViewportWorld, world) || !pointer(world) || (request.expectedWorld && world != request.expectedWorld) || !read(memory, world + Offsets::WorldOwningGameInstance, gameInstance) || !pointer(gameInstance) || !read(memory, gameInstance + Offsets::GameInstanceTimerManager, timerManager) || !pointer(timerManager) || !read(memory, timerManager + Offsets::TimerManagerOwningGameInstance, managerOwner) || managerOwner != gameInstance) { error = "current world or TimerManager chain changed"; return false; }
    RemoteArray localPlayers{};
    if (!read(memory, gameInstance + Offsets::GameInstanceLocalPlayers, localPlayers) || localPlayers.count < 1 || localPlayers.count > 4 || localPlayers.capacity < localPlayers.count || !pointer(localPlayers.data)) { error = "local player array unavailable"; return false; }
    std::uint64_t controller{};
    std::uint64_t controllerSlot{};
    for (std::int32_t index = 0; index < localPlayers.count; ++index) {
        std::uint64_t localPlayer{};
        std::uint64_t candidate{};
        if (!read(memory, localPlayers.data + static_cast<std::uint64_t>(index) * 8, localPlayer) || !pointer(localPlayer) || !read(memory, localPlayer + Offsets::LocalPlayerPlayerController, candidate)) continue;
        if (pointer(candidate)) { controller = candidate; controllerSlot = localPlayer + Offsets::LocalPlayerPlayerController; break; }
    }
    if (!pointer(controller)) { error = "local controller unavailable"; return false; }
    if (request.object != controller && !request.expectedObjectSlot) { error = "non-controller target lacks a live object slot"; return false; }
    if (request.expectedObjectSlot) {
        std::uint64_t currentObject{};
        if (!pointer(request.expectedObjectSlot) || !mappedReadableData(context, request.expectedObjectSlot, sizeof(currentObject)) || !read(memory, request.expectedObjectSlot, currentObject) || currentObject != request.object) { error = "target object slot changed or is not readable data"; return false; }
    }
    Names::UnrealNamePool names(memory, request.imageBase);
    std::uint64_t functionOuter{};
    std::uint64_t functionClass{};
    std::uint32_t functionClassName{};
    std::uint32_t ownerNameToken{};
    std::uint32_t functionName{};
    std::uint32_t encodedSpan{};
    std::uint64_t nativeThunk{};
    if (!names.valid() || !read(memory, request.function + Offsets::ObjectOuter, functionOuter) || functionOuter != request.functionOwner || !read(memory, request.functionOwner + Offsets::ObjectName, ownerNameToken) || names.resolve(ownerNameToken) != std::optional<std::string>(request.ownerName) || !read(memory, request.function + Offsets::ObjectClass, functionClass) || !pointer(functionClass) || !read(memory, functionClass + Offsets::ObjectName, functionClassName) || names.resolve(functionClassName) != std::optional<std::string>("Function") || !read(memory, request.function + Offsets::ObjectName, functionName) || functionName != request.functionNameToken || names.resolve(functionName) != std::optional<std::string>(request.functionName) || !read(memory, request.function + Offsets::FunctionEncodedParameterSpan, encodedSpan) || ((encodedSpan * 0x721BU + 0xEC92U) & 0xFFFFU) != request.parameters.size() || !read(memory, request.function + Offsets::FunctionNativeThunk, nativeThunk) || nativeThunk != request.expectedNativeThunk || !mapped(context, nativeThunk, 1, true, false, true)) { error = "UFunction identity, name, parameter span, or native thunk changed"; return false; }
    std::uint64_t objectOuter{};
    std::uint64_t objectName{};
    std::uint64_t objectClass{};
    if (!read(memory, request.object + Offsets::ObjectOuter, objectOuter) || (objectOuter && !pointer(objectOuter)) || !read(memory, request.object + Offsets::ObjectName, objectName) || !read(memory, request.object + Offsets::ObjectClass, objectClass) || !pointer(objectClass) || !validClassChain(memory, names, request.object, request.functionOwner)) { error = "target lacks a valid UObject identity or class chain containing the function owner"; return false; }
    if (!validProperties(memory, request)) { error = "UFunction property layout changed"; return false; }
    std::uint64_t vtable{};
    std::uint64_t processEvent{};
    constexpr std::array<std::uint8_t, 4> wrapperBytes{0x56, 0x57, 0xF6, 0x82};
    constexpr std::array<std::uint8_t, 8> baseBytes{0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41};
    if (!read(memory, request.object, vtable) || !pointer(vtable) || !read(memory, vtable + Offsets::ProcessEventVtableSlot, processEvent) || processEvent != request.expectedProcessEvent) { error = "target ProcessEvent entry changed"; return false; }
    const bool baseEntry = processEvent == request.imageBase + Offsets::BaseProcessEventRva;
    if ((!baseEntry && !matchesCode(memory, processEvent, wrapperBytes.data(), wrapperBytes.size())) || (baseEntry && !matchesCode(memory, processEvent, baseBytes.data(), baseBytes.size())) || !mapped(context, processEvent, baseEntry ? baseBytes.size() : wrapperBytes.size(), true, false, true)) { error = "target ProcessEvent entry is not verified RX code"; return false; }
    plan.tid = context.tid;
    plan.world = world;
    plan.worldSlot = viewport + Offsets::ViewportWorld;
    plan.gameInstance = gameInstance;
    plan.timerManager = timerManager;
    plan.controller = controller;
    plan.controllerSlot = controllerSlot;
    plan.objectOuter = objectOuter;
    plan.objectName = objectName;
    plan.objectClass = objectClass;
    plan.objectVtable = vtable;
    plan.functionClass = functionClass;
    plan.functionNativeThunk = nativeThunk;
    plan.functionNameToken = functionName;
    plan.encodedParameterSpan = encodedSpan;
    plan.processEvent = processEvent;
    plan.tick = tick;
    plan.tickEnd = tickEnd;
    plan.spin = spin;
    plan.stackLow = context.stackLow;
    plan.stackHigh = context.stackHigh;
    return true;
}

}
