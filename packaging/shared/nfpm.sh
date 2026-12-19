#!/usr/bin/env bash
# Usage: packaging/shared/nfpm.sh <deb|rpm> <version> <stagedir> <outdir>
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

# The sonames of the libraries the binary loads from system packages that the rpm must require.
readonly RPM_SONAME_PATTERN='^(libavcodec|libavformat|libavutil|libswscale|libswresample|libcjson|liblz4)\.so\.'

# Writes one nfpm depends item per soname the binary needs, as an rpm capability: libavcodec.so.61()(64bit).
# rpm needs these because nfpm does not scan the binary the way rpmbuild does.
write_rpm_soname_depends() {
    local binary="$1" items="$2" sonames
    sonames="$(readelf -d "$binary" | sed -n 's/.*(NEEDED).*Shared library: \[\(.*\)\].*/\1/p' | grep -E "$RPM_SONAME_PATTERN" || true)"
    [[ -n "$sonames" ]] || die "no FFmpeg, cJSON or lz4 soname in $binary"
    sed -e 's/$/()(64bit)/' -e 's/^/  - /' <<<"$sonames" > "$items"
}

# Writes a copy of the format's nfpm.yaml with @VERSION@ and @STAGE@ filled in, and the @SONAME_DEPENDS@ line
# replaced by the lines in the soname file (rpm only; deb has no such line).
render_config() {
    local format="$1" version="$2" stage="$3" sonames="$4" rendered="$5"
    sed -e "s|@VERSION@|$version|g" -e "s|@STAGE@|$stage|g" \
        -e "/@SONAME_DEPENDS@/{r $sonames" -e "d}" "$PACKAGING_DIR/$format/nfpm.yaml" > "$rendered"
}

main() {
    local format="$1" version="$2" stage="$3" outdir="$4"
    case "$format" in
        deb | rpm) ;;
        *) die "format must be deb or rpm, not '$format'" ;;
    esac
    [[ -d "$stage/usr" ]] || die "stage has no usr/ folder: $stage"
    local nfpm rendered sonames
    nfpm="$(nfpm_binary)"
    mkdir -p "$outdir"
    rendered="$(mktemp)"
    sonames="$(mktemp)"
    trap "rm -f '$rendered' '$sonames'" EXIT
    if [[ "$format" == rpm ]]; then
        write_rpm_soname_depends "$stage/usr/bin/linux-wallpaperengine" "$sonames"
    else
        : > "$sonames"
    fi
    render_config "$format" "$version" "$(cd "$stage" && pwd)" "$sonames" "$rendered"
    timed "$nfpm" package --config "$rendered" --packager "$format" --target "$outdir"
    compgen -G "$outdir/*.$format" >/dev/null || die "nfpm wrote no .$format file to $outdir"
}

main "$@"
