#include "app/MenuSettings.hpp"

#include <cassert>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace {

std::string targetPath;
bool failMode;
bool failFileStat;
bool wrongFdMetadata;
bool wrongPathMetadata;
bool spoofExistingOwner;
unsigned tempPathStatCalls;
unsigned renameCalls;

std::string contents(const std::filesystem::path& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
}

void verifyOriginal(const std::filesystem::path& path, const std::string& expected) {
    assert(contents(path) == expected);
    struct stat metadata{};
    assert(stat(path.c_str(), &metadata) == 0);
    assert(metadata.st_uid == getuid() && metadata.st_gid == getgid() && (metadata.st_mode & 0777) == 0600);
    assert(renameCalls == 0);
    unsigned entries = 0;
    for (const auto& entry : std::filesystem::directory_iterator(path.parent_path())) {
        (void)entry;
        ++entries;
    }
    assert(entries == 1);
}

}

int winshipping_ps4_config_test_syscall3(long number, long first, long second, long third) {
    switch (number) {
        case 10: return unlink(reinterpret_cast<const char*>(first));
        case 95: return fsync(static_cast<int>(first));
        case 124:
            if (failMode) { errno = ENOSYS; return -1; }
            return fchmod(static_cast<int>(first), static_cast<mode_t>(second));
        case 128:
            ++renameCalls;
            return rename(reinterpret_cast<const char*>(first), reinterpret_cast<const char*>(second));
        case 188:
            if (failFileStat && targetPath == reinterpret_cast<const char*>(first)) { errno = EACCES; return -1; }
            if (stat(reinterpret_cast<const char*>(first), reinterpret_cast<struct stat*>(second)) != 0) return -1;
            if (spoofExistingOwner && targetPath == reinterpret_cast<const char*>(first)) ++reinterpret_cast<struct stat*>(second)->st_uid;
            if (std::string(reinterpret_cast<const char*>(first)).find(targetPath + ".tmp.") == 0 && wrongPathMetadata && ++tempPathStatCalls > 1) ++reinterpret_cast<struct stat*>(second)->st_uid;
            return 0;
        case 189:
            if (fstat(static_cast<int>(first), reinterpret_cast<struct stat*>(second)) != 0) return -1;
            if (wrongFdMetadata) ++reinterpret_cast<struct stat*>(second)->st_uid;
            return 0;
        default: (void)third; assert(false && "unexpected PS4 config syscall"); return -1;
    }
}

int main() {
    char directory[] = "/tmp/winshipping-ps4-config-io-XXXXXX";
    assert(mkdtemp(directory));
    const std::filesystem::path path = std::filesystem::path(directory) / "config.ini";
    targetPath = path.string();
    {
        std::ofstream original(path);
        original << "aim.enabled=false\n";
    }
    assert(chmod(path.c_str(), 0600) == 0);
    const std::string before = contents(path);
    MenuSettings settings;
    settings.boxes = false;
    std::string error;

    failMode = true;
    assert(!saveMenuSettingsAtomic(path, settings, error) && error.find("fchmod syscall 124") != std::string::npos);
    verifyOriginal(path, before);
    failMode = false;

    failFileStat = true;
    assert(!saveMenuSettingsAtomic(path, settings, error) && error.find("stat existing config") != std::string::npos);
    verifyOriginal(path, before);
    failFileStat = false;

    wrongFdMetadata = wrongPathMetadata = true;
    assert(!saveMenuSettingsAtomic(path, settings, error) && error.find("temporary config metadata mismatch") != std::string::npos);
    verifyOriginal(path, before);
    wrongPathMetadata = false;
    assert(saveMenuSettingsAtomic(path, settings, error));
    assert(renameCalls == 1 && contents(path).find("visuals.boxes=false") != std::string::npos);
    wrongFdMetadata = false;

    spoofExistingOwner = true;
    assert(saveMenuSettingsAtomic(path, settings, error));
    assert(renameCalls == 2 && contents(path).find("visuals.boxes=false") != std::string::npos);
    spoofExistingOwner = false;
    struct stat metadata{};
    assert(stat(path.c_str(), &metadata) == 0 && metadata.st_uid == getuid() && metadata.st_gid == getgid() && (metadata.st_mode & 0777) == 0600);
    assert(std::filesystem::remove_all(directory) == 2);
    return 0;
}
