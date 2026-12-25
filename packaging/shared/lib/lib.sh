#!/usr/bin/env bash
# Shared helpers for the packaging scripts. Sourced, never run directly.

readonly LIB_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly SHARED_DIR="$(cd "$LIB_DIR/.." && pwd)"
readonly PACKAGING_DIR="$(cd "$SHARED_DIR/.." && pwd)"
readonly PROJECT_DIR="$(cd "$PACKAGING_DIR/.." && pwd)"
readonly ASSETS_DIR="$SHARED_DIR/assets"
readonly LICENSES_DIR="$SHARED_DIR/licenses"
readonly NOTICES_DIR="$PROJECT_DIR/LICENSES"
readonly PACKAGE_NAME="linux-wallpaperengine"
readonly APP_ID="io.github.AzPepoze.linux-wallpaperengine"
readonly DOWNLOAD_RETRIES=5
readonly PACKAGE_CACHE_DIR="${LWE_PACKAGING_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/linux-wallpaperengine-packaging}"

die() {
    echo "error: $*" >&2
    exit 1
}

log() {
    echo "==> $*" >&2
}

# Runs a command and prints its wall time in seconds.
timed() {
    local start="$SECONDS"
    "$@"
    local status=$?
    log "wall time $((SECONDS - start))s: $*"
    return "$status"
}

# Downloads URL to DEST and fails unless its sha256 is SHA256. Existing DEST is reused when the hash matches.
fetch_verified() {
    local url="$1" sha256="$2" dest="$3"
    mkdir -p "$(dirname "$dest")"
    if [[ -f "$dest" ]] && echo "$sha256  $dest" | sha256sum -c --status; then
        return 0
    fi
    local partial="$dest.partial"
    curl --fail --location --silent --show-error --retry "$DOWNLOAD_RETRIES" --output "$partial" "$url" || die "download failed: $url"
    if ! echo "$sha256  $partial" | sha256sum -c --status; then
        rm -f "$partial"
        die "checksum mismatch for $url"
    fi
    mv "$partial" "$dest"
}

# Writes folder DIR under PARENT into gzip tar ARCHIVE owned by root, so the bytes do not depend on the builder account.
reproducible_tar() {
    local parent="$1" archive="$2" dir="$3"
    tar --owner=0 --group=0 --numeric-owner -C "$parent" -czf "$archive" "$dir"
}
