#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <csignal>

namespace {

constexpr std::array<std::uint8_t, 71> ExpectedDescriptor{0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x09, 0x01, 0xa1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x05, 0x81, 0x02, 0x95, 0x03, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x00, 0x80, 0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02, 0x81, 0x06, 0x09, 0x38, 0x15, 0x80, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06, 0x05, 0x0c, 0x0a, 0x38, 0x02, 0x95, 0x01, 0x81, 0x06, 0xc0, 0xc0};

volatile std::sig_atomic_t stopRequested{};

void requestStop(int) { stopRequested = 1; }

struct Motion {
    int x{};
    int y{};
};

Motion decodeReport(const std::array<std::uint8_t, 7>& report) {
    const std::uint16_t unsignedX = static_cast<std::uint16_t>(report[1]) | (static_cast<std::uint16_t>(report[2]) << 8);
    const std::uint16_t unsignedY = static_cast<std::uint16_t>(report[3]) | (static_cast<std::uint16_t>(report[4]) << 8);
    const int x = unsignedX < 0x8000 ? unsignedX : static_cast<int>(unsignedX) - 0x10000;
    const int y = unsignedY < 0x8000 ? unsignedY : static_cast<int>(unsignedY) - 0x10000;
    return {x, y};
}

bool descriptorMatches(const std::string& device, std::string& error) {
    const std::filesystem::path path(device);
    const std::string name = path.filename().string();
    if (path.parent_path() != "/dev" || name.rfind("hidraw", 0) != 0 || name.size() <= 6 || name.find_first_not_of("0123456789", 6) != std::string::npos) {
        error = "device must be an explicit /dev/hidrawN path";
        return false;
    }
    const std::filesystem::path descriptorPath = std::filesystem::path("/sys/class/hidraw") / name / "device/report_descriptor";
    std::ifstream input(descriptorPath, std::ios::binary);
    if (!input) {
        error = "could not read HID report descriptor for " + device;
        return false;
    }
    const std::string bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (bytes.size() != ExpectedDescriptor.size()) {
        error = "mouse HID report layout changed; refusing to decode raw reports";
        return false;
    }
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        if (static_cast<std::uint8_t>(bytes[index]) == ExpectedDescriptor[index]) continue;
        error = "mouse HID report layout changed; refusing to decode raw reports";
        return false;
    }
    return true;
}

std::optional<unsigned> parseDuration(std::string_view value) {
    if (value.empty() || value.find_first_not_of("0123456789") != std::string_view::npos) return std::nullopt;
    try {
        const unsigned long parsed = std::stoul(std::string(value));
        if (parsed >= 1 && parsed <= 300) return static_cast<unsigned>(parsed);
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

bool selfTest() {
    const Motion sample = decodeReport({0, 0xfe, 0xff, 0x03, 0x00, 0, 0});
    const Motion limit = decodeReport({0, 0x00, 0x80, 0xff, 0x7f, 0, 0});
    return sample.x == -2 && sample.y == 3 && limit.x == -32768 && limit.y == 32767;
}

}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--self-test") {
        if (!selfTest()) return 1;
        std::cout << "mouse HID report decoder passed\n";
        return 0;
    }
    std::string device;
    std::string outputPath;
    unsigned durationSeconds = 120;
    for (int index = 1; index < argc; ++index) {
        const std::string_view option(argv[index]);
        if (option == "--device" && index + 1 < argc) device = argv[++index];
        else if (option == "--output" && index + 1 < argc) outputPath = argv[++index];
        else if (option == "--duration" && index + 1 < argc) {
            const auto parsed = parseDuration(argv[++index]);
            if (!parsed) {
                std::cerr << "--duration must be 1 through 300 seconds\n";
                return 2;
            }
            durationSeconds = *parsed;
        } else {
            std::cerr << "usage: " << argv[0] << " --device /dev/hidrawN --output FILE [--duration SECONDS]\n";
            return 2;
        }
    }
    if (device.empty() || outputPath.empty()) {
        std::cerr << "usage: " << argv[0] << " --device /dev/hidrawN --output FILE [--duration SECONDS]\n";
        return 2;
    }
    std::string error;
    if (!descriptorMatches(device, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    const int input = open(device.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (input < 0) {
        std::cerr << "could not open " << device << ": " << std::strerror(errno) << '\n';
        return 1;
    }
    const int output = open(outputPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (output < 0) {
        std::cerr << "could not create " << outputPath << ": " << std::strerror(errno) << '\n';
        close(input);
        return 1;
    }
    FILE* stream = fdopen(output, "w");
    if (!stream) {
        std::cerr << "could not open capture output stream\n";
        close(output);
        close(input);
        return 1;
    }
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
    std::fprintf(stream, "elapsed_ns,dx,dy\n");
    std::fflush(stream);
    const auto started = std::chrono::steady_clock::now();
    std::uint64_t reports{};
    std::uint64_t movements{};
    bool captureOkay = true;
    std::cout << "capture ready: move the mouse for up to " << durationSeconds << " seconds; output=" << outputPath << std::endl;
    while (!stopRequested && std::chrono::steady_clock::now() - started < std::chrono::seconds(durationSeconds)) {
        pollfd request{input, POLLIN, 0};
        const int ready = poll(&request, 1, 200);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (request.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            std::cerr << "raw mouse device stopped during capture\n";
            captureOkay = false;
            break;
        }
        if (ready == 0) continue;
        std::array<std::uint8_t, 64> buffer{};
        const ssize_t count = read(input, buffer.data(), buffer.size());
        if (count < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        if (count != 7) {
            std::cerr << "unexpected raw mouse report size: " << count << '\n';
            captureOkay = false;
            break;
        }
        ++reports;
        std::array<std::uint8_t, 7> report{};
        std::copy_n(buffer.begin(), report.size(), report.begin());
        const Motion motion = decodeReport(report);
        if (motion.x == 0 && motion.y == 0) continue;
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count();
        if (std::fprintf(stream, "%lld,%d,%d\n", static_cast<long long>(elapsed), motion.x, motion.y) < 0) {
            std::cerr << "could not write mouse capture\n";
            captureOkay = false;
            break;
        }
        ++movements;
        if (movements % 128 == 0) std::fflush(stream);
    }
    std::fflush(stream);
    const bool outputOkay = std::ferror(stream) == 0;
    const bool closeOkay = std::fclose(stream) == 0;
    close(input);
    std::cout << "capture complete: reports=" << reports << " movements=" << movements << " output=" << outputPath << '\n';
    return captureOkay && outputOkay && closeOkay && movements > 0 ? 0 : 1;
}
