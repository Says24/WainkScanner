#include <vise.hpp>
#include "ws_hooks_hud.hpp"
#include "ws_hotel_delivery.hpp"
#include "ws_hooks_lists.hpp"
#include "ws_hooks_panel.hpp"
#include "ws_bag_panel.hpp"
#include "ws_hooks_scooter.hpp"
#include "ws_hooks_waink.hpp"
#include "ws_rvas.hpp"
#include "ws_state.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

vise::Host g_host{nullptr};
vise_handle_t g_tick{};
vise_handle_t g_sub_ping{};
vise_handle_t g_sub_cfg{};
vise_handle_t g_sub_base{};
vise_handle_t g_sub_target{};
vise_handle_t g_sub_apply{};
vise_handle_t g_sub_restore{};
vise_handle_t g_sub_db{};
vise_handle_t g_sub_probe{};
vise_handle_t g_sub_scooter{};
vise_handle_t g_sub_intent{};
vise_handle_t g_sub_cam_sync{};
vise_handle_t g_sub_shop_cur{};

std::atomic<bool> g_first_tick_done{false};
std::atomic<bool> g_resend_ready{false};

bool g_has_events = false;
bool g_has_hooks = false;
bool g_has_natives = false;
unsigned g_mask_waink = 0;
unsigned g_mask_panel = 0;
unsigned g_mask_lists = 0;
unsigned g_mask_hud = 0;
unsigned g_mask_scooter = 0;
unsigned g_mask_hotel = 0;
ws::PanelApplyCmd g_last_storage_cmd{};

unsigned popcount32(unsigned v) {
    unsigned n = 0;
    while (v) { n += (v & 1u); v >>= 1u; }
    return n;
}

void emit_core_ready() {
    if (!g_has_events || !g_host || !g_host.get()->emit_event) return;
    char json[256]{};
    const unsigned total = popcount32(g_mask_waink) + popcount32(g_mask_panel) +
                           popcount32(g_mask_lists) + popcount32(g_mask_hud) +
                           popcount32(g_mask_scooter) + popcount32(g_mask_hotel) +
                           unsigned(vise_handle_valid(ws::bag_layout::handle));
    std::snprintf(
        json, sizeof(json),
        R"({"version":"%s","hooks":%u,"hooksTotal":36,"wainkMask":%u,"panelMask":%u,"listsMask":%u,"hudMask":%u,"scooterMask":%u,"hotelMask":%u,"natives":%s})",
        WS_VERSION, total, g_mask_waink, g_mask_panel, g_mask_lists, g_mask_hud, g_mask_scooter, g_mask_hotel,
        g_has_natives ? "true" : "false");
    g_host.get()->emit_event(
        g_host.get()->ctx,
        {"ws:core:ready", 13},
        {json, std::strlen(json)},
        VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF);
}

void VISE_CALL on_ping_event(void*, vise_str_view_t, vise_str_view_t) {
    if (g_first_tick_done.load(std::memory_order_acquire))
        g_resend_ready.store(true, std::memory_order_release);
}

void VISE_CALL on_config_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    bool metersChanged = false;
    AcquireSRWLockExclusive(&ws::g_state.lock);
    auto& c = ws::g_state.cfg;
    c.enabled = ws::jsonBool(sv, "enabled", ws::jsonBool(sv, "weaponProbe", true));
    ws::weapons::configured.store(c.enabled);
    ws::weapons::compareWheel.store(ws::jsonBool(sv, "weaponWheel", false));
    ws::weapons::compareCatalog.store(ws::jsonBool(sv, "weaponCatalog", false));
    ws::weapons::showHeader.store(ws::jsonBool(sv, "weaponHeader", false));
    ws::weapons::compareMag.store(ws::jsonBool(sv, "weaponMag", false));
    c.unlockWainkStats       = ws::jsonBool(sv, "unlockWainkStats", c.unlockWainkStats);
    c.allowInVehicle         = ws::jsonBool(sv, "allowInVehicle", c.allowInVehicle);
    c.compareRacingClass     = ws::jsonBool(sv, "compareRacingClass", c.compareRacingClass);
    c.compareStatBars        = ws::jsonBool(sv, "compareStatBars", c.compareStatBars);
    c.hotelEnabled           = c.enabled && ws::jsonBool(sv, "hotelEnabled", true);
    c.storageTabSwitch       = ws::jsonBool(sv, "storageTabSwitch", c.storageTabSwitch);
    const bool nextMeters    = ws::jsonBool(sv, "showIdleVehicleMeters", c.showIdleVehicleMeters);
    metersChanged            = (nextMeters != c.showIdleVehicleMeters);
    c.showIdleVehicleMeters  = nextMeters;
    c.debugLog               = ws::kDeveloperBuild && ws::jsonBool(sv, "debugLog", c.debugLog);
    ws::g_state.showIdleVehicleMeters.store(c.showIdleVehicleMeters, std::memory_order_relaxed);
    ws::g_state.debugLogEnabled.store(c.debugLog, std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&ws::g_state.lock);
    ws::hooks_scooter::g_panelDirty.store(true, std::memory_order_release);
    if (metersChanged) {
        ws::g_state.hudMetersRefreshGen.fetch_add(1u, std::memory_order_relaxed);
    }
}

void VISE_CALL on_baseline_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::BaselineState next{};
    next.valid = ws::jsonBool(sv, "valid", false);

    std::string_view pedHex, curHex, baseHex;
    if (ws::jsonFindValue(sv, "ped", pedHex)) ws::parseHexBytes16(pedHex, next.playerPed);
    if (ws::jsonFindValue(sv, "curVeh", curHex)) ws::parseHexBytes16(curHex, next.currentVeh);
    if (ws::jsonFindValue(sv, "baseVeh", baseHex)) ws::parseHexBytes16(baseHex, next.baselineVeh);

    next.baselineModel = ws::jsonHex64(sv, "modelHex", 0);
    ws::jsonFloatArray5(sv, "bars", next.bars);
    next.road = ws::jsonInt(sv, "road", 0);
    next.offroad = ws::jsonInt(sv, "offroad", 0);

    AcquireSRWLockExclusive(&ws::g_state.lock);
    const bool wasInVeh = !ws::handleZero(ws::g_state.base.currentVeh);
    const bool nowInVeh = !ws::handleZero(next.currentVeh);
    ws::g_state.base = next;
    ReleaseSRWLockExclusive(&ws::g_state.lock);

    if (!wasInVeh && nowInVeh) {
        if (ws::g_state.cameraAppOpen.exchange(false, std::memory_order_relaxed)) {
            ws::g_state.pushEvent("ws:ui:screen", R"({"screen":"camera","open":false,"ptr":"0x0"})");
        }
    }

    // Automatically harvest the genuine vehicle class tag (SUV / Pickup / Muscle / Lowrider / etc.)
    // from the player's live active/baseline vehicle entity and persist it to FleetCache!
    if (next.baselineModel != 0 && ws::hooks_panel::lookupTypeTag(next.baselineModel) == 0) {
        const ws::HandleBytes& hVeh = !ws::handleZero(next.currentVeh) ? next.currentVeh : next.baselineVeh;
        if (!ws::handleZero(hVeh)) {
            const std::uint32_t tHash = ws::hooks_panel::queryEntityTypeTag(hVeh);
            if (tHash != 0) {
                ws::hooks_panel::cacheTypeTag(next.baselineModel, tHash);
                char ev[128]{};
                std::snprintf(ev, sizeof(ev), R"({"src":"live","typeHash":%u,"modelHex":"%016llX"})",
                              tHash, static_cast<unsigned long long>(next.baselineModel));
                ws::g_state.pushEvent("ws:panel:type_tag", ev);
            }
        }
    }
}

void VISE_CALL on_incar_target_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::HandleBytes h{};
    std::string_view hex;
    const bool ok = ws::jsonFindValue(sv, "handle", hex) && ws::parseHexBytes16(hex, h) && !ws::handleZero(h);
    AcquireSRWLockExclusive(&ws::g_state.lock);
    if (ok) {
        ws::g_state.incarTarget.target = h;
        ws::g_state.incarTarget.expiresTick = GetTickCount64() + 300ULL;
    } else {
        ws::g_state.incarTarget = {};
    }
    ReleaseSRWLockExclusive(&ws::g_state.lock);
}

void VISE_CALL on_panel_apply_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::PanelApplyCmd cmd{};
    cmd.pending = true;
    cmd.restore = false;
    ws::jsonFloatArray5(sv, "bars", cmd.bars);
    cmd.hasBase       = ws::jsonFloatArray5(sv, "baseBars", cmd.baseBars);
    cmd.compareBars   = ws::jsonBool(sv, "compareBars", true);
    cmd.compareRacing = ws::jsonBool(sv, "compareRacing", true);
    cmd.hasBoost      = ws::jsonBool(sv, "hasBoost", false);
    cmd.roadComp      = ws::jsonU32(sv, "roadComp", 0);
    cmd.offComp       = ws::jsonU32(sv, "offComp", 0);
    cmd.road          = ws::jsonInt(sv, "road", 0);
    cmd.offroad       = ws::jsonInt(sv, "offroad", 0);
    cmd.roadAbsDelta  = ws::jsonInt(sv, "roadAbsDelta", 0);
    cmd.offAbsDelta   = ws::jsonInt(sv, "offAbsDelta", 0);
    cmd.year          = ws::jsonInt(sv, "year", 0);
    cmd.storageCap    = ws::jsonInt(sv, "storageCap", 0);
    cmd.itemHash      = ws::jsonU32(sv, "itemHash", 0);
    cmd.makeHash      = ws::jsonU32(sv, "makeHash", 0);
    cmd.modelHash     = ws::jsonU32(sv, "modelHash", 0);
    cmd.makeLoc       = ws::jsonHex64(sv, "makeLoc", 0);
    cmd.modelLoc      = ws::jsonHex64(sv, "modelLoc", 0);
    cmd.roadValLoc    = ws::jsonHex64(sv, "roadValLoc", 0);
    cmd.roadDeltaLoc  = ws::jsonHex64(sv, "roadDeltaLoc", 0);
    cmd.offValLoc     = ws::jsonHex64(sv, "offValLoc", 0);
    cmd.offDeltaLoc   = ws::jsonHex64(sv, "offDeltaLoc", 0);
    cmd.modelHash64   = ws::jsonHex64(sv, "modelHex", 0);

    ws::g_state.inStorageTab.store(true, std::memory_order_relaxed);
    AcquireSRWLockExclusive(&ws::g_state.lock);
    ws::g_state.panelCmd = cmd;
    ReleaseSRWLockExclusive(&ws::g_state.lock);
}

void VISE_CALL on_panel_restore_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::PanelApplyCmd cmd{};
    cmd.pending     = true;
    cmd.restore     = true;
    cmd.road        = ws::jsonInt(sv, "road", 0);
    cmd.offroad     = ws::jsonInt(sv, "offroad", 0);
    cmd.year        = ws::jsonInt(sv, "year", 0);
    cmd.storageCap  = ws::jsonInt(sv, "storageCap", 0);
    cmd.itemHash    = ws::jsonU32(sv, "itemHash", 0);
    cmd.makeHash    = ws::jsonU32(sv, "makeHash", 0);
    cmd.modelHash   = ws::jsonU32(sv, "modelHash", 0);
    cmd.makeLoc     = ws::jsonHex64(sv, "makeLoc", 0);
    cmd.modelLoc    = ws::jsonHex64(sv, "modelLoc", 0);
    cmd.modelHash64 = ws::jsonHex64(sv, "modelHex", 0);

    ws::g_state.inStorageTab.store(false, std::memory_order_relaxed);
    ws::g_state.shopReapplyTicks.store(0, std::memory_order_relaxed);
    AcquireSRWLockExclusive(&ws::g_state.lock);
    ws::g_state.panelCmd = cmd;
    ReleaseSRWLockExclusive(&ws::g_state.lock);
}

void VISE_CALL on_db_query_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    const std::uint64_t model = ws::jsonHex64(sv, "modelHex", 0);
    if (model == 0) return;
    AcquireSRWLockExclusive(&ws::g_state.lock);
    ws::g_state.dbCmd.pending = true;
    ws::g_state.dbCmd.modelHash64 = model;
    ReleaseSRWLockExclusive(&ws::g_state.lock);
}

void VISE_CALL on_scooter_apply_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::hooks_scooter::onApplyFromLuau(sv);
}

void VISE_CALL on_incar_probe_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    ws::InCarProbeCmd cmd{};
    cmd.pending = true;
    cmd.ox   = ws::jsonFloat(sv, "ox", 0.0f);
    cmd.oy   = ws::jsonFloat(sv, "oy", 0.0f);
    cmd.oz   = ws::jsonFloat(sv, "oz", 0.0f);
    cmd.dx   = ws::jsonFloat(sv, "dx", 0.0f);
    cmd.dy   = ws::jsonFloat(sv, "dy", 1.0f);
    cmd.dz   = ws::jsonFloat(sv, "dz", 0.0f);
    cmd.dist = ws::jsonFloat(sv, "dist", 60.0f);
    AcquireSRWLockExclusive(&ws::g_state.lock);
    ws::g_state.probeCmd = cmd;
    ReleaseSRWLockExclusive(&ws::g_state.lock);
}

void VISE_CALL on_incar_intent_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    const bool active = ws::jsonBool(sv, "active", false);
    ws::g_state.incarScanIntent.store(active, std::memory_order_relaxed);
}

void VISE_CALL on_cam_sync_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    const bool open = ws::jsonBool(sv, "open", false);
    ws::g_state.cameraAppOpen.store(open, std::memory_order_relaxed);
    if (!open) {
        ws::g_state.incarScanIntent.store(false, std::memory_order_relaxed);
    }
}

void VISE_CALL on_shop_cur_item_event(void*, vise_str_view_t, vise_str_view_t payload) {
    const std::string_view sv(payload.data ? payload.data : "", payload.len);
    const std::uint32_t item = ws::jsonU32(sv, "itemHash", 0);
    if (item != 0) {
        ws::g_state.shopCurVehItem.store(item, std::memory_order_relaxed);
    }
}

void VISE_CALL on_tick(void*, double /*dt_seconds*/) {
    if (!g_first_tick_done.exchange(true, std::memory_order_acq_rel)) {
        char cap_buf[160]{};
        std::snprintf(
            cap_buf, sizeof(cap_buf),
            "[WAiNK Scanner] first tick (events=%d hooks=%d natives=%d)",
            g_has_events ? 1 : 0, g_has_hooks ? 1 : 0, g_has_natives ? 1 : 0);
        g_host.log(VISE_LOG_INFO, cap_buf);

        if (g_host.get()->target_image) {
            vise_target_image_info_v1 img{};
            img.size = sizeof(img);
            if (g_host.get()->target_image(g_host.get()->ctx, &img) == VISE_OK && img.base_address != 0) {
                const bool is_1021 = img.build.data && std::string_view(img.build.data, img.build.len) == "1.0.2.1";
                if (ws::kDeveloperBuild) {
                char img_buf[192]{};
                    std::snprintf(
                        img_buf, sizeof(img_buf),
                        "[WAiNK Scanner] target build=%.*s base=0x%llX size=0x%llX",
                        static_cast<int>(img.build.len), img.build.data ? img.build.data : "",
                        static_cast<unsigned long long>(img.base_address),
                        static_cast<unsigned long long>(img.image_size));
                    g_host.log(VISE_LOG_INFO, img_buf);
            }

                ws::hotel::supported = is_1021;
                if (is_1021 && g_has_hooks) {
                    ws::bag_layout::start(g_host.get());
                    g_mask_waink   = ws::hooks_waink::start(g_host.get());
                    g_mask_panel   = ws::hooks_panel::start(g_host.get(), img.base_address);
                    g_mask_lists   = ws::hooks_lists::start(g_host.get(), img.base_address);
                    g_mask_hud     = ws::hooks_hud::start(g_host.get());
                    g_mask_scooter = ws::hooks_scooter::start(g_host.get(), img.base_address);
                    g_mask_hotel = ws::hotel::delivery::start(g_host.get());
                    ws::weapons::start(g_has_natives, (g_mask_lists & 32u) != 0, (g_mask_lists & 64u) != 0);
                    ws::weapons::ui = {ws::hooks_panel::createNativeLabelLocText, ws::hooks_panel::notifyFieldDirect,
                        ws::hooks_panel::createNativeIntLocTextWithLabel};
                    char hbuf[224]{};
                    std::snprintf(
                        hbuf, sizeof(hbuf),
                        "[WAiNK Scanner] hooks active: waink=%u/6 panel=%u/2 lists=%u/8 hud=%u/4 scooter=%u/5 hotel=%u/10 (mask=0x%X)",
                        popcount32(g_mask_waink), popcount32(g_mask_panel),
                        popcount32(g_mask_lists), popcount32(g_mask_hud), popcount32(g_mask_scooter), popcount32(g_mask_hotel), g_mask_hotel);
                    g_host.log(VISE_LOG_INFO, hbuf);
                    const bool prices = ws::bags::prices::init(img.base_address, img.image_size);
                    if (ws::kDeveloperBuild) {
                        std::snprintf(hbuf, sizeof(hbuf), "[WS-BAGS] inventory %s prices=%d event=%u map=%u hotel=%d natives=%d", WS_VERSION, int(prices),
                            g_mask_hotel & 1u, g_mask_panel & 1u, int(ws::hotel::picker::available), int(g_has_natives));
                        g_host.log(VISE_LOG_INFO, hbuf);
                    }
                }
            }
        }
        g_resend_ready.store(false, std::memory_order_release);
        emit_core_ready();
    } else if (g_resend_ready.exchange(false, std::memory_order_acq_rel)) {
        emit_core_ready();
    }

    // Execute queued native panel apply/restore safely on the script tick thread
    ws::PanelApplyCmd panelCmd{};
    AcquireSRWLockExclusive(&ws::g_state.lock);
    if (ws::g_state.panelCmd.pending) {
        panelCmd = ws::g_state.panelCmd;
        ws::g_state.panelCmd.pending = false;
    }
    ReleaseSRWLockExclusive(&ws::g_state.lock);

    if (panelCmd.pending && g_has_natives) {
        if (panelCmd.restore) {
            g_last_storage_cmd = {};
            ws::hooks_panel::restoreShopPanel(g_host.get(), panelCmd);
        } else if (ws::g_state.getConfig().storageTabSwitch) {
            g_last_storage_cmd = panelCmd;
            const bool ok = ws::hooks_panel::applyStoragePanel(g_host.get(), panelCmd);
            char ack[64]{};
            std::snprintf(ack, sizeof(ack), R"({"applied":%s})", ok ? "true" : "false");
            ws::g_state.pushEvent("ws:panel:apply_ack", ack);
        }
    } else if (g_has_natives && ws::g_state.getConfig().storageTabSwitch && ws::g_state.shopMenuOpen.load(std::memory_order_relaxed) &&
               ws::g_state.inStorageTab.load(std::memory_order_relaxed) &&
               g_last_storage_cmd.modelHash64 != 0) {
        const int rem = ws::g_state.shopReapplyTicks.load(std::memory_order_relaxed);
        if (rem > 0) {
            ws::g_state.shopReapplyTicks.store(rem - 1, std::memory_order_relaxed);
            ws::hooks_panel::applyStoragePanel(g_host.get(), g_last_storage_cmd);
        }
    }

    if (g_has_natives) {
        ws::weapons::tick(g_host.get(), ws::hooks_panel::writeBarComparison);
        ws::hooks_panel::flushPendingOffroad();
        ws::hooks_waink::processInCarProbe(g_host);
        ws::hooks_lists::processDbQuery(g_host.get());
        ws::hotel::tick(g_host.get());
        if (const auto order = ws::hotel::picker::tick(g_host.get(), ws::hooks_panel::createNativeLabelLocText))
            ws::hotel::delivery::order = order;
        ws::hotel::delivery::tick(g_host.get());
        ws::bag_panel::tick(g_host.get(), g_last_storage_cmd);
        ws::hooks_scooter::processScooterPanel(g_host.get());
    }
    ws::hooks_lists::flushShopFocusTimeout();
    if (g_has_events) {
        ws::g_state.flushEvents(g_host.get());
    }
}

void unsub(const vise_host_api_v1* host, vise_handle_t& h) {
    if (vise_handle_valid(h) && host && host->unsubscribe_event) {
        host->unsubscribe_event(host->ctx, h);
        h = {};
    }
}

void sub(const vise_host_api_v1* host, const char* topic, vise_event_fn fn, vise_handle_t& out) {
    if (!host || !host->subscribe_event) return;
    if (host->subscribe_event(host->ctx, {topic, std::strlen(topic)}, fn, nullptr, &out) != VISE_OK) {
        out = {};
    }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    const vise::Host api(host);
    if (const auto st = api.check(); st != VISE_OK)
        return st;
    if (g_host)
        return VISE_ERR_ALREADY_REGISTERED;
    if (!api.has_capability("script_tick") || !host->unregister_tick)
        return VISE_ERR_NOT_SUPPORTED;

    const auto meta = vise::fill_info(info, "WAiNK Scanner", WS_VERSION, "WAiNK Scanner");
    if (meta != VISE_OK)
        return meta;

    ws::g_state.reset();
    ws::g_state.hostApi.store(host, std::memory_order_release);
    g_has_events  = api.has_capability("events") && host->subscribe_event && host->unsubscribe_event && host->emit_event;
    g_has_hooks   = api.has_capability("hooks") && host->register_hook && host->unregister_hook;
    g_has_natives = api.has_capability("natives") && host->invoke_native != nullptr;

    if (g_has_events) {
        sub(host, "ws:core:ping",         on_ping_event,         g_sub_ping);
        sub(host, "ws:core:config",       on_config_event,       g_sub_cfg);
        sub(host, "ws:core:baseline",     on_baseline_event,     g_sub_base);
        if (ws::kDeveloperBuild) sub(host, "ws:core:incar_target", on_incar_target_event, g_sub_target);
        sub(host, "ws:panel:apply",       on_panel_apply_event,  g_sub_apply);
        sub(host, "ws:panel:restore",     on_panel_restore_event,g_sub_restore);
        sub(host, "ws:db:query",          on_db_query_event,     g_sub_db);
        sub(host, "ws:incar:probe",       on_incar_probe_event,  g_sub_probe);
        sub(host, "ws:incar:intent",      on_incar_intent_event, g_sub_intent);
        sub(host, "ws:incar:cam_sync",    on_cam_sync_event,     g_sub_cam_sync);
        sub(host, "ws:shop:cur_item",     on_shop_cur_item_event, g_sub_shop_cur);
        sub(host, "ws:scooter:apply",     on_scooter_apply_event, g_sub_scooter);
    }

    const auto tick_st = api.register_tick(on_tick, nullptr, &g_tick);
    if (tick_st != VISE_OK) {
        unsub(host, g_sub_scooter);
        unsub(host, g_sub_shop_cur);
        unsub(host, g_sub_cam_sync);
        unsub(host, g_sub_intent);
        unsub(host, g_sub_probe);
        unsub(host, g_sub_db);
        unsub(host, g_sub_restore);
        unsub(host, g_sub_apply);
        unsub(host, g_sub_target);
        unsub(host, g_sub_base);
        unsub(host, g_sub_cfg);
        unsub(host, g_sub_ping);
        return tick_st;
    }

    g_host = api;
    if (g_has_hooks) ws::bag_layout::start(host);
    g_first_tick_done.store(false, std::memory_order_relaxed);
    g_resend_ready.store(false, std::memory_order_relaxed);
    g_mask_waink = g_mask_panel = g_mask_lists = g_mask_hud = g_mask_scooter = g_mask_hotel = 0;
    g_host.log(VISE_LOG_INFO, "[WAiNK Scanner] ready");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (!g_host || g_host.get() != host)
        return;

    ws::bag_layout::stop(host);
    ws::hooks_scooter::stop(host);
    ws::bag_panel::stop(host);
    ws::hotel::delivery::stop(host);
    ws::hotel::reset();
    g_mask_hotel = 0;
    ws::hooks_hud::stop(host);
    ws::hooks_lists::stop(host);
    ws::hooks_panel::stop(host);
    ws::bags::reset();
    ws::hooks_waink::stop(host);
    ws::weapons::stop();

    unsub(host, g_sub_scooter);
    unsub(host, g_sub_shop_cur);
    unsub(host, g_sub_cam_sync);
    unsub(host, g_sub_intent);
    unsub(host, g_sub_probe);
    unsub(host, g_sub_db);
    unsub(host, g_sub_restore);
    unsub(host, g_sub_apply);
    unsub(host, g_sub_target);
    unsub(host, g_sub_base);
    unsub(host, g_sub_cfg);
    unsub(host, g_sub_ping);

    if (vise_handle_valid(g_tick) && g_host.unregister_tick(g_tick) == VISE_OK) {
        g_tick = {};
    }
    ws::g_state.hostApi.store(nullptr, std::memory_order_release);
    ws::g_state.reset();
    g_host.log(VISE_LOG_INFO, "[WAiNK Scanner] stopped");
    g_host = vise::Host(nullptr);
}
