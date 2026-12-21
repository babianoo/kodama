#!/usr/bin/env bash
# Makes the Linux download, Kodama-<version>-x86_64.AppImage: one file
# that runs on most distributions without installing anything. GitHub
# Actions makes it for each release (.github/workflows/appimage.yml), which
# also lists what it needs installed: FLTK 1.4, curl, nlohmann_json and the
# rest of README.md's dependencies, the Vulkan headers with glslc and
# SPIRV-Headers, and Microsoft's prebuilt onnxruntime for Linux.
#
#   ONNXRUNTIME_ROOT=<onnxruntime-linux-x64 folder> installer/make_appimage.sh
#
# It builds in build-appimage (BUILD_DIR changes that), installs the app
# into an AppDir there the way CMake installs it (bin, share/kodama), and
# packs that with linuxdeploy, which adds the libraries the app needs.
#
# Left out, so the system's are used: what every desktop has (glibc, the
# graphics and audio libraries, fontconfig; linuxdeploy's own list), and the
# Vulkan loader, which has to match the system's GPU drivers. The app needs
# the loader to start, as on Windows: GPU drivers bring it.
#
# An AppImage only runs on systems at least as new as the one it was built
# on (their glibc), so the release's is built on Ubuntu 22.04, the oldest
# still supported, not on a rolling distribution like Arch. Its compiler is
# newer than the system's, so the app links its C++ library (libstdc++)
# statically: the system's older one, which linuxdeploy leaves out, would
# lack what it needs.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=${BUILD_DIR:-$root/build-appimage}
onnxruntime=${ONNXRUNTIME_ROOT:?Set ONNXRUNTIME_ROOT to the onnxruntime-linux-x64 folder from Microsoft}

version=$(git -C "$root" describe --tags 2>/dev/null || true)
version=${version#v}
[ -n "$version" ] || version=$(date +%Y.%m.%d)

# Built for any x64 PC from about 2013 on, as the Windows .exe is
cmake -S "$root" -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DKODAMA_GPU=ON \
    -DONNXRUNTIME_ROOT="$onnxruntime" \
    -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" \
    -DGGML_NATIVE=OFF -DGGML_AVX=ON -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON
cmake --build "$build" -j "$(nproc)" --target kodama dictionary
[ -f "$build/jitendex.kdict" ] || { echo "No dictionary was built: see CMake's warnings above" >&2; exit 1; }
[ -f "$build/pitch_accents.kpitch" ] || { echo "No pitch accents were built: see CMake's warnings above" >&2; exit 1; }

appdir=$build/AppDir
rm -rf "$appdir"
DESTDIR=$appdir cmake --install "$build"
install -Dm644 "$onnxruntime/LICENSE" "$appdir/usr/share/licenses/kodama/onnxruntime-LICENSE.txt"
install -Dm644 "$onnxruntime/ThirdPartyNotices.txt" \
    "$appdir/usr/share/licenses/kodama/onnxruntime-ThirdPartyNotices.txt"
# The icon file managers show for the AppImage, which has to be a PNG: put
# there now, as appimagetool only makes one from a PNG in the AppDir's root,
# and linuxdeploy may put the SVG there instead
icon=$appdir/usr/share/icons/hicolor/256x256/apps/kodama.png
cp "$icon" "$appdir/.DirIcon"

tools=$build/tools
mkdir -p "$tools"
linuxdeploy=$tools/linuxdeploy-x86_64.AppImage
if [ ! -x "$linuxdeploy" ]; then
    curl -fL -o "$linuxdeploy" \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
    chmod +x "$linuxdeploy"
fi

output=$build/Kodama-$version-x86_64.AppImage
rm -f "$output"
# libonnxruntime.so is found there, to be packed with the app. Without FUSE,
# e.g. in a container, linuxdeploy runs unpacked.
LD_LIBRARY_PATH="$onnxruntime/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
APPIMAGE_EXTRACT_AND_RUN=1 \
OUTPUT=$output \
"$linuxdeploy" \
    --appdir "$appdir" \
    --desktop-file "$appdir/usr/share/applications/kodama.desktop" \
    --icon-file "$icon" \
    --exclude-library 'libvulkan.so*' \
    --output appimage

# What was packed is still in the AppDir. The AppImage catalog's test fails
# without a PNG .DirIcon
file -L "$appdir/.DirIcon" | grep -q 'PNG image' || { echo "The AppDir has no PNG .DirIcon" >&2; exit 1; }
# The app has its own C++ library (see above), so it asks none of the system
if objdump -T "$appdir/usr/bin/kodama" | grep -q GLIBCXX; then
    echo "The app needs the system's libstdc++: it wasn't linked statically" >&2
    exit 1
fi

echo "Made $output"
