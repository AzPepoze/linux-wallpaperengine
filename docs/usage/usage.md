# Usage

Show a wallpaper behind your windows, on the screen you choose, until you stop it. You need the program installed and the folder of a wallpaper project (see [Words used in this guide](../../README.md#words-used-in-this-guide)).

Back to the [README](../../README.md).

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

## Do more

<details>
<summary><h3>Play in a window</h3></summary>

Leave out `-r`:

```bash
linux-wallpaperengine /path/to/wallpaper
```

</details>

<details>
<summary><h3>Mute the sound</h3></summary>

Add `-s`:

```bash
linux-wallpaperengine /path/to/wallpaper -s
```

</details>

<details>
<summary><h3>Change a wallpaper setting</h3></summary>

1. **List the settings and their values**

   ```bash
   linux-wallpaperengine /path/to/wallpaper -l
   ```

2. **Set one**

   ```bash
   linux-wallpaperengine /path/to/wallpaper --set-property light=0
   ```

   Replace `light=0` with the name and value of your setting. Repeat `--set-property` for more settings.

If the wallpaper is already running, most changes update it live. These reload it instead:

- Turning bloom on or off
- Turning the clear color on or off
- Script source or animation changes
- Combos, textures or settings added or removed

For the full list of live settings, see [Features](../dev/features-detail.md).

</details>

<details>
<summary><h3>Switch to another wallpaper</h3></summary>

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

Pick the effect with `--transition`:

| Value | Effect |
| --- | --- |
| `fade` (default) | Crossfade |
| `none` | Cuts straight over |
| `random` | Picks one effect per switch |
| a name | One effect; `--list-transitions` prints the names |

Effects use the original transition shaders from your Wallpaper Engine install. If they are missing, the built-in fade is used.

To start a second, separate wallpaper instead, add `--no-control`.

To freeze the running wallpapers, run `linux-wallpaperengine --pause`; run `linux-wallpaperengine --resume` to continue. Add `-r <output>` to change one output only. These two flags only work on the command line: a `config.json` key never pauses a wallpaper.

</details>

<details>
<summary><h3>Follow the mouse</h3></summary>

Some wallpapers react to the mouse. This works by itself. To pick where the mouse position comes from, use `--pointer`:

```bash
linux-wallpaperengine /path/to/wallpaper --pointer hyprland
```

`auto` (the default) tries these in order and uses the first that works:

| Order | Value | Accuracy | When it works |
| --- | --- | --- | --- |
| 1 | `x11` | Exact | On an X11 session, anywhere on the desktop |
| 2 | `hyprland` | Exact | On Hyprland, anywhere on the desktop |
| 3 | `surface` | Exact | Only while the mouse is over the wallpaper |
| 4 | `evdev` | Estimate | Reads mouse movement from `/dev/input`, and can drift |

- If the value you pick does not work, the program moves down the list and logs a warning.
- An invalid value warns and uses `auto`.
- `evdev` needs [Mouse access](../install/mouse-access.md).

</details>

## All options

```bash
linux-wallpaperengine [wallpaper] [options]
```

- `[wallpaper]` is the folder or `.pkg` file of a wallpaper project. It can come before or after the options.
- Options on the command line win over `config.json`.

### Screen and window

| Option | Default | Description |
| --- | --- | --- |
| `-r --screen-root <display-name>` | — | Draw on this screen as the desktop background |
| `--list-outputs` | | Print the screen names, then exit |
| `--backend <name>` | `auto` | How the background is drawn: `auto`, `layer-shell`, `gnome` or `window` |
| `--gnome` | off | Same as `--backend gnome` |
| `--layer <name>` | `background` | Which layer to draw on: `background`, `bottom`, `top` or `overlay`. An invalid value warns and uses `background` |
| `--window <XxYxWxH>` | 1280x720 | Window size. The X,Y position is not applied. Ignored with `-r` or `--layer` |
| `--install-gnome-support` | | Install or update the GNOME Shell extension, even when GNOME is not detected, then exit. Log out and back in afterwards. See [GNOME](../desktops/gnome.md) |

How `-r` draws depends on your desktop:

| Desktop | How it draws |
| --- | --- |
| Wayland | The layer-shell feature |
| X11 | The X11 desktop feature |
| GNOME | The GNOME Shell extension window (see [GNOME](../desktops/gnome.md)) |
| None of these works | A normal window |

See [Platforms](../desktops/platforms.md) for which desktop uses which backend.

### Picture

| Option | Default | Description |
| --- | --- | --- |
| `-f --fps <n>` | 0 | Frame-rate cap. `0` follows the display |
| `--scaling <mode>` | `fit` | `fit` letterboxes, `fill` crops, `stretch` ignores the aspect ratio. `default` also works |
| `--cover` | off | Force cover scaling |
| `--antialias <mode>` | `off` | Edge smoothing: `off`, `fxaa`, `smaa`, `msaa2`, `msaa4` or `msaa8`. `fxaa` and `smaa` are filters after drawing. `msaa*` falls back to off if the GPU does not support the count |
| `--resolution <size>` | `auto` | Render size of effects, puppets and models. `auto` follows the screen, `native` uses the size the artist made, `WxH` acts as if the screen were that size. `--effect-resolution` also works |
| `--downscale <mode>` | `auto` | How textures are drawn when shown smaller than their size. The values are below |
| `--intro-zoom <factor>` | 1.0 | Start zoomed in and ease to 1.0. `1.0` is off |
| `--intro-duration <seconds>` | 4 | Length of the start zoom |
| `--gpu <id>` | auto | Pick a GPU by index or name. `--help` shows the names of your GPUs |
| `--list-gpus` | | List GPUs, then exit |
| `--video-ram` | off | Load videos into RAM instead of streaming them |

`--downscale` values:

| Value | What it does | Memory |
| --- | --- | --- |
| `off` | Full-size texture; shrunk art shows stair-steps | Full size |
| `auto` (default) | `mipmap` for textures larger than the screen, nothing for the rest | Full size, plus smaller levels for large textures |
| `mipmap` | Uses smaller copies of each texture to reduce shimmer | Full size, plus smaller levels |
| `aniso` | `mipmap` plus 8x anisotropic filtering at angles | Same as `mipmap` |
| `box` | Shrinks textures once to fit the screen | Smaller |
| `lanczos` | `box` with a sharper filter | Smaller |

`box` and `lanczos` only shrink RGBA8 textures; other formats stay full size. When the screen size changes, the wallpaper reloads so the shrunk textures match.

### Sound

| Option | Default | Description |
| --- | --- | --- |
| `-s --silent` | off | Mute. The visualizer keeps working. `--mute` and `--no-audio` also work |
| `--volume <n>` | 100 | Volume, from `0` to `100` |
| `--audio-device <name>` | system output | Output to play on. `--help` shows the names of your outputs; part of the name is enough. `default` means the system output. While the named output is missing, sound plays on the system output; it returns to the named output when that comes back |
| `--list-audio-devices` | | List outputs, then exit |
| `--no-audio-processing` | off | Stop reading the sound for the visualizer. The visualizer stays at zero and uses less CPU. Sound still plays |

To use the same output every time, set `audio_device` in `config.json`.

### Mouse

| Option | Default | Description |
| --- | --- | --- |
| `--pointer <source>` | `auto` | Where the mouse position comes from: `auto`, `x11`, `hyprland`, `surface` or `evdev` |
| `--disable-mouse` | off | Ignore the mouse. Parallax rests at the centre |
| `--disable-parallax` | off | Turn off camera parallax |

### Switching

| Option | Default | Description |
| --- | --- | --- |
| `--transition <name>` | `fade` | Switch effect: a name from `--list-transitions`, `none` or `random` |
| `--transition-duration <ms>` | 1000 | Length of the switch, in milliseconds |
| `--transition-mode <mode>` | `freeze` | Whether the old wallpaper stops (`freeze`) or keeps playing (`continue`) during the switch |
| `--list-transitions` | | Print the effect names, then exit |
| `--pause` | | Freeze every running wallpaper, or only the one on `-r <output>`; picture, sound and decoding stop |
| `--resume` | | Continue paused wallpapers from the same moment |
| `--no-control` | off | Start a separate wallpaper instead of handing off to the running one |

### Wallpaper files

| Option | Default | Description |
| --- | --- | --- |
| `--assets-dir <path>` | auto | Wallpaper Engine install folder, or its `assets/` folder |
| `-l --list-properties` | | Print the wallpaper's settings and values, then exit |
| `--set-property <name=value>` | — | Set a wallpaper setting. Repeatable |
| `--pkg <path>` | — | Treat the path as a package |
| `--extract-only` | off | Extract the package, then exit |
| `--extract-dir <path>` | — | Where `--extract-only` extracts to |

### Web wallpapers

| Option | Default | Description |
| --- | --- | --- |
| `--web-transport <mode>` | `auto` | How frames get from the web page to the screen: `auto`, `dma-buf`, `off-screen` or `snapshot` |
| `--no-web-devtools` | off | Turn off the local debug server |
| `--web-devtools-port <port>` | 9222 | DevTools port |
| `--web-devtools-browser <cmd>` | `xdg-open` | Browser that opens DevTools |

### Info and logs

| Option | Default | Description |
| --- | --- | --- |
| `-h --help` | | Print every option, then exit |
| `-V --version` | | Print the version and whose build it is, for example `linux-wallpaperengine 0.3.1 (azpepoze)`, then exit |
| `--help-json` | | Print every option as JSON (schema 1: groups, names, kind, default, choices, whether another value than the choices is accepted (`custom`), and whether a settings page or a running wallpaper uses it; `settings` lists the settings page sections and their option order), then exit |
| `--config <path>` | — | Read this `config.json` instead of searching for one |
| `--log-level <level>` | `info` | Lowest log level to print: `debug`, `info`, `warn` or `error`. Debug builds use `debug` by default |
| `-q --quiet` | off | Print only errors. Wins over `--log-level` |

The options that print and exit (`--version`, `--help-json`, `--list-*`) print only their result. Logs are limited to errors while they run.

### Debug

| Option | Default | Description |
| --- | --- | --- |
| `--debug` | off | Turn on the debug panel and the debug options. Only then does `--help` list them. A debug build has them on already |

On a desktop layer the debug panel starts hidden with `--debug`. Click the wallpaper and press `F8` to open it. The debug options are listed in [Development](../dev/development.md#debug-and-profiling-options).

## Config file

Save your options in a `config.json` file, so you don't type them every time.

### Where it goes

- The program reads `config.json` from the folder you run it in, or from one of its parents.
- `--config` names a file to read instead.
- `config.example.json` is a template. Every key is optional.
- With `--log-level debug`, each option is logged at start, with where it came from: `OPTIONS backend=gnome (cli)`. The source is `cli`, `config` or `default`.

### Keys

These keys do the same as an option:

| Key | Option |
| --- | --- |
| `screen_root` | `--screen-root` |
| `backend` | `--backend` |
| `layer` | `--layer` |
| `fps_limit` | `--fps` |
| `scaling_mode` | `--scaling` |
| `antialias` | `--antialias` |
| `resolution` | `--resolution` |
| `downscale` | `--downscale` |
| `volume` | `--volume` |
| `audio_device` | `--audio-device` |
| `pointer` | `--pointer` |
| `transition` | `--transition`. Also takes a number `0`-`26` |
| `transition_duration_ms` | `--transition-duration` |
| `transition_mode` | `--transition-mode` |
| `web_transport` | `--web-transport` |
| `web_devtools_port` | `--web-devtools-port` |
| `web_devtools_browser` | `--web-devtools-browser` |
| `log_level` | `--log-level` |

These keys have no option:

| Key | Default | Description |
| --- | --- | --- |
| `engine_path` | auto | Wallpaper Engine install folder |
| `default_wallpaper` | — | Wallpaper to open when none is given. `wallpaper_path` also works |
| `parallax_smoothing` | 0.1 | How fast parallax follows the mouse, in seconds |
| `parallax_scale` | 50.0 | Particle parallax strength |

### Environment variables

| Variable | Description |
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
