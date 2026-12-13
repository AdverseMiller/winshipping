#pragma once

#include "memory/ProcessMemory.hpp"

#include <sys/types.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Winshipping::Linux::Call {

struct Mapping {
    std::uint64_t start{};
    std::uint64_t end{};
    bool readable{};
    bool writable{};
    bool executable{};
};

struct TaskContext {
    pid_t pid{};
    pid_t tid{};
    std::uint64_t processStartTime{};
    std::uint64_t threadStartTime{};
    std::uint64_t stackLow{};
    std::uint64_t stackHigh{};
    std::vector<Mapping> mappings;
};

struct PropertyExpectation {
    std::uint64_t fieldClass{};
    std::uint32_t offset{};
    std::uint32_t size{};
};

struct ReflectedCallRequest {
    std::uint64_t imageBase{};
    std::uint64_t object{};
    std::uint64_t function{};
    std::uint64_t functionOwner{};
    std::uint64_t expectedWorld{};
    std::uint64_t expectedObjectSlot{};
    std::uint64_t expectedProcessEvent{};
    std::uint64_t expectedNativeThunk{};
    std::uint32_t functionNameToken{};
    std::uint32_t timeoutMs{2000};
    std::string ownerName;
    std::string functionName;
    std::vector<PropertyExpectation> properties;
    std::vector<std::uint8_t> parameters;
};

struct CallPlan {
    pid_t tid{};
    std::uint64_t world{};
    std::uint64_t worldSlot{};
    std::uint64_t gameInstance{};
    std::uint64_t timerManager{};
    std::uint64_t controller{};
    std::uint64_t controllerSlot{};
    std::uint64_t objectOuter{};
    std::uint64_t objectName{};
    std::uint64_t objectClass{};
    std::uint64_t objectVtable{};
    std::uint64_t functionClass{};
    std::uint64_t functionNativeThunk{};
    std::uint32_t functionNameToken{};
    std::uint32_t encodedParameterSpan{};
    std::uint64_t processEvent{};
    std::uint64_t tick{};
    std::uint64_t tickEnd{};
    std::uint64_t spin{};
    std::uint64_t stackLow{};
    std::uint64_t stackHigh{};
};

bool readTaskContext(pid_t pid, TaskContext& context, std::string& error);
bool sameTaskIdentity(const TaskContext& context, std::string& error);
bool refreshTaskMappings(TaskContext& context, std::string& error);
bool preflightReflectedCall(ProcessMemory& memory, const TaskContext& context, const ReflectedCallRequest& request, CallPlan& plan, std::string& error);

}
