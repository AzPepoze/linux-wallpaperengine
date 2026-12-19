#!/usr/bin/env bash
# shellcheck disable=SC2154 # OS_ID is set by install.sh before this file is sourced
PACKAGES=(
    build-essential pkg-config git cmake curl
    libvulkan-dev libx11-dev libxcursor-dev libxi-dev
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
    libva-dev libdrm-dev
    libwayland-dev wayland-protocols libxkbcommon-dev
    libsystemd-dev libxrandr-dev qt6-webengine-dev
)

install_packages() {
    sudo apt-get update
    sudo apt-get install -y "${PACKAGES[@]}"
}

install_xmake() {
    if [[ "$OS_ID" == ubuntu ]]; then
        sudo apt-get install -y software-properties-common || return 1
        sudo add-apt-repository -y ppa:xmake-io/xmake || return 1
    fi
    sudo apt-get install -y xmake || return 1
}
