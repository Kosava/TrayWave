# TrayWave 0.4.2

## 0.4.2
- Skrol po tray ikoni u sfwbar-u/waybar-u je bio obrnut (nagore = tiše).
  GTK paneli šalju suprotan znak od Plasme; sada se to ispravlja.

## 0.4.1 — Wayland tray (labwc, sway, Hyprland...)
- Levi klik (meni), srednji klik (jačina zvuka) i desni klik sada rade na
  wlroots Wayland-u. Ranije: "Failed to create grabbing popup" i ništa.
  Popup-ovi idu preko wlr-layer-shell (novi fajlovi src/ui/layer_popup.*):
  - pozicija tray ikone se uzima od compositora (sfwbar uvek šalje 0,0)
  - popup se pojavljuje uz panel, centriran na ikonu
  - klik van popup-a ga zatvara, kao na X11; Escape takođe
  - skrol bilo gde dok je otvorena jačina zvuka menja jačinu
- Desni klik u sfwbar-u: SNI više ne prijavljuje lažni DBusMenu
  ("/NO_DBUSMENU"), pa panel zove ContextMenu i otvara se naš meni
- Tooltip u GTK panelima (sfwbar, waybar): novi redovi umesto <br/>
  (Pango ga nije znao i bacao Gtk-WARNING); Plasma i dalje dobija HTML
- Tooltip signal se šalje najviše jednom na 150 ms (skrol jačine)
- Nova zavisnost: layer-shell-qt (sudo pacman -S layer-shell-qt).
  Bez nje se sve prevodi kao ranije, uz upozorenje u CMake-u.
- X11, Windows, Plasma X11 i GNOME: nepromenjeno (stari Qt::Popup kod).
  Isključivanje u radu: TRAYWAVE_NO_LAYERSHELL=1 traywave


## 0.4.0 — bezbednosni audit
Detalji u AUDIT.md. Ukratko:
- Zaštita od zlonamernih radio servera (memorija, HTML u naslovima, lažni redirect-i)
- Obaveštenja: escape HTML-a, najviše jedno obaveštenje o pesmi na 5 s
- radio-browser: samo njihovi serveri, limit veličine, čišćenje imena/URL-ova
- Plejer pušta samo http/https adrese
- `traywave --quit` i ostale komande rade i bez ekrana (SSH/TTY)
- Lokalni socket: limit veličine komande, nepoznate komande se ignorišu

## 0.3.5
- Settings -> Stations: nema više tamnog okvira (focus rect) oko izabrane
  kategorije/stanice; isto i u Browse tabeli
- Lista kategorija: emoji kao ikonica u boji + čisto ime, abecedno kao u meniju

## 0.3.4 — Browse
- Filteri: ime + padajući meni Žanr + padajući meni Država (mogu zajedno,
  npr. Jazz + Srbija). Liste dolaze sa radio-browser-a, sortirane po broju
  stanica; u meniju može i da se kuca ("srb", "jaz") pa filtrira listu.
- Klik na kolonu (Station, Country, Genre, Format, Votes, Popularity) sortira,
  ponovni klik obrće redosled.
- Otvara se sa najpopularnijim stanicama u Srbiji; Reset briše sve filtere.
- Zastave država kao ikonice u boji; do 300 rezultata.

## 0.3.3 — emoji ikonice
- Kategorije stanica i teme u meniju imaju emoji ikonicu u boji iz svog imena
  (🎸 Rock, 🇷🇸 EX-YU, 🌊 Teal...). Kategorija bez emoji-ja -> radio ikonica.
  Treba font: sudo pacman -S noto-fonts-emoji (verovatno ga već imaš)
- Kategorije u meniju poređane abecedno po imenu (ranije po emoji kodu)
- "News & Talk" se više ne prikazuje kao "News _Talk" (& u imenima stanica/tema)

## 0.3.2 — teme
- Vraćeno 19 originalnih tema (tvoj themes.json, redosled iz fajla)
- Settings -> Appearance: kartice sa minijaturom menija u svakoj temi,
  podeljene na svetle i tamne; klik odmah primenjuje temu (bez Apply)
- Header koristi svoju boju teksta (beo na Teal/Material, taman na Nord/Dracula...)
- Gradijenti (Rose Gold, Sunset, Cyberpunk), "white", #rrggbbaa i
  "10px 10px 0 0" radijusi sada rade svuda (meni, header, volume popup)




## Instalacija (fish)
Ovo je KOMPLETAN izvorni kod — raspakuj bilo gde i pokreni:
    cd ~/Downloads/traywave-0.4.0
    makepkg -si

Tvoje teme: ako imaš svoj themes.json iz starog projekta, kopiraj ga preko
resources/themes.json pre makepkg-a (u paketu su tvojih 19 tema).
Podešavanja i stanice ostaju u ~/.config/traywave/ (stari ~/.traywave_*.json
se sami premeste pri prvom pokretanju).

## Novi fajlovi
- src/ui/sni_item.h/.cpp — vlastiti StatusNotifierItem (D-Bus) -> skrol na tray ikoni
- PKGBUILD, packaging/traywave.desktop

## Izmenjeni fajlovi
- CMakeLists.txt — + Qt6::DBus, sni_item, install pravila (/usr/share/traywave/...)
- icons.cpp — kes po imenu (sve ikonice su bile iste), R"SVG(" delimiteri, HiDPI
- tray_main.h/.cpp — QObject umesto QSystemTrayIcon; SNI + fallback; skrol;
  crash pri izlazu; leak context menija; dijalozi bez parent=m_menu;
  nema rebuild-a celog menija na play/stop; tooltip bez ulancanog .arg()
- menu_builder.h/.cpp — emoji regex (\x{...}), Mute/Unmute po stvarnom stanju
- menu_positioning.h/.cpp — pozicija po tacki klika (panel salje x,y)
- volume_popup.h/.cpp — showAt(QPoint), alpha fallback
- audio_engine.h/.cpp — worker staje za <=250 ms, clearCallbacks(),
  debounce upisa jacine, play() pamti unmute u config
- metadata_worker.h/.cpp — sliced cekanja, startWorker(), HTTP redirect,
  Windows-1250 fallback za ICY naslove
- dialogs/style_settings_dialog.h/.cpp — klik na stil radi (dupli = primeni),
  Apply primenjuje i General tab
- dialogs/general_settings.cpp — ne restartuje sleep timer ako se nista ne menja
- dialogs/about_dialog.cpp — QFont(QString()), azurirane kontrole

## Nove funkcije (0.3.0)
1. Obaveštenje kad se pesma promeni ("Station / ♪ Izvođač — Pesma"); nova
   obaveštenja zamenjuju stara umesto da se gomilaju. Uključi/isključi:
   Settings -> General -> Playback.
2. Nastavak poslednje stanice pri pokretanju — samo ako je svirala kad je
   app ugašen (ručni Stop = ne nastavlja). Isto u General -> Playback.
3. Jedna instanca + komande iz terminala / prečica:
     traywave --toggle | --play | --stop | --next | --previous
              --volume-up | --volume-down | --mute | --menu | --settings | --quit
   Globalna prečica u KDE-u: System Settings -> Shortcuts -> Add Command,
   npr. Meta+Up -> "traywave --volume-up". (Ako app ne radi, komanda ga pokrene.)
4. MPRIS: medijski tasteri na tastaturi, Plasma "Media Player" widget,
   zaključani ekran, playerctl, KDE Connect. Next/Previous = sledeća/prethodna
   stanica u istoj kategoriji; Pause = Stop (radio nema pauzu).
   Probaj:  playerctl -p traywave metadata   /   playerctl -p traywave next
5. Settings -> Browse: pretraga radio-browser.info (~50.000 stanica) po imenu,
   žanru ili državi (RS, HR, "Serbia"...). Dupli klik = preslušavanje,
   "Add station" u postojeću ili novu kategoriju (samo upiši ime).
   Server se bira preko DNS SRV zapisa, uz rezervnu listu i prelazak na
   sledeći server ako jedan ne odgovara.

Novi fajlovi: core/single_instance.*, core/radio_browser.*,
ui/mpris_service.*, ui/dialogs/browse_stations_tab.*

## Žute stavke (drugi krug)
- Greške plejera: QMediaPlayer::errorOccurred + mediaStatus; mrtav/prekinut
  stream -> 3 automatska pokušaja (2 s, 4 s, 6 s), tooltip "Reconnecting: ...",
  na kraju obaveštenje "Playback failed" i stop (ranije: tiha tišina)
- Sve u ~/.config/traywave/: config.json (sad i "style"), stations.json.
  Stari ~/.traywave_style.json i ~/.traywave_stations.json se automatski
  premeštaju pri prvom pokretanju. Čuvanje je atomično (QSaveFile), prava 600;
  oštećen stations.json se čuva kao stations.json.corrupt umesto da se pregazi
- Prazne kategorije se više ne gube pri restartu; brisanje poslednje stanice
  ne briše kategoriju
- Station manager: izmena/premeštanje po indeksu (duplikati imena), selekcija
  ostaje na izmenjenoj stanici, strelice na tastaturi biraju stanicu,
  Add/Remove dugmad onemogućena bez kategorije
- core/config_manager.h/.cpp, core/stations_manager.h/.cpp,
  ui/dialogs/station_manager.h/.cpp — novi u arhivi

## Svesno ostavljeno
- Dve HTTP veze po stanici (plejer + metadata worker). Jedna veza bi tražila
  da worker hrani QMediaPlayer kroz QIODevice (setSourceDevice) i skida ICY
  blokove — veći zahvat, pouzdan tek od Qt 6.5+ sa ffmpeg backendom.

## Uklonjeno
- Ctrl+M precica (QShortcut bez parent-a nikad nije radio; globalna precica
  trazi KGlobalAccel — kasnije ako hoces)
- eventFilter na celoj aplikaciji + 100 ms mouse timer (jeo skrol u drugim prozorima)

## Debug
    TRAYWAVE_RADIOBROWSER_URL=http://localhost:8080 traywave   # sopstveni/test server
    QT_LOGGING_RULES="traywave.*=true" ./build/traywave
    TRAYWAVE_NO_SNI=1 ./build/traywave     # forsira stari QSystemTrayIcon
