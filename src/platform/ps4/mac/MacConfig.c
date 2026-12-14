#include "MacConfig.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { MAC_FILE_LIMIT = 96, MAC_PATH_LIMIT = 2048 };

static int hex_digit(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

static int parse_address(const char *text, WinshippingMacAddress *output) {
    if (strlen(text) != 17u) { errno = EINVAL; return -1; }
    for (size_t index = 0; index < 6u; ++index) {
        const int high = hex_digit(text[index * 3u]);
        const int low = hex_digit(text[index * 3u + 1u]);
        if (high < 0 || low < 0 || (index < 5u && text[index * 3u + 2u] != ':')) { errno = EINVAL; return -1; }
        output->bytes[index] = (uint8_t)((high << 4) | low);
    }
    uint8_t any = 0;
    for (size_t index = 0; index < 6u; ++index) any |= output->bytes[index];
    if (!any || (output->bytes[0] & 3u) != 2u) { errno = EINVAL; return -1; }
    return 0;
}

static int parse_config(char *text, WinshippingMacAddress *output) {
    static const char prefix[] = "[mac]\naddress=";
    const size_t prefix_length = sizeof(prefix) - 1u;
    const size_t length = strlen(text);
    if (length != prefix_length + 17u && length != prefix_length + 18u) { errno = EINVAL; return -1; }
    if (memcmp(text, prefix, prefix_length) != 0) { errno = EINVAL; return -1; }
    if (length == prefix_length + 18u) {
        if (text[length - 1u] != '\n') { errno = EINVAL; return -1; }
        text[length - 1u] = '\0';
    }
    return parse_address(text + prefix_length, output);
}

/* Returns 1 for a valid existing file, 0 for absent, and -1 for any other state. */
static int load_existing(const char *path, WinshippingMacAddress *output) {
    int descriptor = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (descriptor < 0) return errno == ENOENT ? 0 : -1;
    struct stat metadata;
    if (fstat(descriptor, &metadata) != 0) {
        const int failure = errno;
        close(descriptor);
        errno = failure;
        return -1;
    }
    if (!S_ISREG(metadata.st_mode)) { close(descriptor); errno = EINVAL; return -1; }
    char text[MAC_FILE_LIMIT];
    size_t used = 0;
    while (used < sizeof(text) - 1u) {
        const ssize_t count = read(descriptor, text + used, sizeof(text) - 1u - used);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) {
            const int failure = errno;
            close(descriptor);
            errno = failure;
            return -1;
        }
        if (count == 0) break;
        used += (size_t)count;
    }
    if (used == sizeof(text) - 1u) {
        const int failure = EINVAL;
        close(descriptor);
        errno = failure;
        return -1;
    }
    if (close(descriptor) != 0) return -1;
    text[used] = '\0';
    if (memchr(text, '\0', used) != NULL || parse_config(text, output) != 0) { errno = EINVAL; return -1; }
    return 1;
}

static int ensure_parent_directory(const char *path) {
    const char *slash = strrchr(path, '/');
    if (!slash || slash == path) return 0;
    const size_t length = (size_t)(slash - path);
    char *directory = (char *)malloc(length + 1u);
    if (!directory) return -1;
    memcpy(directory, path, length);
    directory[length] = '\0';
    if (mkdir(directory, 0700) != 0 && errno != EEXIST) {
        const int failure = errno;
        free(directory);
        errno = failure;
        return -1;
    }
    struct stat metadata;
    const int result = lstat(directory, &metadata);
    const int failure = errno;
    free(directory);
    if (result != 0) { errno = failure; return -1; }
    if (!S_ISDIR(metadata.st_mode)) { errno = ENOTDIR; return -1; }
    return 0;
}

static int write_all(int descriptor, const char *data, size_t length) {
    size_t written = 0;
    while (written < length) {
        const ssize_t count = write(descriptor, data + written, length - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            if (count == 0) errno = EIO;
            return -1;
        }
        written += (size_t)count;
    }
    return 0;
}

static int persist_new(const char *path, const WinshippingMacAddress *address) {
    const int descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (descriptor < 0) return errno == EEXIST ? 0 : -1;
    char contents[48];
    const int size = snprintf(contents, sizeof(contents), "[mac]\naddress=%02x:%02x:%02x:%02x:%02x:%02x\n", address->bytes[0], address->bytes[1], address->bytes[2], address->bytes[3], address->bytes[4], address->bytes[5]);
    int failure = 0;
    if (size < 0 || (size_t)size >= sizeof(contents)) failure = EIO;
    if (!failure && fchmod(descriptor, 0600) != 0) failure = errno;
    if (!failure && write_all(descriptor, contents, (size_t)size) != 0) failure = errno;
    if (!failure && fsync(descriptor) != 0) failure = errno;
    if (close(descriptor) != 0 && !failure) failure = errno;
    if (failure) { errno = failure; return -1; }
    return 0;
}

int winshipping_mac_config_load_or_create(const char *path, WinshippingMacAddress *output, WinshippingMacRandomBytes random_bytes, void *context) {
    if (!output) { errno = EINVAL; return -1; }
    memset(output, 0, sizeof(*output));
    if (!path || !random_bytes || !*path) { errno = EINVAL; return -1; }
    const size_t path_length = strlen(path);
    if (path_length > MAC_PATH_LIMIT) { errno = ENAMETOOLONG; return -1; }
    const int existing = load_existing(path, output);
    if (existing == 1) return 0;
    if (existing < 0) { memset(output, 0, sizeof(*output)); return -1; }
    if (ensure_parent_directory(path) != 0) return -1;
    WinshippingMacAddress generated;
    if (random_bytes(context, generated.bytes, sizeof(generated.bytes)) != 0) { errno = EIO; return -1; }
    generated.bytes[0] = (uint8_t)((generated.bytes[0] & 0xfcu) | 0x02u);
    if (persist_new(path, &generated) != 0) return -1;
    if (load_existing(path, output) != 1) { memset(output, 0, sizeof(*output)); errno = EIO; return -1; }
    return 0;
}
