// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) Power HAL: boosts interactive governor on page turns,
// touch interactions, and app launches.
#define LOG_TAG "power.duet"

#include <errno.h>
#include <fcntl.h>
#include <hardware/hardware.h>
#include <hardware/power.h>
#include <log/log.h>
#include <string.h>
#include <unistd.h>

static void sysfs_write(const char* path, const char* s) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return;
    (void)write(fd, s, strlen(s));
    close(fd);
}

static void power_init(struct power_module* module) {
    (void)module;
}

static void power_set_interactive(struct power_module* module, int on) {
    (void)module;
    sysfs_write("/sys/devices/system/cpu/cpufreq/interactive/go_hispeed_load",
                on ? "75" : "99");
    sysfs_write("/sys/devices/system/cpu/cpufreq/interactive/target_loads",
                on ? "75" : "95");
}

static void power_hint(struct power_module* module, power_hint_t hint, void* data) {
    (void)module;
    (void)data;
    switch (hint) {
        case POWER_HINT_INTERACTION:
        case POWER_HINT_LAUNCH:
            sysfs_write("/sys/devices/system/cpu/cpufreq/interactive/boostpulse", "1");
            break;
        default:
            break;
    }
}

static struct hw_module_methods_t power_methods = {
    .open = NULL,
};

struct power_module HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = POWER_MODULE_API_VERSION_0_2,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = POWER_HARDWARE_MODULE_ID,
        .name = "Kindle Oasis Power HAL",
        .author = "Amazon Kindle Oasis Port",
        .methods = &power_methods,
    },
    .init = power_init,
    .setInteractive = power_set_interactive,
    .powerHint = power_hint,
};
