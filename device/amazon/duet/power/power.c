// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) Power HAL. Linux 6.12 runs the ondemand governor, which
// takes no hints; the HAL is kept so the framework finds a power service.
#define LOG_TAG "power.duet"

#include <hardware/hardware.h>
#include <hardware/power.h>

static void power_init(struct power_module* module) {
    (void)module;
}

// ondemand has no boost or tunables to switch, so hints are accepted and ignored.
static void power_set_interactive(struct power_module* module, int on) {
    (void)module;
    (void)on;
}

static void power_hint(struct power_module* module, power_hint_t hint, void* data) {
    (void)module;
    (void)hint;
    (void)data;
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
