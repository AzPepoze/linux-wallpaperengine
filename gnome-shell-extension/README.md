# Linux Wallpaper Engine (GNOME extension)

Shows linux-wallpaperengine GNOME-mode windows as the desktop background.

GNOME on Wayland has no layer-shell protocol, so a normal window cannot sit
behind the desktop icons. This extension runs inside GNOME Shell: it finds
the engine window by its title marker (`lwe-gnome::...`), minimizes it, and
clones its actor into the shell background actor. The clone is what you see
as the wallpaper.

## Install

```sh
mkdir -p ~/.local/share/gnome-shell/extensions
cp -r gnome-shell-extension/lwe-gnome@azpepoze \
    ~/.local/share/gnome-shell/extensions/lwe-gnome@azpepoze
gnome-extensions enable lwe-gnome@azpepoze
```

On Wayland, log out and back in after installing, then enable the extension.

## Usage

```sh
linux-wallpaperengine <path> -r <output>   # auto mode picks GNOME on GNOME sessions
linux-wallpaperengine <path> --backend gnome
```

## Requirements and limitations

- GNOME Shell 48-51.
- The engine window is an X11/XWayland client, so Wayland sessions need
  XWayland enabled (the default). Without it the window never appears and
  there is nothing for the extension to adopt.
- The fullscreen window lands on the primary output. A named `-r` output is
  carried in the window title for the extension and future work.
- Multiple monitors in one process stay unsupported (engine-wide limit).
- This extension runs inside `gnome-shell`, so a bug in it can take down
  your session. It is deliberately small and defensive (every path is
  guarded), but disable it if you see problems:
  `gnome-extensions disable lwe-gnome@azpepoze`.
