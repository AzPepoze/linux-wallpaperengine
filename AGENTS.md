# Working on this repo

For coding agents. People start with [CONTRIBUTING.md](CONTRIBUTING.md).

## Read first

- [docs/dev/development.md](docs/dev/development.md): get the source, run, test, debug options.
- [docs/dev/build.md](docs/dev/build.md): build modes and options.
- [docs/dev/features.md](docs/dev/features.md): what is supported. Details: [docs/dev/features-detail.md](docs/dev/features-detail.md).
- [docs/dev/release.md](docs/dev/release.md): what CI builds and how to cut a release.

## Branches

- Pull requests go into `dev`, never `main`.

## Commands

| Command | What it does |
|---|---|
| `xmake f -m debug`, then `xmake` | Debug build, in `bin/debug/` |
| `xmake test` | Unit tests |
| `xmake check` | Static analysis (cppcheck) |
| `xmake format` | Format the source |

## Tools for agents

- `.agents/wallpaper-sweep/wallpaper_sweep.py` captures every wallpaper in a folder and writes `report.json`, `report.md` and `contact-sheet.png`. Needs a debug build, or `--binary`. The metrics and contact sheet need Python with numpy and Pillow.

  ```bash
  python3 .agents/wallpaper-sweep/wallpaper_sweep.py --root <wallpapers-dir> --assets-dir <wallpaper-engine-dir> --out <output-dir>
  ```

- `.agents/wallpaper-run/wallpaper-run.sh` runs a wallpaper in a small rectangle on the real Hyprland desktop, then takes screenshots, compares them, and measures CPU. Your own wallpapers are not touched. See [.agents/wallpaper-run/README.md](.agents/wallpaper-run/README.md).

  ```bash
  .agents/wallpaper-run/wallpaper-run.sh start <wallpaper-dir>
  ```

## Generated files

- `docs/dev/scene-schema.md` comes from `utils/scene_schema_audit.py`. Never edit it by hand.
