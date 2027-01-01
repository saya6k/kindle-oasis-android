#!/system/bin/sh
# First-boot defaults for the public Kindle Oasis Android 11 image.
while [ "$(/system/bin/getprop sys.boot_completed)" != 1 ]; do
    /system/bin/sleep 1
done

# Settings' battery graph wakes the sleeping device every hour to log the level; the package
# installer only starts at boot to look for its own leftovers.
disable_loggers() {
    for c in com.android.settings/.fuelgauge.batteryusage.PeriodicJobReceiver \
             com.android.settings/.fuelgauge.batteryusage.BootBroadcastReceiver \
             com.android.settings/.fuelgauge.batteryusage.BatteryUsageBroadcastReceiver \
             com.android.packageinstaller/.common.TemporaryFileManager; do
        /system/bin/pm disable --user 0 "$c" || return 1
    done
}

# These two keep android.ext.services running all the time: one ranks notifications, the other
# draws autofill chips in the keyboard. Autofill itself still works, with its drop-down list.
disable_helpers() {
    /system/bin/pm disable --user 0 android.ext.services/.notification.Assistant &&
        /system/bin/pm disable --user 0 \
            android.ext.services/.autofill.InlineSuggestionRenderServiceImpl
}

# An e-reader has no use for pop-ups, dots, bubbles or a list on the lock screen, and each one
# redraws the panel. Apps can still post: background playback needs its notification.
quiet_notifications() {
    /system/bin/settings put global heads_up_notifications_enabled 0 &&
        /system/bin/settings put secure lock_screen_show_notifications 0 &&
        /system/bin/settings put secure notification_badging 0 &&
        /system/bin/settings put secure notification_history_enabled 0 &&
        /system/bin/settings put secure notification_bubbles 0
}

# Black, white and the strongest contrast, as if chosen under Wallpaper & style.
eink_theme() {
    /system/bin/settings put secure contrast_level 1.0 &&
        /system/bin/settings put secure theme_customization_overlay_packages \
            '{"android.theme.customization.system_palette":"000000","android.theme.customization.accent_color":"000000","android.theme.customization.theme_style":"MONOCHROMATIC","android.theme.customization.color_source":"preset"}'
}

# Battery Saver by itself at 20 %. Not its dark theme: black pages are slow and ghost on E-Ink.
battery_saver() {
    /system/bin/settings put global battery_saver_constants \
        "enable_night_mode=false,disable_animation=true" &&
        /system/bin/settings put global low_power_trigger_level 20
}

# Every boot: read around 32 KB per fault, not 128, on the loop devices (data and the APEXes).
# The launcher does the same for system and vendor. 16% less is read when switching apps.
for d in /sys/block/loop*/queue/read_ahead_kb; do echo 32 > "$d"; done

# system_server can restart during a slow first boot, and it writes settings and package state
# to disk with a delay. So set the flag only if every command worked and the same
# system_server is still running once those writes are due.
run_once() {
    [ "$(/system/bin/getprop "$1")" = 1 ] && return
    for try in 1 2 3 4 5; do
        ss=$(/system/bin/pidof system_server)
        if $2 && /system/bin/sleep 15 && [ -n "$ss" ] &&
                [ "$(/system/bin/pidof system_server)" = "$ss" ]; then
            /system/bin/setprop "$1" 1
            return
        fi
        /system/bin/log -t duet-first-boot "$2 failed (try $try)"
        /system/bin/sleep 30
    done
}

defaults() {
    rc=0
    /system/bin/settings put global device_provisioned 1 || rc=1
    /system/bin/settings put secure user_setup_complete 1 || rc=1
    /system/bin/settings put global window_animation_scale 0.0 || rc=1
    /system/bin/settings put global transition_animation_scale 0.0 || rc=1
    /system/bin/settings put global animator_duration_scale 0.0 || rc=1
    /system/bin/settings put global captive_portal_mode 0 || rc=1
    /system/bin/settings put global hide_error_dialogs 1 || rc=1
    /system/bin/settings put global policy_control 'immersive.navigation=apps,-com.android.settings' || rc=1
    /system/bin/settings put secure ui_night_mode 1 || rc=1
    /system/bin/cmd uimode night no || rc=1
    /system/bin/ime enable com.android.inputmethod.latin/.LatinIME || rc=1
    /system/bin/ime set com.android.inputmethod.latin/.LatinIME || rc=1
    return $rc
}

# DeviceIdleController reads these from DeviceConfig since Android 12.
doze() {
    rc=0
    for kv in inactive_to=15000 sensing_to=0 locating_to=0 location_accuracy=20.0 \
            motion_inactive_to=0 idle_after_inactive_to=30000 idle_pending_to=30000 \
            max_idle_pending_to=60000 idle_to=1800000 max_idle_to=21600000; do
        /system/bin/cmd device_config put device_idle "${kv%%=*}" "${kv#*=}" || rc=1
    done
    return $rc
}

# userdebug turns on verbose Wi-Fi logging, which floods logd from wpa_supplicant on
# every scan and starves the one core.
wifi_quiet() {
    /system/bin/cmd wifi set-verbose-logging disabled
}

# A missing or protected package will never be disabled, so only other errors are retried.
disable_pkgs() {
    rc=0
    for p in "$@"; do
        out=$(/system/bin/pm disable-user --user 0 "$p" 2>&1) && continue
        case "$out" in
            *SecurityException*|*"Unknown package"*) ;;
            *) rc=1 ;;
        esac
    done
    return $rc
}

# Background apps with no use on this device; each holds ~50 MB (mostly in zram).
disable_apps() {
    disable_pkgs com.android.se com.android.statementservice
}

# Mainline services that start at every boot for features this device lacks (ads, on-device
# ML, Health Connect, device lock, DSU).
disable_mainline() {
    disable_pkgs com.android.adservices.api com.android.ondevicepersonalization.services \
        com.android.federatedcompute.services com.android.healthconnect.controller \
        com.android.devicelockcontroller com.android.dynsystem
}

# Started at every boot, while SystemUI is still starting, for nothing: backup is off, the USB
# data lines are dead, keymaster 3.0 has no remote key provisioning, and heap dumps and ads.
disable_boot_work() {
    disable_pkgs com.android.localtransport com.android.mtp com.android.rkpdapp || return 1
    # Single components need "disable"; the second one exists on Android 17 only.
    /system/bin/pm disable --user 0 com.android.shell/.HeapDumpReceiver || return 1
    /system/bin/pm disable --user 0 \
        android.ext.services/com.android.adservices.service.common.AdExtBootCompletedReceiver
    return 0
}

# Android keeps up to 1024 background processes. One leaves the home app and, while there is
# room, the app before this one. Services doing work (playback, accessibility) are not counted.
limit_cached() {
    /system/bin/cmd device_config put activity_manager max_cached_processes 1
}

run_once persist.kindle.defaults_v4 defaults
run_once persist.kindle.doze_v1 doze
run_once persist.kindle.wifi_v1 wifi_quiet
run_once persist.kindle.disabled_v1 disable_apps
run_once persist.kindle.disabled_v2 disable_mainline
run_once persist.kindle.disabled_v3 disable_boot_work
run_once persist.kindle.cached_v3 limit_cached
run_once persist.kindle.disabled_v4 disable_loggers
run_once persist.kindle.disabled_v5 disable_helpers
run_once persist.kindle.quiet_v1 quiet_notifications
run_once persist.kindle.theme_v1 eink_theme
run_once persist.kindle.saver_v1 battery_saver
