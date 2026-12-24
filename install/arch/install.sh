# Arch: the release's native package is a .pkg.tar.zst, installed with pacman.
# shellcheck shell=bash

PACKAGE_ENDING='-x86_64.pkg.tar.zst'

install_release_package() {
    sudo pacman -U --noconfirm "$1"
}

install_build_tools() {
    sudo pacman -S --needed --noconfirm git xmake
}
