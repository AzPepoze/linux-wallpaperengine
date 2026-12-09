# GNOME

Back to the [README](../README.md).

This guide shows a wallpaper as the desktop background on GNOME. For other desktops, see [Platforms](platforms.md).

## Why an extension is needed

Mutter is the GNOME compositor. It has no layer-shell support, and upstream has decided that shell extensions are the way to add a background like this.

So this project ships a small GNOME Shell extension. The extension finds this program's fullscreen window and clones it into the background, behind your windows and below the desktop icons.

## Requirements

- GNOME 48, 49, 50 or 51
- XWayland enabled on a Wayland session. It is enabled by default. In this version the engine window is an X11 / XWayland client, so a Wayland session needs XWayland to show it

## Install the extension

Copy the extension folder into your local extensions folder:

```bash
cp -r gnome-shell-extension/lwe-gnome@azpepoze ~/.local/share/gnome-shell/extensions/
gnome-extensions enable lwe-gnome@azpepoze
```

Then log out and log back in. GNOME Shell loads extensions at login.

## Run it

On GNOME, the program detects the GNOME session and uses the extension window by itself:

```bash
linux-wallpaperengine /path/to/wallpaper -r <output>
```

Replace `<output>` with your screen name, and `/path/to/wallpaper` with the folder of the wallpaper project.

To force this backend, use `--backend gnome`:

```bash
linux-wallpaperengine /path/to/wallpaper -r <output> --backend gnome
```

Or set it in `config.json`:

```json
{
  "backend": "gnome"
}
```

See [Options](options.md) for all backends.

## Limits

- The fullscreen window lands on the primary (main) output. The output name from `-r` is carried in the window title, ready for future multi-monitor work.
- One wallpaper process per output, as on other desktops. Multi-monitor in one process is not supported.
- This path is unverified in CI. The test system has no GNOME Shell, so a real GNOME session has not been tested there.

## Troubleshooting

- Is the extension enabled? Run `gnome-extensions show lwe-gnome@azpepoze`. If it is off, run `gnome-extensions enable lwe-gnome@azpepoze` and log in again.
- Does the log have a `[GNOME]` line? That line says the GNOME backend was picked. Without it, the program did not use this backend.
- Is this a GNOME session? Run `echo $XDG_CURRENT_DESKTOP`. It should print `GNOME` (names like `Ubuntu:GNOME` also count).
- Still stuck? Run again with `--log-level debug` and read the `[GNOME]` lines. See [Options](options.md).

## More

- [Platforms](platforms.md): every compositor and window manager, by tier
- [Features](features.md): what works, per feature
- [Options](options.md): `--backend` and the other options
