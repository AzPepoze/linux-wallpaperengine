# Usage

For anyone who has installed Linux Wallpaper Engine and wants to show wallpapers. You need a wallpaper project (see [Words used in this guide](../../README.md#words-used-in-this-guide)).

Back to the [README](../../README.md).

## Start a wallpaper

```bash
linux-wallpaperengine /path/to/wallpaper [OPTIONS]
```

Stop the wallpaper with Ctrl+C in the terminal.

### In a normal window

```bash
linux-wallpaperengine /path/to/wallpaper
```

### As the desktop background

`-r` picks the screen. This example uses the screen `DP-4`:

```bash
linux-wallpaperengine /path/to/wallpaper -r DP-4
```

Replace `DP-4` with the name of your screen. To list the names:

```bash
linux-wallpaperengine --list-outputs
```

### Without sound

Add `-s`:

```bash
linux-wallpaperengine /path/to/wallpaper -s
```

### Change a setting

Add `--set-property`:

```bash
linux-wallpaperengine /path/to/wallpaper --set-property light=0
```

### Switch to another wallpaper

Run the new one. It uses the transition from `--transition` (default `fade`):

```bash
linux-wallpaperengine /path/to/other-wallpaper
```

## Mouse position

Some wallpapers react to the mouse. The `--pointer` option sets where the program reads the mouse position from.

`auto` (the default) tries these sources in order. It uses the first one that works:

| Order | Source | Accuracy | When it is used |
| --- | --- | --- | --- |
| 1 | X11 (`x11`) | Exact | On an X11 session. Reads the real cursor, anywhere on the desktop |
| 2 | Hyprland (`hyprland`) | Exact | On Hyprland. Reads the real cursor, anywhere on the desktop |
| 3 | Wallpaper surface (`surface`) | Exact | Only when the cursor is over the wallpaper, and no source above works |
| 4 | Mouse motion (`evdev`) | Estimate | Last resort. Follows mouse movement from `/dev/input`, and can drift |

To pick one source, give its name (`x11`, `hyprland`, `surface` or `evdev`) to `--pointer`. If that source does not work, the program moves down the list and logs a warning.

```bash
linux-wallpaperengine /path/to/wallpaper --pointer hyprland
```

To let the program read the mouse movement (source 4 and the `auto` fallback), follow [Mouse access](../install/mouse-access.md).

## More

| I want to... | Read |
| --- | --- |
| See every option and the config file | [Options](options.md) |
| Let wallpapers follow the mouse everywhere | [Mouse access](../install/mouse-access.md) |
| Take screenshots without a window | [Capture](capture.md) |
