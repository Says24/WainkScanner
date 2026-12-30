-- WAiNK Scanner configuration and vise.storage persistence.
--!strict

export type Config = {
    enabled: boolean,
    unlock_waink_stats: boolean,
    allow_in_vehicle: boolean,
    incar_trigger: string, -- "combo" (Up+RB only) | "hold_up" (Hold Up or Up+RB) | "phone_only"
    compare_racing_class: boolean,
    compare_stat_bars: boolean,
    weapon_wheel: boolean,
    weapon_catalog: boolean,
    weapon_header: boolean,
    weapon_mag: boolean,
    storage_tab_switch: boolean,
    show_idle_vehicle_meters: boolean,
    scan_range_m: number,
    lang: string,
    debug_log: boolean,
}

local Constants = require("ws_constants")
local PUBLIC_KEY = "ws_config_v1"
local STORAGE_KEY = if Constants.DEVELOPMENT then "ws_config_dev_v1" else PUBLIC_KEY

local M = {}

function M.defaults(): Config
    return {
        enabled = true,
        unlock_waink_stats = true,
        allow_in_vehicle = true,
        incar_trigger = "combo",
        compare_racing_class = true,
        compare_stat_bars = true,
        weapon_wheel = true,
        weapon_catalog = true,
        weapon_header = true,
        weapon_mag = true,
        storage_tab_switch = true,
        show_idle_vehicle_meters = true,
        scan_range_m = 65,
        lang = "ru",
        debug_log = false,
    }
end

local function as_bool(v: any, fallback: boolean): boolean
    if type(v) == "boolean" then
        return v
    end
    return fallback
end

local function clamp_range(v: any, fallback: number): number
    if type(v) ~= "number" or v ~= v then
        return fallback
    end
    local n = math.floor(v + 0.5)
    if n < 25 then
        return 25
    end
    if n > 150 then
        return 150
    end
    return n
end

function M.sanitize(raw: any): Config
    local d = M.defaults()
    if type(raw) ~= "table" then
        return d
    end
    local lang = if raw.lang == "en" then "en" else "ru"
    local trig = if raw.incar_trigger == "hold_up" or raw.incar_trigger == "phone_only" then raw.incar_trigger else "combo"
    return {
        enabled = as_bool(raw.enabled, d.enabled),
        unlock_waink_stats = as_bool(raw.unlock_waink_stats, d.unlock_waink_stats),
        allow_in_vehicle = as_bool(raw.allow_in_vehicle, d.allow_in_vehicle),
        incar_trigger = trig,
        compare_racing_class = as_bool(raw.compare_racing_class, d.compare_racing_class),
        compare_stat_bars = as_bool(raw.compare_stat_bars, d.compare_stat_bars),
        weapon_wheel = as_bool(raw.weapon_wheel, d.weapon_wheel),
        weapon_catalog = as_bool(raw.weapon_catalog, d.weapon_catalog),
        weapon_header = as_bool(raw.weapon_header, d.weapon_header),
        weapon_mag = as_bool(raw.weapon_mag, d.weapon_mag),
        storage_tab_switch = as_bool(raw.storage_tab_switch, d.storage_tab_switch),
        show_idle_vehicle_meters = as_bool(raw.show_idle_vehicle_meters, d.show_idle_vehicle_meters),
        scan_range_m = clamp_range(raw.scan_range_m, d.scan_range_m),
        lang = lang,
        debug_log = Constants.DEVELOPMENT and as_bool(raw.debug_log, d.debug_log),
    }
end

function M.load(): Config
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.get) ~= "function" then
        return M.defaults()
    end
    local ok, stored = pcall(vise.storage.get, STORAGE_KEY)
    if Constants.DEVELOPMENT and ok and type(stored) ~= "table" then
        ok, stored = pcall(vise.storage.get, PUBLIC_KEY)
    end
    if not ok then
        return M.defaults()
    end
    return M.sanitize(stored)
end

function M.save(cfg: Config): boolean
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.set) ~= "function" then
        return false
    end
    local clean = M.sanitize(cfg)
    local ok, saved = pcall(vise.storage.set, STORAGE_KEY, clean)
    return ok and saved == true
end

function M.to_core_payload(cfg: Config): { [string]: any }
    local on = cfg.enabled
    return {
        enabled = on,
        hotelEnabled = on,
        weaponProbe = on,
        weaponWheel = on and cfg.weapon_wheel,
        weaponCatalog = on and cfg.weapon_catalog,
        weaponHeader = on and cfg.weapon_header,
        weaponMag = on and cfg.weapon_mag,
        unlockWainkStats = on and cfg.unlock_waink_stats,
        allowInVehicle = on and cfg.allow_in_vehicle,
        compareRacingClass = on and cfg.compare_racing_class,
        compareStatBars = on and cfg.compare_stat_bars,
        storageTabSwitch = on and cfg.storage_tab_switch,
        showIdleVehicleMeters = on and cfg.show_idle_vehicle_meters,
        debugLog = Constants.DEVELOPMENT and cfg.debug_log,
    }
end

return M
