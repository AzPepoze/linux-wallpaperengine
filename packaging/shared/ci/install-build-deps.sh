#!/usr/bin/env bash
# Usage: packaging/shared/ci/install-build-deps.sh <deb|portable|rpm|arch|tests>
# Installs what a CI job needs to build, as root, in that job's container.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../lib/lib.sh"

# ============================
# Config
# ============================

readonly UBUNTU_PACKAGES=(
    build-essential pkg-config git cmake curl
    libvulkan-dev libx11-dev libxcursor-dev libxi-dev libxrandr-dev
    libva-dev libdrm-dev libwayland-dev wayland-protocols libxkbcommon-dev
    libsystemd-dev qt6-webengine-dev
    xmake clang lld nasm unzip file desktop-file-utils appstream ca-certificates
)
# The portable builds compile their own FFmpeg.
readonly DEB_EXTRA_PACKAGES=(
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev fonts-dejavu-core
)
readonly FEDORA_PACKAGES=(
    gcc-c++ git pkgconf-pkg-config cmake curl
    vulkan-loader-devel libX11-devel libXcursor-devel libXi-devel libXrandr-devel
    libva-devel libdrm-devel wayland-devel wayland-protocols-devel libxkbcommon-devel
    systemd-devel qt6-qtwebengine-devel
    libavcodec-free-devel libavformat-free-devel libavutil-free-devel libswscale-free-devel libswresample-free-devel
    cjson-devel lz4-devel
    xmake clang lld nasm unzip file desktop-file-utils appstream
)
readonly ARCH_PACKAGES=(
    base-devel xmake gcc pkgconf git cmake
    vulkan-icd-loader shader-slang libx11 libxcursor libxi libxrandr ffmpeg cjson lz4 libva libdrm
    wayland wayland-protocols libxkbcommon systemd qt6-webengine
    clang lld nasm unzip file
)

# ============================
# Helpers
# ============================

install_ubuntu() {
    apt-get update
    apt-get install -y "$@"
}

install_arch() {
    pacman -Syu --noconfirm
    pacman -S --needed --noconfirm "$@"
}

# ============================
# Entry point
# ============================

main() {
    [[ $# -eq 1 ]] || die "usage: packaging/shared/ci/install-build-deps.sh <deb|portable|rpm|arch|tests>"
    case "$1" in
        deb) install_ubuntu "${UBUNTU_PACKAGES[@]}" "${DEB_EXTRA_PACKAGES[@]}" ;;
        portable) install_ubuntu "${UBUNTU_PACKAGES[@]}" ;;
        rpm) dnf install -y "${FEDORA_PACKAGES[@]}" ;;
        arch) install_arch "${ARCH_PACKAGES[@]}" desktop-file-utils appstream ;;
        tests) install_arch "${ARCH_PACKAGES[@]}" ttf-dejavu ;;
        *) die "unknown job: $1" ;;
    esac
}

main "$@"
