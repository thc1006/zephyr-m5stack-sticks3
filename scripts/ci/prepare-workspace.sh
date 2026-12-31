#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Fetch the Zephyr sources and nothing else, because CI caches the result.
set -euo pipefail

revision=${1:?expected a full Zephyr commit SHA}
profile=${2:-full}
[[ "$revision" =~ ^[0-9a-f]{40}$ ]] || {
	echo "Expected a full 40-character Zephyr commit SHA" >&2
	exit 1
}
case "$profile" in
	full|firmware|native|upstream-audio) ;;
	*) echo "Unknown workspace profile: $profile" >&2; exit 1 ;;
esac

mkdir -p "$HOME"
# This works in the current directory, which CI mounts at /work/ws.
if [[ ! -d zephyr/.git ]]; then
	# Fetch the commit by hand: west init --mr wants a branch or a tag.
	git init -q zephyr
	git -C zephyr remote add origin https://github.com/zephyrproject-rtos/zephyr.git
	git -C zephyr fetch --no-tags --depth=1 origin "$revision"
	git -C zephyr checkout --detach FETCH_HEAD
fi

actual=$(git -C zephyr rev-parse HEAD)
[[ "$actual" == "$revision" ]] || {
	echo "Cached Zephyr revision $actual does not match $revision" >&2
	exit 1
}
git -C zephyr diff --exit-code HEAD --

if [[ ! -d .west ]]; then
	west init -l zephyr
fi
[[ "$(west config manifest.path)" == zephyr ]] || {
	echo "Unexpected west manifest path" >&2
	exit 1
}

# Run this on a restored cache too. West clones a project that is missing and does
# not fetch a commit that is already there.
case "$profile" in
	full)
		west update --narrow -o=--depth=1
		;;
	firmware)
		west update --narrow -o=--depth=1 \
			hal_espressif hal_xtensa mbedtls tf-psa-crypto
		;;
	upstream-audio)
		# build_all/audio also builds the ST drivers.
		west update --narrow -o=--depth=1 hal_st
		;;
	native)
		# The native tests and the compliance checks need no modules.
		;;
esac

printf '%s\n' "$revision" > .ci-source-revision
printf '%s\n' "$profile" > .ci-source-profile
