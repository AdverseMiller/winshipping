#include "platform/linux/call/CallDeviceRecovery.hpp"

#include "platform/linux/call/CallProtocol.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace Winshipping::Linux::Call {
namespace {

bool deviceCommand(unsigned long command, CallDeviceSnapshot& snapshot, std::string& error) {
    error.clear();
    snapshot = {};
    const int device = open("/dev/winshipping_call_bp_probe", O_RDWR | O_CLOEXEC);
    if (device < 0) { error = std::string("open call device: ") + std::strerror(errno); return false; }
    ws_call_request request{};
    const int result = ioctl(device, command, &request);
    const int savedError = errno;
    close(device);
    if (result != 0) { error = std::string("call device ioctl: ") + std::strerror(savedError); return false; }
    if (request.abi_version != WSCALL_ABI_VERSION || request.abi_size != sizeof(request)) { error = "call driver ABI mismatch"; return false; }
    snapshot.tid = request.tid;
    snapshot.status = request.status;
    snapshot.stage = request.stage;
    snapshot.captureChecks = request.capture_checks;
    snapshot.restoreChecks = request.restore_checks;
    snapshot.sampleCount = request.sample_count;
    snapshot.entryHitNs = request.entry_hit_ns;
    snapshot.completedNs = request.completed_ns;
    snapshot.lastRip = request.last_rip;
    snapshot.lastSp = request.last_sp;
    return true;
}

}

const char* callStageName(std::uint32_t stage) {
    switch (stage) {
        case WS_CALL_IDLE: return "idle";
        case WS_CALL_QUEUED: return "queued";
        case WS_CALL_ENTER_QUEUED: return "enter_queued";
        case WS_CALL_RUNNING: return "running";
        case WS_CALL_RESTORE_QUEUED: return "restore_queued";
        case WS_CALL_DONE: return "done";
        case WS_CALL_STALLED: return "stalled";
        default: return "unknown";
    }
}

bool readCallDeviceStatus(CallDeviceSnapshot& snapshot, std::string& error) { return deviceCommand(WSCALL_STATUS, snapshot, error); }

bool retryStalledCall(CallDeviceSnapshot& snapshot, std::string& error) {
    CallDeviceSnapshot current{};
    if (!readCallDeviceStatus(current, error)) return false;
    if (current.stage != WS_CALL_STALLED) { error = "call is not stalled"; return false; }
    return deviceCommand(WSCALL_RETRY, snapshot, error);
}

}
