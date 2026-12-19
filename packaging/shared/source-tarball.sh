#!/usr/bin/env bash
# Usage: packaging/shared/source-tarball.sh <version> <outdir>
# Writes linux-wallpaperengine-<version>-source.tar.gz: git archive of HEAD with submodules, plus deps/ holding the
# upstream archive of every bundled dependency (packaging/shared/dependencies.tsv) and deps/README listing them.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
source "$(dirname "${BASH_SOURCE[0]}")/deps.sh"

# Copies HEAD and every submodule at its recorded commit into <root>.
archive_head() {
    local root="$1" sha path
    git -C "$PROJECT_DIR" archive --format=tar HEAD | tar -x -C "$root"
    while read -r _ _ sha path; do
        [[ -n "$path" ]] || continue
        mkdir -p "$root/$path"
        git -C "$PROJECT_DIR/$path" archive --format=tar "$sha" | tar -x -C "$root/$path"
    done < <(git -C "$PROJECT_DIR" ls-tree -r HEAD | awk '$2 == "commit"')
}

copy_dependency() {
    local name="$1" version="$2" license="$3" url="$4" sha256="$5" files="$6" deps_dir="$7"
    [[ "$url" == "$REPO_URL_PREFIX"* ]] && return 0
    local archive
    archive="$(dependency_archive "$name" "$url" "$sha256")"
    cp "$archive" "$deps_dir/$name-$(basename "$url")"
    printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$version" "$license" "$url" "$sha256" >> "$deps_dir/README"
}

main() {
    [[ $# -eq 2 ]] || die "usage: packaging/shared/source-tarball.sh <version> <outdir>"
    local version="$1" outdir work top deps_dir
    mkdir -p "$2"
    outdir="$(cd "$2" && pwd)"
    work="$(mktemp -d)"
    trap "rm -rf '$work'" EXIT
    top="$work/$PACKAGE_NAME-$version"
    mkdir -p "$top"
    archive_head "$top"
    deps_dir="$top/deps"
    mkdir -p "$deps_dir"
    printf 'name\tversion\tlicense\tupstream url\tsha256\n' > "$deps_dir/README"
    each_dependency copy_dependency "$deps_dir"
    tar --owner=0 --group=0 --numeric-owner -C "$work" -czf "$outdir/$PACKAGE_NAME-$version-source.tar.gz" "$PACKAGE_NAME-$version"
    log "wrote $outdir/$PACKAGE_NAME-$version-source.tar.gz"
}

main "$@"
