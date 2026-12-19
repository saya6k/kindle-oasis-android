#!/usr/bin/env python3
import pathlib

K49 = pathlib.Path('/mnt/Data/Home/saya6k/koa1-android-build/home/k49')

def patch(path, old, new, count=1):
    s = path.read_text()
    assert s.count(old) == count, (path, s.count(old), old[:80])
    path.write_text(s.replace(old, new, count))

# 1. Preinit: draw the stock Kindle splash instead of the black/white EPDC test.
p = K49 / 'a10/init'
patch(p,
"""		echo 1 > "$F/loading"; cat /tmp/epdc.wrf > "$F/data"; echo 0 > "$F/loading"
		sleep 3
		/bin/epdc-test 0 >/dev/null 2>&1
		/bin/epdc-test 1 >/dev/null 2>&1
		k "EPDC: drawn"
		# fbcon is what sets the EPDC's first mode, which asks for the waveform
		# (a mode written through sysfs is refused), so it stays in the kernel;
		# after that it only draws its cursor and text into the framebuffer, on
		# suspend's console switch too, behind gralloc's record of the panel:
		# black streaks at the edges until a full repaint. Let go of it here.
		echo 0 > /sys/class/graphics/fbcon/cursor_blink
		echo 0 > /sys/class/vtconsole/vtcon1/bind
""",
"""		echo 1 > "$F/loading"; cat /tmp/epdc.wrf > "$F/data"; echo 0 > "$F/loading"
		sleep 3
		# fbcon is what sets the EPDC's first mode, which asks for the waveform
		# (a mode written through sysfs is refused), so it stays in the kernel;
		# after that it only draws its cursor and text into the framebuffer, on
		# suspend's console switch too, behind gralloc's record of the panel:
		# black streaks at the edges until a full repaint. Let go of it before
		# drawing the static boot splash over the framebuffer.
		echo 0 > /sys/class/graphics/fbcon/cursor_blink 2>/dev/null
		echo 0 > /sys/class/vtconsole/vtcon1/bind 2>/dev/null
		if /bin/epdc-splash /boot-splash.raw >/dev/null 2>&1; then
			k "EPDC: splash drawn"
		else
			k "EPDC: splash failed, fallback black/white"
			/bin/epdc-test 0 >/dev/null 2>&1
			/bin/epdc-test 1 >/dev/null 2>&1
		fi
""")

# 2. Launcher build: include epdc-splash + raw stock splash, quiet fbcon console.
p = K49 / 'a11-launcher.sh'
patch(p,
"""arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-test.c -o $R/bin/epdc-test
""",
"""arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-test.c -o $R/bin/epdc-test
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K/khdr/include $K/probe/epdc-splash.c -o $R/bin/epdc-splash
install -m 0644 $K/probe/boot-splash.raw $R/boot-splash.raw
""")
patch(p,
"""    ' rdinit=/init loglevel=7 audit=0 panic=10 printk.time=1'
""",
"""    ' rdinit=/init loglevel=0 audit=0 panic=10 printk.time=1'
""")

print('round7 splash edits applied')
