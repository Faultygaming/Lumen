# Addon: a shared component library

Status: parked (2026-12-09). Not started; the default app ships without it.

## The problem

Lumen gets every device OpenRGB detects automatically: its name, zones and LED count. Two things are still missing:

- **Real shapes.** Only keyboards come with a key map from OpenRGB. A GPU, a RAM stick or a case strip is drawn as a line or a rough grid of the right number of LEDs, not in its real arrangement.
- **What sits on an ARGB header.** OpenRGB sees only "Addressable 1, up to 120 LEDs". ARGB is a one-way data line, so nothing can find out which fans or strips are plugged in. Today the user adds them with + Fan / + Strip and types each LED count.

## The idea

Make a library of small JSON files, one per product, that anyone can add to through a pull request.

```
components/<vendor>/<product>.json
```

```json
{
  "name": "UNI FAN SL120",
  "vendor": "Lian Li",
  "kind": "fan",
  "size": [120, 120],
  "leds": [[60, 8], [78, 13], ...],
  "match": { "device": "...", "vendor": "...", "zone": "...", "leds": 16 }
}
```

- `leds` lists the LED positions in wiring order, in millimetres. A fan with an inner and outer ring then looks right, instead of being drawn as a plain circle.
- `match` is optional and only for things OpenRGB can name: a device, a zone, or a port on a hub that reports its fans (Lian Li Uni Hub, Corsair Commander Core).

## How Lumen would use it

- **Automatic match.** When a detected device or zone matches a `match` rule, Lumen uses that file's layout instead of its guessed line.
- **Picker.** + Fan / + Strip opens a searchable list of components rather than asking for a bare LED count. ARGB headers can't be detected, so the user still picks, but never types positions.
- **Export.** A button in the piece inspector saves a laid-out fan or strip as a component file, ready to share.

## Where the files come from

1. **Built-in:** the repo's `components/`, compiled into the binary, so it works offline.
2. **Local:** `~/.config/lumen/components/`, for the user's own files.
3. **Later, optional:** "check for new components", which downloads the latest index from the GitHub repo between releases.

## Checks for contributions

A test runs in CI and checks every file against a schema:

- the LED count matches the positions;
- there are no duplicate products;
- no two `match` rules overlap.

CONTRIBUTING.md would explain how to count LEDs and find the wiring order. Identify (I) and "Run the LEDs the other way" already help with that.

The format is Lumen's own. Don't copy SignalRGB's component files: their licence isn't ours to reuse.

## Order

1. The picker and the export button. These solve the ARGB header case, where users struggle most.
2. Automatic matching for whole devices. OpenRGB already gets their LED counts right, so this is only about shape.
3. Downloaded updates.
