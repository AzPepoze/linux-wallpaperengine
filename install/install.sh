#!/usr/bin/env bash
set -euo pipefail

# ============================
# Config
# ============================

readonly OS_RELEASE_FILE="${LWE_OS_RELEASE:-/etc/os-release}"
readonly DEFAULT_PREFIX=/usr/local
readonly LOCAL_BIN="$HOME/.local/bin"
readonly XMAKE_INSTALLER_URL=https://xmake.io/shget.text
# Distro name -> the os-release IDs that mean it. Matched against ID first, then ID_LIKE.
readonly -A DISTRO_IDS=(
    [arch]="arch"
    [debian]="debian ubuntu"
    [fedora]="fedora"
    [opensuse]="opensuse opensuse-tumbleweed opensuse-leap suse"
)
readonly RELEASE_TOOLS=(curl tar sha256sum)
readonly RELEASE_ARCH=x86_64
# File names of the release's native packages (made by packaging/arch/PKGBUILD and packaging/shared/nfpm.sh).
readonly ARCH_PACKAGE_PATTERN='[^/]*-x86_64[.]pkg[.]tar[.]zst'
readonly DEBIAN_PACKAGE_PATTERN='[^/]*_amd64[.]deb'
readonly FEDORA_PACKAGE_PATTERN='[^/]*[.]x86_64[.]rpm'
# For testing: LWE_RELEASE_API points the release lookup at a fake API.
readonly RELEASE_API="${LWE_RELEASE_API:-https://api.github.com/repos/AzPepoze/linux-wallpaperengine/releases/latest}"
# For testing: LWE_GIT_URL and LWE_GIT_REF point the --git clone at another repo or branch.
readonly GIT_REPO_URL="${LWE_GIT_URL:-https://github.com/AzPepoze/linux-wallpaperengine.git}"
readonly GIT_REF="${LWE_GIT_REF:-main}"

# ============================
# State
# ============================

PREFIX="$DEFAULT_PREFIX"
PREFIX_GIVEN=""
MODE=""
ASSUME_YES=""
DISTRO=""
OS_ID=""
TMP_DIR=""
CLONE_DIR=""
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
Usage: install.sh [--git] [--yes] [--prefix DIR]

Installs Linux Wallpaper Engine. Run it as a normal user;
the script uses sudo when it needs root. With no mode flag it
installs the latest release:
  Arch, Debian, Ubuntu, Fedora: the release's native package
                                (pacman, apt-get or dnf)
  any other distro:             the tar.gz, copied into the prefix

  --git          build the latest main from source (installs git and xmake if missing)
  --yes          with --git, install missing libraries without asking
  --prefix DIR   install into DIR (default: $DEFAULT_PREFIX); with no
                 --git, this selects the tar.gz on Arch, Debian, Ubuntu and Fedora
  -h, --help     show this help
EOF
}

require_command() {
    command -v "$1" >/dev/null || die "Install $1, then run this again."
}

# Runs "$@" with the terminal as stdin when the script arrived on a pipe (curl | bash), so prompts reach the user.
run_with_terminal_input() {
    if [[ ! -t 0 && -r /dev/tty ]]; then
        "$@" </dev/tty
    else
        "$@"
    fi
}

read_os_release_field() {
    local field="$1"
    (
        # shellcheck source=/dev/null
        . "$OS_RELEASE_FILE"
        printf '%s' "${!field:-}"
    )
}

# Prints the distro name whose ID list contains the word $1.
find_distro_for_word() {
    local word="$1" distro
    [[ -n "$word" ]] || return 1
    for distro in "${!DISTRO_IDS[@]}"; do
        if [[ " ${DISTRO_IDS[$distro]} " == *" $word "* ]]; then
            printf '%s' "$distro"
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
            --git)
                MODE=git
                shift
                ;;
            -y | --yes)
                ASSUME_YES=1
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
    detect_distro || DISTRO=other
    announce "Distro: $OS_ID ($DISTRO)"
}

enter_clone() {
    cd "$CLONE_DIR"
}

install_debian_git_and_xmake() {
    sudo apt-get update || return 1
    sudo apt-get install -y git || return 1
    if [[ "$OS_ID" == ubuntu ]]; then
        sudo apt-get install -y software-properties-common || return 1
        sudo add-apt-repository -y ppa:xmake-io/xmake || return 1
    fi
    sudo apt-get install -y xmake
}

# Installs git and xmake with the package manager of DISTRO. Fails for distros with no list here.
install_git_and_xmake_packages() {
    case "$DISTRO" in
        arch) sudo pacman -S --needed --noconfirm git xmake ;;
        debian) install_debian_git_and_xmake ;;
        fedora) sudo dnf install -y git xmake ;;
        opensuse) sudo zypper --non-interactive install git xmake ;;
        *) return 1 ;;
    esac
}

install_xmake_official() {
    announce "Installing xmake with the official installer"
    curl -fsSL "$XMAKE_INSTALLER_URL" | bash
    export PATH="$LOCAL_BIN:$PATH"
}

ensure_git_and_xmake() {
    announce "Checking git and xmake"
    if ! command -v git >/dev/null || ! command -v xmake >/dev/null; then
        install_git_and_xmake_packages || printf 'Could not install git and xmake with the %s package manager.\n' "$DISTRO" >&2
    fi
    command -v git >/dev/null || die "git is not installed. Install git, then run this again."
    if ! command -v xmake >/dev/null; then
        install_xmake_official
    fi
    command -v xmake >/dev/null || die "xmake is still not on PATH"
}

clone_repo() {
    CLONE_DIR="$TMP_DIR/linux-wallpaperengine"
    announce "Cloning $GIT_REPO_URL ($GIT_REF)"
    git clone --depth 1 --branch "$GIT_REF" --recurse-submodules --shallow-submodules "$GIT_REPO_URL" "$CLONE_DIR" || die "Could not clone $GIT_REPO_URL"
}

install_deps() {
    local deps_args=()
    if [[ -n "$ASSUME_YES" ]]; then
        deps_args+=(--yes)
    fi
    announce "Checking libraries"
    run_with_terminal_input xmake deps -P "$CLONE_DIR" "${deps_args[@]}" || die "Missing libraries were not installed. See the list above."
}

build_project() {
    announce "Building (release)"
    run_with_terminal_input xmake f -P "$CLONE_DIR" -m release -y
    xmake build -P "$CLONE_DIR"
}

install_project() {
    announce "Installing to $PREFIX"
    xmake install -P "$CLONE_DIR" --admin -o "$PREFIX"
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
    [[ -n "$TARBALL_URL" && -n "$SUMS_URL" ]] || die "No release is published yet. Run with --git to build it from source."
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

install_from_git() {
    select_distro
    ensure_git_and_xmake
    make_temp_dir
    clone_repo
    enter_clone
    install_deps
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
        git) install_from_git ;;
    esac
    printf 'Total time: %ss\n' "$SECONDS"
}

main "$@"
