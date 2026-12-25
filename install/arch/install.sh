# Arch: the release's native package is a .pkg.tar.zst, installed with pacman.
# shellcheck shell=bash

PACKAGE_ENDING='-x86_64.pkg.tar.zst'

install_release_package() {
    sudo pacman -U --noconfirm "$1"
}

install_build_tools() {
    sudo pacman -S --needed --noconfirm git xmake
}

AUR_HELPERS=(yay paru)
AUR_PACKAGE=linux-wallpaperengine-azpepoze

find_aur_helper() {
    local helper
    for helper in "${AUR_HELPERS[@]}"; do
        if command -v "$helper" >/dev/null; then
            printf '%s' "$helper"
            return 0
        fi
    done
    return 1
}

has_terminal() {
    { : </dev/tty; } 2>/dev/null
}

# Prints the chosen number: 1 release package, 2 AUR -bin, 3 AUR -git.
ask_source() {
    local answer
    while true; do
        printf 'Arch detected. Install from:\n' >&2
        printf '  1) Release package (GitHub)\n' >&2
        printf '  2) AUR: %s-bin (latest release)\n' "$AUR_PACKAGE" >&2
        printf '  3) AUR: %s-git (newest code)\n' "$AUR_PACKAGE" >&2
        printf 'Choice [2]: ' >&2
        read -r answer </dev/tty || return 1
        case "$answer" in
            "") printf 2; return 0 ;;
            1 | 2 | 3) printf '%s' "$answer"; return 0 ;;
            *) printf 'Type 1, 2 or 3\n' >&2 ;;
        esac
    done
}

install_from_aur() {
    local helper="$1" package="$2"
    announce "Installing $package with $helper"
    run_with_terminal_input "$helper" -S "$package" || die "Installing $package failed. The output above shows why."
    print_run_hint
    note_gnome_session
}

# --prefix and --yes keep the release package.
install_for_distro() {
    local helper choice
    if [[ -n "$PREFIX_GIVEN" || -n "$ASSUME_YES" ]] || ! has_terminal || ! helper="$(find_aur_helper)"; then
        install_release
        return
    fi
    choice="$(ask_source)" || die "No choice was read."
    case "$choice" in
        1) install_release ;;
        2) install_from_aur "$helper" "$AUR_PACKAGE-bin" ;;
        3) install_from_aur "$helper" "$AUR_PACKAGE-git" ;;
    esac
}
