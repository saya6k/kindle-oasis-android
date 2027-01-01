// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) health HAL (AIDL):
//  1. Suppresses false "Charging" / AC-online status when the battery cover
//     ("soda") is attached without an external USB cable.
//  2. Publishes the cover's level for the status bar. Android's own level is the
//     main cell's: once that is empty the Kindle goes off, whatever the cover holds.
#define LOG_TAG "android.hardware.health-service.duet"

#include <cstdio>
#include <memory>

#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android/binder_interface_utils.h>
#include <health-impl/HalHealthLoop.h>
#include <health-impl/Health.h>
#include <health/utils.h>

using aidl::android::hardware::health::BatteryStatus;
using aidl::android::hardware::health::HalHealthLoop;
using aidl::android::hardware::health::Health;
using aidl::android::hardware::health::HealthInfo;

namespace {

long readLong(const char* path) {
    FILE* f = std::fopen(path, "re");
    if (!f) return -1;
    long val = -1;
    if (std::fscanf(f, "%ld", &val) != 1) val = -1;
    std::fclose(f);
    return val;
}

class DuetHealth : public Health {
  public:
    DuetHealth(std::string_view instance, std::unique_ptr<healthd_config>&& config)
        : Health(instance, std::move(config)) {}

  protected:
    void UpdateHealthInfo(HealthInfo* info) override {
        long docked = readLong("/sys/devices/soc0/soda/soda_dock_sts");
        if (docked < 0) docked = readLong("/sys/devices/platform/soda/soda_dock_sts");
        long usbConn = readLong("/sys/devices/soc0/soda/soda_usb_charger_conn");
        if (usbConn < 0) usbConn = readLong("/sys/devices/platform/soda/soda_usb_charger_conn");

        // Battery cover attached with no external USB power: the cover tops up
        // the main cell, but the combined device is discharging. Never show
        // "Charging" unless external USB power is connected.
        if (docked == 1 && usbConn == 0) {
            info->chargerAcOnline = false;
            info->chargerUsbOnline = false;
            info->chargerWirelessOnline = false;
            if (info->batteryStatus == BatteryStatus::CHARGING ||
                info->batteryStatus == BatteryStatus::FULL) {
                info->batteryStatus = BatteryStatus::DISCHARGING;
            }
        }

        // docked, external power, main cell %, cover %
        const long coverLevel = readLong("/sys/class/power_supply/soda_fg/capacity");
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%d,%d,%d,%ld", docked == 1, usbConn == 1,
                      static_cast<int>(info->batteryLevel), docked == 1 ? coverLevel : -1L);
        android::base::SetProperty("vendor.kindle.battery.status", buf);

        // An empty main cell shuts Android down, but not while the cover can fill it.
        if (docked == 1 && coverLevel > 5 && info->batteryLevel < 1) info->batteryLevel = 1;
    }
};

}  // namespace

int main() {
    auto config = std::make_unique<healthd_config>();
    ::android::hardware::health::InitHealthdConfig(config.get());
    // Wake once per hour on battery instead of every 10 minutes.
    config->periodic_chores_interval_slow = 60 * 60;
    auto binder = ndk::SharedRefBase::make<DuetHealth>("default", std::move(config));
    auto loop = std::make_shared<HalHealthLoop>(binder, binder);
    return loop->StartLoop();
}
