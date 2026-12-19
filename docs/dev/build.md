# Build

Back to the [README](../../README.md).

Building turns the source code into a program. Run every command below in the project folder.

First install the libraries for your distro. See [Install](../install/install.md).

## Build modes

There are two modes:

| Mode | Use it for | Command | Program is in |
| --- | --- | --- | --- |
| Release | Everyday use. Fastest, smallest, no debug tools | `xmake release` | `bin/release/` |
| Debug | Developers. Adds a debug window, render diagnostics and the effect sandbox | `xmake dev` | `bin/debug/` |

Both modes compile with Clang:

| Mode | Optimisation | Linker |
| --- | --- | --- |
| Release | `-O3` with ThinLTO (link-time optimisation that runs on every core) | LLD, with a ThinLTO cache in `build/.thinlto-cache` |
| Debug | Debug info, no link-time optimisation | LLD |

Each mode keeps its own compiled files, so switching between `xmake dev` and `xmake release` does not compile everything again.

## Version

The version lives in the `VERSION` file, for example `0.1.1`. A build made on the matching git tag (`v0.1.1`) prints just that. Any other build adds the commits since the tag and the commit, for example `0.1.1-87-g2a8d08a`. Check it with:

```bash
xmake dev -- --version
```

## Release build

1. Compile:

   ```bash
   xmake release
   ```

2. Run the program on a wallpaper:

   ```bash
   ./bin/release/linux-wallpaperengine "/path/to/wallpaper"
   ```

## Debug build

Compile and start the program in one step:

```bash
xmake dev "/path/to/wallpaper"
```

Everything after `xmake dev` is passed to the program. Program options that start with `-` go after `--`, so xmake does not read them as its own:

```bash
xmake dev -- --version
```

## Rebuild after a change

Run the same command again. Only the files you changed are compiled:

```bash
xmake dev "/path/to/wallpaper"
```

```bash
xmake release
```

## Build options

xmake turns most options on by itself when their library is found. You only set one to turn it off. The exception is `portable`, which stays off until you turn it on.

| Option | What it does | On by default when |
| --- | --- | --- |
| `system_slang` | Uses the Slang installed on your system instead of building it | Slang (`slang-com-ptr.h` and `libslang-compiler`) is installed |
| `web` | Builds the helper for web wallpapers | Qt6 WebEngine is installed |
| `layer_shell` | Desktop background on Wayland | wayland-client, wayland-scanner and the `third_party/wlr-protocols` submodule are present |
| `xkbcommon` | Typing into the debug UI on a Wayland layer surface | libxkbcommon is installed |
| `mpris` | Current song info for wallpapers | libsystemd is installed |
| `portable` | Builds FFmpeg (LGPL, decode only), cJSON, lz4 and Slang into the binary so one build runs on most distros. Used for the AppImage and tar.gz. | Off by default. Turn it on with `xmake f --portable=y` |

To turn an option off, save it with `xmake f` before you build. For example, to build Slang yourself even when it is installed:

```bash
xmake f -m release --system_slang=n
```

Then compile:

```bash
xmake release
```

To build the portable binary, save the option with `xmake f` and then compile:

```bash
xmake f --portable=y
```

```bash
xmake release
```

To list every option:

```bash
xmake f --help
```

## Debug-only tools

These only work in a debug build.

- **Debug-only options:** `--sandbox`, `--capture-dump` and the rest are only listed in a debug build's help. See [Options](../usage/options.md#debug-builds-only).
- **Diagnostics:** `--capture-dump` saves output to a folder. It can be slow, so use it when you are finding a bug. See [Capture](../usage/capture.md).
- **Effect sandbox:** this builds the debug build and starts the sandbox:

  ```bash
  xmake sandbox
  ```

## More

| I want to... | Read |
| --- | --- |
| Install the libraries | [Install](../install/install.md) |
| See every option | [Options](../usage/options.md) |
| Run the tests and the checks | [Development](development.md) |
