#!/usr/bin/env bash
PACKAGES=(
    xmake gcc pkgconf git cmake
    vulkan-icd-loader shader-slang
    libx11 libxcursor libxi
    ffmpeg libva libdrm
    wayland wayland-protocols libxkbcommon
    systemd libxrandr qt6-webengine
)

install_packages() {
    sudo pacman -S --needed --noconfirm "${PACKAGES[@]}"
}

install_xmake() {
    sudo pacman -S --needed --noconfirm xmake
}
