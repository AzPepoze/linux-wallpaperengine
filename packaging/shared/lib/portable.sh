#!/usr/bin/env bash
# Helpers shared by packaging/appimage/build.sh and packaging/tarball/build.sh. Sourced after lib.sh.

# Prints the portable file name without extension: linux-wallpaperengine-<version>-x86_64.
portable_name() {
    local version="$1"
    echo "$PACKAGE_NAME-$version-x86_64"
}

# Prints the absolute path of the staged tree, after checking that it has a usr/ folder.
portable_stage() {
    local stage="$1"
    [[ -d "$stage/usr" ]] || die "stage has no usr/ folder: $stage"
    (cd "$stage" && pwd)
}
