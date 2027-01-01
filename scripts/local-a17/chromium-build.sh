#!/bin/bash
set -ex
export HOME=/home/builder PATH=/home/builder/depot_tools:$PATH DEPOT_TOOLS_UPDATE=0
cd /home/builder/chromium
[ -e .hooks-done ] || gclient runhooks; touch .hooks-done
cd src; mkdir -p out/duet
cat > out/duet/args.gn <<'G'
target_os = "android"
target_cpu = "arm"
arm_version = 7
arm_use_neon = true
arm_tune = "cortex-a9"
is_official_build = true
# 32-bit Android is otherwise built for size and without the profile.
optimize_for_size = false
chrome_pgo_phase = 2
is_debug = false
is_component_build = false
use_thin_lto = true
symbol_level = 0
blink_symbol_level = 0
v8_symbol_level = 0
proprietary_codecs = true
ffmpeg_branding = "Chrome"
# Not Chrome-branded, so the 200 WebView test experiments would be on; one forces ANGLE.
disable_fieldtrial_testing_config = true
use_remoteexec = false
android_channel = "stable"
system_webview_package_name = "com.android.webview"
G
gn gen out/duet
echo GEN-OK
# Half the cores: this NAS serves other things and each clang takes up to 2 GB.
nice -n 10 autoninja -j 12 -C out/duet system_webview_apk
ls -la out/duet/apks/; echo WEBVIEW-DONE
