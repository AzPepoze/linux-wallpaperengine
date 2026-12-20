#!/usr/bin/env bash
# Usage: packaging/appimage/build.sh <version> <stagedir> <outdir>
# Writes linux-wallpaperengine-<version>-x86_64.AppImage from the staged tree of packaging/shared/lib/stage.sh.
# Qt and the other system libraries are not bundled.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../shared/lib/lib.sh"
source "$(dirname "${BASH_SOURCE[0]}")/../shared/lib/portable.sh"

readonly APPIMAGETOOL_VERSION="1.9.1"
readonly APPIMAGETOOL_SHA256="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
readonly APPIMAGETOOL_URL="https://github.com/AppImage/appimagetool/releases/download/$APPIMAGETOOL_VERSION/appimagetool-x86_64.AppImage"

# Downloads the pinned appimagetool into the cache (checksum verified) and prints its path.
appimagetool_binary() {
    local tool="$PACKAGE_CACHE_DIR/appimagetool-$APPIMAGETOOL_VERSION-x86_64.AppImage"
    fetch_verified "$APPIMAGETOOL_URL" "$APPIMAGETOOL_SHA256" "$tool"
    chmod +x "$tool"
    echo "$tool"
}

write_app_run() {
    local appdir="$1"
    cat > "$appdir/AppRun" <<'APPRUN'
#!/bin/sh
here="$(dirname "$(readlink -f "$0")")"
exec "$here/usr/bin/linux-wallpaperengine" "$@"
APPRUN
    chmod 755 "$appdir/AppRun"
}

# AppDir layout: the staged usr/ tree plus the root desktop entry, icon and AppRun that AppImage expects.
build_appimage() {
    local version="$1" stage="$2" outdir="$3" work="$4"
    local tool appdir="$work/AppDir" name
    name="$(portable_name "$version")"
    tool="$(appimagetool_binary)"
    mkdir -p "$appdir/usr"
    cp -a "$stage/usr/bin" "$stage/usr/lib" "$stage/usr/share" "$appdir/usr/"
    ln -sf "$APP_ID.metainfo.xml" "$appdir/usr/share/metainfo/$APP_ID.appdata.xml"
    cp "$ASSETS_DIR/$APP_ID.desktop" "$appdir/$APP_ID.desktop"
    cp "$ASSETS_DIR/$APP_ID.png" "$appdir/$APP_ID.png"
    ln -sf "$APP_ID.png" "$appdir/.DirIcon"
    write_app_run "$appdir"
    timed env ARCH=x86_64 "$tool" --appimage-extract-and-run "$appdir" "$outdir/$name.AppImage"
}

main() {
    [[ $# -eq 3 ]] || die "usage: packaging/appimage/build.sh <version> <stagedir> <outdir>"
    local version="$1" stage outdir work
    stage="$(portable_stage "$2")"
    mkdir -p "$3"
    outdir="$(cd "$3" && pwd)"
    work="$(mktemp -d)"
    trap "rm -rf '$work'" EXIT
    build_appimage "$version" "$stage" "$outdir" "$work"
}

main "$@"
