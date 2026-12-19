#!/usr/bin/env python3
"""Force dark navigation-bar icons on the white opaque E-Ink bar."""
import os

ROOT = "/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11"
rel = "frameworks/base/packages/SystemUI/src/com/android/systemui/statusbar/phone/LightBarTransitionsController.java"
p = os.path.join(ROOT, rel)
s = open(p, encoding="utf-8").read()

if "ro.kindle.flat_quick_panel" in s:
    print("[SKIP] already patched")
    raise SystemExit(0)

old = """    public void setIconsDark(boolean dark, boolean animate) {
        if (!animate) {"""
new = """    private static boolean kindleOpaqueWhiteBar() {
        return android.os.SystemProperties.getBoolean("ro.kindle.flat_quick_panel", false);
    }

    public void setIconsDark(boolean dark, boolean animate) {
        // E-Ink opaque bars are pure white: always use dark (black) icons.
        if (kindleOpaqueWhiteBar()) {
            dark = true;
        }
        if (!animate) {"""
assert old in s
s = s.replace(old, new, 1)

old = """    public float getCurrentDarkIntensity() {
        return mDarkIntensity;
    }"""
new = """    public float getCurrentDarkIntensity() {
        return kindleOpaqueWhiteBar() ? 1.0f : mDarkIntensity;
    }"""
assert old in s
s = s.replace(old, new, 1)

old = """    private void setIconTintInternal(float darkIntensity) {
        mDarkIntensity = darkIntensity;
        dispatchDark();
    }

    private void dispatchDark() {
        mApplier.applyDarkIntensity(MathUtils.lerp(mDarkIntensity, 0f, mDozeAmount));
    }"""
new = """    private void setIconTintInternal(float darkIntensity) {
        if (kindleOpaqueWhiteBar()) {
            darkIntensity = 1.0f;
        }
        mDarkIntensity = darkIntensity;
        dispatchDark();
    }

    private void dispatchDark() {
        mApplier.applyDarkIntensity(kindleOpaqueWhiteBar() ? 1.0f
                : MathUtils.lerp(mDarkIntensity, 0f, mDozeAmount));
    }"""
assert old in s
s = s.replace(old, new, 1)

open(p, "w", encoding="utf-8").write(s)
print("[PATCH]", rel)
