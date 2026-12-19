# SPDX-License-Identifier: Apache-2.0
# Kindle Oasis 1 (Amazon duet, NXP i.MX6SL, Cortex-A9 NEON, 512 MiB RAM)

TARGET_NO_BOOTLOADER := true
TARGET_NO_KERNEL := true
TARGET_NO_RECOVERY := true

TARGET_ARCH := arm
TARGET_ARCH_VARIANT := armv7-a-neon
TARGET_CPU_ABI := armeabi-v7a
TARGET_CPU_ABI2 := armeabi
TARGET_CPU_VARIANT := cortex-a9
TARGET_USES_64_BIT_BINDER := true

TARGET_BOARD_PLATFORM := imx6sl
TARGET_BOOTLOADER_BOARD_NAME := duet

# System-as-root + separate vendor partition (mounted from loop images by handoff preinit)
BOARD_BUILD_SYSTEM_ROOT_IMAGE := true
BOARD_SYSTEMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDORIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_COPY_OUT_VENDOR := vendor
BOARD_SYSTEMIMAGE_PARTITION_SIZE := 1610612736
BOARD_VENDORIMAGE_PARTITION_SIZE := 268435456
BOARD_USERDATAIMAGE_PARTITION_SIZE := 1073741824
BOARD_FLASH_BLOCK_SIZE := 4096

BOARD_VNDK_VERSION := current
PRODUCT_FULL_TREBLE_OVERRIDE := true

# Display: native HWC 2.1 + NEON 2D luma composer (1072x1448 @ 300 dpi)
TARGET_USES_HWC2 := true
TARGET_SCREEN_WIDTH := 1072
TARGET_SCREEN_HEIGHT := 1448
TARGET_SCREEN_DENSITY := 300
SF_VSYNC_EVENT_PHASE_OFFSET_NS := 0
VSYNC_EVENT_PHASE_OFFSET_NS := 0
PRESENT_TIME_OFFSET_FROM_VSYNC_NS := 0

# Bluetooth: Broadcom BCM4343W over UART3 (/dev/ttymxc2) + A2DP-only audio
BOARD_HAVE_BLUETOOTH := true
BOARD_HAVE_BLUETOOTH_BCM := true
USE_BLUETOOTH_BCM4343 := true
BOARD_CUSTOM_BT_CONFIG := device/amazon/duet/bt/vnd_duet.txt

# Wi-Fi: Broadcom BCM4343W SDIO (brcmfmac, nl80211)
WPA_SUPPLICANT_VERSION := VER_0_8_X
BOARD_WPA_SUPPLICANT_DRIVER := NL80211
BOARD_HOSTAPD_DRIVER := NL80211
WIFI_HIDL_UNIFIED_SUPPLICANT_SERVICE_RC_ENTRY := true

# VINTF manifest
DEVICE_MANIFEST_FILE := device/amazon/duet/manifest.xml

# SELinux policy (split vendor/public/private for Android 11 Treble)
BOARD_SEPOLICY_DIRS += device/amazon/duet/sepolicy/vendor
BOARD_PLAT_PUBLIC_SEPOLICY_DIR := device/amazon/duet/sepolicy/public
BOARD_PLAT_PRIVATE_SEPOLICY_DIR := device/amazon/duet/sepolicy/private

# Release keys (sign with private keys when present)
ifneq ($(wildcard /home/builder/release-keys/releasekey.x509.pem),)
PRODUCT_DEFAULT_DEV_CERTIFICATE := /home/builder/release-keys/releasekey
endif
