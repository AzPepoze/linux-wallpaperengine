# Platforms

Back to the [README](../../README.md).

This page lists the window managers (WMs), compositors and desktops this program can use as a desktop background. A **compositor** is the program that draws windows on Wayland. A **window manager** is the program that places windows on X11.

Tiers:

- Tier 1: works as a desktop background today.
- Tier 2: works with a user rule or a caveat.
- Tier 3: works with the GNOME Shell extension.
- Tier 4: no background API. Only a normal window works.

## Tier 1: works as desktop background today

### Wayland with layer-shell

**Layer-shell** is a Wayland protocol for surfaces behind normal windows. This program uses layer-shell versions 3 to 4. Features added only in version 5 are not used.

| Name | Notes |
| --- | --- |
| Hyprland | Tested (see [Features](../dev/features.md)) |
| Sway / SwayFx | Layer-shell |
| Wayfire | Layer-shell |
| labwc | Layer-shell |
| niri | Layer-shell |
| MangoWM | Layer-shell |
| Jay | Layer-shell |
| Louvre | Layer-shell |
| flakewm | Layer-shell |
| Pila | Layer-shell |
| hikari | Layer-shell |
| wlmaker | Layer-shell |
| pinnacle | Layer-shell |
| Canoe | Layer-shell |
| Umbriel | Layer-shell |
| GameScope* | Layer-shell |
| KDE Plasma / KWin | Layer-shell on Wayland |
| COSMIC | Layer-shell |
| Deepin (KWin / Treeland) | Layer-shell |
| Budgie 10.10+ | Layer-shell (labwc backend) |
| LXQt Wayland session | Layer-shell (labwc, KWin or Wayfire backend) |
| Phosh / phoc (v3) | Layer-shell v3 |
| Qtile Wayland (v3) | Layer-shell v3 |
| dwl forks | Layer-shell, where the fork adds it |

\* GameScope is a gaming session, not a desktop host. It is listed here because it has a layer-shell background surface.

### X11 with a desktop window

On X11, this program opens a desktop window. These window managers honour that window type.

| Name | Notes |
| --- | --- |
| Openbox | Desktop window honoured |
| Fluxbox | Desktop window honoured |
| IceWM | Desktop window honoured |
| JWM | Desktop window honoured |
| Blackbox | Desktop window honoured |
| WindowMaker | Desktop window honoured |
| FVWM3 | Desktop window honoured |

## Tier 2: works with a user rule or a caveat

| Name | What is needed |
| --- | --- |
| Awesome | A rule in `rc.lua`. See [Awesome rule](#awesome) |
| Qtile X11 | Add a floating rule for the desktop window type |
| bspwm | A `bspc` rule. See [bspwm rule](#bspwm) |
| herbstluftwm | An `hc` rule. See [herbstluftwm rule](#herbstluftwm) |
| i3 | Add a `for_window` rule that floats the window and makes it fullscreen |
| dwm (stock) | Needs the desktop_icons patch. Stock dwm ignores the desktop window type |
| xmonad | The desktop window type is ignored. There is no built-in fix |
| river | The WM must bind river-layer-shell |
| dwl (stock) | Layer-shell up to v3 only, and only in part |
| Unity / Mir | The shell must enable `zwlr_layer_shell_v1`. It is disabled by default |
| GNOME X11 + DING | The DE paints its own wallpaper and icons in the same layer. Disable the desktop-icons handler, or accept that icons are covered (see Tier 3 note below) |
| KDE Plasma X11 | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| Xfce / xfdesktop | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| MATE / Caja | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| LXDE + PCManFM | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| LXQt X11 + pcmanfm-qt | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| Cinnamon / Nemo | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered. Reports conflict on whether Muffin / Cinnamon supports layer-shell v4, so Cinnamon is not listed in Tier 1 |
| Budgie <= 10.9 | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| Deepin dde-shell | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |
| Unity 7 / Compiz | The DE paints its own wallpaper and icons in the same layer. Disable the DE desktop-icons/wallpaper handler, or accept that icons are covered |

### Rules for Tier 2 window managers

#### Awesome

Add a rule in `rc.lua`:

```lua
{type="desktop", border_width=0, sticky=true}
```

#### bspwm

Add a rule like this. Replace `<name pattern>` with the window's name pattern:

```bash
bspc rule -a <name pattern> state=floating sticky=on layer=below
```

#### herbstluftwm

Add this rule:

```bash
hc rule windowtype~'_NET_WM_WINDOW_TYPE_DESKTOP' manage=off
```

> [!NOTE]
> For GNOME in any session, use the extension in [GNOME](gnome.md) instead of the work-around in this tier.

## Tier 3: GNOME extension

| Name | What is needed |
| --- | --- |
| GNOME Wayland 48-51 | The GNOME Shell extension. See [GNOME](gnome.md) |
| GNOME X11 session | The GNOME Shell extension. See [GNOME](gnome.md) |

Mutter (the GNOME compositor) has no layer-shell. The extension clones the program's fullscreen window into the background. See [GNOME](gnome.md) for install steps and limits.

## Tier 4: no background API

These have no background API this program can use. Only a normal window works.

| Name | Notes |
| --- | --- |
| Pantheon / Gala (elementary OS) | No background API |
| Enlightenment on Wayland | No background API |
| Cutefish | No background API |
| Velox | No background API |
| Cage (upstream) | No background API |
| Weston | Weston uses its own `weston-desktop-shell` protocol. This program does not support it |
| XWayland as a display on a Wayland session | The desktop-window hint is inconsistent through XWayland. Use the session's native backend instead |

## How the backend is picked

A **backend** is the way the program draws the desktop background.

With `--backend auto` (the default), the program tries these in order:

1. X11 desktop window, on an X11 session with `-r`
2. Layer-shell, on a Wayland session
3. GNOME extension window, on a GNOME session
4. Normal window

Use `--backend` to force one backend. See [Options](../usage/options.md).

> [!NOTE]
> One process handles one output. Multi-monitor in one process is not supported, on any backend. Run one process per output instead.

## More

- [GNOME](gnome.md): the GNOME Shell extension guide
- [Features](../dev/features.md): what works, per feature
- [Options](../usage/options.md): `--backend` and the other options
