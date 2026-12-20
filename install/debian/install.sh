# Debian and Ubuntu: the release's native package is a .deb, installed with apt-get.
# shellcheck shell=bash

PACKAGE_ENDING='_amd64.deb'

install_release_package() {
    sudo apt-get update || return 1
    sudo apt-get install -y "$1"
}

install_build_tools() {
    sudo apt-get update || return 1
    sudo apt-get install -y git || return 1
    if [[ "$OS_ID" == ubuntu ]]; then
        sudo apt-get install -y software-properties-common || return 1
        sudo add-apt-repository -y ppa:xmake-io/xmake || return 1
    fi
    sudo apt-get install -y xmake
}
