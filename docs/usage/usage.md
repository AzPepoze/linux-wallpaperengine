# Usage

For anyone who has installed Linux Wallpaper Engine and wants to show wallpapers. You need a wallpaper project (see [Words used in this guide](../../README.md#words-used-in-this-guide)).

Back to the [README](../../README.md).

## Start and stop

### On the desktop background

Show a wallpaper behind your windows, on the screen you choose, until you stop it.

1. **Find the name of your screen**

   ```bash
   linux-wallpaperengine --list-outputs
   ```

   It prints the name of each connected screen.

2. **Show the wallpaper**

   ```bash
   linux-wallpaperengine /path/to/wallpaper -r <display-name>
   ```

   Replace `/path/to/wallpaper` with the folder of your wallpaper project, and `<display-name>` with the name of your screen.

3. **Stop the wallpaper**

   Press Ctrl+C in the terminal.

How `-r` draws depends on your desktop:

| Desktop | How it draws |
| --- | --- |
| Wayland | The layer-shell feature |
| X11 | The X11 desktop feature |
| GNOME | The GNOME Shell extension window (see [GNOME](../desktops/gnome.md)) |
| None of these works | A normal window |

See [Platforms](../desktops/platforms.md) for which desktop uses which backend.

### In a window

Leave out `-r`:

```bash
linux-wallpaperengine /path/to/wallpaper
```

## Everyday tasks

### Mute the sound

Add `-s`:

```bash
linux-wallpaperengine /path/to/wallpaper -s
```

> [!TIP]
> Set `audio_device` in `config.json` to pick an output every time.

### Change a wallpaper setting

1. List the wallpaper's settings and their values:

   ```bash
   linux-wallpaperengine /path/to/wallpaper -l
   ```

2. Set one with `--set-property`. Repeat it for more settings:

   ```bash
   linux-wallpaperengine /path/to/wallpaper --set-property light=0
   ```

If the wallpaper is already running, most changes update it live. These reload it instead:

- Turning bloom on or off
- Turning the clear color on or off
- Script source or animation changes
- Combos, textures or settings added or removed

For the full list of live settings, see [Features](../dev/features-detail.md).

### Switch to another wallpaper

Run the new one on the same screen:

```bash
linux-wallpaperengine /path/to/other-wallpaper -r <display-name>
```

The running wallpaper takes over the change, and the new command exits.

| What changes | What happens |
| --- | --- |
| Wallpaper | Plays the `--transition` effect |
| Setting values | Update live when possible, otherwise the scene reloads |
| Audio, frame cap, visualizer | Update live |
| Audio output device | Switches the output. Sounds keep playing and do not reload |

`--transition` picks the effect:

| Value | Effect |
| --- | --- |
| `fade` (default) | Crossfade |
| `none` | Cuts straight over |
| `random` | Picks one effect per switch |
| a name | One effect; `--list-transitions` prints the names |

> [!NOTE]
> Effects use the original transition shaders from your Wallpaper Engine install. If they are missing, the built-in fade is used.

To start a second, separate wallpaper instead, add `--no-control`.

### Follow the mouse

Some wallpapers react to the mouse. `--pointer` sets where the mouse position comes from. `auto` (the default) tries these in order and uses the first that works:

| Order | Value | Accuracy | When it works |
| --- | --- | --- | --- |
| 1 | `x11` | Exact | On an X11 session, anywhere on the desktop |
| 2 | `hyprland` | Exact | On Hyprland, anywhere on the desktop |
| 3 | `surface` | Exact | Only while the mouse is over the wallpaper |
| 4 | `evdev` | Estimate | Reads mouse movement from `/dev/input`, and can drift |

```bash
linux-wallpaperengine /path/to/wallpaper --pointer hyprland
```

- If the value you pick does not work, the program moves down the list and logs a warning.
- An invalid value warns and uses `auto`.
- `evdev` needs [Mouse access](../install/mouse-access.md).

## All options

```bash
linux-wallpaperengine [wallpaper] [options]
```

- `[wallpaper]` is the folder or `.pkg` file of a wallpaper project. It can come before or after the options.
- `-h` / `--help` prints every option.

Options on the command line win over `config.json`. The **Config key** column names the same setting in `config.json`.

### Screen and window

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `-r`, `--screen-root` | `<output>` | — | `screen_root` | Draw on this screen as the desktop background |
| `--list-outputs` | | | | Print the screen names, then exit |
| `--backend` | `auto\|layer-shell\|gnome\|window` | auto | `backend` | Pick how the background is drawn. `--gnome` is the same as `--backend gnome` |
| `--layer` | `background\|bottom\|top\|overlay` | background | `layer` | Which layer to draw on. An invalid value warns and uses `background` |
| `--window` | `<XxYxWxH>` | 1280x720 | | Window size. The X,Y position is not applied. Ignored with `-r` or `--layer` |
| `--install-gnome-support` | | | | Install or update the GNOME Shell extension even when GNOME is not detected. Log out and back in afterwards. See [GNOME](../desktops/gnome.md) |

### Picture

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `-f`, `--fps` | `<n>` | 0 | `fps_limit` | Frame-rate cap. `0` follows the display |
| `--scaling` | `default\|fit\|fill\|stretch` | fit | `scaling_mode` | `fit` letterboxes, `fill` crops, `stretch` ignores the aspect ratio |
| `--cover` | | off | | Force cover scaling |
| `--antialias` | `off\|fxaa\|smaa\|msaa2\|msaa4\|msaa8` | off | `antialias` | Edge smoothing. `fxaa` and `smaa` are filters after drawing. `msaa*` falls back to off if the GPU does not support the count |
| `--resolution` | `auto\|native\|WxH` | auto | `resolution` | Render size of effects, puppets and models. `auto` follows the screen, `native` uses the size the artist made, `WxH` acts as if the screen were that size (`--effect-resolution` also works) |
| `--downscale` | see below | auto | `downscale` | How textures are drawn when shown smaller than their size |
| `--intro-zoom` | `<factor>` | 1.0 | | Start zoomed in and ease to 1.0. `1.0` is off |
| `--intro-duration` | `<seconds>` | 4 | | Length of the start zoom |
| `--gpu` | `<id>` | auto | | Pick a GPU by index or name |
| `--list-gpus` | | | | List GPUs, then exit |
| `--video-ram` | | off | | Load videos into RAM instead of streaming them |

`--downscale` values:

| Value | What it does | Memory |
| --- | --- | --- |
| `off` | Full-size texture; shrunk art shows stair-steps | Full size |
| `auto` (default) | `mipmap` for textures larger than the screen, nothing for the rest | Full size, plus smaller levels for large textures |
| `mipmap` | Uses smaller copies of each texture to reduce shimmer | Full size, plus smaller levels |
| `aniso` | `mipmap` plus 8x anisotropic filtering at angles | Same as `mipmap` |
| `box` | Shrinks textures once to fit the screen | Smaller |
| `lanczos` | `box` with a sharper filter | Smaller |

> [!NOTE]
> `box` and `lanczos` only shrink RGBA8 textures; other formats stay full size. When the screen size changes, the wallpaper reloads so the shrunk textures match.

### Sound

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `-s`, `--silent`, `--mute`, `--no-audio` | | off | | Mute. The visualizer keeps working |
| `--volume` | `0`-`100` | 100 | `volume` | Volume |
| `--audio-device` | `<name>` | system output | `audio_device` | Output to play on. Part of the name is enough. `default` means the system output. While the named output is missing, sound plays on the system output; it returns to the named output when that comes back |
| `--list-audio-devices` | | | | List outputs, then exit |
| `--no-audio-processing` | | off | | Stop reading the sound for the visualizer. The visualizer stays at zero and uses less CPU. Sound still plays |

### Mouse

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `--pointer` | `auto\|x11\|hyprland\|surface\|evdev` | auto | `pointer` | Where the mouse position comes from (see [Follow the mouse](#follow-the-mouse)) |
| `--disable-mouse` | | off | | Ignore the mouse. Parallax rests at the centre |
| `--disable-parallax` | | off | | Turn off camera parallax |

### Switching

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `--transition` | `<name>\|none\|random` | fade | `transition` | Switch effect. The config key also takes a number `0`-`26` |
| `--transition-duration` | `<ms>` | 1000 | `transition_duration_ms` | Length of the switch |
| `--transition-mode` | `freeze\|continue` | freeze | `transition_mode` | Whether the old wallpaper stops or keeps playing during the switch |
| `--list-transitions` | | | | Print the effect names, then exit |
| `--no-control` | | off | | Start a separate wallpaper instead of handing off to the running one |

### Wallpaper files

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `--assets-dir` | `<path>` | auto | | Wallpaper Engine install folder, or its `assets/` folder |
| `-l`, `--list-properties` | | | | Print the wallpaper's settings and values, then exit |
| `--set-property` | `<name=value>` | — | | Set a wallpaper setting. Repeatable |
| `--pkg` | `<path>` | — | | Treat the path as a package |
| `--extract-only` | | off | | Extract the package, then exit |
| `--extract-dir` | `<path>` | — | | Where `--extract-only` extracts to |

### Web wallpapers

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `--web-transport` | `auto\|dma-buf\|off-screen\|snapshot` | auto | `web_transport` | How frames get from the web page to the screen |
| `--no-web-devtools` | | off | | Turn off the local debug server |
| `--web-devtools-port` | `<port>` | 9222 | `web_devtools_port` | DevTools port |
| `--web-devtools-browser` | `<cmd>` | xdg-open | `web_devtools_browser` | Browser that opens DevTools |

### Info and logs

| Option | Value | Default | Config key | What it does |
| --- | --- | --- | --- | --- |
| `-V`, `--version` | | | | Print the version and whose build it is, for example `linux-wallpaperengine 0.3.0 (azpepoze)`, then exit |
| `--config` | `<path>` | — | | Read this `config.json` instead of searching for one |
| `--log-level` | `debug\|info\|warn\|error` | info (debug in debug builds) | `log_level` | Lowest log level to print |
| `-q`, `--quiet` | | off | | Print only errors. Wins over `--log-level` |

> [!NOTE]
> The options that print and exit (`--version`, `--list-*`) print only their result. Logs are limited to errors while they run.

## Config file

- The program reads `config.json` from the folder you run it in, or from one of its parents.
- `--config` names a file to read instead.
- `config.example.json` is a template. Every key is optional.
- With `--log-level debug`, each option is logged at start, with where it came from: `OPTIONS backend=gnome (cli)`. The source is `cli`, `config` or `default`.

Most keys match an option; see the **Config key** column above. These keys have no option:

| Key | Value | Default | What it does |
| --- | --- | --- | --- |
| `engine_path` | `<path>` | auto | Wallpaper Engine install folder |
| `default_wallpaper` | `<path>` | — | Wallpaper to open when none is given (`wallpaper_path` also works) |
| `parallax_smoothing` | `<seconds>` | 0.1 | How fast parallax follows the mouse |
| `parallax_scale` | `<factor>` | 50.0 | Particle parallax strength |

### Environment variables

| Variable | What it does |
| --- | --- |
| `WALLPAPER_ENGINE_PATH` | Wallpaper Engine install folder |
| `DEFAULT_WALLPAPER_PATH` or `WALLPAPER_PATH` | Wallpaper to open when none is given |
| `LWE_PLUGIN_DIR` | Extra folder to look for optional feature files in |

## More

| I want to... | Read |
| --- | --- |
| Take screenshots without a window (`--capture`, `--screenshot`) | [Capture](capture.md) |
| Debug and profiling options | [Development](../dev/development.md#debug-and-profiling-options) |
| Options from the upstream launcher; they are accepted and ignored | [Compatibility](compatibility.md) |
| Let wallpapers follow the mouse everywhere | [Mouse access](../install/mouse-access.md) |
