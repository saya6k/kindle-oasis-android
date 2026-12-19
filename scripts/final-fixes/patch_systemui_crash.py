#!/usr/bin/env python3
"""Fix SystemUI nav button inflation crash + make transient nav bar show/hide instant."""
import os

ROOT = "/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11"
SUI = os.path.join(ROOT, "frameworks/base/packages/SystemUI")


def write(rel, content):
    p = os.path.join(ROOT, rel)
    old = open(p, encoding="utf-8").read() if os.path.exists(p) else ""
    if old == content:
        print("[SKIP]", rel)
        return
    open(p, "w", encoding="utf-8").write(content)
    print("[WRITE]", rel)


def patch(rel, tag, old, new):
    p = os.path.join(ROOT, rel)
    s = open(p, encoding="utf-8").read()
    if tag in s:
        print("[SKIP]", rel, tag)
        return
    assert old in s, f"Anchor missing in {rel} for {tag}"
    open(p, "w", encoding="utf-8").write(s.replace(old, new, 1))
    print("[PATCH]", rel, tag)


write("frameworks/base/packages/SystemUI/res/layout/duet_nav_quick.xml", """<?xml version="1.0" encoding="utf-8"?>
<ImageView xmlns:android="http://schemas.android.com/apk/res/android"
    android:id="@+id/duet_quick"
    android:layout_width="@dimen/navigation_key_width"
    android:layout_height="match_parent"
    android:layout_weight="0"
    android:scaleType="center"
    android:src="@drawable/duet_ic_quick"
    android:contentDescription="@string/duet_quick_panel_title"
    android:paddingStart="@dimen/navigation_key_padding"
    android:paddingEnd="@dimen/navigation_key_padding" />
""")

write("frameworks/base/packages/SystemUI/res/layout/duet_nav_refresh.xml", """<?xml version="1.0" encoding="utf-8"?>
<ImageView xmlns:android="http://schemas.android.com/apk/res/android"
    android:id="@+id/duet_refresh"
    android:layout_width="@dimen/navigation_key_width"
    android:layout_height="match_parent"
    android:layout_weight="0"
    android:scaleType="center"
    android:src="@drawable/duet_ic_refresh"
    android:contentDescription="@string/duet_quick_refresh"
    android:paddingStart="@dimen/navigation_key_padding"
    android:paddingEnd="@dimen/navigation_key_padding" />
""")

patch("frameworks/base/services/core/java/com/android/server/wm/InsetsPolicy.java",
      "kindleInstantTransientBars",
      "            super(show, false /* hasCallbacks */, types, false /* disable */,",
      "            // kindleInstantTransientBars: zero-animation E-Ink transient show/hide\n"
      "            super(show, false /* hasCallbacks */, types, true /* disable */,")

print("DONE")
