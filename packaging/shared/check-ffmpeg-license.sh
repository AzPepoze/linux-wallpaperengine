#!/usr/bin/env bash
# Usage: packaging/shared/check-ffmpeg-license.sh <binary or config file>
# Fails when the FFmpeg configuration has --enable-gpl or --enable-nonfree (LGPL-3.0-or-later builds pass --enable-version3).
# An ELF file is read for the "configuration:" string that libavutil embeds; any other file is read as text.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

readonly FORBIDDEN_OPTION='--enable-(gpl|nonfree)([[:space:]]|$)'
readonly ELF_MAGIC=$'\x7fELF'

# Prints the FFmpeg configure options: the embedded string for an ELF file, else the file text.
configure_text() {
    local file="$1"
    if [[ "$(head -c 4 "$file")" == "$ELF_MAGIC" ]]; then
        strings -n 8 "$file" | grep -o 'configuration: --.*' || true
    else
        cat "$file"
    fi
}

main() {
    [[ $# -eq 1 ]] || die "usage: packaging/shared/check-ffmpeg-license.sh <binary or config file>"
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
