#include "app/MenuSettings.hpp"

#include <cstdlib>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

std::filesystem::path defaultMenuSettingsPath() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::filesystem::path(xdg) / "winshipping" / "config.ini";
    if (geteuid() == 0) {
        struct stat executable{};
        if (stat("/proc/self/exe", &executable) == 0 && executable.st_uid != 0) {
            const struct passwd* owner = getpwuid(executable.st_uid);
            if (owner && owner->pw_dir && *owner->pw_dir) return std::filesystem::path(owner->pw_dir) / ".config" / "winshipping" / "config.ini";
        }
    }
    const char* home = std::getenv("HOME");
    if (home && *home) return std::filesystem::path(home) / ".config" / "winshipping" / "config.ini";
    return {};
}
