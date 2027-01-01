#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Host tests for the hibernation marker parser/validator and build helper.
set -eu

SEL=$(cd "$(dirname "$0")/.." && pwd)
HIBMAP="$SEL/tests/hibmap"
export HIBMAP
. "$SEL/hib-lib.sh"

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
KID='6.12.123-duet-test|#1 PREEMPT Thu Jan  1 00:00:00 UTC 1970'
SIZE=65536

fail() { echo "test_hib: FAIL: $*" >&2; exit 1; }
pass() { echo "ok: $*"; }

make_swap() {
	path=$1
	size=$2
	sig=$3
	python3 - "$path" "$size" "$sig" <<'PY'
import sys
path, size, sig = sys.argv[1], int(sys.argv[2]), sys.argv[3]
buf = bytearray(size)
if sig == "good":
    buf[4076:4086] = b"SWAPSPACE2"
    buf[4086:4096] = b"S1SUSPEND\0"
elif sig == "badmagic":
    buf[4076:4086] = b"SWAPSPACE2"
    buf[4086:4096] = b"XXXXXXXXX\0"
elif sig == "badorig":
    buf[4076:4086] = b"NOSWAP1234"
    buf[4086:4096] = b"S1SUSPEND\0"
elif sig == "flag":
    buf[4076:4086] = b"SWAPSPACE2"
    buf[4086:4096] = b"S1SUSPEND\0"
    buf[4072:4076] = (2).to_bytes(4, "little")
    buf[4064:4072] = (123456).to_bytes(8, "little")
with open(path, "wb") as f:
    f.write(buf)
PY
}

expect_invalid() {
	desc=$1
	if hib_validate_state "$TMP/bad" "$KID"; then
		fail "$desc unexpectedly validated"
	fi
	[ -n "$HIB_ERR" ] || fail "$desc left no HIB_ERR"
	pass "reject $desc ($HIB_ERR)"
}

# Good round trip through the writer.
mkdir -p "$TMP/good"
make_swap "$TMP/good/hib.swap" "$SIZE" good
hib_write_state "$TMP/good" "$KID" hib.swap "$SIZE" 1767260000 ||
	fail "hib_write_state: $HIB_ERR"
grep -q '^state=armed$' "$TMP/good/hib-state" || fail "marker state line"
grep -q "^kernel_id=$KID\$" "$TMP/good/hib-state" || fail "marker kernel_id line"
if ! hib_evaluate android17 "$TMP/good/hib-state" "$KID" "$TMP/good"; then
	fail "valid good marker rejected: $HIB_ERR"
fi
[ "$HIB_SWAP_PATH" = hib.swap ] || fail "swap path not parsed"
[ "$HIB_SWAP_BYTES" = "$SIZE" ] || fail "swap size not parsed"
[ "$HIB_GENERATION" = 1767260000 ] || fail "generation not parsed"
pass "valid marker/evaluate android17"

# Header command and flags output.
out=$(hib_check_swap_file "$TMP/good/hib.swap" "$SIZE") || fail "swap check: $HIB_ERR"
case "$HIB_IMAGE_INFO" in
*"flags=0x0"*|*"image=0"*) ;;
*) fail "unexpected image info '$HIB_IMAGE_INFO'" ;;
esac
pass "valid swsusp header"

# Choice branch: KindleOS must never resume.
if hib_evaluate kindleos "$TMP/good/hib-state" "$KID" "$TMP/good"; then
	fail "kindleos choice attempted resume"
fi
pass "reject kindleos choice"

# Bad swap files.
make_swap "$TMP/good/badmagic.swap" "$SIZE" badmagic
if hib_check_swap_file "$TMP/good/badmagic.swap" "$SIZE"; then
	fail "bad swsusp magic accepted"
fi
pass "reject bad swsusp magic ($HIB_ERR)"
make_swap "$TMP/good/badorig.swap" "$SIZE" badorig
if hib_check_swap_file "$TMP/good/badorig.swap" "$SIZE"; then
	fail "bad orig_sig accepted"
fi
pass "reject bad orig_sig"
if hib_check_swap_file "$TMP/good/hib.swap" "$((SIZE - 512))"; then
	fail "swap size mismatch accepted"
fi
pass "reject swap size mismatch ($HIB_ERR)"
if hib_check_swap_file "$TMP/good/missing.swap" "$SIZE"; then
	fail "missing swap file accepted"
fi
pass "reject missing swap file"
make_swap "$TMP/good/small.swap" 512 good
if hib_check_swap_file "$TMP/good/small.swap" 512; then
	fail "undersized swap file accepted"
fi
pass "reject undersized swap file"
make_swap "$TMP/good/odd.swap" "$SIZE" good
printf 'x' >> "$TMP/good/odd.swap"
if hib_check_swap_file "$TMP/good/odd.swap" "$((SIZE + 1))"; then
	fail "unaligned swap file accepted"
fi
pass "reject unaligned swap file"

# Marker corruption / old version / mismatch cases.
cp "$TMP/good/hib-state" "$TMP/bad"
sed 's/^version=1$/version=2/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "old/new version"
sed 's/^os=android17$/os=kindleos/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "wrong os"
sed 's/^state=armed$/state=resuming/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "wrong state"
sed 's/^state=armed$/state=/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "empty state"
sed 's/^generation=.*$/generation=/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "empty generation"
sed 's/^swap_path=.*$/swap_path=..\/evil/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "path traversal swap_path"
sed 's/^swap_path=.*$/swap_path=sub\/hib.swap/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "slashed swap_path"
sed 's/^swap_bytes=.*$/swap_bytes=abc/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "non-numeric swap_bytes"
sed 's/^swap_bytes=.*$/swap_bytes=0/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "zero swap_bytes"
sed 's/^swap_bytes=.*$/swap_bytes=1000/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "unaligned swap_bytes"
sed 's/^swap_bytes=.*$/swap_bytes=999999999999/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "oversized swap_bytes"
head -n 6 "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "missing state line"
printf 'garbage\n' > "$TMP/bad"
expect_invalid "garbage marker"
printf '' > "$TMP/bad"
expect_invalid "empty marker"
rm -f "$TMP/bad"
expect_invalid "missing marker"
cat "$TMP/good/hib-state" "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "duplicate keys"
sed '/^kernel_id=/d' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "missing kernel_id"
if hib_validate_state "$TMP/good/hib-state" '6.12.123-other|#1'; then
	fail "kernel_id mismatch accepted"
fi
pass "reject kernel_id mismatch"
cat "$TMP/good/hib-state" > "$TMP/bad"
printf 'extra=1\n' >> "$TMP/bad"
expect_invalid "unknown key"
sed 's/^version=1$/version=1\r/' "$TMP/good/hib-state" > "$TMP/bad"
expect_invalid "CRLF marker"
python3 - "$TMP/bad" <<'PY'
import sys
open(sys.argv[1], "wb").write(b"a" * 5000)
PY
expect_invalid "oversized marker"

# Evaluate with valid marker but stale/missing swap.
cp "$TMP/good/hib-state" "$TMP/bad"
if hib_evaluate android17 "$TMP/bad" "$KID" "$TMP/missingdir"; then
	fail "missing swap dir accepted"
fi
pass "reject marker with missing swap"

echo "test_hib: all tests passed"
