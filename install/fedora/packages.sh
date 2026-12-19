#!/usr/bin/env bash
PACKAGES=(
    gcc-c++ git pkgconf-pkg-config cmake curl
    vulkan-loader-devel
    libX11-devel libXcursor-devel libXi-devel
    libva-devel libdrm-devel
    wayland-devel wayland-protocols-devel libxkbcommon-devel
    systemd-devel libXrandr-devel qt6-qtwebengine-devel
)

rpm_fusion_enabled() {
    local repos
    repos="$(dnf repolist --enabled)"
    grep -q '^rpmfusion-free[[:space:]]' <<< "$repos" && grep -q '^rpmfusion-nonfree[[:space:]]' <<< "$repos"
}

enable_rpm_fusion() {
    sudo dnf install -y \
        "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm" \
        "https://mirrors.rpmfusion.org/nonfree/fedora/rpmfusion-nonfree-release-$(rpm -E %fedora).noarch.rpm"
}

install_packages() {
    local ffmpeg_package=ffmpeg-free-devel
    if rpm_fusion_enabled; then
        ffmpeg_package=ffmpeg-devel
    elif ask_yes_no 'Enable RPM Fusion for full video support (H.264/HEVC)? [y/N] '; then
        enable_rpm_fusion
        ffmpeg_package=ffmpeg-devel
    else
        printf 'Some video wallpapers (H.264/HEVC) may not play without RPM Fusion.\n'
    fi
    sudo dnf install -y "${PACKAGES[@]}" "$ffmpeg_package"
}

install_xmake() {
    sudo dnf install -y xmake || return 1
}
