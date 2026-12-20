#!/usr/bin/env bash
# Usage: packaging/arch/aur/render.sh <name> <version> <sha256> <outdir>
# Fills @VERSION@ and @SHA256@ in packaging/arch/aur/<name>/PKGBUILD, copies it to <outdir>, and writes .SRCINFO.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../../shared/lib/lib.sh"

main() {
    [[ $# -eq 4 ]] || die "usage: packaging/arch/aur/render.sh <name> <version> <sha256> <outdir>"
    local name="$1" version="$2" sha256="$3" outdir="$4"
    local src="$PACKAGING_DIR/arch/aur/$name/PKGBUILD"
    [[ -f "$src" ]] || die "no PKGBUILD for $name"
    [[ "$version" =~ ^[0-9][0-9A-Za-z.+~_]*$ ]] || die "bad version: $version"
    [[ "$sha256" =~ ^[0-9a-f]{64}$ || "$sha256" == "SKIP" ]] || die "bad sha256: $sha256"
    mkdir -p "$outdir"
    sed -e "s/@VERSION@/$version/g" -e "s/@SHA256@/$sha256/g" "$src" > "$outdir/PKGBUILD"
    if ! command -v makepkg >/dev/null 2>&1; then
        die "makepkg not found: PKGBUILD written to $outdir but .SRCINFO not generated"
    fi
    (cd "$outdir" && makepkg --printsrcinfo > .SRCINFO)
    log "wrote $outdir/PKGBUILD and .SRCINFO"
}

main "$@"
