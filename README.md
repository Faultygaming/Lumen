# Lumen

![Lumen with a fan selected on the canvas](docs/screenshot.png)

Lumen lights your PC's RGB devices the way you see them. Drag your fans, strips, memory sticks, graphics card and keyboard onto a canvas where they sit in your case, pick an effect, and every LED takes the color the effect has under it. A rainbow wave then sweeps across the whole case instead of running separately in each device.

It reaches the hardware through [OpenRGB](https://openrgb.org)'s SDK server. When nothing is listening, Lumen starts `openrgb --server --server-host 127.0.0.1` itself.

## Using it

- **Effects**: thirteen of them, each with its own settings in the right pane. *Desktop theme* uses the colors of your Omarchy theme and changes when the theme does.
- **Screen glow**: carries the picture on your monitor out onto the lights around it. Move the *Screen* frame on the canvas to where your monitor sits among the LEDs. Each LED then takes the screen color nearest to it, and LEDs inside the frame take the picture at their spot. The first time, the desktop asks which screen to share, and later runs reuse that choice; *Choose another screen* asks again. Capture runs only while Screen glow plays with the lights on. The picture is shrunk to a few dozen colors at once, and never saved or sent anywhere. It needs PipeWire and a desktop portal with screen sharing (Hyprland, GNOME and KDE all have one).
- **Devices**: every device OpenRGB found, with a switch to let Lumen set its colors or leave it alone. Drag a device from the list onto the canvas, or tick its box to put it back where it last was.
- **The canvas**: drag a device to move it, pull its round handle to turn it, and pull its corner to resize it. Double-click a device to flash its lights, so you can tell which one is which in the case.
- **When Lumen quits**: each device card says what the device shows once Lumen lets go of it. By default it goes back to the effect it had before. Some controllers, such as ASUS's USB Aura, can't report that effect, so pick one of the device's own modes, keep the last colors, or turn it off.
- **Fans and strips on ARGB headers**: OpenRGB can't tell what is plugged into a mainboard's addressable header. Use *+ Fan* and *+ Strip* under the header to add them, then set each one's LED count and shape (line, ring, grid or point) in the right pane.
- **Profiles**: the dropdown in the top bar holds whole saved setups: the effect and its settings, brightness, the canvas, the strips on each header, and which devices are on. *Save as a new profile* copies what you have now; after that, changes go into the active profile as you make them. Switch from the dropdown, or with `lumen profile <name>` (handy on a key binding). What each device does when Lumen quits is shared by all profiles.

Lumen keeps running after its window closes, so the effect keeps playing. *Start with the desktop* in the ⋮ menu starts it without a window when you log in.

## Keyboard

| Key | Does |
| --- | --- |
| `Space` | Turn the lights on or off |
| `[` `]` | Previous or next effect |
| `+` `-` | Brighter or dimmer |
| `E` `D` | Show the effects or the devices |
| `P` | Pick a profile |
| `Tab` | Select the next device on the canvas |
| Arrows | Move the selected device (with `Shift`, further) |
| `R` | Turn the selected device (with `Shift`, the other way) |
| `I` | Flash the selected device's lights |
| `Delete` | Take the selected device off the canvas |
| `A` | Arrange everything on the canvas |
| `Esc` | Deselect |
| `Ctrl+Z` `Ctrl+Shift+Z` | Undo or redo a layout change |
| `?` | Show or hide the shortcuts |
| `Q` | Close the window; the lights keep running |
| `Shift+Q` | Quit Lumen and hand the lights back to the devices |

`Q` only closes the window, because the effect is computed by Lumen: quitting stops it. `Shift+Q` quits and puts each device back in the mode it had before Lumen took it over.

## Command line

The commands talk to the running Lumen and need no display.

```sh
lumen                      # open the window, or bring it forward
lumen --background         # start without a window
lumen --demo               # made-up devices, for trying it without hardware
lumen status [--json]      # the connection, the devices and the effect
lumen effects              # list the effects
lumen effect fire          # play an effect
lumen brightness 60        # 0 to 100
lumen profiles             # list the saved profiles
lumen profile "Movie night"  # switch to one
lumen on | off | toggle
lumen quit                 # hand the lights back and stop
lumen update               # install the newest release now (the AppImage)
```

The effects are `rainbow`, `theme`, `aurora`, `gradient`, `spiral`, `fire`, `ripples`, `stars`, `scanner`, `breathing`, `cycle`, `solid` and `screen`.

## Installing

### Linux

Download `Lumen-<version>-x86_64.AppImage` from the [Releases page](https://github.com/Faultygaming/Lumen/releases), make it executable, and run it:

```sh
chmod +x Lumen-*-x86_64.AppImage
./Lumen-*-x86_64.AppImage
```

It carries its own Qt, so it runs on most x86-64 distributions from 2022 on. OpenRGB itself isn't included: install it from your distribution. `SHA256SUMS` on the same page lets you check the download.

### Windows

Download `Lumen-<version>-windows-x86_64-setup.exe` from the [Releases page](https://github.com/Faultygaming/Lumen/releases) and run it. It installs Lumen for you alone, with no administrator rights, into `%LOCALAPPDATA%\Programs\Lumen`, and can start it with Windows. Where OpenRGB isn't installed, it offers to download and install OpenRGB too, with the PawnIO driver OpenRGB needs for mainboard and memory lighting; that part asks once for administrator rights. Windows 10 or 11, x64.

The installer isn't signed yet, so SmartScreen may warn that it's from an unknown publisher: choose *More info*, then *Run anyway*. `SHA256SUMS` on the release page lets you check the download first.

The layout and settings are saved in `%LOCALAPPDATA%\lumen\lumen.json`.

### Updates

The AppImage keeps itself up to date. Shortly after it starts, and once a day while it runs, it reads `SHA256SUMS` from the newest release on GitHub. When that names a newer version, it downloads the new AppImage into the same folder, checks it against the sum, and puts it in place of the old file, keeping the name. The running Lumen carries on; "Restart to update" in the top bar starts the new one. If the folder can't be written, the button opens the download page instead.

The check asks GitHub for the file, so GitHub sees your IP address and, from the request, Lumen's version; nothing else is sent. Turn it off with "Update automatically" in the ⋮ menu. `lumen update` checks and installs once, whatever the setting. On Windows, Lumen checks the same way ("Check for updates" in the ⋮ menu) and, when a new version is out, shows "Update available" in the top bar, which opens its download page; run the new installer over the old one. A Lumen installed any other way (a distribution package, or built from source) doesn't update itself.

## Before the first run

OpenRGB needs access to the hardware:

- **USB and HID devices** (keyboards, mice, some coolers) need OpenRGB's udev rules.
- **Mainboard and memory lighting on SMBus** needs the `i2c-dev` module, and on AMD boards `i2c-piix4`.

OpenRGB's own window shows what it finds. If Lumen says OpenRGB found no devices, fix it there first.

The layout and settings are saved in `~/.config/lumen/lumen.json`.

## Building

```sh
bin/build                  # cmake into build/
bin/test                   # build, then run the tests offscreen
cmake --install build --prefix ~/.local
```

Lumen needs Qt 6 (base, declarative, svg, wayland) and, at run time, `openrgb`. The tests run against a fake OpenRGB server, so they need no hardware.

`ci/appimage.sh` builds the AppImage the way the releases are built, in an Ubuntu 22.04 container; the file lands in `dist/`:

```sh
podman run --rm -v "$PWD:/src" -w /src docker.io/library/ubuntu:22.04 ci/appimage.sh
```

`ci/windows.ps1` builds, tests and packages the Windows version the way the releases are built: it fetches Qt into `build-windows/`, and leaves the installer in `dist/`. Run it with PowerShell 7 from an x64 Visual Studio developer shell, with Inno Setup 6.7 installed:

```powershell
pwsh ci/windows.ps1
```

### Releasing

1. Set the new version in `project(lumen VERSION …)` in `CMakeLists.txt`.
2. Add a `## <version>` section at the top of `CHANGELOG.md`.
3. Commit, then tag and push: `git tag v<version> && git push origin v<version>`.

The Release workflow checks the tag against both, builds and tests the AppImage and the Windows installer, and publishes them with a `SHA256SUMS` file (which the update check reads) and the changelog section as the notes. The version is set in `CMakeLists.txt` only: `lumen.exe`, the installer's name and the version Windows lists all take it from there, and the Windows build stops if any of them disagrees. A tag with a dash (`v0.2.0-rc1`) becomes a prerelease.

## Planned

See [docs/ROADMAP.md](docs/ROADMAP.md).

## License

MIT
