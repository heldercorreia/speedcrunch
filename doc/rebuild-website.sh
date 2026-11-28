#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DOC_SRC_DIR="$ROOT_DIR/doc/src"
VENV_BIN="$ROOT_DIR/doc/.venv/bin"
CLEAN_SCRIPT="$ROOT_DIR/doc/clean-doc-builds.sh"

# Font Awesome is not kept in the repository, so that the source archives do
# not include it. It is downloaded here instead, and every file must match its
# known hash. Files that are already present are never downloaded again.
FONTAWESOME_VERSION="7.3.1"
FONTAWESOME_URL="https://cdn.jsdelivr.net/npm/@fortawesome/fontawesome-free@$FONTAWESOME_VERSION"
FONTAWESOME_DIR="$DOC_SRC_DIR/_static_standalone/fontawesome"
FONTAWESOME_FILES=(
  "20c6f40715a567c97b80f6944beb8bb325835cab47ea7dcab89ee3b8e077eced LICENSE.txt"
  "e0b69df26e19596d4b81bf7eb0c54b6047e7221ec18d5d4d40c11eefd3ef8a4b css/all.min.css"
  "ff66d1cfb67dbe3da432bbe36572cabfa4eef0e591303c2cba111474ba1d15bc webfonts/fa-brands-400.woff2"
  "f4722d10b9e1b41eefe3b51a026312ee1970edb7782f94b0080d3d475945734c webfonts/fa-regular-400.woff2"
  "24e5fae26b41c08b2df81c91669f5aaae71d81a84a4713fc56b5c621b78dd456 webfonts/fa-solid-900.woff2"
  "c776ee1f1fe21cd72195e91de7afd5c9dbd007e9d06016254d65fbcc091398ca webfonts/fa-v4compatibility.woff2"
)

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | cut -d' ' -f1
  else
    shasum -a 256 "$1" | cut -d' ' -f1
  fi
}

fetch_fontawesome() {
  local entry expected path dest part actual
  for entry in "${FONTAWESOME_FILES[@]}"; do
    expected="${entry%% *}"
    path="${entry#* }"
    dest="$FONTAWESOME_DIR/$path"
    if [[ -f "$dest" ]]; then
      actual="$(sha256_of "$dest")"
      if [[ "$actual" != "$expected" ]]; then
        echo "error: $dest does not match its known hash" >&2
        echo "Delete $FONTAWESOME_DIR and run this script again." >&2
        exit 1
      fi
      continue
    fi
    if ! command -v curl >/dev/null 2>&1; then
      echo "error: curl is needed to download Font Awesome" >&2
      exit 1
    fi
    mkdir -p "$(dirname "$dest")"
    part="$dest.part"
    echo "downloading Font Awesome $FONTAWESOME_VERSION: $path"
    if ! curl -fsSL --retry 3 -o "$part" "$FONTAWESOME_URL/$path"; then
      rm -f "$part"
      echo "error: could not download $FONTAWESOME_URL/$path" >&2
      exit 1
    fi
    actual="$(sha256_of "$part")"
    if [[ "$actual" != "$expected" ]]; then
      rm -f "$part"
      echo "error: downloaded $path does not match its known hash" >&2
      echo "  expected: $expected" >&2
      echo "  got:      $actual" >&2
      exit 1
    fi
    mv "$part" "$dest"
  done
}

if [[ ! -d "$DOC_SRC_DIR" ]]; then
  echo "error: doc source directory not found: $DOC_SRC_DIR" >&2
  exit 1
fi

if [[ -x "$CLEAN_SCRIPT" ]]; then
  "$CLEAN_SCRIPT"
else
  echo "error: clean script not found or not executable: $CLEAN_SCRIPT" >&2
  exit 1
fi

if [[ ! -x "$VENV_BIN/python" ]]; then
  echo "error: python venv not found at $VENV_BIN" >&2
  echo "Create it first, e.g.: python3 -m venv $ROOT_DIR/doc/.venv" >&2
  exit 1
fi

fetch_fontawesome

export PATH="$VENV_BIN:$PATH"

cd "$DOC_SRC_DIR"
make build-html

echo "website rebuilt in: $ROOT_DIR/doc/src/_build-html"
