#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
WEBSITE_DIR="${SPEEDCRUNCH_WEBSITE_DIR:-$ROOT_DIR/../speedcrunch-website-source}"
REBUILD_SCRIPT="$WEBSITE_DIR/rebuild.sh"

if [[ ! -x "$REBUILD_SCRIPT" ]]; then
  echo "error: website build script not found at $REBUILD_SCRIPT" >&2
  echo "Check out speedcrunch-website-source beside speedcrunch or set SPEEDCRUNCH_WEBSITE_DIR." >&2
  exit 1
fi

SPEEDCRUNCH_DIR="$ROOT_DIR" exec "$REBUILD_SCRIPT"
