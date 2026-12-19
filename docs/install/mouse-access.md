# Mouse access (optional)

Back to the [README](../../README.md).

Wallpapers can react to the mouse, even when the mouse is over another window. Linux blocks programs from reading the mouse this way by default. This page gives your user permission to read **mice only**, not keyboards.

## Do you need this?

| Your desktop | Needed? |
| --- | --- |
| X11 | **No** |
| Hyprland | **No** |
| KDE Plasma (Wayland) | **Yes**, if you want the mouse followed everywhere |
| GNOME (Wayland) | **Yes**, if you want the mouse followed everywhere |

On X11 and Hyprland the program reads the mouse position directly from the desktop. On KDE and GNOME, the mouse is followed only with this step. Without it, the mouse only works over the wallpaper itself.

On GNOME, use the GNOME Shell extension for the desktop background (see [GNOME](../desktops/gnome.md) and [Platforms](../desktops/platforms.md)). On a GNOME X11 session, a normal window or the X11 desktop window may partially work (Tier 2 in Platforms).

## Steps

1. Save a small rule file. The rule says: give the logged-in user access to devices that are mice.

   ```bash
   sudo tee /etc/udev/rules.d/70-lwe-mouse.rules <<< 'SUBSYSTEM=="input", KERNEL=="event*", ENV{ID_INPUT_MOUSE}=="1", TAG+="uaccess"'
   ```

2. Tell the system to read the new rule now:

   ```bash
   sudo udevadm control --reload && sudo udevadm trigger --subsystem-match=input
   ```

3. If the mouse still cannot be read, log out and back in.

## Other option

Add your user to the `input` group, then log in again. This also lets your user read every keyboard, so the rule above is safer.

```bash
sudo usermod -aG input $USER
```
