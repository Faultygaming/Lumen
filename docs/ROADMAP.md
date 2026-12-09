# Roadmap

Lumen is young. It works on Arch Linux with OpenRGB 1.1, and has been tested on one PC so far. This is what comes next, roughly in order.

## Any Linux distribution

- Follow the system's language and light/dark theme when Omarchy isn't installed.
- Explain what's missing when OpenRGB finds no devices: the `i2c-dev` module, udev rules, or a running OpenRGB server.
- A tray icon, and raising the window properly on GNOME and KDE.
- Builds tested in CI on Arch, Fedora, Debian and Ubuntu, with Qt 6.8 as the oldest supported Qt.
- Releases: an AppImage on GitHub, the `lumen-rgb` package on the AUR, and later Flathub.

## Windows

- A Windows build with a tray icon, start with Windows, and the lights handed back at logoff.
- Lumen connects to an OpenRGB you run yourself; Windows needs OpenRGB running as administrator with the PawnIO driver for RAM and motherboard lighting.
- A portable zip and an installer that needs no administrator rights, then the Microsoft Store.

## Releases

Versions follow `MAJOR.MINOR.PATCH` and stay at 0.x for now. Each `v*` tag builds the release files and publishes them on the Releases page, with notes from `CHANGELOG.md`.

## Later

- A shared component library of fan, strip and device layouts: see [addons/component-library.md](addons/component-library.md).
- Turning the lights off on sleep and back on at wake.
- More translations.
