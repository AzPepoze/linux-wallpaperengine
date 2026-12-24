#!/usr/bin/env bash
# Usage: packaging/shared/ci/check-release-tag.sh <tag>
# Fails unless <tag> is v<VERSION> and the checked out commit is on main, so a tag cut from another branch never ships.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/lib.sh"

main() {
    [[ $# -eq 1 ]] || die "usage: packaging/shared/ci/check-release-tag.sh <tag>"
    local tag="$1" expected
    expected="v$(cat "$PROJECT_DIR/VERSION")"
    [[ "$tag" == "$expected" ]] || die "tag $tag does not match VERSION ($expected)"
    git -C "$PROJECT_DIR" fetch origin main
    git -C "$PROJECT_DIR" merge-base --is-ancestor HEAD origin/main || die "tag $tag points to a commit that is not on main"
}

main "$@"
