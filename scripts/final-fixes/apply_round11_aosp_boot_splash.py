#!/usr/bin/env python3
"""AOSP boot splash label + RIDI-style five-dot loading animation in preinit."""
import pathlib, shutil

K49 = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/k49')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:90])
    path.write_text(s.replace(old, new, count))

# Assets generated from the stock Kindle splash (AOSP wordmark + five circles).
shutil.copyfile('/tmp/epdc-dots.c', K49 / 'probe/epdc-dots.c')
shutil.copyfile('/tmp/splash_out/boot-splash.raw', K49 / 'probe/boot-splash.raw')
shutil.copyfile('/tmp/splash_out/boot-dots.raw', K49 / 'probe/boot-dots.raw')

p = K49 / 'a10/init'
if 'epdc-dots' not in p.read_text():
    patch(p,
"""\t\tif /bin/epdc-splash /boot-splash.raw >/dev/null 2>&1; then
\t\t\tk "EPDC: splash drawn"
\t\telse
""",
"""\t\tif /bin/epdc-splash /boot-splash.raw >/dev/null 2>&1; then
\t\t\tk "EPDC: splash drawn"
\t\t\t# RIDI-style five-dot loading animation under the AOSP label;
\t\t\t# main init creates /tmp/epdc-stop just before the Android handoff.
\t\t\t/bin/epdc-dots 464 870 144 28 /boot-dots.raw 5 450 /tmp/epdc-stop >/dev/null 2>&1
\t\telse
""")
    patch(p,
"""wait $epdc_pid
# Stay here with SSH (the watchdog still runs) when something is missing.
""",
"""touch /tmp/epdc-stop
wait $epdc_pid
# Stay here with SSH (the watchdog still runs) when something is missing.
""")

# Run the animation in a child and never let a stuck EPDC update hold up the
# handoff: after the stop sentinel, wait up to 3 s, then terminate it.
old_anim = """\t\t\t/bin/epdc-dots 464 870 144 28 /boot-dots.raw 5 450 /tmp/epdc-stop >/dev/null 2>&1
"""
new_anim = """\t\t\t/bin/epdc-dots 464 870 144 28 /boot-dots.raw 5 450 /tmp/epdc-stop >/dev/null 2>&1 &
\t\t\tdots=$!
\t\t\tn=0
\t\t\twhile kill -0 $dots 2>/dev/null; do
\t\t\t\tif [ -e /tmp/epdc-stop ]; then
\t\t\t\t\tn=$((n+1)); [ $n -ge 3 ] && break
\t\t\t\tfi
\t\t\t\tsleep 1
\t\t\tdone
\t\t\tkill $dots 2>/dev/null
\t\t\twait $dots 2>/dev/null
"""
if old_anim in p.read_text():
    patch(p, old_anim, new_anim)

l = K49 / 'a11-launcher.sh'
if 'epdc-dots' not in l.read_text():
    patch(l,
"""arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-splash.c -o $R/bin/epdc-splash
install -m 0644 $K/probe/boot-splash.raw $R/boot-splash.raw
""",
"""arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-splash.c -o $R/bin/epdc-splash
install -m 0644 $K/probe/boot-splash.raw $R/boot-splash.raw
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-dots.c -o $R/bin/epdc-dots
install -m 0644 $K/probe/boot-dots.raw $R/boot-dots.raw
""")

print('round11 AOSP boot splash edits applied')
