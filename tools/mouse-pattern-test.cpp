#include "platform/pc/input/EvdevMouse.hpp"
#include "input/MouseMotion.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

constexpr auto TickInterval = std::chrono::microseconds(2778);
constexpr auto PhasePause = std::chrono::milliseconds(180);
constexpr int TicksPerPhase = 180;
constexpr double DegreesPerCount = 0.05;
constexpr double Smoothing = 34.0;

struct Target {
    int x;
    int y;
};

struct Sample {
    long long elapsedNs;
    int phase;
    int dx;
    int dy;
    long long writeNs;
};

volatile std::sig_atomic_t stopRequested{};

void requestStop(int) { stopRequested = 1; }

bool send(EvdevMouse& mouse, int x, int y, int phase, std::chrono::steady_clock::time_point started, std::vector<Sample>& samples, int& totalX, int& totalY) {
    if (x == 0 && y == 0) return true;
    const auto before = std::chrono::steady_clock::now();
    std::string error;
    if (!mouse.sendRelative(x, y, error)) {
        std::cerr << "mouse send failed: " << error << '\n';
        return false;
    }
    const auto after = std::chrono::steady_clock::now();
    samples.push_back({std::chrono::duration_cast<std::chrono::nanoseconds>(before - started).count(), phase, x, y, std::chrono::duration_cast<std::chrono::nanoseconds>(after - before).count()});
    totalX += x;
    totalY += y;
    return true;
}

bool save(FILE* stream, const std::vector<Sample>& samples) {
    bool okay = std::fprintf(stream, "elapsed_ns,phase,dx,dy,write_ns\n") >= 0;
    for (const Sample& sample : samples) {
        if (std::fprintf(stream, "%lld,%d,%d,%d,%lld\n", sample.elapsedNs, sample.phase, sample.dx, sample.dy, sample.writeNs) < 0) okay = false;
    }
    if (std::fclose(stream) != 0) okay = false;
    return okay;
}

}

int main(int argc, char** argv) {
    if (argc != 3 || std::string_view(argv[1]) != "--output") {
        std::cerr << "usage: " << argv[0] << " --output FILE\n";
        return 2;
    }
    EvdevMouse mouse;
    std::string error;
    if (!mouse.openForDomain("win-gaming", std::nullopt, error)) {
        std::cerr << "could not open VM mouse: " << error << '\n';
        return 1;
    }
    const int output = open(argv[2], O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (output < 0) {
        std::cerr << "could not create " << argv[2] << ": " << std::strerror(errno) << '\n';
        return 1;
    }
    FILE* stream = fdopen(output, "w");
    if (!stream) {
        std::cerr << "could not prepare output stream: " << std::strerror(errno) << '\n';
        close(output);
        return 1;
    }
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);
    const std::array<Target, 9> targets{{{160, 60}, {-80, 40}, {120, -40}, {-120, -60}, {140, 55}, {-100, -25}, {100, 35}, {-90, -50}, {0, 0}}};
    std::vector<Sample> samples;
    samples.reserve(targets.size() * TicksPerPhase + 4);
    MouseMotion motion;
    int totalX = 0;
    int totalY = 0;
    bool sentOkay = true;
    const auto started = std::chrono::steady_clock::now();
    std::cout << "mouse pattern starting on " << mouse.path() << "; approximately six seconds, then return to origin" << std::endl;
    for (std::size_t phase = 0; phase < targets.size() && sentOkay && !stopRequested; ++phase) {
        motion.reset();
        for (int tick = 0; tick < TicksPerPhase && !stopRequested; ++tick) {
            const double pitch = -(targets[phase].y - totalY) * DegreesPerCount / Smoothing;
            const double yaw = (targets[phase].x - totalX) * DegreesPerCount / Smoothing;
            const MouseCounts counts = motion.step(pitch, yaw, DegreesPerCount);
            if (!send(mouse, counts.x, counts.y, static_cast<int>(phase), started, samples, totalX, totalY)) {
                sentOkay = false;
                break;
            }
            std::this_thread::sleep_for(TickInterval);
        }
        if (phase + 1 < targets.size() && !stopRequested) std::this_thread::sleep_for(PhasePause);
    }
    if (sentOkay) {
        int correctionX = -totalX;
        int correctionY = -totalY;
        while (correctionX != 0 || correctionY != 0) {
            const int x = std::max(-127, std::min(127, correctionX));
            const int y = std::max(-127, std::min(127, correctionY));
            if (!send(mouse, x, y, static_cast<int>(targets.size()), started, samples, totalX, totalY)) {
                sentOkay = false;
                break;
            }
            correctionX -= x;
            correctionY -= y;
            std::this_thread::sleep_for(TickInterval);
        }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    if (!save(stream, samples)) {
        std::cerr << "could not save mouse pattern log\n";
        return 1;
    }
    std::cout << "mouse pattern complete: sent=" << samples.size() << " net_counts=(" << totalX << ',' << totalY << ") output=" << argv[2] << '\n';
    return sentOkay && !stopRequested && samples.size() >= 100 && totalX == 0 && totalY == 0 ? 0 : 1;
}
