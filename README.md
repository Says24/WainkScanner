![WAiNK Scanner](docs/images/banner.jpg)

# WAiNK Scanner

[Русская версия](README.ru.md)

Extends the native **WAiNK** vehicle scanner and **Pay 'n' Spray** stats panel in Grand Theft Auto VI (Offline Story Mode) for **VISE**. All features work directly through the game's built-in UI without replacing it with custom overlays.

## Features

- **Instant WAiNK vehicle stats:** Unlocks all 3 native stat pages (`R3`) and the nitrous/boost indicator immediately on scan without having to sit in the vehicle first. *Whip It Good* discovery progression remains intact.
- **Comparison against your last active vehicle:** Displays native green/red deltas on both the 5 upper stat bars and the bottom Road / Off-Road rating (arrows + numeric difference).
- **Use WAiNK inside vehicles:** Unlocks the WAiNK app icon in the phone while seated and adds a quick `D-Pad Up + RB` trigger (configurable to `Up + RB`, `Hold Up`, or `Phone icon only`). Handbrake and drive-by aim are suppressed only while the scanner is active, and targeting locks onto external vehicles instead of your own car.
- **Pay 'n' Spray "Stored Vehicles" panel:** Scrolling through stored vehicles updates the native bottom-right `stat_info_panel` to show the selected vehicle's stats, comparison vs. your current car, and page 2 details (`R3`: vehicle class, era/segment, seats, specialty shop with icon, and trunk capacity). Moving onto an empty slot or switching back to Services restores your current vehicle cleanly.

## Screenshots

| In-vehicle WAiNK scan & rating comparison | First-person scan from the driver's seat |
|---|---|
| ![In-vehicle WAiNK scan](docs/images/scan-in-vehicle.jpg) | ![First-person WAiNK scan](docs/images/scan-first-person.jpg) |

| External vehicle targeting from inside a car | Pay 'n' Spray — Stored Vehicles stats panel |
|---|---|
| ![In-vehicle targeting prompt](docs/images/scan-targeting.jpg) | ![Pay 'n' Spray stored vehicles comparison](docs/images/pay-n-spray-stored.jpg) |

## Requirements

- **Grand Theft Auto VI** —  build `1.0.2.1`
- **VISE (VI Script Extender)** — `v0.9.7` or newer ([letilav0/VISE](https://github.com/letilav0/VISE))
- Any Windows PC runner with VISE installed
- **Microsoft Visual C++ Redistributable 2022 (x64)**

## Installation

1. Back up your save files.
2. Make sure **VISE `0.9.7+`** is installed in your runner's VISE folder (the directory containing `vise.ini`, `plugins/`, and `scripts/`):
   - **VODKA:** main `VODKA\` folder (next to `vodka.exe`)
   - **Other runners:** the runner folder containing `vise.ini` (typically `<runner>\` or `<runner>\bin\`)
3. Download the latest `WainkScanner-v1.0.0.zip` from the [Releases](https://github.com/Says24/WainkScanner/releases) page and extract it directly into that folder, preserving the `plugins/` and `scripts/` structure:

```text
VODKA/   # (or your runner's VISE folder)
├── plugins/
│   └── WainkScanner.asi
└── scripts/
    ├── waink_scanner.luau
    └── lib/
        └── ws_*.luau
```

> Do not extract mod files into the game's `.rpf` root folder. VISE loads plugins and scripts from the runner directory.

## Uninstall

Delete the following files from your runner's VISE folder (e.g. `VODKA/`):
- `plugins/WainkScanner.asi`
- `scripts/waink_scanner.luau`
- `scripts/lib/ws_*.luau`

## Controls & Settings

| Input | Action |
|---|---|
| `D-Pad Up + RB` (in vehicle) | Open native WAiNK scanner (stays open while holding `D-Pad Up`; press `B` to exit) |
| `R3` | Cycle 3 stat pages (Stats / Details / Collapsed) |
| `F4` or `Insert` | Open VISE menu -> **WAiNK Scanner** (toggle features, trigger mode, scan range, RU/EN language, cache reset, debug log) |

## Notes & Known Limitations

- **Body Condition in "Stored Vehicles":** Stored vehicles are not spawned in the world, so live body wear is shown as `—` instead of leaking your current vehicle's condition.
- **Storage Capacity (Trunk) in "Stored Vehicles":** Cached per vehicle model the first time you open page 2 (`R3`) on that model in WAiNK or Pay 'n' Spray, then displayed automatically on future sessions. Before first inspection, it displays `—`.

## Building from Source

Requires Visual Studio 2022 (C++20, MSVC x64), CMake 3.24+, and the **[VISE Developer SDK](https://github.com/letilav0/VISE/releases)**.

```powershell
cmake -S native -B build -A x64 -DVISE_DIR="C:/path/to/VISE-SDK/lib/cmake/VISE"
cmake --build build --config Release
```

The compiled plugin is output to `build/Release/WainkScanner.asi`.

### Running Luau Tests

Using the VISE Offline Luau kit:

```powershell
luau-compile.exe --null scripts\*.luau scripts\lib\*.luau tests\*.test.luau
vise-mod-test.exe scripts --tests tests --natives path\to\natives.1.0.2.1.json
```

## Troubleshooting

- If the mod does not load, verify your VISE version (`0.9.7+`) and check `vise.log` in your runner's VISE folder (e.g. `VODKA/`) for `[WAiNK Scanner] hooks active: waink=5/5 panel=2/2 lists=5/5`.
- For bug reports, enable **Verbose diagnostic logs** in the in-game menu (`F4` -> WAiNK Scanner), reproduce the issue, and attach `vise.log` along with your runner name and VISE version.

## License & Disclaimer

Released under the [MIT License](LICENSE).

This is an independent, unofficial modification for offline single-player use. It contains no game assets or copyrighted material and is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
