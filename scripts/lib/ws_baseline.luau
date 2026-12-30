-- Tracks the player's current vehicle or last active vehicle (comparison baseline).
-- All native calls occur strictly inside M.tick() on the game script tick thread.
--!strict

local Constants = require("ws_constants")
local StatsMath = require("ws_stats_math")
local FleetCache = require("ws_fleet_cache")

export type BaselineSnapshot = {
    valid: boolean,
    ped_hex: string,
    cur_veh_handle: string?,
    cur_veh_hex: string,
    base_veh_handle: string?,
    base_veh_hex: string,
    model_hex: string,
    owned_id: number,
    bars: { number },
    road: number,
    offroad: number,
    has_boost: boolean,
    source: string,
    in_vehicle: boolean,
}

local STORAGE_KEY = "ws_last_baseline_v1"

local M = {}

local state: BaselineSnapshot = {
    valid = false,
    ped_hex = Constants.ZERO_HANDLE_HEX,
    cur_veh_handle = nil,
    cur_veh_hex = Constants.ZERO_HANDLE_HEX,
    base_veh_handle = nil,
    base_veh_hex = Constants.ZERO_HANDLE_HEX,
    model_hex = "",
    owned_id = 0,
    bars = { 0, 0, 0, 0, 0 },
    road = 0,
    offroad = 0,
    has_boost = false,
    source = "STOCK",
    in_vehicle = false,
}

local last_pushed_sig = ""
local query_cooldown = 0.0
local save_cooldown = 0.0

local function handle_ok(h: any): boolean
    return type(vise) == "table" and type(vise.native) == "table" and vise.native.handle_valid(h)
end

local function read_owned_id(veh: string): number
    local ok_reg, is_reg = pcall(vise.native.call, "DECORATOR::DECOR_IS_REGISTERED_AS_TYPE", "u32,i32->b", Constants.DECOR_OWNED_VEH_ID, 3)
    if not ok_reg or not is_reg then
        return 0
    end
    local ok_ex, has_dec = pcall(vise.native.call, "DECORATOR::DECOR_EXIST_ON", "h,u32->b", veh, Constants.DECOR_OWNED_VEH_ID)
    if not ok_ex or not has_dec then
        return 0
    end
    local ok_v, val = pcall(vise.native.call, "DECORATOR::DECOR_GET_INT", "h,u32->i32", veh, Constants.DECOR_OWNED_VEH_ID)
    if ok_v and type(val) == "number" and val ~= -1 then
        return math.floor(val) % 4294967296
    end
    return 0
end

local function read_has_boost(veh: string): boolean
    local ok, item = pcall(vise.native.call, "VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", veh, Constants.SLOT_BOOST)
    return ok and type(item) == "number" and item > 0
end

function M.load()
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.get) ~= "function" then
        return
    end
    local ok, raw = pcall(vise.storage.get, STORAGE_KEY)
    if not ok or type(raw) ~= "table" then
        return
    end
    local mhex = StatsMath.normalize_model_hex(raw.m)
    if mhex and type(raw.b) == "table" and #raw.b == 5
        and type(raw.r) == "number" and raw.r == raw.r
        and type(raw.o) == "number" and raw.o == raw.o then
        local clean = table.create(5)
        local sum = 0.0
        for i = 1, 5 do
            local v = raw.b[i]
            if type(v) ~= "number" or v ~= v then
                return
            end
            local q = StatsMath.quantize_bar(v)
            clean[i] = q
            sum += q
        end
        local rr = math.max(0, math.floor(raw.r + 0.5))
        local ro = math.max(0, math.floor(raw.o + 0.5))
        if sum <= 0.05 or (rr <= 0 and ro <= 0) then
            return
        end
        state.valid = true
        state.model_hex = mhex
        state.owned_id = if type(raw.id) == "number" and raw.id == raw.id and raw.id > 0 then math.floor(raw.id) else 0
        state.bars = clean
        state.road = rr
        state.offroad = ro
        state.has_boost = raw.bs == true
        state.source = "TUNED"
        last_pushed_sig = ""
    end
end

local function persist_baseline()
    if not state.valid or state.model_hex == "" then
        return
    end
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.set) ~= "function" then
        return
    end
    pcall(vise.storage.set, STORAGE_KEY, {
        m = state.model_hex,
        id = state.owned_id,
        b = state.bars,
        r = state.road,
        o = state.offroad,
        bs = state.has_boost,
    })
end

function M.get(): BaselineSnapshot
    return state
end

function M.invalidate_sync()
    last_pushed_sig = ""
end

local function push_to_core()
    if type(vise) ~= "table" or type(vise.events) ~= "table" or type(vise.events.emit) ~= "function" then
        return
    end
    local sig = string.format(
        "%s|%s|%s|%s|%d|%d|%.1f,%.1f,%.1f,%.1f,%.1f|%d",
        state.ped_hex,
        state.cur_veh_hex,
        state.base_veh_hex,
        state.model_hex,
        state.road,
        state.offroad,
        state.bars[1], state.bars[2], state.bars[3], state.bars[4], state.bars[5],
        if state.valid then 1 else 0
    )
    if sig == last_pushed_sig then
        return
    end
    last_pushed_sig = sig
    pcall(vise.events.emit, "ws:core:baseline", {
        valid = state.valid,
        ped = state.ped_hex,
        curVeh = state.cur_veh_hex,
        baseVeh = state.base_veh_hex,
        modelHex = state.model_hex,
        bars = state.bars,
        road = state.road,
        offroad = state.offroad,
    })
end

-- Called when C++ hooks_panel captures exact live tuned stats from stat_info_panel
-- (while sitting in car, entering car, or opening Mod Shop on idle current car).
function M.on_live_panel_stats(payload: any)
    if type(payload) ~= "table" then
        return
    end
    if payload.nativeDelta == true then
        return
    end
    local src = payload.src
    if src ~= "shop" and src ~= "hud" then
        return
    end
    if not state.in_vehicle or state.model_hex == "" then
        return
    end
    local road = if type(payload.road) == "number" then math.floor(payload.road + 0.5) else 0
    local offroad = if type(payload.offroad) == "number" then math.floor(payload.offroad + 0.5) else 0
    if road <= 0 and offroad <= 0 then
        return
    end
    local bars = payload.bars
    if type(bars) ~= "table" or #bars ~= 5 then
        return
    end
    local clean = {
        StatsMath.quantize_bar(bars[1]),
        StatsMath.quantize_bar(bars[2]),
        StatsMath.quantize_bar(bars[3]),
        StatsMath.quantize_bar(bars[4]),
        StatsMath.quantize_bar(bars[5]),
    }
    local sum = clean[1] + clean[2] + clean[3] + clean[4] + clean[5]
    if sum <= 0.05 then
        return
    end
    state.valid = true
    state.bars = clean
    state.road = road
    state.offroad = offroad
    state.source = "LIVE"
    FleetCache.record_tuned(state.model_hex, state.owned_id, clean, road, offroad, state.has_boost)
    persist_baseline()
    push_to_core()
end

-- Called when C++ returns live engine fallback ratings for an unindexed model.
function M.on_db_result(model_hex: string, bars: { number }, road: number, offroad: number)
    if state.model_hex == model_hex and not state.valid and (road > 0 or offroad > 0) then
        state.valid = true
        state.bars = { bars[1], bars[2], bars[3], bars[4], bars[5] }
        state.road = road
        state.offroad = offroad
        state.source = "STOCK"
        persist_baseline()
        push_to_core()
    end
end

function M.tick(dt: number)
    if not vise.native.available() then
        return
    end

    local ok_ped, ped = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok_ped or not handle_ok(ped) then
        return
    end
    state.ped_hex = StatsMath.handle_to_hex(ped)

    -- 1. Check current vehicle player is seated in
    local ok_cur, cur_veh = pcall(vise.native.call, "PED::GET_VEHICLE_PED_IS_USING", "h,b->h", ped, false)
    local cur_valid = false
    if ok_cur and handle_ok(cur_veh) then
        local ok_ex, ex = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", cur_veh)
        local ok_iv, iv = pcall(vise.native.call, "ENTITY::IS_ENTITY_A_VEHICLE", "h->b", cur_veh)
        if ok_ex and ex and ok_iv and iv then
            cur_valid = true
        end
    end

    if cur_valid then
        state.in_vehicle = true
        state.cur_veh_handle = cur_veh
        state.cur_veh_hex = StatsMath.handle_to_hex(cur_veh)
    else
        state.in_vehicle = false
        state.cur_veh_handle = nil
        state.cur_veh_hex = Constants.ZERO_HANDLE_HEX
    end

    -- 2. Choose baseline vehicle: current vehicle if seated, else last active vehicle
    local target_veh: string? = if cur_valid then cur_veh else nil
    if not target_veh then
        local ok_last, last_veh = pcall(vise.native.call, "PLAYER::GET_PLAYERS_LAST_VEHICLE", "->h")
        if ok_last and handle_ok(last_veh) then
            local ok_ex, ex = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", last_veh)
            local ok_iv, iv = pcall(vise.native.call, "ENTITY::IS_ENTITY_A_VEHICLE", "h->b", last_veh)
            if ok_ex and ex and ok_iv and iv then
                target_veh = last_veh
            end
        end
    end

    if target_veh then
        local target_hex = StatsMath.handle_to_hex(target_veh)
        query_cooldown = math.max(0, query_cooldown - dt)
        if target_hex ~= state.base_veh_hex then
            -- A delayed lookup must never re-label the last car's ratings or tuning.
            state.valid = false
            state.model_hex = ""
            state.base_veh_hex = target_hex
            state.base_veh_handle = target_veh
            state.owned_id = 0
            state.bars = { 0, 0, 0, 0, 0 }
            state.road = 0
            state.offroad = 0
            state.has_boost = false
            state.source = "STOCK"
            query_cooldown = 0
        end
        if not state.valid and query_cooldown <= 0 then
            local ok_m, raw_model = pcall(vise.native.call, "ENTITY::GET_ENTITY_MODEL", "h->u64", target_veh)
            local mhex = if ok_m then StatsMath.normalize_model_hex(raw_model) else nil
            if mhex then
                local oid = read_owned_id(target_veh)
                local boost = read_has_boost(target_veh)
                state.model_hex = mhex
                state.owned_id = oid
                state.has_boost = boost

                local resolved = FleetCache.resolve(mhex, oid, nil)
                if resolved then
                    state.valid = true
                    state.bars = resolved.bars
                    state.road = resolved.road
                    state.offroad = resolved.offroad
                    state.source = resolved.source
                    persist_baseline()
                else
                    query_cooldown = 2.0
                    pcall(vise.events.emit, "ws:db:query", { modelHex = mhex })
                end
            end
        end
    end

    save_cooldown += dt
    if save_cooldown >= 5.0 then
        save_cooldown = 0.0
        FleetCache.save()
    end

    push_to_core()
end

return M
