#!/usr/bin/env bash
# Fetches the bundled dependency sources listed in packaging/shared/licenses/dependencies.tsv. Sourced after lib.sh.

readonly DEPENDENCIES_FILE="$LICENSES_DIR/dependencies.tsv"
readonly REPO_URL_PREFIX="repo:"
readonly XML_COPYRIGHT_PREFIX="xml-copyright:"

# Prints the manifest rows (tab separated), skipping comments and the column header.
dependency_rows() {
    awk -F'\t' '!/^#/ && $1 != "name"' "$DEPENDENCIES_FILE"
}

# Calls CALLBACK with the six columns of every manifest row, then any extra arguments.
each_dependency() {
    local callback="$1" name version license url sha256 files
    shift
    while IFS=$'\t' read -r name version license url sha256 files; do
        "$callback" "$name" "$version" "$license" "$url" "$sha256" "$files" "$@"
    done < <(dependency_rows)
}

# Downloads an upstream archive into the cache (checksum verified) and prints its path.
dependency_archive() {
    local name="$1" url="$2" sha256="$3"
    local archive="$PACKAGE_CACHE_DIR/archives/$name-$(basename "$url")"
    fetch_verified "$url" "$sha256" "$archive"
    echo "$archive"
}

unpack_archive() {
    local archive="$1" dest="$2"
    rm -rf "$dest"
    mkdir -p "$dest"
    case "$archive" in
        *.zip) unzip -q "$archive" -d "$dest" ;;
        *.tar.gz) tar -xzf "$archive" -C "$dest" ;;
        *) die "unknown archive type: $archive" ;;
    esac
}

# Upstream archives unpack into one top folder; prints that folder.
single_top_folder() {
    local folder="$1" count
    count="$(find "$folder" -mindepth 1 -maxdepth 1 -type d | wc -l)"
    [[ "$count" -eq 1 ]] || die "expected one top folder in $folder, found $count"
    find "$folder" -mindepth 1 -maxdepth 1 -type d
}

# Prints the source root of one manifest row: the vendored folder in this repo, or the unpacked upstream archive.
dependency_source_root() {
    local name="$1" url="$2" sha256="$3"
    if [[ "$url" == "$REPO_URL_PREFIX"* ]]; then
        echo "$PROJECT_DIR/${url#"$REPO_URL_PREFIX"}"
        return 0
    fi
    local archive dest="$PACKAGE_CACHE_DIR/src/$name"
    archive="$(dependency_archive "$name" "$url" "$sha256")"
    unpack_archive "$archive" "$dest"
    single_top_folder "$dest"
}

# Prints the license text named by one license_files entry, relative to the source root.
license_text() {
    local root="$1" spec="$2"
    if [[ "$spec" == "$XML_COPYRIGHT_PREFIX"* ]]; then
        local file="$root/${spec#"$XML_COPYRIGHT_PREFIX"}"
        [[ -f "$file" ]] || return 1
        sed -n '/<copyright>/,/<\/copyright>/p' "$file" | sed '1d;$d' | sed 's/^ *//'
        return 0
    fi
    [[ -f "$root/$spec" ]] || return 1
    cat "$root/$spec"
}
