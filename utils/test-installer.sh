#!/usr/bin/env bash
# Runs install/install.sh --git on one distro in a clean Docker container, then starts the installed program with --version.
# Usage: utils/test-installer.sh <image>
#   <image>        Docker image to test, for example ubuntu:26.04 or archlinux:latest
#   LWE_RAW_BASE   Raw folder that holds install/common.sh and install/<distro>/install.sh, for example https://raw.githubusercontent.com/<owner>/<repo>/<sha>
#   LWE_GIT_REF    Branch or commit that install.sh --git clones
# On the host this starts a container that runs this same file. Inside the container it does the test.
set -euo pipefail

# ============================
# Config
# ============================

readonly SCRIPT_PATH="$(realpath "$0")"
readonly CONTAINER_SCRIPT=/test-installer.sh
readonly TEST_USER=tester
readonly DOWNLOAD_RETRIES=5
readonly TEST_HOME="/home/$TEST_USER"

# ============================
# Helpers
# ============================

die() {
    echo "error: $*" >&2
    exit 1
}

log() {
    echo "==> $*" >&2
}

require_env() {
    [[ -n "${LWE_RAW_BASE:-}" ]] || die "LWE_RAW_BASE is not set, for example https://raw.githubusercontent.com/<owner>/<repo>/<sha>"
    [[ -n "${LWE_GIT_REF:-}" ]] || die "LWE_GIT_REF is not set, for example main"
}

# ============================
# Host
# ============================

# Starts this file in a new container for <image>. LWE_RAW_BASE and LWE_GIT_REF are passed in from the environment.
run_in_docker() {
    local image="$1"
    docker run --rm \
        -e LWE_TEST_INSIDE_CONTAINER=1 \
        -e LWE_RAW_BASE \
        -e LWE_GIT_REF \
        -v "$SCRIPT_PATH:$CONTAINER_SCRIPT:ro" \
        "$image" bash "$CONTAINER_SCRIPT"
}

test_on_host() {
    [[ $# -eq 1 ]] || die "usage: utils/test-installer.sh <image>"
    require_env
    run_in_docker "$1"
}

# ============================
# Container
# ============================

install_packages() {
    if command -v pacman; then
        pacman -Syu --noconfirm --needed sudo curl
    elif command -v dnf; then
        dnf install -y sudo curl util-linux
    elif command -v zypper; then
        # The image ships busybox-gawk, which conflicts with the build tools. Real systems have gawk.
        zypper --non-interactive install --force-resolution sudo curl shadow tar gzip gawk
    else
        apt-get update
        apt-get install -y sudo curl ca-certificates
    fi
}

# The installer must run as a normal user that can use sudo.
prepare_user() {
    install_packages
    useradd -m "$TEST_USER"
    echo "$TEST_USER ALL=(ALL) NOPASSWD: ALL" > "/etc/sudoers.d/$TEST_USER"
}

run_installer() {
    cd "$TEST_HOME"
    curl -fsSL --retry "$DOWNLOAD_RETRIES" "$LWE_RAW_BASE/install/install.sh" |
        sudo -u "$TEST_USER" -H LWE_RAW_BASE="$LWE_RAW_BASE" LWE_GIT_REF="$LWE_GIT_REF" bash -s -- --git --yes
}

check_libraries() {
    local program="$1"
    if ldd "$program" | grep 'not found'; then
        die "$program misses libraries"
    fi
}

check_program() {
    cd "$TEST_HOME"
    local program
    program="$(command -v linux-wallpaperengine)"
    check_libraries "$program"
    sudo -u "$TEST_USER" -H "$program" --version
}

test_in_container() {
    prepare_user
    run_installer
    check_program
}

# ============================
# Entry point
# ============================

main() {
    local start="$SECONDS"
    if [[ "${LWE_TEST_INSIDE_CONTAINER:-}" == 1 ]]; then
        test_in_container
    else
        test_on_host "$@"
    fi
    log "wall time $((SECONDS - start))s"
}

main "$@"
