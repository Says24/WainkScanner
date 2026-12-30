--!strict
-- The game owns the menu, navigation and picker. Resolve only the focused instance.
local Cache = require("ws_fleet_cache")
local StatsMath = require("ws_stats_math")
local M = {}

function M.on_focus(p: any)
    if type(p) ~= "table" or type(p.id) ~= "number" or p.id <= 0
        or type(p.revision) ~= "number" or p.revision <= 0 then return end
    local model = StatsMath.normalize_model_hex(p.modelHex)
    if not model then return end
    local rec = Cache.resolve_owned(model, p.id)
    pcall(vise.events.emit, "ws:scooter:apply", {
        modelHex = model,
        id = p.id,
        revision = p.revision,
        bars = if rec then rec.bars else nil,
        road = if rec then rec.road else nil,
        offroad = if rec then rec.offroad else nil,
        storageCap = Cache.get_storage_cap(model),
        typeHash = Cache.get_type_tag(model),
    })
end

return M
