#!/usr/bin/env bash
# Usage: packaging/shared/licenses/check-ffmpeg-license.sh <libavutil.a, binary or config file>
# Fails when the FFmpeg configuration has --enable-gpl or --enable-nonfree (LGPL-3.0-or-later builds pass --enable-version3).
# A binary file is read for the configure options that libavutil embeds (they hold --prefix=); a text file is read as is.
# Pass the static libavutil.a: a linked program drops that string when it never calls avutil_configuration().
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/lib.sh"

readonly FORBIDDEN_OPTION='--enable-(gpl|nonfree)([[:space:]]|$)'
# Prints the FFmpeg configure options: the embedded string for a binary file, else the file text.
configure_text() {
    local file="$1"
    if grep -qI . "$file"; then
        cat "$file"
    else
        strings -n 8 "$file" | grep -E -- '--prefix=' || true
    fi
}

main() {
    [[ $# -eq 1 ]] || die "usage: packaging/shared/licenses/check-ffmpeg-license.sh <libavutil.a, binary or config file>"
    [[ -f "$1" ]] || die "no such file: $1"
    local text forbidden
    text="$(configure_text "$1")"
    [[ -n "$text" ]] || die "no FFmpeg configuration found in $1"
    forbidden="$(grep -Eo -- "$FORBIDDEN_OPTION" <<<"$text" | sed 's/[[:space:]]*$//' | sort -u || true)"
    if [[ -n "$forbidden" ]]; then
        die "FFmpeg was built with forbidden options: $(tr '\n' ' ' <<<"$forbidden")"
    fi
    log "FFmpeg configuration has no --enable-gpl or --enable-nonfree ($1)"
}

main "$@"
