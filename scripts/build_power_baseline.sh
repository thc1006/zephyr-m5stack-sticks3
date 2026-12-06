#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORKSPACE_DIR="${WORKSPACE_DIR:-$HOME/zephyrproject-m5sticks3}"
PROFILE="${1:-idle}"
QUIET="${2:-}"

case "$PROFILE" in
  idle) OVERLAY="" ;;
  light) OVERLAY="overlay-light.conf" ;;
  deep) OVERLAY="overlay-deep.conf" ;;
  *) echo "Usage: $0 {idle|light|deep} [quiet]" >&2; exit 2 ;;
esac
if [ -n "$QUIET" ]; then
  if [ "$QUIET" != "quiet" ]; then
    echo "Second argument must be quiet" >&2
    exit 2
  fi
  OVERLAY="${OVERLAY:+$OVERLAY;}overlay-quiet.conf"
fi
if [ ! -d "$WORKSPACE_DIR/zephyr" ]; then
  echo "Run bash scripts/bootstrap_zephyr_ubuntu.sh first" >&2
  exit 1
fi
# shellcheck disable=SC1091
source "$WORKSPACE_DIR/.venv/bin/activate"
cd "$WORKSPACE_DIR"
export ZEPHYR_BASE="$WORKSPACE_DIR/zephyr"
export ZEPHYR_EXTRA_MODULES="$REPO_ROOT"
args=(-p always -b m5stack_sticks3/esp32s3/procpu "$REPO_ROOT/diagnostics/power")
if [ -n "$OVERLAY" ]; then
  args+=(-- "-DEXTRA_CONF_FILE=$OVERLAY")
fi
west build "${args[@]}"
