# Changelog

All notable changes to this project will be documented in this file.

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
