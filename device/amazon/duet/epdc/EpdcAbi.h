// SPDX-License-Identifier: Apache-2.0
// It restates, for interoperability, the ioctl interface of the i.MX
// include/uapi/linux/mxcfb.h of the 4.9 kernel this Android 10 port runs on
// (NXP imx_4.9 EPDC driver), part of the GPL-2.0 kernel,
// whose COPYING leaves programs that use it through normal system calls outside.
// The 8.1 port spoke to Lab126's 3.0 driver instead: same ioctl numbers and the
// same 72-byte update, but after the marker its fields mean other things.
#pragma once
#include <cstdint>
#include <sys/ioctl.h>
namespace duet {
struct EpdcRect { uint32_t top, left, width, height; };
struct AltBuffer { uint32_t address, width, height; EpdcRect region; };
struct EpdcUpdate {
    EpdcRect region;
    uint32_t waveform, mode, marker;
    int32_t temperature;
    uint32_t flags;
    int32_t ditherMode, quantBit;
    AltBuffer alt;
};
struct Marker { uint32_t value, collision; };
static_assert(sizeof(EpdcUpdate) == 72, "Wrong i.MX 4.9 update ABI");
static_assert(sizeof(Marker) == 8, "Wrong i.MX 4.9 marker ABI");
constexpr unsigned long SendUpdate = _IOW('F', 0x2E, EpdcUpdate);
constexpr unsigned long WaitUpdate = _IOWR('F', 0x2F, Marker);
constexpr unsigned long SetAutoUpdate = _IOW('F', 0x2D, uint32_t);
constexpr unsigned long SetUpdateScheme = _IOW('F', 0x32, uint32_t);
// MXCFB_SET_AUTO_UPDATE_MODE: updates happen only for explicitly sent regions.
constexpr uint32_t AutoUpdateRegion = 0;
// MXCFB_SET_UPDATE_SCHEME values are SNAPSHOT 0, QUEUE 1, QUEUE_AND_MERGE 2.
constexpr uint32_t UpdateSchemeQueueAndMerge = 2;
// TEMP_USE_AMBIENT: the driver's own temperature (fixed at 20 C on the Oasis
// for now; the 4.9 port has no panel thermistor reading yet).
constexpr int32_t TempUseAuto = 0x1000;
// The 4.9 driver takes the waveform file's mode slot itself, where Lab126's
// took logical selectors: these are the slots of the Oasis file (mode version
// 0x19), as the driver's own map for that version has them.
constexpr uint32_t waveformSlot(uint32_t logical) {
    return logical == 1 ? 1 : logical == 2 ? 2 : logical == 4 ? 6 : logical == 5 ? 3 : logical == 6 ? 4
         : logical == 7 ? 7 : 2;
}
constexpr uint32_t WaveformGc16 = 2;
struct EpdcAndroidInfo {
    uint32_t version, size, flags, modeVersion, gc16Mode, rotate, xres, yres;
    uint32_t temperatureAuto, modeCount, reserved[6];
};
static_assert(sizeof(EpdcAndroidInfo) == 64, "Wrong Android EPDC info ABI");
// Added to the 4.9 driver by the port (a10/patch-epdc-android-info.py).
constexpr unsigned long GetAndroidInfo = _IOR('F', 0x80, EpdcAndroidInfo);
}
