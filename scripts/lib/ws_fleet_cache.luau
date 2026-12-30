-- Persistent tuning cache for owned/driven vehicles (Fleet Cache) + stock DB cascade.
-- Priority: LIVE -> TUNED (Fleet Cache) -> STOCK (ws_vehicle_db / C++ engine query cache).
--!strict

local VehicleDb = require("ws_vehicle_db")
local StatsMath = require("ws_stats_math")

export type CachedVehicle = {
    model_hex: string,
    owned_id: number,
    bars: { number }, -- 5 floats in 0..10
    road: number,
    offroad: number,
    has_boost: boolean,
    updated_seq: number,
}

export type ResolvedStats = {
    source: string, -- "LIVE" | "TUNED" | "STOCK"
    bars: { number },
    road: number,
    offroad: number,
    has_boost: boolean,
    model_hex: string,
}

local STORAGE_KEY = "ws_fleet_cache_v1"
local STORAGE_CAPS_KEY = "ws_storage_caps_v1"
local TYPE_TAGS_KEY = "ws_type_tags_v1"
local MAX_ENTRIES = 48
local MAX_OWNED_ENTRIES = 128

local M = {}

local by_owned: { [string]: CachedVehicle } = {}
local by_model: { [string]: CachedVehicle } = {}
local storage_caps: { [string]: number } = {}
local type_tags: { [string]: number } = {}
local runtime_stock: { [string]: VehicleDb.VehicleStatsRecord } = {}
local seq = 0
local dirty = false
local caps_dirty = false
local tags_dirty = false

local function valid_bars(bars: any): { number }?
    if type(bars) ~= "table" then
        return nil
    end
    local out = table.create(5)
    local sum = 0.0
    for i = 1, 5 do
        local v = bars[i]
        if type(v) ~= "number" or v ~= v then
            return nil
        end
        local q = StatsMath.quantize_bar(v)
        out[i] = q
        sum += q
    end
    if sum <= 0.05 then
        return nil
    end
    return out
end

local function prune_if_needed()
    local keys: { { key: string, seq: number } } = {}
    for k, rec in pairs(by_model) do
        table.insert(keys, { key = k, seq = rec.updated_seq })
    end
    if #keys > MAX_ENTRIES then
        table.sort(keys, function(a, b)
            return a.seq < b.seq
        end)
        local remove_n = #keys - MAX_ENTRIES
        for i = 1, remove_n do
            by_model[keys[i].key] = nil
        end
    end

    local owned_keys: { { key: string, seq: number } } = {}
    for k, rec in pairs(by_owned) do
        table.insert(owned_keys, { key = k, seq = rec.updated_seq })
    end
    if #owned_keys > MAX_OWNED_ENTRIES then
        table.sort(owned_keys, function(a, b)
            return a.seq < b.seq
        end)
        local remove_n = #owned_keys - MAX_OWNED_ENTRIES
        for i = 1, remove_n do
            by_owned[owned_keys[i].key] = nil
        end
    end
end

function M.load()
    by_owned = {}
    by_model = {}
    storage_caps = {}
    type_tags = {}
    seq = 0
    dirty = false
    caps_dirty = false
    tags_dirty = false
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.get) ~= "function" then
        return
    end
    local ok, raw = pcall(vise.storage.get, STORAGE_KEY)
    if ok and type(raw) == "table" then
        for _, item in ipairs(raw) do
            if type(item) == "table" then
                local mhex = StatsMath.normalize_model_hex(item.m)
                local bars = valid_bars(item.b)
                local rr = if type(item.r) == "number" then math.max(0, math.floor(item.r + 0.5)) else 0
                local ro = if type(item.o) == "number" then math.max(0, math.floor(item.o + 0.5)) else 0
                local oid = if type(item.id) == "number" then math.max(0, math.floor(item.id)) else 0
                if mhex and bars and (rr > 0 or ro > 0) then
                    seq += 1
                    local rec: CachedVehicle = {
                        model_hex = mhex,
                        owned_id = oid,
                        bars = bars,
                        road = rr,
                        offroad = ro,
                        has_boost = item.bs == true,
                        updated_seq = seq,
                    }
                    if oid > 0 or not by_model[mhex] or by_model[mhex].owned_id == 0 then
                        by_model[mhex] = rec
                    end
                    if oid > 0 then
                        by_owned[tostring(oid)] = rec
                    end
                end
            end
        end
    end

    local ok_c, raw_c = pcall(vise.storage.get, STORAGE_CAPS_KEY)
    if ok_c and type(raw_c) == "table" then
        for k, v in pairs(raw_c) do
            local mhex = StatsMath.normalize_model_hex(k)
            if mhex and type(v) == "number" then
                local cap = math.floor(v + 0.5)
                if cap >= 1 and cap <= 99 then
                    storage_caps[mhex] = cap
                end
            end
        end
    end

    local ok_t, raw_t = pcall(vise.storage.get, TYPE_TAGS_KEY)
    if ok_t and type(raw_t) == "table" then
        for k, v in pairs(raw_t) do
            local mhex = StatsMath.normalize_model_hex(k)
            if mhex and type(v) == "number" and v > 0 then
                type_tags[mhex] = math.floor(v + 0.5)
            end
        end
    end
end

function M.save(): boolean
    if not dirty and not caps_dirty and not tags_dirty then
        return true
    end
    if type(vise) ~= "table" or type(vise.storage) ~= "table" or type(vise.storage.set) ~= "function" then
        return false
    end
    local all_ok = true
    if dirty then
        prune_if_needed()
        local list: { any } = {}
        local saved_refs: { [CachedVehicle]: boolean } = {}
        for _, rec in pairs(by_owned) do
            saved_refs[rec] = true
            table.insert(list, {
                m = rec.model_hex,
                id = rec.owned_id,
                b = rec.bars,
                r = rec.road,
                o = rec.offroad,
                bs = rec.has_boost,
            })
        end
        for _, rec in pairs(by_model) do
            if not saved_refs[rec] then
                table.insert(list, {
                    m = rec.model_hex,
                    id = rec.owned_id,
                    b = rec.bars,
                    r = rec.road,
                    o = rec.offroad,
                    bs = rec.has_boost,
                })
            end
        end
        local ok, res = pcall(vise.storage.set, STORAGE_KEY, list)
        if ok and res == true then
            dirty = false
        else
            all_ok = false
        end
    end
    if caps_dirty then
        local ok_c, res_c = pcall(vise.storage.set, STORAGE_CAPS_KEY, storage_caps)
        if ok_c and res_c == true then
            caps_dirty = false
        else
            all_ok = false
        end
    end
    if tags_dirty then
        local ok_t, res_t = pcall(vise.storage.set, TYPE_TAGS_KEY, type_tags)
        if ok_t and res_t == true then
            tags_dirty = false
        else
            all_ok = false
        end
    end
    return all_ok
end

function M.clear()
    by_owned = {}
    by_model = {}
    storage_caps = {}
    type_tags = {}
    seq = 0
    dirty = true
    caps_dirty = true
    tags_dirty = true
    M.save()
end

function M.record_storage_cap(model_hash: any, cap: number): boolean
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex or type(cap) ~= "number" or cap ~= cap then
        return false
    end
    local c = math.floor(cap + 0.5)
    if c < 1 or c > 99 then
        return false
    end
    if storage_caps[mhex] == c then
        return false
    end
    storage_caps[mhex] = c
    caps_dirty = true
    M.save()
    return true
end

function M.get_storage_cap(model_hash: any): number
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex then
        return 0
    end
    return storage_caps[mhex] or 0
end

function M.record_type_tag(model_hash: any, tag_hash: number): boolean
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex or type(tag_hash) ~= "number" or tag_hash ~= tag_hash or tag_hash <= 0 then
        return false
    end
    local h = math.floor(tag_hash + 0.5)
    if type_tags[mhex] == h then
        return false
    end
    type_tags[mhex] = h
    tags_dirty = true
    M.save()
    return true
end

function M.get_type_tag(model_hash: any): number
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex then
        return 0
    end
    return type_tags[mhex] or 0
end

function M.count(): number
    local n = 0
    for _ in pairs(by_model) do
        n += 1
    end
    return n
end

function M.record_tuned(model_hash: any, owned_id: number?, bars: { number }, road: number, offroad: number, has_boost: boolean?): boolean
    local mhex = StatsMath.normalize_model_hex(model_hash)
    local clean_bars = valid_bars(bars)
    if not mhex or not clean_bars then
        return false
    end
    local rr = math.max(0, math.floor(road + 0.5))
    local ro = math.max(0, math.floor(offroad + 0.5))
    if rr <= 0 and ro <= 0 then
        return false
    end
    local oid = if type(owned_id) == "number" and owned_id > 0 then math.floor(owned_id) else 0
    -- Never let an unowned street vehicle overwrite a cached owned car's tuned stats for this model.
    if oid == 0 and by_model[mhex] and by_model[mhex].owned_id > 0 then
        return false
    end
    local prev = if oid > 0 then by_owned[tostring(oid)] else by_model[mhex]
    if prev and prev.model_hex == mhex and prev.road == rr and prev.offroad == ro and prev.has_boost == (has_boost == true)
        and prev.bars[1] == clean_bars[1] and prev.bars[2] == clean_bars[2]
        and prev.bars[3] == clean_bars[3] and prev.bars[4] == clean_bars[4]
        and prev.bars[5] == clean_bars[5] then
        return false
    end
    seq += 1
    local rec: CachedVehicle = {
        model_hex = mhex,
        owned_id = oid,
        bars = clean_bars,
        road = rr,
        offroad = ro,
        has_boost = has_boost == true,
        updated_seq = seq,
    }
    by_model[mhex] = rec
    if oid > 0 then
        by_owned[tostring(oid)] = rec
    end
    prune_if_needed()
    dirty = true
    return true
end

function M.record_runtime_stock(model_hash: any, bars: { number }, road: number, offroad: number)
    local mhex = StatsMath.normalize_model_hex(model_hash)
    local clean_bars = valid_bars(bars)
    if not mhex or not clean_bars or (road <= 0 and offroad <= 0) then
        return
    end
    runtime_stock[mhex] = {
        bars = clean_bars,
        road = math.max(0, math.floor(road + 0.5)),
        offroad = math.max(0, math.floor(offroad + 0.5)),
    }
end

function M.lookup_stock(model_hash: any): VehicleDb.VehicleStatsRecord?
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex then
        return nil
    end
    local db = VehicleDb.lookup(mhex)
    if db then
        return db
    end
    return runtime_stock[mhex]
end

-- Cascade resolver: LIVE -> TUNED (Fleet Cache) -> STOCK (DB / engine query).
local function resolve(model_hash: any, owned_id: number?, live_override: { bars: { number }, road: number, offroad: number, has_boost: boolean? }?, strict: boolean): ResolvedStats?
    local mhex = StatsMath.normalize_model_hex(model_hash)
    if not mhex then
        return nil
    end

    if live_override then
        local lb = valid_bars(live_override.bars)
        if lb and (live_override.road > 0 or live_override.offroad > 0) then
            return {
                source = "LIVE",
                bars = lb,
                road = math.floor(live_override.road + 0.5),
                offroad = math.floor(live_override.offroad + 0.5),
                has_boost = live_override.has_boost == true,
                model_hex = mhex,
            }
        end
    end

    local oid = if type(owned_id) == "number" and owned_id > 0 then math.floor(owned_id) else 0
    local cached = if oid > 0 then by_owned[tostring(oid)] else nil
    -- With a known ID, only the matching model and instance are safe.
    if cached and cached.model_hex ~= mhex then cached = nil end
    if not strict and oid == 0 then cached = by_model[mhex] end
    if cached then
        return {
            source = "TUNED",
            bars = { cached.bars[1], cached.bars[2], cached.bars[3], cached.bars[4], cached.bars[5] },
            road = cached.road,
            offroad = cached.offroad,
            has_boost = cached.has_boost,
            model_hex = mhex,
        }
    end

    local stock = M.lookup_stock(mhex)
    if stock then
        return {
            source = "STOCK",
            bars = { stock.bars[1], stock.bars[2], stock.bars[3], stock.bars[4], stock.bars[5] },
            road = stock.road,
            offroad = stock.offroad,
            has_boost = false,
            model_hex = mhex,
        }
    end

    return nil
end

function M.resolve(model_hash: any, owned_id: number?, live_override: { bars: { number }, road: number, offroad: number, has_boost: boolean? }?): ResolvedStats?
    return resolve(model_hash, owned_id, live_override, false)
end

function M.resolve_owned(model_hash: any, owned_id: number): ResolvedStats?
    return resolve(model_hash, owned_id, nil, true)
end

return M
