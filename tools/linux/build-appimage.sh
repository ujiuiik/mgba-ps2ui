#!/usr/bin/env bash
# Build the PS2-style mGBA fork for Linux and package it as one AppImage.
# Runs on Ubuntu 22.04+ (used by the GitHub Actions workflow).
#
# Usage:  bash tools/linux/build-appimage.sh [OUTPUT_DIR]
set -euo pipefail

SRC="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$SRC/dist}"
WORK="${WORK:-$SRC/build-linux}"
mkdir -p "$WORK" "$OUT"
# The script changes directory later, so both paths must be absolute
OUT="$(cd "$OUT" && pwd)"
WORK="$(cd "$WORK" && pwd)"

echo "==> Installing build dependencies"
sudo apt-get update
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
	build-essential cmake ninja-build pkg-config file wget ca-certificates \
	qt6-base-dev qt6-base-dev-tools qmake6 qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools \
	libqt6svg6-dev libqt6opengl6-dev qt6-multimedia-dev qt6-qpa-plugins qt6-wayland \
	libgl-dev libegl-dev libepoxy-dev libsdl2-dev libzip-dev zipcmp zipmerge ziptool libsqlite3-dev libelf-dev \
	libpng-dev zlib1g-dev liblua5.4-dev \
	libavcodec-dev libavformat-dev libavfilter-dev libavutil-dev libswscale-dev libswresample-dev \
	libfuse2 patchelf desktop-file-utils

echo "==> Configuring"
cmake -S "$SRC" -B "$WORK/build" -G Ninja \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_INSTALL_PREFIX=/usr \
	-DBUILD_QT=ON -DBUILD_SDL=OFF -DFORCE_QT_VERSION=6 \
	-DUSE_DISCORD_RPC=OFF -DBUILD_LTO=OFF \
	-DBUILD_SUITE=OFF -DBUILD_CINEMA=OFF -DBUILD_UPDATER=OFF -DSKIP_GIT=ON \
	-DBUILD_STATIC=ON -DBUILD_SHARED=OFF

echo "==> Building"
cmake --build "$WORK/build" -j"$(nproc)"

echo "==> Installing into AppDir"
rm -rf "$WORK/AppDir"
DESTDIR="$WORK/AppDir" cmake --install "$WORK/build"

echo "==> Fetching linuxdeploy (official GitHub releases)"
cd "$WORK"
fetch() {
	[ -x "$1" ] || { wget -q -O "$1" "$2"; chmod +x "$1"; }
}
fetch linuxdeploy-x86_64.AppImage \
	https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
	https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage

echo "==> Packaging AppImage"
export QMAKE="$(command -v qmake6 || echo /usr/lib/qt6/bin/qmake)"
export EXTRA_QT_PLUGINS="svg;iconengines;imageformats;wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client"
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so"
export APPIMAGE_EXTRACT_AND_RUN=1   # CI runners have no FUSE
export LD_LIBRARY_PATH="$WORK/AppDir/usr/lib:$WORK/AppDir/usr/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
export LDAI_OUTPUT="$OUT/mGBA-PS2UI-x86_64.AppImage"
DESKTOP="$(ls "$WORK"/AppDir/usr/share/applications/*.desktop | head -n1)"
./linuxdeploy-x86_64.AppImage \
	--appdir "$WORK/AppDir" \
	--desktop-file "$DESKTOP" \
	--plugin qt \
	--output appimage

echo "==> Smoke test (version only, no display needed)"
"$LDAI_OUTPUT" --version || true

ls -lh "$LDAI_OUTPUT"
