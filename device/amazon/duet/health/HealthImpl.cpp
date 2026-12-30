// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) Health 2.1 HAL:
//  1. Suppresses false "Charging" / AC-online status when the battery cover
//     ("soda") is attached without an external USB cable.
//  2. Reports the main cell's level, which is what the reader runs on without
//     its cover. The cover's level and the total of both go to
//     vendor.kindle.battery.status for the quick panel and Settings.
#define LOG_TAG "android.hardware.health@2.1-impl-duet"

#include <cstdio>
#include <memory>
#include <string>
#include <string_view>

#include <android-base/logging.h>
#include <android-base/properties.h>
#include <health/utils.h>
#include <health2impl/BinderHealth.h>
#include <health2impl/Health.h>

using ::android::sp;
using ::android::hardware::health::InitHealthdConfig;
using ::android::hardware::health::V1_0::BatteryStatus;
using ::android::hardware::health::V2_1::HealthInfo;
using ::android::hardware::health::V2_1::IHealth;
using ::android::hardware::health::V2_1::implementation::BinderHealth;
using ::android::hardware::health::V2_1::implementation::Health;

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
    explicit DuetHealth(std::unique_ptr<healthd_config>&& config)
        : Health(std::move(config)) {}

  protected:
    void UpdateHealthInfo(HealthInfo* info) override {
        auto& legacy = info->legacy.legacy;

        long docked = readLong("/sys/devices/soc0/soda/soda_dock_sts");
        if (docked < 0) docked = readLong("/sys/devices/platform/soda/soda_dock_sts");
        long usbConn = readLong("/sys/devices/soc0/soda/soda_usb_charger_conn");
        if (usbConn < 0) usbConn = readLong("/sys/devices/platform/soda/soda_usb_charger_conn");
        const int32_t rawMainPct = legacy.batteryLevel;

        // Battery cover attached with no external USB power: the cover tops up
        // the main cell, but the combined device is discharging. Never show
        // "Charging" unless external USB power is connected.
        if (docked == 1 && usbConn == 0) {
            legacy.chargerAcOnline = false;
            legacy.chargerUsbOnline = false;
            legacy.chargerWirelessOnline = false;
            if (legacy.batteryStatus == BatteryStatus::CHARGING ||
                legacy.batteryStatus == BatteryStatus::FULL) {
                legacy.batteryStatus = BatteryStatus::DISCHARGING;
            }
        }

        // While the cover feeds the main cell, 0 % must not shut Android down.
        if (docked == 1 && rawMainPct == 0 && readLong("/sys/class/power_supply/soda_fg/capacity") > 5) {
            legacy.batteryLevel = 1;
        }

        // Combine main cell (uAh) + cover fuel gauge (mAh) for the total.
        const long coverNowMah = readLong("/sys/class/power_supply/soda_fg/charge_now");
        const long coverFullMah = readLong("/sys/class/power_supply/soda_fg/charge_full");
        const long coverLevel = readLong("/sys/class/power_supply/soda_fg/capacity");
        auto publishSummary = [&](long combinedPct) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%ld,%ld,%d,%ld,%ld",
                          docked == 1 ? 1L : 0L,
                          usbConn == 1 ? 1L : 0L,
                          static_cast<int>(rawMainPct),
                          docked == 1 ? coverLevel : -1L,
                          combinedPct);
            android::base::SetProperty("vendor.kindle.battery.status", buf);
        };
        if (docked != 1 || coverNowMah < 0 || coverFullMah <= 0 || coverLevel < 0) {
            publishSummary(rawMainPct);
            return;
        }

        long mainFullMah = info->batteryFullChargeDesignCapacityUah / 1000;
        if (mainFullMah <= 0) {
            const long rawFull = readLong("/sys/class/power_supply/max170xx_battery/charge_full");
            if (rawFull > 0) mainFullMah = rawFull > 10000 ? rawFull / 1000 : rawFull;
        }
        if (mainFullMah > 0) lastMainFullMah_ = mainFullMah;
        if (lastMainFullMah_ <= 0) {
            publishSummary(rawMainPct);
            return;
        }

        long mainNowMah = legacy.batteryChargeCounter / 1000;
        if (mainNowMah <= 0) {
            long rawUah = readLong("/sys/class/power_supply/max170xx_battery/charge_counter");
            if (rawUah < 0) rawUah = readLong("/sys/class/power_supply/max170xx_battery/charge_now");
            if (rawUah >= 0) mainNowMah = rawUah > 10000 ? rawUah / 1000 : rawUah;
        }
        if (mainNowMah <= 0 && rawMainPct >= 0) {
            mainNowMah = lastMainFullMah_ * rawMainPct / 100;
        }
        if (mainNowMah < 0 || rawMainPct < 0) {
            publishSummary(rawMainPct);
            return;
        }

        const long totalNow = mainNowMah + coverNowMah;
        const long totalFull = lastMainFullMah_ + coverFullMah;
        long level = totalNow * 100 / totalFull;
        if (level < 0) level = 0;
        if (level > 100) level = 100;
        publishSummary(level);
    }

  private:
    long lastMainFullMah_ = 245;  // Oasis 1 main cell nominal capacity (mAh)
};

}  // namespace

int main() {
    auto config = std::make_unique<healthd_config>();
    InitHealthdConfig(config.get());
    // Wake once per hour on battery instead of every 10 minutes.
    config->periodic_chores_interval_slow = 60 * 60;
    sp<IHealth> impl = new DuetHealth(std::move(config));
    sp<BinderHealth> binder = new BinderHealth("default", impl);
    return binder->StartLoop();
}
