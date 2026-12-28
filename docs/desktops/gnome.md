# GNOME

Show a wallpaper behind your windows on GNOME. A small add-on for GNOME, called a GNOME Shell extension, puts it there. You need:

- GNOME 48, 49, 50 or 51
- XWayland, which GNOME turns on by default
- The program, installed (see [Install](../install/install.md))
- The folder of a wallpaper project

For other desktops, see [Platforms](platforms.md). Back to the [README](../../README.md).

1. **Install the extension**

   ```bash
   linux-wallpaperengine --install-gnome-support
   ```

   It prints `Log out and log back in`.

2. **Log out and log back in**

   GNOME loads new extensions only when you log in.

3. **Test that it works**

   1. Find the name of your screen:

      ```bash
      linux-wallpaperengine --list-outputs
      ```

   2. Show the wallpaper on it:

      ```bash
      linux-wallpaperengine /path/to/wallpaper -r <display-name>
      ```

   Replace `/path/to/wallpaper` with the folder of your wallpaper project, and `<display-name>` with the name of your screen. The wallpaper appears behind your windows. Press Ctrl+C in the terminal to stop the test.

## [➜ It works? Start using it](../usage/usage.md)

Mute the sound, change wallpaper settings, switch wallpapers, and more.

## Common problems

<details>
<summary><h3>The wallpaper does not show</h3></summary>

1. **Check that the extension is on**

   ```bash
   gnome-extensions show lwe-gnome@azpepoze
   ```

   If it is off, turn it on, then log out and log back in:

   ```bash
   gnome-extensions enable lwe-gnome@azpepoze
   ```

2. **Read the log**

   ```bash
   linux-wallpaperengine /path/to/wallpaper -r <display-name> --log-level debug
   ```

   Look for lines with `[GNOME]`. If there is no line that says `using GNOME extension window`, the program did not use the extension. See "GNOME is not detected" below.

</details>

<details>
<summary><h3>GNOME is not detected</h3></summary>

1. **Check your session**

   ```bash
   echo $XDG_CURRENT_DESKTOP
   ```

   It should print `GNOME`. Names like `Ubuntu:GNOME` also count.

2. **Use the extension anyway**

   If it prints something else, for example in a custom session, add `--backend gnome`:

   ```bash
   linux-wallpaperengine /path/to/wallpaper -r <display-name> --backend gnome
   ```

   Or set it once in `config.json`:

   ```json
   {
     "backend": "gnome"
   }
   ```

</details>

## More about it

<details>
<summary><h3>Turn the extension off</h3></summary>

```bash
gnome-extensions disable lwe-gnome@azpepoze
```

</details>

<details>
<summary><h3>Update the extension</h3></summary>

You don't need to do anything. When you show a wallpaper on GNOME, the program installs the extension if it is missing, and updates it if the program has a newer one.

After an update it prints `Updated the GNOME Shell extension`. Log out and log back in to use the new one.

</details>

<details>
<summary><h3>Why GNOME needs an extension</h3></summary>

Mutter is the part of GNOME that draws your windows. It has no layer-shell, the feature other desktops use to put a wallpaper behind windows. The GNOME developers chose extensions as the way to do this.

The program opens a fullscreen window. The extension finds that window and copies it into the background, behind your windows and below the desktop icons. In this version the window is an X11 window, so a Wayland session needs XWayland to show it.

| Files | Where |
| --- | --- |
| The copy that comes with the program | `<prefix>/share/linux-wallpaperengine/compositors/gnome/` |
| Your installed copy | `~/.local/share/gnome-shell/extensions/lwe-gnome@azpepoze` |

`<prefix>` is the folder the program was installed into, for example `/usr`.

</details>

<details>
<summary><h3>Limits</h3></summary>

- The wallpaper shows on your main screen, even if you give another name with `-r`.
- One running program shows one wallpaper. It can't cover several screens by itself.
- The automatic tests have no GNOME, so they do not cover a real GNOME session.

</details>

## More

| I want to... | Read |
| --- | --- |
| See every desktop | [Platforms](platforms.md) |
| See what works, per feature | [Features](../dev/features.md) |
| See every option | [Usage](../usage/usage.md) |
