// SPDX-License-Identifier: Apache-2.0
package com.android.server.wm;

import android.content.ContentResolver;
import android.content.Context;
import android.database.ContentObserver;
import android.net.Uri;
import android.os.Handler;
import android.os.SystemProperties;
import android.os.UserHandle;
import android.provider.Settings;
import android.text.TextUtils;
import android.util.Slog;

import java.util.HashMap;
import java.util.Map;

/**
 * Manages global and per-app E-Ink display profiles for Amazon Kindle Oasis (duet).
 * Publishes active profile values to sys.kindle.epd.* read by gralloc.duet and
 * the native HWC 2.1 composer.
 */
public final class KindleEinkManager {
    private static final String TAG = "KindleEinkManager";

    public static final String SETTING_GLOBAL_PROFILE = "kindle_eink_global_profile";
    public static final String SETTING_APP_PROFILES = "kindle_eink_app_profiles";
    public static final String PROP_REFRESH_SEQ = "sys.kindle.epd.full_refresh_seq";

    // Default: GL16 balanced (mode=1), dark=0, light=0, dither=auto(0), autoRefresh=10, anim=0ms
    private static final String DEFAULT_PROFILE = "1,0,0,0,10,0";

    private static volatile KindleEinkManager sInstance;

    private final Context mContext;
    private final Object mLock = new Object();
    private String mGlobalProfile = DEFAULT_PROFILE;
    private final Map<String, String> mAppProfiles = new HashMap<>();
    private String mCurrentPackage = "";

    private KindleEinkManager(Context context, Handler handler) {
        mContext = context;
        reloadLocked();
        ContentResolver cr = context.getContentResolver();
        ContentObserver obs = new ContentObserver(handler) {
            @Override
            public void onChange(boolean selfChange, Uri uri) {
                synchronized (mLock) {
                    reloadLocked();
                    applyLocked(mCurrentPackage);
                }
            }
        };
        cr.registerContentObserver(Settings.System.getUriFor(SETTING_GLOBAL_PROFILE),
                false, obs, UserHandle.USER_ALL);
        cr.registerContentObserver(Settings.System.getUriFor(SETTING_APP_PROFILES),
                false, obs, UserHandle.USER_ALL);
        synchronized (mLock) {
            applyLocked("");
        }
    }

    public static void init(Context context, Handler handler) {
        if (sInstance == null && context != null) {
            sInstance = new KindleEinkManager(context, handler);
        }
    }

    public static void onForegroundPackageChanged(String packageName) {
        KindleEinkManager inst = sInstance;
        if (inst == null || TextUtils.isEmpty(packageName)) return;
        synchronized (inst.mLock) {
            if (packageName.equals(inst.mCurrentPackage)) return;
            inst.mCurrentPackage = packageName;
            inst.applyLocked(packageName);
        }
    }

    public static void triggerFullRefresh() {
        try {
            int seq = SystemProperties.getInt(PROP_REFRESH_SEQ, 0) + 1;
            SystemProperties.set(PROP_REFRESH_SEQ, Integer.toString(seq));
        } catch (RuntimeException e) {
            Slog.w(TAG, "Failed to bump " + PROP_REFRESH_SEQ, e);
        }
    }

    private void reloadLocked() {
        ContentResolver cr = mContext.getContentResolver();
        String global = Settings.System.getStringForUser(
                cr, SETTING_GLOBAL_PROFILE, UserHandle.USER_CURRENT);
        mGlobalProfile = TextUtils.isEmpty(global) ? DEFAULT_PROFILE : global;

        mAppProfiles.clear();
        String raw = Settings.System.getStringForUser(
                cr, SETTING_APP_PROFILES, UserHandle.USER_CURRENT);
        if (!TextUtils.isEmpty(raw)) {
            for (String entry : raw.split(";")) {
                int eq = entry.indexOf('=');
                if (eq > 0 && eq + 1 < entry.length()) {
                    mAppProfiles.put(entry.substring(0, eq).trim(),
                            entry.substring(eq + 1).trim());
                }
            }
        }
    }

    private void applyLocked(String pkg) {
        String spec = mAppProfiles.get(pkg);
        if (TextUtils.isEmpty(spec)) spec = mGlobalProfile;
        String[] parts = spec.split(",");
        int mode = parseInt(parts, 0, 1);
        int dark = parseInt(parts, 1, 0);
        int light = parseInt(parts, 2, 0);
        int dither = parseInt(parts, 3, 0);
        int autoRefresh = parseInt(parts, 4, 10);
        int animMs = parseInt(parts, 5, 0);

        setProp("sys.kindle.epd.active_mode", mode);
        setProp("sys.kindle.epd.dark_enhance", dark);
        setProp("sys.kindle.epd.light_filter", light);
        setProp("sys.kindle.epd.dither_mode", dither);
        setProp("sys.kindle.epd.auto_refresh_count", autoRefresh);
        setProp("sys.kindle.epd.anim_filter_ms", animMs);
    }

    private static int parseInt(String[] arr, int idx, int def) {
        if (idx >= arr.length) return def;
        try {
            return Integer.parseInt(arr[idx].trim());
        } catch (NumberFormatException e) {
            return def;
        }
    }

    private static void setProp(String key, int val) {
        try {
            SystemProperties.set(key, Integer.toString(val));
        } catch (RuntimeException e) {
            Slog.w(TAG, "Failed to set " + key, e);
        }
    }
}
