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

T.test("a reused ID or another owned car must not supply a different car's tuning", function()
    FleetCache.clear()
    local model = vise.mm3_64("akane")
    FleetCache.record_tuned(model, 72, {6, 6, 6, 6, 6}, 600, 580, false)
    T.equal(FleetCache.resolve(vise.mm3_64("elegy"), 72, nil).source, "STOCK")
    T.equal(FleetCache.resolve(model, 73, nil).source, "STOCK")
    T.equal(FleetCache.resolve(model, 72, nil).source, "TUNED")
    T.equal(FleetCache.resolve(model, nil, nil).source, "TUNED")
    FleetCache.clear()
end)

T.test("an unowned street car must never overwrite an owned car's tuned stats", function()
    FleetCache.clear()
    local model = vise.mm3_64("akane")
    T.equal(FleetCache.record_tuned(model, 88, { 8.5, 9.0, 7.5, 6.0, 5.5 }, 720, 490, true), true)
    -- Street car of the same model (owned_id = 0) must not clobber the owned car in by_model
    T.equal(FleetCache.record_tuned(model, 0, { 4.3, 5.0, 3.5, 4.3, 3.0 }, 431, 296, false), false)
    local by_m = FleetCache.resolve(model, nil, nil)
    T.truthy(by_m ~= nil)
    if by_m then
        T.equal(by_m.source, "TUNED")
        T.equal(by_m.road, 720)
        T.equal(by_m.has_boost, true)
    end
    -- Reload from storage and verify the owned record stays authoritative
    FleetCache.save()
    FleetCache.load()
    local reloaded = FleetCache.resolve(model, nil, nil)
    T.truthy(reloaded ~= nil)
    if reloaded then
        T.equal(reloaded.road, 720)
    end
    FleetCache.clear()
end)
