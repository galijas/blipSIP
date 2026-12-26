#!/usr/bin/env bash
# Makes blipSIP-<version>-x86_64.AppImage from an existing build folder.
#   packaging/appimage.sh <build folder> <output folder>
set -euo pipefail
build="$(realpath "$1")"; mkdir -p "$2"; out="$(realpath "$2")"
work="$build/appimage"; rm -rf "$work"; mkdir -p "$work"; cd "$work"

get() { # name, sha256, url
  curl -fsSL -o "$1" "$3"
  echo "$2  $1" | sha256sum -c --quiet
  chmod +x "$1"
}
gh=https://github.com
get linuxdeploy c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d $gh/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage
get linuxdeploy-plugin-qt-x86_64.AppImage 15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724 $gh/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage
get appimagetool ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 $gh/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
get runtime 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d $gh/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64

export APPIMAGE_EXTRACT_AND_RUN=1 # works without FUSE
version="$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")"
DESTDIR="$work/AppDir" cmake --install "$build" --prefix /usr --strip >/dev/null
# Wayland as well as X11, whichever the desktop uses.
plugins="$("${QMAKE:-qmake6}" -query QT_INSTALL_PLUGINS)"
EXTRA_PLATFORM_PLUGINS="$(cd "$plugins/platforms" && ls libqwayland*.so | paste -sd';')"
export EXTRA_PLATFORM_PLUGINS EXTRA_QT_MODULES=waylandcompositor QMAKE="${QMAKE:-$(command -v qmake6)}"
./linuxdeploy --appdir AppDir --plugin qt -d AppDir/usr/share/applications/blipsip.desktop
# The system's libsecret, which saves passwords, needs the system's own GLib.
rm -f AppDir/usr/lib/lib{glib-2.0,gobject-2.0,gio-2.0,gmodule-2.0,mount,blkid,selinux}.so*
# Qt needs this small library, and some distributions don't install it by default.
cp -L "$(ldconfig -p | awk '/libOpenGL\.so\.0.*x86-64/{print $NF; exit}')" AppDir/usr/lib/libOpenGL.so.0
./appimagetool --runtime-file runtime AppDir "$out/blipSIP-$version-x86_64.AppImage"
