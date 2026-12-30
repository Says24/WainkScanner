# WAiNK Scanner development history

The entries below reproduce internal notes between public versions 1.1.1 and 1.2.0. Their build numbers are local identifiers. Later changes supersede earlier experiments. See the [public changelog](../CHANGELOG.md) for what ships.

## [1.2.19]

- Recover display-case comparisons directly from the live weapon panel controller when the shop menu moves independently. Validate single exclusive frames and keep personal modification previews native.

## [1.2.18]

- Refresh weapon thumbnails and ownership badges after returning from Modify, menu relocation, and delayed list updates.
- Compare display-case firearms and single exclusive variants with the equipped firearm of the same class.
- Keep the wheel's opening inventory through delayed trunk activation and LT/RT browsing.

## [1.2.17]

- Resolve attachment categories from the shop selection and item sets, including iron sights and triggers that have no MODS icon.
- Reset and recheck comparisons on focus changes, UI refreshes and row relocation. Preserve native part previews.

## [1.2.16]

- In Modify > Attachments, show the selected installed part's contribution versus the factory slot, keeping the rest of the build. Leave individual part previews to the game.

## [1.2.15]

- Compare shop weapons, including owned and modified ones, with the equipped firearm of the same class. Hide differences for an empty slot or the reference weapon itself.
- Check equipment on each selection and refresh the visible card when a delayed equip completes. Keep the wheel's opening snapshot separate.
- Remove the stock comparison option. The existing shop comparison toggle now covers both pages and all weapons in the carousel.

## [1.2.14]

- Read magazine capacity from the installed part on the selected gun, including weapons outside the active loadout.
- Use the game's arrow textures, colors and integer labels in the magazine row. Remove the delayed text replacement and its Luau module.
- Limit shop comparisons to the weapon carousel. Clear the mod's comparison when browsing attachments and leave workbench previews to the game.

## [1.2.13]

- Refresh native weapon thumbnails after shop menu changes and ignore panel visibility events when tracking selection.
- Check the selected gun's installed magazine against its stock capacity even when all four stat bars match. Discard delayed magazine labels when the selection changes.

## [1.2.12]

- Read the selected vehicle's bags on every page and show the vehicle-with-bag symbol above the left end of the header when bags are present.
- Match the WAiNK storage row directly during construction. Keep the vehicle selection through changes to seat text, list wrappers and page type.
- Extend the native HUD and shop layouts in memory on matching 1.0.2.1 resources. Leave other layouts and game files untouched.

## [1.2.11]

- Bind WAiNK bag details to the vehicle used by the native header and seat query. Keep the row visible when the viewfinder closes or the last aim sample expires.
- Check that the selected row still belongs to the displayed vehicle panel. Skip intermediate placeholders while the inventory read is pending.

## [1.2.10]

- Read each bag and price its contents when vehicle details open. Compare available buyers per category within each bag and include stack quantities.
- Remove the 30-minute vehicle price cache. A vehicle event triggers a fresh inventory read. Tooltip and event amounts are used for diagnostics only.
- Keep the bag count visible if valuation fails. A verified empty bag contributes zero.

## [1.2.9]

- Share trunk inspection and native bag formatting across Y Hotel, Scooter Bros, the WAiNK scanner and both Pay 'n' Spray vehicle views.
- Place the game's vehicle-with-bag icon between count and value. Keep the existing body condition and profile fields.
- Retain the last event per vehicle for up to 30 minutes. Show a dash for ambiguous cards or unavailable values.

## [1.2.8] — diagnostic build

- Add a native Bags row to the Y Hotel vehicle details page. Count distinct bags in the selected car's trunk and show a recent positive maximum loot value reported for that vehicle ID.
- Log inventory reads, vehicle events and map tooltip amounts separately under `[WS-BAGS]`. A dash indicates missing or conflicting data. In-game verification is pending.

## [1.2.7]

- Synchronize the native hotel list at both ends of a wrap and ignore spacer focus events.
- Count usable seats in the hotel, Scooter Bros and Pay ’n’ Spray panels.
- Dispatch confirmed garage picks from the native script tick, wait through the phone animation and log the valet handoff. Remove both invalid prompt-handle checks on player index zero.

## [1.2.6]

- Extend the native hotel vehicle picker with owned garage cars and the Scooter Bros stats panel.
- Verify the selected vehicle ID before passing garage deliveries to the hotel valet.
- Remove custom gameplay overlays, fallback hotkeys and the in-car fallback display.

## [1.2.3] - 2026-12-29

### Fixed
- **Weapon inventory stat inspection (exact 2-level GTA VI hierarchy):** `inspectGun()` now mirrors `shared::func_68C32D` by recursively traversing `weaponGuid -> receiver -> attachments` via `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD` (`0xD4C7C4BB3265B7A0`), checking installed status with `0x0AAC99DD4E228B5E`, handling default sub-items (`0x2E5B68EBD9A750A6`) / unique frames (`0x3AA8CD12`), and deduplicating attachments by slot (`ITEMDATABASE::_ITEMDATABASE_GET_DEFAULT_ITEM_SLOT`).
- **Stock magazine capacity & stock-stat validation:** added the exact `shared::func_1A3D0B` stock preset table (`weaponpreset_*_standard`) for `WEAPON::_GET_MAX_AMMO_IN_CLIP_BY_ITEM` and `WEAPON::_GET_WEAPON_LINKED_ITEMS`, and validated catalog model sniffing against panel `potential` stock stats to prevent cross-class comparisons.
- **GC-compaction-safe comparison header & non-firearm cleanup:** `Header` ownership now survives RAGE VM heap relocation via typeInfo/field invariants, and stale headers are cleared when switching to non-firearm wheel slots, non-firearm shop items (melee/ammo/armor), or changing shop tabs.
- **Weapon wheel close & slot tracking:** releasing `LB` on any slot `0..7` (`root+0x118 == 0`) now reliably resets the session and clears `wheelOpen`; unfocused non-scrollable slots (`total <= 1 && index == 0`) are no longer misclassified as empty trunk slots.
- **Shop refresh & R3 bundle browsing:** shop inventory snapshots now refresh on tab switches / debounced intervals after purchases or tuning, and scrolling across multiple Bundles on Page 2 (`R3`) stays in Bundle mode instead of falling back to Catalog mode.
- **R3 magazine text backend & formatting:** prioritized paired `VISE::_SET_TEXT_LABEL` / `VISE::_CLEAR_TEXT_LABEL` and switched to clean ASCII `"30 (+10)"` / `"8 (-4)"` formatting (removing unverified `~g~`/`~r~` Scaleform tags).

## [1.2.2] - 2026-12-27

### Added
- **Weapon Stats Comparison** across the `LB` weapon wheel (hands & `LT`/`RT` trunk slot baseline), gun shop tuned/unique models (vs stock), gun shop catalog (vs equipped firearm of the same class), native `PAN_Secondary_Header` reference weapon banner, and `R3` Page 2 magazine capacity deltas — with independent VISE menu toggles and RU/EN localization.
- Fixed-size tick-thread `ITEMDATABASE` effect & model metadata caches, `LocalizedText` reuse across `LT`/`RT` scrolls, empty trunk `+` slot protection, and strict `debug_log` gating for zero release log spam or UI stalls.
