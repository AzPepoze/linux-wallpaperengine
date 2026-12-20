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

Run the new one. It uses the transition from `--transition` (default `fade`). See [Hand-off to a running wallpaper](#hand-off-to-a-running-wallpaper):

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

## Options

Command-line flags override `config.json`. The wallpaper path can come first or last. `-h` / `--help` prints the same list from the binary.

### Command-line options

#### Wallpaper

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--assets-dir` | `<path>` | auto | Wallpaper Engine install root or its `assets/` folder |
| `--pkg` | `<path>` | — | Treat the path as a package |
| `--extract-only` | | off | Extract the package and exit |
| `--extract-dir` | `<path>` | — | Where to extract, with `--extract-only` |
| `--set-property` | `<name=value>` | — | Set a wallpaper property; repeatable |
| `-l`, `--list-properties` | | off | Print the wallpaper's properties and their values, then exit |

#### Graphics

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--gpu` | `<id>` | auto | Pick a GPU by index or name |
| `--list-gpus` | | off | List GPUs and exit |
| `-f`, `--fps` | `<n>` | display rate | Frame-rate cap; `0` follows the display |
| `--scaling` | `default\|fit\|fill\|stretch` | fit | `fill` crops, `fit` letterboxes, `stretch` ignores aspect ratio |
| `--intro-zoom` | `<factor>` | 1.0 | Startup zoom. The view eases from this zoom to 1.0. `1.0` is off |
| `--intro-duration` | `<seconds>` | 4 | Length of the startup zoom |
| `--cover` | | off | Force cover scaling |
| `--clamp`, `--clamping` | `<mode>` | ignored | Accepted, does nothing |
| `--video-ram` | | off | Load video into RAM instead of streaming |
| `--performance-profile` | | off | Log frame timing after a 5-second warmup |
| `--resolution` | `auto\|native\|WxH` | auto | Render size of effect chains, puppets and models. `auto` follows the output size. `native` uses the authored size. `WxH` sizes them as if the output were that size (for example `3840x2160`). `--effect-resolution` still works |
| `--downscale` | `off\|auto\|mipmap\|aniso\|box\|lanczos` | auto | How textures are sampled when drawn smaller than their size. See the table below |
| `--antialias` | `off\|fxaa\|smaa\|msaa2\|msaa4\|msaa8` | off | Edge smoothing. `fxaa` and `smaa` are post filters. `msaa2`, `msaa4` and `msaa8` multisample the scene, and fall back to off if the GPU does not support the count |
| `--script-profile` | | off | Log the slowest scripts every 10 seconds |

#### Downscale

| Value | What it does | Memory |
| --- | --- | --- |
| `off` | Draws the full-size texture with no mip levels, so shrunk art shows stair-steps | Full size |
| `auto` (default) | Uses the mip levels for textures larger than the output, and skips the rest | Full size, plus the smaller levels for large textures |
| `mipmap` | Uses smaller levels stored in the file, or makes them, to reduce shimmer | Full size, plus the smaller levels |
| `aniso` | Same as `mipmap`, with 8x anisotropic filtering at angles | Same as `mipmap` |
| `box` | Shrinks RGBA8 textures once to fit the output, with a box filter | Smaller |
| `lanczos` | Same as `box`, with a sharper Lanczos filter | Smaller |

> [!NOTE]
> `box` and `lanczos` only shrink RGBA8 textures. Other formats stay full size.

> [!NOTE]
> When the output size changes, the wallpaper reloads so the shrunk textures match it.

#### Display

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `-r`, `--screen-root` | `<output>` | — | Draw on this output (for example `DP-4`) |
| `--window` | `<XxYxWxH>` | 1280x720 | Windowed mode at this size. The X,Y position is not applied. Ignored with `-r` or `--layer` |
| `--layer` | `background\|bottom\|top\|overlay` | background | Which layer to draw on. An invalid value warns and uses `background` |
| `--backend` | `auto\|layer-shell\|gnome\|window` | auto | Pick the desktop backend. `gnome` opens a fullscreen window for the GNOME Shell extension (needs the GNOME Shell extension, which the program installs by itself; see [GNOME](../desktops/gnome.md)). `--gnome` is the same as `--backend gnome` |
| `--install-gnome-support` | | off | Install or update the GNOME Shell extension even when GNOME is not detected. On GNOME the program does this by itself. Log out and log back in afterwards. See [GNOME](../desktops/gnome.md) |
| `--list-outputs` | | off | Print the output names that `-r` accepts, then exit |

On Wayland, `-r` uses the layer-shell feature. On X11, it uses the X11 desktop feature. On GNOME, `-r` falls back to the GNOME extension window. If none of these works, the wallpaper runs in a normal window. See [Platforms](../desktops/platforms.md) for which desktop uses which backend.

#### Pointer

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--pointer` | `auto\|x11\|hyprland\|surface\|evdev` | auto | Where the mouse position comes from |
| `--disable-mouse` | | off | The wallpaper ignores the mouse. Parallax then rests at the centre |
| `--disable-parallax` | | off | Turn off camera parallax |

- `auto` (default): tries these in order and uses the first that works: `x11`, `hyprland`, `surface`, `evdev`.
- `x11`: the real cursor position on an X11 session.
- `hyprland`: the real cursor position on Hyprland.
- `surface`: the real position while the mouse is over the wallpaper.
- `evdev`: mouse movement from `/dev/input`. An estimate, and it can drift.

If the source you pick does not work, the program moves down the same list and logs a warning. An invalid `--pointer` value warns and uses `auto`.

#### Transition

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--transition` | `<name\|none\|random>` | fade | Transition shader |
| `--transition-duration` | `<ms>` | 1000 | Transition length |
| `--transition-mode` | `freeze\|continue` | freeze | What the old wallpaper does during the transition |
| `--list-transitions` | | off | Print the transition names, then exit |

#### Control

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--no-control` | | off | Don't hand off to a running wallpaper, and don't open a control socket |

#### Audio

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--no-audio` | | off | Mute the output. The visualizer keeps working |
| `-s`, `--silent`, `--mute` | | off | Same as `--no-audio` |
| `--volume` | `<n>` | 100 | Volume, 0-100 |
| `--audio-device` | `<name>` | system output | Output to play on. Part of the name is enough. `default` means system output |
| `--no-audio-processing` | | off | Stop the spectrum capture. The visualizer stays at zero and uses less CPU |
| `--list-audio-devices` | | | List output devices and exit |

> [!NOTE]
> `--no-audio-processing` only affects the visualizer. Sound still plays.

> [!TIP]
> Set `audio_device` in `config.json` to pick an output every time.

#### Web

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--web-transport` | `auto\|dma-buf\|off-screen\|snapshot` | auto | Frame transport |
| `--no-web-devtools` | | off | Turn off the local debug server |
| `--web-devtools-port` | `<port>` | 9222 | DevTools port |
| `--web-devtools-browser` | `<cmd>` | xdg-open | Browser for DevTools |

#### Info

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `-V`, `--version` | | — | Print the version, then exit |
| `--whoareyou` | | — | Print the engine identity as one JSON line, then exit |
| `--config` | `<path>` | — | Read this `config.json` instead of searching for one |
| `--log-level` | `debug\|info\|warn\|error` | debug in debug builds, else info | Lowest level to print |
| `-q`, `--quiet` | | off | Print only errors. Same as `--log-level error` and wins over it |

> [!NOTE]
> `--version`, `--whoareyou`, `--list-outputs`, `--list-transitions` and `--list-properties` print only their result on stdout. Logs are limited to errors while they run.

#### Particles

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--particle-debug`, `--particle-debug-bounds` | | off | Draw particle bounds |
| `--particle-debug-velocity` | | off | Draw particle velocity |
| `--particle-debug-velocity-scale` | `<f>` | 0.05 | Velocity arrow length |
| `--particle-debug-max-particles` | `<n>` | 128 | Max particles drawn |

#### Capture

Take pictures of a wallpaper at chosen times, without a window. See [Capture](capture.md) for examples and the output files.

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--capture` | `<times>` | | Shots at these scene times in seconds, e.g. `0.2,1,3` |
| `--capture-every` | `<s\|frame>` | | Repeat a shot every `s` seconds, or every frame |
| `--capture-from` | `<s>` | 0 | Start of the repeat |
| `--capture-until` | `<s>` | | Stop the repeat at this scene time |
| `--capture-limit` | `<n>` | 100 | Most shots. The run exits when reached |
| `--capture-dir` | `<dir>` | `./captures/<wallpaper>` | Output folder |
| `--capture-size` | `<WxH>` | 1920x1080 | Picture size |
| `--capture-fps` | `<n>` | 60 | Fixed time step of the scene |
| `--capture-dump` | | off | Also save a diagnostics folder for each shot. Debug builds only |
| `--screenshot` | `<path>` | | Take one shot and write it to this exact file |
| `--screenshot-delay` | `<s>` | 0 | Scene time of the `--screenshot` shot |

> [!NOTE]
> Any `--capture` option makes the run headless. It has no window, no audio, no UI and no control socket.

#### Debug builds only

| Option | Value | Default | What it does |
| --- | --- | --- | --- |
| `--layer-size` | `<WxH>` | — | Small test rectangle, e.g. `320x180` |
| `--layer-anchor` | `<edges>` | — | Where the small rectangle sits, e.g. `top-left` |
| `--toggle-debug-ui` | | off | Show or hide the debug panel of the running wallpaper on this output |
| `--disable-effects` | `<pattern>` | — | Turn off effects matching a name (`*/all` = all) |
| `--disable-particles` | | off | Turn off particles |
| `--disable-bloom` | | off | Turn off bloom |
| `--sandbox` | | off | Run the effect sandbox |
| `--no-ui` | | off | Start without the debug UI |

### Config file

The engine reads `config.json` from the working directory or one of its parents. `--config` names a file to read instead. `config.example.json` is a template. Every key is optional. With `--log-level debug`, each resolved option is logged at startup as `OPTIONS <key>=<value> (<source>)`, where the source is `cli`, `config` or `default` (for example `OPTIONS backend=gnome (cli)`).

| Key | Value | Default | What it does |
| --- | --- | --- | --- |
| `engine_path` | `<path>` | auto | Wallpaper Engine install root |
| `default_wallpaper` | `<path>` | — | Wallpaper to open when none is given (`wallpaper_path` also works) |
| `scaling_mode` | `default\|fit\|fill\|stretch` | fit | Same as `--scaling` |
| `parallax_smoothing` | `<seconds>` | 0.1 | Parallax response time |
| `parallax_scale` | `<factor>` | 50.0 | Particle parallax multiplier |
| `transition` | `<name\|none\|random>` | fade | Transition shader (also `0`-`26`) |
| `transition_duration_ms` | `<ms>` | 1000 | Transition length |
| `transition_mode` | `freeze\|continue` | freeze | What the old wallpaper does during the transition |
| `web_transport` | `auto\|dma-buf\|off-screen\|snapshot` | auto | Web frame transport |
| `web_devtools_port` | `<port>` | 9222 | DevTools port |
| `web_devtools_browser` | `<cmd>` | xdg-open | Browser for DevTools |
| `audio_device` | `<name>` | system output | Same as `--audio-device` |
| `volume` | `<n>` | 100 | Same as `--volume` (0-100) |
| `log_level` | `debug\|info\|warn\|error` | debug in debug builds, else info | Same as `--log-level` |
| `pointer` | `auto\|x11\|hyprland\|surface\|evdev` | auto | Same as `--pointer` |
| `backend` | `auto\|layer-shell\|gnome\|window` | auto | Same as `--backend` |
| `screen_root` | `<output>` | — | Same as `-r` / `--screen-root` |
| `layer` | `background\|bottom\|top\|overlay` | background | Same as `--layer` |
| `fps_limit` | `<n>` | 0 | Same as `-f` / `--fps`; `0` follows the display |
| `resolution` | `auto\|native\|WxH` | auto | Same as `--resolution` |
| `downscale` | `off\|auto\|mipmap\|aniso\|box\|lanczos` | auto | Same as `--downscale` |
| `antialias` | `off\|fxaa\|smaa\|msaa2\|msaa4\|msaa8` | off | Same as `--antialias` |

### Environment variables

| Variable | What it does |
| --- | --- |
| `WALLPAPER_ENGINE_PATH` | Wallpaper Engine install root |
| `DEFAULT_WALLPAPER_PATH` or `WALLPAPER_PATH` | Wallpaper to open when none is given |
| `LWE_PLUGIN_DIR` | Extra folder to look for optional feature files in |

## Ignored launcher options

Options from the upstream launcher that this build does not support are accepted and logged as `ignoring unsupported option`. They never become the wallpaper path. The full list with status is in [Compatibility](compatibility.md).

## Hand-off to a running wallpaper

If a wallpaper is already running on the same output, a new launch hands the change to that running instance and exits.

| Step | What happens |
|---|---|
| Switch wallpaper | Uses the `--transition` effect (default `fade`) |
| Property values | Updates live when possible, otherwise reloads the scene |
| Audio, frame cap, visualizer | Updates live |
| Output device change | Reloads, so sounds play on the new output |

### Transition modes

| `--transition` | Effect |
|---|---|
| `fade` (default) | Crossfade |
| `none` | Cuts straight over |
| `random` | Picks one effect per switch |

> [!NOTE]
> Effects use the original transition shaders from your install. If they are missing, the built-in fade is used.

### Property changes

Most `--set-property` changes update the running scene. These reload it:

| Change | Reloads the scene? |
|---|---|
| Turning bloom on or off | Yes |
| Turning the clear color on or off | Yes |
| Script source or animation changes | Yes |
| Combos, textures, or settings added or removed | Yes |
| Any other value change in the list above | No |

For the full list of live settings, see [Features](../dev/features-detail.md).

Pass `--no-control` to start a separate instance instead.

## More

| I want to... | Read |
| --- | --- |
| Let wallpapers follow the mouse everywhere | [Mouse access](../install/mouse-access.md) |
| Take screenshots without a window | [Capture](capture.md) |
