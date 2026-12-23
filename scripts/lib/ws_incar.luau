-- In-vehicle WAiNK scanner manager:
--   1. Disables INPUT_VEH_HANDBRAKE (RB) whenever WAiNK is open/held inside a vehicle.
--   2. Runs camera LOS vehicle probe via C++ (16-byte aligned SHAPETEST) excluding player's own car,
--      feeding external targets directly into native WAiNK focus hook (0x04500AF0).
--   3. Optional fallback viewfinder overlay on (D-Pad Up + RB) if enabled in settings.
--!strict

local Constants = require("ws_constants")
local StatsMath = require("ws_stats_math")
local FleetCache = require("ws_fleet_cache")
local Baseline = require("ws_baseline")
local ConfigMod = require("ws_config")

export type InCarHudSnapshot = {
    fallback_active: boolean,
    has_target: boolean,
    scanned: boolean,
    scan_progress: number, -- 0..1
    page: number,          -- 1 = Stats (default unlocked!), 2 = Security/Status, 3 = Details
    model_hex: string,
    source: string,
    has_boost: boolean,
    bars: { number },
    base_bars: { number }?,
    road: number,
    offroad: number,
    base_road: number?,
    base_offroad: number?,
    compare_bars: boolean,
    compare_racing: boolean,
    target_speed_kmh: number,
    target_dist_m: number,
}

local M = {}

local up_hold_sec = 0.0
local native_trigger_logged = false
local cam_inactive_sec = 0.0
local intent_timer = 0.0
local intent_sent = false
local probe_accum = 0.0
local fallback_active = false
local scan_progress = 0.0
local scanned_hex = ""
local target_hex = Constants.ZERO_HANDLE_HEX
local target_handle: string? = nil
local page = 1
local queried_models: { [string]: boolean } = {}

local hud: InCarHudSnapshot = {
    fallback_active = false,
    has_target = false,
    scanned = false,
    scan_progress = 0.0,
    page = 1,
    model_hex = "",
    source = "STOCK",
    has_boost = false,
    bars = { 0, 0, 0, 0, 0 },
    base_bars = nil,
    road = 0,
    offroad = 0,
    base_road = nil,
    base_offroad = nil,
    compare_bars = true,
    compare_racing = true,
    target_speed_kmh = 0.0,
    target_dist_m = 0.0,
}

local function pad_down(btn: string): boolean
    if type(vise) ~= "table" or type(vise.input) ~= "table" then
        return false
    end
    local ok, v = pcall(vise.input.pad_is_down, btn)
    return ok and v == true
end

local function pad_pressed(btn: string): boolean
    if type(vise) ~= "table" or type(vise.input) ~= "table" then
        return false
    end
    local ok, v = pcall(vise.input.pad_just_pressed, btn)
    return ok and v == true
end

local function key_down(k: string): boolean
    if type(vise) ~= "table" or type(vise.input) ~= "table" then
        return false
    end
    local ok, v = pcall(vise.input.is_down, k)
    return ok and v == true
end

local function key_pressed(k: string): boolean
    if type(vise) ~= "table" or type(vise.input) ~= "table" then
        return false
    end
    local ok, v = pcall(vise.input.just_pressed, k)
    return ok and v == true
end

local function disable_handbrake()
    -- Suppress handbrake (RB) and unarmed drive-by aim/attack (middle finger / weapon) while WAiNK is active in-car
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_HANDBRAKE, true)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_AIM, true)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_ATTACK, true)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_ATTACK2, true)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_PASSENGER_AIM, true)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_PASSENGER_ATTACK, true)
end

local function set_intent(active: boolean)
    if intent_sent ~= active then
        intent_sent = active
        pcall(vise.events.emit, "ws:incar:intent", { active = active })
    end
end

local function close_fallback()
    fallback_active = false
    scan_progress = 0.0
    scanned_hex = ""
    target_hex = Constants.ZERO_HANDLE_HEX
    target_handle = nil
    page = 1
    hud.fallback_active = false
    hud.has_target = false
    hud.scanned = false
    hud.scan_progress = 0.0
end

function M.get_hud(): InCarHudSnapshot
    return hud
end

function M.is_fallback_active(): boolean
    return fallback_active
end

function M.on_probe_hit(payload: any)
    if type(payload) ~= "table" or type(payload.handle) ~= "string" then
        return
    end
    local hex = string.upper(payload.handle)
    if hex == Constants.ZERO_HANDLE_HEX or #hex ~= 32 then
        target_hex = Constants.ZERO_HANDLE_HEX
        target_handle = nil
        return
    end
    local base = Baseline.get()
    if hex == base.cur_veh_hex then
        target_hex = Constants.ZERO_HANDLE_HEX
        target_handle = nil
        return
    end
    if hex ~= target_hex then
        scan_progress = 0.0
    end
    target_hex = hex
    target_handle = StatsMath.hex_to_handle(hex)
end

local function emit_camera_probe(range_m: number)
    local ok_c, cx, cy, cz = pcall(vise.native.call, "CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3")
    if not ok_c or type(cx) ~= "number" or type(cy) ~= "number" or type(cz) ~= "number" then
        return
    end
    local ok_r, pitch, _, yaw = pcall(vise.native.call, "CAMERA::GET_FINAL_RENDERED_CAM_ROT", "i32->v3", 2)
    if not ok_r or type(pitch) ~= "number" or type(yaw) ~= "number" then
        return
    end
    -- GTA VI camera rotation is ALREADY in radians; never apply math.rad()!
    local dx, dy, dz = StatsMath.cam_rot_to_dir(pitch, yaw)
    pcall(vise.events.emit, "ws:incar:probe", {
        ox = cx,
        oy = cy,
        oz = cz,
        dx = dx,
        dy = dy,
        dz = dz,
        dist = range_m,
    })
end

function M.tick(dt: number, cfg: ConfigMod.Config, native_camera_open: boolean, shop_open: boolean, on_camera_closed: (() -> ())?)
    if not cfg.enabled or not cfg.allow_in_vehicle or not vise.native.available() then
        up_hold_sec = 0.0
        cam_inactive_sec = 0.0
        intent_timer = 0.0
        set_intent(false)
        if fallback_active then
            close_fallback()
        end
        return
    end

    local base = Baseline.get()
    if not base.in_vehicle or shop_open then
        up_hold_sec = 0.0
        cam_inactive_sec = 0.0
        intent_timer = 0.0
        set_intent(false)
        if fallback_active then
            close_fallback()
        end
        return
    end

    local up_held = pad_down("DPAD_UP") or key_down("UP")
    local rb_held = pad_down("RB") or key_down("E")
    local b_pressed = pad_pressed("B") or key_pressed("ESC")

    -- Keep native WAiNK open cleanly once entered (do NOT auto-kill via _IS_PED_MOBILE_PHONE_ACTIVE,
    -- which returns false during quick-viewfinder mode!). Close cleanly ONLY on B/ESC (or C++ f_30=0).
    local cam_open = native_camera_open
    if cam_open and b_pressed then
        cam_open = false
        cam_inactive_sec = 0.0
        if on_camera_closed then
            on_camera_closed()
        end
        pcall(vise.events.emit, "ws:incar:cam_sync", { open = false })
    end

    -- Determine whether the player is actively requesting in-car WAiNK based on cfg.incar_trigger:
    --   "combo"      : Start with Up + RB together; once entered, stays active while holding Up (or until B)!
    --   "hold_up"    : Hold D-Pad Up (>= 0.25s) OR Up + RB (identical to on-foot)
    --   "phone_only" : Never intercept D-Pad Up; use the unlocked WAiNK icon in the phone
    local trig_mode = cfg.incar_trigger
    local combo_active = up_held and rb_held
    local trigger_now = false
    if not cam_open then
        if up_held then
            up_hold_sec += dt
            if trig_mode == "combo" then
                trigger_now = combo_active
            elseif trig_mode == "hold_up" then
                trigger_now = (up_hold_sec >= 0.25) or combo_active
            end
        else
            up_hold_sec = 0.0
            native_trigger_logged = false
        end
    else
        up_hold_sec = 0.0
        native_trigger_logged = false
    end

    -- Arm native in-vehicle WAiNK intent window while WAiNK is open, while holding Up after trigger,
    -- or while actively pressing the trigger combo (short 0.8s tail after releasing RB while Up stays held).
    if b_pressed then
        intent_timer = 0.0
    elseif cam_open or trigger_now then
        intent_timer = 0.8
    elseif intent_timer > 0.0 and up_held then
        -- Stay armed as long as player keeps holding D-Pad Up after activating!
        intent_timer = 0.8
    elseif intent_timer > 0.0 then
        intent_timer = math.max(0.0, intent_timer - dt)
    end
    local native_window = cam_open or intent_timer > 0.0
    set_intent(native_window)

    -- Suppress handbrake & drive-by aim while WAiNK is open, actively triggered, or held open via Up
    if native_window or fallback_active then
        disable_handbrake()
    end

    -- Feed 9-ray forgiving external vehicle cone probe to native focus hook (0x04500AF0) every 40ms
    if native_window and not fallback_active then
        probe_accum += dt
        if probe_accum >= 0.04 then
            probe_accum = 0.0
            emit_camera_probe(cfg.scan_range_m)
        end
    end

    -- If native WAiNK camera opened inside the vehicle, close fallback overlay if active
    if cam_open then
        if fallback_active then
            close_fallback()
        end
        return
    end

    -- Trigger vanilla Hold-D-Pad-Up WAiNK action (0xBD38566B -> shared::func_7EE829 -> func_792FF5(0xC55F9698))
    if trigger_now then
        pcall(vise.native.call, "PAD::ENABLE_CONTROL_ACTION", "i32,u32->", 0, 0xBD38566B)
        local ok_s, res_s = pcall(vise.native.call, "PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32->b", 0, 0xBD38566B, 1.0)
        if not native_trigger_logged then
            native_trigger_logged = true
            if cfg.debug_log and type(vise.log) == "function" then
                vise.log(string.format("[WAiNK Scanner] in-car trigger (%s) 0xBD38566B: ok=%s res=%s", trig_mode, tostring(ok_s), tostring(res_s)))
            end
        end
    end

    -- Optional fallback viewfinder is opt-in (disabled by default so native WAiNK UI is used)
    if not cfg.use_incar_fallback then
        if fallback_active then
            close_fallback()
        end
        hud.fallback_active = false
        return
    end

    -- Detect Hold D-Pad Up (or Up + RB) when opt-in fallback overlay is enabled
    if not fallback_active then
        if up_held and (up_hold_sec >= 0.42 or (up_hold_sec >= 0.18 and rb_held)) then
            fallback_active = true
            page = 1
            scan_progress = 0.0
            scanned_hex = ""
            probe_accum = 0.1
        end
        hud.fallback_active = false
        return
    end

    -- Close fallback overlay on B / Circle / Escape
    if pad_pressed("B") or key_pressed("ESC") then
        close_fallback()
        return
    end

    -- Switch 3 native-like pages with R3 / RS / TAB
    if pad_pressed("RS") or key_pressed("TAB") then
        page = (page % 3) + 1
    end

    -- Refresh vehicle raycast every 50ms
    probe_accum += dt
    if probe_accum >= 0.05 then
        probe_accum = 0.0
        emit_camera_probe(cfg.scan_range_m)
    end

    -- Validate hit target vehicle and update HUD snapshot
    local valid_target = false
    if target_handle and vise.native.handle_valid(target_handle) then
        local ok_ex, ex = pcall(vise.native.call, "ENTITY::DOES_ENTITY_EXIST", "h->b", target_handle)
        local ok_iv, iv = pcall(vise.native.call, "ENTITY::IS_ENTITY_A_VEHICLE", "h->b", target_handle)
        if ok_ex and ex and ok_iv and iv and target_hex ~= base.cur_veh_hex then
            valid_target = true
        end
    end

    hud.fallback_active = true
    hud.page = page

    if not valid_target or not target_handle then
        hud.has_target = false
        hud.scanned = false
        hud.scan_progress = 0.0
        scan_progress = 0.0
        return
    end

    hud.has_target = true
    local already_scanned = (scanned_hex == target_hex)
    if not already_scanned then
        if rb_held then
            scan_progress = math.min(1.0, scan_progress + dt * 2.2)
            if scan_progress >= 1.0 then
                scanned_hex = target_hex
                already_scanned = true
                -- Register native WAiNK discovery flag on the scanned vehicle!
                local ok_pi, p_idx = pcall(vise.native.call, "PLAYER::GET_PLAYER_INDEX", "->i32")
                if ok_pi and type(p_idx) == "number" then
                    pcall(vise.native.call, Constants.NATIVE_SET_DISCOVERED, "i32,h,b->", p_idx, target_handle, true)
                end
            end
        else
            scan_progress = math.max(0.0, scan_progress - dt * 3.0)
        end
    end

    hud.scanned = already_scanned
    hud.scan_progress = if already_scanned then 1.0 else scan_progress

    -- Read target vehicle telemetry on script tick (never on HUD thread!)
    local ok_m, raw_m = pcall(vise.native.call, "ENTITY::GET_ENTITY_MODEL", "h->u64", target_handle)
    local mhex = if ok_m then StatsMath.normalize_model_hex(raw_m) else nil
    if not mhex then
        hud.has_target = false
        return
    end

    local resolved = FleetCache.resolve(mhex, nil, nil)
    if not resolved then
        if not queried_models[mhex] then
            queried_models[mhex] = true
            pcall(vise.events.emit, "ws:db:query", { modelHex = mhex })
        end
        hud.model_hex = mhex
        hud.bars = { 0, 0, 0, 0, 0 }
        hud.road = 0
        hud.offroad = 0
    else
        hud.model_hex = mhex
        hud.source = resolved.source
        hud.bars = resolved.bars
        hud.road = resolved.road
        hud.offroad = resolved.offroad
    end

    local ok_b, boost_item = pcall(vise.native.call, "VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", target_handle, Constants.SLOT_BOOST)
    hud.has_boost = ok_b and type(boost_item) == "number" and boost_item > 0

    local ok_sp, spd = pcall(vise.native.call, "ENTITY::GET_ENTITY_SPEED", "h->f32", target_handle)
    hud.target_speed_kmh = if ok_sp and type(spd) == "number" then math.max(0.0, spd * 3.6) else 0.0

    local ok_tc, tx, ty, tz = pcall(vise.native.call, "ENTITY::GET_ENTITY_COORDS", "h,b->v3", target_handle, true)
    local ok_cc, cx, cy, cz = pcall(vise.native.call, "CAMERA::GET_FINAL_RENDERED_CAM_COORD", "->v3")
    if ok_tc and ok_cc and type(tx) == "number" and type(cx) == "number" then
        hud.target_dist_m = StatsMath.distance3(cx, cy, cz, tx, ty, tz)
    else
        hud.target_dist_m = 0.0
    end

    local use_base = base.valid and (base.road > 0 or base.offroad > 0)
    hud.base_bars = if use_base then base.bars else nil
    hud.base_road = if use_base then base.road else nil
    hud.base_offroad = if use_base then base.offroad else nil
    hud.compare_bars = cfg.compare_stat_bars
    hud.compare_racing = cfg.compare_racing_class
end

function M.reset_for_test()
    up_hold_sec = 0.0
    native_trigger_logged = false
    cam_inactive_sec = 0.0
    intent_timer = 0.0
    intent_sent = false
    probe_accum = 0.0
    queried_models = {}
    close_fallback()
end

return M
