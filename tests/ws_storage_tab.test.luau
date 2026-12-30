local T = require("vise_test")
local StorageTab = require("ws_storage_tab")
local ConfigMod = require("ws_config")
local FleetCache = require("ws_fleet_cache")
local VehicleDb = require("ws_vehicle_db")

T.test("Stored Vehicles tab (0x79EE712B) applies focused car stats and restores current car on exit", function()
    local cur_model_num = 0x000112233445566
    local cur_model_hex = string.format("%016X", cur_model_num)
    local elegy_hex = string.sub(vise.mm3_64("elegy"), 3)
    local elegy_rec = VehicleDb.lookup(elegy_hex)
    T.truthy(elegy_rec ~= nil)

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("STREAMING::IS_MODEL_A_VEHICLE", "b", true)
    T.fake("VEHICLE::_GET_VEHICLE_MAKE_NAME_HASH_FROM_MODEL", "u32", 0x11223344)
    T.fake("VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u32", 0x55667788)
    T.fake("HUD::_CREATE_LOCALIZED_TEXT", "u64", 0x12345678)

    -- Feed live engine stock stats for current car so baseline is valid inside mod VM
    vise.events.emit("ws:db:result", {
        modelHex = cur_model_hex,
        bars = { 4.3, 5.0, 3.5, 4.3, 3.0 },
        road = 431,
        offroad = 296,
    })
    T.wait(100)
    T.clear_events()

    -- Enter service menu and focus a stored vehicle (elegy) in "На хранении" tab
    vise.events.emit("ws:ui:screen", { screen = "shop", open = true, ptr = "0x100000" })
    vise.events.emit("ws:ui:shop_focus", { tabStorage = true, focusIdx = 2, itemHash = 9991, modelHex = elegy_hex })
    T.wait(120)

    local applies = T.events("ws:panel:apply")
    T.truthy(#applies >= 1)
    local p = applies[#applies].payload
    T.equal(p.compareBars, true)
    T.equal(p.compareRacing, true)
    T.equal(p.modelHex, elegy_hex)
    T.equal(p.makeLoc, "0x0000000012345678")
    T.equal(p.modelLoc, "0x0000000012345678")
    T.truthy(p.baseBars ~= nil)

    -- Switch away from "На хранении" -> mod must emit ws:panel:restore cleanly
    T.clear_events()
    vise.events.emit("ws:ui:shop_focus", { tabStorage = false, focusIdx = 0, itemHash = 0, modelHex = "" })
    T.wait(120)
    local restores = T.events("ws:panel:restore")
    T.truthy(#restores >= 1)
end)

T.test("Collects trunk storage capacity from Pay 'n' Spray & WAiNK and passes it to ws:panel:apply", function()
    StorageTab.reset_for_test()
    FleetCache.clear()
    local cfg = ConfigMod.defaults()
    local elegy_hex = string.sub(vise.mm3_64("elegy"), 3)
    local waink_model_num = 0x000223344556677
    local waink_model_hex = string.format("%016X", waink_model_num)

    -- 1. Direct capture from Pay 'n' Spray (modelHex provided)
    StorageTab.on_storage_cap_event({ src = "shop", cap = 6, modelHex = elegy_hex })
    T.equal(FleetCache.get_storage_cap(elegy_hex), 6)

    -- 2. Entity-handle capture from WAiNK (focusHex resolved on script tick)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", waink_model_num)
    StorageTab.on_storage_cap_event({ src = "waink", cap = 4, focusHex = "01000000000000000000000000000000" })
    StorageTab.tick(cfg, 0.016)
    T.equal(FleetCache.get_storage_cap(waink_model_hex), 4)

    -- 3. Stored Vehicles panel apply forwards persisted storageCap to C++
    T.fake("STREAMING::IS_MODEL_A_VEHICLE", "b", true)
    T.fake("VEHICLE::_GET_VEHICLE_MAKE_NAME_HASH_FROM_MODEL", "u32", 0x11223344)
    T.fake("VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u32", 0x55667788)
    T.fake("HUD::_CREATE_LOCALIZED_TEXT", "u64", 0x12345678)
    T.clear_events()
    StorageTab.on_screen_event({ screen = "shop", open = true, ptr = "0x100000" })
    StorageTab.on_shop_focus_event({ tabStorage = true, focusIdx = 1, itemHash = 4321, modelHex = elegy_hex })
    StorageTab.tick(cfg, 0.016)

    local applies = T.events("ws:panel:apply")
    T.truthy(#applies >= 1)
    T.equal(applies[#applies].payload.storageCap, 6)
    T.equal(applies[#applies].payload.itemHash, 4321)

    cfg.enabled = false
    T.clear_events()
    StorageTab.tick(cfg, 0.016)
    StorageTab.tick(cfg, 0.016)
    T.equal(#T.events("ws:panel:restore"), 1)
    T.equal(StorageTab.is_storage_tab_active(), false)

    FleetCache.clear()
end)

T.test("unindexed stored vehicle retries ws:db:query after cooldown and applies on result", function()
    StorageTab.reset_for_test()
    FleetCache.clear()
    local cfg = ConfigMod.defaults()
    local unknown_hex = "0000000000099988"

    T.fake("STREAMING::IS_MODEL_A_VEHICLE", "b", true)
    T.fake("VEHICLE::_GET_VEHICLE_MAKE_NAME_HASH_FROM_MODEL", "u32", 0x11223344)
    T.fake("VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u32", 0x55667788)
    T.fake("HUD::_CREATE_LOCALIZED_TEXT", "u64", 0x12345678)

    T.clear_events()
    StorageTab.on_screen_event({ screen = "shop", open = true, ptr = "0x100000" })
    StorageTab.on_shop_focus_event({ tabStorage = true, focusIdx = 1, itemHash = 7771, modelHex = unknown_hex })
    StorageTab.tick(cfg, 0.016)
    T.equal(#T.events("ws:db:query"), 1)

    -- Immediate retry within cooldown is suppressed
    StorageTab.on_shop_focus_event({ tabStorage = true, focusIdx = 1, itemHash = 7771, modelHex = unknown_hex })
    StorageTab.tick(cfg, 0.5)
    T.equal(#T.events("ws:db:query"), 1)

    -- After 2s cooldown expires, ws:db:query retries cleanly
    StorageTab.on_shop_focus_event({ tabStorage = true, focusIdx = 1, itemHash = 7771, modelHex = unknown_hex })
    StorageTab.tick(cfg, 2.0)
    T.equal(#T.events("ws:db:query"), 2)

    -- Once engine returns stock ratings, panel applies cleanly
    FleetCache.record_runtime_stock(unknown_hex, { 5.0, 5.5, 4.5, 4.0, 3.5 }, 480, 310)
    StorageTab.on_db_result(unknown_hex)
    StorageTab.tick(cfg, 0.016)
    local applies = T.events("ws:panel:apply")
    T.equal(#applies, 1)
    T.equal(applies[1].payload.modelHex, unknown_hex)
    T.equal(applies[1].payload.road, 480)

    StorageTab.reset_for_test()
    FleetCache.clear()
end)
