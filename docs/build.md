# Build

Back to the [README](../README.md).

Building turns the source code into a program. Run every command below in the project folder.

First install the libraries for your distro. See [Install](install.md).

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

## Debug-only tools

These only work in a debug build.

- **Debug-only options:** `--sandbox`, `--capture-dump` and the rest are only listed in a debug build's help. See [Options](options.md#debug-builds-only).
- **Diagnostics:** `--capture-dump` saves output to a folder. It can be slow, so use it when you are finding a bug. See [Capture](capture.md).
- **Effect sandbox:** this builds the debug build and starts the sandbox:

  ```bash
  xmake sandbox
  ```

## More

| I want to... | Read |
| --- | --- |
| Install the libraries | [Install](install.md) |
| See every option | [Options](options.md) |
| Run the tests and the checks | [Development](development.md) |
