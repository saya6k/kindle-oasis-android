# SPDX-License-Identifier: GPL-2.0-only
# Hibernation marker helpers shared by the selector init and the root helper.
# POSIX sh; runs under busybox ash in the selector initramfs (and in host tests).

HIB_STATE_NAME=hib-state
HIB_STATE_TMP=hib-state.tmp
HIB_SWAP_NAME=hib.swap
HIB_DEFAULT_SWAP_BYTES=268435456
HIBMAP=${HIBMAP:-/bin/hibmap}

HIB_ERR=
HIB_VERSION=
HIB_OS=
HIB_KERNEL_ID=
HIB_SWAP_PATH=
HIB_SWAP_BYTES=
HIB_GENERATION=
HIB_STATE=
HIB_IMAGE_INFO=

hib_kernel_id() {
	printf '%s|%s\n' "$(uname -r)" "$(uname -v)"
}

hib_reset_vars() {
	HIB_ERR=
	HIB_VERSION=
	HIB_OS=
	HIB_KERNEL_ID=
	HIB_SWAP_PATH=
	HIB_SWAP_BYTES=
	HIB_GENERATION=
	HIB_STATE=
	HIB_IMAGE_INFO=
}

hib_clear_state() {
	rm -f "$1/$HIB_STATE_NAME" "$1/$HIB_STATE_TMP"
	sync
}

# hib_parse_state FILE: parse key=value lines into HIB_* variables.
hib_parse_state() {
	hib_reset_vars
	[ -f "$1" ] || { HIB_ERR="missing marker"; return 1; }
	[ -r "$1" ] || { HIB_ERR="unreadable marker"; return 1; }
	size=$(stat -c %s "$1" 2>/dev/null | tr -d ' \t')
	case "$size" in
	''|*[!0-9]*) HIB_ERR="bad marker size"; return 1 ;;
	esac
	if [ "$size" -le 0 ] || [ "$size" -gt 4096 ]; then
		HIB_ERR="marker size out of range"
		return 1
	fi
	seen=" "
	while IFS= read -r line || [ -n "$line" ]; do
		case "$line" in
		'') continue ;;
		*=*) ;;
		*) HIB_ERR="malformed line"; return 1 ;;
		esac
		key=${line%%=*}
		val=${line#*=}
		case "$seen" in
		*" $key "*) HIB_ERR="duplicate key '$key'"; return 1 ;;
		esac
		case "$key" in
		version) HIB_VERSION=$val ;;
		os) HIB_OS=$val ;;
		kernel_id) HIB_KERNEL_ID=$val ;;
		swap_path) HIB_SWAP_PATH=$val ;;
		swap_bytes) HIB_SWAP_BYTES=$val ;;
		generation) HIB_GENERATION=$val ;;
		state) HIB_STATE=$val ;;
		*) HIB_ERR="unknown key '$key'"; return 1 ;;
		esac
		seen="${seen}${key} "
	done < "$1"
	return 0
}

# hib_validate_state FILE EXPECTED_KERNEL_ID: full marker validation.
hib_validate_state() {
	hib_parse_state "$1" || return 1
	expected=$2
	[ -n "$expected" ] || { HIB_ERR="empty expected kernel_id"; return 1; }
	[ "$HIB_VERSION" = 1 ] || { HIB_ERR="unsupported version '$HIB_VERSION'"; return 1; }
	[ "$HIB_OS" = android17 ] || { HIB_ERR="unexpected os '$HIB_OS'"; return 1; }
	[ "$HIB_STATE" = armed ] || { HIB_ERR="unexpected state '$HIB_STATE'"; return 1; }
	[ "$HIB_KERNEL_ID" = "$expected" ] || {
		HIB_ERR="kernel_id mismatch"
		return 1
	}
	case "$HIB_SWAP_PATH" in
	''|.|..|*[!A-Za-z0-9._-]*) HIB_ERR="bad swap_path"; return 1 ;;
	esac
	case "$HIB_GENERATION" in
	''|*[!A-Za-z0-9._-]*) HIB_ERR="bad generation"; return 1 ;;
	esac
	case "$HIB_SWAP_BYTES" in
	''|*[!0-9]*) HIB_ERR="bad swap_bytes"; return 1 ;;
	esac
	if [ "${#HIB_SWAP_BYTES}" -gt 10 ]; then
		HIB_ERR="swap_bytes out of range"
		return 1
	fi
	if [ "$HIB_SWAP_BYTES" -le 0 ] || [ "$HIB_SWAP_BYTES" -gt 1073741824 ]; then
		HIB_ERR="swap_bytes out of range"
		return 1
	fi
	if [ $((HIB_SWAP_BYTES % 512)) -ne 0 ]; then
		HIB_ERR="swap_bytes not sector aligned"
		return 1
	fi
	return 0
}

# hib_write_state DIR KERNEL_ID SWAP_PATH SWAP_BYTES GENERATION
hib_write_state() {
	dir=$1
	kid=$2
	swap_path=$3
	swap_bytes=$4
	generation=$5
	tmp="$dir/$HIB_STATE_TMP"
	final="$dir/$HIB_STATE_NAME"
	HIB_ERR=
	if ! {
		printf 'version=1\n'
		printf 'os=android17\n'
		printf 'kernel_id=%s\n' "$kid"
		printf 'swap_path=%s\n' "$swap_path"
		printf 'swap_bytes=%s\n' "$swap_bytes"
		printf 'generation=%s\n' "$generation"
		printf 'state=armed\n'
	} > "$tmp" 2>/dev/null; then
		HIB_ERR="cannot write marker temp"
		return 1
	fi
	sync
	if mv -f "$tmp" "$final" 2>/dev/null; then
		sync
		return 0
	fi
	rm -f "$final"
	if mv -f "$tmp" "$final" 2>/dev/null; then
		sync
		return 0
	fi
	rm -f "$tmp"
	HIB_ERR="cannot replace marker"
	return 1
}

# hib_check_swap_file FILE EXPECTED_BYTES: size and swsusp header check.
hib_check_swap_file() {
	HIB_ERR=
	HIB_IMAGE_INFO=
	file=$1
	expected=$2
	[ -f "$file" ] || { HIB_ERR="swap file missing"; return 1; }
	actual=$(stat -c %s "$file" 2>/dev/null | tr -d ' \t')
	[ "$actual" = "$expected" ] || {
		HIB_ERR="swap size $actual != $expected"
		return 1
	}
	[ -x "$HIBMAP" ] || { HIB_ERR="hibmap helper missing"; return 1; }
	if ! out=$("$HIBMAP" check "$file" 2>&1); then
		HIB_ERR="bad swsusp image header: $out"
		return 1
	fi
	HIB_IMAGE_INFO=$out
	return 0
}

# hib_evaluate CHOICE STATE_FILE EXPECTED_KERNEL_ID SWAP_DIR
# Returns 0 when Choice=Android17 plus a valid marker and image are ready.
hib_evaluate() {
	choice=$1
	state=$2
	kid=$3
	swapdir=$4
	[ "$choice" = android17 ] || { HIB_ERR="choice '$choice' does not resume"; return 1; }
	hib_validate_state "$state" "$kid" || return 1
	HIB_SWAP_FILE="$swapdir/$HIB_SWAP_PATH"
	hib_check_swap_file "$HIB_SWAP_FILE" "$HIB_SWAP_BYTES" || return 1
	return 0
}
