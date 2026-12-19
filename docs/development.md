# Development

Back to the [README](../README.md).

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

Shortcut: `xmake run` builds if needed, then runs the program from the project folder:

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

To save a diagnostics folder for each shot, use a debug build with `--capture-dump`. See [Capture](capture.md#diagnostics-bundle-debug-builds).

```bash
./bin/debug/linux-wallpaperengine /path/to/wallpaper --capture 1 --capture-dump
```

All debug-only options are listed in [Options](options.md#debug-builds-only).

## Feature status

See [features.md](features.md) for what is supported, partly supported and missing. [wallpaper-engine-assets.md](wallpaper-engine-assets.md) lists the content from a Wallpaper Engine install that the engine loads.

When you change behaviour, update both `docs/features.md` (the summary) and `docs/features-detail.md` (the item list) in the same commit.
