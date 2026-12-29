# Linux Wallpaper Engine

Shows animated wallpapers from Wallpaper Engine on Linux.

> [!TIP]
> For a GUI, consider using [linux-wallpaperengine-gui](https://github.com/AzPepoze/linux-wallpaperengine-gui). It is my GUI for this project.

## What is this?

Wallpaper Engine is a program that shows animated wallpapers. People share their wallpapers as **projects**. This program plays those projects on Linux, so you do not need Windows.

> [!IMPORTANT]
> You need a Wallpaper Engine install for its assets folder. Assets are the files that the wallpapers use, such as fonts and images. Point the program to that folder with `WALLPAPER_ENGINE_PATH`, or with `engine_path` in `config.json`.

## Showcase

<table>
  <tr>
    <th width="50%">Scene</th>
    <th width="50%">Video</th>
  </tr>
  <tr>
    <td><img src="docs/imgs/scene.jpg" alt="Scene wallpaper"></td>
    <td><img src="docs/imgs/video.jpg" alt="Video wallpaper"></td>
  </tr>
  <tr>
    <th width="50%">Web</th>
    <th width="50%">Transition</th>
  </tr>
  <tr>
    <td><img src="docs/imgs/web.jpg" alt="Web wallpaper"></td>
    <td><img src="docs/imgs/transition.jpg" alt="Transition between wallpapers"></td>
  </tr>
  <tr>
    <th width="50%">Preset</th>
    <th width="50%">3D model</th>
  </tr>
  <tr>
    <td><img src="docs/imgs/preset.jpg" alt="Preset wallpaper"></td>
    <td><img src="docs/imgs/3d.jpg" alt="3D model wallpaper"></td>
  </tr>
  <tr>
    <th colspan="2"><a href="docs/usage/usage.md#debug">Debug panel</a></th>
  </tr>
  <tr>
    <td colspan="2"><img src="docs/imgs/debug-ui.jpg" alt="Debug panel over a wallpaper"></td>
  </tr>
</table>

## Words used in this guide

| Word | Meaning |
| --- | --- |
| Wallpaper project | A folder with a `project.json` file, or a `.pkg` file, from Wallpaper Engine |
| Desktop background | The picture behind your windows |
| Wayland, X11 | The two main display systems on Linux |
| Pointer | Your mouse position |

To check which display system you use, run:

```bash
echo $XDG_SESSION_TYPE
```

It prints `wayland` or `x11`.

## Check your desktop

Find your desktop in this table to see if it needs an extra step:

| Desktop | Status | What you need to do |
| --- | --- | --- |
| Hyprland | Works, tested | Nothing |
| GNOME 48-51 | Works with an extension | Follow the [GNOME guide](docs/desktops/gnome.md) |
| KDE Plasma (Wayland), Sway, niri, COSMIC, Wayfire, labwc | Should work, not tested yet | Nothing |
| Openbox, Fluxbox, IceWM | Should work, not tested yet | Nothing |
| i3, bspwm, Awesome, herbstluftwm | May work, not tested yet | Add a rule, see [Platforms](docs/desktops/platforms.md#tier-2-works-with-a-user-rule-or-a-caveat) |
| KDE Plasma (X11), Xfce, Cinnamon, MATE | May work, not tested yet | The wallpaper can cover your desktop icons, see [Platforms](docs/desktops/platforms.md#tier-2-works-with-a-user-rule-or-a-caveat) |

For every other desktop, see [Platforms](docs/desktops/platforms.md).

> [!NOTE]
> Tested it on a desktop marked "not tested yet"? Please [create an issue](https://github.com/AzPepoze/linux-wallpaperengine/issues/new/choose), even if it works fine, so this table can be updated. If you find a problem on any desktop, please create one too.

## Check the libraries you need

Some features need extra libraries. Your install may already bring them, so check only the features you use:

| Feature | Libraries it needs |
| --- | --- |
| Desktop background on Wayland | libwayland-client, libxkbcommon |
| Desktop background on X11 | libXrandr |
| Current song (title, artist, album) in wallpapers | libsystemd |
| Web wallpapers (projects that show a web page) | Qt6 WebEngine |

If a feature does not work, install its libraries with your distro's package manager. The package names can differ a little between distros.

## Install

> [!TIP]
> Prefer your distro's section below if possible.

<details>
<summary><h3>One command (install script)</h3></summary>

Run the install script as your normal user, not as root. It downloads the [latest release](https://github.com/AzPepoze/linux-wallpaperengine/releases/latest) and installs it. It asks for your password when it needs `sudo`:

```bash
curl -fsSL https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main/install/install.sh | bash
```

On Arch with `yay` or `paru`, it asks what to install: the release package, `linux-wallpaperengine-azpepoze-bin` from the AUR, or `linux-wallpaperengine-azpepoze-git` from the AUR.

Otherwise it picks the right file for your distro:

| Distro | What it installs |
| --- | --- |
| Arch and distros based on it | The `.pkg.tar.zst` package, with `pacman` |
| Debian, Ubuntu and distros based on them | The `.deb` package, with `apt-get` |
| Fedora | The `.rpm` package, with `dnf` |
| openSUSE and other distros | The `.tar.gz`, copied into `/usr/local` |

</details>

<details>
<summary><h3>Arch Linux (AUR)</h3></summary>

On Arch and distros based on it, you can install from the AUR, the package collection made by Arch users. Use an AUR helper such as `yay`:

```bash
yay -S linux-wallpaperengine-azpepoze-bin
```

Or with `paru`:

```bash
paru -S linux-wallpaperengine-azpepoze-bin
```

| AUR package | What you get |
| --- | --- |
| [`linux-wallpaperengine-azpepoze-bin`](https://aur.archlinux.org/packages/linux-wallpaperengine-azpepoze-bin) | The latest release, ready to run |
| [`linux-wallpaperengine-azpepoze-git`](https://aur.archlinux.org/packages/linux-wallpaperengine-azpepoze-git) | The newest code, built on your computer |

> [!NOTE]
> `linux-wallpaperengine-git`, without `azpepoze`, is a different project.

If you installed with the script before, remove that package first:

```bash
sudo pacman -R linux-wallpaper-engine
```

</details>

<details>
<summary><h3>Download a file</h3></summary>

Download a file from the [Releases page](https://github.com/AzPepoze/linux-wallpaperengine/releases/latest), then install it:

| File | Distro | Install it with |
| --- | --- | --- |
| `.pkg.tar.zst` | Arch and distros based on it | `sudo pacman -U <file>` |
| `.deb` | Debian, Ubuntu and distros based on them | `sudo apt install ./<file>` |
| `.rpm` | Fedora | `sudo dnf install ./<file>` |
| `.AppImage` | Any distro | Make it runnable with `chmod +x <file>`, then run it |
| `.tar.gz` | Any distro | See [Install](docs/install/install.md) |

`<file>` is the name of the file you downloaded.

</details>

<details>
<summary><h3>Build the newest code</h3></summary>

To build the latest code from `main` instead of the release, add `--git`. The script downloads the code to a temporary folder, installs the libraries it needs (it asks first), builds and installs the program, then deletes the folder:

```bash
curl -fsSL https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main/install/install.sh | bash -s -- --git
```

To build it by hand and pick the build options yourself, follow [Build](docs/dev/build.md).

</details>

### After installing

1. Check that it worked:

   ```bash
   linux-wallpaperengine --version
   ```

   It prints the version, for example `0.3.1`.

2. Run it on a wallpaper. Replace `/path/to/wallpaper` with the folder of the wallpaper project:

   ```bash
   linux-wallpaperengine "/path/to/wallpaper"
   ```

<details>
<summary><h3>GNOME setup</h3></summary>

Turn on the GNOME Shell extension, a small add-on that shows the wallpaper behind your windows. You need GNOME 48-51 and the folder of a wallpaper project.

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

   2. Show the wallpaper on it. Replace `/path/to/wallpaper` with the folder of your wallpaper project, and `<display-name>` with the name of your screen:

      ```bash
      linux-wallpaperengine /path/to/wallpaper -r <display-name>
      ```

   The wallpaper appears behind your windows. Press Ctrl+C in the terminal to stop the test.

If it does not show, see the [GNOME guide](docs/desktops/gnome.md).

### [➜ It works? Start using it](docs/usage/usage.md)

</details>

## Usage

### [➜ Use the GUI](https://github.com/AzPepoze/linux-wallpaperengine-gui)

Pick and apply wallpapers in a window.

### [➜ Use the command line](docs/usage/usage.md)

Every command and option.

## Make your own GUI

This program is not tied to my GUI. You can build your own, and it is welcome here.

Your GUI can ask the program for its options:

```bash
linux-wallpaperengine --help-json
```

It prints every option as JSON: its names, description, default and choices, and the order for a settings page. An option added in a later version is in the list too, so your settings page can show it without a change. See [Info and logs](docs/usage/usage.md#info-and-logs) for what the JSON holds.

## Credits

Some references come from these projects:

| Project | Link |
| --- | --- |
| linux-wallpaperengine by Almamu | [github.com/Almamu/linux-wallpaperengine](https://github.com/Almamu/linux-wallpaperengine) |
| open-wallpaper-engine by waywallen | [github.com/waywallen/open-wallpaper-engine](https://github.com/waywallen/open-wallpaper-engine) |

## More

| I want to... | Read |
| --- | --- |
| Install options, update and remove | [docs/install/install.md](docs/install/install.md) |
| Build from source | [docs/dev/build.md](docs/dev/build.md) |
| Let wallpapers follow the mouse everywhere | [docs/install/mouse-access.md](docs/install/mouse-access.md) |
| Build modes (release and debug) | [docs/dev/build.md](docs/dev/build.md) |
| Cut a release and see what CI builds | [docs/dev/release.md](docs/dev/release.md) |
| Show wallpapers, and every option and config key | [docs/usage/usage.md](docs/usage/usage.md) |
| Build, test and debug the program | [docs/dev/development.md](docs/dev/development.md) |
| Take screenshots without a window | [docs/usage/capture.md](docs/usage/capture.md) |
| See what works and what does not | [docs/dev/features.md](docs/dev/features.md) |
| All compositors and window managers | [Platforms](docs/desktops/platforms.md) |
| GNOME desktop background | [GNOME](docs/desktops/gnome.md) |
| Every scene field, and whether the engine uses it | [docs/dev/scene-schema.md](docs/dev/scene-schema.md) |
| Compare with the upstream launcher | [docs/usage/compatibility.md](docs/usage/compatibility.md) |
| Learn the Wallpaper Engine file formats and behaviour | [docs/dev/wallpaper-engine-knowledge.md](docs/dev/wallpaper-engine-knowledge.md) |

## STONKS!

<div align="center">
  <a href="https://www.star-history.com/#AzPepoze/linux-wallpaperengine&type=date&legend=top-left">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/svg?repos=AzPepoze/linux-wallpaperengine&type=date&theme=dark&legend=top-left" />
      <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/svg?repos=AzPepoze/linux-wallpaperengine&type=date&legend=top-left" />
      <img alt="Star History Chart" src="https://api.star-history.com/svg?repos=AzPepoze/linux-wallpaperengine&type=date&legend=top-left" width="600" />
    </picture>
  </a>
  <br>
  <br>
  <strong>Made by AzPepoze</strong>
</div>
