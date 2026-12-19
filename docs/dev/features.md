# Features

Back to the [README](../../README.md).

This page lists the features of Wallpaper Engine, and which ones this project supports. For each item, see [Feature details](features-detail.md).

- [x] = supported
- [x] Name (Partial) = supported for many cases, with some parts missing
- [ ] = not yet

## Wallpaper Engine features

- [x] Wallpaper types (Partial)
  - [x] Scene wallpapers (Partial)
    - [x] Image, text, particle and sound layers
    - [x] Effects and camera parallax
    - [x] Static 3D model objects (Partial)
    - [ ] Light layers and skinned 3D models
  - [x] Video wallpapers (Partial)
    - [x] mp4, webm, mkv and more
    - [x] Hardware video decoding
    - [ ] Live video property edits
  - [x] Web wallpapers (Partial)
    - [x] Needs the web feature (Qt6 WebEngine)
  - [ ] Application wallpapers
- [x] Layers (Partial)
  - [x] Image layers (Partial)
    - [x] Size, position, scale, rotation around one axis, alpha, tint
    - [ ] Rotation around the other two axes
  - [x] Text layers (Partial)
    - [x] Fonts, size, color, alignment
    - [ ] Anchoring to screen edges
  - [x] Sound layers
    - [x] Single, loop and random playback
- [x] Effects and shaders (Partial)
  - [x] Most common effects work
  - [ ] Some effects fail to compile
- [x] Bloom and HDR (Partial)
  - [x] Bloom
  - [ ] Some HDR variants
- [x] Camera (Partial)
  - [x] Parallax
  - [x] Shake
  - [x] Zoom
  - [x] Perspective camera for 3D model objects (Partial)
- [x] Particles (Partial)
  - [x] Common emitters, movement and trails
  - [ ] Some operators
- [x] Animation (Partial)
  - [x] Opacity animation
  - [ ] Position, scale and color animation
- [x] Puppet warp (Partial)
  - [x] Skinned models and clips
  - [ ] Blend shapes and physics
- [x] Lighting and 3D (Partial)
  - [ ] 2D lighting and normal maps
  - [x] Static 3D models with depth and floor reflections (Partial)
  - [ ] Skinned 3D models, lighting and shadows
- [x] Scripts, SceneScript (Partial)
  - [x] Most common scripts
  - [ ] Some APIs are stubs
- [x] User properties (Partial)
  - [x] Sliders, colors, checkboxes and text
  - [x] Image picks and dependency presets
  - [x] Most changes apply live
  - [ ] Editor groups and conditions
- [x] Audio
  - [x] Sound playback
  - [x] Audio visualizer (Partial)
- [x] Media info, MPRIS (Partial)
  - [x] Song title, artist and album
  - [ ] Web album art links
- [x] Transitions between wallpapers
  - [x] 27 transition effects
  - [x] Audio crossfade for scene sound (video and web audio cut at the swap)
- [x] Mouse (Partial)
  - [x] Follows the mouse
  - [x] Click and hover on layers
- [x] Package files and textures
  - [x] `.pkg` files
  - [x] `.tex` textures
  - [x] Mip levels for large textures by default (`--downscale auto`), stored or generated, plus box and lanczos shrink
  - [x] Anti-aliasing for scene wallpapers (`--antialias`, see [Anti-aliasing](features-detail.md#anti-aliasing))
    - [x] MSAA 2x, 4x, 8x, same as Wallpaper Engine's Anti-aliasing options
    - [x] FXAA and SMAA, which Wallpaper Engine does not offer
- [x] Performance settings (Partial)
  - [x] FPS cap (`-f`/`--fps`)
  - [x] Texture size (`--downscale`)
  - [x] Pause when the app is suspended or minimized
  - [x] Model reflections (Partial, no on/off setting)
  - [x] Effects and bloom (Partial, no on/off setting outside debug builds)
  - [ ] Quality presets (Low, Medium, High, Ultra)
  - [ ] Shadows and volumetric lighting
  - [ ] Pause when another app is maximized, fullscreen or playing audio, when the display sleeps, and application rules
- [ ] General settings (process priority, video loading and loop, crash restart, and more)
- [x] Command line
- [x] Headless capture (Partial)
  - [x] Screenshots at chosen scene times, and `--screenshot`
  - [ ] Exact scene time for video and web wallpapers
- [x] GPU selection
- [ ] Multi-monitor in one process
- [ ] RGB hardware

## Platforms

- [x] Desktop background on Wayland (Partial)
  - [x] Tested on Hyprland only
- [x] Desktop background on GNOME (Partial)
  - [x] Via the GNOME Shell extension (see [GNOME](../desktops/gnome.md))
- [x] Desktop window on X11 (Partial)
  - [x] Tested on a test display only
- [x] Normal window on any desktop
- [x] Arch Linux (tested)
- [ ] Other distros (not tested)

See [Platforms](../desktops/platforms.md) for all compositors and window managers, and [GNOME](../desktops/gnome.md) for the GNOME Shell extension.

Note: a checked box means the feature runs and is used. It does not mean the output matches Wallpaper Engine pixel for pixel.

## More

- [Feature details](features-detail.md): the item-by-item list
- [Wallpaper Engine assets](wallpaper-engine-assets.md): the assets this project loads from Wallpaper Engine

When a feature changes, update both this page and the details page in the same commit.
