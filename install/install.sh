#!/usr/bin/env bash
set -euo pipefail

# ============================
# Config
# ============================

INSTALL_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly INSTALL_DIR
REPO_DIR="$(dirname "$INSTALL_DIR")"
readonly REPO_DIR
readonly OS_RELEASE_FILE="${LWE_OS_RELEASE:-/etc/os-release}"
readonly DEFAULT_PREFIX=/usr/local
readonly LOCAL_BIN="$HOME/.local/bin"
readonly XMAKE_INSTALLER_URL=https://xmake.io/shget.text

# ============================
# State
# ============================

PREFIX="$DEFAULT_PREFIX"
DISTRO=""
OS_ID=""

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
Usage: install/install.sh [--prefix DIR]

Builds and installs Linux Wallpaper Engine. Run it as a normal user;
the script uses sudo when it needs root.

  --prefix DIR   install prefix (default: $DEFAULT_PREFIX)
  -h, --help     show this help
EOF
}

print_generic_needs() {
    cat >&2 <<'EOF'
Unsupported distro. Install these yourself, then build with xmake:
  - a C++20 compiler (GCC or Clang)
  - pkg-config, git, cmake
  - Vulkan loader and headers
  - X11, Xcursor and Xi development files
  - FFmpeg development files
  - VA-API and libdrm development files
  - xmake
See docs/install.md
EOF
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

# ============================
# Main logic
# ============================

parse_args() {
    while (($# > 0)); do
        case "$1" in
            --prefix)
                (($# >= 2)) || die "--prefix needs a directory"
                PREFIX="$2"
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
        print_generic_needs
        exit 1
    fi
    announce "Distro: $OS_ID (install/$DISTRO)"
    # shellcheck source=/dev/null
    source "$INSTALL_DIR/$DISTRO/packages.sh"
}

enter_repo() {
    cd "$REPO_DIR"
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
        printf 'xmake is not in the %s repositories.\n' "$DISTRO"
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
    xmake -P "$REPO_DIR" f -m release -y
    xmake -P "$REPO_DIR"
}

install_project() {
    announce "Installing to $PREFIX"
    sudo "$(command -v xmake)" -P "$REPO_DIR" install --root -o "$PREFIX"
}

print_next_steps() {
    printf 'Installed. Run:  linux-wallpaperengine "/path/to/wallpaper"\n'
    case ":$PATH:" in
        *":$PREFIX/bin:"*) ;;
        *) printf 'Warning: %s is not on PATH. Add it to your shell profile.\n' "$PREFIX/bin" >&2 ;;
    esac
}

# ============================
# Entry point
# ============================

main() {
    SECONDS=0
    parse_args "$@"
    require_normal_user
    select_distro
    enter_repo
    install_system_packages
    ensure_xmake
    update_submodules
    build_project
    install_project
    print_next_steps
    printf 'Total time: %ss\n' "$SECONDS"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    main "$@"
fi
