# TrayWave

**Internet radio that lives in your system tray.** One click opens your stations, scroll changes the
volume, and the song that is playing shows up in the tooltip. TrayWave is written in C++ with Qt 6, so
it is small and starts fast. It works on Wayland and X11 alike: Plasma, GNOME, labwc, sway, Hyprland,
Openbox, WaveWM and other desktops.

[Srpski](README.sr.md) · [Changes](PROMENE.md) · License: [MIT](LICENSE)

## Features

- **Tray first.** No main window: everything is in the tray menu, sorted into categories
  (🇷🇸 EX-YU, 🎸 Rock, 🎵 Pop… and your own).
- **Mouse on the icon:**
  | Action | Result |
  |---|---|
  | left click | station menu |
  | middle click or double click | volume slider |
  | scroll | volume ±5 % (scrolling up also unmutes) |
- **Now playing:** artist and title from the stream in the tooltip. An optional notification when the
  song changes shows at most one notification every 5 seconds.
- **Find new stations:** the *Browse* tab searches [radio-browser.info](https://www.radio-browser.info)
  by name, genre and country (together, too, e.g. Jazz + Serbia). It sorts by votes or popularity and
  adds a station to any category with one click.
- **19 themes**, light and dark, with a live preview of the menu. A click applies the theme right away.
- **Sleep timer:** stop playback, or quit TrayWave, after a set number of minutes.
- **Resume:** if a station was playing when you quit, it starts again next time (you can turn this off).
- **Media keys and widgets:** TrayWave speaks MPRIS, so Play/Pause keys, `playerctl` and desktop media
  widgets work with it.
- **Command line** for keyboard shortcuts. Commands go to the running instance and work from SSH or a
  TTY too (see below).
- **Native tray on Wayland:** StatusNotifierItem over D-Bus, and on wlroots compositors (labwc, sway,
  Hyprland) the menu and volume popup are placed next to the panel through wlr-layer-shell.
- **Careful with untrusted streams:** only `http`/`https` URLs are played, and titles from radio servers
  are cleaned of HTML. Responses and redirects have size limits.

## Installation

### Arch Linux (AUR)

```sh
yay -S traywave        # latest release
yay -S traywave-git    # latest main
```

(`paru` works the same way.) The PKGBUILDs are in [`packaging/aur/`](packaging/aur/).

### From source

You need CMake ≥ 3.21, a C++17 compiler and Qt ≥ 6.4 (Widgets, Multimedia, Network, Svg, DBus). For
sound, Qt Multimedia needs its FFmpeg backend (`qt6-multimedia-ffmpeg` on Arch). Optional:
`layer-shell-qt` and `wayland-client` for the menu on wlroots Wayland.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

On Arch you can also build a package from this checkout: `makepkg -si` in the project folder.

### GNOME

GNOME has no tray of its own: install the *AppIndicator and KStatusNotifierItem Support* extension
(`gnome-shell-extension-appindicator` on Arch).

## Tests

Requires Qt Test, Python 3.9+ and the Qt FFmpeg backend. Tests use temporary profiles, local Unix sockets and a silent HTTP stream on loopback.

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Usage

Start `traywave` from the application menu or a terminal, or add it to your session's autostart. A
second start does not open a second icon; it just passes its command to the running instance.

| Command | Does |
|---|---|
| `traywave --toggle` | play the last station / stop |
| `traywave --play`, `--stop` | start / stop playback |
| `traywave --next`, `--previous` | next / previous station in the current category |
| `traywave --volume-up`, `--volume-down` | volume ±5 % |
| `traywave --mute` | mute on / off |
| `traywave --menu` | open the tray menu |
| `traywave --settings` | open settings |
| `traywave --quit` | quit the running instance |

If TrayWave is not running yet, `--toggle`, `--play` and the other commands start it and then run the
command. Bind them to keys in your desktop's or window manager's shortcut settings.

**Settings** (right-click menu → *Settings*) has four tabs: *Stations* (categories and stations: add,
edit, move, remove), *Browse* (radio-browser.info), *Appearance* (themes) and *General* (sleep timer,
song notifications, resume on startup).

## Files

| File | Contents |
|---|---|
| `~/.config/traywave/stations.json` | your categories and stations |
| `~/.config/traywave/config.json` | volume, theme, last station and the options from *General* |

`$XDG_CONFIG_HOME` is respected. If `stations.json` is missing or damaged, TrayWave starts with its
default stations.

## Troubleshooting

- **No sound:** install the Qt Multimedia FFmpeg backend (`qt6-multimedia-ffmpeg`).
- **The menu does not open on labwc, sway or Hyprland:** TrayWave was built without `layer-shell-qt`.
  Install it and rebuild. `TRAYWAVE_NO_LAYERSHELL=1 traywave` turns the layer-shell popups off, to compare.
- **No icon on GNOME:** see [GNOME](#gnome).
- **Emoji in the menu are black and white or missing:** install a color emoji font, e.g. `noto-fonts-emoji`.

## License

[MIT](LICENSE) © 2026 Alen (Kosava)
