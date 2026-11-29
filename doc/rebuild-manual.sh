#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DOC_SRC_DIR="$ROOT_DIR/doc/src"
VENV_BIN="$ROOT_DIR/doc/.venv/bin"

if [[ ! -d "$DOC_SRC_DIR" ]]; then
  echo "error: doc source directory not found: $DOC_SRC_DIR" >&2
  exit 1
fi

if [[ -x "$VENV_BIN/sphinx-build" ]]; then
  export PATH="$VENV_BIN:$PATH"
fi

if ! command -v sphinx-build >/dev/null 2>&1; then
  echo "error: install Sphinx in doc/.venv or add sphinx-build to PATH" >&2
  exit 1
fi

make -C "$DOC_SRC_DIR" update-prebuilt-manual

echo "manual rebuilt and copied to: $ROOT_DIR/doc/build_html_embedded"
