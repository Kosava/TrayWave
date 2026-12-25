# TrayWave

**Internet radio koji živi u system tray-u.** Jedan klik otvara tvoje stanice, skrol menja jačinu zvuka,
a pesma koja svira piše u tooltip-u. TrayWave je napisan u C++-u sa Qt 6, pa je mali i brzo se pokreće.
Radi i na Wayland-u i na X11-u: Plasma, GNOME, labwc, sway, Hyprland, Openbox, WaveWM i druga okruženja.

[English](README.md) · [Promene](PROMENE.md) · Licenca: [MIT](LICENSE)

## Mogućnosti

- **Sve je u tray-u.** Nema glavnog prozora: sve je u meniju tray ikonice, po kategorijama
  (🇷🇸 EX-YU, 🎸 Rock, 🎵 Pop… i tvoje).
- **Miš na ikonici:**
  | Radnja | Rezultat |
  |---|---|
  | levi klik | meni sa stanicama |
  | srednji klik ili dupli klik | klizač za jačinu zvuka |
  | skrol | jačina ±5 % (skrol nagore ujedno isključuje mute) |
- **Šta svira:** izvođač i naslov iz stream-a u tooltip-u. Uz to, po želji, obaveštenje kad se pesma
  promeni, najviše jedno na 5 sekundi.
- **Nove stanice:** kartica *Browse* pretražuje [radio-browser.info](https://www.radio-browser.info)
  po imenu, žanru i državi (i zajedno, npr. Jazz + Srbija). Sortira po glasovima ili popularnosti i
  jednim klikom dodaje stanicu u bilo koju kategoriju.
- **19 tema**, svetlih i tamnih, sa živim pregledom menija. Klik odmah primenjuje temu.
- **Tajmer za spavanje:** zaustavi reprodukciju, ili ugasi TrayWave, posle zadatog broja minuta.
- **Nastavak:** ako je stanica svirala kad si ugasio program, sledeći put kreće sama (može da se isključi).
- **Medijski tasteri i vidžeti:** TrayWave podržava MPRIS, pa s njim rade tasteri Play/Pause,
  `playerctl` i medijski vidžeti na desktopu.
- **Komandna linija** za prečice na tastaturi. Komande idu programu koji već radi, i to i preko SSH-a
  ili iz TTY-a (v. dole).
- **Pravi tray na Wayland-u:** StatusNotifierItem preko D-Bus-a, a na wlroots compositorima (labwc,
  sway, Hyprland) se meni i klizač jačine pojavljuju uz panel preko wlr-layer-shell-a.
- **Oprezan sa nepoznatim stream-ovima:** pušta samo `http`/`https` adrese, a naslove sa radio servera
  čisti od HTML-a. Odgovori i preusmeravanja imaju ograničenje veličine.

## Instalacija

### Arch Linux (AUR)

```sh
yay -S traywave        # poslednje izdanje
yay -S traywave-git    # poslednji main
```

(`paru` radi isto.) PKGBUILD-ovi su u [`packaging/aur/`](packaging/aur/).

### Iz izvornog koda

Treba: CMake ≥ 3.21, C++17 kompajler i Qt ≥ 6.4 (Widgets, Multimedia, Network, Svg, DBus). Za zvuk Qt
Multimedia treba FFmpeg backend (`qt6-multimedia-ffmpeg` na Arch-u). Po želji: `layer-shell-qt` i
`wayland-client` za meni na wlroots Wayland-u.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

Na Arch-u možeš i da napraviš paket iz ovog foldera: `makepkg -si` u korenu projekta.

### GNOME

GNOME nema svoj tray: instaliraj dodatak *AppIndicator and KStatusNotifierItem Support*
(`gnome-shell-extension-appindicator` na Arch-u).

## Testiranje

Potrebni su Qt Test, Python 3.9+ i Qt FFmpeg backend. Testovi koriste privremene profile, lokalne Unix sokete i HTTP strim sa tišinom na adresi 127.0.0.1.

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Korišćenje

Pokreni `traywave` iz menija aplikacija ili terminala, ili ga dodaj u autostart sesije. Drugo
pokretanje ne pravi drugu ikonicu, nego samo prosledi svoju komandu programu koji već radi.

| Komanda | Radi |
|---|---|
| `traywave --toggle` | pusti poslednju stanicu / zaustavi |
| `traywave --play`, `--stop` | pokreni / zaustavi reprodukciju |
| `traywave --next`, `--previous` | sledeća / prethodna stanica u trenutnoj kategoriji |
| `traywave --volume-up`, `--volume-down` | jačina ±5 % |
| `traywave --mute` | uključi / isključi zvuk |
| `traywave --menu` | otvori meni tray ikonice |
| `traywave --settings` | otvori podešavanja |
| `traywave --quit` | ugasi program koji radi |

Ako TrayWave još ne radi, `--toggle`, `--play` i ostale komande ga pokrenu, pa izvrše komandu. Veži ih
za tastere u podešavanjima prečica svog okruženja ili window manager-a.

**Podešavanja** (meni → *Settings*) imaju četiri kartice: *Stations* (kategorije i stanice: dodavanje,
izmena, premeštanje, brisanje), *Browse* (radio-browser.info), *Appearance* (teme) i *General* (tajmer
za spavanje, obaveštenja o pesmi, nastavak pri pokretanju).

## Fajlovi

| Fajl | Sadržaj |
|---|---|
| `~/.config/traywave/stations.json` | tvoje kategorije i stanice |
| `~/.config/traywave/config.json` | jačina zvuka, tema, poslednja stanica i opcije iz *General* |

Poštuje se `$XDG_CONFIG_HOME`. Ako `stations.json` ne postoji ili je oštećen, TrayWave kreće sa svojim
podrazumevanim stanicama.

## Problemi

- **Nema zvuka:** instaliraj FFmpeg backend za Qt Multimedia (`qt6-multimedia-ffmpeg`).
- **Meni se ne otvara na labwc-u, sway-u ili Hyprland-u:** TrayWave je izgrađen bez `layer-shell-qt`.
  Instaliraj ga i izgradi ponovo. `TRAYWAVE_NO_LAYERSHELL=1 traywave` isključuje layer-shell popup-ove,
  radi poređenja.
- **Nema ikonice na GNOME-u:** v. [GNOME](#gnome).
- **Emoji u meniju su crno-beli ili ih nema:** instaliraj emoji font u boji, npr. `noto-fonts-emoji`.

## Licenca

[MIT](LICENSE) © 2026 Alen (Kosava)
