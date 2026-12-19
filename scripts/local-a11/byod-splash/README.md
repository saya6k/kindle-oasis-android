# BYOD AOSP boot splash patch

This patch does not contain the stock Kindle splash image. Extract your own device copy from KindleOS:

    cat /opt/amazon/low_level_screens/splash.png > splash.png

Then generate the two raw files used by the AOSP launcher:

    python3 apply_aosp_splash_patch.py --stock-splash splash.png --out-dir out

Outputs:
- `out/boot-splash.raw` — 1072x1448 8-bit luma splash with our AOSP overlay composited
- `out/boot-dots.raw` — 5 x (144x28) strip frames for `epdc-dots` (x=464, y=586)

The overlay artwork (`aosp-boot-overlay.png`) and dot strip (`aosp-boot-dots.png`) are our own drawings
(generic cog icon, AOSP wordmark, Linux 4.9.337-duet+ text, five circles). No Android robot/trademark art.
