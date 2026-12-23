local T = require("vise_test")
local FleetCache = require("ws_fleet_cache")
local VehicleDb = require("ws_vehicle_db")

T.test("stock vehicle database loads 250+ vehicles and resolves known model", function()
    T.truthy(VehicleDb.COUNT >= 250)
    local akane_hash = vise.mm3_64("akane")
    local rec = VehicleDb.lookup(akane_hash)
    T.truthy(rec ~= nil)
    if rec then
        T.equal(rec.road, 431)
        T.equal(rec.offroad, 296)
        T.equal(rec.bars[1], 4.3)
        T.equal(rec.bars[2], 5.0)
    end
end)

T.test("resolves stats in strict LIVE -> TUNED -> STOCK priority cascade", function()
    FleetCache.clear()
    local akane_hash = vise.mm3_64("akane")

    local stock = FleetCache.resolve(akane_hash, nil, nil)
    T.truthy(stock ~= nil)
    if stock then
        T.equal(stock.source, "STOCK")
        T.equal(stock.road, 431)
    end

    local changed = FleetCache.record_tuned(akane_hash, 42, { 6.1, 6.8, 4.9, 5.0, 4.2 }, 520, 345, true)
    T.equal(changed, true)
    -- Duplicate identical write should return false
    T.equal(FleetCache.record_tuned(akane_hash, 42, { 6.1, 6.8, 4.9, 5.0, 4.2 }, 520, 345, true), false)

    local tuned = FleetCache.resolve(akane_hash, 42, nil)
    T.truthy(tuned ~= nil)
    if tuned then
        T.equal(tuned.source, "TUNED")
        T.equal(tuned.road, 520)
        T.equal(tuned.offroad, 345)
        T.equal(tuned.has_boost, true)
    end

    local live = FleetCache.resolve(akane_hash, 42, {
        bars = { 7.0, 7.2, 5.5, 5.1, 4.5 },
        road = 560,
        offroad = 360,
        has_boost = true,
    })
    T.truthy(live ~= nil)
    if live then
        T.equal(live.source, "LIVE")
        T.equal(live.road, 560)
    end

    FleetCache.clear()
    T.equal(FleetCache.count(), 0)
end)

T.test("persists trunk storage capacity per vehicle model across reload", function()
    FleetCache.clear()
    local akane_hash = vise.mm3_64("akane")
    T.equal(FleetCache.get_storage_cap(akane_hash), 0)

    T.equal(FleetCache.record_storage_cap(akane_hash, 4), true)
    -- Duplicate value returns false; out-of-range rejected
    T.equal(FleetCache.record_storage_cap(akane_hash, 4), false)
    T.equal(FleetCache.record_storage_cap(akane_hash, 0), false)
    T.equal(FleetCache.get_storage_cap(akane_hash), 4)

    -- Reload from vise.storage and verify value persists
    FleetCache.load()
    T.equal(FleetCache.get_storage_cap(akane_hash), 4)

    FleetCache.clear()
    T.equal(FleetCache.get_storage_cap(akane_hash), 0)
end)
