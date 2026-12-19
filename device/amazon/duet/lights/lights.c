// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) lights HAL: single-channel frontlight via
// /sys/class/backlight/lm3630a_led/brightness (0..100).
#define LOG_TAG "lights.duet"

#include <errno.h>
#include <fcntl.h>
#include <hardware/hardware.h>
#include <hardware/lights.h>
#include <log/log.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char* kBacklightPath = "/sys/class/backlight/lm3630a_led/brightness";
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static int write_int(const char* path, int val) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    char buf[16];
    int n = snprintf(buf, sizeof(buf), "%d\n", val);
    ssize_t w = write(fd, buf, (size_t)n);
    int err = (w == n) ? 0 : -errno;
    close(fd);
    return err;
}

static int rgb_to_brightness(const struct light_state_t* state) {
    unsigned int c = state->color & 0x00ffffffu;
    unsigned int r = (c >> 16) & 0xffu;
    unsigned int g = (c >> 8) & 0xffu;
    unsigned int b = c & 0xffu;
    return (int)((77u * r + 150u * g + 29u * b) >> 8);
}

static int set_light_backlight(struct light_device_t* dev,
                               const struct light_state_t* state) {
    (void)dev;
    if (!state) return -EINVAL;
    int raw = rgb_to_brightness(state);  // 0..255
    int pct = (raw <= 0) ? 0 : (raw * 100 + 127) / 255;
    if (pct > 100) pct = 100;
    pthread_mutex_lock(&g_lock);
    int rc = write_int(kBacklightPath, pct);
    pthread_mutex_unlock(&g_lock);
    return rc;
}

static int set_light_noop(struct light_device_t* dev,
                          const struct light_state_t* state) {
    (void)dev;
    (void)state;
    return 0;
}

static int close_lights(struct hw_device_t* dev) {
    free(dev);
    return 0;
}

static int open_lights(const struct hw_module_t* module, const char* name,
                       struct hw_device_t** device) {
    int (*set_light)(struct light_device_t*, const struct light_state_t*) = NULL;
    if (!strcmp(name, LIGHT_ID_BACKLIGHT)) {
        set_light = set_light_backlight;
    } else if (!strcmp(name, LIGHT_ID_BATTERY) ||
               !strcmp(name, LIGHT_ID_NOTIFICATIONS) ||
               !strcmp(name, LIGHT_ID_ATTENTION)) {
        set_light = set_light_noop;
    } else {
        return -EINVAL;
    }

    struct light_device_t* dev = calloc(1, sizeof(*dev));
    if (!dev) return -ENOMEM;
    dev->common.tag = HARDWARE_DEVICE_TAG;
    dev->common.version = 0;
    dev->common.module = (struct hw_module_t*)module;
    dev->common.close = close_lights;
    dev->set_light = set_light;
    *device = (struct hw_device_t*)dev;
    return 0;
}

static struct hw_module_methods_t lights_methods = {
    .open = open_lights,
};

struct hw_module_t HAL_MODULE_INFO_SYM = {
    .tag = HARDWARE_MODULE_TAG,
    .version_major = 1,
    .version_minor = 0,
    .id = LIGHTS_HARDWARE_MODULE_ID,
    .name = "Kindle Oasis Lights HAL",
    .author = "Amazon Kindle Oasis Port",
    .methods = &lights_methods,
};
