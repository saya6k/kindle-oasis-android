#!/usr/bin/env python3
"""Kindle Oasis (duet) AOSP 11: always hide status + nav bars; swipe up shows nav bar transiently."""
import os

ROOT = "/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11"


def patch(rel, tag, old, new):
    p = os.path.join(ROOT, rel)
    s = open(p, encoding="utf-8").read()
    if tag in s:
        print("[SKIP]", rel, tag)
        return
    assert old in s, f"Anchor missing in {rel} for {tag}"
    open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
    print("[PATCH]", rel, tag)


# 1. Client-side InsetsController: every window treats status + navigation bars as hidden.
consumer = "frameworks/base/core/java/android/view/InsetsSourceConsumer.java"
patch(consumer,
      "import static android.view.InsetsState.ITYPE_STATUS_BAR;",
      "import static android.view.InsetsState.getDefaultVisibility;\n"
      "import static android.view.InsetsState.toPublicType;",
      "import static android.view.InsetsState.getDefaultVisibility;\n"
      "import static android.view.InsetsState.toPublicType;\n"
      "import static android.view.InsetsState.ITYPE_NAVIGATION_BAR;\n"
      "import static android.view.InsetsState.ITYPE_STATUS_BAR;")
patch(consumer,
      "kindleForceHidden(type) ? false",
      "        mRequestedVisible = getDefaultVisibility(type);\n"
      "    }",
      "        mRequestedVisible = kindleForceHidden(type) ? false : getDefaultVisibility(type);\n"
      "    }\n\n"
      "    // KINDLE_FORCE_HIDDEN_BARS: status/nav bars stay hidden unless the server shows them transiently.\n"
      "    private static boolean kindleForceHidden(int type) {\n"
      "        return (type == ITYPE_STATUS_BAR || type == ITYPE_NAVIGATION_BAR)\n"
      "                && android.os.SystemProperties.getBoolean(\"ro.kindle.immersive_bars\", false);\n"
      "    }")
patch(consumer,
      "if (kindleForceHidden(mType))",
      "    protected void setRequestedVisible(boolean requestedVisible) {\n"
      "        if (mRequestedVisible != requestedVisible) {",
      "    protected void setRequestedVisible(boolean requestedVisible) {\n"
      "        if (kindleForceHidden(mType)) {\n"
      "            requestedVisible = false;\n"
      "        }\n"
      "        if (mRequestedVisible != requestedVisible) {")

# 2. Server-side InsetsSourceProvider: default hidden for status/nav bar sources.
provider = "frameworks/base/services/core/java/com/android/server/wm/InsetsSourceProvider.java"
patch(provider,
      "mClientVisible = kindleForceHidden(source.getType())",
      "        mClientVisible = InsetsState.getDefaultVisibility(source.getType());\n"
      "        mSource = source;",
      "        mClientVisible = kindleForceHidden(source.getType())\n"
      "                ? false : InsetsState.getDefaultVisibility(source.getType());\n"
      "        mSource = source;\n"
      "        if (kindleForceHidden(source.getType())) {\n"
      "            mSource.setVisible(false);\n"
      "        }")
patch(provider,
      "private static boolean kindleForceHidden(int type)",
      "    InsetsSourceProvider(InsetsSource source, InsetsStateController stateController,\n"
      "            DisplayContent displayContent) {",
      "    private static boolean kindleForceHidden(int type) {\n"
      "        return (type == ITYPE_STATUS_BAR || type == ITYPE_NAVIGATION_BAR)\n"
      "                && android.os.SystemProperties.getBoolean(\"ro.kindle.immersive_bars\", false);\n"
      "    }\n\n"
      "    private boolean defaultClientVisibility() {\n"
      "        return kindleForceHidden(mSource.getType())\n"
      "                ? false : InsetsState.getDefaultVisibility(mSource.getType());\n"
      "    }\n\n"
      "    InsetsSourceProvider(InsetsSource source, InsetsStateController stateController,\n"
      "            DisplayContent displayContent) {")
p = os.path.join(ROOT, provider)
s = open(p, encoding="utf-8").read()
s = s.replace("setClientVisible(InsetsState.getDefaultVisibility(mSource.getType()));",
              "setClientVisible(defaultClientVisibility());")
open(p, "w", encoding="utf-8").write(s)
print("[PATCH] InsetsSourceProvider defaultClientVisibility() call sites")

# 3. DisplayPolicy: swipe from bottom edge shows only the navigation bar transiently (overlay).
patch("frameworks/base/services/core/java/com/android/server/wm/DisplayPolicy.java",
      "kindleForceHiddenBarsTransient",
      "            if (controlTarget == null || controlTarget == getNotificationShade()) {\n"
      "                // No transient mode on lockscreen (in notification shade window).\n"
      "                return;\n"
      "            }\n",
      "            if (controlTarget == null || controlTarget == getNotificationShade()) {\n"
      "                // No transient mode on lockscreen (in notification shade window).\n"
      "                return;\n"
      "            }\n\n"
      "            // kindleForceHiddenBarsTransient: status bar is never shown; bottom swipe\n"
      "            // reveals only the navigation bar as a transient overlay (no app relayout).\n"
      "            if (android.os.SystemProperties.getBoolean(\"ro.kindle.immersive_bars\", false)) {\n"
      "                if (swipeTarget == mNavigationBar) {\n"
      "                    mDisplayContent.getInsetsPolicy().showTransient(IntArray.wrap(\n"
      "                            new int[]{ITYPE_NAVIGATION_BAR}));\n"
      "                }\n"
      "                mImmersiveModeConfirmation.confirmCurrentPrompt();\n"
      "                return;\n"
      "            }\n")

# 4. PolicyControl: suppress the first-run immersive mode confirmation cling.
patch("frameworks/base/services/core/java/com/android/server/wm/PolicyControl.java",
      "ro.kindle.immersive_bars",
      "    static boolean disableImmersiveConfirmation(String pkg) {\n"
      "        return (sImmersivePreconfirmationsFilter != null",
      "    static boolean disableImmersiveConfirmation(String pkg) {\n"
      "        if (android.os.SystemProperties.getBoolean(\"ro.kindle.immersive_bars\", false)) {\n"
      "            return true;\n"
      "        }\n"
      "        return (sImmersivePreconfirmationsFilter != null")

# 5. SystemUI: E-Ink mode labels (Clear/Normal/Fast), remove obsolete nav auto-hide toggle.
patch("frameworks/base/packages/SystemUI/res/values-ko/duet_strings.xml",
      "duet_mode_balanced\">일반",
      "    <string name=\"duet_mode_clear\">선명 (GC16)</string>\n"
      "    <string name=\"duet_mode_balanced\">균형 (GL16)</string>\n"
      "    <string name=\"duet_mode_fast\">빠름 (DU)</string>\n"
      "    <string name=\"duet_nav_autohide_on\">하단 바: 앱에서 자동 숨김 (올려서 표시)</string>\n"
      "    <string name=\"duet_nav_autohide_off\">하단 바: 항상 표시</string>",
      "    <string name=\"duet_mode_clear\">선명</string>\n"
      "    <string name=\"duet_mode_balanced\">일반</string>\n"
      "    <string name=\"duet_mode_fast\">빠름</string>")
patch("frameworks/base/packages/SystemUI/res/values/duet_strings.xml",
      "duet_mode_balanced\">Normal",
      "    <string name=\"duet_mode_clear\">Clear</string>\n"
      "    <string name=\"duet_mode_balanced\">Balanced</string>\n"
      "    <string name=\"duet_mode_fast\">Fast</string>\n"
      "    <string name=\"duet_nav_autohide_on\">Nav bar: Auto-hide in reader apps</string>\n"
      "    <string name=\"duet_nav_autohide_off\">Nav bar: Always shown</string>",
      "    <string name=\"duet_mode_clear\">Clear</string>\n"
      "    <string name=\"duet_mode_balanced\">Normal</string>\n"
      "    <string name=\"duet_mode_fast\">Fast</string>")
patch("frameworks/base/packages/SystemUI/res/layout/duet_quick_panel.xml",
      "nav auto-hide toggle removed",
      "    <!-- Navigation bar auto-hide toggle -->\n"
      "    <TextView\n"
      "        android:id=\"@+id/duet_quick_nav_autohide\"\n"
      "        android:layout_width=\"match_parent\"\n"
      "        android:layout_height=\"44dp\"\n"
      "        android:layout_marginTop=\"8dp\"\n"
      "        android:background=\"@drawable/duet_quick_cell_off\"\n"
      "        android:gravity=\"center\"\n"
      "        android:textColor=\"#FF000000\"\n"
      "        android:textSize=\"14sp\"\n"
      "        android:textStyle=\"bold\" />\n\n",
      "    <!-- nav auto-hide toggle removed: bars always hidden, swipe from bottom to reveal -->\n\n")
qp = "frameworks/base/packages/SystemUI/src/com/android/systemui/duet/DuetQuickPanelActivity.java"
patch(qp,
      "Nav bar is always hidden (no toggle)",
      "    private TextView mNavAutoHide;\n"
      "    private static final String IMMERSIVE_APPS = \"immersive.navigation=apps,-com.woody.pebbledesk,-com.android.settings\";\n",
      "    // Nav bar is always hidden (no toggle).\n")
patch(qp,
      "Nav bar auto-hide toggle removed",
      "        mNavAutoHide = findViewById(R.id.duet_quick_nav_autohide);\n"
      "        mNavAutoHide.setOnClickListener(v -> {\n"
      "            boolean next = !isNavAutoHide();\n"
      "            Settings.Global.putString(getContentResolver(), \"policy_control\",\n"
      "                    next ? IMMERSIVE_APPS : \"null\");\n"
      "            updateNavAutoHide();\n"
      "        });\n",
      "        // Nav bar auto-hide toggle removed.\n")
patch(qp,
      "Nav bar is always hidden (swipe up from bottom to reveal).",
      "        updateEinkMode();\n"
      "        updateNavAutoHide();\n",
      "        updateEinkMode();\n"
      "        // Nav bar is always hidden (swipe up from bottom to reveal).\n")
patch(qp,
      "Nav bar auto-hide toggle removed (always hidden; swipe up from bottom).",
      "    private boolean isNavAutoHide() {\n"
      "        String v = Settings.Global.getString(getContentResolver(), \"policy_control\");\n"
      "        return v != null && v.contains(\"immersive.navigation\");\n"
      "    }\n\n"
      "    private void updateNavAutoHide() {\n"
      "        mNavAutoHide.setText(isNavAutoHide()\n"
      "                ? R.string.duet_nav_autohide_on : R.string.duet_nav_autohide_off);\n"
      "    }\n\n",
      "    // Nav bar auto-hide toggle removed (always hidden; swipe up from bottom).\n\n")

print("DONE")
