-- In-vehicle WAiNK scanner manager:
--   1. Keeps RB available for scanning and forwards the driver's Space to vehicle controls.
--   2. Runs camera LOS vehicle probe via C++ (16-byte aligned SHAPETEST) excluding player's own car,
--      feeding external targets directly into native WAiNK focus hook (0x04500AF0).
--!strict

local Constants = require("ws_constants")
local StatsMath = require("ws_stats_math")
local Baseline = require("ws_baseline")
local ConfigMod = require("ws_config")

local M = {}

local up_hold_sec = 0.0
local up_consumed = false
local native_trigger_logged = false
local cam_inactive_sec = 0.0
local cam_flag_seen = false
local gamepad_active = true
local manual_hb_veh: string? = nil
local hb_ticks = 0
local hb_debug = false
local hb_sent_space = false
local hb_set_failed = false
local hb_driver_blocked = false
local intent_timer = 0.0
local intent_sent = false
local probe_accum = 0.0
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

local function control_just_pressed(control_hash: number): boolean
    for _, grp in { 2, 0 } do
        local ok, v = pcall(vise.native.call, "PAD::IS_CONTROL_JUST_PRESSED", "i32,u32->b", grp, control_hash)
        if ok and v == true then
            return true
        end
    end
    return false
end

local function control_pressed(control_hash: number): boolean
    local ok, v = pcall(vise.native.call, "PAD::IS_CONTROL_PRESSED", "i32,u32->b", 0, control_hash)
    return ok and v == true
end

local function hb_state(veh: string): string
    local ok, value = pcall(vise.native.call, "VEHICLE::_IS_VEHICLE_HANDBRAKE_ON", "h->b", veh)
    return if ok then tostring(value) else "error:" .. tostring(value)
end

local function release_manual_handbrake()
    local veh = manual_hb_veh
    if not veh then return end
    if vise.native.available() and vise.native.handle_valid(veh) then
        local before = if hb_debug then hb_state(veh) else ""
        local ok, err = pcall(vise.native.call, "VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b->", veh, false)
        if hb_debug then
            vise.log(string.format("[WAiNK Scanner] HB release ticks=%d before=%s set=%s after=%s",
                hb_ticks, before, if ok then "ok" else tostring(err), hb_state(veh)))
        end
    elseif hb_debug then
        vise.log("[WAiNK Scanner] HB release skipped: vehicle or native API unavailable")
    end
    manual_hb_veh = nil
    hb_ticks = 0
    hb_debug = false
    hb_sent_space = false
    hb_set_failed = false
end

local function send_handbrake_input(hash: number): string
    local ok, result = pcall(vise.native.call, "PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32->b", 0, hash, 1.0)
    return if ok then tostring(result) else "error:" .. tostring(result)
end

local function drive_handbrake(base: Baseline.BaselineSnapshot, debug_log: boolean, space: boolean, rb: boolean)
    local veh = base.cur_veh_handle
    local main = control_pressed(Constants.INPUT_VEH_HANDBRAKE)
    local alt = control_pressed(Constants.INPUT_VEH_HANDBRAKE_ALT)
    -- A next-frame input may still be visible on key-up. Never feed it back into itself.
    local custom_bind = not hb_sent_space and (main or alt)
    if (not space and not custom_bind) or not veh or not vise.native.handle_valid(veh) then
        hb_driver_blocked = false
        release_manual_handbrake()
        return
    end
    if manual_hb_veh and manual_hb_veh ~= veh then
        release_manual_handbrake()
    end
    local ok_driver, driver = pcall(vise.native.call, "VEHICLE::GET_DRIVER_OF_VEHICLE", "h->h", veh)
    if not ok_driver or not driver or not vise.native.handle_valid(driver) or StatsMath.handle_to_hex(driver) ~= base.ped_hex then
        if debug_log and not hb_driver_blocked then
            vise.log("[WAiNK Scanner] HB skipped: " .. (if ok_driver then "player is not driver" else tostring(driver)))
        end
        hb_driver_blocked = true
        release_manual_handbrake()
        return
    end
    hb_driver_blocked = false
    manual_hb_veh = veh
    hb_debug = debug_log
    hb_ticks += 1
    -- Read before writing again: tick 2 shows whether the first write survived a game update.
    local sample = debug_log and (hb_ticks <= 3 or hb_ticks == 15)
    local before = if sample then hb_state(veh) else ""
    local ok, err = pcall(vise.native.call, "VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b->", veh, true)
    local after = if sample then hb_state(veh) else ""
    -- The driving controller can replace script state. Feed only the two named actions
    -- for one frame at a time, never an emulated RB press or a persistent pad override.
    hb_sent_space = space
    local next_main, next_alt = "-", "-"
    if space then
        next_main = send_handbrake_input(Constants.INPUT_VEH_HANDBRAKE)
        next_alt = send_handbrake_input(Constants.INPUT_VEH_HANDBRAKE_ALT)
    end
    if sample then
        vise.log(string.format(
            "[WAiNK Scanner] HB tick=%d space=%s rb=%s ctrl=%s alt=%s before=%s set=%s after=%s nextMain=%s nextAlt=%s",
            hb_ticks, tostring(space), tostring(rb), tostring(main), tostring(alt), before,
            if ok then "ok" else tostring(err), after, next_main, next_alt))
    elseif debug_log and not ok and not hb_set_failed then
        vise.log("[WAiNK Scanner] HB set failed: " .. tostring(err))
    end
    hb_set_failed = not ok
end

local function is_kbm_down(): boolean
    return key_down("W")
        or key_down("A")
        or key_down("S")
        or key_down("D")
        or key_down("SPACE")
        or key_down("Q")
        or key_down("E")
        or key_down("SHIFT")
        or key_down("CTRL")
        or key_down("ALT")
        or key_down("MOUSE1")
        or key_down("MOUSE2")
        or key_down("MOUSE3")
end

local function update_input_mode(cfg: ConfigMod.Config)
    -- Keyboard and pad input can arrive on the same tick. The scan button is guarded separately.
    local prev = gamepad_active
    local kbm_now = is_kbm_down()
    if kbm_now then
        gamepad_active = false
    elseif pad_down("DPAD_UP") or pad_down("RB") or pad_down("LB") or pad_down("A") or pad_down("B") then
        gamepad_active = true
    end
    if gamepad_active ~= prev and Constants.DEVELOPMENT and cfg.debug_log and type(vise.log) == "function" then
        vise.log("[WAiNK Scanner] incar input mode: " .. (if gamepad_active then "gamepad" else "kbm"))
    end
end

local function block_scanner_controls(suppress_handbrake: boolean)
    -- Always pass disableRelatedActions=false so unrelated actions sharing a key (e.g. Mouse2=cancel) are never blocked.
    if suppress_handbrake then
        pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_HANDBRAKE, false)
        pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_HANDBRAKE_ALT, false)
    end
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_AIM, false)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_ATTACK, false)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_ATTACK2, false)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_PASSENGER_AIM, false)
    pcall(vise.native.call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, Constants.INPUT_VEH_PASSENGER_ATTACK, false)
end

local function set_intent(active: boolean)
    if intent_sent ~= active then
        intent_sent = active
        pcall(vise.events.emit, "ws:incar:intent", { active = active })
    end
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
        up_consumed = false
        cam_inactive_sec = 0.0
        cam_flag_seen = false
        intent_timer = 0.0
        set_intent(false)
        release_manual_handbrake()
        return
    end

    update_input_mode(cfg)

    local base = Baseline.get()
    if not base.in_vehicle or shop_open then
        up_hold_sec = 0.0
        up_consumed = false
        cam_inactive_sec = 0.0
        cam_flag_seen = false
        intent_timer = 0.0
        set_intent(false)
        release_manual_handbrake()
        return
    end

    local up_held = pad_down("DPAD_UP") or key_down("UP")
    local rb_down = pad_down("RB")
    local rb_held = rb_down or key_down("E")
    local b_pressed = pad_pressed("B")
        or key_pressed("ESC")
        or control_just_pressed(Constants.INPUT_GAME_MENU_CANCEL)
        or control_just_pressed(Constants.INPUT_CELLPHONE_CANCEL)
        or control_just_pressed(Constants.INPUT_FRONTEND_CANCEL)

    -- Keep native WAiNK open cleanly once entered (do NOT auto-kill via _IS_PED_MOBILE_PHONE_ACTIVE,
    -- which returns false during quick-viewfinder mode!). Close cleanly on native cancel (B/Mouse2/ESC),
    -- C++ UiCameraApp/cellphone_camera unregister, or PED_FLAG_WAINK_CAMERA (794) dropping after being observed true.
    local cam_open = native_camera_open
    if cam_open then
        local close_now = b_pressed
        if not close_now then
            local ok_p, ped_h = pcall(vise.native.call, "PLAYER::PLAYER_PED_ID", "->h")
            if ok_p and ped_h and vise.native.handle_valid(ped_h) then
                local ok_f, flag_on = pcall(vise.native.call, "PED::GET_PED_CONFIG_FLAG", "h,i32->b", ped_h, Constants.PED_FLAG_WAINK_CAMERA)
                if ok_f and flag_on == true then
                    cam_flag_seen = true
                    cam_inactive_sec = 0.0
                elseif ok_f and flag_on == false and cam_flag_seen then
                    cam_inactive_sec += dt
                    if cam_inactive_sec >= 0.25 then
                        close_now = true
                    end
                end
            end
        end
        if close_now then
            cam_open = false
            cam_inactive_sec = 0.0
            cam_flag_seen = false
            intent_timer = 0.0
            if on_camera_closed then
                on_camera_closed()
            end
            pcall(vise.events.emit, "ws:incar:cam_sync", { open = false })
        end
    else
        cam_inactive_sec = 0.0
        cam_flag_seen = false
    end

    -- Determine whether the player is actively requesting in-car WAiNK based on cfg.incar_trigger:
    --   "combo"      : Start with Up + RB together; once entered, stays active while holding Up (or until B)!
    --   "hold_up"    : Hold D-Pad Up (>= 0.25s) OR Up + RB (identical to on-foot)
    --   "phone_only" : Never intercept D-Pad Up; use the unlocked WAiNK icon in the phone
    local trig_mode = cfg.incar_trigger
    local combo_active = up_held and rb_held
    local trigger_now = false
    -- Closing the camera while the launch combo is held must not launch it again.
    up_consumed = up_held and (up_consumed or native_camera_open or b_pressed)
    if not cam_open and not up_consumed then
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

    -- The timeout bridges launch only. Once open, the camera session covers both
    -- the viewfinder and the result, and a real close ends the bypass immediately.
    if b_pressed or native_camera_open then
        intent_timer = 0.0
    elseif trigger_now then
        intent_timer = 0.8
    elseif intent_timer > 0.0 and up_held then
        -- Stay armed as long as player keeps holding D-Pad Up after activating!
        intent_timer = 0.8
    elseif intent_timer > 0.0 then
        intent_timer = math.max(0.0, intent_timer - dt)
    end
    local native_window = cam_open or intent_timer > 0.0
    set_intent(native_window)

    -- Steering with WASD must not let RB brake. Space explicitly wins even during a scan.
    if cam_open or trigger_now or (native_window and up_held) then
        local space = key_down("SPACE")
        local suppress_handbrake = not space and (gamepad_active or rb_down or key_down("Q"))
        block_scanner_controls(suppress_handbrake)
        if cam_open and not suppress_handbrake then
            pcall(vise.native.call, "PAD::ENABLE_CONTROL_ACTION", "i32,u32->", 0, Constants.INPUT_VEH_HANDBRAKE)
            pcall(vise.native.call, "PAD::ENABLE_CONTROL_ACTION", "i32,u32->", 0, Constants.INPUT_VEH_HANDBRAKE_ALT)
            drive_handbrake(base, Constants.DEVELOPMENT and cfg.debug_log, space, rb_down)
        else
            release_manual_handbrake()
        end
    else
        release_manual_handbrake()
    end

    -- Feed 9-ray forgiving external vehicle cone probe to native focus hook (0x04500AF0) every 40ms
    if native_window then
        probe_accum += dt
        if probe_accum >= 0.04 then
            probe_accum = 0.0
            emit_camera_probe(cfg.scan_range_m)
        end
    end

    if cam_open then
        return
    end

    -- Trigger vanilla Hold-D-Pad-Up WAiNK action (0xBD38566B -> shared::func_7EE829 -> func_792FF5(0xC55F9698))
    if trigger_now then
        pcall(vise.native.call, "PAD::ENABLE_CONTROL_ACTION", "i32,u32->", 0, 0xBD38566B)
        local ok_s, res_s = pcall(vise.native.call, "PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32->b", 0, 0xBD38566B, 1.0)
        if not native_trigger_logged then
            native_trigger_logged = true
            if Constants.DEVELOPMENT and cfg.debug_log and type(vise.log) == "function" then
                vise.log(string.format("[WAiNK Scanner] in-car trigger (%s) 0xBD38566B: ok=%s res=%s", trig_mode, tostring(ok_s), tostring(res_s)))
            end
        end
    end

end

function M.release_handbrake()
    release_manual_handbrake()
end

function M.reset_for_test()
    up_hold_sec = 0.0
    up_consumed = false
    native_trigger_logged = false
    cam_inactive_sec = 0.0
    cam_flag_seen = false
    gamepad_active = true
    manual_hb_veh = nil
    hb_ticks = 0
    hb_debug = false
    hb_sent_space = false
    hb_set_failed = false
    hb_driver_blocked = false
    intent_timer = 0.0
    intent_sent = false
    probe_accum = 0.0
end

return M
