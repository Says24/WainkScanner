<!-- repo-only -->
![WAiNK Scanner](docs/images/banner.jpg)
<!-- /repo-only -->

# WAiNK Scanner, Scooter Bros & Weapon Stats

[Русская версия](README.ru.md) · [Changelog](CHANGELOG.md)

Extends the native **WAiNK** scanner, vehicle stats panels (**Pay 'n' Spray**, **Scooter Bros**, **Y Hotel**), and adds firearm stat comparisons in the weapon wheel, trunk, and gun shop. Everything runs through the game's built-in UI with no custom overlays.

## Features

- **Instant WAiNK stats:** unlocks all 3 native stat pages (`R3`) and the nitrous indicator immediately on scan — no need to sit in the vehicle first. *Whip It Good* progression stays intact.
- **Vehicle comparison:** green/red stat bar and rating comparison against your current or last active vehicle.
- **In-vehicle scanning:** unlocks the WAiNK phone icon while seated and adds quick activation via `D-Pad Up + RB` (or `Up + E` on keyboard).
- **Pay 'n' Spray, Scooter Bros & Y Hotel:** shows the native stats panel and comparison in Stored Vehicles, the Scooter Bros app, and the Y Hotel vehicle request menu (`R3` / `C` to flip pages).
- **Y Hotel vehicle delivery:** call vehicles from your garage directly via the hotel room phone or concierge.
- **Trunk bags & loot value:** displays bag count and estimated loot value in WAiNK, Scooter Bros, Y Hotel, and Pay 'n' Spray.
- **Weapon comparison:**
  - **Weapon wheel & trunk:** compares against your equipped firearm (and against the slot's original weapon while browsing the trunk with `LT` / `RT`).
  - **Gun shop & Modify:** compares catalog and display-case firearms against your equipped weapon of the same class, shows magazine capacity difference on page 2, and displays the effect of installed parts in **Modify**.

<!-- repo-only -->
## Screenshots

| In-vehicle WAiNK scan & rating comparison | Gun shop — weapon comparison vs equipped |
|---|---|
| ![In-vehicle WAiNK scan](docs/images/scan-in-vehicle.jpg) | ![Gun shop weapon comparison](docs/images/weapon-shop-compare.jpg) |

| Pay 'n' Spray — Stored Vehicles stats panel | Scooter Bros — garage stats & comparison |
|---|---|
| ![Pay 'n' Spray stored vehicles comparison](docs/images/pay-n-spray-stored.jpg) | ![Scooter Bros stats comparison](docs/images/scooter-bros-stats.jpg) |

| First-person scan from the driver's seat | Y Hotel — vehicle delivery, specs & trunk bags |
|---|---|
| ![First-person WAiNK scan](docs/images/scan-first-person.jpg) | ![Y Hotel vehicle delivery and trunk bags](docs/images/hotel-delivery-bags.jpg) |
<!-- /repo-only -->

## Requirements

- **Grand Theft Auto VI** — build `1.0.2.1` (offline single-player)
- **VISE (VI Script Extender)** — `v1.2.1` or newer ([letilav0/VISE](https://github.com/letilav0/VISE))
- Any Windows PC runner with VISE installed (`VODKA`, etc.)
- **Microsoft Visual C++ Redistributable 2022 (x64)**

## Installation

1. Back up your save files.
2. Open your runner's **VISE** folder (the directory containing `vise.ini`, `plugins/`, and `scripts/`).
3. Download `WainkScanner-v1.2.0.zip` from [Releases](https://github.com/Says24/WainkScanner/releases) and extract it there, replacing existing files:

```text
<runner VISE folder>/
├── plugins/
│   └── WainkScanner.asi
└── scripts/
    ├── waink_scanner.luau
    └── lib/
        └── ws_*.luau
```

> Do not extract mod files into the game's `.rpf` root folder — VISE loads plugins and scripts from the runner directory. When updating from an older version, replace both `WainkScanner.asi` and `scripts/`.

## Uninstall

Delete the following files from your runner's VISE folder:
- `plugins/WainkScanner.asi`
- `scripts/waink_scanner.luau`
- `scripts/lib/ws_*.luau`

## Controls & Settings

| Input | Action |
|---|---|
| `D-Pad Up + RB` / `Up + E` (in vehicle) | Open native WAiNK scanner (`B` / `Esc` to exit; `Space` for handbrake while scanning) |
| `R3` / `C` | Cycle stat pages (3 pages in WAiNK; 2 pages in Pay 'n' Spray, Scooter Bros, and Y Hotel) |
| `F4` or `Insert` | VISE menu → **WAiNK Scanner** (toggle features, scan range, RU/EN language, reset cache) |

## Notes

- **Mod compatibility:** compatible with **ViceGarage** and **ViceGaragePics** (supports expanded garages up to 512 vehicles).
- **Body condition in Stored Vehicles:** stored cars are not spawned in the world, so `-` is shown instead of your current car's wear.
- **Vehicle type & trunk capacity:** cached automatically on first drive, WAiNK scan, or Pay 'n' Spray inspection.

<!-- repo-only -->
## Building from Source

Requires Visual Studio 2022 (C++20, MSVC x64), CMake 3.24+, and the **[VISE Developer SDK](https://github.com/letilav0/VISE/releases)**.

```powershell
cmake -S native -B build -A x64 -DVISE_DIR="C:/path/to/VISE-SDK/lib/cmake/VISE"
cmake --build build --config Release
```

The compiled plugin is output to `build/Release/WainkScanner.asi`.
<!-- /repo-only -->

## Troubleshooting

- If the mod does not load, check `vise.log` in your VISE folder for `[WAiNK Scanner] v1.2.0 loaded` and `C++ core connected (hooks=36/36)`.
- When reporting a bug, attach `vise.log` along with your runner name and VISE version.

## License

Released under the [MIT License](LICENSE).

An independent, unofficial modification for offline single-player use. Contains no game assets and is not affiliated with or endorsed by Rockstar Games or Take-Two Interactive.

<!-- repo-only -->
LibertyCity.net - https://libertycity.net/user/Says24/
<!-- /repo-only -->
