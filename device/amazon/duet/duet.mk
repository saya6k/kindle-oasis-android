# SPDX-License-Identifier: Apache-2.0
# Amazon Kindle Oasis 1 (duet) — Clean-room AOSP 11 product configuration
# Optimized for NXP i.MX6SL (single-core Cortex-A9 NEON, 512 MiB RAM, E-Ink).

LOCAL_PATH := device/amazon/duet

# Use flattened APEXes: avoids 20+ loop devices and saves ~25 MiB RAM on Linux 4.9.
PRODUCT_OTA_ENFORCE_VINTF_KERNEL_REQUIREMENTS := false

# Ultra-lightweight AOSP 11 base (media_* instead of bloated handheld_*) + 512 MiB Go profile.
# Excludes telephony/cellular, camera, NFC, SIM, SecureElement, printing, dreams, and heavy QuickStep.
# No broadcast DRM and no OMX codecs: Codec2 (media.swcodec) decodes audio. base_vendor.mk reads
# these, so they come before it.
TARGET_REQUIRES_HIDL_CAS_HAL := false
TARGET_SUPPORTS_OMX_SERVICE := false

# Before the inherited products: the first copy to a destination wins.
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/duet_core_hardware.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/handheld_core_hardware.xml

$(call inherit-product, $(SRC_TARGET_DIR)/product/media_system.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/media_system_ext.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/media_product.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/media_vendor.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/updatable_apex.mk)
# Descrambler only when asked for; replaces the APEX that keeps one running.
PRODUCT_PACKAGES += android.hardware.cas-service.example-lazy
# Uncompressed APEXes: no decompression into /data on the first boot.
PRODUCT_COMPRESSED_APEX := false
$(call inherit-product, $(SRC_TARGET_DIR)/product/go_defaults_512.mk)
# Small apps only. Go leaves the rest at "verify", which is right here: compiled in full, Settings
# opened in 6.4 s instead of 3.0 s and SystemUI took 35 MB more, all to page in a 30 MB odex.
PRODUCT_DEXPREOPT_SPEED_APPS += KindleKeyboard DuetHome
PRODUCT_LOCALES := en_US ko_KR
$(call inherit-product-if-exists, frameworks/base/data/fonts/fonts.mk)
$(call inherit-product-if-exists, external/google-fonts/dancing-script/fonts.mk)
$(call inherit-product-if-exists, external/google-fonts/carrois-gothic-sc/fonts.mk)
$(call inherit-product-if-exists, external/google-fonts/coming-soon/fonts.mk)
$(call inherit-product-if-exists, external/google-fonts/cutive-mono/fonts.mk)
$(call inherit-product-if-exists, external/google-fonts/source-sans-pro/fonts.mk)
$(call inherit-product-if-exists, external/noto-fonts/fonts.mk)
$(call inherit-product-if-exists, external/roboto-fonts/fonts.mk)
$(call inherit-product-if-exists, external/hyphenation-patterns/patterns.mk)
$(call inherit-product-if-exists, frameworks/base/data/keyboards/keyboards.mk)
$(call inherit-product-if-exists, frameworks/webview/chromium/chromium.mk)

# Minimal license-clean E-Ink home + AOSP apps (no third-party APKs)
PRODUCT_PACKAGES += \
    DuetHome \
    Browser2 \
    Settings \
    SystemUI \
    StorageManager \
    Provision \
    KindleKeyboard \
    DocumentsUI \
    DownloadProviderUi \
    ExternalStorageProvider \
    CaptivePortalLogin \
    CertInstaller \
    FusedLocation \
    InputDevices \
    KeyChain \
    librs_jni \
    MtpService \
    PacProcessor \
    ProxyHandler \
    UserDictionaryProvider \
    VpnDialogs \
    frameworks-base-overlays

PRODUCT_SYSTEM_SERVER_APPS += \
    FusedLocation \
    InputDevices \
    KeyChain

PRODUCT_NAME := duet
PRODUCT_DEVICE := duet
PRODUCT_BRAND := Amazon
PRODUCT_MANUFACTURER := Amazon
PRODUCT_MODEL := Kindle Oasis
PRODUCT_CHARACTERISTICS := tablet,nosdcard
PRODUCT_SHIPPING_API_LEVEL := 27
PRODUCT_AAPT_CONFIG := normal hdpi xhdpi
PRODUCT_AAPT_PREF_CONFIG := xhdpi

# Device resource overlays (180-deg rotation, Hall cover, single-channel FL, BT A2DP-only)
DEVICE_PACKAGE_OVERLAYS := $(LOCAL_PATH)/overlay

PRODUCT_SOONG_NAMESPACES += vendor/duet/swiftshader-gles

# Graphics: gralloc.duet + native HWC 2.1 NEON 2D + SwiftShader software GLES 2.0
PRODUCT_PACKAGES += \
    gralloc.duet \
    android.hardware.graphics.allocator@2.0-impl \
    android.hardware.graphics.allocator@2.0-service \
    android.hardware.graphics.mapper@2.0-impl-2.1 \
    android.hardware.graphics.composer@2.1-service.duet \
    libEGL_swiftshader \
    libGLESv1_CM_swiftshader \
    libGLESv2_swiftshader

# Sensors: BMA222E IIO accelerometer (0/180-deg grip rotation)
PRODUCT_PACKAGES += \
    sensors.duet \
    android.hardware.sensors@1.0-impl \
    android.hardware.sensors@1.0-service

# Frontlight (single-channel lm3630a_led) & Power (AOSP example: ondemand needs no hints)
PRODUCT_PACKAGES += \
    android.hardware.lights-service.duet \
    android.hardware.power-service.example

# Health 2.1 HAL (Oasis battery cover combined capacity + no false Charging icon)
PRODUCT_PACKAGES += \
    android.hardware.health-service.duet

# Bluetooth + A2DP-only Audio (BCM4343W over UART3, no built-in speaker/mic)
PRODUCT_PACKAGES += \
    com.android.btservices \
    libbt-vendor \
    android.hardware.bluetooth@1.0-impl \
    android.hardware.bluetooth@1.0-service \
    android.hardware.bluetooth.audio-impl \
    libbluetooth_audio_session \
    audio.bluetooth.default \
    audio.primary.default \
    android.hardware.audio@7.0-impl \
    android.hardware.audio.effect@7.0-impl \
    android.hardware.audio.service

# Wi-Fi (BCM4343W SDIO brcmfmac over mainline nl80211: wificond + ISupplicant, no legacy vendor HAL)
PRODUCT_PACKAGES += \
    wpa_supplicant \
    wificond \
    libwpa_client

# Keymaster & DRM (needed by commercial e-book apps)
PRODUCT_PACKAGES += \
    android.hardware.keymaster@3.0-impl \
    android.hardware.keymaster@3.0-service

# Init, fstab, ueventd, input, audio, Bluetooth, Wi-Fi, sleep screen assets
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/init.duet.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/hw/init.duet.rc \
    $(LOCAL_PATH)/init.duet.usb.rc:$(TARGET_COPY_OUT_VENDOR)/etc/init/init.duet.usb.rc \
    $(LOCAL_PATH)/fstab.duet:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.duet \
    $(LOCAL_PATH)/cgroups.json:$(TARGET_COPY_OUT_VENDOR)/etc/cgroups.json \
    $(LOCAL_PATH)/duet-first-boot.sh:$(TARGET_COPY_OUT_VENDOR)/etc/duet-first-boot.sh \
    $(LOCAL_PATH)/ueventd.duet.rc:$(TARGET_COPY_OUT_VENDOR)/etc/ueventd.rc \
    $(LOCAL_PATH)/idc/cyttsp4_mt.idc:$(TARGET_COPY_OUT_VENDOR)/usr/idc/cyttsp4_mt.idc \
    $(LOCAL_PATH)/idc/gpiokey.idc:$(TARGET_COPY_OUT_VENDOR)/usr/idc/gpiokey.idc \
    $(LOCAL_PATH)/keylayout/max77696-onkey.kl:$(TARGET_COPY_OUT_VENDOR)/usr/keylayout/max77696-onkey.kl \
    $(LOCAL_PATH)/audio/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_configuration.xml \
    frameworks/av/services/audiopolicy/config/primary_audio_policy_configuration_7_0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/primary_audio_policy_configuration_7_0.xml \
    frameworks/av/services/audiopolicy/config/bluetooth_audio_policy_configuration_7_0.xml:$(TARGET_COPY_OUT_VENDOR)/etc/bluetooth_audio_policy_configuration_7_0.xml \
    frameworks/av/services/audiopolicy/config/audio_policy_volumes.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio_policy_volumes.xml \
    frameworks/av/services/audiopolicy/config/default_volume_tables.xml:$(TARGET_COPY_OUT_VENDOR)/etc/default_volume_tables.xml \
    frameworks/av/media/libeffects/data/audio_effects.conf:$(TARGET_COPY_OUT_SYSTEM)/etc/audio_effects.conf \
    $(LOCAL_PATH)/bt/bt_vendor.conf:$(TARGET_COPY_OUT_VENDOR)/etc/bluetooth/bt_vendor.conf \
    $(LOCAL_PATH)/bt/bt_vendor.conf:$(TARGET_COPY_OUT_SYSTEM)/etc/bluetooth/bt_vendor.conf \
    $(LOCAL_PATH)/wifi/wpa_supplicant.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/wpa_supplicant.conf \
    $(LOCAL_PATH)/wifi/p2p_supplicant_overlay.conf:$(TARGET_COPY_OUT_VENDOR)/etc/wifi/p2p_supplicant_overlay.conf \
    $(LOCAL_PATH)/sleep/sleep-en.pgm:$(TARGET_COPY_OUT_VENDOR)/usr/share/duet/sleep-en.pgm \
    $(LOCAL_PATH)/sleep/sleep-zh.pgm:$(TARGET_COPY_OUT_VENDOR)/usr/share/duet/sleep-zh.pgm \
    $(LOCAL_PATH)/sleep/sleep-glyphs.pgm:$(TARGET_COPY_OUT_VENDOR)/usr/share/duet/sleep-glyphs.pgm \
    $(LOCAL_PATH)/sleep/sleep-glyphs.txt:$(TARGET_COPY_OUT_VENDOR)/usr/share/duet/sleep-glyphs.txt

# Hardware feature permissions (strictly matching Oasis 1 hardware)
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.touchscreen.multitouch.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.touchscreen.multitouch.xml \
    frameworks/native/data/etc/android.hardware.wifi.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.wifi.xml \
    frameworks/native/data/etc/android.hardware.usb.accessory.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.usb.accessory.xml \
    frameworks/native/data/etc/android.hardware.sensor.accelerometer.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.sensor.accelerometer.xml \
    frameworks/native/data/etc/android.software.webview.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.software.webview.xml

# BYOD: Broadcom BCM4343W Wi-Fi/Bluetooth firmware is not distributed here. The preinit
# launcher extracts it from the running stock KindleOS into the initramfs and bind-mounts
# it at /vendor/firmware at boot; this placeholder keeps the mount point present.
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/firmware/README:$(TARGET_COPY_OUT_VENDOR)/firmware/README

# Aggressive 512 MiB RAM, E-Ink, and Oasis 1 runtime properties
# lowmem_min_oom_score: 1001 turns off killing cached apps whenever free memory dips, with 280 MB
# of zram still free. The rules for low swap and thrashing stay.
# per_app_memcg: low_ram turns it on, but 6.12 has the memory controller on cgroup v2 only.
# Creating /dev/memcg/apps then fails, and system_server aborts when WebView starts a renderer.
PRODUCT_PROPERTY_OVERRIDES += \
    ro.hardware.gralloc=duet \
    ro.hardware.sensors=duet \
    ro.hardware.lights=duet \
    ro.hardware.power=duet \
    ro.hardware.egl=swiftshader \
    ro.opengles.version=131072 \
    ro.sf.lcd_density=300 \
    ro.sf.disable_triple_buffer=0 \
    debug.sf.no_hw_vsync=0 \
    ro.kindle.epd.vsync_hz=15 \
    ro.kindle.rotation_flip_only=true \
    ro.vendor.duet.accel.place=7 \
    ro.config.low_ram=true \
    ro.config.per_app_memcg=false \
    ro.config.avoid_gfx_accel=true \
    ro.config.disable_hwui=true \
    ro.config.skip_vintf_check=true \
    ro.lockscreen.disable.default=true \
    ro.hw_timeout_multiplier=6 \
    ro.kindle.press_feedback=false \
    ro.kindle.still_animations=true \
    ro.kindle.flat_quick_panel=true \
    ro.kindle.immersive_bars=true \
    ro.kindle.dim_keeps_frontlight=true \
    ro.kindle.eink_windows=true \
    config.disable_cameraservice=true \
    persist.media.metrics.enabled=0 \
    ro.system_settings.service.odp_enabled=false \
    ro.lmk.use_minfree_levels=true \
    ro.lmk.lowmem_min_oom_score=1001 \
    ro.lmk.swap_compression_ratio=3 \
    ro.lmk.pressure_after_kill_min_score=1 \
    debug.sf.nobootanimation=1 \
    persist.traced.enable=0 \
    persist.zygote.zygote_next.start_on_boot=false \
    dalvik.vm.dex2oat-threads=1 \
    dalvik.vm.image-dex2oat-threads=1 \
    dalvik.vm.heapstartsize=8m \
    dalvik.vm.heapgrowthlimit=128m \
    dalvik.vm.heapsize=192m \
    dalvik.vm.heaptargetutilization=0.75 \
    dalvik.vm.heapminfree=512k \
    dalvik.vm.heapmaxfree=4m \
    dalvik.vm.foreground-heap-growth-multiplier=2.0 \
    dalvik.vm.dex2oat-Xmx=192m \
    dalvik.vm.madvise-random=false \
    pm.dexopt.shared=speed \
    pm.dexopt.bg-dexopt=speed-profile \
    pm.dexopt.downgrade_after_inactive_days=36500 \
    persist.sys.fuse=false \
    ro.bluetooth.a2dp_offload.supported=false \
    persist.bluetooth.a2dp_offload.disabled=true \
    bluetooth.enable_timeout_ms=90000 \
    bluetooth.profile.a2dp.source.enabled=true \
    bluetooth.profile.avrcp.target.enabled=true \
    bluetooth.profile.gatt.enabled=true \
    bluetooth.profile.hid.host.enabled=false \
    bluetooth.profile.opp.enabled=false \
    persist.service.bdroid.bdaddr=02:00:43:43:00:01 \
    net.bt.name=Kindle-Oasis \
    ro.surface_flinger.use_color_management=false \
    wifi.interface=wlan0 \
    wifi.supplicant_scan_interval=300 \
    ro.radio.noril=yes \
    net.dns.cache_size=512 \
    net.dns.cache_ttl=600 \
    ro.iorapd.enable=false \
    ro.logd.size=64K \
    ro.logd.size.crash=64K \
    ro.logd.kernel=true

# SwiftShader crashes in Skia's RenderEngine (JIT code, SEGV_ACCERR); the GLES one
# Android 11 used still works.
PRODUCT_VENDOR_PROPERTIES += debug.renderengine.backend=threaded
# Precompiling Skia's shaders on SwiftShader held the CPU for 410 s of every boot and cached none.
PRODUCT_VENDOR_PROPERTIES += service.sf.prime_shader_cache=false
# The BCM43430 needs more than the 3 s Bluetooth start wait: degraded mode gives 8 s.
PRODUCT_VENDOR_PROPERTIES += bluetooth.hardware.degraded_performance_mode.enabled=true
