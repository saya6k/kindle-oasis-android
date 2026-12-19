// SPDX-License-Identifier: Apache-2.0
package com.android.settings.kindle;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.os.SystemProperties;
import android.provider.Settings;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * High-contrast E-Ink settings screen for Amazon Kindle Oasis (duet):
 *  - E-Ink Center (global & per-app profiles: mode, auto full refresh, dither,
 *    dark enhance, light filter, animation filter, instant full refresh)
 *  - Page button controls (180-deg auto-swap, invert, volume-key mode)
 *  - Dual battery status (main cell + detachable battery cover)
 */
public class KindleOasisSettingsActivity extends Activity {
    private static final String KEY_GLOBAL_PROFILE = "kindle_eink_global_profile";
    private static final String KEY_APP_PROFILES = "kindle_eink_app_profiles";
    private static final String KEY_PAGE_AUTO_ROTATE = "kindle_page_key_auto_rotate";
    private static final String KEY_PAGE_INVERTED = "kindle_page_key_inverted";
    private static final String KEY_PAGE_AS_VOLUME = "kindle_page_key_as_volume";
    private static final String PROP_REFRESH_SEQ = "sys.kindle.epd.full_refresh_seq";

    private static final String[] MODE_LABELS = {
            "선명 (GC16)", "균형 (GL16)", "빠름 (DU)", "초고속 (A2)"
    };
    private static final int[] MODE_VALUES = {0, 1, 4, 5};

    private static final String[] REFRESH_LABELS = {
            "끄기", "매 1회", "매 3회", "매 5회", "매 10회", "매 15회", "매 20회"
    };
    private static final int[] REFRESH_VALUES = {0, 1, 3, 5, 10, 15, 20};

    private static final String[] DITHER_LABELS = {"자동", "16계조", "2계조", "흑백"};
    private static final String[] LEVEL_LABELS = {"0 (기본)", "1", "2", "3", "4", "5"};
    private static final String[] ANIM_LABELS = {
            "끄기 (0 ms)", "100 ms", "200 ms", "350 ms", "500 ms"
    };
    private static final int[] ANIM_VALUES = {0, 100, 200, 350, 500};

    private LinearLayout mContainer;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setTitle("Kindle Oasis · E-Ink 설정");

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.WHITE);
        mContainer = new LinearLayout(this);
        mContainer.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(16);
        mContainer.setPadding(pad, pad, pad, pad);
        scroll.addView(mContainer);
        setContentView(scroll);
    }

    @Override
    protected void onResume() {
        super.onResume();
        rebuildUi();
    }

    private void rebuildUi() {
        mContainer.removeAllViews();
        int[] prof = parseProfile(readGlobalProfile());

        addSection("E-Ink 센터");
        addActionRow("지금 전체 화면 새로고침", "잔상 제거 (GC16)", v -> triggerRefresh());
        addActionRow("화면 갱신 모드", labelForValue(MODE_VALUES, MODE_LABELS, prof[0]),
                v -> pickChoice("화면 갱신 모드", MODE_LABELS, indexOf(MODE_VALUES, prof[0]), idx -> {
                    prof[0] = MODE_VALUES[idx];
                    saveGlobalProfile(prof);
                }));
        addActionRow("자동 전체 새로고침", labelForValue(REFRESH_VALUES, REFRESH_LABELS, prof[4]),
                v -> pickChoice("자동 전체 새로고침", REFRESH_LABELS, indexOf(REFRESH_VALUES, prof[4]), idx -> {
                    prof[4] = REFRESH_VALUES[idx];
                    saveGlobalProfile(prof);
                }));
        addActionRow("디더링 모드", DITHER_LABELS[clamp(prof[3], 0, DITHER_LABELS.length - 1)],
                v -> pickChoice("디더링 모드", DITHER_LABELS, clamp(prof[3], 0, DITHER_LABELS.length - 1), idx -> {
                    prof[3] = idx;
                    saveGlobalProfile(prof);
                }));
        addActionRow("글자 진하게 (어둡게)", LEVEL_LABELS[clamp(prof[1], 0, 5)],
                v -> pickChoice("글자 진하게", LEVEL_LABELS, clamp(prof[1], 0, 5), idx -> {
                    prof[1] = idx;
                    saveGlobalProfile(prof);
                }));
        addActionRow("배경 밝게 (배경 정리)", LEVEL_LABELS[clamp(prof[2], 0, 5)],
                v -> pickChoice("배경 밝게", LEVEL_LABELS, clamp(prof[2], 0, 5), idx -> {
                    prof[2] = idx;
                    saveGlobalProfile(prof);
                }));
        addActionRow("애니메이션 필터", labelForValue(ANIM_VALUES, ANIM_LABELS, prof[5]),
                v -> pickChoice("애니메이션 필터", ANIM_LABELS, indexOf(ANIM_VALUES, prof[5]), idx -> {
                    prof[5] = ANIM_VALUES[idx];
                    saveGlobalProfile(prof);
                }));
        addActionRow("앱별 E-Ink 프로필", countAppProfiles() + "개 앱 개별 설정됨",
                v -> showAppProfilePicker());

        addSection("물리 페이지 버튼");
        addSwitchRow("180° 회전 시 버튼 자동 전환",
                "기기를 뒤집어 잡으면 위/아래 페이지 버튼 자동 교환",
                getSysInt(KEY_PAGE_AUTO_ROTATE, 1) != 0,
                checked -> setSysInt(KEY_PAGE_AUTO_ROTATE, checked ? 1 : 0));
        addSwitchRow("페이지 버튼 위/아래 반전",
                "기본 위/아래 방향 반대로 사용",
                getSysInt(KEY_PAGE_INVERTED, 0) != 0,
                checked -> setSysInt(KEY_PAGE_INVERTED, checked ? 1 : 0));
        addSwitchRow("페이지 버튼을 볼륨 키로 사용",
                "볼륨 키로 페이지를 넘기는 전자책 앱 호환",
                getSysInt(KEY_PAGE_AS_VOLUME, 0) != 0,
                checked -> setSysInt(KEY_PAGE_AS_VOLUME, checked ? 1 : 0));

        addSection("배터리 및 연결");
        addInfoRow("배터리 상태", formatBatterySummary());
        addActionRow("블루투스 오디오 (A2DP)", "블루투스 이어폰·스피커 연결 설정 열기",
                v -> startActivity(new Intent(Settings.ACTION_BLUETOOTH_SETTINGS)));
    }

    private void showAppProfilePicker() {
        PackageManager pm = getPackageManager();
        List<ApplicationInfo> apps = pm.getInstalledApplications(0);
        List<ApplicationInfo> userApps = new ArrayList<>();
        for (ApplicationInfo ai : apps) {
            if (pm.getLaunchIntentForPackage(ai.packageName) != null) {
                userApps.add(ai);
            }
        }
        Collections.sort(userApps, (a, b) ->
                pm.getApplicationLabel(a).toString().compareToIgnoreCase(
                        pm.getApplicationLabel(b).toString()));

        Map<String, String> existing = readAppProfiles();
        String[] labels = new String[userApps.size()];
        for (int i = 0; i < userApps.size(); i++) {
            ApplicationInfo ai = userApps.get(i);
            String mark = existing.containsKey(ai.packageName) ? "  [개별 설정]" : "";
            labels[i] = pm.getApplicationLabel(ai) + mark;
        }
        new AlertDialog.Builder(this)
                .setTitle("앱별 E-Ink 프로필")
                .setItems(labels, (d, which) -> editSingleAppProfile(userApps.get(which)))
                .setNegativeButton("닫기", null)
                .show();
    }

    private void editSingleAppProfile(ApplicationInfo ai) {
        String title = getPackageManager().getApplicationLabel(ai).toString();
        String[] choices = {
                "전역 기본값 사용 (개별 설정 삭제)",
                "독서 선명 (GC16, 글자 진하게 1, 매 10회)",
                "독서 균형 (GL16, 매 10회)",
                "웹·목록 빠름 (DU, 매 15회)",
                "스크롤 초고속 (A2, 필터 100 ms)"
        };
        String[] specs = {null, "0,1,0,0,10,0", "1,0,0,0,10,0", "4,0,0,0,15,0", "5,0,0,0,20,100"};
        new AlertDialog.Builder(this)
                .setTitle(title)
                .setItems(choices, (d, which) -> {
                    Map<String, String> map = readAppProfiles();
                    if (specs[which] == null) map.remove(ai.packageName);
                    else map.put(ai.packageName, specs[which]);
                    saveAppProfiles(map);
                    rebuildUi();
                })
                .setNegativeButton("취소", null)
                .show();
    }

    private String formatBatterySummary() {
        String raw = SystemProperties.get("vendor.kindle.battery.status", "");
        if (!TextUtils.isEmpty(raw)) {
            String[] p = raw.split(",");
            if (p.length >= 5) {
                boolean docked = "1".equals(p[0]);
                boolean usb = "1".equals(p[1]);
                String mainPct = p[2];
                String coverPct = p[3];
                String combinedPct = p[4];
                StringBuilder sb = new StringBuilder();
                if (docked) {
                    sb.append("합산 ").append(combinedPct).append("% (본체 ")
                      .append(mainPct).append("% · 배터리 커버 ")
                      .append("-1".equals(coverPct) ? "연결됨" : coverPct + "%")
                      .append(")");
                } else {
                    sb.append("본체 ").append(mainPct).append("% · 배터리 커버 미장착");
                }
                if (usb) sb.append(" · USB 충전 중");
                return sb.toString();
            }
        }
        return "배터리 정보 대기 중";
    }

    private void triggerRefresh() {
        int seq = SystemProperties.getInt(PROP_REFRESH_SEQ, 0) + 1;
        SystemProperties.set(PROP_REFRESH_SEQ, Integer.toString(seq));
    }

    private String readGlobalProfile() {
        String s = Settings.System.getString(getContentResolver(), KEY_GLOBAL_PROFILE);
        return TextUtils.isEmpty(s) ? "1,0,0,0,10,0" : s;
    }

    private void saveGlobalProfile(int[] p) {
        String spec = p[0] + "," + p[1] + "," + p[2] + "," + p[3] + "," + p[4] + "," + p[5];
        Settings.System.putString(getContentResolver(), KEY_GLOBAL_PROFILE, spec);
        rebuildUi();
    }

    private Map<String, String> readAppProfiles() {
        Map<String, String> map = new LinkedHashMap<>();
        String raw = Settings.System.getString(getContentResolver(), KEY_APP_PROFILES);
        if (!TextUtils.isEmpty(raw)) {
            for (String e : raw.split(";")) {
                int eq = e.indexOf('=');
                if (eq > 0 && eq + 1 < e.length()) {
                    map.put(e.substring(0, eq).trim(), e.substring(eq + 1).trim());
                }
            }
        }
        return map;
    }

    private void saveAppProfiles(Map<String, String> map) {
        StringBuilder sb = new StringBuilder();
        for (Map.Entry<String, String> e : map.entrySet()) {
            if (sb.length() > 0) sb.append(';');
            sb.append(e.getKey()).append('=').append(e.getValue());
        }
        Settings.System.putString(getContentResolver(), KEY_APP_PROFILES, sb.toString());
    }

    private int countAppProfiles() {
        return readAppProfiles().size();
    }

    private static int[] parseProfile(String spec) {
        int[] out = {1, 0, 0, 0, 10, 0};
        String[] parts = spec.split(",");
        for (int i = 0; i < out.length && i < parts.length; i++) {
            try { out[i] = Integer.parseInt(parts[i].trim()); } catch (NumberFormatException ignored) {}
        }
        return out;
    }

    private int getSysInt(String key, int def) {
        return Settings.System.getInt(getContentResolver(), key, def);
    }

    private void setSysInt(String key, int val) {
        Settings.System.putInt(getContentResolver(), key, val);
    }

    private interface IntConsumer { void accept(int idx); }
    private interface BoolConsumer { void accept(boolean checked); }

    private void pickChoice(String title, String[] labels, int current, IntConsumer cb) {
        new AlertDialog.Builder(this)
                .setTitle(title)
                .setSingleChoiceItems(labels, current, (d, which) -> {
                    d.dismiss();
                    cb.accept(which);
                })
                .setNegativeButton("취소", null)
                .show();
    }

    private void addSection(String title) {
        TextView tv = new TextView(this);
        tv.setText(title);
        tv.setTextColor(Color.BLACK);
        tv.setTextSize(15);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setPadding(0, dp(14), 0, dp(6));
        mContainer.addView(tv);
        addDivider(2);
    }

    private void addActionRow(String title, String summary, View.OnClickListener listener) {
        LinearLayout row = makeRow();
        row.setOnClickListener(listener);
        addTitleSummary(row, title, summary);
        mContainer.addView(row);
        addDivider(1);
    }

    private void addInfoRow(String title, String summary) {
        LinearLayout row = makeRow();
        addTitleSummary(row, title, summary);
        mContainer.addView(row);
        addDivider(1);
    }

    private void addSwitchRow(String title, String summary, boolean checked, BoolConsumer cb) {
        LinearLayout row = makeRow();
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout textCol = new LinearLayout(this);
        textCol.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f);
        textCol.setLayoutParams(lp);
        addTitleSummary(textCol, title, summary);

        Switch sw = new Switch(this);
        sw.setChecked(checked);
        sw.setOnCheckedChangeListener((b, isChecked) -> cb.accept(isChecked));
        row.setOnClickListener(v -> sw.setChecked(!sw.isChecked()));

        row.addView(textCol);
        row.addView(sw);
        mContainer.addView(row);
        addDivider(1);
    }

    private LinearLayout makeRow() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.VERTICAL);
        row.setPadding(dp(4), dp(12), dp(4), dp(12));
        return row;
    }

    private void addTitleSummary(LinearLayout parent, String title, String summary) {
        TextView t = new TextView(this);
        t.setText(title);
        t.setTextColor(Color.BLACK);
        t.setTextSize(16);
        parent.addView(t);

        TextView s = new TextView(this);
        s.setText(summary);
        s.setTextColor(Color.DKGRAY);
        s.setTextSize(13);
        parent.addView(s);
    }

    private void addDivider(int heightDp) {
        View v = new View(this);
        v.setBackgroundColor(heightDp > 1 ? Color.BLACK : Color.LTGRAY);
        v.setLayoutParams(new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(heightDp)));
        mContainer.addView(v);
    }

    private int dp(int v) {
        return Math.round(v * getResources().getDisplayMetrics().density);
    }

    private static int clamp(int v, int lo, int hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    private static int indexOf(int[] arr, int val) {
        for (int i = 0; i < arr.length; i++) if (arr[i] == val) return i;
        return 0;
    }

    private static String labelForValue(int[] vals, String[] labels, int val) {
        return labels[indexOf(vals, val)];
    }
}
