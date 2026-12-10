#!/bin/bash
# Builds, tests and packages Lumen as an AppImage, inside a fresh Ubuntu 22.04
# container, the same way in CI and on a desktop:
#
#   podman run --rm -v "$PWD:/src" -w /src docker.io/library/ubuntu:22.04 ci/appimage.sh
#
# Ubuntu 22.04's glibc is old enough that the AppImage runs on most distros
# still in use, and Qt comes from the Qt Company's own binaries (through
# aqtinstall) because 22.04's Qt is too old. The AppImage lands in dist/.
set -euo pipefail

QT_VERSION="${QT_VERSION:-6.12.1}"
# Pinned, so a new linuxdeploy can't change a release without a commit here.
LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_QT_URL="https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage"

src="$(cd "$(dirname "$0")/.." && pwd)"
work="${WORK_DIR:-/tmp/lumen-appimage}"
mkdir -p "$work" "$src/dist"

echo "== packages"
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
# Build tools, what Qt's binaries link against, and a font for the window tests.
apt-get install -y -qq --no-install-recommends \
    build-essential git file curl ca-certificates python3-pip pkg-config libpipewire-0.3-dev \
    libgl1-mesa-dev libegl1 libxkbcommon0 libxkbcommon-x11-0 libfontconfig1 libfreetype6 \
    libglib2.0-0 libdbus-1-3 libwayland-client0 libwayland-cursor0 libwayland-egl1 \
    libxcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 \
    libxcb-render-util0 libxcb-shape0 libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 libx11-xcb1 \
    fonts-dejavu-core >/dev/null

echo "== Qt $QT_VERSION"
# Qt 6.12 needs CMake 3.25, newer than 22.04 has.
pip3 install -q aqtinstall "cmake>=3.25"
qt="$work/qt/$QT_VERSION/gcc_64"
# WORK_DIR can be a mounted folder, so a rerun reuses the download.
if [ ! -x "$qt/bin/qmake" ]; then
    (cd "$work" && aqt install-qt -O "$work/qt" linux desktop "$QT_VERSION" linux_gcc_64) >"$work/aqt.log" 2>&1 \
        || { tail -20 "$work/aqt.log"; exit 1; }
fi

echo "== build and test"
build="$work/build"
cmake -S "$src" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_INSTALL_PREFIX=/usr >/dev/null
cmake --build "$build" -j"$(nproc)"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$build" --output-on-failure
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"

echo "== AppImage $version"
appdir="$work/AppDir"
rm -rf "$appdir"
DESTDIR="$appdir" cmake --install "$build" >/dev/null
curl -fsSL -o "$work/linuxdeploy" "$LINUXDEPLOY_URL"
curl -fsSL -o "$work/linuxdeploy-plugin-qt" "$LINUXDEPLOY_QT_URL"
chmod +x "$work/linuxdeploy" "$work/linuxdeploy-plugin-qt"

# Containers have no FUSE, so the tools unpack themselves instead.
export APPIMAGE_EXTRACT_AND_RUN=1
export QMAKE="$qt/bin/qmake"
export LD_LIBRARY_PATH="$qt/lib"
# The QML Lumen imports; Wayland with its window plugins as well as X11;
# and offscreen, for screenshots and checks with no display.
export QML_SOURCES_PATHS="$src/src"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqoffscreen.so"
export LDAI_OUTPUT="$src/dist/Lumen-$version-x86_64.AppImage"
cd "$work"
./linuxdeploy --appdir "$appdir" \
    --desktop-file "$appdir/usr/share/applications/lumen.desktop" \
    --icon-file "$appdir/usr/share/icons/hicolor/scalable/apps/lumen.svg" \
    --executable "$appdir/usr/bin/lumen" \
    --plugin qt >"$work/linuxdeploy.log" 2>&1 \
    || { tail -20 "$work/linuxdeploy.log"; exit 1; }
# The Qt plugin leaves out Wayland's window plugins, without which the
# Wayland platform can't open a window, so copy them and their libraries.
for dir in wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
    cp -r "$qt/plugins/$dir" "$appdir/usr/plugins/"
done
./linuxdeploy --appdir "$appdir" \
    --deploy-deps-only "$appdir/usr/plugins/wayland-shell-integration" \
    --deploy-deps-only "$appdir/usr/plugins/wayland-decoration-client" \
    --deploy-deps-only "$appdir/usr/plugins/wayland-graphics-integration-client" >>"$work/linuxdeploy.log" 2>&1 \
    || { tail -20 "$work/linuxdeploy.log"; exit 1; }
# The Qt plugin adds a hook forcing the gtk2 platform theme on GNOME and
# XFCE, which isn't bundled; Lumen draws its own theme anyway.
echo "# Emptied by ci/appimage.sh: Lumen uses its own theme." >"$appdir/apprun-hooks/linuxdeploy-plugin-qt-hook.sh"
# tls: the updater reads GitHub over HTTPS (OpenSSL is the system's, loaded
# at run time).
for dir in platforms/libqwayland.so wayland-shell-integration tls/libqopensslbackend.so; do
    [ -e "$appdir/usr/plugins/$dir" ] || { echo "missing from the AppImage: $dir"; exit 1; }
done
# Screen glow loads the system's PipeWire, which must match its daemon.
if find "$appdir" -name 'libpipewire*' | grep -q .; then
    echo "libpipewire must not be bundled"; exit 1
fi
./linuxdeploy --appdir "$appdir" --output appimage >>"$work/linuxdeploy.log" 2>&1 \
    || { tail -20 "$work/linuxdeploy.log"; exit 1; }

# The AppImage must start, know its version, and open its window offscreen.
"$LDAI_OUTPUT" --appimage-extract-and-run --version
shot="$work/check.png"
rm -f "$shot"
OMARCHY_LOOK_SCREENSHOT="$shot" OMARCHY_LOOK_DELAY_MS=1500 QT_QPA_PLATFORM=offscreen \
    timeout 60 "$LDAI_OUTPUT" --appimage-extract-and-run --demo >"$work/check.log" 2>&1 || true
[ -s "$shot" ] || { echo "the AppImage didn't draw its window:"; tail -20 "$work/check.log"; exit 1; }
ls -l "$src/dist"
