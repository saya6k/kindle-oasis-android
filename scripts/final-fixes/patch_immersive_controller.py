#!/usr/bin/env python3
"""Block client-side WindowInsetsController show/animations for status + nav bars on duet."""
import os

ROOT = "/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11"
p = os.path.join(ROOT, "frameworks/base/core/java/android/view/InsetsController.java")
s = open(p, encoding="utf-8").read()
tag = "KINDLE_STRIP_BAR_TYPES"
if tag in s:
    print("[SKIP] already patched")
    raise SystemExit(0)
old = """    private void controlAnimationUnchecked(@InsetsType int types,
            @Nullable CancellationSignal cancellationSignal,
            WindowInsetsAnimationControlListener listener, Rect frame, boolean fromIme,
            long durationMs, Interpolator interpolator,
            @AnimationType int animationType,
            @LayoutInsetsDuringAnimation int layoutInsetsDuringAnimation,
            boolean useInsetsAnimationThread) {
        if ((types & mTypesBeingCancelled) != 0) {"""
new = """    private void controlAnimationUnchecked(@InsetsType int types,
            @Nullable CancellationSignal cancellationSignal,
            WindowInsetsAnimationControlListener listener, Rect frame, boolean fromIme,
            long durationMs, Interpolator interpolator,
            @AnimationType int animationType,
            @LayoutInsetsDuringAnimation int layoutInsetsDuringAnimation,
            boolean useInsetsAnimationThread) {
        // KINDLE_STRIP_BAR_TYPES: status/nav bars are server-controlled and hidden;
        // never let an app show or animate them.
        if (android.os.SystemProperties.getBoolean("ro.kindle.immersive_bars", false)) {
            types &= ~(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
        }
        if ((types & mTypesBeingCancelled) != 0) {"""
assert old in s, "anchor missing"
open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
print("[PATCH] InsetsController KINDLE_STRIP_BAR_TYPES")
