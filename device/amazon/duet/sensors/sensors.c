/* SPDX-License-Identifier: Apache-2.0 */
/*
 * The Oasis 1's accelerometer, a Bosch BMA222E, on the 4.9 kernel's mainline
 * bmc150 IIO driver (probe/imx6sl-duet-probe.dts, i2c3 0x18).
 *
 * Samples are read from the IIO device's sysfs files (in_accel_{x,y,z}_raw,
 * in_accel_scale), which are world-readable; the driver powers the chip up for
 * each read through runtime PM, so there is no enable or delay file to drive.
 *
 * The raw axes are the chip's. The 8.1 port measured Bosch's placement P7 for
 * the chip under this panel on the 3.0 driver's unremapped axes (2026-11-30),
 * set as ro.vendor.duet.accel.place; debug.duet.accel.place overrides it.
 */

#define _GNU_SOURCE /* pipe2 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <cutils/properties.h>
#include <hardware/hardware.h>
#include <hardware/sensors.h>
#include <log/log.h>

#define IIO_DIR "/sys/bus/iio/devices/"
#define IIO_NAME "bma222e"
#define ACC_HANDLE 1
#define MIN_DELAY_MS 20
#define MAX_DELAY_MS 200

/* bst_axis_remap_tab_dft in the driver: target axis i = sign[i] * source[src[i]]. */
static const struct { int src[3]; int sign[3]; } places[8] = {
    {{0, 1, 2}, { 1,  1,  1}}, {{1, 0, 2}, { 1, -1,  1}},
    {{0, 1, 2}, {-1, -1,  1}}, {{1, 0, 2}, {-1,  1,  1}},
    {{0, 1, 2}, {-1,  1, -1}}, {{1, 0, 2}, {-1, -1, -1}},
    {{0, 1, 2}, { 1, -1, -1}}, {{1, 0, 2}, { 1,  1, -1}},
};

static struct sensor_t accel = {
    .name = "BMA2x2 3-axis Accelerometer",
    .vendor = "Bosch Sensortec",
    .version = 1,
    .handle = ACC_HANDLE,
    .type = SENSOR_TYPE_ACCELEROMETER,
    .maxRange = 2.0f * GRAVITY_EARTH,
    .resolution = GRAVITY_EARTH / 1024.0f,
    .power = 0.13f,
    .minDelay = MIN_DELAY_MS * 1000,
    .stringType = SENSOR_STRING_TYPE_ACCELEROMETER,
    .maxDelay = MAX_DELAY_MS * 1000,
    .flags = SENSOR_FLAG_CONTINUOUS_MODE,
};

struct accel_device {
    sensors_poll_device_1_t device;
    pthread_mutex_t lock;
    int wake[2];
    int enabled;
    int delay_ms;
    int pending_flushes;
    float scale; /* m/s^2 per LSB */
    int place;
};

static char acc_dir[96];

static int read_text(const char *name, char *buf, size_t size) {
    int fd = open(name, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    ssize_t n = read(fd, buf, size - 1);
    int err = errno;
    close(fd);
    if (n < 0) return -err;
    buf[n] = '\0';
    return 0;
}

static int find_iio(void) {
    DIR *d = opendir(IIO_DIR);
    if (!d) return -errno;
    struct dirent *e;
    int found = -ENODEV;
    while ((e = readdir(d)) != NULL) {
        char path[96], name[32];
        if (strncmp(e->d_name, "iio:device", 10) != 0) continue;
        snprintf(path, sizeof(path), IIO_DIR "%s/name", e->d_name);
        if (read_text(path, name, sizeof(name)) != 0) continue;
        name[strcspn(name, "\n")] = '\0';
        if (strcmp(name, IIO_NAME) != 0) continue;
        snprintf(acc_dir, sizeof(acc_dir), IIO_DIR "%s/", e->d_name);
        found = 0;
        break;
    }
    closedir(d);
    return found;
}

static int read_acc(const char *file, char *buf, size_t size) {
    char path[128];
    snprintf(path, sizeof(path), "%s%s", acc_dir, file);
    return read_text(path, buf, size);
}

static int current_place(void) {
    char value[PROPERTY_VALUE_MAX];
    if (property_get("debug.duet.accel.place", value, NULL) <= 0)
        property_get("ro.vendor.duet.accel.place", value, "0");
    int place = atoi(value);
    return place >= 0 && place < 8 ? place : 0;
}

static void wake_poll(struct accel_device *dev) {
    char c = 0;
    if (write(dev->wake[1], &c, 1) < 0 && errno != EAGAIN)
        ALOGW("wake: %s", strerror(errno));
}

static int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int set_delay_locked(struct accel_device *dev, int64_t ns) {
    int ms = (int)(ns / 1000000);
    if (ms < MIN_DELAY_MS) ms = MIN_DELAY_MS;
    if (ms > MAX_DELAY_MS) ms = MAX_DELAY_MS;
    dev->delay_ms = ms;
    return 0;
}

static int accel_activate(struct sensors_poll_device_t *d, int handle, int enabled) {
    struct accel_device *dev = (struct accel_device *)d;
    if (handle != ACC_HANDLE) return -EINVAL;
    pthread_mutex_lock(&dev->lock);
    if (enabled) dev->place = current_place();
    dev->enabled = enabled != 0;
    pthread_mutex_unlock(&dev->lock);
    wake_poll(dev);
    return 0;
}

static int accel_set_delay(struct sensors_poll_device_t *d, int handle, int64_t ns) {
    struct accel_device *dev = (struct accel_device *)d;
    if (handle != ACC_HANDLE) return -EINVAL;
    pthread_mutex_lock(&dev->lock);
    int err = set_delay_locked(dev, ns);
    pthread_mutex_unlock(&dev->lock);
    wake_poll(dev);
    return err;
}

static int accel_batch(struct sensors_poll_device_1 *d, int handle, int flags,
                       int64_t period_ns, int64_t timeout) {
    (void)flags;
    (void)timeout;
    return accel_set_delay((struct sensors_poll_device_t *)d, handle, period_ns);
}

static int accel_flush(struct sensors_poll_device_1 *d, int handle) {
    struct accel_device *dev = (struct accel_device *)d;
    if (handle != ACC_HANDLE) return -EINVAL;
    pthread_mutex_lock(&dev->lock);
    int enabled = dev->enabled;
    if (enabled) dev->pending_flushes++;
    pthread_mutex_unlock(&dev->lock);
    if (!enabled) return -EINVAL;
    wake_poll(dev);
    return 0;
}

static int accel_poll(struct sensors_poll_device_t *d, sensors_event_t *data, int count) {
    struct accel_device *dev = (struct accel_device *)d;
    if (count < 1) return -EINVAL;
    for (;;) {
        pthread_mutex_lock(&dev->lock);
        if (dev->pending_flushes > 0) {
            dev->pending_flushes--;
            pthread_mutex_unlock(&dev->lock);
            memset(data, 0, sizeof(*data));
            data->version = META_DATA_VERSION;
            data->type = SENSOR_TYPE_META_DATA;
            data->meta_data.what = META_DATA_FLUSH_COMPLETE;
            data->meta_data.sensor = ACC_HANDLE;
            return 1;
        }
        int enabled = dev->enabled;
        int timeout = enabled ? dev->delay_ms : -1;
        pthread_mutex_unlock(&dev->lock);

        struct pollfd pfd = { .fd = dev->wake[0], .events = POLLIN };
        int n = poll(&pfd, 1, timeout);
        if (n < 0 && errno != EINTR) return -errno;
        if (n > 0) {
            char drain[16];
            while (read(dev->wake[0], drain, sizeof(drain)) > 0) {}
            continue;
        }
        if (n != 0 || !enabled) continue;

        static const char *const axes[3] = {"in_accel_x_raw", "in_accel_y_raw", "in_accel_z_raw"};
        char buf[32];
        int raw[3], ok = 1;
        for (int i = 0; i < 3 && ok; i++)
            ok = read_acc(axes[i], buf, sizeof(buf)) == 0 && sscanf(buf, "%d", &raw[i]) == 1;
        if (!ok) continue;
        pthread_mutex_lock(&dev->lock);
        int place = dev->place;
        int still_enabled = dev->enabled;
        pthread_mutex_unlock(&dev->lock);
        if (!still_enabled) continue;

        memset(data, 0, sizeof(*data));
        data->version = sizeof(*data);
        data->sensor = ACC_HANDLE;
        data->type = SENSOR_TYPE_ACCELEROMETER;
        data->timestamp = now_ns();
        for (int i = 0; i < 3; i++)
            data->acceleration.v[i] =
                    places[place].sign[i] * raw[places[place].src[i]] * dev->scale;
        data->acceleration.status = SENSOR_STATUS_ACCURACY_MEDIUM;
        return 1;
    }
}

static int accel_close(struct hw_device_t *d) {
    struct accel_device *dev = (struct accel_device *)d;
    close(dev->wake[0]);
    close(dev->wake[1]);
    pthread_mutex_destroy(&dev->lock);
    free(dev);
    return 0;
}

static int sensors_list(struct sensors_module_t *module, struct sensor_t const **list) {
    (void)module;
    /* No sensor when the driver did not find the chip (or is not this kernel's). */
    if (find_iio() != 0) {
        *list = NULL;
        return 0;
    }
    *list = &accel;
    return 1;
}

static int accel_open(const struct hw_module_t *module, const char *id, struct hw_device_t **out) {
    if (strcmp(id, SENSORS_HARDWARE_POLL) != 0) return -EINVAL;
    struct accel_device *dev = calloc(1, sizeof(*dev));
    if (!dev) return -ENOMEM;
    if (pipe2(dev->wake, O_CLOEXEC | O_NONBLOCK) != 0) {
        int err = -errno;
        free(dev);
        return err;
    }
    pthread_mutex_init(&dev->lock, NULL);
    dev->delay_ms = MAX_DELAY_MS;
    char buf[32];
    if (find_iio() != 0 || read_acc("in_accel_scale", buf, sizeof(buf)) != 0) {
        close(dev->wake[0]);
        close(dev->wake[1]);
        free(dev);
        return -ENODEV;
    }
    /* m/s^2 per LSB; the range is +-2 g after the driver's probe. */
    dev->scale = strtof(buf, NULL);
    accel.resolution = dev->scale;
    dev->place = current_place();

    dev->device.common.tag = HARDWARE_DEVICE_TAG;
    dev->device.common.version = SENSORS_DEVICE_API_VERSION_1_3;
    dev->device.common.module = (struct hw_module_t *)module;
    dev->device.common.close = accel_close;
    dev->device.activate = accel_activate;
    dev->device.setDelay = accel_set_delay;
    dev->device.poll = accel_poll;
    dev->device.batch = accel_batch;
    dev->device.flush = accel_flush;
    *out = &dev->device.common;
    ALOGI("accelerometer %s: %f m/s^2 per LSB, place %d", acc_dir, dev->scale, dev->place);
    return 0;
}

static struct hw_module_methods_t sensors_methods = {
    .open = accel_open,
};

struct sensors_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = SENSORS_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = SENSORS_HARDWARE_MODULE_ID,
        .name = "Kindle Oasis 1 sensors",
        .author = "Kindle Oasis 1 port",
        .methods = &sensors_methods,
    },
    .get_sensors_list = sensors_list,
};
