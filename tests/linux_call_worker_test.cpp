#include "platform/linux/call/CallWorker.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using Winshipping::Linux::Call::CallResponse;
using Winshipping::Linux::Call::CallTask;
using Winshipping::Linux::Call::CallWorker;

CallTask task() {
    CallTask value{};
    value.pid = 123;
    value.processStartTime = 456;
    value.imageBase = 0x140000000;
    value.expectedWorld = 0x70000000;
    value.object = 0x71000000;
    value.expectedObjectSlot = 0x72000000;
    value.ownerName = "SceneComponent";
    value.functionName = "K2_GetComponentScale";
    value.parameters.resize(24);
    return value;
}

bool waitFor(const std::function<bool()>& condition) {
    const auto deadline = Clock::now() + std::chrono::seconds(2);
    while (Clock::now() < deadline) {
        if (condition()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

}

int main() {
    std::atomic<unsigned> entered{};
    std::atomic<bool> release{};
    CallWorker worker([&](const CallTask& submitted) {
        assert(submitted.expectedObjectSlot == 0x72000000);
        entered.fetch_add(1);
        while (!release.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CallResponse response{};
        response.success = true;
        response.result.parameters = {1, 2, 3};
        return response;
    });
    std::string error;
    std::uint64_t first{};
    CallTask invalid = task();
    invalid.processStartTime = 0;
    assert(!worker.submit(std::move(invalid), first, error));
    assert(first == 0 && entered.load() == 0);
    assert(worker.submit(task(), first, error));
    assert(first == 1 && worker.busy());
    assert(waitFor([&] { return entered.load() == 1; }));
    std::uint64_t ignored{};
    assert(!worker.submit(task(), ignored, error));
    worker.invalidate();
    release.store(true);
    assert(waitFor([&] { return !worker.busy(); }));
    assert(!worker.takeCompleted());
    std::uint64_t second{};
    assert(worker.submit(task(), second, error));
    assert(second == 2);
    assert(waitFor([&] { return worker.ready(); }));
    assert(worker.busy());
    assert(!worker.submit(task(), ignored, error));
    auto result = worker.takeCompleted();
    assert(result && result->sequence == second && result->success && result->result.parameters == std::vector<std::uint8_t>({1, 2, 3}));
    assert(!worker.ready() && !worker.busy());
    assert(!worker.takeCompleted());
    std::atomic<bool> started{};
    std::atomic<bool> finish{};
    std::atomic<bool> done{};
    auto detached = std::make_unique<CallWorker>([&](const CallTask&) {
        started.store(true);
        while (!finish.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        done.store(true);
        return CallResponse{};
    });
    std::uint64_t third{};
    assert(detached->submit(task(), third, error));
    assert(waitFor([&] { return started.load(); }));
    const auto shutdownStart = Clock::now();
    detached.reset();
    assert(Clock::now() - shutdownStart < std::chrono::milliseconds(100));
    finish.store(true);
    assert(waitFor([&] { return done.load(); }));
    std::cout << "linux call worker tests passed\n";
}
