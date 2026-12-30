local T = require("vise_test")
local InCar = require("ws_incar")
local Constants = require("ws_constants")
local Config = require("ws_config")
local Baseline = require("ws_baseline")

T.test("disables handbrake and probes external vehicle when WAiNK is open inside a car", function()
    local cur_model_num = 0x000223344556677
    local cur_model_hex = string.format("%016X", cur_model_num)

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "v3", 10.0, 20.0, 5.0)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "v3", 0.0, 0.0, 0.0)

    vise.events.emit("ws:db:result", {
        modelHex = cur_model_hex,
        bars = { 4.3, 5.0, 3.5, 4.3, 3.0 },
        road = 431,
        offroad = 296,
    })
    T.clear_events()

    vise.events.emit("ws:ui:screen", { screen = "camera", open = true, ptr = "0x300000" })
    T.wait(200)

    -- Baseline event pushed to C++ core must mark current vehicle valid with Road 431
    local bases = T.events("ws:core:baseline")
    T.truthy(#bases >= 1)
    local b = bases[#bases].payload
    T.equal(b.valid, true)
    T.equal(b.road, 431)
    T.truthy(b.curVeh ~= Constants.ZERO_HANDLE_HEX)

    -- Handbrake control (INPUT_VEH_HANDBRAKE = 0x65D24C98) must be disabled with disableRelatedActions=false on gamepad
    local calls = T.calls("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b")
    T.truthy(#calls >= 1)
    T.equal(calls[1][1], 0)
    T.equal(calls[1][2], Constants.INPUT_VEH_HANDBRAKE)
    T.equal(calls[1][3], false)

    -- Camera probe should emit forward unit vector (+Y when yaw=0, pitch=0)
    local probes = T.events("ws:incar:probe")
    T.truthy(#probes >= 1)
    T.truthy(math.abs(probes[1].payload.dy - 1.0) < 1e-4)

    InCar.reset_for_test()
    vise.events.emit("ws:ui:screen", { screen = "camera", open = false, ptr = "0x0" })
    T.wait(60)
end)

T.test("baseline falls back to last active vehicle when player exits on foot", function()
    local last_model_num = 0x000334455667788
    local last_model_hex = string.format("%016X", last_model_num)

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 0)
    T.fake("PLAYER::GET_PLAYERS_LAST_VEHICLE", "h", 25)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", last_model_num)

    vise.events.emit("ws:db:result", {
        modelHex = last_model_hex,
        bars = { 6.2, 6.8, 5.9, 4.1, 3.8 },
        road = 540,
        offroad = 310,
    })
    T.clear_events()
    T.wait(120)

    local bases = T.events("ws:core:baseline")
    T.truthy(#bases >= 1)
    local b = bases[#bases].payload
    T.equal(b.valid, true)
    T.equal(b.curVeh, Constants.ZERO_HANDLE_HEX)
    T.truthy(b.baseVeh ~= Constants.ZERO_HANDLE_HEX)
    T.equal(b.modelHex, last_model_hex)
    T.equal(b.road, 540)
end)

T.test("Hold DPAD_UP + RB inside car arms native WAiNK intent, probes outside, and suppresses handbrake", function()
    local cur_model_num = 0x000445566778899

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "v3", 0.0, 0.0, 2.0)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "v3", 0.0, 0.0, 0.0)

    T.clear_events()
    T.pad_hold("DPAD_UP")
    T.pad_hold("RB")
    T.wait(200)
    T.pad_release("RB")
    T.pad_release("DPAD_UP")

    local intents = T.events("ws:incar:intent")
    T.truthy(#intents >= 1)
    T.equal(intents[1].payload.active, true)

    local probes = T.events("ws:incar:probe")
    T.truthy(#probes >= 1)
    local hb_calls = T.calls("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b")
    T.truthy(#hb_calls >= 1)
    local saw_hb = false
    for _, c in ipairs(hb_calls) do
        if c[2] == Constants.INPUT_VEH_HANDBRAKE then
            saw_hb = true
            T.equal(c[3], false)
            break
        end
    end
    T.truthy(saw_hb)
    InCar.reset_for_test()
end)

T.test("KBM mode leaves vehicle handbrake enabled while WAiNK is open in car", function()
    T.reset()
    local cur_model_num = 0x0005566778899AA

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("VEHICLE::GET_DRIVER_OF_VEHICLE", "h", 1)
    T.fake("PAD::IS_CONTROL_PRESSED", "b", false)
    T.fake("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "b", true)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "v3", 10.0, 20.0, 5.0)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "v3", 0.0, 0.0, 0.0)

    T.clear_events()
    -- Simulate JF PC Native Controls: pressing Space/Q on keyboard also drives stand-in GameInput A/RB!
    T.hold("SPACE")
    T.hold("Q")
    T.pad_hold("A")
    T.pad_hold("RB")
    vise.events.emit("ws:ui:screen", { screen = "camera", open = true, ptr = "0x300010" })
    T.wait(200)
    T.pad_release("RB")
    T.pad_release("A")
    T.release("Q")
    T.release("SPACE")

    local calls = T.calls("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b")
    T.truthy(#calls >= 1)
    local saw_hb = false
    local saw_aim = false
    for _, c in ipairs(calls) do
        T.equal(c[3], false)
        if c[2] == Constants.INPUT_VEH_HANDBRAKE then
            saw_hb = true
        elseif c[2] == Constants.INPUT_VEH_AIM then
            saw_aim = true
        end
    end
    T.equal(saw_hb, false)
    T.equal(saw_aim, true)

    -- Holding Space during KBM WAiNK must engage VEHICLE::SET_VEHICLE_HANDBRAKE(veh, true),
    -- and releasing Space must release it with SET_VEHICLE_HANDBRAKE(veh, false).
    local set_hb = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.truthy(#set_hb >= 1)
    T.equal(set_hb[1][1], 10)
    T.equal(set_hb[1][2], true)
    local pulses = T.calls("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32")
    T.equal(#pulses, 2 * #set_hb)
    T.equal(pulses[1][1], 0)
    T.equal(pulses[1][2], Constants.INPUT_VEH_HANDBRAKE)
    T.equal(pulses[2][2], Constants.INPUT_VEH_HANDBRAKE_ALT)
    T.equal(pulses[1][3], 1)
    T.equal(pulses[2][3], 1)

    T.wait(60)
    local after_rel = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.truthy(#after_rel > #set_hb)
    T.equal(after_rel[#after_rel][2], false)
    T.equal(#T.calls("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "i32,u32,f32"), #pulses)
    T.assert_not_called("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON")

    InCar.reset_for_test()
    vise.events.emit("ws:ui:screen", { screen = "camera", open = false, ptr = "0x0" })
    T.wait(60)
end)

-- Step the scanner directly so each simulated frame consumes exactly the expected readbacks.
local function driving_fixture()
    T.wait(0) -- fresh VISE per-frame log budget for the direct tick calls below
    T.reset()
    InCar.reset_for_test()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("VEHICLE::GET_DRIVER_OF_VEHICLE", "h", 1)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", 42)
    T.fake("PAD::IS_CONTROL_PRESSED", "b", false)
    T.fake("PAD::IS_CONTROL_JUST_PRESSED", "b", false)
    T.fake("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "b", true)
    Baseline.tick(0.016)
    local cfg = Config.defaults()
    cfg.debug_log = true
    return cfg
end

T.test("handbrake logs state before, after and next tick even if the engine clears it", function()
    local cfg = driving_fixture()
    T.fake_seq("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON", "b", { false, true, false, true, true, false })
    T.hold("SPACE")
    InCar.tick(0.016, cfg, true, false)
    InCar.tick(0.016, cfg, true, false)
    T.release("SPACE")
    -- Previous synthetic input can be visible on the first frame after key-up.
    T.fake("PAD::IS_CONTROL_PRESSED", "b", true)
    InCar.tick(0.016, cfg, true, false)
    T.fake("PAD::IS_CONTROL_PRESSED", "b", false)
    InCar.tick(0.016, cfg, true, false)
    if Constants.DEVELOPMENT then
        T.logged("HB tick=1 space=true rb=false ctrl=false alt=false before=false set=ok after=true")
        T.logged("HB tick=2 space=true rb=false ctrl=false alt=false before=false set=ok after=true")
        T.logged("HB release ticks=2 before=true set=ok after=false")
        T.assert_called("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON", 6)
    else
        T.assert_not_called("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON")
    end
    T.assert_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME", 4)
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 3)
    T.equal(calls[3][2], false)
    InCar.reset_for_test()
end)

T.test("steering with W cannot turn RB or Q into a brake, Space still works with RB held", function()
    local cfg = driving_fixture()
    T.fake("PAD::IS_CONTROL_PRESSED", "b", true)
    T.hold("W")
    T.pad_hold("RB")
    InCar.tick(0.016, cfg, true, false)
    T.pad_release("RB")
    T.hold("Q")
    InCar.tick(0.016, cfg, true, false)
    T.release("Q")
    T.assert_not_called("VEHICLE::SET_VEHICLE_HANDBRAKE")
    T.assert_not_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME")
    local blocked = T.calls("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b")
    T.equal(blocked[1][2], Constants.INPUT_VEH_HANDBRAKE)
    T.equal(blocked[2][2], Constants.INPUT_VEH_HANDBRAKE_ALT)
    T.pad_hold("RB")
    T.hold("SPACE")
    InCar.tick(0.016, cfg, true, false)
    T.release("SPACE")
    InCar.tick(0.016, cfg, true, false)
    T.pad_release("RB")
    T.release("W")
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 2)
    T.equal(calls[1][2], true)
    T.equal(calls[2][2], false)
    T.assert_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME", 2)
    InCar.reset_for_test()
end)

T.test("closing the camera releases the brake and ends the vehicle bypass immediately", function()
    local cfg = driving_fixture()
    T.hold("SPACE")
    InCar.tick(0.016, cfg, true, false)
    InCar.tick(0.016, cfg, false, false)
    local intents = T.events("ws:incar:intent")
    T.equal(intents[#intents].payload.active, false)
    InCar.tick(0.016, cfg, false, false)
    T.release("SPACE")
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 2)
    T.equal(calls[2][2], false)
    T.assert_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME", 2)
    InCar.reset_for_test()
end)

T.test("closing with Up and RB held does not relaunch until Up is pressed again", function()
    local cfg = driving_fixture()
    T.pad_hold("DPAD_UP")
    T.pad_hold("RB")
    InCar.tick(0.016, cfg, true, false)
    InCar.tick(0.016, cfg, false, false)
    InCar.tick(0.016, cfg, false, false)
    T.assert_not_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME")
    T.pad_release("DPAD_UP")
    InCar.tick(0.016, cfg, false, false)
    T.pad_hold("DPAD_UP")
    InCar.tick(0.016, cfg, false, false)
    T.pad_release("RB")
    T.pad_release("DPAD_UP")
    T.assert_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME", 1)
    InCar.reset_for_test()
end)

T.test("Space never brakes from a passenger seat and releases when driver changes", function()
    local cfg = driving_fixture()
    T.hold("SPACE")
    T.fake("VEHICLE::GET_DRIVER_OF_VEHICLE", "h", 2)
    InCar.tick(0.016, cfg, true, false)
    T.assert_not_called("VEHICLE::SET_VEHICLE_HANDBRAKE")
    T.assert_not_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME")
    T.fake("VEHICLE::GET_DRIVER_OF_VEHICLE", "h", 1)
    InCar.tick(0.016, cfg, true, false)
    T.fake("VEHICLE::GET_DRIVER_OF_VEHICLE", "h", 2)
    InCar.tick(0.016, cfg, true, false)
    T.release("SPACE")
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 2)
    T.equal(calls[2][1], 10)
    T.equal(calls[2][2], false)
    InCar.reset_for_test()
end)

T.test("long holds limit readbacks, release on shop entry, and do not retry after unload", function()
    local cfg = driving_fixture()
    T.fake("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON", "b", true)
    T.fake("PAD::SET_CONTROL_VALUE_NEXT_FRAME", "b", false)
    local prior_logs = T.log_count("HB tick=")
    T.hold("SPACE")
    for _ = 1, 25 do
        InCar.tick(0.016, cfg, true, false)
    end
    T.equal(T.log_count("HB tick=") - prior_logs, if Constants.DEVELOPMENT then 4 else 0)
    if Constants.DEVELOPMENT then
        T.logged("nextMain=false nextAlt=false")
        T.assert_called("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON", 8)
    else
        T.assert_not_called("VEHICLE::_IS_VEHICLE_HANDBRAKE_ON")
    end
    InCar.tick(0.016, cfg, true, true)
    T.release("SPACE")
    InCar.release_handbrake()
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 26)
    T.equal(calls[26][2], false)
    InCar.reset_for_test()
end)

T.test("a remapped keyboard action works without generating synthetic button presses", function()
    local cfg = driving_fixture()
    T.hold("W")
    T.fake("PAD::IS_CONTROL_PRESSED", "b", true)
    InCar.tick(0.016, cfg, true, false)
    T.fake("PAD::IS_CONTROL_PRESSED", "b", false)
    InCar.tick(0.016, cfg, true, false)
    T.release("W")
    T.assert_not_called("PAD::SET_CONTROL_VALUE_NEXT_FRAME")
    local calls = T.calls("VEHICLE::SET_VEHICLE_HANDBRAKE", "h,b")
    T.equal(#calls, 2)
    T.equal(calls[1][2], true)
    T.equal(calls[2][2], false)
    InCar.reset_for_test()
end)

T.test("native cancel control closes WAiNK in vehicle and clears intent immediately", function()
    local cur_model_num = 0x00066778899AABB

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "v3", 0.0, 0.0, 2.0)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "v3", 0.0, 0.0, 0.0)
    T.fake("PAD::IS_CONTROL_JUST_PRESSED", "b", false)

    T.clear_events()
    vise.events.emit("ws:ui:screen", { screen = "camera", open = true, ptr = "0x300020" })
    T.wait(100)

    T.clear_events()
    T.fake("PAD::IS_CONTROL_JUST_PRESSED", "b", true)
    T.wait(60)
    T.fake("PAD::IS_CONTROL_JUST_PRESSED", "b", false)

    local syncs = T.events("ws:incar:cam_sync")
    T.truthy(#syncs >= 1)
    T.equal(syncs[#syncs].payload.open, false)

    local intents = T.events("ws:incar:intent")
    T.truthy(#intents >= 1)
    T.equal(intents[#intents].payload.active, false)

    InCar.reset_for_test()
end)

T.test("PED_FLAG_WAINK_CAMERA drop automatically closes stuck WAiNK state", function()
    local cur_model_num = 0x000778899AABBCC

    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 10)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", cur_model_num)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_COORD", "v3", 0.0, 0.0, 2.0)
    T.fake("CAMERA::GET_FINAL_RENDERED_CAM_ROT", "v3", 0.0, 0.0, 0.0)
    T.fake("PAD::IS_CONTROL_JUST_PRESSED", "b", false)
    T.fake("PED::GET_PED_CONFIG_FLAG", "b", true)

    T.clear_events()
    vise.events.emit("ws:ui:screen", { screen = "camera", open = true, ptr = "0x300030" })
    T.wait(120)

    T.clear_events()
    T.fake("PED::GET_PED_CONFIG_FLAG", "b", false)
    T.wait(350)

    local syncs = T.events("ws:incar:cam_sync")
    T.truthy(#syncs >= 1)
    T.equal(syncs[#syncs].payload.open, false)

    local intents = T.events("ws:incar:intent")
    T.truthy(#intents >= 1)
    T.equal(intents[#intents].payload.active, false)

    InCar.reset_for_test()
end)

T.test("a previously unknown model never inherits the last vehicle's stats while waiting for the engine", function()
    T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 100)
    T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
    T.fake("ENTITY::IS_ENTITY_A_VEHICLE", "b", true)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", 7123)
    Baseline.tick(0.016)
    Baseline.on_db_result(string.format("%016X", 7123), {4, 4, 4, 4, 4}, 410, 300)
    T.equal(Baseline.get().valid, true)
    T.fake("PED::GET_VEHICLE_PED_IS_USING", "h", 101)
    T.fake("ENTITY::GET_ENTITY_MODEL", "u64", 7124)
    Baseline.tick(0.016)
    T.equal(Baseline.get().valid, false)
    T.equal(Baseline.get().road, 0)
    T.equal(Baseline.get().bars[1], 0)
    Baseline.on_db_result(string.format("%016X", 7123), {4, 4, 4, 4, 4}, 410, 300)
    T.equal(Baseline.get().valid, false)
    Baseline.on_db_result(string.format("%016X", 7124), {5, 5, 5, 5, 5}, 510, 355)
    T.equal(Baseline.get().road, 510)
end)

T.test("Baseline.load safely rejects corrupt or zero-rated stored baselines", function()
    local bad_cases = {
        { m = "0000000000001234", b = { "bad", 4, 4, 4, 4 }, r = 400, o = 300 },
        { m = "0000000000001234", b = { 4, 4, 4 }, r = 400, o = 300 },
        { m = "0000000000001234", b = { 4, 4, 4, 4, 4 }, r = 0, o = 0 },
        { m = "0000000000001234", b = { 0, 0, 0, 0, 0 }, r = 400, o = 300 },
    }
    -- First set a known-good baseline so we verify bad loads never overwrite or crash
    vise.storage.set("ws_last_baseline_v1", { m = "0000000000001234", id = 11, b = { 5, 5, 5, 5, 5 }, r = 500, o = 350, bs = true })
    Baseline.load()
    T.equal(Baseline.get().valid, true)
    T.equal(Baseline.get().road, 500)
    T.equal(Baseline.get().owned_id, 11)

    for _, raw in ipairs(bad_cases) do
        vise.storage.set("ws_last_baseline_v1", raw)
        Baseline.load()
        T.equal(Baseline.get().road, 500)
    end
end)
