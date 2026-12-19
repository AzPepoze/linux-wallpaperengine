#!/usr/bin/env bash
# Usage: packaging/portable/build.sh <version> <stagedir> <outdir>
# Writes linux-wallpaperengine-<version>-x86_64.tar.gz and linux-wallpaperengine-<version>-x86_64.AppImage.
# Both use the staged tree from packaging/shared/stage.sh. Qt and the other system libraries are not bundled.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../shared/lib.sh"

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

# Copies the portable tree: bin/, lib/linux-wallpaperengine/ (plugins), LICENSE and THIRD_PARTY_NOTICES.md.
build_tarball() {
    local version="$1" stage="$2" outdir="$3" work="$4"
    local top="$PACKAGE_NAME-$version-x86_64"
    mkdir -p "$work/$top/bin" "$work/$top/lib/$PACKAGE_NAME"
    cp -a "$stage/usr/bin/." "$work/$top/bin/"
    cp -a "$stage/usr/lib/$PACKAGE_NAME/." "$work/$top/lib/$PACKAGE_NAME/"
    cp -a "$stage/usr/share/licenses/$PACKAGE_NAME/." "$work/$top/"
    tar --owner=0 --group=0 --numeric-owner -C "$work" -czf "$outdir/$top.tar.gz" "$top"
    log "wrote $outdir/$top.tar.gz"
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
    local tool appdir="$work/AppDir" name="$PACKAGE_NAME-$version-x86_64"
    tool="$(appimagetool_binary)"
    mkdir -p "$appdir/usr"
    cp -a "$stage/usr/bin" "$stage/usr/lib" "$stage/usr/share" "$appdir/usr/"
    cp "$SHARED_DIR/$APP_ID.desktop" "$appdir/$APP_ID.desktop"
    cp "$SHARED_DIR/$APP_ID.png" "$appdir/$APP_ID.png"
    ln -sf "$APP_ID.png" "$appdir/.DirIcon"
    write_app_run "$appdir"
    timed env ARCH=x86_64 "$tool" --appimage-extract-and-run "$appdir" "$outdir/$name.AppImage"
}

main() {
    [[ $# -eq 3 ]] || die "usage: packaging/portable/build.sh <version> <stagedir> <outdir>"
    local version="$1" stage outdir work
    stage="$(cd "$2" && pwd)"
    mkdir -p "$3"
    outdir="$(cd "$3" && pwd)"
    work="$(mktemp -d)"
    trap "rm -rf '$work'" EXIT
    build_tarball "$version" "$stage" "$outdir" "$work"
    build_appimage "$version" "$stage" "$outdir" "$work"
}

main "$@"
