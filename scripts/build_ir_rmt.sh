#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORKSPACE_RMT_DIR="${WORKSPACE_RMT_DIR:-$HOME/zephyrproject-m5sticks3-rmt}"
ZEPHYR_REV=9803fa3e031fcd012b224bc8642635872b21db05

if [ ! -d "$WORKSPACE_RMT_DIR/zephyr" ]; then
  echo "Prepare the separate workspace described in docs/20_IR_RMT.md" >&2
  exit 1
fi
if [ "$(git -C "$WORKSPACE_RMT_DIR/zephyr" rev-parse HEAD)" != "$ZEPHYR_REV" ]; then
  echo "RMT profile requires Zephyr $ZEPHYR_REV" >&2
  exit 1
fi
# shellcheck disable=SC1091
source "$WORKSPACE_RMT_DIR/.venv/bin/activate"
cd "$WORKSPACE_RMT_DIR"
export ZEPHYR_BASE="$WORKSPACE_RMT_DIR/zephyr"
# This profile uses upstream drivers. Loading the legacy codec module would
# supply a second everest,es8311 binding on this newer Zephyr revision.
unset ZEPHYR_EXTRA_MODULES
west build -p always -b m5stack_sticks3/esp32s3/procpu "$REPO_ROOT/app" -- \
  -DEXTRA_CONF_FILE=overlay-ir-rmt.conf \
  -DEXTRA_DTC_OVERLAY_FILE=overlay-ir-rmt.overlay
