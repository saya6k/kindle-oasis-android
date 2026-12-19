#!/usr/bin/env python3
"""Disable remaining DocumentsUI (Files app) animations on the E-Ink Kindle."""
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')
DOC = AOSP / 'packages/apps/DocumentsUI'

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

# 1. Disable directory fragment slide/fade transition.
p = DOC / 'src/com/android/documentsui/dirlist/AnimationView.java'
patch(p,
"""    static void setupAnimations(
            FragmentTransaction ft, @AnimationType int anim, Bundle args) {
        switch (anim) {
            case AnimationView.ANIM_SIDE:
                args.putBoolean(Shared.EXTRA_IGNORE_STATE, true);
                break;
            case AnimationView.ANIM_ENTER:
                // TODO: Document which behavior is being tailored
                //     by passing this bit. Remove if possible.
                args.putBoolean(Shared.EXTRA_IGNORE_STATE, true);
                ft.setCustomAnimations(R.animator.dir_enter, R.animator.fade_out);
                break;
            case AnimationView.ANIM_LEAVE:
                ft.setCustomAnimations(R.animator.fade_in, R.animator.dir_leave);
                break;
        }
    }
""",
"""    static void setupAnimations(
            FragmentTransaction ft, @AnimationType int anim, Bundle args) {
        final boolean still = android.os.SystemProperties.getBoolean(
                "ro.kindle.still_animations", false);
        switch (anim) {
            case AnimationView.ANIM_SIDE:
                args.putBoolean(Shared.EXTRA_IGNORE_STATE, true);
                break;
            case AnimationView.ANIM_ENTER:
                // TODO: Document which behavior is being tailored
                //     by passing this bit. Remove if possible.
                args.putBoolean(Shared.EXTRA_IGNORE_STATE, true);
                if (still) {
                    ft.setCustomAnimations(0, 0);
                } else {
                    ft.setCustomAnimations(R.animator.dir_enter, R.animator.fade_out);
                }
                break;
            case AnimationView.ANIM_LEAVE:
                if (still) {
                    ft.setCustomAnimations(0, 0);
                } else {
                    ft.setCustomAnimations(R.animator.fade_in, R.animator.dir_leave);
                }
                break;
        }
    }
""")

# 2. DirectoryFragment
p = DOC / 'src/com/android/documentsui/dirlist/DirectoryFragment.java'
s = p.read_text()
assert 'import android.os.SystemProperties;' not in s
s = s.replace('import android.os.Handler;\n',
              'import android.os.Handler;\nimport android.os.SystemProperties;\n', 1)
p.write_text(s)
patch(p,
"""    private View mProgressBar;
""",
"""    private static final boolean KINDLE_STILL_ANIM =
            SystemProperties.getBoolean("ro.kindle.still_animations", false);

    private View mProgressBar;
""")
patch(p,
"""        mRecView.setItemAnimator(new DirectoryItemAnimator());
""",
"""        if (!KINDLE_STILL_ANIM) {
            mRecView.setItemAnimator(new DirectoryItemAnimator());
        }
""")
patch(p,
"""                // Scroll to the top if the sort order actually changed.
                mRecView.smoothScrollToPosition(0);
""",
"""                // Scroll to the top if the sort order actually changed.
                if (KINDLE_STILL_ANIM) {
                    mRecView.scrollToPosition(0);
                } else {
                    mRecView.smoothScrollToPosition(0);
                }
""")

# 3. FocusManager
p = DOC / 'src/com/android/documentsui/FocusManager.java'
s = p.read_text()
assert 'import android.os.SystemProperties;' not in s
s = s.replace('import android.os.Looper;\n',
              'import android.os.Looper;\nimport android.os.SystemProperties;\n', 1)
s = s.replace('public final class FocusManager extends FocusDelegate<String> implements FocusHandler {\n',
"""public final class FocusManager extends FocusDelegate<String> implements FocusHandler {
    private static final boolean KINDLE_STILL_ANIM =
            SystemProperties.getBoolean("ro.kindle.still_animations", false);
""", 1)
p.write_text(s)
patch(p,
"""        } else {
            // Set a one-time listener to request focus when the scroll has completed.
            recyclerView.addOnScrollListener(
""",
"""        } else if (KINDLE_STILL_ANIM) {
            recyclerView.scrollToPosition(pos);
            recyclerView.post(() -> {
                RecyclerView.ViewHolder vh2 = recyclerView.findViewHolderForAdapterPosition(pos);
                if (vh2 != null) {
                    if (vh2.itemView.requestFocus() && callback != null) {
                        callback.onFocus(vh2.itemView);
                    }
                } else {
                    Log.w(TAG, "Unable to focus position " + pos + " after scroll");
                }
            });
        } else {
            // Set a one-time listener to request focus when the scroll has completed.
            recyclerView.addOnScrollListener(
""")

# 4. ThumbnailLoader
p = DOC / 'src/com/android/documentsui/ThumbnailLoader.java'
s = p.read_text()
if 'import android.os.SystemProperties;' not in s:
    s = s.replace('import android.os.OperationCanceledException;\n',
                  'import android.os.OperationCanceledException;\nimport android.os.SystemProperties;\n', 1)
    p.write_text(s)
patch(p,
"""    public static final BiConsumer<View, View> ANIM_FADE_IN = (mime, thumb) -> {
        float alpha = mime.getAlpha();
        mime.animate().alpha(0f).start();
        thumb.setAlpha(0f);
        thumb.animate().alpha(alpha).start();
    };
""",
"""    private static final boolean KINDLE_STILL_ANIM =
            SystemProperties.getBoolean("ro.kindle.still_animations", false);
    public static final BiConsumer<View, View> ANIM_FADE_IN = (mime, thumb) -> {
        float alpha = mime.getAlpha();
        if (KINDLE_STILL_ANIM) {
            mime.animate().cancel();
            thumb.animate().cancel();
            mime.setAlpha(0f);
            thumb.setAlpha(alpha);
            return;
        }
        mime.animate().alpha(0f).start();
        thumb.setAlpha(0f);
        thumb.animate().alpha(alpha).start();
    };
""")

# 5. DocumentHolder
p = DOC / 'src/com/android/documentsui/dirlist/DocumentHolder.java'
patch(p,
"""    static ViewPropertyAnimator fade(ImageView view, float alpha) {
        return view.animate().setDuration(Shared.CHECK_ANIMATION_DURATION).alpha(alpha);
    }
""",
"""    static ViewPropertyAnimator fade(ImageView view, float alpha) {
        if (android.os.SystemProperties.getBoolean("ro.kindle.still_animations", false)) {
            view.animate().cancel();
            view.setAlpha(alpha);
            return view.animate().setDuration(0).alpha(alpha);
        }
        return view.animate().setDuration(Shared.CHECK_ANIMATION_DURATION).alpha(alpha);
    }
""")

# 6. HeaderView
p = DOC / 'src/com/android/documentsui/inspector/HeaderView.java'
patch(p,
"""        mThumbnail.animate().alpha(1.0f).start();
""",
"""        if (android.os.SystemProperties.getBoolean("ro.kindle.still_animations", false)) {
            mThumbnail.animate().cancel();
            mThumbnail.setAlpha(1.0f);
        } else {
            mThumbnail.animate().alpha(1.0f).start();
        }
""")

# 7. HeaderCell
p = DOC / 'src/com/android/documentsui/sorting/HeaderCell.java'
patch(p,
"""    private static final long ANIMATION_DURATION = 100;
""",
"""    private static final long ANIMATION_DURATION = 100;
    private static final boolean KINDLE_STILL_ANIM =
            android.os.SystemProperties.getBoolean("ro.kindle.still_animations", false);
""")
patch(p,
"""        LayoutTransition transition = getLayoutTransition();
        transition.setDuration(ANIMATION_DURATION);
        transition.setStartDelay(LayoutTransition.CHANGE_APPEARING, 0);
        transition.setStartDelay(LayoutTransition.CHANGE_DISAPPEARING, 0);
        transition.setStartDelay(LayoutTransition.CHANGING, 0);
""",
"""        if (KINDLE_STILL_ANIM) {
            setLayoutTransition(null);
        } else {
            LayoutTransition transition = getLayoutTransition();
            transition.setDuration(ANIMATION_DURATION);
            transition.setStartDelay(LayoutTransition.CHANGE_APPEARING, 0);
            transition.setStartDelay(LayoutTransition.CHANGE_DISAPPEARING, 0);
            transition.setStartDelay(LayoutTransition.CHANGING, 0);
        }
""")
patch(p,
"""        ObjectAnimator animator =
                (ObjectAnimator) AnimatorInflater.loadAnimator(getContext(), anim);
        animator.setTarget(arrow.getDrawable().mutate());
        animator.start();
""",
"""        if (KINDLE_STILL_ANIM) {
            arrow.getDrawable().mutate().setLevel(
                    anim == R.animator.arrow_rotate_down ? 10000 : 0);
            return;
        }
        ObjectAnimator animator =
                (ObjectAnimator) AnimatorInflater.loadAnimator(getContext(), anim);
        animator.setTarget(arrow.getDrawable().mutate());
        animator.start();
""")

# 8. SearchChipViewManager
p = DOC / 'src/com/android/documentsui/queries/SearchChipViewManager.java'
patch(p,
"""    private static final int CHIP_MOVE_ANIMATION_DURATION = 250;
""",
"""    private static final int CHIP_MOVE_ANIMATION_DURATION = 250;
    private static final boolean KINDLE_STILL_ANIM =
            android.os.SystemProperties.getBoolean("ro.kindle.still_animations", false);
""")
patch(p,
"""        if (hasAnim && mChipGroup.isAttachedToWindow()) {
""",
"""        if (hasAnim && mChipGroup.isAttachedToWindow() && !KINDLE_STILL_ANIM) {
""")

# 9. Layouts
for rel in ['res/layout/item_doc_header_message.xml', 'res/layout-sw720dp/column_headers.xml']:
    p = DOC / rel
    s = p.read_text()
    assert 'android:animateLayoutChanges="true"' in s, rel
    p.write_text(s.replace('android:animateLayoutChanges="true"',
                           'android:animateLayoutChanges="false"'))

print('round5 DocumentsUI animations disabled')
