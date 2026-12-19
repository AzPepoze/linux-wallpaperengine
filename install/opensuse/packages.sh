#!/usr/bin/env bash
PACKAGES=(
    gcc-c++ git pkgconf-pkg-config cmake curl
    vulkan-devel
    libX11-devel libXcursor-devel libXi-devel
    libva-devel libdrm-devel
    wayland-devel wayland-protocols-devel libxkbcommon-devel
    systemd-devel libXrandr-devel
    qt6-webenginewidgets-devel qt6-webenginequick-devel
)
FFMPEG_LIBS=(libavcodec libavformat libavutil libswscale libswresample)

latest_ffmpeg_major() {
    local major
    major="$(zypper --non-interactive search -t package libavcodec-devel 2>/dev/null |
        grep -oE 'ffmpeg-[0-9]+-libavcodec-devel' |
        sed -E 's/^ffmpeg-([0-9]+)-.*/\1/' |
        sort -n | tail -n 1)" || true
    [[ -n "$major" ]] || die "no ffmpeg-N-libavcodec-devel package found in the openSUSE repositories"
    printf '%s' "$major"
}

install_packages() {
    local major lib
    local ffmpeg_packages=()
    major="$(latest_ffmpeg_major)"
    for lib in "${FFMPEG_LIBS[@]}"; do
        ffmpeg_packages+=("ffmpeg-$major-$lib-devel")
    done
    sudo zypper --non-interactive install "${PACKAGES[@]}" "${ffmpeg_packages[@]}"
    printf 'Some video wallpapers (H.264/HEVC) may not play with openSUSE FFmpeg. For full codecs add Packman: https://en.opensuse.org/Additional_package_repositories\n'
}

install_xmake() {
    sudo zypper --non-interactive install xmake || return 1
}
