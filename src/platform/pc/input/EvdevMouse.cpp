#include "platform/pc/input/EvdevMouse.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <libvirt/libvirt.h>
#include <libvirt/virterror.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>

namespace {

std::string attribute(std::string_view tag, std::string_view name) {
    const std::size_t position = tag.find(std::string(" ") + std::string(name) + "=");
    if (position == std::string_view::npos) return {};
    const std::size_t quote = position + name.size() + 2;
    if (quote >= tag.size() || (tag[quote] != '\'' && tag[quote] != '"')) return {};
    const std::size_t end = tag.find(tag[quote], quote + 1);
    return end == std::string_view::npos ? std::string{} : std::string(tag.substr(quote + 1, end - quote - 1));
}

bool relativeMouse(int fd) {
    unsigned long bits[(REL_MAX / (sizeof(unsigned long) * 8)) + 1]{};
    if (ioctl(fd, EVIOCGBIT(EV_REL, sizeof(bits)), bits) < 0) return false;
    return (bits[REL_X / (sizeof(unsigned long) * 8)] & (1UL << (REL_X % (sizeof(unsigned long) * 8)))) != 0 && (bits[REL_Y / (sizeof(unsigned long) * 8)] & (1UL << (REL_Y % (sizeof(unsigned long) * 8)))) != 0;
}

std::string libvirtError() {
    const virErrorPtr error = virGetLastError();
    return error && error->message ? error->message : "could not read libvirt domain XML";
}

}

std::vector<std::string> evdevInputPaths(std::string_view xml) {
    std::vector<std::string> paths;
    std::size_t position{};
    while ((position = xml.find("<input", position)) != std::string_view::npos) {
        const std::size_t tagEnd = xml.find('>', position);
        if (tagEnd == std::string_view::npos) break;
        const std::string_view inputTag = xml.substr(position, tagEnd - position + 1);
        position = tagEnd + 1;
        if (attribute(inputTag, "type") != "evdev") continue;
        const std::size_t inputEnd = xml.find("</input>", position);
        if (inputEnd == std::string_view::npos) break;
        const std::string_view body = xml.substr(position, inputEnd - position);
        const std::size_t source = body.find("<source");
        if (source != std::string_view::npos) {
            const std::size_t sourceEnd = body.find('>', source);
            if (sourceEnd != std::string_view::npos) {
                const std::string path = attribute(body.substr(source, sourceEnd - source + 1), "dev");
                if (!path.empty()) paths.push_back(path);
            }
        }
        position = inputEnd + 8;
    }
    return paths;
}

EvdevMouse::~EvdevMouse() { if (fd_ >= 0) close(fd_); }

bool EvdevMouse::openForDomain(const std::string& domainName, const std::optional<std::string>& preferredPath, std::string& error) {
    error.clear();
    if (fd_ >= 0) return true;
    std::vector<std::string> paths;
    virConnectPtr connection = virConnectOpen("qemu:///system");
    if (!connection) {
        error = libvirtError();
        return false;
    }
    virDomainPtr domain = virDomainLookupByName(connection, domainName.c_str());
    if (!domain) {
        error = libvirtError();
        virConnectClose(connection);
        return false;
    }
    char* xml = virDomainGetXMLDesc(domain, 0);
    if (xml) paths = evdevInputPaths(xml);
    else error = libvirtError();
    std::free(xml);
    virDomainFree(domain);
    virConnectClose(connection);
    if (!error.empty()) return false;
    if (preferredPath) {
        if (std::find(paths.begin(), paths.end(), *preferredPath) == paths.end()) {
            error = "--mouse-evdev must name an evdev input configured in the VM";
            return false;
        }
        paths.assign(1, *preferredPath);
    }
    int matchedFd = -1;
    std::string matchedPath;
    for (const std::string& path : paths) {
        const int candidate = open(path.c_str(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
        if (candidate < 0) continue;
        if (!relativeMouse(candidate)) {
            close(candidate);
            continue;
        }
        if (matchedFd >= 0) {
            close(candidate);
            close(matchedFd);
            error = "multiple relative evdev mice are configured; select one with --mouse-evdev";
            return false;
        }
        matchedFd = candidate;
        matchedPath = path;
    }
    if (matchedFd < 0) {
        error = preferredPath ? "selected mouse evdev path is unavailable or lacks REL_X/REL_Y: " + *preferredPath : "domain has no accessible relative evdev mouse";
        return false;
    }
    fd_ = matchedFd;
    path_ = std::move(matchedPath);
    return true;
}

bool EvdevMouse::sendRelative(int x, int y, std::string& error) {
    error.clear();
    if (x == 0 && y == 0) return true;
    if (fd_ < 0 || x < -127 || x > 127 || y < -127 || y > 127) {
        error = "mouse evdev device is unavailable or movement exceeds the HID range";
        return false;
    }
    if (ioctl(fd_, EVIOCGRAB, 1) == 0) {
        if (ioctl(fd_, EVIOCGRAB, 0) != 0) {
            error = "could not release temporary mouse grab: " + std::string(std::strerror(errno));
            close(fd_);
            fd_ = -1;
            path_.clear();
            return false;
        }
        error = "guest has not grabbed the host mouse; refusing to move the host pointer";
        return false;
    }
    if (errno != EBUSY) {
        error = "could not verify guest mouse grab: " + std::string(std::strerror(errno));
        return false;
    }
    input_event events[3]{};
    events[0].type = EV_REL;
    events[0].code = REL_X;
    events[0].value = x;
    events[1].type = EV_REL;
    events[1].code = REL_Y;
    events[1].value = y;
    events[2].type = EV_SYN;
    events[2].code = SYN_REPORT;
    const ssize_t written = write(fd_, events, sizeof(events));
    if (written != static_cast<ssize_t>(sizeof(events))) {
        const int writeError = errno;
        error = written < 0 ? "could not write relative mouse events: " + std::string(std::strerror(writeError)) : "short relative mouse event write";
        if (written < 0 && writeError == ENODEV) {
            close(fd_);
            fd_ = -1;
            path_.clear();
        }
        return false;
    }
    return true;
}
