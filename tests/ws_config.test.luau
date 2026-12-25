local T = require("vise_test")
local ConfigMod = require("ws_config")

T.test("returns expected default configuration", function()
    local d = ConfigMod.defaults()
    T.equal(d.enabled, true)
    T.equal(d.unlock_waink_stats, true)
    T.equal(d.allow_in_vehicle, true)
    T.equal(d.compare_racing_class, true)
    T.equal(d.compare_stat_bars, true)
    T.equal(d.storage_tab_switch, true)
    T.equal(d.show_idle_vehicle_meters, true)
    T.equal(d.lang, "ru")
end)

T.test("sanitizes out-of-range values and disables core flags when mod is off", function()
    local c = ConfigMod.sanitize({
        enabled = false,
        scan_range_m = 999,
        lang = "fr",
        unlock_waink_stats = true,
    })
    T.equal(c.enabled, false)
    T.equal(c.scan_range_m, 150)
    T.equal(c.lang, "ru")

    local payload = ConfigMod.to_core_payload(c)
    T.equal(payload.unlockWainkStats, false)
    T.equal(payload.allowInVehicle, false)
    T.equal(payload.compareRacingClass, false)
    T.equal(payload.compareStatBars, false)
    T.equal(payload.storageTabSwitch, false)
    T.equal(payload.showIdleVehicleMeters, false)

    local low = ConfigMod.sanitize({ scan_range_m = 5, lang = "en" })
    T.equal(low.scan_range_m, 25)
    T.equal(low.lang, "en")
end)
