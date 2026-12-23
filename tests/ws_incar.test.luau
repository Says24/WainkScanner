local T = require("vise_test")
local InCar = require("ws_incar")
local Constants = require("ws_constants")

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

    -- Handbrake control (INPUT_VEH_HANDBRAKE = 0x65D24C98) must be disabled while WAiNK is active in vehicle
    local calls = T.calls("PAD::DISABLE_CONTROL_ACTION", "i32,u32,b")
    T.truthy(#calls >= 1)
    T.equal(calls[1][1], 0)
    T.equal(calls[1][2], Constants.INPUT_VEH_HANDBRAKE)
    T.equal(calls[1][3], true)

    -- Camera probe should emit forward unit vector (+Y when yaw=0, pitch=0)
    local probes = T.events("ws:incar:probe")
    T.truthy(#probes >= 1)
    T.truthy(math.abs(probes[1].payload.dy - 1.0) < 1e-4)

    -- Self-vehicle filter unit check: zero handle clears target cleanly
    InCar.reset_for_test()
    InCar.on_probe_hit({ handle = Constants.ZERO_HANDLE_HEX })
    T.equal(InCar.get_hud().has_target, false)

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
            break
        end
    end
    T.truthy(saw_hb)
end)
