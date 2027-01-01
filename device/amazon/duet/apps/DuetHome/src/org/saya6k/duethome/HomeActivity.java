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
import android.graphics.drawable.AdaptiveIconDrawable;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.os.Bundle;
import android.text.TextUtils;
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
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * License-clean E-Ink home for Kindle Oasis: a grid of installed launcher activities on a
 * plain white background, with no transitions. Time and battery are in the status bar.
 */
public class HomeActivity extends Activity {
    private static final String PKG_BROWSER = "org.chromium.webview_shell";
    private static final String PKG_FILES = "com.android.documentsui";
    private static final String PKG_SETTINGS = "com.android.settings";
    private static final int ICON_DP = 68;

    private final List<AppEntry> entries = new ArrayList<>();
    private AppAdapter adapter;
    private boolean resumed;

    // Kept for the activity's lifetime: listing the apps decodes every icon, so it is only
    // repeated when an app changed or, at boot, once the unlock makes the rest visible.
    private final BroadcastReceiver appsReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            appsStale = true;
            if (resumed) {
                reloadApps();
            }
        }
    };
    private boolean appsStale = true;

    @Override
    protected void onDestroy() {
        super.onDestroy();
        unregisterReceiver(appsReceiver);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        registerReceiver(appsReceiver, new IntentFilter(Intent.ACTION_USER_UNLOCKED));
        IntentFilter packages = new IntentFilter(Intent.ACTION_PACKAGE_ADDED);
        packages.addAction(Intent.ACTION_PACKAGE_REMOVED);
        packages.addAction(Intent.ACTION_PACKAGE_CHANGED);
        packages.addDataScheme("package");
        registerReceiver(appsReceiver, packages);
        getWindow().setBackgroundDrawable(new ColorDrawable(Color.WHITE));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.WHITE);
        root.setPadding(dp(32), dp(52), dp(32), dp(12));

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
        resumed = true;
        if (appsStale) {
            reloadApps();
        }
    }

    @Override
    protected void onPause() {
        super.onPause();
        resumed = false;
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

    /**
     * An icon for a grey panel: the app's own single-colour one, in black like the three drawn
     * here, or else its usual one in greys with more contrast. Drawn once, as a bitmap.
     */
    private Drawable einkIcon(Drawable icon) {
        final int size = dp(ICON_DP);
        final Bitmap bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
        final Canvas canvas = new Canvas(bitmap);
        final Drawable mono = icon instanceof AdaptiveIconDrawable
                ? ((AdaptiveIconDrawable) icon).getMonochrome() : null;
        if (mono != null) {
            // The layers of an adaptive icon are half as large again as what is seen of them.
            final int extra = Math.round(size * AdaptiveIconDrawable.getExtraInsetFraction());
            final Drawable black = mono.mutate();
            black.setTint(Color.BLACK);
            black.setBounds(-extra, -extra, size + extra, size + extra);
            black.draw(canvas);
        } else {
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
        }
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
