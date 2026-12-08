#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.0.0-rc.1"
OS_NAME="$(uname -s | tr '[:upper:]' '[:lower:]')"
ARCH_NAME="$(uname -m)"
STAGE_DIR="$ROOT_DIR/dist_unix/naag-$VERSION-$OS_NAME-$ARCH_NAME"

if [ ! -x "$ROOT_DIR/bin/nvm" ]; then
  echo "Error: bin/nvm not found. Build with CMake or g++/clang++ first." >&2
  exit 1
fi

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/bin" "$ROOT_DIR/release"
cp "$ROOT_DIR/bin/nvm" "$STAGE_DIR/bin/nvm"
cp -r "$ROOT_DIR/Doc" "$STAGE_DIR/Doc"
cp -r "$ROOT_DIR/examples" "$STAGE_DIR/examples"
cp -r "$ROOT_DIR/registry" "$STAGE_DIR/registry"
cp -r "$ROOT_DIR/website" "$STAGE_DIR/website"

TAR_OUT="$ROOT_DIR/release/naag-$VERSION-$OS_NAME-$ARCH_NAME.tar.gz"
tar -czf "$TAR_OUT" -C "$ROOT_DIR/dist_unix" "naag-$VERSION-$OS_NAME-$ARCH_NAME"
echo "Created $TAR_OUT"

if command -v dpkg-deb >/dev/null 2>&1 && [ "$OS_NAME" = "linux" ]; then
  DEB_ROOT="$ROOT_DIR/dist_unix/deb_pkg"
  rm -rf "$DEB_ROOT"
  mkdir -p "$DEB_ROOT/DEBIAN" "$DEB_ROOT/usr/local/bin" "$DEB_ROOT/usr/local/share/naag"
  cp "$ROOT_DIR/packaging/deb/DEBIAN/control" "$DEB_ROOT/DEBIAN/control"
  cp "$ROOT_DIR/bin/nvm" "$DEB_ROOT/usr/local/bin/nvm"
  cp -r "$ROOT_DIR/Doc" "$ROOT_DIR/examples" "$ROOT_DIR/registry" "$DEB_ROOT/usr/local/share/naag/"
  dpkg-deb --build "$DEB_ROOT" "$ROOT_DIR/release/naag_${VERSION}_amd64.deb"
fi
