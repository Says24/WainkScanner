-- WAiNK Scanner constants (GTA VI Scarlett 1.0.2.1 verified hashes).
--!strict

local C = {}

C.MOD_NAME = "WAiNK Scanner"
C.VERSION = "1.0.0"

-- Input control hashes (JOAAT32)
C.INPUT_VEH_HANDBRAKE        = 0x65D24C98
C.INPUT_VEH_AIM              = 0xD7CAFCEF
C.INPUT_VEH_ATTACK           = 0xF4330038
C.INPUT_VEH_ATTACK2          = 0xF1C341BA
C.INPUT_VEH_PASSENGER_AIM    = 0xEE2804D0
C.INPUT_VEH_PASSENGER_ATTACK = 0x27AD4433

-- Decorators
C.DECOR_OWNED_VEH_ID = 0x45EEBD7D

-- Vehicle mod slots
C.SLOT_BOOST = 0xCF237743 -- joaat("boost")

-- Key UI / label hashes
C.LABEL_STORED_VEHICLES = 0x79EE712B -- "На хранении" / "Stored Vehicles"

-- Vehicle discovery setter (misnamed in VISE catalog as _SET_BLOCK_ENTITY_FOR_PLAYER_TARGETING)
C.NATIVE_SET_DISCOVERED = "PLAYER::_SET_BLOCK_ENTITY_FOR_PLAYER_TARGETING"

-- Custom text_set label hash pools (two alternating slots A/B so UI bindings always detect changes)
C.TEXT_HASHES = {
    road_val   = { 0x57530101, 0x57530102 },
    road_delta = { 0x57530103, 0x57530104 },
    off_val    = { 0x57530105, 0x57530106 },
    off_delta  = { 0x57530107, 0x57530108 },
    make_fb    = { 0x57530109, 0x5753010A },
    model_fb   = { 0x5753010B, 0x5753010C },
}

-- 16-byte all-zero handle
C.ZERO_HANDLE_HEX = "00000000000000000000000000000000"

return C
