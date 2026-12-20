#!/usr/bin/env bash
# Usage: packaging/shared/lib/stage.sh <stagedir>
# Installs the built targets of the current xmake configuration into <stagedir>/usr, then adds the desktop
# entry, icon, AppStream metadata and license files. Configure first (e.g. `xmake f -m release --portable=y -y`).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

readonly INSTALL_TARGETS=(linux-wallpaperengine linux-wallpaperengine-webrender wayland x11 mpris)

# Prints the INSTALL_TARGETS that the current configuration defines (web, layer_shell and mpris can be off).
configured_targets() {
    local defined
    defined="$(xmake show -P "$PROJECT_DIR" -l targets --json | tr -d '[]"' | tr ',' '\n')"
    local name
    for name in "${INSTALL_TARGETS[@]}"; do
        if grep -qxF "$name" <<<"$defined"; then
            echo "$name"
        fi
    done
}

install_binaries() {
    local stage="$1"
    local -a targets
    mapfile -t targets < <(configured_targets)
    [[ ${#targets[@]} -gt 0 ]] || die "none of the install targets exist in this configuration"
    log "installing targets: ${targets[*]}"
    # xmake install takes one target per call.
    local target
    for target in "${targets[@]}"; do
        timed xmake install -P "$PROJECT_DIR" -o "$stage/usr" "$target"
    done
}

install_desktop_files() {
    local stage="$1"
    install -Dm644 "$ASSETS_DIR/$APP_ID.desktop" "$stage/usr/share/applications/$APP_ID.desktop"
    install -Dm644 "$ASSETS_DIR/$APP_ID.png" "$stage/usr/share/icons/hicolor/512x512/apps/$APP_ID.png"
    install -Dm644 "$ASSETS_DIR/$APP_ID.metainfo.xml" "$stage/usr/share/metainfo/$APP_ID.metainfo.xml"
    install -Dm644 "$PROJECT_DIR/LICENSE" "$stage/usr/share/licenses/$PACKAGE_NAME/LICENSE"
    rm -rf "$stage/usr/share/licenses/$PACKAGE_NAME/THIRD_PARTY_NOTICES"
    cp -r --no-preserve=mode,ownership "$NOTICES_DIR" "$stage/usr/share/licenses/$PACKAGE_NAME/"
}

main() {
    [[ $# -eq 1 ]] || die "usage: packaging/shared/lib/stage.sh <stagedir>"
    local stage
    mkdir -p "$1"
    stage="$(cd "$1" && pwd)"
    [[ -f "$NOTICES_DIR/README.md" ]] || die "missing THIRD_PARTY_NOTICES/ (run packaging/shared/licenses/collect-licenses.sh $NOTICES_DIR first)"
    install_binaries "$stage"
    install_desktop_files "$stage"
    log "staged $stage/usr"
}

main "$@"
