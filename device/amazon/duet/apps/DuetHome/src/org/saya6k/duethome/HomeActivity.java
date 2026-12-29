package org.saya6k.duethome;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorMatrix;
import android.graphics.ColorMatrixColorFilter;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.os.BatteryManager;
import android.os.Bundle;
import android.text.TextUtils;
import android.text.format.DateFormat;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.GridView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.text.Collator;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * License-clean E-Ink home for Kindle Oasis: clock, date, battery, and a grid of
 * installed launcher activities on a plain white background, with no transitions.
 */
public class HomeActivity extends Activity {
    private static final String PKG_BROWSER = "org.chromium.webview_shell";
    private static final String PKG_FILES = "com.android.documentsui";
    private static final String PKG_SETTINGS = "com.android.settings";

    private static final int ICON_DP = 68;

    private final List<AppEntry> entries = new ArrayList<>();
    private AppAdapter adapter;
    private TextView timeView;
    private TextView dateView;
    private TextView batteryView;
    private boolean receiverRegistered;
    private boolean resumed;
    private boolean appsStale = true;

    // Kept for the activity's lifetime: listing the apps decodes every icon, so it is only
    // repeated when an app changed.
    private final BroadcastReceiver appsReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            appsStale = true;
            if (resumed) {
                reloadApps();
            }
        }
    };

    private final BroadcastReceiver tickReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            String action = intent.getAction();
            if (Intent.ACTION_BATTERY_CHANGED.equals(action)) {
                updateBattery(intent);
            } else {
                updateClock();
            }
        }
    };

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        IntentFilter packages = new IntentFilter(Intent.ACTION_PACKAGE_ADDED);
        packages.addAction(Intent.ACTION_PACKAGE_REMOVED);
        packages.addAction(Intent.ACTION_PACKAGE_CHANGED);
        packages.addDataScheme("package");
        registerReceiver(appsReceiver, packages);
        getWindow().setBackgroundDrawable(new ColorDrawable(Color.WHITE));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.WHITE);
        root.setPadding(dp(32), dp(36), dp(32), dp(12));

        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.BOTTOM);
        header.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        left.setLayoutParams(new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        timeView = new TextView(this);
        timeView.setTextColor(Color.BLACK);
        timeView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 64);
        timeView.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
        timeView.setIncludeFontPadding(false);
        left.addView(timeView);

        dateView = new TextView(this);
        dateView.setTextColor(Color.BLACK);
        dateView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        dateView.setPadding(0, dp(8), 0, 0);
        left.addView(dateView);
        header.addView(left);

        batteryView = new TextView(this);
        batteryView.setTextColor(Color.BLACK);
        batteryView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        batteryView.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        batteryView.setGravity(Gravity.END);
        batteryView.setPadding(dp(16), 0, 0, dp(4));
        header.addView(batteryView);
        root.addView(header);

        View rule = new View(this);
        rule.setBackgroundColor(Color.BLACK);
        LinearLayout.LayoutParams ruleParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, Math.max(1, dp(1)));
        ruleParams.topMargin = dp(24);
        ruleParams.bottomMargin = dp(12);
        root.addView(rule, ruleParams);

        GridView grid = new GridView(this);
        grid.setNumColumns(3);
        grid.setStretchMode(GridView.STRETCH_COLUMN_WIDTH);
        grid.setHorizontalSpacing(dp(12));
        grid.setVerticalSpacing(dp(20));
        grid.setSelector(new ColorDrawable(Color.TRANSPARENT));
        grid.setVerticalScrollBarEnabled(false);
        grid.setClipToPadding(false);
        grid.setPadding(0, dp(4), 0, dp(12));
        grid.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        grid.setOnItemClickListener((parent, view, position, id) -> launch(entries.get(position)));
        adapter = new AppAdapter();
        grid.setAdapter(adapter);
        root.addView(grid);

        setContentView(root);
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (!receiverRegistered) {
            IntentFilter filter = new IntentFilter();
            filter.addAction(Intent.ACTION_TIME_TICK);
            filter.addAction(Intent.ACTION_TIME_CHANGED);
            filter.addAction(Intent.ACTION_TIMEZONE_CHANGED);
            filter.addAction(Intent.ACTION_BATTERY_CHANGED);
            Intent sticky = registerReceiver(tickReceiver, filter);
            receiverRegistered = true;
            if (sticky != null) {
                updateBattery(sticky);
            }
        }
        updateClock();
        resumed = true;
        if (appsStale) {
            reloadApps();
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        unregisterReceiver(appsReceiver);
    }

    @Override
    protected void onPause() {
        super.onPause();
        resumed = false;
        if (receiverRegistered) {
            unregisterReceiver(tickReceiver);
            receiverRegistered = false;
        }
    }

    private void updateClock() {
        Date now = new Date();
        timeView.setText(DateFormat.getTimeFormat(this).format(now));
        dateView.setText(java.text.DateFormat.getDateInstance(
                java.text.DateFormat.FULL, Locale.getDefault()).format(now));
    }

    private void updateBattery(Intent intent) {
        int level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
        int scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
        int status = intent.getIntExtra(BatteryManager.EXTRA_STATUS, -1);
        if (level < 0 || scale <= 0) {
            batteryView.setText("");
            return;
        }
        int percent = Math.round(level * 100f / scale);
        boolean charging = status == BatteryManager.BATTERY_STATUS_CHARGING
                || status == BatteryManager.BATTERY_STATUS_FULL;
        batteryView.setText(charging
                ? getString(R.string.battery_charging, percent)
                : getString(R.string.battery_level, percent));
    }

    private void reloadApps() {
        appsStale = false;
        PackageManager pm = getPackageManager();
        Intent query = new Intent(Intent.ACTION_MAIN);
        query.addCategory(Intent.CATEGORY_LAUNCHER);
        List<ResolveInfo> resolved = pm.queryIntentActivities(query, 0);
        List<AppEntry> fresh = new ArrayList<>();
        Set<String> seenPackages = new HashSet<>();
        for (ResolveInfo info : resolved) {
            ActivityInfo activity = info.activityInfo;
            if (activity == null || getPackageName().equals(activity.packageName)) {
                continue;
            }
            if (!seenPackages.add(activity.packageName)) {
                continue;
            }
            String label = info.loadLabel(pm).toString();
            Drawable icon = einkIcon(info.loadIcon(pm));
            int priority = 10;
            if (PKG_BROWSER.equals(activity.packageName)) {
                label = getString(R.string.label_browser);
                icon = getDrawable(R.drawable.ic_browser);
                priority = 0;
            } else if (PKG_FILES.equals(activity.packageName)) {
                label = getString(R.string.label_files);
                icon = getDrawable(R.drawable.ic_files);
                priority = 1;
            } else if (PKG_SETTINGS.equals(activity.packageName)) {
                label = getString(R.string.label_settings);
                icon = getDrawable(R.drawable.ic_settings);
                priority = 2;
            }
            fresh.add(new AppEntry(label, icon, activity.packageName, activity.name, priority));
        }
        final Collator collator = Collator.getInstance(Locale.getDefault());
        Collections.sort(fresh, new Comparator<AppEntry>() {
            @Override
            public int compare(AppEntry a, AppEntry b) {
                if (a.priority != b.priority) {
                    return a.priority - b.priority;
                }
                return collator.compare(a.label, b.label);
            }
        });
        entries.clear();
        entries.addAll(fresh);
        adapter.notifyDataSetChanged();
    }

    /** An icon for a grey panel: in greys with more contrast, drawn once as a bitmap. */
    private Drawable einkIcon(Drawable icon) {
        final int size = dp(ICON_DP);
        final Bitmap bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
        final Canvas canvas = new Canvas(bitmap);
        final ColorMatrix grey = new ColorMatrix();
        grey.setSaturation(0);
        final float c = 1.5f;
        final float o = 127.5f * (1 - c);
        grey.postConcat(new ColorMatrix(new float[] {
                c, 0, 0, 0, o, 0, c, 0, 0, o, 0, 0, c, 0, o, 0, 0, 0, 1, 0}));
        final Paint paint = new Paint();
        paint.setColorFilter(new ColorMatrixColorFilter(grey));
        canvas.saveLayer(null, paint);
        icon.setBounds(0, 0, size, size);
        icon.draw(canvas);
        canvas.restore();
        return new BitmapDrawable(getResources(), bitmap);
    }

    private void launch(AppEntry entry) {
        Intent intent = new Intent(Intent.ACTION_MAIN);
        intent.addCategory(Intent.CATEGORY_LAUNCHER);
        intent.setComponent(new ComponentName(entry.packageName, entry.className));
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK
                | Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED);
        try {
            startActivity(intent);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, getString(R.string.launch_failed, entry.label),
                    Toast.LENGTH_SHORT).show();
        }
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private static final class AppEntry {
        final String label;
        final Drawable icon;
        final String packageName;
        final String className;
        final int priority;

        AppEntry(String label, Drawable icon, String packageName, String className, int priority) {
            this.label = label;
            this.icon = icon;
            this.packageName = packageName;
            this.className = className;
            this.priority = priority;
        }
    }

    private final class AppAdapter extends BaseAdapter {
        @Override
        public int getCount() {
            return entries.size();
        }

        @Override
        public AppEntry getItem(int position) {
            return entries.get(position);
        }

        @Override
        public long getItemId(int position) {
            return position;
        }

        @Override
        public View getView(int position, View convertView, ViewGroup parent) {
            LinearLayout item;
            if (convertView == null) {
                item = new LinearLayout(HomeActivity.this);
                item.setOrientation(LinearLayout.VERTICAL);
                item.setGravity(Gravity.CENTER_HORIZONTAL);
                item.setPadding(dp(8), dp(8), dp(8), dp(8));

                ImageView icon = new ImageView(HomeActivity.this);
                icon.setLayoutParams(new LinearLayout.LayoutParams(dp(ICON_DP), dp(ICON_DP)));
                icon.setScaleType(ImageView.ScaleType.FIT_CENTER);
                item.addView(icon);

                TextView label = new TextView(HomeActivity.this);
                label.setTextColor(Color.BLACK);
                label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
                label.setGravity(Gravity.CENTER);
                label.setMaxLines(1);
                label.setEllipsize(TextUtils.TruncateAt.END);
                LinearLayout.LayoutParams labelParams = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                labelParams.topMargin = dp(10);
                label.setLayoutParams(labelParams);
                item.addView(label);
            } else {
                item = (LinearLayout) convertView;
            }
            AppEntry entry = entries.get(position);
            ((ImageView) item.getChildAt(0)).setImageDrawable(entry.icon);
            ((TextView) item.getChildAt(1)).setText(entry.label);
            return item;
        }
    }
}
