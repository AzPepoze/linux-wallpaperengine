# Development

Back to the [README](../../README.md).

## 1. Get the source

The Wayland protocol files come from the `third_party/wlr-protocols` submodule. Without it, the Wayland feature is not built.

```bash
git clone --recurse-submodules https://github.com/AzPepoze/linux-wallpaperengine.git
cd linux-wallpaperengine
```

If you already cloned without `--recurse-submodules`, run:

```bash
git submodule update --init
```

## 2. Build

Debug build (developer tools on):

```bash
xmake f -m debug
xmake
```

Release build:

```bash
xmake f -m release
xmake
```

Build outputs go to `bin/<mode>/`. The optional feature files (`libwayland.so`, `libx11.so`, `libmpris.so`) are built next to the binary. See [Build](build.md) for the two modes.

## 3. Run

Run the built program directly:

```bash
./bin/debug/linux-wallpaperengine "/path/to/wallpaper"
```

A video file works the same way:

```bash
./bin/debug/linux-wallpaperengine "/path/to/video.mp4"
```

Shortcut: this builds if needed, then runs the program from the project folder:

```bash
xmake run linux-wallpaperengine "/path/to/wallpaper"
```

## 4. Check and test

Unit tests:

```bash
xmake test
```

Static analysis (cppcheck):

```bash
xmake check
```

Format the source:

```bash
xmake format
```

Debug effect sandbox:

```bash
xmake sandbox
```

Clean build outputs:

```bash
xmake clean
```

## Extracting packages and picking a GPU

Extract a package:

```bash
./bin/debug/linux-wallpaperengine --extract-only "/path/to/scene.pkg"
```

List GPUs:

```bash
./bin/debug/linux-wallpaperengine --list-gpus
```

Pick a GPU by index or name:

```bash
./bin/debug/linux-wallpaperengine --gpu <index-or-name> "/path/to/wallpaper"
```

## Release and debug builds

- **Release:** reads `scene.pkg` in place from a memory map. Nothing is extracted.
- **Debug:** extracts to `extracted/<wallpaper-id>/` and keeps the `project.json` next to it.
- Compiled shaders are cached in `$XDG_CACHE_HOME/linux-wallpaperengine/` (default `~/.cache/linux-wallpaperengine/`).

## Render diagnostics (debug builds)

To save a diagnostics folder for each shot, use a debug build with `--capture-dump`. See [Capture](../usage/capture.md#diagnostics-bundle-debug-builds).

```bash
./bin/debug/linux-wallpaperengine /path/to/wallpaper --capture 1 --capture-dump
```

All debug-only options are listed in [Options](../usage/options.md#debug-builds-only).

## Add a distro to the install script

`install/install.sh` holds no distro names. It reads one folder per distro under `install/`. To add a distro, add a folder:

```
install/<distro>/
├── ids           names that pick this folder, one per line
└── packages.sh   package list and install commands
```

- `ids`: the script matches `ID` from `/etc/os-release` first, then each word of `ID_LIKE`, against these lines. For example `install/opensuse/ids` holds `opensuse`, `opensuse-tumbleweed`, `opensuse-leap` and `suse`.
- `packages.sh`: sourced by `install.sh`. It only defines these, and runs nothing by itself:

| Name | What it is |
| --- | --- |
| `PACKAGES` | Array of the build and library packages for this distro |
| `install_packages` | Function that installs `PACKAGES` with `sudo` and no prompts |
| `install_xmake` | Function that installs xmake from the distro. Returns non-zero if it can't, and the script then uses the official installer |

`install.sh` also gives `packages.sh` the `ask_yes_no` helper and the `OS_ID` variable (the `ID` from `/etc/os-release`).

Test the detection with a fake os-release file. `LWE_OS_RELEASE` points the script at it:

```bash
printf 'ID=mydistro\n' > /tmp/os-release
```

```bash
LWE_OS_RELEASE=/tmp/os-release bash -c 'source install/install.sh; select_distro'
```

Also update the distro list in [Install](../install/install.md) in the same change.

## Feature status

See [features.md](features.md) for what is supported, partly supported and missing. [wallpaper-engine-assets.md](wallpaper-engine-assets.md) lists the content from a Wallpaper Engine install that the engine loads.

When you change behaviour, update both `docs/dev/features.md` (the summary) and `docs/dev/features-detail.md` (the item list) in the same commit.
