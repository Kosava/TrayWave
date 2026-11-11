# Maintainer: Alen <keri.alen@gmail.com>
#
# Lokalni paket: PKGBUILD stoji u korenu projekta (traywave-cpp/).
# Build:    makepkg -si
# Ponovo:   makepkg -sfi   (-f prepisuje postojeci paket)
pkgname=traywave
pkgver=0.4.2
pkgrel=1
pkgdesc="Internet radio player in your system tray (Qt6/C++)"
arch=('x86_64')
license=('MIT')
depends=(
  'qt6-base'               # Widgets, Network, DBus (SNI tray + skrol)
  'qt6-multimedia'
  'qt6-multimedia-ffmpeg'  # backend za QMediaPlayer (bez njega nema zvuka)
  'qt6-svg'
  'layer-shell-qt'         # tray meni/popup na Wayland-u (labwc, sway, Hyprland...)
)
makedepends=('cmake' 'ninja')
optdepends=(
  'gnome-shell-extension-appindicator: tray ikonica na GNOME-u'
  'noto-fonts-emoji: emoji ikonice kategorija i tema u boji'
)
options=('!debug')

# Izvorni kod se uzima direktno iz foldera u kom je PKGBUILD
build() {
  cmake -B build -S "$startdir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr
  cmake --build build
}

package() {
  DESTDIR="$pkgdir" cmake --install build
  install -Dm644 "$startdir/AUDIT.md" "$pkgdir/usr/share/doc/$pkgname/AUDIT.md"
  if [[ -f "$startdir/LICENSE" ]]; then
    install -Dm644 "$startdir/LICENSE" "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
  fi
}
