#pragma once
// Tray popup-ovi (glavni meni, desni meni, jacina zvuka) na Wayland-u
// preko wlr-layer-shell protokola (labwc, sway, Hyprland, niri, KDE...).
//
// Problem: na Wayland-u Qt::Popup mora imati roditeljski prozor koji je
// upravo primio klik. Tray aplikacija takav prozor nema (klik je primio
// panel), pa compositor odbija popup ("Failed to create grabbing popup").
//
// Resenje, isto ponasanje kao na X11:
//  1. Prvo se mapira providni sloj preko celog ekrana ("hvatac"). Compositor
//     mu odmah salje poziciju kursora, pa znamo gde je tray ikona, cak i kad
//     panel posalje Activate(0, 0) (sfwbar to uvek radi).
//  2. Popup postaje layer povrsina uz ivicu panela, centrirana na ikonu.
//  3. Klik bilo gde van popup-a pogadja hvatac i zatvara popup, a klik se ne
//     prosledjuje dalje, bas kao kod X11 menija. Ponovni klik na tray ikonu
//     takodje samo zatvara popup.
//  4. Podmeniji (Stations, Style...) ostaju obicni Qt::Popup i rade jer im je
//     roditelj sada nasa layer povrsina koja prima unos.
//
// Na X11, Windows-u, GNOME-u (nema layer-shell) ili kad je TrayWave preveden
// bez LayerShellQt, isAvailable() vraca false i koristi se stari kod.

#include <QPoint>

class QWidget;

namespace LayerPopup {

// true: Wayland sesija, compositor podrzava wlr-layer-shell i TrayWave je
// preveden sa LayerShellQt. Rezultat se racuna jednom.
bool isAvailable();

// Prikazuje popup uz tray ikonu, ili ga zatvara ako je vec otvoren.
// hint = koordinate koje je poslao panel (SNI Activate/ContextMenu); koriste
// se samo ako compositor ne javi poziciju kursora. QPoint() = nepoznato.
void toggle(QWidget *popup, const QPoint &hint = {});

// Ponovo prikazuje popup na mestu poslednjeg otvaranja (npr. posle promene
// teme, kad se meni pravi iznova).
void showAgain(QWidget *popup);

} // namespace LayerPopup
