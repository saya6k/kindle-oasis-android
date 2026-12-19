#!/usr/bin/env python3
"""Apply clean-room Amazon Kindle Oasis (duet) AOSP 11 framework & Settings patches.
Idempotent: safe to run repeatedly on /home/builder/aosp11."""
import os
import shutil
import sys

AOSP = sys.argv[1] if len(sys.argv) > 1 else "/home/builder/aosp11"
PATCH_DIR = os.path.dirname(os.path.abspath(__file__))


def patch_file(rel_path, marker, target, replacement):
    p = os.path.join(AOSP, rel_path)
    s = open(p, "r", encoding="utf-8").read()
    if marker in s:
        print(f"SKIP (already applied): {rel_path}")
        return
    assert target in s, f"target not found in {rel_path}"
    s = s.replace(target, replacement, 1)
    open(p, "w", encoding="utf-8").write(s)
    print(f"PATCHED: {rel_path}")


def main():
    # 1. Install KindleEinkManager.java
    dst_eink = os.path.join(
        AOSP,
        "frameworks/base/services/core/java/com/android/server/wm/KindleEinkManager.java",
    )
    shutil.copy2(os.path.join(PATCH_DIR, "KindleEinkManager.java"), dst_eink)
    print("INSTALLED: KindleEinkManager.java")

    # 2. DisplayRotation.java: public getRotation() + 0/180 grip-only flip + force portrait/NOSENSOR flip
    dr = "frameworks/base/services/core/java/com/android/server/wm/DisplayRotation.java"
    patch_file(
        dr,
        "public int getRotation()",
        "    int getRotation() {",
        "    public int getRotation() {",
    )
    patch_file(
        dr,
        "KINDLE_FLIP_ONLY",
        "        int sensorRotation = mOrientationListener != null\n"
        "                ? mOrientationListener.getProposedRotation() // may be -1\n"
        "                : -1;\n"
        "        if (sensorRotation < 0) {\n"
        "            sensorRotation = lastRotation;\n"
        "        }",
        "        final boolean kindleFlipOnly = android.os.SystemProperties.getBoolean(\n"
        "                \"ro.kindle.rotation_flip_only\", false); // KINDLE_FLIP_ONLY\n"
        "        int sensorRotation = mOrientationListener != null\n"
        "                ? mOrientationListener.getProposedRotation() // may be -1\n"
        "                : -1;\n"
        "        if (sensorRotation < 0) {\n"
        "            sensorRotation = lastRotation;\n"
        "        }\n"
        "        if (kindleFlipOnly && (sensorRotation == Surface.ROTATION_90\n"
        "                || sensorRotation == Surface.ROTATION_270)) {\n"
        "            sensorRotation = (lastRotation == Surface.ROTATION_0\n"
        "                    || lastRotation == Surface.ROTATION_180)\n"
        "                    ? lastRotation : mPortraitRotation;\n"
        "        }",
    )
    patch_file(
        dr,
        "KINDLE_FORCE_GRIP_PORTRAIT",
        "        } else if (orientation == ActivityInfo.SCREEN_ORIENTATION_LOCKED) {",
        "        } else if (kindleFlipOnly && mSupportAutoRotation\n"
        "                && mUserRotationMode == WindowManagerPolicy.USER_ROTATION_FREE\n"
        "                && (orientation == ActivityInfo.SCREEN_ORIENTATION_PORTRAIT\n"
        "                        || orientation == ActivityInfo.SCREEN_ORIENTATION_NOSENSOR)) {\n"
        "            // KINDLE_FORCE_GRIP_PORTRAIT: every screen follows 0/180 grip on Oasis\n"
        "            preferredRotation = (sensorRotation == Surface.ROTATION_0\n"
        "                    || sensorRotation == Surface.ROTATION_180)\n"
        "                    ? sensorRotation : lastRotation;\n"
        "        } else if (orientation == ActivityInfo.SCREEN_ORIENTATION_LOCKED) {",
    )

    # 3. ActivityTaskManagerService.java: initialize & notify KindleEinkManager
    atms = "frameworks/base/services/core/java/com/android/server/wm/ActivityTaskManagerService.java"
    patch_file(
        atms,
        "KindleEinkManager.init(",
        "    public void onSystemReady() {\n        synchronized (mGlobalLock) {",
        "    public void onSystemReady() {\n        KindleEinkManager.init(mContext, mH);\n        synchronized (mGlobalLock) {",
    )
    patch_file(
        atms,
        "KindleEinkManager.onForegroundPackageChanged(",
        "    void setResumedActivityUncheckLocked(ActivityRecord r, String reason) {",
        "    void setResumedActivityUncheckLocked(ActivityRecord r, String reason) {\n"
        "        if (r != null && r.packageName != null) {\n"
        "            KindleEinkManager.onForegroundPackageChanged(r.packageName);\n"
        "        }",
    )

    # 4. PhoneWindowManager.java: automatic 180-deg page button swap + chord refresh + CPU boost
    pwm = "frameworks/base/services/core/java/com/android/server/policy/PhoneWindowManager.java"
    patch_file(
        pwm,
        "handleKindlePageKey(",
        "        if (DEBUG_INPUT) {\n"
        "            Log.d(TAG, \"interceptKeyTi keyCode=\" + keyCode + \" down=\" + down + \" repeatCount=\"\n"
        "                    + repeatCount + \" keyguardOn=\" + keyguardOn + \" canceled=\" + canceled);\n"
        "        }",
        "        if (DEBUG_INPUT) {\n"
        "            Log.d(TAG, \"interceptKeyTi keyCode=\" + keyCode + \" down=\" + down + \" repeatCount=\"\n"
        "                    + repeatCount + \" keyguardOn=\" + keyguardOn + \" canceled=\" + canceled);\n"
        "        }\n"
        "        if ((keyCode == KeyEvent.KEYCODE_PAGE_UP || keyCode == KeyEvent.KEYCODE_PAGE_DOWN)\n"
        "                && (flags & KeyEvent.FLAG_FROM_SYSTEM) == 0) {\n"
        "            long kRes = handleKindlePageKey(event, keyCode, down, repeatCount, canceled);\n"
        "            if (kRes != 0) return kRes;\n"
        "        }",
    )
    patch_file(
        pwm,
        "private boolean mKindlePageUpDown;",
        "    DisplayRotation mDefaultDisplayRotation;",
        "    DisplayRotation mDefaultDisplayRotation;\n"
        "    private boolean mKindlePageUpDown;\n"
        "    private boolean mKindlePageDownDown;\n"
        "    private boolean mKindleChordConsumed;\n"
        "\n"
        "    private long handleKindlePageKey(KeyEvent event, int keyCode, boolean down,\n"
        "            int repeatCount, boolean canceled) {\n"
        "        if (down && repeatCount == 0 && mPowerManagerInternal != null) {\n"
        "            mPowerManagerInternal.powerHint(2, 0); // POWER_HINT_INTERACTION\n"
        "        }\n"
        "        if (keyCode == KeyEvent.KEYCODE_PAGE_UP) mKindlePageUpDown = down && !canceled;\n"
        "        if (keyCode == KeyEvent.KEYCODE_PAGE_DOWN) mKindlePageDownDown = down && !canceled;\n"
        "        if (mKindlePageUpDown && mKindlePageDownDown) {\n"
        "            if (!mKindleChordConsumed) {\n"
        "                mKindleChordConsumed = true;\n"
        "                com.android.server.wm.KindleEinkManager.triggerFullRefresh();\n"
        "            }\n"
        "            return -1;\n"
        "        }\n"
        "        if (mKindleChordConsumed) {\n"
        "            if (!mKindlePageUpDown && !mKindlePageDownDown) mKindleChordConsumed = false;\n"
        "            return -1;\n"
        "        }\n"
        "        final ContentResolver cr = mContext.getContentResolver();\n"
        "        final boolean autoSwap = Settings.System.getIntForUser(\n"
        "                cr, \"kindle_page_key_auto_rotate\", 1, UserHandle.USER_CURRENT) != 0;\n"
        "        final boolean userInvert = Settings.System.getIntForUser(\n"
        "                cr, \"kindle_page_key_inverted\", 0, UserHandle.USER_CURRENT) != 0;\n"
        "        final boolean asVolume = Settings.System.getIntForUser(\n"
        "                cr, \"kindle_page_key_as_volume\", 0, UserHandle.USER_CURRENT) != 0;\n"
        "        boolean rotFlip = false;\n"
        "        if (autoSwap && mDefaultDisplayRotation != null) {\n"
        "            final int rot = mDefaultDisplayRotation.getRotation();\n"
        "            rotFlip = (rot == android.view.Surface.ROTATION_180
                    || rot == android.view.Surface.ROTATION_270);\n"
        "        }\n"
        "        final boolean flip = rotFlip ^ userInvert;\n"
        "        if (!flip && !asVolume) return 0;\n"
        "        boolean isUp = (keyCode == KeyEvent.KEYCODE_PAGE_UP);\n"
        "        if (flip) isUp = !isUp;\n"
        "        final int newCode = asVolume\n"
        "                ? (isUp ? KeyEvent.KEYCODE_VOLUME_UP : KeyEvent.KEYCODE_VOLUME_DOWN)\n"
        "                : (isUp ? KeyEvent.KEYCODE_PAGE_UP : KeyEvent.KEYCODE_PAGE_DOWN);\n"
        "        final KeyEvent remapped = new KeyEvent(\n"
        "                event.getDownTime(), event.getEventTime(), event.getAction(),\n"
        "                newCode, event.getRepeatCount(), event.getMetaState(),\n"
        "                event.getDeviceId(), event.getScanCode(),\n"
        "                event.getFlags() | KeyEvent.FLAG_FROM_SYSTEM, event.getSource());\n"
        "        android.hardware.input.InputManager.getInstance().injectInputEvent(\n"
        "                remapped, android.hardware.input.InputManager.INJECT_INPUT_EVENT_MODE_ASYNC);\n"
        "        return -1;\n"
        "    }",
    )

    # 5. Settings: install KindleOasisSettingsActivity + Manifest + top_level_settings.xml
    dst_set = os.path.join(
        AOSP,
        "packages/apps/Settings/src/com/android/settings/kindle/KindleOasisSettingsActivity.java",
    )
    os.makedirs(os.path.dirname(dst_set), exist_ok=True)
    shutil.copy2(os.path.join(PATCH_DIR, "KindleOasisSettingsActivity.java"), dst_set)
    print("INSTALLED: KindleOasisSettingsActivity.java")

    patch_file(
        "packages/apps/Settings/AndroidManifest.xml",
        ".kindle.KindleOasisSettingsActivity",
        "        <!-- Settings -->",
        "        <!-- Kindle Oasis E-Ink & Reader Settings -->\n"
        "        <activity android:name=\".kindle.KindleOasisSettingsActivity\"\n"
        "                  android:label=\"Kindle Oasis · E-Ink\"\n"
        "                  android:theme=\"@android:style/Theme.DeviceDefault.Light\"\n"
        "                  android:exported=\"true\">\n"
        "            <intent-filter>\n"
        "                <action android:name=\"com.amazon.kindle.oasis.EINK_SETTINGS\" />\n"
        "                <category android:name=\"android.intent.category.DEFAULT\" />\n"
        "            </intent-filter>\n"
        "        </activity>\n\n"
        "        <!-- Settings -->",
    )
    patch_file(
        "packages/apps/Settings/res/xml/top_level_settings.xml",
        "top_level_kindle_oasis",
        "    <Preference\n"
        "        android:key=\"top_level_network\"",
        "    <Preference\n"
        "        android:key=\"top_level_kindle_oasis\"\n"
        "        android:title=\"Kindle Oasis · E-Ink\"\n"
        "        android:summary=\"E-Ink 센터 · 페이지 버튼 · 배터리 커버\"\n"
        "        android:icon=\"@drawable/ic_homepage_display\"\n"
        "        android:order=\"-130\">\n"
        "        <intent\n"
        "            android:action=\"com.amazon.kindle.oasis.EINK_SETTINGS\"\n"
        "            android:targetPackage=\"com.android.settings\"\n"
        "            android:targetClass=\"com.android.settings.kindle.KindleOasisSettingsActivity\" />\n"
        "    </Preference>\n\n"
        "    <Preference\n"
        "        android:key=\"top_level_network\"",
    )
    print("ALL AOSP 11 KINDLE OASIS PATCHES APPLIED CLEANLY.")


if __name__ == "__main__":
    main()
