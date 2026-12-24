#!/usr/bin/env bash
# Usage: packaging/shared/ci/publish-appstream-release.sh <version> [--dry-run]
# Adds <version> with today's date to the AppStream file, then commits and pushes it to dev. Run on a checkout of dev.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/lib.sh"

readonly METAINFO="$ASSETS_DIR/$APP_ID.metainfo.xml"
readonly BOT_NAME="github-actions[bot]"
readonly BOT_EMAIL="41898282+github-actions[bot]@users.noreply.github.com"

add_release_entry() {
    local version="$1" entry
    entry="    <release version=\"$version\" date=\"$(date -u +%F)\"/>"
    grep -qE '<releases */?>' "$METAINFO" || die "no <releases> element in $METAINFO"
    sed -i -E "s|^( *)<releases */>|\1<releases>\n\1</releases>|" "$METAINFO"
    sed -i "/<releases>/a\\$entry" "$METAINFO"
}

push_to_dev() {
    local version="$1"
    git -C "$PROJECT_DIR" add "$METAINFO"
    git -C "$PROJECT_DIR" -c "user.name=$BOT_NAME" -c "user.email=$BOT_EMAIL" commit -m "chore: add appstream release $version"
    git -C "$PROJECT_DIR" push origin HEAD:dev
}

main() {
    [[ $# -ge 1 ]] || die "usage: packaging/shared/ci/publish-appstream-release.sh <version> [--dry-run]"
    local version="$1"
    if grep -qF "version=\"$version\"" "$METAINFO"; then
        log "$version is already in the AppStream file"
        return 0
    fi
    add_release_entry "$version"
    [[ "${2:-}" == "--dry-run" ]] || push_to_dev "$version"
}

main "$@"
