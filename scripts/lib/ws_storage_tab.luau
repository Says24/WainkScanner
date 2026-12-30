-- Handles Pay 'n' Spray "Stored Vehicles" ("На хранении" 0x79EE712B) native stat_info_panel
-- switching across all 3 R3 pages AND persistent trunk storage capacity collection.
--!strict

local Constants = require("ws_constants")
local StatsMath = require("ws_stats_math")
local FleetCache = require("ws_fleet_cache")
local Baseline = require("ws_baseline")
local ConfigMod = require("ws_config")

local M = {}

local screens = {
    camera = false,
    shop = false,
}

-- Shop "На хранении" (0x79EE712B) focused vehicle state
local shop_storage_active = false
local shop_focused_model: string? = nil
local shop_native_applied = false
local shop_pending_item_hash: number = 0
local shop_pending_variant_hash: number = 0
local shop_pending_model_hex: string? = nil
local shop_cur_veh_item: number = 0
local shop_nav_restore_timer: number = 0.0
local shop_needs_apply = false
local shop_needs_restore = false

-- Pending WAiNK trunk storage capacity & vehicle class type tag samples (entity handle -> model resolved safely on script tick)
local pending_cap_focus_hex: string? = nil
local pending_cap_val: number = 0
local pending_type_focus_hex: string? = nil
local pending_type_hash: number = 0

-- Alternating text_set slot index (1 or 2) so UI bindings always detect value changes
local text_slot = 1
local elapsed_sec = 0.0
local query_retry_at: { [string]: number } = {}

function M.is_camera_open(): boolean
    return screens.camera
end

function M.clear_camera_open()
    screens.camera = false
end

function M.is_shop_open(): boolean
    return screens.shop
end

function M.is_storage_tab_active(): boolean
    return shop_storage_active
end

local function create_loc_from_hash(label_hash: number): string
    if label_hash == 0 then
        return "0x0"
    end
    local ok, ptr = pcall(vise.native.call, "HUD::_CREATE_LOCALIZED_TEXT", "i32,u32,u64->u64", 0, label_hash, "0x0000000000000000")
    if ok then
        if type(ptr) == "string" and #ptr > 2 then
            return ptr
        elseif type(ptr) == "number" and ptr > 0 then
            return string.format("0x%016X", math.floor(ptr))
        end
    end
    return "0x0"
end

local function text_buffer(words: string): buffer
    local b = buffer.create(#words + 1)
    buffer.writestring(b, 0, words)
    return b
end

local function create_loc_from_text(slot_pair: { number }, text: string): string
    if text == "" then
        return "0x0"
    end
    local h = slot_pair[text_slot]
    pcall(vise.native.call, "VISE::_SET_TEXT_LABEL", "u32,buf->b", h, text_buffer(text))
    return create_loc_from_hash(h)
end

local function get_vehicle_label_hashes(model_hex16: string): (number, number)
    local m64 = StatsMath.model_hex_with_prefix(model_hex16)
    local make_h = 0
    local model_h = 0
    local ok1, h1 = pcall(vise.native.call, "VEHICLE::_GET_VEHICLE_MAKE_NAME_HASH_FROM_MODEL", "u64->u32", m64)
    if ok1 and type(h1) == "number" then
        make_h = h1
    end
    local ok2, h2 = pcall(vise.native.call, "VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL", "u64->u32", m64)
    if ok2 and type(h2) == "number" then
        model_h = h2
    end
    return make_h, model_h
end

local function get_vehicle_year(model_hex16: string): number
    local m64 = StatsMath.model_hex_with_prefix(model_hex16)
    local year = 0
    local ok_y, y = pcall(vise.native.call, "VEHICLE::_GET_VEHICLE_YEAR_FROM_MODEL", "u64->i32", m64)
    if ok_y and type(y) == "number" and y >= 1900 and y <= 2099 then
        year = math.floor(y)
    end
    return year
end

local function emit_fresh_restore()
    local base = Baseline.get()
    local mhex = StatsMath.normalize_model_hex(base.model_hex)
    local make_h = 0
    local model_h = 0
    local make_loc = "0x0"
    local model_loc = "0x0"
    local year = 0
    local storage_cap = 0
    if mhex then
        make_h, model_h = get_vehicle_label_hashes(mhex)
        make_loc = create_loc_from_hash(make_h)
        model_loc = create_loc_from_hash(model_h)
        year = get_vehicle_year(mhex)
        storage_cap = FleetCache.get_storage_cap(mhex)
    end
    pcall(vise.events.emit, "ws:panel:restore", {
        modelHex = mhex or "",
        itemHash = shop_cur_veh_item,
        makeHash = make_h,
        modelHash = model_h,
        makeLoc = make_loc,
        modelLoc = model_loc,
        road = base.road,
        offroad = base.offroad,
        year = year,
        storageCap = storage_cap,
    })
end

function M.on_screen_event(payload: any)
    if type(payload) ~= "table" or type(payload.screen) ~= "string" then
        return
    end
    local open = payload.open == true
    local sc = payload.screen
    if sc == "camera" then
        screens.camera = open
    elseif sc == "shop" then
        screens.shop = open
        shop_cur_veh_item = 0
        shop_nav_restore_timer = 0.0
        if not open then
            shop_storage_active = false
            shop_focused_model = nil
            shop_native_applied = false
            shop_needs_apply = false
            shop_needs_restore = false
        end
    end
end

function M.on_shop_focus_event(payload: any)
    if type(payload) ~= "table" then
        return
    end
    if payload.tabStorage == true then
        local mhex = StatsMath.normalize_model_hex(payload.modelHex)
        local ih = if type(payload.itemHash) == "number" then math.floor(payload.itemHash) else 0
        local vh = if type(payload.variantHash) == "number" then math.floor(payload.variantHash) else 0
        -- Ignore background workshop bay ticks for the player's current vehicle (shared L379417/L439407)
        if shop_cur_veh_item ~= 0 and ih == shop_cur_veh_item then
            return
        end
        shop_pending_model_hex = mhex
        shop_pending_item_hash = ih
        shop_pending_variant_hash = vh
        shop_nav_restore_timer = 0.0
        shop_needs_apply = true
        shop_needs_restore = false
    else
        shop_needs_apply = false
        shop_nav_restore_timer = 0.0
        shop_pending_model_hex = nil
        shop_pending_item_hash = 0
        shop_pending_variant_hash = 0
        if shop_storage_active then
            shop_storage_active = false
            shop_focused_model = nil
            shop_native_applied = false
            shop_needs_restore = true
        end
    end
end

function M.on_panel_apply_ack(payload: any)
    if type(payload) ~= "table" then
        return
    end
    shop_native_applied = payload.applied == true
end

function M.on_storage_cap_event(payload: any)
    if type(payload) ~= "table" or type(payload.cap) ~= "number" then
        return
    end
    local cap = math.floor(payload.cap + 0.5)
    if cap < 1 or cap > 99 then
        return
    end
    local mhex = StatsMath.normalize_model_hex(payload.modelHex)
    if mhex then
        FleetCache.record_storage_cap(mhex, cap)
        return
    end
    if type(payload.focusHex) == "string" and #payload.focusHex == 32 then
        pending_cap_focus_hex = string.upper(payload.focusHex)
        pending_cap_val = cap
    end
end

function M.on_type_tag_event(payload: any)
    if type(payload) ~= "table" or type(payload.typeHash) ~= "number" or payload.typeHash <= 0 then
        return
    end
    local th = math.floor(payload.typeHash + 0.5)
    local mhex = StatsMath.normalize_model_hex(payload.modelHex)
    if mhex then
        FleetCache.record_type_tag(mhex, th)
        return
    end
    if type(payload.focusHex) == "string" and #payload.focusHex == 32 then
        pending_type_focus_hex = string.upper(payload.focusHex)
        pending_type_hash = th
    end
end

function M.on_db_result(model_hex: string)
    if shop_storage_active and shop_focused_model == model_hex then
        shop_pending_model_hex = model_hex
        shop_needs_apply = true
    end
end

function M.tick(cfg: ConfigMod.Config, dt: number?)
    local step_dt = if type(dt) == "number" and dt > 0 then dt else 0.016
    elapsed_sec += step_dt
    if not vise.native.available() then return end
    if not cfg.enabled or not cfg.storage_tab_switch then
        if screens.shop and (shop_storage_active or shop_needs_restore) then
            emit_fresh_restore()
        end
        shop_storage_active = false
        shop_native_applied = false
        shop_focused_model = nil
        shop_needs_apply = false
        shop_needs_restore = false
        shop_nav_restore_timer = 0
        if not cfg.enabled then return end
    end

    -- Resolve any pending WAiNK trunk storage capacity sample (entity handle -> model hash) and persist to disk
    if pending_cap_focus_hex and pending_cap_val > 0 then
        local fhex = pending_cap_focus_hex
        local cap = pending_cap_val
        pending_cap_focus_hex = nil
        pending_cap_val = 0
        local fh = StatsMath.hex_to_handle(fhex)
        if fh and vise.native.handle_valid(fh) then
            local ok_ex, ex = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", fh)
            local ok_iv, iv = pcall(vise.native.call, "ENTITY::IS_ENTITY_A_VEHICLE", "h->b", fh)
            if ok_ex and ex and ok_iv and iv then
                local ok_m, raw_m = pcall(vise.native.call, "ENTITY::GET_ENTITY_MODEL", "h->u64", fh)
                local mhex = if ok_m then StatsMath.normalize_model_hex(raw_m) else nil
                if mhex then
                    FleetCache.record_storage_cap(mhex, cap)
                end
            end
        end
    end

    if pending_type_focus_hex and pending_type_hash > 0 then
        local fhex = pending_type_focus_hex
        local th = pending_type_hash
        pending_type_focus_hex = nil
        pending_type_hash = 0
        local fh = StatsMath.hex_to_handle(fhex)
        if fh and vise.native.handle_valid(fh) then
            local ok_ex, ex = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", fh)
            local ok_iv, iv = pcall(vise.native.call, "ENTITY::IS_ENTITY_A_VEHICLE", "h->b", fh)
            if ok_ex and ex and ok_iv and iv then
                local ok_m, raw_m = pcall(vise.native.call, "ENTITY::GET_ENTITY_MODEL", "h->u64", fh)
                local mhex = if ok_m then StatsMath.normalize_model_hex(raw_m) else nil
                if mhex then
                    FleetCache.record_type_tag(mhex, th)
                end
            end
        end
    end

    -- 0. Track the bay vehicle's own itemHash while in Pay 'n' Spray so its background
    --    _GET_ITEM_VARIANT ticks never overwrite the focused stored vehicle in "На хранении".
    if screens.shop and shop_cur_veh_item == 0 then
        local base_s = Baseline.get()
        if base_s.cur_veh_handle and vise.native.handle_valid(base_s.cur_veh_handle) then
            local ok_ci, ci = pcall(vise.native.call, "VEHICLE::_GET_CURRENT_VEHICLE_ITEM", "h->u32", base_s.cur_veh_handle)
            if ok_ci and type(ci) == "number" and ci ~= 0 then
                shop_cur_veh_item = math.floor(ci)
                pcall(vise.events.emit, "ws:shop:cur_item", { itemHash = shop_cur_veh_item })
            end
        end
    end

    -- 0b. Watch Pay 'n' Spray tab switches (LB/RB or native tab controls -> instant restore) and list navigation
    --     (0.12s restore watch so moving onto "Пусто" / empty slot / header cleanly restores current bay car).
    if screens.shop and shop_storage_active then
        local function ctrl_pressed(h: number): boolean
            local ok2, v2 = pcall(vise.native.call, "PAD::IS_CONTROL_JUST_PRESSED", "i32,u32->b", 2, h)
            if ok2 and v2 == true then
                return true
            end
            local ok0, v0 = pcall(vise.native.call, "PAD::IS_CONTROL_JUST_PRESSED", "i32,u32->b", 0, h)
            return ok0 and v0 == true
        end
        local tab_switched = ctrl_pressed(Constants.INPUT_GAME_MENU_TAB_LEFT)
            or ctrl_pressed(Constants.INPUT_GAME_MENU_TAB_RIGHT)
        if not tab_switched and type(vise.input) == "table" then
            local ok_lb, lb = pcall(vise.input.pad_just_pressed, "LB")
            local ok_rb, rb = pcall(vise.input.pad_just_pressed, "RB")
            local ok_q, kq = pcall(vise.input.just_pressed, "Q")
            local ok_e, ke = pcall(vise.input.just_pressed, "E")
            tab_switched = (ok_lb and lb == true) or (ok_rb and rb == true) or (ok_q and kq == true) or (ok_e and ke == true)
        end
        if tab_switched then
            shop_storage_active = false
            shop_focused_model = nil
            shop_native_applied = false
            shop_nav_restore_timer = 0.0
            shop_needs_restore = true
        else
            local nav_moved = ctrl_pressed(Constants.INPUT_GAME_MENU_UP)
                or ctrl_pressed(Constants.INPUT_GAME_MENU_DOWN)
            if not nav_moved and type(vise.input) == "table" then
                local ok_u, pu = pcall(vise.input.pad_just_pressed, "DPAD_UP")
                local ok_d, pd = pcall(vise.input.pad_just_pressed, "DPAD_DOWN")
                local ok_ku, ku = pcall(vise.input.just_pressed, "UP")
                local ok_kd, kd = pcall(vise.input.just_pressed, "DOWN")
                local ok_w, kw = pcall(vise.input.just_pressed, "W")
                local ok_s, ks = pcall(vise.input.just_pressed, "S")
                nav_moved = (ok_u and pu) or (ok_d and pd) or (ok_ku and ku) or (ok_kd and kd) or (ok_w and kw) or (ok_s and ks)
            end
            if nav_moved then
                shop_nav_restore_timer = 0.12
            elseif shop_nav_restore_timer > 0.0 then
                shop_nav_restore_timer -= step_dt
                if shop_nav_restore_timer <= 0.0 then
                    shop_nav_restore_timer = 0.0
                    shop_storage_active = false
                    shop_focused_model = nil
                    shop_native_applied = false
                    shop_needs_restore = true
                end
            end
        end
    else
        shop_nav_restore_timer = 0.0
    end

    -- 1. Handle Service / ModShop "На хранении" (0x79EE712B) native panel restore with FRESH LocalizedText
    if shop_needs_restore then
        shop_needs_restore = false
        emit_fresh_restore()
    end

    -- 2. Handle Service / ModShop "На хранении" (0x79EE712B) focused vehicle apply
    if shop_needs_apply and cfg.storage_tab_switch and screens.shop then
        shop_needs_apply = false
        if shop_cur_veh_item ~= 0 and shop_pending_item_hash == shop_cur_veh_item and not shop_pending_model_hex then
            return
        end
        local mhex = shop_pending_model_hex
        if not mhex and shop_pending_item_hash ~= 0 then
            local ok_m, raw_m = pcall(vise.native.call, "VEHICLE::_GET_VEHICLE_MODEL_FROM_ITEM", "u32->u64", shop_pending_item_hash)
            if ok_m then
                mhex = StatsMath.normalize_model_hex(raw_m)
            end
        end
        if not mhex and shop_pending_variant_hash ~= 0 then
            local ok_v, raw_v = pcall(vise.native.call, "VEHICLE::_GET_VEHICLE_MODEL_FROM_ITEM", "u32->u64", shop_pending_variant_hash)
            if ok_v then
                mhex = StatsMath.normalize_model_hex(raw_v)
            end
        end

        -- Verify this item is truly a vehicle model (filters out spoilers, paint, repair items)
        local is_veh = false
        if mhex then
            local ok_v, valid = pcall(vise.native.call, "STREAMING::IS_MODEL_A_VEHICLE", "u64->b", StatsMath.model_hex_with_prefix(mhex))
            is_veh = ok_v and valid == true
        end

        if is_veh and mhex then
            shop_storage_active = true
            shop_focused_model = mhex
            local resolved = FleetCache.resolve(mhex, nil, nil)
            if not resolved then
                local next_at = query_retry_at[mhex] or 0.0
                if elapsed_sec >= next_at then
                    query_retry_at[mhex] = elapsed_sec + 2.0
                    pcall(vise.events.emit, "ws:db:query", { modelHex = mhex })
                end
            else
                text_slot = if text_slot == 1 then 2 else 1
                local base = Baseline.get()
                local use_base = base.valid and (base.road > 0 or base.offroad > 0)
                local road_d = StatsMath.compute_racing_delta(resolved.road, if use_base then base.road else nil)
                local off_d = StatsMath.compute_racing_delta(resolved.offroad, if use_base then base.offroad else nil)

                local make_h, model_h = get_vehicle_label_hashes(mhex)
                local make_loc = create_loc_from_hash(make_h)
                local model_loc = create_loc_from_hash(model_h)
                local year = get_vehicle_year(mhex)
                local storage_cap = FleetCache.get_storage_cap(mhex)
                local road_val_loc = create_loc_from_text(Constants.TEXT_HASHES.road_val, tostring(resolved.road))
                local off_val_loc = create_loc_from_text(Constants.TEXT_HASHES.off_val, tostring(resolved.offroad))
                local road_delta_loc = if road_d.comp_type ~= 0 then create_loc_from_text(Constants.TEXT_HASHES.road_delta, road_d.text) else "0x0"
                local off_delta_loc = if off_d.comp_type ~= 0 then create_loc_from_text(Constants.TEXT_HASHES.off_delta, off_d.text) else "0x0"

                pcall(vise.events.emit, "ws:panel:apply", {
                    modelHex = mhex,
                    itemHash = shop_pending_item_hash,
                    bars = resolved.bars,
                    baseBars = if use_base then base.bars else nil,
                    compareBars = cfg.compare_stat_bars,
                    compareRacing = cfg.compare_racing_class,
                    hasBoost = resolved.has_boost,
                    road = resolved.road,
                    offroad = resolved.offroad,
                    roadComp = road_d.comp_type,
                    offComp = off_d.comp_type,
                    roadAbsDelta = road_d.abs_delta,
                    offAbsDelta = off_d.abs_delta,
                    year = year,
                    storageCap = storage_cap,
                    makeHash = make_h,
                    modelHash = model_h,
                    makeLoc = make_loc,
                    modelLoc = model_loc,
                    roadValLoc = road_val_loc,
                    roadDeltaLoc = road_delta_loc,
                    offValLoc = off_val_loc,
                    offDeltaLoc = off_delta_loc,
                })
            end
        elseif shop_storage_active then
            -- Highlighted a non-vehicle item (tuning mod / repair / garage header) -> restore current car
            shop_storage_active = false
            shop_focused_model = nil
            shop_native_applied = false
            emit_fresh_restore()
        end
    end
end

function M.reset_for_test()
    screens = { camera = false, shop = false }
    shop_storage_active = false
    shop_focused_model = nil
    shop_native_applied = false
    shop_pending_item_hash = 0
    shop_pending_variant_hash = 0
    shop_pending_model_hex = nil
    shop_cur_veh_item = 0
    shop_nav_restore_timer = 0.0
    shop_needs_apply = false
    shop_needs_restore = false
    pending_cap_focus_hex = nil
    pending_cap_val = 0
    pending_type_focus_hex = nil
    pending_type_hash = 0
    elapsed_sec = 0.0
    query_retry_at = {}
end

return M
