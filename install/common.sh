# Shared installer code. install.sh sources this first, then the distro's install.sh when the distro has one.
# shellcheck shell=bash

# ============================
# Config
# ============================

readonly LOCAL_BIN="$HOME/.local/bin"
readonly XMAKE_INSTALLER_URL=https://xmake.io/shget.text
readonly RELEASE_TOOLS=(curl tar sha256sum)
readonly RELEASE_ARCH=x86_64
readonly TARBALL_ENDING="-${RELEASE_ARCH}.tar.gz"
readonly RELEASE_STEPS=4
readonly GIT_STEPS=5
readonly BAR_WIDTH=20
readonly GNOME_DESKTOP_TOKENS=(GNOME Ubuntu)
readonly MSG_GNOME_NOTE="GNOME detected: the first run installs the GNOME Shell extension. When it says so, log out and log back in."
readonly MSG_NO_RELEASE="No release is published yet. Run with --git to build it from source."
# For testing: LWE_RELEASE_API points the release lookup at a fake API.
readonly RELEASE_API="${LWE_RELEASE_API:-https://api.github.com/repos/AzPepoze/linux-wallpaperengine/releases/latest}"
# For testing: LWE_GIT_URL and LWE_GIT_REF point the --git clone at another repo or branch.
readonly GIT_REPO_URL="${LWE_GIT_URL:-https://github.com/AzPepoze/linux-wallpaperengine.git}"
readonly GIT_REF="${LWE_GIT_REF:-main}"
# Each distro's install.sh sets this to the file ending of its native package. Empty means the tar.gz.
PACKAGE_ENDING=""

# ============================
# State
# ============================

NATIVE_URL=""
PACKAGE_FILE=""
RELEASE_JSON=""
TARBALL_URL=""
ASSET_NAME=""
RELEASE_ROOT=""
CLONE_DIR=""
STEP_TOTAL=0
STEP_NOW=0

# ============================
# Helpers
# ============================

announce() {
    printf '==> %s\n' "$1"
}

format_elapsed() {
    printf '%d:%02d' "$(($1 / 60))" "$(($1 % 60))"
}

# Prints the bar for $1 finished steps of STEP_TOTAL, for example [########------------].
progress_bar() {
    local filled=$(($1 * BAR_WIDTH / STEP_TOTAL)) full empty
    printf -v full '%*s' "$filled" ''
    printf -v empty '%*s' "$((BAR_WIDTH - filled))" ''
    printf '[%s%s]' "${full// /#}" "${empty// /-}"
}

# Starts the next step: a progress bar in a terminal, a plain heading in a log file.
start_step() {
    STEP_NOW=$((STEP_NOW + 1))
    if [[ -t 1 ]]; then
        printf '\n%s step %d of %d, %s  %s\n' "$(progress_bar "$((STEP_NOW - 1))")" "$STEP_NOW" "$STEP_TOTAL" "$(format_elapsed "$SECONDS")" "$1"
    else
        announce "Step $STEP_NOW of $STEP_TOTAL: $1"
    fi
}

finish_steps() {
    if [[ -t 1 ]]; then
        printf '\n%s done in %s\n' "$(progress_bar "$STEP_TOTAL")" "$(format_elapsed "$SECONDS")"
    fi
}

die() {
    printf 'error: %s\n' "$1" >&2
    exit 1
}

require_command() {
    command -v "$1" >/dev/null || die "Install $1, then run this again."
}

# Runs "$@" with the terminal as stdin when the script arrived on a pipe (curl | bash), so prompts reach the user.
run_with_terminal_input() {
    if [[ ! -t 0 ]] && { : </dev/tty; } 2>/dev/null; then
        "$@" </dev/tty
    else
        "$@"
    fi
}

# True when the session is GNOME: XDG_CURRENT_DESKTOP lists a GNOME token, or GNOME_DESKTOP_SESSION_ID is set.
is_gnome_session() {
    local desktops=() desktop wanted
    IFS=: read -r -a desktops <<< "${XDG_CURRENT_DESKTOP:-}"
    for desktop in "${desktops[@]}"; do
        for wanted in "${GNOME_DESKTOP_TOKENS[@]}"; do
            if [[ "$desktop" == "$wanted" ]]; then
                return 0
            fi
        done
    done
    [[ -n "${GNOME_DESKTOP_SESSION_ID+x}" ]]
}

note_gnome_session() {
    if is_gnome_session; then
        printf '%s\n' "$MSG_GNOME_NOTE"
    fi
}

# Release mode: read every "key": "value" string for one key from RELEASE_JSON.
json_strings() {
    local key="$1"
    grep -o "\"$key\": *\"[^\"]*\"" <<< "$RELEASE_JSON" | sed 's/.*: *"\([^"]*\)"$/\1/' || true
}

# Release mode: the download URL of the first release asset whose file name ends with $1.
find_asset_url() {
    local escaped="${1//./[.]}"
    json_strings browser_download_url | grep -E -- "/[^/]*${escaped}\$" | head -n 1 || true
}

# Release mode: nothing is copied into a local directory until every check passed.
needs_sudo() {
    local dir="$1"
    while [[ ! -e "$dir" ]]; do
        dir="$(dirname "$dir")"
    done
    [[ ! -w "$dir" ]]
}

# Release mode: run a command that writes into $1, with sudo only when $1 is not writable.
run_for_dir() {
    local dir="$1"
    shift
    if needs_sudo "$dir"; then
        announce "Using sudo to write to $dir"
        sudo -- "$@"
    else
        "$@"
    fi
}

# Copies files into $1, creating it when needed.
copy_files() {
    local dest="$1"
    shift
    run_for_dir "$dest" mkdir -p -- "$dest"
    run_for_dir "$dest" cp -f -- "$@" "$dest/"
}

# Prints the "not found" lines of ldd for $1. Prints nothing for a non-dynamic file.
list_missing_libraries() {
    ldd "$1" 2>/dev/null | grep 'not found' || true
}

print_version() {
    "$1" --version
}

print_run_hint() {
    printf 'Installed. Run:  linux-wallpaperengine "/path/to/wallpaper"\n'
}

print_next_steps() {
    print_run_hint
    case ":$PATH:" in
        *":$PREFIX/bin:"*) ;;
        *) printf 'Warning: %s is not on PATH. Add it to your shell profile.\n' "$PREFIX/bin" >&2 ;;
    esac
}

# Distros with a package list override this in their install.sh. Here nothing is installed, so git must already exist.
install_build_tools() {
    :
}

# Distros whose tar.gz needs runtime libraries override this in their install.sh.
install_runtime_libs() {
    :
}

# ============================
# Release mode
# ============================

fetch_release_json() {
    local path="$TMP_DIR/release.json"
    curl_with_retry -s -o "$path" "$RELEASE_API" || die "Could not reach $RELEASE_API"
    cat -- "$path"
}

find_release_urls() {
    start_step "Finding the latest release"
    RELEASE_JSON="$(fetch_release_json)"
    TARBALL_URL="$(find_asset_url "$TARBALL_ENDING")"
    [[ -n "$TARBALL_URL" ]] || die "$MSG_NO_RELEASE"
}

# Sets NATIVE_URL to the release's native package for this distro. Leaves it empty for the tar.gz.
find_native_url() {
    NATIVE_URL=""
    if [[ -z "$PACKAGE_ENDING" ]]; then
        return 0
    fi
    if [[ -n "$PREFIX_GIVEN" ]]; then
        announce "--prefix was given, so the tar.gz is installed to $PREFIX"
        return 0
    fi
    NATIVE_URL="$(find_asset_url "$PACKAGE_ENDING")"
    if [[ -z "$NATIVE_URL" ]]; then
        announce "The release has no native package for $DISTRO, so the tar.gz is installed instead"
    fi
}

download_asset() {
    local url="$1" path
    path="$TMP_DIR/$(basename -- "$url")"
    announce "Downloading $(basename -- "$url")"
    local progress=--silent
    if [[ -t 2 ]]; then
        progress=--progress-bar
    fi
    curl_with_retry -f "$progress" -o "$path" "$url" || die "Could not download $url"
}

# Prints the sha256 GitHub lists for the release asset at URL $1. Prints nothing when it lists none.
release_asset_sha256() {
    local url="$1" field digest=""
    while IFS= read -r field; do
        case "$field" in
            '"digest"'*) digest="$(sed -n 's/.*"sha256:\([0-9a-f]\{64\}\)"$/\1/p' <<< "$field")" ;;
            *"\"$url\"")
                printf '%s\n' "$digest"
                return 0
                ;;
            # Another asset's URL: its digest must not carry over to the next one.
            *) digest="" ;;
        esac
    done < <(grep -oE '"(digest|browser_download_url)": *("[^"]*"|null)' <<< "$RELEASE_JSON")
}

# Checks the file downloaded from URL $1 against GitHub's sha256; a file with none fails.
verify_checksum() {
    local url="$1" file sha256
    file="$(basename -- "$url")"
    start_step "Verifying checksums"
    sha256="$(release_asset_sha256 "$url")"
    [[ -n "$sha256" ]] || die "GitHub lists no checksum for $file. Nothing was installed."
    (cd "$TMP_DIR" && sha256sum -c - <<<"$sha256  $file") || die "Checksum check failed. Nothing was installed."
}

extract_release() {
    ASSET_NAME="$(basename -- "$TARBALL_URL")"
    RELEASE_ROOT="$TMP_DIR/${ASSET_NAME%.tar.gz}"
    announce "Extracting $ASSET_NAME"
    tar -xzf "$TMP_DIR/$ASSET_NAME" -C "$TMP_DIR"
    [[ -d "$RELEASE_ROOT" ]] || die "Release archive has no ${ASSET_NAME%.tar.gz} folder."
}

install_release_files() {
    local bin_dir="$PREFIX/bin" lib_dir="$PREFIX/lib/linux-wallpaperengine"
    run_for_dir "$bin_dir" install -d -- "$bin_dir"
    run_for_dir "$bin_dir" install -m 755 -t "$bin_dir" -- "$RELEASE_ROOT"/bin/*
    copy_files "$lib_dir" "$RELEASE_ROOT"/lib/linux-wallpaperengine/*
    copy_files "$PREFIX/share/linux-wallpaperengine/compositors/gnome/lwe-gnome@azpepoze" \
        "$RELEASE_ROOT"/share/linux-wallpaperengine/compositors/gnome/lwe-gnome@azpepoze/*
}

check_main_libraries() {
    local missing
    missing="$(list_missing_libraries "$PREFIX/bin/linux-wallpaperengine")"
    if [[ -z "$missing" ]]; then
        return 0
    fi
    printf 'Missing libraries. Install them, then run linux-wallpaperengine again:\n%s\n' "$missing" >&2
    exit 1
}

note_web_helper_libraries() {
    local bin_dir="$1" missing
    missing="$(list_missing_libraries "$bin_dir/linux-wallpaperengine-webrender")"
    if [[ -n "$missing" ]]; then
        printf 'Web wallpapers need Qt6 WebEngine. Install it to play web wallpapers.\n'
    fi
}

# Installs $PACKAGE_FILE (a file in TMP_DIR) with the distro's package manager.
install_native_release() {
    PACKAGE_FILE="$(basename -- "$NATIVE_URL")"
    start_step "Downloading the release"
    download_asset "$NATIVE_URL"
    verify_checksum "$NATIVE_URL"
    start_step "Installing $PACKAGE_FILE"
    cd "$TMP_DIR"
    install_release_package "./$PACKAGE_FILE" || die "Installing $PACKAGE_FILE failed. The output above shows why."
    note_web_helper_libraries /usr/bin
    finish_steps
    print_version linux-wallpaperengine
    print_run_hint
    note_gnome_session
}

install_tarball_release() {
    start_step "Downloading the release"
    download_asset "$TARBALL_URL"
    verify_checksum "$TARBALL_URL"
    start_step "Installing to $PREFIX"
    extract_release
    install_runtime_libs
    install_release_files
    check_main_libraries
    note_web_helper_libraries "$PREFIX/bin"
    finish_steps
    print_version "$PREFIX/bin/linux-wallpaperengine"
    print_next_steps
    note_gnome_session
}

# A distro script replaces this to offer more sources.
install_for_distro() {
    install_release
}

install_release() {
    STEP_TOTAL="$RELEASE_STEPS"
    announce "Checking release tools"
    local tool
    for tool in "${RELEASE_TOOLS[@]}"; do
        require_command "$tool"
    done
    find_release_urls
    find_native_url
    if [[ -n "$NATIVE_URL" ]]; then
        install_native_release
    else
        install_tarball_release
    fi
}

# ============================
# Git mode
# ============================

install_xmake_official() {
    announce "Installing xmake with the official installer"
    local script="$TMP_DIR/xmake-installer.sh"
    curl_with_retry -fs -o "$script" "$XMAKE_INSTALLER_URL" || die "Could not download $XMAKE_INSTALLER_URL"
    # Read from stdin, so xmake's installer can't consume the rest of a piped install.sh.
    bash < "$script"
    export PATH="$LOCAL_BIN:$PATH"
}

ensure_git_and_xmake() {
    start_step "Checking git and xmake"
    if ! command -v git >/dev/null || ! command -v xmake >/dev/null; then
        install_build_tools || printf 'Could not install git and xmake with the %s package manager.\n' "$DISTRO" >&2
    fi
    command -v git >/dev/null || die "git is not installed. Install git, then run this again."
    if ! command -v xmake >/dev/null; then
        install_xmake_official
    fi
    command -v xmake >/dev/null || die "xmake is still not on PATH"
}

clone_repo() {
    CLONE_DIR="$TMP_DIR/linux-wallpaperengine"
    start_step "Cloning $GIT_REPO_URL ($GIT_REF)"
    git clone --depth 1 --branch "$GIT_REF" --recurse-submodules --shallow-submodules "$GIT_REPO_URL" "$CLONE_DIR" || die "Could not clone $GIT_REPO_URL"
}

install_deps() {
    local deps_args=()
    if [[ -n "$ASSUME_YES" ]]; then
        deps_args+=(--yes)
    fi
    start_step "Checking libraries"
    run_with_terminal_input xmake deps -P "$CLONE_DIR" "${deps_args[@]}" || die "Missing libraries were not installed. See the list above."
}

build_project() {
    start_step "Building (release)"
    run_with_terminal_input xmake f -P "$CLONE_DIR" -m release -y
    xmake build -P "$CLONE_DIR"
}

install_project() {
    start_step "Installing to $PREFIX"
    # xmake install --admin forgets the build mode and finds no program, so only the copy uses sudo.
    RELEASE_ROOT="$TMP_DIR/stage"
    xmake install -P "$CLONE_DIR" -o "$RELEASE_ROOT"
    install_release_files
}

install_from_git() {
    STEP_TOTAL="$GIT_STEPS"
    ensure_git_and_xmake
    clone_repo
    install_deps
    build_project
    install_project
    finish_steps
    print_next_steps
    note_gnome_session
}
