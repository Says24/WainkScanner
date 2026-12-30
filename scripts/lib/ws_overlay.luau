-- VISE settings menu for WAiNK Scanner.
-- STRICT RULE: ZERO game native calls in this module! Only reads immutable snapshots.
--!strict

local Constants = require("ws_constants")
local I18n = require("ws_i18n")
local ConfigMod = require("ws_config")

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

        vise.ui.text(I18n.t(lang, "menu_weapons"))
        local wheel, wheel_changed = vise.ui.checkbox(I18n.t(lang, "menu_weapon_wheel"), cfg.weapon_wheel)
        if wheel_changed then cfg.weapon_wheel = wheel; changed = true end
        local catalog, cc = vise.ui.checkbox(I18n.t(lang, "menu_weapon_catalog"), cfg.weapon_catalog)
        if cc then cfg.weapon_catalog = catalog; changed = true end
        local header, ch = vise.ui.checkbox(I18n.t(lang, "menu_weapon_header"), cfg.weapon_header)
        if ch then cfg.weapon_header = header; changed = true end
        local mag, cm = vise.ui.checkbox(I18n.t(lang, "menu_weapon_mag"), cfg.weapon_mag)
        if cm then cfg.weapon_mag = mag; changed = true end
        vise.ui.separator()

        if vise.ui.button(I18n.t(lang, "menu_lang_btn")) then
            cfg.lang = if cfg.lang == "ru" then "en" else "ru"
            changed = true
        end
        vise.ui.same_line()
        if vise.ui.button(I18n.t(lang, "menu_reset_cache")) then
            actions.on_clear_cache()
        end

        if not Constants.DEVELOPMENT then
            if changed then actions.on_config_changed(cfg) end
            return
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
