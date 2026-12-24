# Install

Back to the [README](../../README.md).

This page is for people who want to install a release of the program, update it, or remove it. You need a terminal and `curl`.

> [!IMPORTANT]
> The program also needs a Wallpaper Engine install for its **assets** folder. Assets are the files that wallpapers use, such as fonts and images. You can point the program to that folder later (see [Usage](../usage/usage.md)).

## Arch Linux (AUR)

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

## Install with the script

1. Run the script as your normal user, not as root. It installs the [latest release](https://github.com/AzPepoze/linux-wallpaperengine/releases/latest) and asks for your password when it needs `sudo`:

   ```bash
   curl -fsSL https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main/install/install.sh | bash
   ```

   The script picks what to install by your distro:

   | Distro | What it installs | How to remove it |
   | --- | --- | --- |
   | Arch and distros based on it | The release's native package, with `pacman` | `sudo pacman -R linux-wallpaper-engine` |
   | Debian, Ubuntu and distros based on them | The release's native package, with `apt-get` | `sudo apt remove linux-wallpaperengine` |
   | Fedora | The release's native package, with `dnf` | `sudo dnf remove linux-wallpaperengine` |
   | openSUSE and other distros | The release's `.tar.gz`, copied into `<prefix>` | Delete the files, see [Remove a .tar.gz install](#remove-a-targz-install) |

   The native package also brings in its libraries. The package manager installs them for you.

2. Check that it worked:

   ```bash
   linux-wallpaperengine --version
   ```

   It prints the version, for example `0.2.0`.

3. Run the program on a wallpaper:

   ```bash
   linux-wallpaperengine "/path/to/wallpaper"
   ```

4. On GNOME only: the program installs its GNOME Shell extension by itself. When it prints `Log out and log back in`, do that, then run the program again. See [GNOME](../desktops/gnome.md).

To update, run the same script again.

## Script options

Add options after `bash -s --`. For example:

```bash
curl -fsSL https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main/install/install.sh | bash -s -- --prefix ~/.local
```

| Option | What it does |
| --- | --- |
| `--prefix <folder>` | Installs the `.tar.gz` into `<folder>` instead of `/usr/local`, on every distro |
| `--git` | Builds the newest code from `main` instead of the release. The script downloads the code to a temporary folder, installs the libraries it needs, builds and installs the program, then deletes the folder |
| `--yes` | With `--git`: installs missing libraries without asking first |

> [!NOTE]
> With `--git`, the first build can take a while. If your distro has no Slang package, xmake builds Slang from source the first time.

## The .tar.gz files

The `.tar.gz` copies these files into `<prefix>`. `<prefix>` is `/usr/local` unless you pick another one:

| File | Where |
| --- | --- |
| `linux-wallpaperengine`, `linux-wallpaperengine-webrender` | `<prefix>/bin/` |
| Feature files (`libwayland.so`, `libx11.so`, `libmpris.so`) | `<prefix>/lib/linux-wallpaperengine/` |
| The GNOME Shell extension | `<prefix>/share/linux-wallpaperengine/compositors/gnome/` |

### Remove a .tar.gz install

Delete those files. For the default `/usr/local` prefix:

```bash
sudo rm -r /usr/local/bin/linux-wallpaperengine /usr/local/bin/linux-wallpaperengine-webrender /usr/local/lib/linux-wallpaperengine /usr/local/share/linux-wallpaperengine
```

## Tested on

| Distro | Status |
| --- | --- |
| Arch Linux | Tested on a real machine |
| Debian, Ubuntu, Fedora, openSUSE | Not tested yet |
| Other distros | Not tested |

## Stuck?

| Problem | What to do |
| --- | --- |
| `No release is published yet` | No release exists yet. Use `--git` to build it from source |
| `linux-wallpaperengine: command not found` after a `--prefix` install | Add `<prefix>/bin` to your `PATH`, then open a new terminal |
| `Missing libraries were not installed` with `--git` | Install the libraries the script listed, then run it again |

## After installing

| I want to... | Read |
| --- | --- |
| Let wallpapers follow the mouse everywhere (KDE, GNOME on Wayland) | [Mouse access](mouse-access.md) |
| Use it as the desktop background on GNOME | [GNOME](../desktops/gnome.md) |
| See every option | [Usage](../usage/usage.md) |
| Build it from source by hand | [Build](../dev/build.md) |
