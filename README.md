# Lumen

![Lumen with a fan selected on the canvas](docs/screenshot.png)

Lumen lights your PC's RGB devices the way you see them. Drag your fans, strips, memory sticks, graphics card and keyboard onto a canvas where they sit in your case, pick an effect, and every LED takes the color the effect has under it. A rainbow wave then sweeps across the whole case instead of running separately in each device.

It reaches the hardware through [OpenRGB](https://openrgb.org)'s SDK server. When nothing is listening, Lumen starts `openrgb --server --server-host 127.0.0.1` itself.

## Using it

- **Effects**: twelve of them, each with its own settings in the right pane. *Desktop theme* uses the colors of your Omarchy theme and changes when the theme does.
- **Devices**: every device OpenRGB found, with a switch to let Lumen set its colors or leave it alone. Drag a device from the list onto the canvas, or tick its box to put it back where it last was.
- **The canvas**: drag a device to move it, pull its round handle to turn it, and pull its corner to resize it. Double-click a device to flash its lights, so you can tell which one is which in the case.
- **When Lumen quits**: each device card says what the device shows once Lumen lets go of it. By default it goes back to the effect it had before. Some controllers, such as ASUS's USB Aura, can't report that effect, so pick one of the device's own modes, keep the last colors, or turn it off.
- **Fans and strips on ARGB headers**: OpenRGB can't tell what is plugged into a mainboard's addressable header. Use *+ Fan* and *+ Strip* under the header to add them, then set each one's LED count and shape (line, ring, grid or point) in the right pane.

Lumen keeps running after its window closes, so the effect keeps playing. *Start with the desktop* in the ⋮ menu starts it without a window when you log in.

## Keyboard

| Key | Does |
| --- | --- |
| `Space` | Turn the lights on or off |
| `[` `]` | Previous or next effect |
| `+` `-` | Brighter or dimmer |
| `E` `D` | Show the effects or the devices |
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
lumen on | off | toggle
lumen quit                 # hand the lights back and stop
```

The effects are `rainbow`, `theme`, `aurora`, `gradient`, `spiral`, `fire`, `ripples`, `stars`, `scanner`, `breathing`, `cycle` and `solid`.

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

## Planned

- A shared component library: fan, strip and device layouts that anyone can add, matched automatically when OpenRGB can name the device. See [docs/addons/component-library.md](docs/addons/component-library.md).

## License

MIT
