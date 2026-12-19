#!/usr/bin/env python3
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')
K49 = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/k49')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

# 1. Opaque black nav icons on the flat white panel.
p = AOSP / 'frameworks/base/packages/SystemUI/src/com/android/systemui/statusbar/policy/KeyButtonDrawable.java'
patch(p,
"""    public void setDarkIntensity(float intensity) {
        mState.mDarkIntensity = intensity;
        final int color = (int) ArgbEvaluator.getInstance()
                .evaluate(intensity, mState.mLightColor, mState.mDarkColor);
        updateShadowAlpha();
        setColorFilter(new PorterDuffColorFilter(color, Mode.SRC_ATOP));
    }
""",
"""    public void setDarkIntensity(float intensity) {
        mState.mDarkIntensity = intensity;
        final int color;
        if (android.os.SystemProperties.getBoolean("ro.kindle.flat_quick_panel", false)) {
            // The E-Ink bars are opaque white; SettingsLib's dark single-tone color is
            // 60% black and looked translucent, so use solid black.
            color = 0xFF000000;
        } else {
            color = (int) ArgbEvaluator.getInstance()
                    .evaluate(intensity, mState.mLightColor, mState.mDarkColor);
        }
        updateShadowAlpha();
        setColorFilter(new PorterDuffColorFilter(color, Mode.SRC_ATOP));
    }
""")

# 2. Do not auto-dim/lights-out the E-Ink nav buttons (alpha 0.7 looked transparent).
p = AOSP / 'frameworks/base/packages/SystemUI/src/com/android/systemui/statusbar/phone/NavigationBarTransitions.java'
patch(p,
"""    @Override
    protected boolean isLightsOut(int mode) {
        return super.isLightsOut(mode) || (mAllowAutoDimWallpaperNotVisible && mAutoDim
                && !mWallpaperVisible && mode != MODE_WARNING);
    }
""",
"""    @Override
    protected boolean isLightsOut(int mode) {
        if (android.os.SystemProperties.getBoolean("ro.kindle.flat_quick_panel", false)) {
            return false;
        }
        return super.isLightsOut(mode) || (mAllowAutoDimWallpaperNotVisible && mAutoDim
                && !mWallpaperVisible && mode != MODE_WARNING);
    }
""")

# 3. Pillfer bottom-edge swipes for the transient nav bar so the app doesn't scroll/redraw.
p = AOSP / 'frameworks/base/services/core/java/com/android/server/wm/DisplayPolicy.java'
patch(p,
"import android.view.InputEventReceiver;\n",
"import android.view.InputEventReceiver;\nimport android.view.InputMonitor;\n")
patch(p,
"import android.view.View;\n",
"import android.view.View;\nimport android.view.ViewConfiguration;\n")
patch(p,
"    @VisibleForTesting\n    InputConsumer mInputConsumer = null;\n",
"""    @VisibleForTesting
    InputConsumer mInputConsumer = null;

    private InputMonitor mKindleNavMonitor;
    private InputEventReceiver mKindleNavReceiver;
    private boolean mKindleNavTracking;
    private boolean mKindleNavPilfered;
    private float mKindleNavDownX, mKindleNavDownY;
    private long mKindleNavDownTime;
""")
patch(p,
"""    void systemReady() {
        mSystemGestures.systemReady();
        if (mService.mPointerLocationEnabled) {
            setPointerLocationEnabled(true);
        }
    }
""",
"""    void systemReady() {
        mSystemGestures.systemReady();
        initKindleNavGestureMonitor();
        if (mService.mPointerLocationEnabled) {
            setPointerLocationEnabled(true);
        }
    }

    private void initKindleNavGestureMonitor() {
        if (!android.os.SystemProperties.getBoolean("ro.kindle.immersive_bars", false)
                || !mDisplayContent.isDefaultDisplay) {
            return;
        }
        try {
            mKindleNavMonitor = InputManager.getInstance().monitorGestureInput(
                    "kindle-nav-swipe", getDisplayId());
            mKindleNavReceiver = new InputEventReceiver(mKindleNavMonitor.getInputChannel(),
                    mHandler.getLooper()) {
                @Override
                public void onInputEvent(InputEvent event) {
                    if (event instanceof MotionEvent) {
                        handleKindleNavGesture((MotionEvent) event);
                    }
                    finishInputEvent(event, false /* handled */);
                }
            };
        } catch (Throwable t) {
            Slog.w(TAG, "Unable to monitor bottom nav swipe", t);
        }
    }

    private void handleKindleNavGesture(MotionEvent event) {
        final int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            final int height = mDisplayContent.getBounds().height();
            final int start = mContext.getResources().getDimensionPixelSize(
                    com.android.internal.R.dimen.status_bar_height);
            mKindleNavTracking = event.getY() >= height - Math.max(start, 1);
            mKindleNavPilfered = false;
            mKindleNavDownX = event.getX();
            mKindleNavDownY = event.getY();
            mKindleNavDownTime = event.getEventTime();
            return;
        }
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            mKindleNavTracking = false;
            mKindleNavPilfered = false;
            return;
        }
        if (action != MotionEvent.ACTION_MOVE || !mKindleNavTracking || mKindleNavPilfered) {
            return;
        }
        final long elapsed = event.getEventTime() - mKindleNavDownTime;
        final float dx = Math.abs(event.getX() - mKindleNavDownX);
        final float dy = mKindleNavDownY - event.getY();
        final int slop = Math.max(6, ViewConfiguration.get(mContext).getScaledTouchSlop() / 2);
        if (elapsed > 500) {
            mKindleNavTracking = false;
        } else if (dy > slop && dy > dx) {
            mKindleNavTracking = false;
            mKindleNavPilfered = true;
            if (mKindleNavMonitor != null) {
                try {
                    mKindleNavMonitor.pilferPointers();
                } catch (Throwable ignored) {
                }
            }
            synchronized (mLock) {
                if (mNavigationBar != null && mNavigationBarPosition == NAV_BAR_BOTTOM) {
                    requestTransientBars(mNavigationBar);
                }
            }
        } else if (dx > slop * 2) {
            mKindleNavTracking = false;
        }
    }
""")

# 4. Preinit Wi-Fi: release wlan0 cleanly before Android starts; don't fight over it.
p = K49 / 'a10/init'
patch(p,
"""		while :; do
			# Android's own wpa_supplicant takes wlan0 over: two on one interface
			# fight over it, so this one steps aside (SSH then rides on Android's
			# connection). Until then, keep wlan0 up for this one.
			pre=$(cat /tmp/wpa.pid 2>/dev/null)
			if [ -n "$(pidof wpa_supplicant | tr ' ' '\\n' | grep -vx "$pre")" ]; then
				[ -n "$pre" ] && kill $pre 2>/dev/null && rm -f /tmp/wpa.pid && k "WIFI: Android's wpa_supplicant is up, preinit's stopped"
			else
				ip link show wlan0 | grep -q '<[^>]*UP' || ip link set wlan0 up
			fi
			# netd's policy routing ends in "unreachable" for networks it doesn't own.
""",
"""		while :; do
			# preinit's wpa_supplicant is released before handoff (below);
			# SSH stays up and rides on Android's own Wi-Fi connection.
			# netd's policy routing ends in "unreachable" for networks it doesn't own.
""")
patch(p,
""") </dev/null >/dev/null 2>&1 &
fi
umount /kus; losetup -d /dev/loop7
""",
""") </dev/null >/dev/null 2>&1 &
fi
# Release wlan0 before Android starts: keeping preinit's wpa_supplicant
# connected while Android's Wi-Fi HAL resets wlan0 leaves brcmfmac with a
# stale CONNECTING state, so Android's first scans fail until Wi-Fi is
# toggled. Disconnect cleanly first; dropbear stays up and answers once
# Android's own Wi-Fi connects.
pre=$(cat /tmp/wpa.pid 2>/dev/null)
/usr/bin/wpa_cli -i wlan0 disconnect >/dev/null 2>&1
/usr/bin/wpa_cli -i wlan0 terminate >/dev/null 2>&1
[ -n "$pre" ] && kill "$pre" 2>/dev/null
rm -f /tmp/wpa.pid
ip link set wlan0 down 2>/dev/null
k "WIFI: preinit's wpa_supplicant released wlan0 before Android handoff"
umount /kus; losetup -d /dev/loop7
""")

# 5. Opt-in debug logging for the display pipeline (off unless debug.duet.*.log=true).
p = K49.parent / 'aosp11/device/amazon/duet/gralloc/framebuffer.cpp'
patch(p,
"""int send(Device* d, const duet::PanelUpdate& plan) {
    duet::EpdcUpdate update{};
""",
"""int send(Device* d, const duet::PanelUpdate& plan) {
    if (property_get_bool("debug.duet.epdc.log", false)) {
        ALOGI("EPDC send rect=[%d,%d][%d,%d] wf=%u full=%d",
              plan.rect.top, plan.rect.left, plan.rect.bottom, plan.rect.right,
              uint32_t(plan.waveform), plan.full ? 1 : 0);
    }
    duet::EpdcUpdate update{};
""")

p = AOSP / 'device/amazon/duet/composer/DuetComposerHal.cpp'
patch(p,
"""            if (full) {
                damage[0] = screen;
                dcount = 1;
            }

            duet::Rect changed[kMaxDamage];
            size_t ccount = 0;
            for (size_t i = 0; i < dcount; ++i) {
                if (duet::compose(dlayers.data(), dlayers.size(), canvas_, damage[i]) || full) {
                    changed[ccount++] = damage[i];
                }
            }
""",
"""            if (full) {
                damage[0] = screen;
                dcount = 1;
            }

            duet::Rect changed[kMaxDamage];
            size_t ccount = 0;
            for (size_t i = 0; i < dcount; ++i) {
                if (duet::compose(dlayers.data(), dlayers.size(), canvas_, damage[i]) || full) {
                    changed[ccount++] = damage[i];
                }
            }
            if (property_get_bool("debug.duet.composer.log", false)) {
                ALOGI("compose full=%d geom=%d canvas=%d dcount=%zu damage0=[%d,%d][%d,%d] ccount=%zu changed0=[%d,%d][%d,%d]",
                      full ? 1 : 0, geometryChanged_ ? 1 : 0, canvasCurrent_ ? 1 : 0, dcount,
                      dcount ? damage[0].left : 0, dcount ? damage[0].top : 0,
                      dcount ? damage[0].right : 0, dcount ? damage[0].bottom : 0,
                      ccount, ccount ? changed[0].left : 0, ccount ? changed[0].top : 0,
                      ccount ? changed[0].right : 0, ccount ? changed[0].bottom : 0);
            }
""")

print('round3 edits applied')
