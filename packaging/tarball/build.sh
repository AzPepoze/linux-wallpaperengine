#!/usr/bin/env bash
# Usage: packaging/tarball/build.sh <version> <stagedir> <outdir>
# Writes linux-wallpaperengine-<version>-x86_64.tar.gz from the staged tree of packaging/shared/lib/stage.sh.
# Qt and the other system libraries are not bundled.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../shared/lib/lib.sh"
source "$(dirname "${BASH_SOURCE[0]}")/../shared/lib/portable.sh"

# Copies the portable tree: bin/, lib/linux-wallpaperengine/ (plugins), share/linux-wallpaperengine/ (GNOME extension),
# LICENSE and THIRD_PARTY_NOTICES/.
build_tarball() {
    local version="$1" stage="$2" outdir="$3" work="$4"
    local top
    top="$(portable_name "$version")"
    mkdir -p "$work/$top/bin" "$work/$top/lib/$PACKAGE_NAME" "$work/$top/share/$PACKAGE_NAME"
    cp -a "$stage/usr/bin/." "$work/$top/bin/"
    cp -a "$stage/usr/lib/$PACKAGE_NAME/." "$work/$top/lib/$PACKAGE_NAME/"
    cp -a "$stage/usr/share/$PACKAGE_NAME/." "$work/$top/share/$PACKAGE_NAME/"
    cp -a "$stage/usr/share/licenses/$PACKAGE_NAME/." "$work/$top/"
    reproducible_tar "$work" "$outdir/$top.tar.gz" "$top"
    log "wrote $outdir/$top.tar.gz"
}

main() {
    [[ $# -eq 3 ]] || die "usage: packaging/tarball/build.sh <version> <stagedir> <outdir>"
    local version="$1" stage outdir work
    stage="$(portable_stage "$2")"
    mkdir -p "$3"
    outdir="$(cd "$3" && pwd)"
    work="$(mktemp -d)"
    trap "rm -rf '$work'" EXIT
    build_tarball "$version" "$stage" "$outdir" "$work"
}

main "$@"
