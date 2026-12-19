#!/usr/bin/env python3
"""Fix touch input consumer + frontlight 0 normalization on Kindle Oasis AOSP 11."""
import os

ROOT = "/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11"


def patch(rel, tag, old, new):
    p = os.path.join(ROOT, rel)
    s = open(p, encoding="utf-8").read()
    if tag in s:
        print("[SKIP]", rel, tag)
        return
    assert old in s, f"Anchor missing in {rel} for {tag}"
    open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
    print("[PATCH]", rel, tag)


# 1. DisplayPolicy: never install the full-screen touch-to-show-nav InputConsumer while bars are force-hidden.
patch("frameworks/base/services/core/java/com/android/server/wm/DisplayPolicy.java",
      "kindleImmersiveBars",
      "        final boolean showBarsByTouch = navControllingWin != null\n"
      "                && navControllingWin.mAttrs.insetsFlags.behavior == BEHAVIOR_SHOW_BARS_BY_TOUCH;",
      "        final boolean showBarsByTouch = navControllingWin != null\n"
      "                // kindleImmersiveBars: never install the full-screen touch-to-show-nav input consumer\n"
      "                && !android.os.SystemProperties.getBoolean(\"ro.kindle.immersive_bars\", false)\n"
      "                && navControllingWin.mAttrs.insetsFlags.behavior == BEHAVIOR_SHOW_BARS_BY_TOUCH;")

# 2. QuickPanel: normalize legacy brightness setting 0 to new minimum 1 (frontlight off).
qp = "frameworks/base/packages/SystemUI/src/com/android/systemui/duet/DuetQuickPanelActivity.java"
patch(qp,
      "if (cur < mMinBright)",
      "        int step = toStep(cur);\n"
      "        mLight.setProgress(step);\n"
      "        showLight(step);\n",
      "        int step = toStep(cur);\n"
      "        if (cur < mMinBright) {\n"
      "            setLight(0);\n"
      "        } else {\n"
      "            mLight.setProgress(step);\n"
      "            showLight(step);\n"
      "        }\n")

print("DONE")
