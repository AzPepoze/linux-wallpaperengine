# Build

Back to the [README](../../README.md).

Building turns the source code into a program. Run every command below in the project folder.

First install the libraries for your distro. See [Install](../install/install.md).

## Build modes

There are two modes:

| Mode | Use it for | Program is in |
| --- | --- | --- |
| Release | Everyday use. Fastest, smallest, no debug tools | `bin/release/` |
| Debug | Developers. Adds a debug window, render diagnostics and the effect sandbox | `bin/debug/` |

## Release build

1. Save the mode. This does not compile anything yet:

   ```bash
   xmake f -m release
   ```

2. Compile:

   ```bash
   xmake
   ```

3. Run the program on a wallpaper:

   ```bash
   ./bin/release/linux-wallpaperengine "/path/to/wallpaper"
   ```

## Debug build

1. Save the mode:

   ```bash
   xmake f -m debug
   ```

2. Compile:

   ```bash
   xmake
   ```

3. Run the program on a wallpaper:

   ```bash
   ./bin/debug/linux-wallpaperengine "/path/to/wallpaper"
   ```

## Rebuild after a change

The mode is saved, so you only need to compile again:

```bash
xmake
```

To switch modes, run step 1 of the other mode, then compile again:

```bash
xmake
```

## Build options

xmake turns each option on by itself when its library is found. You only set one to turn it off.

| Option | What it does | On by default when |
| --- | --- | --- |
| `system_slang` | Uses the Slang installed on your system instead of building it | Slang (`slang-com-ptr.h` and `libslang-compiler`) is installed |
| `web` | Builds the helper for web wallpapers | Qt6 WebEngine is installed |
| `layer_shell` | Desktop background on Wayland | wayland-client, wayland-scanner and the `third_party/wlr-protocols` submodule are present |
| `xkbcommon` | Typing into the debug UI on a Wayland layer surface | libxkbcommon is installed |
| `mpris` | Current song info for wallpapers | libsystemd is installed |

To turn an option off, add `--<option>=n` when you save the mode. For example, to build Slang yourself even when it is installed:

```bash
xmake f -m release --system_slang=n
```

Then compile:

```bash
xmake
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
