#!/usr/bin/env python3
"""Exact-area GC16 for replaced windows (fixes 90px nav bar refreshing a 168px tile row)."""
import pathlib

AOSP = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/aosp11')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

h = AOSP / 'device/amazon/duet/epdc/Panel.h'
patch(h,
"""    Rect pending_{0, 0, 0, 0}, touched_{0, 0, 0, 0};
""",
"""    Rect pending_{0, 0, 0, 0}, touched_{0, 0, 0, 0};
    // Exact area of windows that appeared/went away, awaiting the GC16 that
    // clears them; kept separate from the 128px ghosting tiles so a 90px
    // overlay bar only flashes its own 90px, not the whole tile row.
    Rect replacePending_{0, 0, 0, 0};
""")
patch(h,
"""    void invalidate() {
        invalid_ = true;
        pending_ = touched_ = Rect{0, 0, 0, 0};
        debt_.assign(debt_.size(), 0);
    }
""",
"""    void invalidate() {
        invalid_ = true;
        pending_ = touched_ = replacePending_ = Rect{0, 0, 0, 0};
        debt_.assign(debt_.size(), 0);
    }
""")
patch(h,
"""    // So the area is charged to the limit and the update that draws the new
    // content pays it: one GC16, exactly where the thing used to be. Typing is
""",
"""    // So the exact area is remembered and the update that draws the new
    // content pays it: one GC16, exactly where the thing used to be. Typing is
""")

c = AOSP / 'device/amazon/duet/epdc/Panel.cpp'
patch(c,
"""    invalid_ = false;
    stale_ = true;
    pending_ = touched_ = {0, 0, 0, 0};
}
// Charged to the limit rather than cleared here and now: the screen still
// shows the old content at this moment, and clearing it would be a flash of
// its own before the new content arrives. charge() turns the update that
// brings the new content into the GC16 instead, which is one flash, in the
// right place, showing the right thing afterwards.
//
// Nothing happens with fullEvery at 0. That setting says the panel is never to
// be cleared on a count, and this is the same question asked by a window
// rather than by a counter; one switch turns both off.
""",
"""    invalid_ = false;
    stale_ = true;
    pending_ = touched_ = replacePending_ = {0, 0, 0, 0};
}
// Remembered rather than cleared here and now: the screen still shows the old
// content at this moment, and clearing it would be a flash of its own before
// the new content arrives. present() turns the update that brings the new
// content into the GC16 instead, which is one flash, in the right place,
// showing the right thing afterwards.
//
// Nothing happens with fullEvery at 0. That setting says the panel is never to
// be cleared on a count, and this is the same question asked by a window
// rather than by a counter; one switch turns both off.
""")
patch(c,
"""void Panel::replaced(const Rect& area) {
    if (debt_.empty() || !policy_.fullEvery) return;
    const Rect r = intersect(area, Rect{0, 0, width_, height_});
    if (isEmpty(r)) return;
    for (int ty = r.top / kTile; ty <= (r.bottom - 1) / kTile; ++ty)
        for (int tx = r.left / kTile; tx <= (r.right - 1) / kTile; ++tx)
            debt_[size_t(ty) * tilesX_ + tx] = uint8_t(policy_.fullEvery > 255 ? 255 : policy_.fullEvery);
}
""",
"""void Panel::replaced(const Rect& area) {
    if (debt_.empty() || !policy_.fullEvery) return;
    const Rect r = intersect(area, Rect{0, 0, width_, height_});
    if (isEmpty(r)) return;
    replacePending_ = bounds(replacePending_, r);
}
""")
patch(c,
"""        invalid_ = false;
        pending_ = touched_ = {0, 0, 0, 0};
        debt_.assign(debt_.size(), 0);   // this GC16 covers the screen
        updates->push_back({screen, Waveform::Gc16, true});
        return;
""",
"""        invalid_ = false;
        pending_ = touched_ = replacePending_ = {0, 0, 0, 0};
        debt_.assign(debt_.size(), 0);   // this GC16 covers the screen
        updates->push_back({screen, Waveform::Gc16, true});
        return;
""")
patch(c,
"""        if (isEmpty(box)) continue;
        // Every changed pixel ends black or white; DU if one of them was grey.
        if (grey) {
            if (policy_.clean) touched_ = bounds(touched_, box);
            updates->push_back({box, Waveform::Du, false});
        } else {
            updates->push_back(plainUpdate(box));
        }
    }
}
""",
"""        if (isEmpty(box)) continue;
        // Every changed pixel ends black or white; DU if one of them was grey.
        if (grey) {
            if (policy_.clean) touched_ = bounds(touched_, box);
            updates->push_back({box, Waveform::Du, false});
        } else {
            updates->push_back(plainUpdate(box));
        }
    }
    if (!isEmpty(replacePending_)) {
        Rect merged{0, 0, 0, 0};
        size_t out = 0;
        for (size_t i = 0; i < updates->size(); ++i) {
            const Rect& r = (*updates)[i].rect;
            if (!isEmpty(intersect(r, replacePending_))) {
                merged = bounds(merged, r);
            } else {
                (*updates)[out++] = (*updates)[i];
            }
        }
        updates->resize(out);
        if (!isEmpty(merged)) {
            merged = bounds(merged, replacePending_);
            merged = intersect(merged, screen);
            for (int ty = merged.top / kTile; ty <= (merged.bottom - 1) / kTile; ++ty)
                for (int tx = merged.left / kTile; tx <= (merged.right - 1) / kTile; ++tx)
                    debt_[size_t(ty) * tilesX_ + tx] = 0;
            updates->push_back({merged, Waveform::Gc16, true});
        }
        replacePending_ = {0, 0, 0, 0};
    }
}
""")
patch(c,
"""    invalid_ = false;
    pending_ = touched_ = {0, 0, 0, 0};
    debt_.assign(debt_.size(), 0);
    *update = {Rect{0, 0, width_, height_}, Waveform::Gc16, true};
""",
"""    invalid_ = false;
    pending_ = touched_ = replacePending_ = {0, 0, 0, 0};
    debt_.assign(debt_.size(), 0);
    *update = {Rect{0, 0, width_, height_}, Waveform::Gc16, true};
""")
print('panel exact replace applied')
