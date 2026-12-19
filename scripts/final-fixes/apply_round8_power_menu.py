#!/usr/bin/env python3
"""Android 10-style right-side white power panel for the E-Ink Kindle Oasis."""
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')
SUI = AOSP / 'frameworks/base/packages/SystemUI'
RES = SUI / 'res'

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:90])
    path.write_text(s.replace(old, new, count))

def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)

write(RES / 'drawable/duet_global_actions_panel_bg.xml', """<?xml version="1.0" encoding="utf-8"?>
<!-- E-Ink power panel: white with a solid black outline (A10-style side column). -->
<shape xmlns:android="http://schemas.android.com/apk/res/android"
       android:shape="rectangle">
    <solid android:color="#FFFFFFFF" />
    <stroke android:width="2dp" android:color="#FF000000" />
    <corners android:radius="4dp" />
</shape>
""")

write(RES / 'drawable/duet_global_actions_item_bg.xml', """<?xml version="1.0" encoding="utf-8"?>
<selector xmlns:android="http://schemas.android.com/apk/res/android">
    <item android:state_pressed="true">
        <shape android:shape="rectangle">
            <solid android:color="#FFE5E5E5" />
            <corners android:radius="2dp" />
        </shape>
    </item>
    <item>
        <shape android:shape="rectangle">
            <solid android:color="#00000000" />
        </shape>
    </item>
</selector>
""")

write(RES / 'layout/duet_global_actions_panel.xml', """<?xml version="1.0" encoding="utf-8"?>
<LinearLayout xmlns:android="http://schemas.android.com/apk/res/android"
    android:id="@+id/global_actions_container"
    android:layout_width="match_parent"
    android:layout_height="match_parent"
    android:orientation="vertical"
    android:gravity="top|end"
    android:paddingTop="@dimen/global_actions_top_padding"
    android:paddingEnd="12dp"
    android:clipChildren="false"
    android:clipToPadding="false">

    <!-- Android 10 style: vertical icon+label column near the power button. -->
    <com.android.systemui.globalactions.GlobalActionsFlatLayout
        android:id="@id/global_actions_view"
        android:layout_width="180dp"
        android:layout_height="wrap_content"
        android:orientation="vertical"
        android:theme="@style/qs_theme"
        android:background="@drawable/duet_global_actions_panel_bg"
        android:padding="8dp"
        android:clipChildren="false"
        android:clipToPadding="false">

        <LinearLayout
            android:id="@android:id/list"
            android:layout_width="match_parent"
            android:layout_height="wrap_content"
            android:orientation="vertical"
            android:gravity="center_horizontal" />

        <LinearLayout
            android:id="@+id/separated_button"
            android:layout_width="match_parent"
            android:layout_height="wrap_content"
            android:orientation="vertical"
            android:gravity="center_horizontal"
            android:visibility="gone" />

        <LinearLayout
            android:id="@+id/global_actions_controls"
            android:layout_width="match_parent"
            android:layout_height="wrap_content"
            android:orientation="vertical"
            android:visibility="gone" />
    </com.android.systemui.globalactions.GlobalActionsFlatLayout>

    <FrameLayout
        android:id="@+id/global_actions_lock_message_container"
        android:layout_width="match_parent"
        android:layout_height="0dp"
        android:visibility="gone">
        <TextView
            android:id="@+id/global_actions_lock_message"
            android:layout_width="match_parent"
            android:layout_height="wrap_content"
            android:textColor="#FF000000"
            android:textSize="16sp" />
    </FrameLayout>
</LinearLayout>
""")

write(RES / 'layout/duet_global_actions_item.xml', """<?xml version="1.0" encoding="utf-8"?>
<com.android.systemui.globalactions.GlobalActionsItem
    xmlns:android="http://schemas.android.com/apk/res/android"
    android:layout_width="match_parent"
    android:layout_height="wrap_content"
    android:minHeight="100dp"
    android:orientation="vertical"
    android:gravity="center"
    android:paddingTop="14dp"
    android:paddingBottom="14dp"
    android:paddingStart="8dp"
    android:paddingEnd="8dp"
    android:background="@drawable/duet_global_actions_item_bg"
    android:clickable="true"
    android:focusable="true">

    <ImageView
        android:id="@*android:id/icon"
        android:layout_width="32dp"
        android:layout_height="32dp"
        android:layout_gravity="center_horizontal"
        android:scaleType="centerInside"
        android:tint="#FF000000"
        android:importantForAccessibility="no" />

    <TextView
        android:id="@*android:id/message"
        android:layout_width="match_parent"
        android:layout_height="wrap_content"
        android:layout_marginTop="10dp"
        android:gravity="center"
        android:maxLines="1"
        android:ellipsize="end"
        android:textColor="#FF000000"
        android:textSize="16sp"
        android:fontFamily="sans-serif-medium" />
</com.android.systemui.globalactions.GlobalActionsItem>
""")

p = SUI / 'src/com/android/systemui/globalactions/GlobalActionsDialog.java'

# 1. SinglePressAction item layout: A10-style vertical item on E-Ink.
patch(p,
"""        public View create(
                Context context, View convertView, ViewGroup parent, LayoutInflater inflater) {
            View v = inflater.inflate(com.android.systemui.R.layout.global_actions_grid_item_v2,
                    parent, false /* attach */);

            ImageView icon = v.findViewById(R.id.icon);
            TextView messageView = v.findViewById(R.id.message);
            messageView.setSelected(true); // necessary for marquee to work

            icon.setImageDrawable(getIcon(context));
            icon.setScaleType(ScaleType.CENTER_CROP);
""",
"""        public View create(
                Context context, View convertView, ViewGroup parent, LayoutInflater inflater) {
            boolean kindlePanel = SystemProperties.getBoolean(
                    "ro.kindle.still_animations", false);
            int layout = kindlePanel
                    ? com.android.systemui.R.layout.duet_global_actions_item
                    : com.android.systemui.R.layout.global_actions_grid_item_v2;
            View v = inflater.inflate(layout, parent, false /* attach */);

            ImageView icon = v.findViewById(R.id.icon);
            TextView messageView = v.findViewById(R.id.message);
            messageView.setSelected(true); // necessary for marquee to work

            icon.setImageDrawable(getIcon(context));
            if (!kindlePanel) {
                icon.setScaleType(ScaleType.CENTER_CROP);
            }
""")

# 2. ToggleAction item layout for consistency.
patch(p,
"""            willCreate();

            View v = inflater.inflate(com.android.systemui.R.layout.global_actions_grid_item_v2,
                    parent, false /* attach */);

            ImageView icon = (ImageView) v.findViewById(R.id.icon);
""",
"""            willCreate();

            boolean kindlePanel = SystemProperties.getBoolean(
                    "ro.kindle.still_animations", false);
            int layout = kindlePanel
                    ? com.android.systemui.R.layout.duet_global_actions_item
                    : com.android.systemui.R.layout.global_actions_grid_item_v2;
            View v = inflater.inflate(layout, parent, false /* attach */);

            ImageView icon = (ImageView) v.findViewById(R.id.icon);
""")

# 3. ActionsDialog: use the A10-style right-side panel on E-Ink.
patch(p,
"""        private void initializeLayout() {
            setContentView(com.android.systemui.R.layout.global_actions_grid_v2);
            fixNavBarClipping();
""",
"""        private void initializeLayout() {
            boolean kindlePanel = SystemProperties.getBoolean(
                    "ro.kindle.still_animations", false);
            setContentView(kindlePanel
                    ? com.android.systemui.R.layout.duet_global_actions_panel
                    : com.android.systemui.R.layout.global_actions_grid_v2);
            fixNavBarClipping();
""")
patch(p,
"""            initializeWalletView();
            if (mBackgroundDrawable == null) {
""",
"""            if (kindlePanel) {
                // Tapping the transparent area around the panel dismisses the menu.
                mContainer.setOnClickListener(v -> dismiss());
            } else {
                initializeWalletView();
            }
            if (mBackgroundDrawable == null) {
""")

print('round8 power menu edits applied')
