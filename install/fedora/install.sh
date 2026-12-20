# Fedora: the release's native package is a .rpm, installed with dnf.
# shellcheck shell=bash

PACKAGE_ENDING='.x86_64.rpm'

install_release_package() {
    sudo dnf install -y "$1"
}

install_build_tools() {
    sudo dnf install -y git xmake
}
