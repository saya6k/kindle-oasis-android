#!/usr/bin/env python3
"""No replaced-window GC16 flash when the power menu opens or closes."""
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:90])
    path.write_text(s.replace(old, new, count))

p = AOSP / 'frameworks/base/packages/SystemUI/src/com/android/systemui/globalactions/GlobalActionsDialog.java'
if 'no_flash_dialog' not in p.read_text():
    patch(p,
"""import android.os.Handler;
""",
"""import android.os.Handler;
import android.os.Looper;
""")
    patch(p,
"""        private final Runnable mOnRotateCallback;
        private final boolean mControlsAvailable;
""",
"""        private final Runnable mOnRotateCallback;
        private final boolean mControlsAvailable;
        private final Handler mNoFlashHandler = new Handler(Looper.getMainLooper());
        private final Runnable mClearNoFlash = () ->
                SystemProperties.set("sys.kindle.epd.no_flash_dialog", "0");
""")
    patch(p,
"""        @Override
        public void show() {
            super.show();
            mShowing = true;
""",
"""        @Override
        public void show() {
            if (SystemProperties.getBoolean("ro.kindle.still_animations", false)) {
                // Skip DuetComposerHal's replaced-window GC16 for this dialog's
                // full-screen transparent window (show and dismiss).
                mNoFlashHandler.removeCallbacks(mClearNoFlash);
                SystemProperties.set("sys.kindle.epd.no_flash_dialog", "1");
            }
            super.show();
            mShowing = true;
""")
    patch(p,
"""            mSysUiState.setFlag(SYSUI_STATE_GLOBAL_ACTIONS_SHOWING, false)
                    .commitUpdate(mContext.getDisplayId());
            super.dismiss();
        }
""",
"""            mSysUiState.setFlag(SYSUI_STATE_GLOBAL_ACTIONS_SHOWING, false)
                    .commitUpdate(mContext.getDisplayId());
            super.dismiss();
            if (SystemProperties.getBoolean("ro.kindle.still_animations", false)) {
                mNoFlashHandler.removeCallbacks(mClearNoFlash);
                mNoFlashHandler.postDelayed(mClearNoFlash, 500);
            }
        }
""")

c = AOSP / 'device/amazon/duet/composer/DuetComposerHal.cpp'
if 'no_flash_dialog' not in c.read_text():
    patch(c,
"""            const bool softOverlay =
                    property_get_bool("sys.kindle.epd.no_flash_overlay", false);
""",
"""            const bool softOverlay =
                    property_get_bool("sys.kindle.epd.no_flash_overlay", false) ||
                    property_get_bool("sys.kindle.epd.no_flash_dialog", false);
""")

print('round10 power menu no-flash edits applied')
