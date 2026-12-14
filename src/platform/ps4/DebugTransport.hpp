#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Winshipping::Ps4 {

struct ProcessInfo {
    std::uint32_t pid{};
    std::string name;
    std::string titleId;
    std::string version;
};

struct MemoryMap {
    std::uint64_t begin{};
    std::uint64_t end{};
    std::uint64_t offset{};
    std::uint16_t protection{};
    std::string name;
};

class DebugTransport {
  public:
    DebugTransport() = default;
    DebugTransport(const DebugTransport&) = delete;
    DebugTransport& operator=(const DebugTransport&) = delete;
    ~DebugTransport();

    bool connectTo(const std::string& host, std::uint16_t port, std::string& error);
    bool foreground(ProcessInfo& process, std::string& error);
    bool processInfo(std::uint32_t pid, ProcessInfo& process, std::string& error);
    bool processList(std::vector<ProcessInfo>& processes, std::string& error);
    bool maps(std::uint32_t pid, std::vector<MemoryMap>& maps, std::string& error);
    bool read(std::uint32_t pid, std::uint64_t address, void* output, std::size_t size, std::string& error);
    void disconnect();

  private:
    bool sendExact(const void* source, std::size_t size, std::string& error);
    bool receiveExact(void* target, std::size_t size, std::string& error);
    bool request(std::uint32_t command, const void* body, std::uint32_t size, std::string& error);
    bool status(std::string& error);
    void closeSocket();

    int socket_{-1};
    std::mutex mutex_;
};

}
