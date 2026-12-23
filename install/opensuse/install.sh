# openSUSE: the releases have no native package, so the tar.gz is installed and its runtime libraries come from zypper.
# shellcheck shell=bash

PACKAGE_ENDING=""

# Runtime (non -devel) packages for the tar.gz. Not verified against the openSUSE repositories.
readonly RUNTIME_LIBS=(
    libvulkan1 libX11-6 libXcursor1 libXi6 libXrandr2
    libva2 libva-drm2 libdrm2
    libwayland-client0 libwayland-egl1 libxkbcommon0
    libsystemd0
    libQt6WebEngineWidgets6 libQt6WebEngineQuick6
)
readonly FFMPEG_RUNTIME_LIBS=(libavcodec libavformat libavutil libswscale libswresample)

# Prints the newest ffmpeg-N major version in the openSUSE repositories.
latest_ffmpeg_major() {
    local major
    major="$(zypper --non-interactive search -t package libavcodec-devel 2>/dev/null |
        grep -oE 'ffmpeg-[0-9]+-libavcodec-devel' |
        sed -E 's/^ffmpeg-([0-9]+)-.*/\1/' |
        sort -n | tail -n 1)" || true
    [[ -n "$major" ]] || die "no ffmpeg-N-libavcodec-devel package found in the openSUSE repositories"
    printf '%s' "$major"
}

install_runtime_libs() {
    local major lib
    local ffmpeg_packages=()
    major="$(latest_ffmpeg_major)"
    for lib in "${FFMPEG_RUNTIME_LIBS[@]}"; do
        ffmpeg_packages+=("ffmpeg-$major-$lib")
    done
    sudo zypper --non-interactive install "${RUNTIME_LIBS[@]}" "${ffmpeg_packages[@]}"
}

install_build_tools() {
    sudo zypper --non-interactive install git || return 1
    # openSUSE has no xmake package. When this fails, the official xmake installer runs next.
    sudo zypper --non-interactive install xmake
}
