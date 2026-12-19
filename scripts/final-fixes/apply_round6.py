#!/usr/bin/env python3
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

# 1. DocumentsUI: no dim scrim behind the navigation drawer on E-Ink.
p = AOSP / 'packages/apps/DocumentsUI/src/com/android/documentsui/DrawerController.java'
patch(p,
"""        if (layout == null) {
            return new DummyDrawerController();
        }

        View drawer = activity.findViewById(R.id.drawer_roots);
""",
"""        if (layout == null) {
            return new DummyDrawerController();
        }
        if (android.os.SystemProperties.getBoolean("ro.kindle.still_animations", false)) {
            // E-Ink: no dimmed background behind the drawer (avoids a large dark refresh).
            layout.setScrimColor(android.graphics.Color.TRANSPARENT);
        }

        View drawer = activity.findViewById(R.id.drawer_roots);
""")

# 2. Files app E-Ink profile: keep global mode/dither but disable periodic GC16 flashes.
p = AOSP / 'frameworks/base/services/core/java/com/android/server/wm/KindleEinkManager.java'
patch(p,
"""    private static final String DEFAULT_PROFILE = "1,0,0,1,10,0";
""",
"""    private static final String DEFAULT_PROFILE = "1,0,0,1,10,0";
    private static final String DOCUMENTS_UI_PACKAGE = "com.android.documentsui";
""")
patch(p,
"""    private void applyLocked(String pkg) {
        String spec = mAppProfiles.get(pkg);
        if (TextUtils.isEmpty(spec)) spec = mGlobalProfile;
        String[] parts = spec.split(",");
""",
"""    private void applyLocked(String pkg) {
        String spec = mAppProfiles.get(pkg);
        if (TextUtils.isEmpty(spec)) {
            if (DOCUMENTS_UI_PACKAGE.equals(pkg)) {
                // Folder navigation emits many partial updates; periodic GC16 tile
                // clearing every 10 updates made the Files app flash/flicker. Keep the
                // global grey-level mode but skip automatic GC16 clears in this app
                // (the user can still trigger a full refresh manually).
                String[] g = mGlobalProfile.split(",");
                spec = parseInt(g, 0, 1) + "," + parseInt(g, 1, 0) + ","
                        + parseInt(g, 2, 0) + "," + parseInt(g, 3, 0) + ",0,0";
            } else {
                spec = mGlobalProfile;
            }
        }
        String[] parts = spec.split(",");
""")

print('round6 edits applied')
