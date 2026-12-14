#include "platform/linux/call/CallPreflight.hpp"
#include "platform/linux/call/ReflectedFunctionResolver.hpp"
#include "platform/linux/Offsets.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using Winshipping::Linux::Call::CallPlan;
using Winshipping::Linux::Call::Mapping;
using Winshipping::Linux::Call::PropertyExpectation;
using Winshipping::Linux::Call::ReflectedCallRequest;
using Winshipping::Linux::Call::TaskContext;

class FakeMemory final : public ProcessMemory {
  public:
    int read(std::uint64_t address, MutableBytes output) override {
        for (std::size_t index = 0; index < output.size(); ++index) {
            const auto found = bytes.find(address + index);
            if (found == bytes.end()) return -1;
            output.data()[index] = found->second;
        }
        return 0;
    }

    int write(std::uint64_t, ConstBytes) override { ++writes; return -1; }

    template <typename T> void put(std::uint64_t address, const T& value) { putBytes(address, &value, sizeof(value)); }

    void putBytes(std::uint64_t address, const void* data, std::size_t size) {
        const auto* input = static_cast<const std::uint8_t*>(data);
        for (std::size_t index = 0; index < size; ++index) bytes[address + index] = input[index];
    }

    std::unordered_map<std::uint64_t, std::uint8_t> bytes;
    unsigned writes{};
};

constexpr std::uint64_t Base = 0x140000000ULL;
constexpr std::uint64_t Engine = 0x300000000ULL;
constexpr std::uint64_t Viewport = 0x300001000ULL;
constexpr std::uint64_t World = 0x300002000ULL;
constexpr std::uint64_t GameInstance = 0x300003000ULL;
constexpr std::uint64_t TimerManager = 0x300004000ULL;
constexpr std::uint64_t LocalPlayers = 0x300005000ULL;
constexpr std::uint64_t LocalPlayer = 0x300006000ULL;
constexpr std::uint64_t Controller = 0x300007000ULL;
constexpr std::uint64_t ExternalObject = 0x300007400ULL;
constexpr std::uint64_t ExternalSlot = 0x300007500ULL;
constexpr std::uint64_t ComponentObject = 0x30000D000ULL;
constexpr std::uint64_t Function = 0x300008000ULL;
constexpr std::uint64_t ActorClass = 0x300009000ULL;
constexpr std::uint64_t ObjectClass = 0x300009100ULL;
constexpr std::uint64_t ComponentClass = 0x300009200ULL;
constexpr std::uint64_t FunctionClass = 0x30000A000ULL;
constexpr std::uint64_t FirstProperty = 0x30000B000ULL;
constexpr std::uint64_t SecondProperty = 0x30000B100ULL;
constexpr std::uint64_t ThirdProperty = 0x30000B200ULL;
constexpr std::uint64_t FourthProperty = 0x30000B300ULL;
constexpr std::uint64_t FifthProperty = 0x30000B400ULL;
constexpr std::uint64_t DuplicateFunction = 0x300008200ULL;
constexpr std::uint64_t ObjectFieldClass = 0x30000C000ULL;
constexpr std::uint64_t FloatFieldClass = 0x30000C100ULL;
constexpr std::uint64_t Vtable = 0x150000000ULL;
constexpr std::uint64_t ProcessEvent = 0x149658902ULL;
constexpr std::uint64_t BaseProcessEvent = Base + Offsets::BaseProcessEventRva;
constexpr std::uint64_t NativeThunk = 0x14C72339AULL;
constexpr std::uint64_t NameBlock = 0x300020000ULL;

struct RemoteArray {
    std::uint64_t data{};
    std::int32_t count{};
    std::int32_t capacity{};
};

void putName(FakeMemory& memory, std::uint32_t index, const std::uint8_t* encoded, std::uint16_t size) {
    const std::uint16_t header = static_cast<std::uint16_t>(((size ^ 0x2ADU) << 1) & 0xFFFFU);
    const std::uint64_t entry = NameBlock + static_cast<std::uint64_t>(index) * 2;
    memory.put(entry, header);
    memory.putBytes(entry + 2, encoded, size);
}

std::uint32_t nameToken(std::uint32_t index) {
    std::uint32_t inverse = 0x6CAA3117U;
    for (unsigned iteration = 0; iteration < 5; ++iteration) inverse *= 2U - 0x6CAA3117U * inverse;
    return 0x02427223U + index * inverse;
}

std::uint32_t encodedSpan(std::uint16_t size) {
    std::uint32_t inverse = 0x721BU;
    for (unsigned iteration = 0; iteration < 5; ++iteration) inverse *= 2U - 0x721BU * inverse;
    return ((static_cast<std::uint32_t>(size) - 0xEC92U) * inverse) & 0xFFFFU;
}

std::uint32_t advanceNameState(std::uint32_t state) {
    const std::uint32_t rotated = (state << 26) | (state >> 6);
    const std::uint32_t mixed = state * 0x1F6DU + 0x37C4A2U;
    return (state ^ rotated) + (mixed ^ (mixed >> 10));
}

void putName(FakeMemory& memory, std::uint32_t index, const std::string& name) {
    std::vector<std::uint8_t> encoded(name.size());
    std::uint32_t state = advanceNameState(static_cast<std::uint32_t>(name.size()));
    for (std::size_t position = 0; position < name.size(); ++position) {
        state = advanceNameState(state);
        encoded[position] = static_cast<std::uint8_t>(static_cast<std::uint8_t>(name[name.size() - position - 1]) * 61U + static_cast<std::uint8_t>(state));
    }
    putName(memory, index, encoded.data(), static_cast<std::uint16_t>(encoded.size()));
}

void fill(FakeMemory& memory, TaskContext& context, ReflectedCallRequest& request) {
    std::array<std::uint8_t, 0x1000> pe{};
    pe[0] = 'M';
    pe[1] = 'Z';
    pe[0x3C] = 0x80;
    std::memcpy(pe.data() + 0x80, "PE\0\0", 4);
    memory.putBytes(Base, pe.data(), pe.size());
    const std::array<std::uint8_t, 4> tick{0x41, 0x57, 0x41, 0x56};
    const std::array<std::uint8_t, 2> spin{0xEB, 0xFE};
    const std::array<std::uint8_t, 4> wrapper{0x56, 0x57, 0xF6, 0x82};
    const std::array<std::uint8_t, 8> baseWrapper{0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41};
    memory.putBytes(Base + Offsets::TimerManagerTickRva, tick.data(), tick.size());
    memory.putBytes(Base + Offsets::ExternalCallReturnRva, spin.data(), spin.size());
    memory.putBytes(ProcessEvent, wrapper.data(), wrapper.size());
    memory.putBytes(BaseProcessEvent, baseWrapper.data(), baseWrapper.size());
    memory.put(Base + Offsets::GEngine, Engine);
    memory.put(Engine + Offsets::GameViewport, Viewport);
    memory.put(Viewport + Offsets::ViewportWorld, World);
    memory.put(World + Offsets::WorldOwningGameInstance, GameInstance);
    memory.put(GameInstance + Offsets::GameInstanceTimerManager, TimerManager);
    memory.put(TimerManager + Offsets::TimerManagerOwningGameInstance, GameInstance);
    memory.put(GameInstance + Offsets::GameInstanceLocalPlayers, RemoteArray{LocalPlayers, 1, 1});
    memory.put(LocalPlayers, LocalPlayer);
    memory.put(LocalPlayer + Offsets::LocalPlayerPlayerController, Controller);
    memory.put(Controller, Vtable);
    memory.put(Controller + Offsets::ObjectOuter, World);
    memory.put(Controller + Offsets::ObjectName, std::uint64_t{0x1122334455667788ULL});
    memory.put(Vtable + Offsets::ProcessEventVtableSlot, ProcessEvent);
    memory.put(Controller + Offsets::ObjectClass, ActorClass);
    memory.put(ActorClass + Offsets::ObjectName, std::uint32_t{0xD4054703});
    memory.put(ActorClass + Offsets::StructSuper, ObjectClass);
    memory.put(ActorClass + Offsets::ClassChildren, Function);
    memory.put(ObjectClass + Offsets::ObjectName, nameToken(0xA0));
    memory.put(ObjectClass + Offsets::StructSuper, std::uint64_t{0});
    memory.put(ComponentClass + Offsets::ObjectName, nameToken(0xB0));
    memory.put(ComponentClass + Offsets::StructSuper, ObjectClass);
    memory.put(ComponentClass + Offsets::ClassChildren, Function);
    memory.put(Function + Offsets::ObjectOuter, ActorClass);
    memory.put(Function + Offsets::ObjectClass, FunctionClass);
    memory.put(Function + Offsets::ObjectName, std::uint32_t{0x494DC5A3});
    memory.put(Function + Offsets::UFieldNext, std::uint64_t{0});
    memory.put(FunctionClass + Offsets::ObjectName, std::uint32_t{0xA5C81BE3});
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, std::uint32_t{0xE20E});
    memory.put(Function + Offsets::FunctionNativeThunk, NativeThunk);
    memory.put(Function + Offsets::FunctionPropertyHead, FirstProperty);
    memory.put(FirstProperty + Offsets::FieldClass, ObjectFieldClass);
    memory.put(FirstProperty + Offsets::FieldNext, SecondProperty);
    memory.put(FirstProperty + Offsets::PropertySize, std::uint32_t{8});
    memory.put(FirstProperty + Offsets::PropertyOffset, std::uint32_t{0});
    memory.put(SecondProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(SecondProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(SecondProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(SecondProperty + Offsets::PropertyOffset, std::uint32_t{8});
    memory.put(Base + Offsets::NamePoolTableRva - 8, std::uint32_t{0});
    memory.put(Base + Offsets::NamePoolTableRva - 4, std::uint32_t{0x120});
    memory.put(Base + Offsets::NamePoolTableRva, NameBlock);
    constexpr std::array<std::uint8_t, 4> none{0xF5, 0x47, 0xE6, 0x7E};
    constexpr std::array<std::uint8_t, 5> actor{0x6C, 0x7E, 0xF1, 0xF5, 0x93};
    constexpr std::array<std::uint8_t, 8> functionName{0x8A, 0x37, 0x3E, 0x5F, 0x1E, 0xCD, 0xD0, 0x76};
    constexpr std::array<std::uint8_t, 15> dotName{0xB7, 0xFB, 0x94, 0x3E, 0x8C, 0xAF, 0xB9, 0x8B, 0x29, 0xEA, 0x89, 0xAC, 0xF3, 0x60, 0xC9};
    putName(memory, 0, none.data(), none.size());
    putName(memory, 0x20, actor.data(), actor.size());
    putName(memory, 0x40, functionName.data(), functionName.size());
    putName(memory, 0x80, dotName.data(), dotName.size());
    putName(memory, 0xA0, "Object");
    putName(memory, 0xB0, "PrimitiveComponent");
    context.pid = 1234;
    context.tid = 1234;
    context.processStartTime = 100;
    context.threadStartTime = 100;
    context.stackLow = 0x12000;
    context.stackHigh = 0x110000;
    context.mappings = {Mapping{0x12000, 0x110000, true, true, false}, Mapping{Base + Offsets::TimerManagerTickRva, Base + Offsets::TimerManagerTickEndRva, true, false, true}, Mapping{Base + Offsets::ExternalCallReturnRva, Base + Offsets::ExternalCallReturnRva + 2, true, false, true}, Mapping{ProcessEvent, ProcessEvent + 4, true, false, true}, Mapping{BaseProcessEvent, BaseProcessEvent + 8, true, false, true}, Mapping{Engine, ComponentObject + 0x1000, true, true, false}, Mapping{NativeThunk, NativeThunk + 1, true, false, true}};
    request.imageBase = Base;
    request.object = Controller;
    request.function = Function;
    request.functionOwner = ActorClass;
    request.expectedWorld = World;
    request.expectedProcessEvent = ProcessEvent;
    request.expectedNativeThunk = NativeThunk;
    request.functionNameToken = 0x494DC5A3;
    request.ownerName = "Actor";
    request.functionName = "GetDotProductTo";
    request.properties = {PropertyExpectation{ObjectFieldClass, 0, 8}, PropertyExpectation{FloatFieldClass, 8, 4}};
    request.parameters.resize(12);
}

void checkResolver() {
    FakeMemory memory;
    TaskContext context{};
    ReflectedCallRequest request{};
    fill(memory, context, request);
    std::string error;
    request.function = 0;
    request.functionOwner = 0;
    request.functionNameToken = 0;
    request.expectedNativeThunk = 0;
    request.expectedProcessEvent = 0;
    request.properties.clear();
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.function == Function && request.functionOwner == ActorClass && request.functionNameToken == 0x494DC5A3 && request.expectedNativeThunk == NativeThunk && request.expectedProcessEvent == ProcessEvent);
    assert(request.properties.size() == 2 && request.properties[0].fieldClass == ObjectFieldClass && request.properties[1].fieldClass == FloatFieldClass);
    request.functionName = "GetActorScale3D";
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    request.functionName = "GetDotProductTo";
    request.parameters.resize(11);
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    request.parameters.resize(12);
    memory.put(Controller + Offsets::ObjectClass, ComponentClass);
    memory.put(Function + Offsets::ObjectOuter, ComponentClass);
    memory.put(Vtable + Offsets::ProcessEventVtableSlot, BaseProcessEvent);
    request.ownerName = "PrimitiveComponent";
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.functionOwner == ComponentClass && request.expectedProcessEvent == BaseProcessEvent);
    memory.put(ComponentObject, Vtable);
    memory.put(ComponentObject + Offsets::ObjectOuter, Controller);
    memory.put(ComponentObject + Offsets::ObjectName, std::uint64_t{0x8877665544332211ULL});
    memory.put(ComponentObject + Offsets::ObjectClass, ComponentClass);
    memory.put(Controller + Offsets::ActorRootComponent, ComponentObject);
    request.object = ComponentObject;
    request.expectedObjectSlot = 0;
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.expectedObjectSlot == Controller + Offsets::ActorRootComponent);
    memory.put(ExternalObject, Vtable);
    memory.put(ExternalObject + Offsets::ObjectClass, ComponentClass);
    memory.put(ExternalSlot, ExternalObject);
    request.object = ExternalObject;
    request.expectedObjectSlot = 0;
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    request.expectedObjectSlot = ExternalSlot;
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.expectedObjectSlot == ExternalSlot);
    request.object = Controller;
    request.expectedObjectSlot = 0;
    memory.put(Controller + Offsets::ObjectClass, ActorClass);
    memory.put(Function + Offsets::ObjectOuter, ActorClass);
    memory.put(Vtable + Offsets::ProcessEventVtableSlot, ProcessEvent);
    request.ownerName = "Actor";
    request.parameters.clear();
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, encodedSpan(0));
    memory.put(Function + Offsets::FunctionPropertyHead, std::uint64_t{0});
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.properties.empty());
    memory.put(Function + Offsets::FunctionNativeThunk, std::uint64_t{0});
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    memory.put(Function + Offsets::FunctionNativeThunk, NativeThunk);
    request.parameters.resize(16);
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, encodedSpan(16));
    memory.put(Function + Offsets::FunctionPropertyHead, FirstProperty);
    memory.put(SecondProperty + Offsets::FieldNext, ThirdProperty);
    memory.put(ThirdProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(ThirdProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(ThirdProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(ThirdProperty + Offsets::PropertyOffset, std::uint32_t{12});
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.properties.size() == 3 && request.properties[2].offset == 12);
    request.parameters.resize(20);
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, encodedSpan(20));
    memory.put(ThirdProperty + Offsets::FieldNext, FourthProperty);
    memory.put(FourthProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(FourthProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(FourthProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(FourthProperty + Offsets::PropertyOffset, std::uint32_t{16});
    assert(Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(request.properties.size() == 4 && request.properties[3].offset == 16);
    request.parameters.resize(24);
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, encodedSpan(24));
    memory.put(FourthProperty + Offsets::FieldNext, FifthProperty);
    memory.put(FifthProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(FifthProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(FifthProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(FifthProperty + Offsets::PropertyOffset, std::uint32_t{20});
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    memory.put(FourthProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(Function + Offsets::UFieldNext, DuplicateFunction);
    memory.put(DuplicateFunction + Offsets::ObjectName, std::uint32_t{0x494DC5A3});
    memory.put(DuplicateFunction + Offsets::ObjectOuter, ActorClass);
    memory.put(DuplicateFunction + Offsets::ObjectClass, FunctionClass);
    memory.put(DuplicateFunction + Offsets::UFieldNext, std::uint64_t{0});
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    memory.put(Function + Offsets::UFieldNext, Function);
    assert(!Winshipping::Linux::Call::resolveReflectedFunction(memory, request, error));
    assert(memory.writes == 0);
}

void checkObjectSlot() {
    FakeMemory memory;
    TaskContext context{};
    ReflectedCallRequest request{};
    fill(memory, context, request);
    memory.put(ComponentObject, Vtable);
    memory.put(ComponentObject + Offsets::ObjectOuter, Controller);
    memory.put(ComponentObject + Offsets::ObjectName, std::uint64_t{0x8877665544332211ULL});
    memory.put(ComponentObject + Offsets::ObjectClass, ComponentClass);
    memory.put(Controller + Offsets::ActorRootComponent, ComponentObject);
    memory.put(Function + Offsets::ObjectOuter, ComponentClass);
    memory.put(Vtable + Offsets::ProcessEventVtableSlot, BaseProcessEvent);
    request.object = ComponentObject;
    request.functionOwner = ComponentClass;
    request.ownerName = "PrimitiveComponent";
    request.expectedProcessEvent = BaseProcessEvent;
    CallPlan plan{};
    std::string error;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.expectedObjectSlot = Controller + Offsets::ActorRootComponent;
    assert(Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(plan.objectOuter == Controller && plan.objectName == 0x8877665544332211ULL);
    memory.put(request.expectedObjectSlot, Controller);
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    memory.put(request.expectedObjectSlot, ComponentObject);
    context.mappings[5].executable = true;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(memory.writes == 0);
}

void checkFourProperties() {
    FakeMemory memory;
    TaskContext context{};
    ReflectedCallRequest request{};
    fill(memory, context, request);
    request.parameters.resize(20);
    memory.put(Function + Offsets::FunctionEncodedParameterSpan, encodedSpan(20));
    memory.put(SecondProperty + Offsets::FieldNext, ThirdProperty);
    memory.put(ThirdProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(ThirdProperty + Offsets::FieldNext, FourthProperty);
    memory.put(ThirdProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(ThirdProperty + Offsets::PropertyOffset, std::uint32_t{12});
    memory.put(FourthProperty + Offsets::FieldClass, FloatFieldClass);
    memory.put(FourthProperty + Offsets::FieldNext, std::uint64_t{0});
    memory.put(FourthProperty + Offsets::PropertySize, std::uint32_t{4});
    memory.put(FourthProperty + Offsets::PropertyOffset, std::uint32_t{16});
    request.properties = {PropertyExpectation{ObjectFieldClass, 0, 8}, PropertyExpectation{FloatFieldClass, 8, 4}, PropertyExpectation{FloatFieldClass, 12, 4}, PropertyExpectation{FloatFieldClass, 16, 4}};
    CallPlan plan{};
    std::string error;
    assert(Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.properties.push_back(PropertyExpectation{FloatFieldClass, 20, 4});
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(memory.writes == 0);
}

}

int main() {
    FakeMemory memory;
    TaskContext context{};
    ReflectedCallRequest request{};
    fill(memory, context, request);
    CallPlan plan{};
    std::string error;
    assert(Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(plan.tid == 1234 && plan.world == World && plan.controller == Controller && plan.timerManager == TimerManager && plan.functionNativeThunk == NativeThunk);
    assert(plan.objectOuter == World && plan.objectName == 0x1122334455667788ULL);
    assert(memory.writes == 0);
    request.functionNameToken++;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.functionNameToken--;
    request.functionName = "GetActorScale3D";
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.functionName = "GetDotProductTo";
    request.ownerName = "FortActor";
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.ownerName = "Actor";
    request.properties[1].fieldClass++;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    request.properties[1].fieldClass--;
    memory.put(TimerManager + Offsets::TimerManagerOwningGameInstance, std::uint64_t{0});
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    memory.put(TimerManager + Offsets::TimerManagerOwningGameInstance, GameInstance);
    context.mappings.back().executable = false;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    context.mappings.back().executable = true;
    context.mappings.front().executable = true;
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    context.mappings.front().executable = false;
    memory.put(Controller + Offsets::ObjectClass, ComponentClass);
    memory.put(Function + Offsets::ObjectOuter, ComponentClass);
    memory.put(Vtable + Offsets::ProcessEventVtableSlot, BaseProcessEvent);
    request.functionOwner = ComponentClass;
    request.ownerName = "PrimitiveComponent";
    request.expectedProcessEvent = BaseProcessEvent;
    assert(Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(plan.objectClass == ComponentClass);
    memory.put(Function + Offsets::ObjectOuter, ActorClass);
    request.functionOwner = ActorClass;
    request.ownerName = "Actor";
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    memory.put(Function + Offsets::ObjectOuter, ComponentClass);
    request.functionOwner = ComponentClass;
    request.ownerName = "PrimitiveComponent";
    memory.put(BaseProcessEvent, std::uint8_t{0});
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    memory.put(BaseProcessEvent, std::uint8_t{0x55});
    memory.put(ObjectClass + Offsets::ObjectName, std::uint32_t{0});
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    memory.put(ObjectClass + Offsets::ObjectName, nameToken(0xA0));
    memory.put(ComponentClass + Offsets::StructSuper, ComponentClass);
    assert(!Winshipping::Linux::Call::preflightReflectedCall(memory, context, request, plan, error));
    assert(memory.writes == 0);
    checkResolver();
    checkObjectSlot();
    checkFourProperties();
    std::cout << "linux reflected-call preflight tests passed\n";
}
