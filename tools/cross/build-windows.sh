#!/usr/bin/env bash
# Build the Windows x64 package of live.studio on Linux (no Windows machine, no GitHub Actions).
#
# Needs: clang-19 lld-19 llvm-19 (with a clang-cl link in /usr/lib/llvm-19/bin), cmake, ninja,
#        git, curl, unzip, cabextract, 7z, python3, cargo (for xwin), and a host build toolchain for Qt.
# Usage:  tools/cross/build-windows.sh WORK_DIR
# Result: WORK_DIR/pkg/live.studio (portable folder) and WORK_DIR/live.studio-<ver>-windows-x64.zip
set -euo pipefail
work=$(realpath -m "$1"); mkdir -p "$work"; cd "$work"
repo=$(cd "$(dirname "$0")/../.." && pwd)
obs_ver=30.2.3 deps_ver=2024-05-08 qt_ver=6.6.3
tc="$repo/cmake/toolchains/windows-x64-clang-cl.cmake"

# 1. MSVC CRT + Windows SDK (+ATL), with case-insensitive aliases.
command -v xwin >/dev/null || cargo install xwin
[ -d xwin ] || xwin --accept-license --include-atl --arch x86_64 splat --output xwin

# 2. OBS's prebuilt Windows dependencies (FFmpeg, x264, ...) and Qt for Windows.
dl=https://github.com/obsproject/obs-deps/releases/download/$deps_ver
[ -d deps ] || { curl -sSfLo deps.zip "$dl/windows-deps-$deps_ver-x64.zip"; mkdir deps; unzip -q deps.zip -d deps; }
[ -d qtwin ] || { curl -sSfLo qt6.zip "$dl/windows-deps-qt6-$deps_ver-x64.zip"; mkdir qtwin; unzip -q qt6.zip -d qtwin; }

# 3. Qt host tools (moc/rcc/uic) of the same version, for Linux.
if [ ! -d qthost ]; then
  [ -d qtbase ] || git clone -q --depth 1 --branch v$qt_ver https://github.com/qt/qtbase.git qtbase
  cmake -S qtbase -B qtbase-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$work/qthost" \
    -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF -DFEATURE_xcb=OFF -DFEATURE_opengl=OFF -DFEATURE_sql=OFF \
    -DFEATURE_testlib=OFF -DFEATURE_printsupport=OFF -DFEATURE_dbus=OFF -DFEATURE_glib=OFF -DFEATURE_icu=OFF \
    -DFEATURE_vulkan=OFF -DINPUT_openssl=no
  ninja -C qtbase-build install
fi

# 4. libobs + plugins, patched for a Linux-hosted clang-cl build (64-bit only, no UI/browser).
if [ ! -d obs-src ]; then
  git clone -q --depth 1 --branch $obs_ver https://github.com/obsproject/obs-studio.git obs-src
  git -C obs-src submodule update -q --init --depth 1 --recursive \
    plugins/obs-outputs/ftl-sdk plugins/win-dshow/libdshowcapture
  git -C obs-src apply "$repo/tools/cross/obs-$obs_ver-cross.patch"
fi
python3 -I "$repo/tools/cross/xwin-case-links.py" xwin obs-src "$repo/src" qtwin/include
cmake -S obs-src -B obs-build -G Ninja -DCMAKE_SYSTEM_NAME=Windows -DOBS_CMAKE_VERSION=3.0.0 \
  -DCMAKE_TOOLCHAIN_FILE="$tc" -DXWIN_DIR="$work/xwin" -DCMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION=10.0.26100.0 \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$work/deps" -DCMAKE_FIND_ROOT_PATH="$work/deps" \
  -DENABLE_UI=OFF -DENABLE_SCRIPTING=OFF -DENABLE_WEBRTC=OFF -DENABLE_AJA=OFF -DENABLE_VLC=OFF -DENABLE_VST=OFF \
  -DENABLE_BROWSER=OFF -DENABLE_WEBSOCKET=OFF -DENABLE_NEW_MPEGTS_OUTPUT=OFF -DENABLE_HEVC=ON \
  -DENABLE_VIRTUALCAM=OFF -DENABLE_CCACHE=OFF -DENABLE_DECKLINK=OFF -DCMAKE_COMPILE_WARNING_AS_ERROR=OFF
ninja -C obs-build
rm -rf obs && cmake --install obs-build --prefix obs && cmake --install obs-build --prefix obs --component Development

# 5. live.studio (OAuth IDs are read from LS_* environment variables, never stored in the repo).
cmake -S "$repo" -B app-build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$tc" -DXWIN_DIR="$work/xwin" \
  -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH="$work/qthost" \
  -DCMAKE_PREFIX_PATH="$work/qtwin;$work/obs/cmake;$work/obs" -DCMAKE_FIND_ROOT_PATH="$work/qtwin;$work/obs;$work/deps" \
  -DLS_GOOGLE_CLIENT_ID="${LS_GOOGLE_CLIENT_ID:-}" -DLS_GOOGLE_CLIENT_SECRET="${LS_GOOGLE_CLIENT_SECRET:-}" \
  -DLS_TWITCH_CLIENT_ID="${LS_TWITCH_CLIENT_ID:-}" -DLS_FACEBOOK_APP_ID="${LS_FACEBOOK_APP_ID:-}" \
  -DLS_FACEBOOK_CLIENT_TOKEN="${LS_FACEBOOK_CLIENT_TOKEN:-}"
ninja -C app-build

# 6. Package: OBS runtime, Qt, FFmpeg DLLs and the app-local VC++ runtime.
"$repo/tools/cross/package-windows.sh" pkg/live.studio app-build obs deps qtwin
if [ ! -d vcredist ]; then
  curl -sSfLo vc_redist.x64.exe https://aka.ms/vs/17/release/vc_redist.x64.exe
  mkdir -p vcredist && (cd vcredist && cabextract -q ../vc_redist.x64.exe && for f in a*; do cabextract -q "$f" 2>/dev/null || true; done)
fi
for d in msvcp140 msvcp140_1 msvcp140_2 vcruntime140 vcruntime140_1; do
  cp "vcredist/$d.dll_amd64" "pkg/live.studio/bin/64bit/$d.dll"
done
printf '@echo off\r\nstart "" "%%~dp0bin\\64bit\\live.studio.exe"\r\n' > pkg/live.studio/live.studio.bat
ver=$(sed -n 's/^project(live-studio VERSION \([0-9.]*\).*/\1/p' "$repo/CMakeLists.txt")
rm -f "live.studio-$ver-windows-x64.zip"
(cd pkg && 7z a -tzip -mx=9 "../live.studio-$ver-windows-x64.zip" live.studio >/dev/null)
echo "done: $work/live.studio-$ver-windows-x64.zip"
