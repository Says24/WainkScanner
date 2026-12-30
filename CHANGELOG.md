# Changelog

## [1.2.0] - 2026-12-31

### Added
- **Weapon comparison in the weapon wheel & trunk:** compares firearms against the weapon in hand (and against the slot's initial weapon when browsing the trunk with `LT` / `RT`).
- **Weapon comparison in gun shops & Modify:** compares catalog and display-case firearms against your equipped weapon of the same class, adds magazine capacity comparison on page 2, and shows the effect of installed parts in **Modify**.
- **Y Hotel vehicle delivery:** lets you call your garage vehicles from the hotel phone or concierge menu, complete with the native vehicle stats panel.
- **Trunk bags & loot value:** displays the number of bags in the trunk and estimated loot value in WAiNK, Scooter Bros, Y Hotel, and Pay 'n' Spray.
- **Keyboard shortcut for in-vehicle WAiNK:** `Up + E` alongside `D-Pad Up + RB`, plus `Space` for handbrake while scanning.

### Improved
- In-vehicle scanning responsiveness and camera/exit behavior.
- Vehicle stats comparison accuracy when switching cars and browsing garage lists.

### Fixed
- Fixed stale stats and ratings carrying over after switching vehicles or leaving menus.
- Fixed street cars overwriting tuned stats of owned garage vehicles of the same model.

## [1.1.1] - 2026-12-27

### Added
- Full compatibility with **ViceGarage** (`ViceGarage.asi`) and **ViceGaragePics** (`ViceGaragePics.asi`): resolved VISE hook collisions by moving internal hooks to non-conflicting core callees and expanded internal garage card / cache capacities (up to 512 cards) for expanded garages.

### Improved
- **Pay 'n' Spray stats panel:** removed the empty collapsed 3rd page so `R3` / `C` cycles directly between the 2 data pages (Stats <-> Specs, 2-dot indicator), and ensured the panel always opens expanded on Page 1 by default.

### Fixed
- Fixed Scooter Bros vehicle stats panel leaking into unrelated Picker menus (such as street race selection and gym weight selection).
- Fixed Pay 'n' Spray "Stored Vehicles" tab switch (`LB` / `RB`) occasionally latching onto the last car in the list instead of the active bay vehicle.

## [1.1.0] - 2026-12-25

### Added
- Native bottom-right vehicle stats panel in the in-phone **Scooter Bros** app (`My Vehicles` / garage list & delivery submenu) with 2-page flipping (`R3` / `C`), green/red comparison against your last active vehicle, tuned stats from Fleet Cache, automatic hiding on empty slots / Pause Menu / Photo Mode, and full support for language/save reloads.
- Automatic vehicle class **Type** harvesting & persistent disk caching (from active vehicles, WAiNK scans, and Pay 'n' Spray) for both Scooter Bros and Pay 'n' Spray "Stored Vehicles".

### Improved
- Direct engine catalog lookups for vehicle seats, era/segment, and specialist shop profile.
- GC-safe DataBinding tracking across RAGE VM reloads and language switches.

## [1.0.0] - 2026-12-23

### Added
- Immediate unlock of all 3 native WAiNK stat pages (`R3`) and nitrous indicator without sitting in a vehicle first, while preserving *Whip It Good* discovery progression.
- Native green/red comparison on all 5 stat bars and the bottom Road / Off-Road rating against the player's current or last active vehicle.
- In-vehicle WAiNK support via `D-Pad Up + RB` (configurable in menu: `Up + RB` combo, `Hold Up`, or phone icon only) with automatic handbrake and drive-by suppression while active, plus external vehicle focus lock excluding the player's own vehicle.
- Pay 'n' Spray "Stored Vehicles" tab integration: switches the native bottom-right `stat_info_panel` to the highlighted stored vehicle across all 3 pages (stats + comparison, type, era/segment, seats, specialty shop profile with icon, and cached trunk capacity), and cleanly restores the bay vehicle on empty slots or when returning to Services.
- Persistent disk cache for tuned vehicle stats and trunk storage capacity (collected automatically when viewing page 2 in Pay 'n' Spray or WAiNK).
- In-game VISE settings menu (`F4` / `Insert` -> WAiNK Scanner) with RU/EN localization and opt-in diagnostic logging.
