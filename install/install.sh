#!/usr/bin/env bash
set -euo pipefail

# ============================
# Config
# ============================

INSTALL_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly INSTALL_DIR
REPO_DIR="$(dirname "$INSTALL_DIR")"
readonly OS_RELEASE_FILE="${LWE_OS_RELEASE:-/etc/os-release}"
readonly DEFAULT_PREFIX=/usr/local
readonly LOCAL_BIN="$HOME/.local/bin"
readonly XMAKE_INSTALLER_URL=https://xmake.io/shget.text
# Checked on distros with no install/<distro> folder. pkg-config names are the same on every distro.
readonly REQUIRED_TOOLS=(c++ pkg-config git cmake curl)
readonly REQUIRED_PKGCONFIG=(vulkan x11 xcursor xi libavformat libavcodec libavutil libswscale libswresample libva libva-drm libdrm)
readonly RELEASE_TOOLS=(curl tar sha256sum)
readonly RELEASE_ARCH=x86_64
# File names of the release's native packages (made by packaging/arch/PKGBUILD and packaging/shared/nfpm.sh).
readonly ARCH_PACKAGE_PATTERN='[^/]*-x86_64[.]pkg[.]tar[.]zst'
readonly DEBIAN_PACKAGE_PATTERN='[^/]*_amd64[.]deb'
readonly FEDORA_PACKAGE_PATTERN='[^/]*[.]x86_64[.]rpm'
# For testing: LWE_RELEASE_API points the release lookup at a fake API.
readonly RELEASE_API="${LWE_RELEASE_API:-https://api.github.com/repos/AzPepoze/linux-wallpaperengine/releases/latest}"

# ============================
# State
# ============================

PREFIX="$DEFAULT_PREFIX"
PREFIX_GIVEN=""
MODE=""
DISTRO=""
OS_ID=""
TMP_DIR=""
RELEASE_JSON=""
TARBALL_URL=""
SUMS_URL=""
NATIVE_URL=""
PACKAGE_FILE=""
ASSET_NAME=""
RELEASE_ROOT=""

# ============================
# Helpers
# ============================

announce() {
    printf '==> %s\n' "$1"
}

die() {
    printf 'error: %s\n' "$1" >&2
    exit 1
}

print_usage() {
    cat <<EOF
Usage: install/install.sh [--build] [--prefix DIR]

Installs Linux Wallpaper Engine. Run it as a normal user;
the script uses sudo when it needs root. With no mode flag it
installs the latest release:
  Arch, Debian, Ubuntu, Fedora: the release's native package
                                (pacman, apt-get or dnf)
  any other distro:             the tar.gz, copied into the prefix

  --build        build this checkout
  --prefix DIR   install the tar.gz into DIR (default: $DEFAULT_PREFIX);
                 on Arch, Debian, Ubuntu and Fedora this selects the tar.gz
  -h, --help     show this help
EOF
}

require_command() {
    command -v "$1" >/dev/null || die "Install $1, then run this again."
}

find_missing_requirements() {
    local tool module
    for tool in "${REQUIRED_TOOLS[@]}"; do
        command -v "$tool" >/dev/null || printf 'command: %s\n' "$tool"
    done
    command -v pkg-config >/dev/null || return 0
    for module in "${REQUIRED_PKGCONFIG[@]}"; do
        pkg-config --exists "$module" || printf 'pkg-config: %s\n' "$module"
    done
}

# Used when no install/<distro> folder matches: nothing to install, only check.
install_packages() {
    local missing
    missing="$(find_missing_requirements)"
    [[ -z "$missing" ]] && return 0
    printf 'Missing:\n%s\n' "$missing" >&2
    printf 'Install the packages that provide these with your package manager, then run this again.\n' >&2
    printf 'See "Other distros" in docs/install/install.md\n' >&2
    exit 1
}

# Used when no install/<distro> folder matches: falls through to the official installer.
install_xmake() {
    return 1
}

ask_yes_no() {
    local prompt="$1" answer
    if [[ ! -t 0 ]]; then
        return 1
    fi
    read -r -p "$prompt" answer
    [[ "$answer" =~ ^[Yy]$ ]]
}

read_os_release_field() {
    local field="$1"
    (
        # shellcheck source=/dev/null
        . "$OS_RELEASE_FILE"
        printf '%s' "${!field:-}"
    )
}

find_distro_for_word() {
    local word="$1" ids_file
    [[ -n "$word" ]] || return 1
    for ids_file in "$INSTALL_DIR"/*/ids; do
        if grep -qxF "$word" "$ids_file"; then
            basename "$(dirname "$ids_file")"
            return 0
        fi
    done
    return 1
}

detect_distro() {
    local like_words=() word
    OS_ID="$(read_os_release_field ID)"
    IFS=' ' read -r -a like_words <<< "$(read_os_release_field ID_LIKE)"
    for word in "$OS_ID" "${like_words[@]}"; do
        if DISTRO="$(find_distro_for_word "$word")"; then
            return 0
        fi
    done
    return 1
}

# Release mode: read every "key": "value" string for one key from RELEASE_JSON.
json_strings() {
    local key="$1"
    grep -o "\"$key\": *\"[^\"]*\"" <<< "$RELEASE_JSON" | sed 's/.*: *"\([^"]*\)"$/\1/' || true
}

# Release mode: the first download URL whose file name matches the ERE in $1.
find_asset_url() {
    json_strings browser_download_url | grep -E -- "/$1\$" | head -n 1 || true
}

# Release mode: the file name pattern of the native package for DISTRO. Fails for distros with none.
native_asset_pattern() {
    case "$DISTRO" in
        arch) printf '%s' "$ARCH_PACKAGE_PATTERN" ;;
        debian) printf '%s' "$DEBIAN_PACKAGE_PATTERN" ;;
        fedora) printf '%s' "$FEDORA_PACKAGE_PATTERN" ;;
        *) return 1 ;;
    esac
}

# Release mode: nothing is copied into a local directory until every check passed.
needs_sudo() {
    local dir="$1"
    while [[ ! -e "$dir" ]]; do
        dir="$(dirname "$dir")"
    done
    [[ ! -w "$dir" ]]
}

# Release mode: run a command that writes into $1, with sudo only when $1 is not writable.
run_for_dir() {
    local dir="$1"
    shift
    if needs_sudo "$dir"; then
        announce "Using sudo to write to $dir"
        sudo -- "$@"
    else
        "$@"
    fi
}

# ============================
# Main logic
# ============================

parse_args() {
    while (($# > 0)); do
        case "$1" in
            --build)
                MODE=build
                shift
                ;;
            --prefix)
                (($# >= 2)) || die "--prefix needs a directory"
                PREFIX="$2"
                PREFIX_GIVEN=1
                shift 2
                ;;
            -h | --help)
                print_usage
                exit 0
                ;;
            *)
                die "unknown option: $1 (see --help)"
                ;;
        esac
    done
}

require_normal_user() {
    announce "Checking user"
    if ((EUID == 0)); then
        printf 'Run as a normal user; the script uses sudo when needed.\n' >&2
        exit 1
    fi
}

select_distro() {
    if ! detect_distro; then
        DISTRO=other
        announce "Distro: $OS_ID (no install/ folder, checking libraries)"
        return 0
    fi
    announce "Distro: $OS_ID (install/$DISTRO)"
    # shellcheck source=/dev/null
    source "$INSTALL_DIR/$DISTRO/packages.sh"
}

enter_repo() {
    cd "$REPO_DIR"
}

require_checkout() {
    [[ -f "$REPO_DIR/xmake.lua" ]] || die "--build must run inside a linux-wallpaperengine checkout."
}

install_system_packages() {
    announce "Installing packages ($DISTRO)"
    install_packages
}

install_xmake_official() {
    announce "Installing xmake with the official installer"
    curl -fsSL "$XMAKE_INSTALLER_URL" | bash
    export PATH="$LOCAL_BIN:$PATH"
}

ensure_xmake() {
    announce "Checking xmake"
    if command -v xmake >/dev/null; then
        return 0
    fi
    if ! install_xmake; then
        printf 'Could not install xmake from the %s repositories.\n' "$DISTRO"
    fi
    if ! command -v xmake >/dev/null; then
        install_xmake_official
    fi
    command -v xmake >/dev/null || die "xmake is still not on PATH"
}

update_submodules() {
    announce "Fetching submodules"
    git submodule update --init
}

build_project() {
    announce "Building (release)"
    xmake f -P "$REPO_DIR" -m release -y
    xmake build -P "$REPO_DIR"
}

install_project() {
    announce "Installing to $PREFIX"
    xmake install -P "$REPO_DIR" --admin -o "$PREFIX"
}

print_run_hint() {
    printf 'Installed. Run:  linux-wallpaperengine "/path/to/wallpaper"\n'
}

print_next_steps() {
    print_run_hint
    case ":$PATH:" in
        *":$PREFIX/bin:"*) ;;
        *) printf 'Warning: %s is not on PATH. Add it to your shell profile.\n' "$PREFIX/bin" >&2 ;;
    esac
}

fetch_release_json() {
    announce "Finding the latest release"
    curl -sSL "$RELEASE_API" || die "Could not reach $RELEASE_API"
}

find_release_urls() {
    RELEASE_JSON="$(fetch_release_json)"
    TARBALL_URL="$(find_asset_url "linux-wallpaperengine-[^/]*-${RELEASE_ARCH}[.]tar[.]gz")"
    SUMS_URL="$(find_asset_url SHA256SUMS)"
    [[ -n "$TARBALL_URL" && -n "$SUMS_URL" ]] || die "No release is published yet. Run with --build inside a linux-wallpaperengine checkout to build it from source."
}

make_temp_dir() {
    TMP_DIR="$(mktemp -d)"
    trap 'rm -rf -- "$TMP_DIR"' EXIT
}

download_asset() {
    local url="$1" path
    path="$TMP_DIR/$(basename -- "$url")"
    announce "Downloading $(basename -- "$url")"
    curl -fsSL -o "$path" "$url" || die "Could not download $url"
}

# Checks the downloaded file $1 against its own SHA256SUMS line; a file with no line fails.
verify_checksums() {
    local file="$1" line
    announce "Verifying checksums"
    line="$(grep -E "^[0-9a-f]{64}  [*]?${file//./[.]}\$" "$TMP_DIR/SHA256SUMS" || true)"
    [[ -n "$line" ]] || die "SHA256SUMS has no line for $file. Nothing was installed."
    (cd "$TMP_DIR" && sha256sum -c - <<<"$line") || die "Checksum check failed. Nothing was installed."
}

extract_release() {
    ASSET_NAME="$(basename -- "$TARBALL_URL")"
    RELEASE_ROOT="$TMP_DIR/${ASSET_NAME%.tar.gz}"
    announce "Extracting $ASSET_NAME"
    tar -xzf "$TMP_DIR/$ASSET_NAME" -C "$TMP_DIR"
    [[ -d "$RELEASE_ROOT" ]] || die "Release archive has no ${ASSET_NAME%.tar.gz} folder."
}

# Release mode: copy files into $1, creating it when needed.
copy_files() {
    local dest="$1"
    shift
    run_for_dir "$dest" mkdir -p -- "$dest"
    run_for_dir "$dest" cp -f -- "$@" "$dest/"
}

install_release_files() {
    local bin_dir="$PREFIX/bin" lib_dir="$PREFIX/lib/linux-wallpaperengine"
    announce "Installing to $PREFIX"
    copy_files "$bin_dir" "$RELEASE_ROOT"/bin/*
    run_for_dir "$bin_dir" chmod 755 "$bin_dir/linux-wallpaperengine" "$bin_dir/linux-wallpaperengine-webrender"
    copy_files "$lib_dir" "$RELEASE_ROOT"/lib/linux-wallpaperengine/*
}

# Prints the "not found" lines of ldd for $1. Prints nothing for a non-dynamic file.
list_missing_libraries() {
    ldd "$1" 2>/dev/null | grep 'not found' || true
}

check_main_libraries() {
    local missing
    missing="$(list_missing_libraries "$PREFIX/bin/linux-wallpaperengine")"
    if [[ -z "$missing" ]]; then
        return 0
    fi
    printf 'Missing libraries. Install them, then run linux-wallpaperengine again:\n%s\n' "$missing" >&2
    exit 1
}

note_web_helper_libraries() {
    local bin_dir="$1" missing
    missing="$(list_missing_libraries "$bin_dir/linux-wallpaperengine-webrender")"
    if [[ -n "$missing" ]]; then
        printf 'Web wallpapers need Qt6 WebEngine. Install it to play web wallpapers.\n'
    fi
}

print_version() {
    "$1" --version
}

# Release mode: sets NATIVE_URL to the release's native package for this distro. Leaves it empty for the tar.gz.
find_native_url() {
    local pattern
    NATIVE_URL=""
    detect_distro || DISTRO=other
    pattern="$(native_asset_pattern)" || return 0
    if [[ -n "$PREFIX_GIVEN" ]]; then
        announce "--prefix was given, so the tar.gz is installed to $PREFIX"
        return 0
    fi
    NATIVE_URL="$(find_asset_url "$pattern")"
    if [[ -z "$NATIVE_URL" ]]; then
        announce "The release has no native package for $DISTRO, so the tar.gz is installed instead"
    fi
}

# Release mode: installs $PACKAGE_FILE from the temp folder with the distro's package manager.
run_package_manager() {
    local tool="$1"
    shift
    announce "Installing $PACKAGE_FILE with $tool"
    sudo -- "$tool" "$@" || die "Installing $PACKAGE_FILE with $tool failed. The output above shows why."
}

install_native_package() {
    cd "$TMP_DIR"
    case "$DISTRO" in
        arch) run_package_manager pacman -U --noconfirm "./$PACKAGE_FILE" ;;
        debian) run_package_manager apt-get install -y "./$PACKAGE_FILE" ;;
        fedora) run_package_manager dnf install -y "./$PACKAGE_FILE" ;;
    esac
}

install_native_release() {
    PACKAGE_FILE="$(basename -- "$NATIVE_URL")"
    download_asset "$NATIVE_URL"
    download_asset "$SUMS_URL"
    verify_checksums "$PACKAGE_FILE"
    install_native_package
    note_web_helper_libraries /usr/bin
    print_version linux-wallpaperengine
    print_run_hint
}

install_tarball_release() {
    download_asset "$TARBALL_URL"
    download_asset "$SUMS_URL"
    verify_checksums "$(basename -- "$TARBALL_URL")"
    extract_release
    install_release_files
    check_main_libraries
    note_web_helper_libraries "$PREFIX/bin"
    print_version "$PREFIX/bin/linux-wallpaperengine"
    print_next_steps
}

install_release() {
    announce "Checking release tools"
    local tool
    for tool in "${RELEASE_TOOLS[@]}"; do
        require_command "$tool"
    done
    find_release_urls
    make_temp_dir
    find_native_url
    if [[ -n "$NATIVE_URL" ]]; then
        install_native_release
    else
        install_tarball_release
    fi
}

install_from_checkout() {
    require_checkout
    select_distro
    enter_repo
    install_system_packages
    ensure_xmake
    update_submodules
    build_project
    install_project
    print_next_steps
}

# ============================
# Entry point
# ============================

main() {
    SECONDS=0
    parse_args "$@"
    require_normal_user
    case "$MODE" in
        "" | release) install_release ;;
        build) install_from_checkout ;;
    esac
    printf 'Total time: %ss\n' "$SECONDS"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    main "$@"
fi
