#!/usr/bin/env bash
# Prints the package version: VERSION itself on its v<VERSION> tag, else <VERSION>+<commits>.g<sha>.
set -euo pipefail

readonly ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"

base_version() {
    tr -d '[:space:]' < "$ROOT/VERSION"
}

on_release_tag() {
    local base="$1"
    git -C "$ROOT" describe --tags --exact-match --match "v$base" HEAD >/dev/null 2>&1
}

commits_since_last_tag() {
    local last_tag
    if last_tag="$(git -C "$ROOT" describe --tags --abbrev=0 --match 'v*' HEAD 2>/dev/null)"; then
        git -C "$ROOT" rev-list --count "$last_tag..HEAD"
    else
        git -C "$ROOT" rev-list --count HEAD
    fi
}

main() {
    local base short_sha
    base="$(base_version)"
    if on_release_tag "$base"; then
        echo "$base"
        return 0
    fi
    short_sha="$(git -C "$ROOT" rev-parse --short HEAD)"
    echo "$base+$(commits_since_last_tag).g$short_sha"
}

main "$@"
