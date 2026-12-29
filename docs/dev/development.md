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

## Capture dump (needs `--debug`)

To save a capture dump, a folder of drawing details for each shot, use `--debug` with `--debug-capture-dump`. See [Capture](../usage/capture.md#capture-dump).

```bash
./bin/debug/linux-wallpaperengine /path/to/wallpaper --capture 1 --debug-capture-dump
```

## Debug and profiling options

These options help find problems. Users don't need them; every other option is in [Usage](../usage/usage.md#all-options).

### Profiling

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--performance-profile` | | off | Log frame timing after a 5-second warmup |
| `--script-profile` | | off | Log the slowest scripts every 10 seconds |
| `--clamp`, `--clamping` | `<mode>` | ignored | Accepted, does nothing |

### Particles

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--debug-particles`, `--debug-particles-bounds` | | off | Draw particle bounds |
| `--debug-particles-velocity` | | off | Draw particle velocity |
| `--debug-particles-velocity-scale` | `<f>` | 0.05 | Velocity arrow length |
| `--debug-particles-max` | `<n>` | 128 | Max particles drawn |

### Debug options

These need `--debug` in every build. Without it, a release build ignores them. `--debug-sandbox` and `--debug-toggle-ui` stop with an error instead.

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--debug` | | off | Turn on the debug panel and these options |
| `--debug-layer-size` | `<WxH>` | — | Small test rectangle, e.g. `320x180` |
| `--debug-layer-anchor` | `<edges>` | — | Where the small rectangle sits, e.g. `top-left` |
| `--debug-toggle-ui` | | off | Show or hide the debug panel of the running wallpaper on this output |
| `--debug-no-effects` | `<pattern>` | — | Turn off effects matching a name (`*/all` = all) |
| `--debug-no-particles` | | off | Turn off particles |
| `--debug-no-bloom` | | off | Turn off bloom |
| `--debug-sandbox` | | off | Run the effect sandbox |
| `--debug-no-ui` | | off | Start without the debug UI |
| `--debug-capture-dump` | | off | Also save a capture dump for each shot |

## Add a distro to the install script

The installer is split into small scripts:

```
install/
├── install.sh          entry: finds the distro, gets the scripts below, runs them
├── common.sh           shared: logging, prompts, release download, tarball install, --git build
└── <distro>/install.sh one per distro: installs the release package and the build tools
```

`install/install.sh` reads `ID` from `/etc/os-release`, then each word of `ID_LIKE`, and picks the matching `install/<distro>/install.sh`. Run from `curl | bash`, it downloads `common.sh` and that script from the raw `main` branch. Run from a checkout, it uses the local files. An unknown distro gets the `.tar.gz`.

On Arch with `yay` or `paru`, it asks: release package, AUR `-bin` (default) or AUR `-git`. With `--prefix`, `--yes` or no terminal, it installs the release package.

Each main step calls `start_step`, which prints a progress bar in a terminal and a plain heading in a log. When you add or remove a step, change `RELEASE_STEPS` or `GIT_STEPS` in `common.sh`.

To add a distro:

1. Add its names to the distro table at the top of `install/install.sh`.
2. Add `install/<distro>/install.sh`. It is sourced after `common.sh`, runs nothing by itself, and defines:

| Name | What it is |
| --- | --- |
| `PACKAGE_ENDING` | File ending of the release package for this distro, for example `_amd64.deb`. Empty means the `.tar.gz` |
| `install_release_package` | Function that installs the downloaded package file with `sudo` |
| `install_build_tools` | Function that installs git and xmake, for `--git` |

3. Add the distro's build packages to `xmake/tasks/deps.lua`, so `xmake deps` knows them.

To test without a real distro or release, point the script at fakes:

| Variable | Points the script at |
| --- | --- |
| `LWE_OS_RELEASE` | A fake `/etc/os-release` file |
| `LWE_RELEASE_API` | A fake GitHub release JSON (a `file://` URL works). Each asset needs a `digest` (`sha256:<hash>`) before its `browser_download_url` |
| `LWE_RAW_BASE` | Where to get `common.sh` and the distro script, for example `file://$PWD` |
| `LWE_GIT_URL`, `LWE_GIT_REF` | The repo and branch that `--git` clones |

Also update the distro list in [Install](../install/install.md) and the `image` list in `.github/workflows/test-installer.yml` in the same change.

### Test the installer on every distro

The `test-installer` workflow runs `utils/test-installer.sh <image>` for each of the Arch, Ubuntu, Fedora and openSUSE images. The script runs `install.sh --git` in a clean container of that image, then starts the installed program with `--version`. It never runs by itself:

1. Push your branch.
2. On GitHub, open **Actions** > **test-installer**.
3. Click **Run workflow**, pick your branch and click **Run workflow**.

It tests the scripts and the source of the branch you pick. A distro takes 3 to 11 minutes.

## Feature status

See [features.md](features.md) for what is supported, partly supported and missing. [wallpaper-engine-assets.md](wallpaper-engine-assets.md) lists the content from a Wallpaper Engine install that the engine loads.

When you change behaviour, update both `docs/dev/features.md` (the summary) and `docs/dev/features-detail.md` (the item list) in the same commit.
