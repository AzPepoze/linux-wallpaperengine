#!/usr/bin/env bash
set -euo pipefail

# ============================
# Config
# ============================

readonly OS_RELEASE_FILE="${LWE_OS_RELEASE:-/etc/os-release}"
readonly DEFAULT_PREFIX=/usr/local
# For testing: LWE_RAW_BASE is the raw folder that holds install/common.sh and install/<distro>/install.sh.
readonly RAW_BASE="${LWE_RAW_BASE:-https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main}"
readonly COMMON_FILE=common.sh
readonly DISTRO_SCRIPT_FILE=install.sh
readonly OTHER_DISTRO=other
readonly DOWNLOAD_RETRIES=5
# Distro name -> the os-release IDs that mean it. Matched against ID first, then ID_LIKE.
readonly -A DISTRO_IDS=(
    [arch]="arch"
    [debian]="debian ubuntu"
    [fedora]="fedora"
    [opensuse]="opensuse opensuse-tumbleweed opensuse-leap suse"
)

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
INSTALL_DIR=""

# ============================
# Helpers
# ============================

print_usage() {
    cat <<EOF
Usage: install.sh [--git] [--yes] [--prefix DIR]

Installs Linux Wallpaper Engine. Run it as a normal user;
the script uses sudo when it needs root. With no mode flag it
installs the latest release:
  Arch, Debian, Ubuntu, Fedora: the release's native package
                                (pacman, apt-get or dnf)
  any other distro:             the tar.gz, copied into the prefix
On Arch with yay or paru, it first asks: the release package,
or the -bin or -git package from the AUR.

  --git          build the latest main from source (installs git and xmake if missing)
  --yes          with --git, install missing libraries without asking
  --prefix DIR   install into DIR (default: $DEFAULT_PREFIX); with no
                 --git, this selects the tar.gz on Arch, Debian, Ubuntu and Fedora
  -h, --help     show this help
EOF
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

# Sets OS_ID and DISTRO from /etc/os-release. Fails when no distro in DISTRO_IDS matches.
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

make_temp_dir() {
    TMP_DIR="$(mktemp -d)"
    trap 'rm -rf -- "$TMP_DIR"' EXIT
}

# Prints the folder that holds this script's checkout when it runs from one. Piped runs have no file, so this fails.
find_checkout_install_dir() {
    local source_path="${BASH_SOURCE[0]:-}" dir
    [[ -n "$source_path" ]] || return 1
    dir="$(cd -- "$(dirname -- "$source_path")" && pwd)"
    [[ -f "$dir/$COMMON_FILE" ]] || return 1
    printf '%s' "$dir"
}

# Runs curl with "$@" and tries again after a timeout or a temporary server error.
curl_with_retry() {
    curl -SL --retry "$DOWNLOAD_RETRIES" "$@"
}

# Downloads install/$1 from RAW_BASE into INSTALL_DIR.
download_installer_file() {
    local relative="$1" target="$INSTALL_DIR/$1" url="$RAW_BASE/install/$1"
    mkdir -p -- "$(dirname -- "$target")"
    curl_with_retry -fs -o "$target" "$url" || {
        printf 'error: Could not download %s\n' "$url" >&2
        exit 1
    }
}

# Sets INSTALL_DIR to the checkout's install folder, or downloads common.sh and the distro's script into the temp folder.
prepare_installer_files() {
    local checkout
    if checkout="$(find_checkout_install_dir)"; then
        INSTALL_DIR="$checkout"
        return 0
    fi
    INSTALL_DIR="$TMP_DIR/install"
    download_installer_file "$COMMON_FILE"
    if [[ "$DISTRO" != "$OTHER_DISTRO" ]]; then
        download_installer_file "$DISTRO/$DISTRO_SCRIPT_FILE"
    fi
}

# Sources common.sh, then the distro's script when the distro has one.
load_installer() {
    # shellcheck source=/dev/null
    . "$INSTALL_DIR/$COMMON_FILE"
    if [[ -f "$INSTALL_DIR/$DISTRO/$DISTRO_SCRIPT_FILE" ]]; then
        # shellcheck source=/dev/null
        . "$INSTALL_DIR/$DISTRO/$DISTRO_SCRIPT_FILE"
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
                if (($# < 2)); then
                    printf 'error: --prefix needs a directory\n' >&2
                    exit 1
                fi
                PREFIX="$2"
                PREFIX_GIVEN=1
                shift 2
                ;;
            -h | --help)
                print_usage
                exit 0
                ;;
            *)
                printf 'error: unknown option: %s (see --help)\n' "$1" >&2
                exit 1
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
    detect_distro || DISTRO="$OTHER_DISTRO"
}

# ============================
# Entry point
# ============================

main() {
    SECONDS=0
    parse_args "$@"
    select_distro
    make_temp_dir
    prepare_installer_files
    load_installer
    require_normal_user
    announce "Distro: $OS_ID ($DISTRO)"
    case "$MODE" in
        "" | release) install_for_distro ;;
        git) install_from_git ;;
    esac
    printf 'Total time: %ss\n' "$SECONDS"
}

main "$@"
