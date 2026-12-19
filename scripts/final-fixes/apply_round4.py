#!/usr/bin/env python3
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

# --- Quick panel Wi-Fi icon: real signal icon, white when active, black when off ---
p = AOSP / 'frameworks/base/packages/SystemUI/res/layout/duet_quick_panel.xml'
patch(p,
"""            <ImageView
                android:id="@+id/duet_quick_wifi_icon"
                style="@style/DuetQuickIcon"
                android:src="@drawable/ic_qs_wifi_4" />
""",
"""            <ImageView
                android:id="@+id/duet_quick_wifi_icon"
                style="@style/DuetQuickIcon"
                android:src="@drawable/ic_qs_wifi_0" />
""")

p = AOSP / 'frameworks/base/packages/SystemUI/src/com/android/systemui/duet/DuetQuickPanelActivity.java'
patch(p,
"import android.net.wifi.WifiManager;\n",
"import android.net.wifi.SupplicantState;\nimport android.net.wifi.WifiInfo;\nimport android.net.wifi.WifiManager;\n")
patch(p,
"""    private static final int LIGHT_STEPS = 24;
    private static final long REPAINT_DELAY_MS = 350;
""",
"""    private static final int LIGHT_STEPS = 24;
    private static final long REPAINT_DELAY_MS = 350;
    private static final long NO_FLASH_CLEAR_DELAY_MS = 500;

    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private final Runnable mClearNoFlash = () ->
            SystemProperties.set("sys.kindle.epd.no_flash_overlay", "0");
""")
patch(p,
"""    @Override
    protected void onCreate(Bundle savedInstanceState) {
        overridePendingTransition(0, 0);
        super.onCreate(savedInstanceState);
        setContentView(R.layout.duet_quick_panel);
""",
"""    @Override
    protected void onCreate(Bundle savedInstanceState) {
        overridePendingTransition(0, 0);
        // Avoid the replaced-window GC16 black flash while the panel opens/closes.
        SystemProperties.set("sys.kindle.epd.no_flash_overlay", "1");
        mHandler.removeCallbacks(mClearNoFlash);
        super.onCreate(savedInstanceState);
        setContentView(R.layout.duet_quick_panel);
""")
patch(p,
"""        mWifiCell.setOnClickListener(v -> {
            if (mWifi != null) {
                boolean next = !mWifi.isWifiEnabled();
                mWifi.setWifiEnabled(next);
                styleToggle(mWifiCell, mWifiIcon, mWifiLabel, next);
            }
        });
""",
"""        mWifiCell.setOnClickListener(v -> {
            if (mWifi != null) {
                boolean next = !mWifi.isWifiEnabled();
                mWifi.setWifiEnabled(next);
                updateWifiIcon(next);
                styleToggle(mWifiCell, mWifiIcon, mWifiLabel, next);
            }
        });
""")
patch(p,
"""        IntentFilter filter = new IntentFilter();
        filter.addAction(WifiManager.WIFI_STATE_CHANGED_ACTION);
        filter.addAction(BluetoothAdapter.ACTION_STATE_CHANGED);
""",
"""        IntentFilter filter = new IntentFilter();
        filter.addAction(WifiManager.WIFI_STATE_CHANGED_ACTION);
        filter.addAction(WifiManager.NETWORK_STATE_CHANGED_ACTION);
        filter.addAction(WifiManager.RSSI_CHANGED_ACTION);
        filter.addAction(BluetoothAdapter.ACTION_STATE_CHANGED);
""")
patch(p,
"""    @Override
    protected void onStop() {
        try {
            unregisterReceiver(mStateReceiver);
        } catch (Exception ignored) {
        }
        super.onStop();
    }
""",
"""    @Override
    protected void onStop() {
        try {
            unregisterReceiver(mStateReceiver);
        } catch (Exception ignored) {
        }
        super.onStop();
        mHandler.removeCallbacks(mClearNoFlash);
        mHandler.postDelayed(mClearNoFlash, NO_FLASH_CLEAR_DELAY_MS);
    }

    @Override
    protected void onDestroy() {
        mHandler.removeCallbacks(mClearNoFlash);
        mHandler.postDelayed(mClearNoFlash, NO_FLASH_CLEAR_DELAY_MS);
        super.onDestroy();
    }
""")
patch(p,
"""    private void updateToggles() {
        boolean wifiOn = mWifi != null && (mWifi.getWifiState() == WifiManager.WIFI_STATE_ENABLED
                || mWifi.getWifiState() == WifiManager.WIFI_STATE_ENABLING);
        styleToggle(mWifiCell, mWifiIcon, mWifiLabel, wifiOn);
""",
"""    private void updateToggles() {
        boolean wifiOn = mWifi != null && (mWifi.getWifiState() == WifiManager.WIFI_STATE_ENABLED
                || mWifi.getWifiState() == WifiManager.WIFI_STATE_ENABLING);
        updateWifiIcon(wifiOn);
        styleToggle(mWifiCell, mWifiIcon, mWifiLabel, wifiOn);
""")
patch(p,
"""    private void styleToggle(View cell, ImageView icon, TextView label, boolean active) {
""",
"""    private void updateWifiIcon(boolean wifiOn) {
        int res = R.drawable.ic_qs_wifi_0;
        if (wifiOn && mWifi != null) {
            int level = 0;
            try {
                WifiInfo info = mWifi.getConnectionInfo();
                if (info != null && info.getNetworkId() != -1
                        && info.getSupplicantState() == SupplicantState.COMPLETED
                        && info.getRssi() > -127 && info.getRssi() < 0) {
                    level = WifiManager.calculateSignalLevel(info.getRssi(), 5);
                }
            } catch (Exception ignored) {
            }
            final int[] icons = {
                    com.android.internal.R.drawable.ic_wifi_signal_0,
                    com.android.internal.R.drawable.ic_wifi_signal_1,
                    com.android.internal.R.drawable.ic_wifi_signal_2,
                    com.android.internal.R.drawable.ic_wifi_signal_3,
                    com.android.internal.R.drawable.ic_wifi_signal_4
            };
            res = icons[Math.max(0, Math.min(4, level))];
        }
        mWifiIcon.setImageResource(res);
    }

    private void styleToggle(View cell, ImageView icon, TextView label, boolean active) {
""")

# --- No GC16 black flash for transient nav bar and Quick Panel ---
p = AOSP / 'device/amazon/duet/composer/DuetComposerHal.cpp'
patch(p,
"""        if (canvasCurrent_) {
            std::vector<duet::Rect> replacedRects;
            for (const auto& kv : curFrames) {
                if (prevFrames_.find(kv.first) == prevFrames_.end())
                    replacedRects.push_back(kv.second);
            }
            for (const auto& kv : prevFrames_) {
                if (curFrames.find(kv.first) == curFrames.end())
                    replacedRects.push_back(kv.second);
            }
            if (!replacedRects.empty())
                panel_->replaced(fb_, replacedRects.data(), replacedRects.size());
        }
""",
"""        if (canvasCurrent_) {
            const bool softOverlay =
                    property_get_bool("sys.kindle.epd.no_flash_overlay", false);
            auto skipGc16Replace = [&](const duet::Rect& r) {
                if (softOverlay) return true;
                // Transient navigation bar (full-width bottom strip): show/hide
                // with a normal exact update instead of flashing GC16 black.
                const int h = r.bottom - r.top;
                return canvas_.width > 0 && r.left == 0 && r.right == canvas_.width
                        && r.bottom == canvas_.height && h > 0 && h <= 128;
            };
            std::vector<duet::Rect> replacedRects;
            for (const auto& kv : curFrames) {
                if (prevFrames_.find(kv.first) == prevFrames_.end()
                        && !skipGc16Replace(kv.second))
                    replacedRects.push_back(kv.second);
            }
            for (const auto& kv : prevFrames_) {
                if (curFrames.find(kv.first) == curFrames.end()
                        && !skipGc16Replace(kv.second))
                    replacedRects.push_back(kv.second);
            }
            if (!replacedRects.empty())
                panel_->replaced(fb_, replacedRects.data(), replacedRects.size());
        }
""")

print('round4 edits applied')
