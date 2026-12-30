#!/usr/bin/env bash
# Usage: packaging/shared/lib/nfpm.sh <deb|rpm> <version> <stagedir> <outdir>
# Packs the staged install tree into a .deb or .rpm with nfpm, using packaging/<format>/nfpm.yaml.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

readonly NFPM_PINNED_VERSION="2.49.2"
readonly NFPM_PINNED_SHA256="494554fc9105c0bcea5c5e8e6cb9b4ac155ff5b22f27501c9e9e8d8803ca1c15"
readonly NFPM_PINNED_URL="https://github.com/goreleaser/nfpm/releases/download/v$NFPM_PINNED_VERSION/nfpm_${NFPM_PINNED_VERSION}_Linux_x86_64.tar.gz"

# Uses nfpm from PATH when present, else the pinned release in the cache (checksum verified).
nfpm_binary() {
    if command -v nfpm >/dev/null 2>&1; then
        command -v nfpm
        return 0
    fi
    local dir="$PACKAGE_CACHE_DIR/nfpm-$NFPM_PINNED_VERSION"
    local archive="$dir/nfpm.tar.gz"
    if [[ ! -x "$dir/nfpm" ]]; then
        fetch_verified "$NFPM_PINNED_URL" "$NFPM_PINNED_SHA256" "$archive"
        tar -xzf "$archive" -C "$dir" nfpm
    fi
    echo "$dir/nfpm"
}

# Fills @VERSION@ and @STAGE@ in the format's nfpm.yaml.
render_config() {
    local format="$1" version="$2" stage="$3" rendered="$4"
    sed -e "s|@VERSION@|$version|g" -e "s|@STAGE@|$stage|g" "$PACKAGING_DIR/$format/nfpm.yaml" > "$rendered"
}

main() {
    local format="$1" version="$2" stage="$3" outdir="$4"
    case "$format" in
        deb | rpm) ;;
        *) die "format must be deb or rpm, not '$format'" ;;
    esac
    [[ -d "$stage/usr" ]] || die "stage has no usr/ folder: $stage"
    local nfpm rendered
    nfpm="$(nfpm_binary)"
    mkdir -p "$outdir"
    rendered="$(mktemp)"
    trap "rm -f '$rendered'" EXIT
    render_config "$format" "$version" "$(cd "$stage" && pwd)" "$rendered"
    timed "$nfpm" package --config "$rendered" --packager "$format" --target "$outdir"
    compgen -G "$outdir/*.$format" >/dev/null || die "nfpm wrote no .$format file to $outdir"
}

main "$@"
