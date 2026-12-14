#define _POSIX_C_SOURCE 200809L

#include "platform/ps4/mac/MacConfig.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct RandomFixture {
    unsigned calls;
    int fail;
} RandomFixture;

static int fixture_random(void *context, uint8_t *buffer, size_t length) {
    RandomFixture *fixture = (RandomFixture *)context;
    ++fixture->calls;
    if (fixture->fail) return -1;
    memset(buffer, 0xf1, length);
    return 0;
}

static void replace_config(const char *path, const char *text) {
    FILE *file = fopen(path, "w");
    assert(file);
    assert(fputs(text, file) >= 0);
    assert(fclose(file) == 0);
}

static void expect_rejected(const char *path, RandomFixture *random) {
    WinshippingMacAddress address;
    memset(&address, 0xaa, sizeof(address));
    const unsigned before = random->calls;
    assert(winshipping_mac_config_load_or_create(path, &address, fixture_random, random) == -1);
    assert(errno == EINVAL || errno == ELOOP || errno == ENOTDIR || errno == EISDIR);
    for (size_t index = 0; index < sizeof(address.bytes); ++index) assert(address.bytes[index] == 0);
    assert(random->calls == before);
}

int main(void) {
    char directory[] = "/tmp/winshipping-mac-config-XXXXXX";
    assert(mkdtemp(directory));
    char path[512];
    assert(snprintf(path, sizeof(path), "%s/mac.ini", directory) > 0);
    RandomFixture random = {0, 0};
    WinshippingMacAddress address;
    assert(winshipping_mac_config_load_or_create(path, &address, fixture_random, &random) == 0);
    assert(random.calls == 1);
    assert(address.bytes[0] == 0xf2);
    for (size_t index = 1; index < sizeof(address.bytes); ++index) assert(address.bytes[index] == 0xf1);
    struct stat metadata;
    assert(stat(path, &metadata) == 0 && S_ISREG(metadata.st_mode) && (metadata.st_mode & 0777) == 0600);
    FILE *file = fopen(path, "r");
    assert(file);
    char saved[96] = {0};
    assert(fread(saved, 1, sizeof(saved) - 1u, file) > 0);
    assert(fclose(file) == 0);
    assert(strcmp(saved, "[mac]\naddress=f2:f1:f1:f1:f1:f1\n") == 0);

    random.fail = 1;
    memset(&address, 0, sizeof(address));
    assert(winshipping_mac_config_load_or_create(path, &address, fixture_random, &random) == 0);
    assert(random.calls == 1 && address.bytes[0] == 0xf2);

    replace_config(path, "[mac]\naddress=00:00:00:00:00:00\n");
    expect_rejected(path, &random);
    replace_config(path, "[mac]\naddress=01:02:03:04:05:06\n");
    expect_rejected(path, &random);
    replace_config(path, "[mac]\naddress=00:02:03:04:05:06\n");
    expect_rejected(path, &random);
    replace_config(path, "[mac]\naddress=02:03:04:05:06:07\naddress=02:03:04:05:06:08\n");
    expect_rejected(path, &random);
    replace_config(path, "[mac]\naddress=02:03:04:05:06:ZZ\n");
    expect_rejected(path, &random);

    assert(unlink(path) == 0);
    assert(symlink("missing.ini", path) == 0);
    expect_rejected(path, &random);
    assert(unlink(path) == 0);

    random.fail = 1;
    memset(&address, 0xaa, sizeof(address));
    assert(winshipping_mac_config_load_or_create(path, &address, fixture_random, &random) == -1 && errno == EIO);
    assert(access(path, F_OK) != 0 && errno == ENOENT);
    for (size_t index = 0; index < sizeof(address.bytes); ++index) assert(address.bytes[index] == 0);

    char blocker[512];
    char blocked_path[512];
    assert(snprintf(blocker, sizeof(blocker), "%s/blocker", directory) > 0);
    assert(snprintf(blocked_path, sizeof(blocked_path), "%s/blocker/mac.ini", directory) > 0);
    replace_config(blocker, "blocker\n");
    random.fail = 0;
    expect_rejected(blocked_path, &random);
    assert(unlink(blocker) == 0);
    assert(rmdir(directory) == 0);
    return 0;
}
