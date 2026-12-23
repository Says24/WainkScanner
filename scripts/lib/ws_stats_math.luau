-- Pure math helpers for WAiNK Scanner (zero native calls; safe on render thread & tests).
--!strict

export type BarDelta = {
    base: number,
    target: number,
    delta: number,
    state: number, -- 0 = positive (green), 1 = negative (red), -1 = neutral
}

export type RacingDelta = {
    comp_type: number, -- 0 = hidden/equal, 1 = positive (green up), 2 = negative (red down)
    delta: number,
    abs_delta: number,
    text: string,
}

local M = {}

function M.clamp(v: number, lo: number, hi: number): number
    if v ~= v or v < lo then
        return lo
    end
    if v > hi then
        return hi
    end
    return v
end

-- Matches Rockstar shared L247432 quantization (integer 0..100 / 10.0).
function M.quantize_bar(v: number): number
    local c = M.clamp(v, 0.0, 10.0)
    return math.floor(c * 10.0 + 0.5) / 10.0
end

function M.compute_bar_delta(target: number, base: number?): BarDelta
    local t10 = math.floor(M.clamp(target, 0.0, 10.0) * 10.0 + 0.5)
    local b10 = if base ~= nil then math.floor(M.clamp(base, 0.0, 10.0) * 10.0 + 0.5) else t10
    local d10 = t10 - b10
    local state = -1
    if d10 > 0 then
        state = 0
    elseif d10 < 0 then
        state = 1
    end
    return {
        base = b10 / 10.0,
        target = t10 / 10.0,
        delta = d10 / 10.0,
        state = state,
    }
end

function M.compute_bar_deltas(target_bars: { number }, base_bars: { number }?): { BarDelta }
    local out: { BarDelta } = {}
    for i = 1, 5 do
        local tv = target_bars[i] or 0.0
        local bv = if base_bars ~= nil then base_bars[i] else nil
        out[i] = M.compute_bar_delta(tv, bv)
    end
    return out
end

-- Matches shared::func_041716 (L11592-11619).
function M.compute_racing_delta(target_score: number, base_score: number?): RacingDelta
    local t = math.max(0, math.floor(target_score + 0.5))
    local b = if base_score ~= nil then math.max(0, math.floor(base_score + 0.5)) else 0
    if b <= 0 or t <= 0 or t == b then
        return { comp_type = 0, delta = 0, abs_delta = 0, text = "" }
    end
    local d = t - b
    if d > 0 then
        return { comp_type = 1, delta = d, abs_delta = d, text = tostring(d) }
    end
    local ad = -d
    return { comp_type = 2, delta = d, abs_delta = ad, text = tostring(ad) }
end

-- Converts GTA VI camera Euler rotation (ALREADY IN RADIANS!) to a unit forward vector.
-- Never apply math.rad() to GET_GAMEPLAY_CAM_ROT / GET_FINAL_RENDERED_CAM_ROT in GTA VI 1.0.2.1!
function M.cam_rot_to_dir(pitch_rad: number, yaw_rad: number): (number, number, number)
    local cp = math.cos(pitch_rad)
    local dx = -math.sin(yaw_rad) * cp
    local dy = math.cos(yaw_rad) * cp
    local dz = math.sin(pitch_rad)
    local len = math.sqrt(dx * dx + dy * dy + dz * dz)
    if len < 1e-6 then
        return 0.0, 1.0, 0.0
    end
    return dx / len, dy / len, dz / len
end

-- Encodes a 16-byte binary ViseHandle into 32 uppercase hex characters.
function M.handle_to_hex(handle: any): string
    if type(handle) ~= "string" or #handle ~= 16 then
        return "00000000000000000000000000000000"
    end
    local parts = table.create(16)
    for i = 1, 16 do
        parts[i] = string.format("%02X", string.byte(handle, i))
    end
    return table.concat(parts)
end

-- Decodes a 32-char hex string back into a 16-byte binary ViseHandle, or nil if invalid/zero.
function M.hex_to_handle(hex: any): string?
    if type(hex) ~= "string" or #hex ~= 32 then
        return nil
    end
    local bytes = table.create(16)
    local any_nz = false
    for i = 1, 16 do
        local sub = string.sub(hex, i * 2 - 1, i * 2)
        local b = tonumber(sub, 16)
        if not b then
            return nil
        end
        if b ~= 0 then
            any_nz = true
        end
        bytes[i] = string.char(b)
    end
    if not any_nz then
        return nil
    end
    return table.concat(bytes)
end

function M.normalize_model_hex(raw: any): string?
    if type(raw) == "number" and raw > 0 and raw == raw then
        return string.format("%016X", math.floor(raw))
    end
    if type(raw) ~= "string" then
        return nil
    end
    local s = string.upper(raw)
    if string.sub(s, 1, 2) == "0X" then
        s = string.sub(s, 3)
    end
    if #s == 16 and string.match(s, "^[0-9A-F]+$") and s ~= "0000000000000000" then
        return s
    end
    return nil
end

function M.model_hex_with_prefix(hex16: string?): string
    if not hex16 or #hex16 ~= 16 then
        return "0x0000000000000000"
    end
    return "0x" .. hex16
end

function M.distance3(x1: number, y1: number, z1: number, x2: number, y2: number, z2: number): number
    local dx = x2 - x1
    local dy = y2 - y1
    local dz = z2 - z1
    return math.sqrt(dx * dx + dy * dy + dz * dz)
end

return M
