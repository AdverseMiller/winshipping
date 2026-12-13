#include "platform/linux/call/CallWorker.hpp"

#include <exception>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

namespace Winshipping::Linux::Call {
namespace {

bool pointer(std::uint64_t value) { return value >= 0x10000 && value < 0x0000800000000000ULL && (value & 7) == 0; }

bool validTask(const CallTask& task) {
    return task.pid > 0 && task.processStartTime && pointer(task.imageBase) && pointer(task.expectedWorld) && pointer(task.object) && (!task.expectedObjectSlot || pointer(task.expectedObjectSlot)) && task.timeoutMs > 0 && task.timeoutMs <= 5000 && !task.ownerName.empty() && task.ownerName.size() <= 96 && !task.functionName.empty() && task.functionName.size() <= 128 && task.parameters.size() <= 1024;
}

}

struct CallWorker::Impl {
    explicit Impl(CallExecutor callExecutor) : executor(std::move(callExecutor)) {}

    CallExecutor executor;
    mutable std::mutex mutex;
    std::optional<CallResponse> completed;
    std::uint64_t nextSequence{1};
    std::uint64_t generation{1};
    bool running{};
    bool stopping{};
};

CallWorker::CallWorker(CallExecutor executor) : impl_(std::make_shared<Impl>(std::move(executor))) {}

CallWorker::~CallWorker() {
    if (!impl_) return;
    std::lock_guard lock(impl_->mutex);
    impl_->stopping = true;
    impl_->completed.reset();
}

bool CallWorker::submit(CallTask task, std::uint64_t& sequence, std::string& error) {
    error.clear();
    sequence = 0;
    if (!validTask(task)) { error = "invalid external call task"; return false; }
    std::lock_guard lock(impl_->mutex);
    if (impl_->stopping || impl_->running || impl_->completed) { error = "external call worker is busy"; return false; }
    if (!impl_->executor) { error = "external call executor is unavailable"; return false; }
    const std::uint64_t next = impl_->nextSequence;
    const std::uint64_t generation = impl_->generation;
    try {
        std::thread([state = impl_, task = std::move(task), next, generation] {
            {
                std::lock_guard startLock(state->mutex);
                if (state->generation != generation || state->stopping) { state->running = false; return; }
            }
            CallResponse response{};
            try {
                response = state->executor(task);
            } catch (const std::exception& failure) {
                response.error = failure.what();
            } catch (...) {
                response.error = "external call worker failed";
            }
            response.sequence = next;
            std::lock_guard completionLock(state->mutex);
            state->running = false;
            if (!state->stopping && state->generation == generation) state->completed = std::move(response);
        }).detach();
    } catch (const std::system_error& failure) {
        error = failure.what();
        return false;
    }
    impl_->running = true;
    sequence = impl_->nextSequence++;
    return true;
}

std::optional<CallResponse> CallWorker::takeCompleted() {
    std::lock_guard lock(impl_->mutex);
    if (!impl_->completed) return std::nullopt;
    auto response = std::move(impl_->completed);
    impl_->completed.reset();
    return response;
}

bool CallWorker::ready() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->completed.has_value();
}

bool CallWorker::busy() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->running || impl_->completed.has_value();
}

void CallWorker::invalidate() {
    std::lock_guard lock(impl_->mutex);
    ++impl_->generation;
    impl_->completed.reset();
}

}
