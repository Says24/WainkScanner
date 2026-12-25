-- WAiNK Scanner - main Luau entry point for GTA VI (1.0.2.1, VISE 0.9.7+).
-- Features:
--   1. Native 3-page WAiNK stats unlocked immediately without sitting in the vehicle.
--   2. WAiNK usable inside vehicles (Up + RB or phone icon) with automatic handbrake suppression.
--   3. Native green/red comparison on both the 5 stat bars and bottom Road/Off-Road rating vs last active vehicle.
--   4. Pay 'n' Spray "Stored Vehicles" (0x79EE712B) updates the native stat_info_panel across all 3 pages
--      and caches tuned stats & trunk storage capacity to disk.
--!strict

local Constants = require("ws_constants")
local ConfigMod = require("ws_config")
local FleetCache = require("ws_fleet_cache")
local Baseline = require("ws_baseline")
local StorageTab = require("ws_storage_tab")
local InCar = require("ws_incar")
local Overlay = require("ws_overlay")
local StatsMath = require("ws_stats_math")

local cfg: ConfigMod.Config = ConfigMod.load()
FleetCache.load()
Baseline.load()

local core_ready = false
local hooks_count = 0
local hooks_total = 16
local config_dirty = true
local clear_cache_pending = false
local ping_timer = 0.0

-- Restore hot-reload state if present
if type(vise.hot) == "table" and type(vise.hot.take) == "function" then
    local prev = vise.hot.take()
    if type(prev) == "table" and type(prev.cfg) == "table" then
        cfg = ConfigMod.sanitize(prev.cfg)
    end
end
if type(vise.hot) == "table" and type(vise.hot.keep) == "function" then
    vise.hot.keep(function()
        return { cfg = cfg }
    end)
end

local function log_info(msg: string)
    vise.log("[" .. Constants.MOD_NAME .. "] " .. msg)
end

local function sync_config_to_core()
    config_dirty = false
    if type(vise.events) == "table" and type(vise.events.emit) == "function" then
        pcall(vise.events.emit, "ws:core:config", ConfigMod.to_core_payload(cfg))
    end
end

-- Subscribe to C++ plugin events (all delivered safely on script tick thread)
if type(vise.events) == "table" and type(vise.events.on) == "function" then
    vise.events.on("ws:core:ready", function(payload: any)
        core_ready = true
        if type(payload) == "table" and type(payload.hooks) == "number" then
            hooks_count = math.floor(payload.hooks)
        end
        if type(payload) == "table" and type(payload.hooksTotal) == "number" and payload.hooksTotal > 0 then
            hooks_total = math.floor(payload.hooksTotal)
        end
        config_dirty = true
        Baseline.invalidate_sync()
        log_info(string.format("C++ core connected (hooks=%d/%d)", hooks_count, hooks_total))
    end)

    vise.events.on("ws:ui:screen", function(payload: any)
        StorageTab.on_screen_event(payload)
        if cfg.debug_log and type(payload) == "table" then
            log_info(string.format("screen=%s open=%s", tostring(payload.screen), tostring(payload.open)))
        end
    end)

    vise.events.on("ws:ui:shop_focus", function(payload: any)
        StorageTab.on_shop_focus_event(payload)
        if cfg.debug_log and type(payload) == "table" then
            log_info(string.format("shop_focus storage=%s idx=%s item=%s model=%s",
                tostring(payload.tabStorage), tostring(payload.focusIdx), tostring(payload.itemHash), tostring(payload.modelHex)))
        end
    end)

    vise.events.on("ws:panel:apply_ack", function(payload: any)
        StorageTab.on_panel_apply_ack(payload)
    end)

    vise.events.on("ws:panel:storage_cap", function(payload: any)
        StorageTab.on_storage_cap_event(payload)
    end)

    vise.events.on("ws:panel:type_tag", function(payload: any)
        StorageTab.on_type_tag_event(payload)
    end)

    vise.events.on("ws:panel:live_stats", function(payload: any)
        Baseline.on_live_panel_stats(payload)
    end)

    vise.events.on("ws:db:result", function(payload: any)
        if type(payload) == "table" then
            local mhex = StatsMath.normalize_model_hex(payload.modelHex)
            if mhex and type(payload.bars) == "table" and #payload.bars == 5 then
                local rr = if type(payload.road) == "number" then payload.road else 0
                local ro = if type(payload.offroad) == "number" then payload.offroad else 0
                FleetCache.record_runtime_stock(mhex, payload.bars, rr, ro)
                Baseline.on_db_result(mhex, payload.bars, rr, ro)
                StorageTab.on_db_result(mhex)
            end
        end
    end)

    vise.events.on("ws:incar:hit", function(payload: any)
        InCar.on_probe_hit(payload)
    end)

    vise.events.on("ws:ui:scooter_focus", function(payload: any)
        if type(payload) ~= "table" then
            return
        end
        local mhex = StatsMath.normalize_model_hex(payload.modelHex)
        if not mhex then
            return
        end
        local rec = FleetCache.resolve(mhex, nil, nil)
        local cap = FleetCache.get_storage_cap(mhex)
        local th = FleetCache.get_type_tag(mhex)
        if rec then
            pcall(vise.events.emit, "ws:scooter:apply", {
                modelHex = mhex,
                bars = rec.bars,
                road = rec.road,
                offroad = rec.offroad,
                storageCap = cap,
                typeHash = th,
            })
        elseif cap > 0 or th > 0 then
            pcall(vise.events.emit, "ws:scooter:apply", {
                modelHex = mhex,
                storageCap = cap,
                typeHash = th,
            })
        end
    end)
end

-- Clean up custom text hashes and flush caches on unload/reload
if type(vise.on_unload) == "function" then
    vise.on_unload(function(reason: string)
        ConfigMod.save(cfg)
        FleetCache.save()
        if reason ~= "shutdown" and vise.native.available() then
            for _, pair in pairs(Constants.TEXT_HASHES) do
                for _, h in ipairs(pair) do
                    pcall(vise.native.call, "VISE::_CLEAR_TEXT_LABEL", "u32->b", h)
                end
            end
        end
    end)
end

-- Game script tick handler (all native calls happen strictly here)
vise.on_tick(function(dt: number)
    if clear_cache_pending then
        clear_cache_pending = false
        FleetCache.clear()
        log_info("Fleet Cache cleared")
    end

    if config_dirty then
        sync_config_to_core()
    end

    if not core_ready then
        ping_timer += dt
        if ping_timer >= 1.0 then
            ping_timer = 0.0
            if type(vise.events) == "table" and type(vise.events.emit) == "function" then
                pcall(vise.events.emit, "ws:core:ping", {})
            end
        end
    end

    if not vise.native.available() then
        return
    end

    Baseline.tick(dt)
    StorageTab.tick(cfg, dt)
    InCar.tick(dt, cfg, StorageTab.is_camera_open(), StorageTab.is_shop_open(), StorageTab.clear_camera_open)
end)

-- Overlay render callbacks (ZERO native calls!)
if type(vise.ui) == "table" and type(vise.ui.on_hud) == "function" then
    vise.ui.on_hud(function()
        Overlay.draw_hud(cfg, InCar.get_hud())
    end)
end

if type(vise.ui) == "table" and type(vise.ui.on_menu) == "function" then
    local actions: Overlay.MenuActions = {
        on_config_changed = function(updated: ConfigMod.Config)
            cfg = ConfigMod.sanitize(updated)
            ConfigMod.save(cfg)
            config_dirty = true
        end,
        on_clear_cache = function()
            clear_cache_pending = true
        end,
    }
    vise.ui.on_menu(function()
        local b = Baseline.get()
        local st: Overlay.StatusInfo = {
            core_ready = core_ready,
            hooks_count = hooks_count,
            hooks_total = hooks_total,
            baseline_valid = b.valid,
            baseline_road = b.road,
            baseline_offroad = b.offroad,
            baseline_source = b.source,
            cache_count = FleetCache.count(),
            in_vehicle = b.in_vehicle,
            storage_active = StorageTab.is_storage_tab_active(),
        }
        Overlay.draw_menu(cfg, st, actions)
    end)
end

log_info("v" .. Constants.VERSION .. " loaded (DB=" .. tostring(require("ws_vehicle_db").COUNT) .. " models)")
