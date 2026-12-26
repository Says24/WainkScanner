![WAiNK Scanner](docs/images/banner.jpg)

# WAiNK Scanner & Scooter Bros Stats

[Русская версия](README.ru.md)

Extends the native **WAiNK** vehicle scanner, **Pay 'n' Spray** stats panel, and the in-phone **Scooter Bros** vehicle delivery app for **VISE**. All features work through the game's built-in UI without custom overlays.

## Features

- **Instant WAiNK vehicle stats:** Unlocks all 3 native stat pages (`R3`) and the nitrous/boost indicator immediately on scan - no need to sit in the vehicle first. *Whip It Good* discovery progression stays intact.
- **Comparison against your last active vehicle** (both stat bars and bottom ratings).
- **Use WAiNK inside vehicles:** Unlocks the WAiNK app icon in the phone while seated and adds a quick `D-Pad Up + RB` trigger.
- **Pay 'n' Spray "Stored Vehicles" tab:** Shows stats for the highlighted stored vehicle instead of only the car you drove in.
- **Scooter Bros phone app:** Displays the native bottom-right stats panel and comparison against your last active vehicle while browsing your garage or ordering delivery (2 pages via `R3` / `C`: performance stats and vehicle specs - type, era, seats, storage, and specialist profile).

## Screenshots

| In-vehicle WAiNK scan & rating comparison | First-person scan from the driver's seat |
|---|---|
| ![In-vehicle WAiNK scan](docs/images/scan-in-vehicle.jpg) | ![First-person WAiNK scan](docs/images/scan-first-person.jpg) |

| External vehicle targeting from inside a car | Pay 'n' Spray - Stored Vehicles stats panel |
|---|---|
| ![In-vehicle targeting prompt](docs/images/scan-targeting.jpg) | ![Pay 'n' Spray stored vehicles comparison](docs/images/pay-n-spray-stored.jpg) |

| Scooter Bros - garage stats & comparison | Scooter Bros - vehicle specs page (`R3` / `C`) |
|---|---|
| ![Scooter Bros stats comparison](docs/images/scooter-bros-stats.jpg) | ![Scooter Bros vehicle specs](docs/images/scooter-bros-specs.jpg) |

## Requirements

- **Grand Theft Auto VI** - build `1.0.2.1`
- **VISE (VI Script Extender)** - `v0.9.7` or newer ([letilav0/VISE](https://github.com/letilav0/VISE))
- Any Windows PC runner with VISE installed
- **Microsoft Visual C++ Redistributable 2022 (x64)**

## Installation

1. Back up your save files.
2. Make sure **VISE `0.9.7+`** is installed in your runner's VISE folder (the directory containing `vise.ini`, `plugins/`, and `scripts/`):
   - **VODKA:** main `VODKA\` folder (next to `vodka.exe`)
   - **Other runners:** the runner folder containing `vise.ini` (typically `<runner>\` or `<runner>\bin\`)
3. Download the latest `WainkScanner-v1.1.1.zip` from the [Releases](https://github.com/Says24/WainkScanner/releases) page and extract it directly into that folder, preserving the `plugins/` and `scripts/` structure:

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
| `R3` / `C` | Cycle stat pages (3 pages in WAiNK; 2 pages in Pay 'n' Spray and Scooter Bros) |
| `F4` or `Insert` | Open VISE menu -> **WAiNK Scanner** (toggle features, trigger mode, scan range, RU/EN language, cache reset, debug log) |

## Notes & Known Limitations

- **Mod compatibility:** Compatible with **ViceGarage** and **ViceGaragePics** (supports expanded garages up to 512 vehicles without hook conflicts).
- **Body Condition in "Stored Vehicles":** Stored vehicles are not spawned in the world, so live body wear is shown as `-` instead of leaking your current vehicle's condition.
- **Vehicle Type & Storage Capacity (Scooter Bros / "Stored Vehicles"):** Detected immediately for your active vehicle; for other garage vehicles, the exact vehicle class type and trunk capacity are cached to disk automatically on first drive, WAiNK scan, or Pay 'n' Spray inspection.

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

- If the mod does not load, verify your VISE version (`0.9.7+`) and check `vise.log` in your runner's VISE folder (e.g. `VODKA/`) for `[WAiNK Scanner] hooks active: waink=5/5 panel=2/2 lists=5/5 hud=4/4 scooter=5/5`.
- For bug reports, enable **Verbose diagnostic logs** in the in-game menu (`F4` -> WAiNK Scanner), reproduce the issue, and attach `vise.log` along with your runner name and VISE version.

## License & Disclaimer

Released under the [MIT License](LICENSE).

This is an independent, unofficial modification for offline single-player use. It contains no game assets or copyrighted material and is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.
