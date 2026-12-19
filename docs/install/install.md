# Install

Back to the [README](../../README.md).

There is no release yet, so you build the program from source. Pick one of the two ways below.

> [!IMPORTANT]
> The program also needs a Wallpaper Engine install for its **assets** folder. Assets are the files that wallpapers use, such as fonts and images. You can point the program to that folder later (see [Options](../usage/options.md)).

## Way 1: Install script (easiest)

With `--build`, the script finds your distro, installs the libraries, builds the program from this checkout and installs it to `/usr/local`.

Without `--build`, the script downloads the latest release instead and installs that. There is no release yet, so use `--build` for now. See [Install a release](#install-a-release) for what it installs.

- Arch, Debian, Ubuntu, Fedora, openSUSE and distros based on them: the script installs everything.
- Any other distro: the script checks your libraries. If some are missing, it prints their names and stops. See [Other distros](#other-distros).

1. Install git, if you don't have it yet. For example on Ubuntu:

   ```bash
   sudo apt install git
   ```

2. Get the source code:

   ```bash
   git clone --recurse-submodules https://github.com/AzPepoze/linux-wallpaperengine.git
   ```

   ```bash
   cd linux-wallpaperengine
   ```

3. Run the script as your normal user, not as root. It asks for your password when it needs `sudo`:

   ```bash
   ./install/install.sh --build
   ```

   To install somewhere else, add `--prefix`:

   ```bash
   ./install/install.sh --build --prefix ~/.local
   ```

4. Run the program on a wallpaper:

   ```bash
   linux-wallpaperengine "/path/to/wallpaper"
   ```

> [!NOTE]
> The first build can take a while. If your distro has no Slang package (in this list, only Arch has one), xmake builds Slang from source the first time.

## Way 2: By hand

### Step 1: Install the libraries

Open the part for your distro.

<details>
<summary><b>Arch Linux</b> and distros based on it</summary>

`pacman` is the Arch package manager. This installs everything, Slang and xmake included:

```bash
sudo pacman -S --needed \
    xmake clang lld pkgconf git cmake \
    vulkan-icd-loader shader-slang \
    libx11 libxcursor libxi \
    ffmpeg libva libdrm \
    wayland wayland-protocols libxkbcommon \
    systemd libxrandr qt6-webengine
```

You also need a graphics driver for your card. Install the one that matches it:

```bash
sudo pacman -S --needed vulkan-radeon     # AMD
```

```bash
sudo pacman -S --needed vulkan-intel      # Intel
```

```bash
sudo pacman -S --needed nvidia-utils      # NVIDIA
```

Optional extras:

```bash
sudo pacman -S --needed libva-mesa-driver   # hardware video decoding (AMD, Intel)
```

```bash
sudo pacman -S --needed libpulse            # sound output
```

> [!TIP]
> Arch also has a PKGBUILD, so pacman can track the install. In any empty folder:
>
> ```bash
> curl -L -O https://raw.githubusercontent.com/AzPepoze/linux-wallpaperengine/main/packaging/arch/PKGBUILD
> ```
>
> ```bash
> makepkg -si
> ```
>
> That builds and installs everything. Skip the rest of this page.

</details>

<details>
<summary><b>Debian, Ubuntu</b> and distros based on them</summary>

1. Install the build tools and libraries:

   ```bash
   sudo apt update
   ```

   ```bash
   sudo apt install build-essential clang lld pkg-config git cmake curl \
       libvulkan-dev libx11-dev libxcursor-dev libxi-dev \
       libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev \
       libva-dev libdrm-dev \
       libwayland-dev wayland-protocols libxkbcommon-dev \
       libsystemd-dev libxrandr-dev qt6-webengine-dev
   ```

2. Install xmake.

   **Ubuntu** and distros based on it: add the xmake PPA, then install:

   ```bash
   sudo apt install software-properties-common
   ```

   ```bash
   sudo add-apt-repository ppa:xmake-io/xmake
   ```

   ```bash
   sudo apt install xmake
   ```

   **Debian:**

   ```bash
   sudo apt install xmake
   ```

   If apt can't find `xmake` (older Debian), use the official installer, then open a new terminal:

   ```bash
   curl -fsSL https://xmake.io/shget.text | bash
   ```

You don't install Slang yourself. xmake builds it in Step 3.

</details>

<details>
<summary><b>Fedora</b></summary>

1. Pick your FFmpeg. Fedora's own FFmpeg leaves out H.264 and HEVC, so some video wallpapers may not play.

   **Full video support:** turn on RPM Fusion (an extra software source), then install its FFmpeg:

   ```bash
   sudo dnf install \
       https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm \
       https://mirrors.rpmfusion.org/nonfree/fedora/rpmfusion-nonfree-release-$(rpm -E %fedora).noarch.rpm
   ```

   ```bash
   sudo dnf install ffmpeg-devel
   ```

   **Fedora only, no extra source:**

   ```bash
   sudo dnf install ffmpeg-free-devel
   ```

2. Install the build tools, the other libraries and xmake:

   ```bash
   sudo dnf install gcc-c++ clang lld git pkgconf-pkg-config cmake curl xmake \
       vulkan-loader-devel \
       libX11-devel libXcursor-devel libXi-devel \
       libva-devel libdrm-devel \
       wayland-devel wayland-protocols-devel libxkbcommon-devel \
       systemd-devel libXrandr-devel qt6-qtwebengine-devel
   ```

You don't install Slang yourself. xmake builds it in Step 3.

</details>

<details>
<summary><b>openSUSE</b> Tumbleweed and Leap</summary>

1. Install the build tools and libraries:

   ```bash
   sudo zypper install gcc-c++ clang lld git pkgconf-pkg-config cmake curl \
       vulkan-devel \
       libX11-devel libXcursor-devel libXi-devel \
       libva-devel libdrm-devel \
       wayland-devel wayland-protocols-devel libxkbcommon-devel \
       systemd-devel libXrandr-devel \
       qt6-webenginewidgets-devel qt6-webenginequick-devel
   ```

2. Install FFmpeg. openSUSE names its FFmpeg packages by version (`ffmpeg-7-...`, `ffmpeg-8-...`). List them:

   ```bash
   zypper search libavcodec-devel
   ```

   Pick the highest number in the `ffmpeg-N-libavcodec-devel` names, and skip the `-mini-` ones. For example, with `9`:

   ```bash
   sudo zypper install ffmpeg-9-libavcodec-devel ffmpeg-9-libavformat-devel \
       ffmpeg-9-libavutil-devel ffmpeg-9-libswscale-devel ffmpeg-9-libswresample-devel
   ```

   openSUSE's FFmpeg leaves out H.264 and HEVC, so some video wallpapers may not play. For full codecs, add Packman as shown on the [openSUSE wiki](https://en.opensuse.org/Additional_package_repositories).

3. Install xmake. Try zypper first:

   ```bash
   sudo zypper install xmake
   ```

   If zypper can't find it (it was not in Tumbleweed's main repository when this was written), use the official installer, then open a new terminal:

   ```bash
   curl -fsSL https://xmake.io/shget.text | bash
   ```

You don't install Slang yourself. xmake builds it in Step 3.

</details>

<details id="other-distros">
<summary><b>Other distros</b> (Void, Alpine, Gentoo, NixOS, ...)</summary>

Install packages that give you these commands and libraries. Library names below are **pkg-config names**, which are the same on every distro. Most package managers can search by them, or by the file `<name>.pc`.

Commands:

| Command | What it is |
| --- | --- |
| `clang++` | The C++20 compiler (Clang) the build uses |
| `ld.lld` | The linker (LLD) the release build uses |
| `g++` | GCC. Clang uses its C++ standard library (libstdc++) |
| `pkg-config` | Finds libraries (pkg-config or pkgconf) |
| `git` | Gets the source code |
| `cmake` | Builds Slang if your distro has no Slang package |
| `curl` | Downloads xmake |

Libraries (needed):

| pkg-config name | What it is |
| --- | --- |
| `vulkan` | Vulkan loader |
| `x11`, `xcursor`, `xi` | X11 window, cursor and input |
| `libavformat`, `libavcodec`, `libavutil`, `libswscale`, `libswresample` | FFmpeg |
| `libva`, `libva-drm` | VA-API video decoding |
| `libdrm` | Direct Rendering Manager |

Libraries (optional, one feature each):

| pkg-config name | Feature |
| --- | --- |
| `wayland-client`, `wayland-protocols`, `xkbcommon` | Desktop background on Wayland |
| `xrandr` | Desktop window on X11 |
| `libsystemd` | Current song info |
| `Qt6WebEngineWidgets`, `Qt6WebEngineQuick` | Web wallpapers |

To check one library, put its name after `--exists`:

```bash
pkg-config --exists vulkan && echo found
```

Install xmake with the official installer, then open a new terminal:

```bash
curl -fsSL https://xmake.io/shget.text | bash
```

If your distro has a Slang package that puts `slang-com-ptr.h` in the usual include folders, xmake uses it. If not, xmake builds Slang in Step 3.

</details>

You also need a Vulkan driver for your graphics card. Most desktop installs already have one.

### Step 2: Get the source code

The `--recurse-submodules` part also downloads a small folder the Wayland feature needs:

```bash
git clone --recurse-submodules https://github.com/AzPepoze/linux-wallpaperengine.git
```

```bash
cd linux-wallpaperengine
```

Run every command below in this `linux-wallpaperengine` folder.

### Step 3: Build

1. Pick the release mode. This only saves the setting:

   ```bash
   xmake f -m release
   ```

   xmake may ask to download a few small libraries. Answer `y`.

2. Compile. This can take a few minutes:

   ```bash
   xmake
   ```

   If your distro has no Slang package, this first build also builds Slang from source. That adds extra time once.

The program is now in `bin/release/`.

### Step 4: Try it

Run the program straight from the build folder:

```bash
./bin/release/linux-wallpaperengine "/path/to/wallpaper"
```

Replace `/path/to/wallpaper` with the folder of a wallpaper project. Stop it with Ctrl+C.

### Step 5: Install

This copies the program to `/usr/local`, so you can run it from anywhere. xmake asks for your password:

```bash
xmake install --admin -o /usr/local
```

### Step 6: Run it

```bash
linux-wallpaperengine "/path/to/wallpaper"
```

## Install a release

Use this once a release is published. There is no release yet, so for now build from source. The script asks for your password when it needs `sudo`. Run it as your normal user:

```bash
./install/install.sh
```

The script picks what to install by your distro:

| Distro | What it installs | How to remove it |
| --- | --- | --- |
| Arch and distros based on it | The release's native package, with `pacman` | `sudo pacman -R linux-wallpaper-engine` |
| Debian, Ubuntu and distros based on them | The release's native package, with `apt-get` | `sudo apt remove linux-wallpaperengine` |
| Fedora | The release's native package, with `dnf` | `sudo dnf remove linux-wallpaperengine` |
| openSUSE and other distros | The release's `.tar.gz`, copied into `<prefix>` | Delete the files, see below |

The native package also brings in its libraries. The package manager installs them for you.

To install the `.tar.gz` on Arch, Debian, Ubuntu or Fedora too, add `--prefix`:

```bash
./install/install.sh --prefix ~/.local
```

The `.tar.gz` copies these files into `<prefix>`. `<prefix>` is `/usr/local` unless you pick another one:

| File | Where |
| --- | --- |
| `linux-wallpaperengine`, `linux-wallpaperengine-webrender` | `<prefix>/bin/` |
| Feature files (`libwayland.so`, `libx11.so`, `libmpris.so`) | `<prefix>/lib/linux-wallpaperengine/` |

To remove a `.tar.gz` install, delete those files. For the default `/usr/local` prefix:

```bash
sudo rm -r /usr/local/bin/linux-wallpaperengine /usr/local/bin/linux-wallpaperengine-webrender /usr/local/lib/linux-wallpaperengine
```

## Tested on

| Distro | Status |
| --- | --- |
| Arch Linux | Tested on a real machine |
| Debian, Ubuntu, Fedora, openSUSE | Package names checked against each distro's package lists. Install not run yet |
| Other distros | Not tested |

## After installing

| I want to... | Read |
| --- | --- |
| Let wallpapers follow the mouse everywhere (KDE, GNOME on Wayland) | [Mouse access](mouse-access.md) |
| Use it as the desktop background on GNOME | [GNOME](../desktops/gnome.md) |
| See every option | [Options](../usage/options.md) |
| Debug builds and developer tools | [Build](../dev/build.md) |

## What gets installed

| Group | Libraries | What it is for |
| --- | --- | --- |
| Build tools | xmake, GCC or Clang, pkg-config, git, cmake | Turn the source code into a program |
| Graphics | Vulkan loader and a Vulkan driver | Draw the wallpaper on your graphics card |
| Video | FFmpeg, VA-API, libdrm | Play video wallpapers |
| Shaders | Slang | Compile the small programs that draw each effect |
| Windows | libX11, libXcursor, libXi | Open the window and read the keyboard and mouse |

The installed files:

| File | Where |
| --- | --- |
| `linux-wallpaperengine`, `linux-wallpaperengine-webrender` | `<prefix>/bin/` |
| Feature files (`libwayland.so`, `libx11.so`, `libmpris.so`) | `<prefix>/lib/linux-wallpaperengine/` |

`<prefix>` is `/usr/local` unless you picked another one.
