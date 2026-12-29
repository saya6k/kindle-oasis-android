#!/system/bin/sh
# First-boot defaults for the public Kindle Oasis Android 11 image.
while [ "$(/system/bin/getprop sys.boot_completed)" != 1 ]; do
    /system/bin/sleep 1
done
if [ "$(/system/bin/getprop persist.kindle.defaults_v3)" != 1 ]; then
    /system/bin/settings put global device_provisioned 1
    /system/bin/settings put secure user_setup_complete 1
    /system/bin/settings put global window_animation_scale 0.0
    /system/bin/settings put global transition_animation_scale 0.0
    /system/bin/settings put global animator_duration_scale 0.0
    /system/bin/settings put global captive_portal_mode 0
    /system/bin/settings put global hide_error_dialogs 1
    /system/bin/settings put global policy_control 'immersive.navigation=apps,-com.android.settings'
    /system/bin/settings put secure ui_night_mode 1
    /system/bin/cmd uimode night no
    /system/bin/settings put global device_idle_constants 'inactive_to=15000,sensing_to=0,locating_to=0,location_accuracy=20.0,motion_inactive_to=0,idle_after_inactive_to=30000,idle_pending_to=30000,max_idle_pending_to=60000,idle_to=1800000,max_idle_to=21600000'
    /system/bin/ime enable com.android.inputmethod.latin/.LatinIME
    /system/bin/ime set com.android.inputmethod.latin/.LatinIME
    /system/bin/setprop persist.kindle.defaults_v3 1
fi

# Every boot: read around 32 KB per fault, not 128, on the loop devices.
for d in /sys/block/loop*/queue/read_ahead_kb; do echo 32 > "$d"; done

# userdebug turns on verbose Wi-Fi logging, which floods logd from wpa_supplicant on
# every scan and starves the one core.
if [ "$(/system/bin/getprop persist.kindle.wifi_v1)" != 1 ]; then
    /system/bin/cmd wifi set-verbose-logging disabled &&
        /system/bin/setprop persist.kindle.wifi_v1 1
fi
