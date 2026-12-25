-- Pure render-thread HUD & Menu drawer for WAiNK Scanner.
-- STRICT RULE: ZERO game native calls in this module! Only reads immutable snapshots.
--!strict

local I18n = require("ws_i18n")
local StatsMath = require("ws_stats_math")
local ConfigMod = require("ws_config")
local InCar = require("ws_incar")

export type MenuActions = {
    on_config_changed: (cfg: ConfigMod.Config) -> (),
    on_clear_cache: () -> (),
}

export type StatusInfo = {
    core_ready: boolean,
    hooks_count: number,
    hooks_total: number,
    baseline_valid: boolean,
    baseline_road: number,
    baseline_offroad: number,
    baseline_source: string,
    cache_count: number,
    in_vehicle: boolean,
    storage_active: boolean,
}

local M = {}

local STAT_KEYS = { "stat_speed", "stat_accel", "stat_asphalt", "stat_offroad", "stat_strength" }

-- Colors matching Rockstar's controls/user/stat_info_panel palette
local COL_BG = { 0.06, 0.07, 0.09, 0.88 }
local COL_BORDER = { 0.25, 0.28, 0.34, 0.75 }
local COL_TRACK = { 0.22, 0.24, 0.28, 0.90 }
local COL_WHITE = { 0.94, 0.95, 0.97, 0.96 }
local COL_MUTED = { 0.66, 0.70, 0.76, 0.92 }
local COL_POS = { 0.22, 0.84, 0.42, 0.98 } -- COLOR_VALUE_POSITIVE (green)
local COL_NEG = { 0.92, 0.26, 0.26, 0.98 } -- COLOR_VALUE_NEGATIVE (red)
local COL_ACCENT = { 0.95, 0.76, 0.22, 0.95 }

local function draw_bar_row(x: number, y: number, w: number, label: string, d: StatsMath.BarDelta, compare: boolean)
    vise.ui.draw_text(x, y, label, COL_MUTED[1], COL_MUTED[2], COL_MUTED[3], COL_MUTED[4])
    local val_str = string.format("%.1f", d.target)
    local vw = vise.ui.measure_text(val_str)
    vise.ui.draw_text(x + w - vw, y, val_str, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4])

    local by = y + 18
    local bh = 6
    vise.ui.draw_rect(x, by, w, bh, COL_TRACK[1], COL_TRACK[2], COL_TRACK[3], COL_TRACK[4], 2)

    if not compare or d.state == -1 then
        local fw = w * (d.target / 10.0)
        if fw > 0.5 then
            vise.ui.draw_rect(x, by, fw, bh, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4], 2)
        end
    elseif d.state == 0 then
        -- Target > Base: white up to base, GREEN segment from base to target
        local bw = w * (d.base / 10.0)
        local tw = w * (d.target / 10.0)
        if bw > 0.5 then
            vise.ui.draw_rect(x, by, bw, bh, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4], 2)
        end
        if tw - bw > 0.5 then
            vise.ui.draw_rect(x + bw, by, tw - bw, bh, COL_POS[1], COL_POS[2], COL_POS[3], COL_POS[4], 2)
        end
    else
        -- Target < Base: white up to target, RED segment from target to base
        local tw = w * (d.target / 10.0)
        local bw = w * (d.base / 10.0)
        if tw > 0.5 then
            vise.ui.draw_rect(x, by, tw, bh, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4], 2)
        end
        if bw - tw > 0.5 then
            vise.ui.draw_rect(x + tw, by, bw - tw, bh, COL_NEG[1], COL_NEG[2], COL_NEG[3], COL_NEG[4], 2)
        end
    end
end

local function draw_racing_block(
    x: number,
    y: number,
    w: number,
    lang: string,
    road: number,
    offroad: number,
    base_road: number?,
    base_offroad: number?,
    compare: boolean
)
    vise.ui.draw_line(x, y, x + w, y, COL_BORDER[1], COL_BORDER[2], COL_BORDER[3], 0.6, 1)
    vise.ui.draw_text(x, y + 6, I18n.t(lang, "racing_class"), COL_MUTED[1], COL_MUTED[2], COL_MUTED[3], COL_MUTED[4])

    local ry = y + 26
    local half = math.floor(w * 0.5)

    local function draw_metric(mx: number, tag: string, val: number, base_val: number?)
        local txt = string.format("%s %d", tag, val)
        vise.ui.draw_text(mx, ry, txt, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4])
        if compare and base_val ~= nil then
            local rd = StatsMath.compute_racing_delta(val, base_val)
            if rd.comp_type == 1 then
                local tw = vise.ui.measure_text(txt)
                vise.ui.draw_text(mx + tw + 6, ry, "+" .. rd.text, COL_POS[1], COL_POS[2], COL_POS[3], COL_POS[4])
            elseif rd.comp_type == 2 then
                local tw = vise.ui.measure_text(txt)
                vise.ui.draw_text(mx + tw + 6, ry, "-" .. rd.text, COL_NEG[1], COL_NEG[2], COL_NEG[3], COL_NEG[4])
            end
        end
    end

    draw_metric(x, I18n.t(lang, "road_short"), road, base_road)
    draw_metric(x + half, I18n.t(lang, "offroad_short"), offroad, base_offroad)
end

local function draw_stats_card(
    x: number,
    y: number,
    w: number,
    lang: string,
    title: string,
    badge: string,
    has_boost: boolean,
    bars: { number },
    base_bars: { number }?,
    road: number,
    offroad: number,
    base_road: number?,
    base_offroad: number?,
    compare_bars: boolean,
    compare_racing: boolean,
    footer_note: string?
)
    local pad = 14
    local inner_w = w - pad * 2
    local h = 236 + (if footer_note then 20 else 0)

    vise.ui.draw_rect(x, y, w, h, COL_BG[1], COL_BG[2], COL_BG[3], COL_BG[4], 6)
    vise.ui.draw_rect_outline(x, y, w, h, COL_BORDER[1], COL_BORDER[2], COL_BORDER[3], COL_BORDER[4], 6, 1.5)

    -- Header bar
    vise.ui.draw_text(x + pad, y + 10, title, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4])
    local right_tag = badge .. (if has_boost then " | " .. I18n.t(lang, "boost_on") else "")
    local bw = vise.ui.measure_text(right_tag)
    vise.ui.draw_text(x + w - pad - bw, y + 10, right_tag, COL_ACCENT[1], COL_ACCENT[2], COL_ACCENT[3], COL_ACCENT[4])

    vise.ui.draw_line(x + pad, y + 32, x + w - pad, y + 32, COL_BORDER[1], COL_BORDER[2], COL_BORDER[3], 0.65, 1)

    local deltas = StatsMath.compute_bar_deltas(bars, if compare_bars then base_bars else nil)
    local cy = y + 40
    for i = 1, 5 do
        draw_bar_row(x + pad, cy, inner_w, I18n.t(lang, STAT_KEYS[i]), deltas[i], compare_bars and base_bars ~= nil)
        cy += 29
    end

    draw_racing_block(x + pad, cy + 2, inner_w, lang, road, offroad, base_road, base_offroad, compare_racing)

    if footer_note and footer_note ~= "" then
        vise.ui.draw_text(x + pad, y + h - 22, footer_note, COL_MUTED[1], COL_MUTED[2], COL_MUTED[3], 0.80)
    end
end

function M.draw_hud(cfg: ConfigMod.Config, incar_hud: InCar.InCarHudSnapshot)
    if not cfg.enabled or not incar_hud.fallback_active or not vise.ui.available() then
        return
    end
    local vw, vh = vise.ui.viewport_size()
    if vw <= 0 or vh <= 0 then
        return
    end
    local lang = cfg.lang
    local card_w = math.clamp(math.floor(vw * 0.19), 290, 360)

    -- Render opt-in fallback in-vehicle WAiNK reticle & 3-page card (only if enabled & native camera didn't open)
    if incar_hud.fallback_active then
        local cx = vw * 0.5
        local cy = vh * 0.5
        local r = 22
        local col = if incar_hud.scanned then COL_POS elseif incar_hud.has_target then COL_ACCENT else COL_WHITE
        -- Clean WAiNK corner brackets at screen center
        vise.ui.draw_rect_outline(cx - r, cy - r, r * 2, r * 2, col[1], col[2], col[3], 0.85, 4, 2.0)
        vise.ui.draw_line(cx - 6, cy, cx + 6, cy, col[1], col[2], col[3], 0.9, 1.5)
        vise.ui.draw_line(cx, cy - 6, cx, cy + 6, col[1], col[2], col[3], 0.9, 1.5)

        local status_txt = if incar_hud.scanned then I18n.t(lang, "incar_locked")
            elseif incar_hud.has_target and incar_hud.scan_progress > 0.01 then I18n.t(lang, "incar_scanning")
            elseif incar_hud.has_target then I18n.t(lang, "incar_hint")
            else I18n.t(lang, "incar_no_target")
        local sw = vise.ui.measure_text(status_txt)
        vise.ui.draw_rect(cx - sw * 0.5 - 10, cy + r + 10, sw + 20, 24, COL_BG[1], COL_BG[2], COL_BG[3], 0.78, 4)
        vise.ui.draw_text(cx - sw * 0.5, cy + r + 14, status_txt, col[1], col[2], col[3], 0.95)

        if incar_hud.has_target and incar_hud.scan_progress > 0.01 and not incar_hud.scanned then
            local pw = 140
            vise.ui.draw_rect(cx - pw * 0.5, cy + r + 40, pw, 6, COL_TRACK[1], COL_TRACK[2], COL_TRACK[3], 0.9, 2)
            vise.ui.draw_rect(cx - pw * 0.5, cy + r + 40, pw * incar_hud.scan_progress, 6, COL_ACCENT[1], COL_ACCENT[2], COL_ACCENT[3], 0.98, 2)
        end

        if incar_hud.has_target and incar_hud.scanned then
            local px = vw - card_w - 42
            local py = vh - 300
            local page_tag = string.format("%s %d/3", I18n.t(lang, "page_hint"), incar_hud.page)
            if incar_hud.page == 1 then
                local src_key = if incar_hud.source == "LIVE" then "src_live" elseif incar_hud.source == "TUNED" then "src_tuned" else "src_stock"
                draw_stats_card(
                    px, py, card_w, lang,
                    I18n.t(lang, "incar_title"),
                    I18n.t(lang, src_key),
                    incar_hud.has_boost,
                    incar_hud.bars, incar_hud.base_bars,
                    incar_hud.road, incar_hud.offroad,
                    incar_hud.base_road, incar_hud.base_offroad,
                    incar_hud.compare_bars, incar_hud.compare_racing,
                    page_tag
                )
            else
                local sub_title = if incar_hud.page == 2 then I18n.t(lang, "page_security") else I18n.t(lang, "page_details")
                vise.ui.draw_rect(px, py, card_w, 160, COL_BG[1], COL_BG[2], COL_BG[3], COL_BG[4], 6)
                vise.ui.draw_rect_outline(px, py, card_w, 160, COL_BORDER[1], COL_BORDER[2], COL_BORDER[3], COL_BORDER[4], 6, 1.5)
                vise.ui.draw_text(px + 14, py + 12, sub_title, COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], COL_WHITE[4])
                vise.ui.draw_line(px + 14, py + 34, px + card_w - 14, py + 34, COL_BORDER[1], COL_BORDER[2], COL_BORDER[3], 0.65, 1)
                vise.ui.draw_text(px + 14, py + 48, string.format("%s: %.0f km/h", I18n.t(lang, "val_speed_cur"), incar_hud.target_speed_kmh), COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], 0.95)
                vise.ui.draw_text(px + 14, py + 74, string.format("%s: %.1f m", I18n.t(lang, "val_dist"), incar_hud.target_dist_m), COL_WHITE[1], COL_WHITE[2], COL_WHITE[3], 0.95)
                vise.ui.draw_text(px + 14, py + 100, string.format("ID: %s", string.sub(incar_hud.model_hex, 1, 10)), COL_MUTED[1], COL_MUTED[2], COL_MUTED[3], 0.90)
                vise.ui.draw_text(px + 14, py + 132, page_tag, COL_ACCENT[1], COL_ACCENT[2], COL_ACCENT[3], 0.95)
            end
        end
        return
    end
end

function M.draw_menu(cfg: ConfigMod.Config, status: StatusInfo, actions: MenuActions)
    if not vise.ui.available() then
        return
    end
    local lang = cfg.lang
    vise.ui.window(I18n.t(lang, "title"), function()
        local changed = false

        local en, c1 = vise.ui.checkbox(I18n.t(lang, "menu_enabled"), cfg.enabled)
        if c1 then cfg.enabled = en; changed = true end

        vise.ui.separator()

        local un, c2 = vise.ui.checkbox(I18n.t(lang, "menu_unlock"), cfg.unlock_waink_stats)
        if c2 then cfg.unlock_waink_stats = un; changed = true end

        local ic, c3 = vise.ui.checkbox(I18n.t(lang, "menu_incar"), cfg.allow_in_vehicle)
        if c3 then cfg.allow_in_vehicle = ic; changed = true end

        local fb, c3b = vise.ui.checkbox(I18n.t(lang, "menu_incar_fallback"), cfg.use_incar_fallback)
        if c3b then cfg.use_incar_fallback = fb; changed = true end

        local cr, c4 = vise.ui.checkbox(I18n.t(lang, "menu_cmp_rc"), cfg.compare_racing_class)
        if c4 then cfg.compare_racing_class = cr; changed = true end

        local cb, c5 = vise.ui.checkbox(I18n.t(lang, "menu_cmp_bars"), cfg.compare_stat_bars)
        if c5 then cfg.compare_stat_bars = cb; changed = true end

        local st, c6 = vise.ui.checkbox(I18n.t(lang, "menu_storage"), cfg.storage_tab_switch)
        if c6 then cfg.storage_tab_switch = st; changed = true end

        local hm, c7 = vise.ui.checkbox(I18n.t(lang, "menu_hud_meters"), cfg.show_idle_vehicle_meters)
        if c7 then cfg.show_idle_vehicle_meters = hm; changed = true end

        local rng, c8 = vise.ui.slider_int(I18n.t(lang, "menu_range"), cfg.scan_range_m, 25, 150)
        if c8 then cfg.scan_range_m = rng; changed = true end

        local trig_key = if cfg.incar_trigger == "hold_up"
            then "menu_incar_trig_hold"
            elseif cfg.incar_trigger == "phone_only" then "menu_incar_trig_phone"
            else "menu_incar_trig_combo"
        if vise.ui.button(I18n.t(lang, trig_key)) then
            cfg.incar_trigger = if cfg.incar_trigger == "combo"
                then "hold_up"
                elseif cfg.incar_trigger == "hold_up" then "phone_only"
                else "combo"
            changed = true
        end

        vise.ui.separator()

        if vise.ui.button(I18n.t(lang, "menu_lang_btn")) then
            cfg.lang = if cfg.lang == "ru" then "en" else "ru"
            changed = true
        end
        vise.ui.same_line()
        if vise.ui.button(I18n.t(lang, "menu_reset_cache")) then
            actions.on_clear_cache()
        end

        local dbg, c9 = vise.ui.checkbox(I18n.t(lang, "menu_debug"), cfg.debug_log)
        if c9 then cfg.debug_log = dbg; changed = true end

        vise.ui.separator()
        vise.ui.text(string.format("%s: %s | %s: %d/%d",
            I18n.t(lang, "menu_status_core"),
            if status.core_ready then "OK" else "...",
            I18n.t(lang, "menu_status_hooks"),
            status.hooks_count,
            status.hooks_total))

        if status.baseline_valid then
            vise.ui.text(string.format("%s: %s %d / %s %d (%s)",
                I18n.t(lang, "menu_status_base"),
                I18n.t(lang, "road_short"), status.baseline_road,
                I18n.t(lang, "offroad_short"), status.baseline_offroad,
                status.baseline_source))
        else
            vise.ui.text(string.format("%s: %s", I18n.t(lang, "menu_status_base"), I18n.t(lang, "menu_status_none")))
        end
        vise.ui.text(string.format("%s: %d", I18n.t(lang, "menu_status_cache"), status.cache_count))

        if changed then
            actions.on_config_changed(cfg)
        end
    end, { w = 470, auto_resize = true })
end

return M
