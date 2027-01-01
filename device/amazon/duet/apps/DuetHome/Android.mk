LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE_TAGS := optional
LOCAL_PACKAGE_NAME := DuetHome
LOCAL_SRC_FILES := $(call all-java-files-under, src)
LOCAL_RESOURCE_DIR := $(LOCAL_PATH)/res
LOCAL_USE_AAPT2 := true
LOCAL_SDK_VERSION := current
# No secure element here, yet its app is persistent: it starts even when disabled.
LOCAL_OVERRIDES_PACKAGES := SecureElement
# Run once at every boot, together for seconds, and do nothing here: test-OS slots, boot
# statistics, flag resets after crashes, misc-partition and kernel command line settings, recovery
# logs. (storaged stays: StorageManagerService keeps looking for it.)
LOCAL_OVERRIDES_PACKAGES += gsid bootstat flags_health_check misctrl kcmdlinectrl \
    kcmdlinemodprobe recovery-refresh recovery-persist pmgd
# No printer, no calls.
LOCAL_OVERRIDES_PACKAGES += PrintSpooler BuiltInPrintService Telecom
# No contacts and no call log.
LOCAL_OVERRIDES_PACKAGES += ContactsProvider
# Collects bug reports for a vendor's servers.
LOCAL_OVERRIDES_PACKAGES += incidentd
include $(BUILD_PACKAGE)
