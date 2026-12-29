# wallpaper-run

Runs the wallpaper engine in a small rectangle on your real desktop, so an agent can look at it and test it. Your own wallpapers and settings are not touched: the engine gets a private runtime folder, so its control socket cannot reach them.

Needs Hyprland on Wayland, `grim`, `hyprctl`, `jq`, Python 3 with Pillow and numpy, and a build: `bin/release` or `bin/debug`. Use a debug build, or one that has `--debug` or `--debug-layer-size` in `--help`.

A new git worktree has an empty `third_party/wlr-protocols` folder. Without it the engine cannot draw a layer, so run `git submodule update --init` once in the worktree first.

## Usage

```bash
.agents/wallpaper-run/wallpaper-run.sh start [options] <wallpaper> [-- engine args]
.agents/wallpaper-run/wallpaper-run.sh control <engine args>
.agents/wallpaper-run/wallpaper-run.sh shot FILE.png
.agents/wallpaper-run/wallpaper-run.sh same A.png B.png
.agents/wallpaper-run/wallpaper-run.sh cpu [SECONDS]
.agents/wallpaper-run/wallpaper-run.sh logs
.agents/wallpaper-run/wallpaper-run.sh status
.agents/wallpaper-run/wallpaper-run.sh stop
```

`<wallpaper>` is a wallpaper folder (or a video file). `<engine args>` are extra options for the engine. Run `control --version` to see the version.

## start options

| Option | Default | Description |
|---|---|---|
| `--binary PATH` | newest of `bin/release` and `bin/debug` | Engine binary to run |
| `--size WxH` | `480x270` | Rectangle size in logical pixels |
| `--name NAME` | `default` | Run name; letters, digits, `.`, `_`, `-` |
| `--sound` | off (`--volume 0`) | Play sound |
| `--limit SECONDS` | `120` | The engine is killed after this many seconds |
| `--assets-dir PATH` | for a Steam workshop item, the `common/wallpaper_engine` folder of the same Steam library, if it exists; else the engine searches | Wallpaper Engine install folder |

## Steps

1. **Start a wallpaper.** Run `start` with the wallpaper folder. The command returns when the control socket exists and the engine logged that it is initialized. It fails, stops the engine and prints the log if the engine cannot draw a layer.
2. **Take shots.** Run `shot FILE.png` to save the rectangle as a PNG. The file is in physical pixels, so a 480x270 rectangle at scale 1.2 saves as 576x324.
3. **Compare shots.** Run `same A.png B.png`. It exits 0 when the pixels are equal, 1 when they differ, and prints how many differ.
4. **Check CPU.** Run `cpu 3` to see the CPU percent of the engine and its child processes over 3 seconds.
5. **Stop.** Run `stop`. It stops only the engine it started, and prints that no process is left.

Every command prints its wall time to stderr.

## Common problems

- **"no layer surface"**: the engine ran in a window. Check the `Desktop layer unavailable` line in `logs`; usually the worktree has no `third_party/wlr-protocols` (see above).
- **"Wallpaper Engine assets not found"**: pass `--assets-dir` with the Wallpaper Engine install folder.
- **"this build cannot draw a small rectangle"**: use a debug build.
- **"run NAME is still running"**: run `stop` first, or use another `--name`.
