# Build

Back to the [README](../../README.md).

Building turns the source code into a program. Run every command below in the project folder.

New here? Start with [Build from source](#build-from-source).

## Build from source

1. Install xmake and git. On Arch:

   ```bash
   sudo pacman -S --needed xmake git
   ```

   On other distros, use your package manager, or the official xmake installer, then open a new terminal:

   ```bash
   curl -fsSL https://xmake.io/shget.text | bash
   ```

2. Get the source code. The `--recurse-submodules` part also downloads a small folder the Wayland feature needs:

   ```bash
   git clone --recurse-submodules https://github.com/AzPepoze/linux-wallpaperengine.git
   ```

   ```bash
   cd linux-wallpaperengine
   ```

3. Install the libraries. `xmake deps` lists what is missing, shows the command for your distro, and asks before it runs it:

   ```bash
   xmake deps
   ```

   It knows Arch, Debian, Ubuntu, Fedora, openSUSE and distros based on them. Add `--yes` to skip the question. On other distros it prints the missing names and stops: see the list below.

   <details>
   <summary><b>Other distros</b> (Void, Alpine, Gentoo, NixOS, ...)</summary>

Install packages that give you these commands and libraries. Library names below are **pkg-config names**, which are the same on every distro. Most package managers can search by them, or by the file `<name>.pc`.

Commands:

| Command | What it is |
| --- | --- |
| `clang++` | The C++20 compiler (Clang) the build uses |
| `ld.lld` | The linker (LLD) the release build uses |
| `g++` | GCC. Clang uses its C++ standard library (libstdc++) |
| `pkg-config` | Finds libraries (pkg-config or pkgconf) |
| `git` | Gets the source code |
| `cmake` | Builds Slang if your distro has no Slang package |
| `curl` | Downloads xmake |

Libraries (needed):

| pkg-config name | What it is |
| --- | --- |
| `vulkan` | Vulkan loader |
| `x11`, `xcursor`, `xi` | X11 window, cursor and input |
| `libavformat`, `libavcodec`, `libavutil`, `libswscale`, `libswresample` | FFmpeg |
| `libva`, `libva-drm` | VA-API video decoding |
| `libdrm` | Direct Rendering Manager |

Libraries (optional, one feature each):

| pkg-config name | Feature |
| --- | --- |
| `wayland-client`, `wayland-protocols`, `xkbcommon` | Desktop background on Wayland |
| `xrandr` | Desktop window on X11 |
| `libsystemd` | Current song info |
| `Qt6WebEngineWidgets`, `Qt6WebEngineQuick` | Web wallpapers |

To check one library, put its name after `--exists`:

```bash
pkg-config --exists vulkan && echo found
```

If your distro has a Slang package that puts `slang-com-ptr.h` in the usual include folders, xmake uses it. If not, xmake builds Slang in step 4.

   </details>

   You also need a Vulkan driver for your graphics card. Most desktop installs already have one.

4. Pick the release mode, then compile. xmake may ask to download a few small libraries. Answer `y`:

   ```bash
   xmake f -m release
   ```

   ```bash
   xmake
   ```

   The program is now in `bin/release/`.

5. Try it. Stop it with Ctrl+C:

   ```bash
   ./bin/release/linux-wallpaperengine "/path/to/wallpaper"
   ```

6. Install it to `/usr/local`, so you can run it from anywhere. xmake asks for your password:

   ```bash
   xmake install --admin -o /usr/local
   ```

## Build modes

There are two modes:

| Mode | Use it for | Command | Program is in |
| --- | --- | --- | --- |
| Release | Everyday use. Fastest, smallest. The debug window and options are there but off until `--debug` | `xmake release` | `bin/release/` |
| Debug | Developers. Adds a debug window, the capture dump and the effect sandbox, all on without `--debug` | `xmake dev` | `bin/debug/` |

Both modes compile with Clang:

| Mode | Optimisation | Linker |
| --- | --- | --- |
| Release | `-O3` with ThinLTO (link-time optimisation that runs on every core) | LLD, with a ThinLTO cache in `build/.thinlto-cache` |
| Debug | Debug info, no link-time optimisation | LLD |

Each mode keeps its own compiled files, so switching between `xmake dev` and `xmake release` does not compile everything again.

## Version

The version lives in the `VERSION` file, for example `0.3.2`. A build made on the matching git tag (`v0.3.2`) prints just that. Any other build adds the commits since the tag and the commit, for example `0.3.2-87-g2a8d08a`. Check it with:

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

These need `--debug`. A release build has them too, but they are off without the flag.

- **Debug options:** `--debug-sandbox`, `--debug-capture-dump` and the rest are only listed in `--help` with `--debug`. See [Development](development.md#debug-options).
- **Capture dump:** `--debug-capture-dump` saves the drawing details of each shot to a folder. It can be slow, so use it when you are finding a bug. See [Capture](../usage/capture.md).
- **Effect sandbox:** this builds the debug build and starts the sandbox:

  ```bash
  xmake sandbox
  ```

## More

| I want to... | Read |
| --- | --- |
| Install the libraries | [Install](../install/install.md) |
| See every option | [Usage](../usage/usage.md) |
| Run the tests and the checks | [Development](development.md) |
