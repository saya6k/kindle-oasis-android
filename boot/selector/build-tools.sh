#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Build the selector userspace tools.  Override the toolchain paths with GCC,
# MUSL and KHDR for a different build container.
#
# bootmenu / selector-reboot run only under the 6.12 selector kernel (glibc
# static, same toolchain as epdc-splash).  idme-set-bootmode / idme-clear-update
# must also run on stock KindleOS 3.0.35 (kernel 3.0 < glibc 2.35 minimum 3.2),
# so they are built with the musl cross toolchain.
set -euo pipefail
SEL=$(cd "$(dirname "$0")" && pwd)
GCC=${GCC:-arm-linux-gnueabi-gcc}
MUSL=${MUSL:-/home/builder/toolchains/musl-arm/bin/musl-gcc}
KHDR=${KHDR:-/home/builder/k49/khdr/include}

cd "$SEL"
mkdir -p build tests
"$GCC" --version | head -1
"$MUSL" --version | head -1
gcc --version | head -1

# Host logic tests
gcc -O2 -Wall -Wextra -Werror -I. bootmenu_logic.c tests/test_bootmenu.c \
	-o tests/test_bootmenu
./tests/test_bootmenu
gcc -O2 -Wall -Wextra -Werror hibmap.c -o tests/hibmap
sh tests/test_hib.sh

# ARM static: selector-only (glibc)
"$GCC" -static -Os -Wall -Wextra -Werror -idirafter "$KHDR" \
	bootmenu.c bootmenu_logic.c -o build/bootmenu
"$GCC" -static -Os -Wall -Wextra -Werror selector-reboot.c \
	-o build/selector-reboot
"$GCC" -static -Os -Wall -Wextra -Werror hibmap.c -o build/hibmap
"$GCC" -static -Os -Wall -Wextra -Werror -idirafter "$KHDR" \
	hib-refresh.c -o build/hib-refresh

# ARM static: must also run on stock KindleOS 3.0.35 (musl)
"$MUSL" -static -Os -Wall -Wextra -Werror idme-tools.c \
	-o build/idme-set-bootmode
cp build/idme-set-bootmode build/idme-clear-update

ls -la build
sha256sum build/bootmenu build/idme-set-bootmode build/idme-clear-update \
	build/selector-reboot build/hibmap build/hib-refresh
