#pragma once

#include "memory/ProcessMemory.hpp"
#include "platform/ps4/agent/CannonTarget.hpp"
#include "platform/ps4/display/shell/runtime/RemoteTarget.hpp"

#include <orbis/libkernel.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

namespace Winshipping::Ps4::Shell {

enum class CannonNoSweepStatus : int { Off, WaitMatch, PushCannon, NoChest, WrongBuild, AgentOffline, Moving, StopShort, Rejected, Snapback, Damaged, ReadError, QueueBusy, StepLimit };

struct CannonNoSweepStats {
    std::uint64_t magic{0x57534e4f53574545ULL};
    std::uint64_t steps{};
    std::uint64_t rejected{};
    std::uint64_t snapbacks{};
    std::uint64_t damageEvents{};
    std::uint64_t queueBusy{};
    double lastRequestedX{};
    double lastRequestedY{};
    double lastObservedX{};
    double lastObservedY{};
    float startingHealth{};
    float lastHealth{};
    std::uint64_t vehicle{};
    std::uint64_t chest{};
};

class CannonNoSweepTravel {
  public:
    CannonNoSweepTravel();
    ~CannonNoSweepTravel();
    void configure(std::int32_t pid, std::uint64_t imageBase, bool enabled);
    void reset();
    CannonNoSweepStatus status() const { return status_.load(); }

  private:
    enum class Phase { Idle, Stopping, Moving, Verify };
    static void* threadEntry(void* context);
    void run();
    void tick(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now);
    void clearCycle();
    void fail(CannonNoSweepStatus status);
    bool acquireTarget(ProcessMemory& memory, std::uint64_t imageBase, std::chrono::steady_clock::time_point now);
    bool submit(ProcessMemory& memory, const char* owner, const char* function, std::uint64_t functionObject, std::uint32_t span, const void* arguments, std::size_t argumentBytes, Phase phase, std::chrono::steady_clock::time_point now);
    bool submitStop(ProcessMemory& memory, std::chrono::steady_clock::time_point now);
    bool submitStep(ProcessMemory& memory, std::chrono::steady_clock::time_point now);
    bool readState(ProcessMemory& memory, Overlay::Vector3& position, float& health, float& lastDamagedTime);

    std::atomic<bool> running_{true};
    OrbisPthread thread_{};
    bool threadStarted_{};
    std::mutex configMutex_;
    std::int32_t pid_{};
    std::uint64_t imageBase_{};
    bool enabled_{};
    std::atomic<CannonNoSweepStatus> status_{CannonNoSweepStatus::Off};
    std::optional<Agent::CannonTarget> target_;
    std::uint64_t locationFunction_{};
    std::uint64_t healthSet_{};
    Overlay::Vector3 requested_{};
    float startingHealth_{};
    float startingDamagedTime_{};
    Phase phase_{Phase::Idle};
    bool awaiting_{};
    bool latched_{};
    bool moved_{};
    unsigned successfulSteps_{};
    std::chrono::steady_clock::time_point deadline_{};
    std::chrono::steady_clock::time_point nextScan_{};
    std::chrono::steady_clock::time_point nextStep_{};
    std::chrono::steady_clock::time_point verifyAt_{};
    std::size_t scanOffset_{};
};

}

extern "C" __attribute__((visibility("default"))) Winshipping::Ps4::Shell::CannonNoSweepStats g_shellCannonNoSweepStats;
