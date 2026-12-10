# Changelog

## 0.4.1

- **Windows**: an installer, `Lumen-<version>-windows-x86_64-setup.exe`, on the Releases page. It installs Lumen for you alone, needs no administrator rights, can start Lumen with Windows, and offers to install OpenRGB where it's missing. It isn't signed yet, so SmartScreen may warn about it. Lumen on Windows checks for new versions and says when one is out; installing it is still up to you.
- **More languages**: German, Spanish, French, Italian, Brazilian Portuguese, Dutch, Polish, Russian, Turkish, Japanese, Korean and Simplified Chinese, besides English and Danish.
- Without an Omarchy language setting (on Windows, or another Linux desktop), Lumen follows the system's language.

## 0.4.0

- **Updates**: the AppImage installs new releases itself, checked shortly after it starts and once a day. "Restart to update" in the top bar starts the new version; "Update automatically" in the ⋮ menu turns it off, and `lumen update` checks now.
- **Profiles**: whole saved setups (effect, settings, brightness, canvas, header strips, which devices are on), picked from a dropdown in the top bar, with P, or with `lumen profile <name>`. `lumen profiles` lists them.
- Fixed: removing the last strip from a header brought a strip back on it later.
- Fixed: changing a header's strips again before OpenRGB caught up, or undoing back to an earlier size, could leave the header at the wrong length or bring a removed strip back.
- Fixed: the Devices list jumped back to the top when you added a strip to a header or changed a strip's length.
- Fixed: a device OpenRGB finds twice on one connection, such as a wired Logitech G502 also listed as wireless, shows once.
- The Devices tab shows header names in full.
- Fixed: "Start with the desktop" in the AppImage pointed at a folder that only exists while it runs, so Lumen didn't start with the desktop. An entry saved by an earlier version is corrected at the next start.
- Lumen builds and runs on Windows, with an installer; Windows downloads aren't published yet.
- Without an Omarchy theme, Lumen follows the desktop: light or dark as it is set, switching live, and on Windows its accent color.

## 0.2.0

- **Screen glow**, a new effect: the picture on your monitor carried out onto the lights around it. Place the screen frame on the canvas where your monitor sits. The desktop asks once which screen to share and remembers the answer.
- Settings in milliseconds or percent now show their unit.
- Fixed: the "When Lumen quits" box could show the wrong choice after you changed it. The choice itself was saved correctly.
- Fixed: "Start with the desktop" was cut short in the ⋮ menu.

## 0.1.0

The first release. Tested on Arch Linux with OpenRGB 1.1.

- Lay out your PC's RGB devices on a canvas by dragging them from the device list, then move, turn and resize them.
- Twelve effects that play across the whole canvas, each with its own settings, including one that follows your Omarchy theme.
- Fans and strips on addressable (ARGB) headers, added by hand with their LED count and shape.
- Flash a device's lights to find it in the case.
- Brightness, lights on/off, undo and redo, and keyboard shortcuts for everything (`?` lists them).
- Lumen keeps running after its window closes; Shift+Q quits and hands each device back to what you chose under "When Lumen quits".
- Starts OpenRGB's server itself when none is running.
- A command line for a running Lumen: `lumen status`, `lumen effect fire`, `lumen brightness 60`, `lumen off`.
- English and Danish.
