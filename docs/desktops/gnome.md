# GNOME

Back to the [README](../../README.md).

This guide shows a wallpaper as the desktop background on GNOME. For other desktops, see [Platforms](platforms.md).

## Why an extension is needed

Mutter is the GNOME compositor. It has no layer-shell support, and upstream has decided that shell extensions are the way to add a background like this.

So this project ships a small GNOME Shell extension in `install/gnome/`. The extension finds this program's fullscreen window and clones it into the background, behind your windows and below the desktop icons.

## Requirements

- GNOME 48, 49, 50 or 51
- XWayland enabled on a Wayland session. It is enabled by default. In this version the engine window is an X11 / XWayland client, so a Wayland session needs XWayland to show it
- The program itself, installed. See [Install](../install/install.md)

## Step 1: Install the extension

Run these in the project folder.

1. Make the extensions folder, if it is not there yet:

   ```bash
   mkdir -p ~/.local/share/gnome-shell/extensions
   ```

2. Copy the extension into it:

   ```bash
   cp -r install/gnome/lwe-gnome@azpepoze ~/.local/share/gnome-shell/extensions/
   ```

3. Log out and log back in. GNOME Shell loads new extensions at login.

4. Turn the extension on:

   ```bash
   gnome-extensions enable lwe-gnome@azpepoze
   ```

## Step 2: Run it

On GNOME, the program detects the GNOME session and uses the extension window by itself:

```bash
linux-wallpaperengine /path/to/wallpaper -r <output>
```

Replace `<output>` with your screen name, and `/path/to/wallpaper` with the folder of the wallpaper project.

To list the screen names:

```bash
linux-wallpaperengine --list-outputs
```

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

See [Options](../usage/options.md) for all backends.

## Turn it off

If the extension causes problems, turn it off:

```bash
gnome-extensions disable lwe-gnome@azpepoze
```

## Troubleshooting

1. Is the extension on? Check it:

   ```bash
   gnome-extensions show lwe-gnome@azpepoze
   ```

   If it is off, run the enable command from Step 1, then log in again.

2. Is this a GNOME session? Check it:

   ```bash
   echo $XDG_CURRENT_DESKTOP
   ```

   It should print `GNOME` (names like `Ubuntu:GNOME` also count).

3. Does the log have a `[GNOME]` line? That line says the GNOME backend was picked. Without it, the program did not use this backend.

4. Still stuck? Run again with debug logs and read the `[GNOME]` lines:

   ```bash
   linux-wallpaperengine /path/to/wallpaper -r <output> --log-level debug
   ```

## Limits

- The fullscreen window lands on the primary (main) output. The output name from `-r` is carried in the window title, ready for future multi-monitor work.
- One wallpaper process per output, as on other desktops. Multi-monitor in one process is not supported.
- This path is unverified in CI. The test system has no GNOME Shell, so a real GNOME session has not been tested there.

## More

- [Platforms](platforms.md): every compositor and window manager, by tier
- [Features](../dev/features.md): what works, per feature
- [Options](../usage/options.md): `--backend` and the other options
