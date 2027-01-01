// SPDX-License-Identifier: Apache-2.0
// Kindle Oasis (duet) lights HAL (AIDL): the single-channel frontlight is
// /sys/class/backlight/lm3630a_led/brightness, 0..100.
#define LOG_TAG "android.hardware.lights-service.duet"

#include <mutex>
#include <string>

#include <aidl/android/hardware/light/BnLights.h>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

using aidl::android::hardware::light::BnLights;
using aidl::android::hardware::light::HwLight;
using aidl::android::hardware::light::HwLightState;
using aidl::android::hardware::light::LightType;

namespace {

constexpr const char* kBacklightPath = "/sys/class/backlight/lm3630a_led/brightness";
constexpr int kBacklightId = 0;

class Lights : public BnLights {
  public:
    ndk::ScopedAStatus setLightState(int32_t id, const HwLightState& state) override {
        if (id != kBacklightId) {
            return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
        }
        const uint32_t c = static_cast<uint32_t>(state.color) & 0x00ffffffu;
        const uint32_t luma = (77u * ((c >> 16) & 0xffu) + 150u * ((c >> 8) & 0xffu) +
                               29u * (c & 0xffu)) >> 8;  // 0..255
        int pct = luma == 0 ? 0 : static_cast<int>((luma * 100 + 127) / 255);
        if (pct > 100) pct = 100;
        std::lock_guard<std::mutex> lock(mLock);
        if (!android::base::WriteStringToFile(std::to_string(pct) + "\n", kBacklightPath)) {
            PLOG(ERROR) << "write " << kBacklightPath;
        }
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus getLights(std::vector<HwLight>* lights) override {
        lights->push_back({.id = kBacklightId, .ordinal = 0, .type = LightType::BACKLIGHT});
        return ndk::ScopedAStatus::ok();
    }

  private:
    std::mutex mLock;
};

}  // namespace

int main() {
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto lights = ndk::SharedRefBase::make<Lights>();
    const std::string instance = std::string(Lights::descriptor) + "/default";
    CHECK_EQ(AServiceManager_addService(lights->asBinder().get(), instance.c_str()), STATUS_OK);
    ABinderProcess_joinThreadPool();
    return 1;  // joinThreadPool should not return
}
