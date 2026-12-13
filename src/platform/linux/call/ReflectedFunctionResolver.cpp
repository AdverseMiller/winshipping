#include "platform/linux/call/ReflectedFunctionResolver.hpp"

#include "names/UnrealNamePool.hpp"
#include "platform/linux/Offsets.hpp"

#include <cstdint>
#include <unordered_set>
#include <utility>

namespace Winshipping::Linux::Call {
namespace {

bool pointer(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL && (value & 7) == 0; }
bool address(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL; }

template <typename T> bool read(ProcessMemory& memory, std::uint64_t location, T& value) { return address(location) && memory.read(location, MutableBytes(reinterpret_cast<std::uint8_t*>(&value), sizeof(value))) == 0; }

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

bool inferLocalObjectSlot(ProcessMemory& memory, std::uint64_t imageBase, std::uint64_t object, std::uint64_t& slot) {
    std::uint64_t engine{};
    std::uint64_t viewport{};
    std::uint64_t world{};
    std::uint64_t gameInstance{};
    RemoteArray players{};
    if (!read(memory, imageBase + Offsets::GEngine, engine) || !pointer(engine) || !read(memory, engine + Offsets::GameViewport, viewport) || !pointer(viewport) || !read(memory, viewport + Offsets::ViewportWorld, world) || !pointer(world) || !read(memory, world + Offsets::WorldOwningGameInstance, gameInstance) || !pointer(gameInstance) || !read(memory, gameInstance + Offsets::GameInstanceLocalPlayers, players) || !pointer(players.data) || players.count < 1 || players.count > 4 || players.capacity < players.count) return false;
    for (std::int32_t index = 0; index < players.count; ++index) {
        std::uint64_t localPlayer{};
        std::uint64_t controller{};
        std::uint64_t root{};
        if (!read(memory, players.data + static_cast<std::uint64_t>(index) * 8, localPlayer) || !pointer(localPlayer) || !read(memory, localPlayer + Offsets::LocalPlayerPlayerController, controller) || !pointer(controller)) continue;
        if (controller == object) return true;
        const std::uint64_t rootSlot = controller + Offsets::ActorRootComponent;
        if (read(memory, rootSlot, root) && root == object) { slot = rootSlot; return true; }
    }
    return false;
}

bool findOwner(ProcessMemory& memory, Names::UnrealNamePool& names, std::uint64_t object, const std::string& ownerName, std::uint64_t& owner, std::string& error) {
    std::uint64_t klass{};
    if (!read(memory, object + Offsets::ObjectClass, klass) || !pointer(klass)) { error = "target class is unavailable"; return false; }
    std::unordered_set<std::uint64_t> seen;
    for (unsigned depth = 0; depth < 64 && pointer(klass) && seen.insert(klass).second; ++depth) {
        std::uint32_t nameToken{};
        std::uint64_t parent{};
        if (!read(memory, klass + Offsets::ObjectName, nameToken) || !read(memory, klass + Offsets::StructSuper, parent)) { error = "target class chain is unreadable"; return false; }
        const auto name = names.resolve(nameToken);
        if (!name || name->empty() || name->size() > 96) { error = "target class name is unavailable"; return false; }
        if (*name == ownerName) {
            if (owner) { error = "ambiguous function owner in target ancestry"; return false; }
            owner = klass;
        }
        if (!parent) {
            if (*name != "Object" || !owner) { error = "target is not a UObject with the requested owner"; return false; }
            return true;
        }
        klass = parent;
    }
    error = "target class ancestry is invalid or too deep";
    return false;
}

bool findFunction(ProcessMemory& memory, Names::UnrealNamePool& names, std::uint64_t owner, const std::string& functionName, std::uint64_t& function, std::uint32_t& nameToken, std::string& error) {
    std::uint64_t field{};
    if (!read(memory, owner + Offsets::ClassChildren, field)) { error = "owner function list is unreadable"; return false; }
    std::unordered_set<std::uint64_t> seen;
    for (unsigned count = 0; field && count < 4096; ++count) {
        if (!pointer(field) || !seen.insert(field).second) { error = "owner function list is invalid or cyclic"; return false; }
        std::uint64_t next{};
        std::uint32_t encodedName{};
        if (!read(memory, field + Offsets::UFieldNext, next) || !read(memory, field + Offsets::ObjectName, encodedName)) { error = "owner function list entry is unreadable"; return false; }
        const auto name = names.resolve(encodedName);
        if (!name) { error = "owner function list name is unavailable"; return false; }
        if (*name == functionName) {
            std::uint64_t outer{};
            std::uint64_t klass{};
            std::uint32_t classNameToken{};
            if (!read(memory, field + Offsets::ObjectOuter, outer) || outer != owner || !read(memory, field + Offsets::ObjectClass, klass) || !pointer(klass) || !read(memory, klass + Offsets::ObjectName, classNameToken) || names.resolve(classNameToken) != std::optional<std::string>("Function")) { error = "named field is not an owned UFunction"; return false; }
            if (function) { error = "ambiguous UFunction name on owner"; return false; }
            function = field;
            nameToken = encodedName;
        }
        field = next;
    }
    if (field) { error = "owner function list exceeds the supported bound"; return false; }
    if (!function) { error = "UFunction was not found on the requested owner"; return false; }
    return true;
}

bool collectProperties(ProcessMemory& memory, std::uint64_t function, std::size_t parameterSize, std::vector<PropertyExpectation>& properties, std::string& error) {
    std::uint64_t field{};
    if (!read(memory, function + Offsets::FunctionPropertyHead, field)) { error = "UFunction property list is unreadable"; return false; }
    std::unordered_set<std::uint64_t> seen;
    while (field) {
        if (!pointer(field) || !seen.insert(field).second || properties.size() >= 4) { error = "UFunction property list is invalid or exceeds four fields"; return false; }
        PropertyExpectation property{};
        std::uint64_t next{};
        if (!read(memory, field + Offsets::FieldClass, property.fieldClass) || !pointer(property.fieldClass) || !read(memory, field + Offsets::PropertyOffset, property.offset) || !read(memory, field + Offsets::PropertySize, property.size) || !read(memory, field + Offsets::FieldNext, next) || !property.size || property.offset > parameterSize || property.size > parameterSize - property.offset) { error = "UFunction property layout is invalid"; return false; }
        properties.push_back(property);
        field = next;
    }
    return true;
}

}

bool resolveReflectedFunction(ProcessMemory& memory, ReflectedCallRequest& request, std::string& error) {
    error.clear();
    if (!pointer(request.imageBase) || !pointer(request.object) || request.ownerName.empty() || request.ownerName.size() > 96 || request.functionName.empty() || request.functionName.size() > 128 || request.parameters.size() > 1024) { error = "invalid reflected function lookup input"; return false; }
    Names::UnrealNamePool names(memory, request.imageBase);
    if (!names.valid()) { error = "target name pool is unavailable"; return false; }
    ReflectedCallRequest resolved = request;
    resolved.function = 0;
    resolved.functionOwner = 0;
    resolved.functionNameToken = 0;
    resolved.expectedNativeThunk = 0;
    resolved.expectedProcessEvent = 0;
    resolved.properties.clear();
    if (!resolved.expectedObjectSlot && !inferLocalObjectSlot(memory, resolved.imageBase, resolved.object, resolved.expectedObjectSlot)) { error = "noncontroller target needs a current owner slot"; return false; }
    if (!findOwner(memory, names, resolved.object, resolved.ownerName, resolved.functionOwner, error) || !findFunction(memory, names, resolved.functionOwner, resolved.functionName, resolved.function, resolved.functionNameToken, error)) return false;
    std::uint32_t encodedSpan{};
    if (!read(memory, resolved.function + Offsets::FunctionEncodedParameterSpan, encodedSpan) || ((encodedSpan * 0x721BU + 0xEC92U) & 0xFFFFU) != resolved.parameters.size()) { error = "UFunction parameter span does not match caller buffer"; return false; }
    if (!read(memory, resolved.function + Offsets::FunctionNativeThunk, resolved.expectedNativeThunk) || !address(resolved.expectedNativeThunk)) { error = "UFunction native thunk is unavailable"; return false; }
    if (!collectProperties(memory, resolved.function, resolved.parameters.size(), resolved.properties, error)) return false;
    std::uint64_t vtable{};
    if (!read(memory, resolved.object, vtable) || !pointer(vtable) || !read(memory, vtable + Offsets::ProcessEventVtableSlot, resolved.expectedProcessEvent) || !address(resolved.expectedProcessEvent)) { error = "target ProcessEvent entry is unavailable"; return false; }
    request = std::move(resolved);
    return true;
}

}
