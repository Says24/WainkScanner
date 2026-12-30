#pragma once
#include "ws_hooks_panel.hpp"
#include "ws_hooks_scooter.hpp"
#include "ws_state.hpp"

namespace ws::hooks_lists {

struct HookSlot {
    const char* name;
    std::uint64_t rva;
    std::array<std::uint8_t, 8> prologue;
    void* detour;
    void* original{};
    vise_handle_t handle{};
};

// Inner C++ signatures for the 2 hooks whose script wrappers are detoured by VISE:
//   0x059D4340: void(uint32_t objHash, const uint64_t* ptrRef)
//   0x01A1B1C0: void(const uint64_t* ptrRef)
using FnDbRegister   = void (*)(std::uint32_t, const std::uint64_t*);
using FnDbUnregister = void (*)(const std::uint64_t*);

inline void onDbRegister(std::uint32_t hash, const std::uint64_t* ptrRef);
inline void onDbUnregister(const std::uint64_t* ptrRef);
inline void onNotifyByHash(Call* c);
inline void onVehModelFromItem(Call* c);
inline void onVehItemVariant(Call* c);
inline void onClipByGuid(Call* c);
inline void onWeaponEquipped(Call* c);
inline void onWeaponAmmoItem(Call* c);

inline HookSlot slots[] = {
    {"DATABINDING::_REGISTER_OBJECT (inner)", Rvas1021::kDatabindingRegisterObj, Rvas1021::kPrologueDatabindingRegisterObj, reinterpret_cast<void*>(onDbRegister)},
    {"DATABINDING::_UNREGISTER_OBJECT (inner)", Rvas1021::kDatabindingUnregisterObj, Rvas1021::kPrologueDatabindingUnregisterObj, reinterpret_cast<void*>(onDbUnregister)},
    {"UIEVENTS::_NOTIFY_FIELD_CHANGED_BY_HASH", Rvas1021::kUiEventsNotifyFieldChangedHash, Rvas1021::kPrologueUiEventsNotifyFieldChangedHash, reinterpret_cast<void*>(onNotifyByHash)},
    {"VEHICLE::_GET_VEHICLE_MODEL_FROM_ITEM", Rvas1021::kVehGetModelFromItem, Rvas1021::kPrologueVehGetModelFromItem, reinterpret_cast<void*>(onVehModelFromItem)},
    {"VEHICLE::_GET_ITEM_VARIANT", Rvas1021::kVehGetItemVariant, Rvas1021::kPrologueVehGetItemVariant, reinterpret_cast<void*>(onVehItemVariant)},
    {"WEAPON::_GET_MAX_AMMO_IN_CLIP_BY_GUID", Rvas1021::kClipByGuid, Rvas1021::kPrologueClipByGuid, reinterpret_cast<void*>(onClipByGuid)},
    {"INVENTORY::_INVENTORY_IS_WEAPON_ITEM_EQUIPPED", Rvas1021::kWeaponEquipped, Rvas1021::kPrologueWeaponEquipped, reinterpret_cast<void*>(onWeaponEquipped)},
    {"WEAPON::_GET_DEFAULT_AMMO_ITEM_FOR_WEAPON", Rvas1021::kWeaponAmmoItem, Rvas1021::kPrologueWeaponAmmoItem, reinterpret_cast<void*>(onWeaponAmmoItem)},
};

inline void onWeaponAmmoItem(Call* c) {
    reinterpret_cast<Handler>(slots[7].original)(c);
    if (!c || c->flags < 0 || !c->args || weapons::querying || !weapons::configured.load(std::memory_order_relaxed)) return;
    if (!weapons::isUiActive()) return;
    weapons::observeModel(static_cast<std::uint32_t>(c->args[0]));
}

inline void onWeaponEquipped(Call* c) {
    reinterpret_cast<Handler>(slots[6].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result || weapons::querying) return;
    if (!weapons::isUiActive()) return;
    weapons::observeEquipped(c->args[1], c->result[0] != 0);
}

inline void onClipByGuid(Call* c) {
    reinterpret_cast<Handler>(slots[5].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result || weapons::querying) return;
    if (!weapons::isUiActive()) return;
    weapons::observeClip(c->args[1], static_cast<int>(c->result[0]), static_cast<std::uint32_t>(c->args[0]));
}

// Same-frame correlation state for Pay 'n' Spray shop_controller_menu focus (tab 0x79EE712B "На хранении").
struct ListTracker {
    SRWLOCK lock = SRWLOCK_INIT;

    // Shop focus window: armed when shop_controller_menu->f_E0 changes, resolved by _GET_ITEM_VARIANT / _GET_VEHICLE_MODEL_FROM_ITEM
    bool shopFocusArmed = false;
    bool shopFocusHitVeh = false;
    std::int32_t shopFocusIdx = -1;
    ULONGLONG shopFocusTick = 0;

    // Last onVehItemVariant emitted during shop_controller_menu (dedup duplicate same-row calls)
    std::uint32_t lastShopItemHash = 0;
    std::uint32_t lastShopVarHash = 0;
    ULONGLONG lastShopItemTick = 0;
    // 25ms burst filter for onVehItemVariant: single car = user scroll (apply!),
    // 2+ distinct cars within 25ms = tab-switch list population (drop & keep bay car!).
    bool varBurstPending = false;
    std::uint32_t varBurstFirstItem = 0;
    std::uint32_t varBurstFirstVar = 0;
    int varBurstDistinct = 0;
    ULONGLONG varBurstTick = 0;
};
inline ListTracker g_lists{};

inline void emitScreen(const char* screen, bool open, std::uint64_t ptr) {
    char buf[128]{};
    std::snprintf(buf, sizeof(buf), R"({"screen":"%s","open":%s,"ptr":"0x%llX"})",
                  screen, open ? "true" : "false", static_cast<unsigned long long>(ptr));
    g_state.pushEvent("ws:ui:screen", buf);
    if (g_state.diagnostics()) {
        char msg[128]{};
        std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] screen %s=%d ptr=0x%llX",
                      screen, open ? 1 : 0, static_cast<unsigned long long>(ptr));
        g_state.diagLog(msg);
    }
}

inline std::atomic<std::uint64_t> g_shopMenuTi{0};

inline void onDbRegister(std::uint32_t hash, const std::uint64_t* ptrRef) {
    reinterpret_cast<FnDbRegister>(slots[0].original)(hash, ptrRef);
    std::uint64_t ptr = 0;
    if (ptrRef && readable(reinterpret_cast<std::uintptr_t>(ptrRef), &ptr, sizeof(ptr))) {
        // ptr loaded safely
    }
    hooks_scooter::onDbRegister(hash, ptr);
    if (hash == hooks_scooter::kHashHudProvider) {
        hooks_panel::clearScanner();
        const auto panel = hooks_scooter::safeQword(ptr + 0x18);
        if (hooks_panel::isHudPanel(panel)) hooks_panel::liveHudPanel = panel;
    }
    if (hash == GameHash::kQuickSelect) weapons::bindWheel(ptr);

    if (hash == GameHash::kUiCameraApp) {
        std::uint64_t camTi = 0;
        if (isCanonicalAddr(ptr, 8) && readVal(ptr, camTi) && camTi != 0) {
            g_state.cameraAppTi.store(camTi, std::memory_order_relaxed);
        }
        g_state.cameraAppPtr.store(ptr, std::memory_order_relaxed);
        g_state.cameraAppOpen.store(false, std::memory_order_relaxed);
        if (g_state.diagnostics()) {
            char msg[128]{};
            std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] UiCameraApp singleton ptr=0x%llX",
                          static_cast<unsigned long long>(ptr));
            g_state.diagLog(msg);
        }
    } else if (hash == GameHash::kShopControllerMenu) {
        hooks_panel::clearScanner();
        std::uint64_t shopTi = 0;
        if (isCanonicalAddr(ptr, 8) && readVal(ptr, shopTi) && shopTi != 0) {
            g_shopMenuTi.store(shopTi, std::memory_order_relaxed);
            weapons::menuType=shopTi;
            weapons::panelDistance=0;
        }
        g_state.shopMenuOpen.store(true, std::memory_order_relaxed);
        if (g_state.cameraAppOpen.exchange(false, std::memory_order_relaxed)) {
            g_state.incarScanIntent.store(false, std::memory_order_relaxed);
            emitScreen("camera", false, 0);
        }
        g_state.inStorageTab.store(false, std::memory_order_relaxed);
        g_state.shopCurVehItem.store(0, std::memory_order_relaxed);
        g_state.shopMenuPtr.store(ptr, std::memory_order_relaxed);
        std::uint64_t listPtr = 0;
        if (isCanonicalAddr(ptr, 0x100) && readVal(ptr + 0xF8, listPtr) && isCanonicalAddr(listPtr, 0xF0)) {
            g_state.shopListPanelPtr.store(listPtr, std::memory_order_relaxed);
        }
        std::uint64_t panelPtr = 0;
        if (isCanonicalAddr(ptr, 0x110) && readVal(ptr + 0x108, panelPtr) && isCanonicalAddr(panelPtr, 0xF8)) {
            g_state.shopStatPanelPtr.store(panelPtr, std::memory_order_relaxed);
            weapons::bindShopPanel(panelPtr);
            if (panelPtr>ptr && panelPtr-ptr<0x1000) weapons::panelDistance=panelPtr-ptr;
        }
        hooks_panel::clearShopSnapshot();
        emitScreen("shop", true, ptr);
        if (g_state.diagnostics()) {
            char smsg[192]{};
            std::snprintf(smsg, sizeof(smsg), "[WAiNK Scanner] shop ptrs: menu=0x%llX list=0x%llX panel=0x%llX",
                          static_cast<unsigned long long>(ptr),
                          static_cast<unsigned long long>(listPtr),
                          static_cast<unsigned long long>(panelPtr));
            g_state.diagLog(smsg);
        }
    }
}

inline void onDbUnregister(const std::uint64_t* ptrRef) {
    std::uint64_t ptr = 0;
    if (ptrRef && readable(reinterpret_cast<std::uintptr_t>(ptrRef), &ptr, sizeof(ptr)) && ptr != 0) {
        hooks_scooter::onDbUnregister(ptr);
        weapons::unbindWheel(ptr);
        std::uint64_t ptrTi = 0;
        if (isCanonicalAddr(ptr, 8)) readVal(ptr, ptrTi);
        if (ptrTi && ptrTi == hooks_scooter::g_hudProviderTi.load()) hooks_panel::clearScanner();
        const std::uint64_t shopTi = g_shopMenuTi.load(std::memory_order_relaxed);
        const bool isShop = (ptr == g_state.shopMenuPtr.load(std::memory_order_relaxed)) ||
                            (g_state.shopMenuOpen.load(std::memory_order_relaxed) && shopTi != 0 && ptrTi == shopTi);
        const std::uint64_t camTi = g_state.cameraAppTi.load(std::memory_order_relaxed);
        const bool camOpen = g_state.cameraAppOpen.load(std::memory_order_relaxed);
        const bool isCameraObj = (ptr == g_state.cameraAppPtr.load(std::memory_order_relaxed)) ||
                                 (camTi != 0 && ptrTi == camTi &&
                                  (camOpen || g_state.cameraAppPtr.load(std::memory_order_relaxed) != 0));
        std::uint32_t objHashAtC = 0;
        const bool isCellCamWrapper = !isShop && !isCameraObj && camOpen &&
                                      isCanonicalAddr(ptr, 0x10) &&
                                      readVal(ptr + 0x0CULL, objHashAtC) &&
                                      objHashAtC == GameHash::kCellphoneCamera;
        if (isCameraObj || isCellCamWrapper) {
            if (isCameraObj) {
                g_state.cameraAppPtr.store(0, std::memory_order_relaxed);
            }
            if (g_state.cameraAppOpen.exchange(false, std::memory_order_relaxed)) {
                g_state.incarScanIntent.store(false, std::memory_order_relaxed);
                emitScreen("camera", false, 0);
            }
        } else if (isShop) {
            g_state.shopMenuOpen.store(false, std::memory_order_relaxed);
            g_state.inStorageTab.store(false, std::memory_order_relaxed);
            g_state.shopMenuPtr.store(0, std::memory_order_relaxed);
            g_state.shopListPanelPtr.store(0, std::memory_order_relaxed);
            g_state.shopStatPanelPtr.store(0, std::memory_order_relaxed);
            weapons::bindShopPanel(0);
            g_state.shopCurVehItem.store(0, std::memory_order_relaxed);
            g_state.shopFocusArmTick.store(0, std::memory_order_relaxed);
            hooks_panel::clearShopSnapshot();
            emitScreen("shop", false, 0);
        }
    }
    reinterpret_cast<FnDbUnregister>(slots[1].original)(ptrRef);
}

// Observe shop_controller_menu focus changes (shared L535087: &local_0.f_E0).
inline void onNotifyByHash(Call* c) {
    reinterpret_cast<Handler>(slots[2].original)(c);
    if (!c || c->flags < 0 || !c->args) return;
    const std::uint32_t objHash = static_cast<std::uint32_t>(c->args[0]);
    if (objHash == GameHash::kQuickSelect) weapons::wheelField(c->args[1]);
    if (objHash != GameHash::kShopControllerMenu) return;

    const std::uint64_t fieldAddr = c->args[1];
    // shared::func_82CEE0 also sends +0x100 (panel visibility) on the same
    // channel. It identifies the relocated menu, never a new focus index.
    const auto shopTi = g_shopMenuTi.load(std::memory_order_relaxed);
    if (!shopTi || fieldAddr < 0x100E0ULL) return;
    const bool visibility=fieldAddr>=0x10100ULL &&
        weapons::field<std::uint64_t>(fieldAddr-0x100,0)==shopTi;
    const auto candShop = fieldAddr - (visibility ? 0x100ULL : 0xE0ULL);
    if (weapons::field<std::uint64_t>(candShop, 0) != shopTi ||
        (visibility && !g_state.shopMenuOpen.load())) return;
    std::int32_t focusIdx = -1;
    if (!readVal(fieldAddr, focusIdx)) return;
    const auto listPtr = weapons::field<std::uint64_t>(candShop, 0xF8);
    const auto panelPtr = weapons::field<std::uint64_t>(candShop, 0x108);
    if (!isCanonicalAddr(panelPtr, 0xF8)) return;
    g_state.shopMenuPtr.store(candShop, std::memory_order_relaxed);
    g_state.shopListPanelPtr.store(isCanonicalAddr(listPtr, 0xF0) ? listPtr : 0, std::memory_order_relaxed);
    g_state.shopStatPanelPtr.store(panelPtr, std::memory_order_relaxed);
    weapons::bindShopPanel(panelPtr);
    if (visibility) return;
    if (!g_state.shopMenuOpen.exchange(true, std::memory_order_relaxed))
        emitScreen("shop", true, candShop);

    AcquireSRWLockExclusive(&g_lists.lock);
    g_lists.shopFocusArmed = true;
    g_lists.shopFocusHitVeh = false;
    g_lists.shopFocusIdx = focusIdx;
    g_lists.shopFocusTick = GetTickCount64();
    ReleaseSRWLockExclusive(&g_lists.lock);
    weapons::onShopFocusChange(false);
}

// Called on script tick to finalize a shop focus change that did NOT hit a stored vehicle
// (e.g., user moved to a garage header, empty slot, or switched back to Services tab).
inline void flushShopFocusTimeout() {
    bool emitClear = false;
    std::int32_t idx = -1;
    const ULONGLONG now = GetTickCount64();
    // Flush 25ms onVehItemVariant burst filter:
    //   distinct == 1 -> genuine single-row focus scroll -> apply stored vehicle!
    //   distinct >= 2 -> Pay 'n' Spray tab-switch list-build burst -> drop & keep/restore bay car!
    bool emitApply = false;
    std::uint32_t applyItem = 0;
    std::uint32_t applyVar = 0;
    bool burstDropped = false;
    AcquireSRWLockExclusive(&g_lists.lock);
    if (g_lists.varBurstPending && now >= g_lists.varBurstTick + 25ULL) {
        g_lists.varBurstPending = false;
        if (g_lists.varBurstDistinct == 1) {
            if (!(g_lists.lastShopItemHash == g_lists.varBurstFirstItem &&
                  g_lists.lastShopVarHash == g_lists.varBurstFirstVar &&
                  now <= g_lists.lastShopItemTick + 150ULL &&
                  g_state.inStorageTab.load(std::memory_order_relaxed))) {
                g_lists.lastShopItemHash = g_lists.varBurstFirstItem;
                g_lists.lastShopVarHash = g_lists.varBurstFirstVar;
                g_lists.lastShopItemTick = now;
                applyItem = g_lists.varBurstFirstItem;
                applyVar = g_lists.varBurstFirstVar;
                emitApply = true;
            }
        } else if (g_lists.varBurstDistinct >= 2) {
            burstDropped = true;
            g_lists.lastShopItemHash = 0;
            g_lists.lastShopVarHash = 0;
        }
        g_lists.varBurstDistinct = 0;
    }
    if (g_lists.shopFocusArmed && now >= g_lists.shopFocusTick + 45ULL) {
        if (!g_lists.shopFocusHitVeh && !emitApply) {
            emitClear = true;
            idx = g_lists.shopFocusIdx;
        }
        g_lists.shopFocusArmed = false;
    }
    ReleaseSRWLockExclusive(&g_lists.lock);

    if (emitApply) {
        g_state.shopFocusArmTick.store(0ULL, std::memory_order_relaxed);
        char buf[192]{};
        std::snprintf(buf, sizeof(buf),
                      R"({"tabStorage":true,"focusIdx":-2,"itemHash":%u,"variantHash":%u,"modelHex":"","panelReady":%s})",
                      applyItem, applyVar,
                      g_state.shopStatPanelPtr.load(std::memory_order_relaxed) != 0 ? "true" : "false");
        g_state.pushEvent("ws:ui:shop_focus", buf);
        return;
    }
    if (burstDropped) {
        g_state.shopFocusArmTick.store(0ULL, std::memory_order_relaxed);
        if (g_state.inStorageTab.load(std::memory_order_relaxed)) {
            emitClear = true;
        }
    }

    ULONGLONG eeTick = g_state.shopFocusArmTick.load(std::memory_order_relaxed);
    if (eeTick != 0 && now >= eeTick + 55ULL) {
        if (g_state.shopFocusArmTick.compare_exchange_strong(eeTick, 0ULL, std::memory_order_relaxed)) {
            if (g_state.inStorageTab.load(std::memory_order_relaxed)) {
                emitClear = true;
            }
        }
    }

    if (emitClear) {
        g_state.inStorageTab.store(false, std::memory_order_relaxed);
        AcquireSRWLockExclusive(&g_lists.lock);
        g_lists.lastShopItemHash = 0;
        g_lists.lastShopVarHash = 0;
        g_lists.varBurstPending = false;
        g_lists.varBurstDistinct = 0;
        ReleaseSRWLockExclusive(&g_lists.lock);
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), R"({"tabStorage":false,"focusIdx":%d,"itemHash":0,"modelHex":""})", idx);
        g_state.pushEvent("ws:ui:shop_focus", buf);
    }
}

// Capture focused stored vehicle itemHash in tab 0x79EE712B ("На хранении"):
// shared::func_973066 calls VEHICLE::_GET_ITEM_VARIANT(local_0.f_48) on every stored vehicle scroll.
inline void onVehItemVariant(Call* c) {
    reinterpret_cast<Handler>(slots[4].original)(c);
    if (!c || c->flags < 0 || !c->args) return;
    if (!g_state.shopMenuOpen.load(std::memory_order_relaxed)) return;
    if (!hooks_panel::hasShopSnapshot()) return;

    const std::uint32_t itemHash = static_cast<std::uint32_t>(c->args[0]);
    const std::uint32_t variantHash = c->result ? static_cast<std::uint32_t>(*c->result) : 0u;
    if (itemHash == 0 && variantHash == 0) return;

    // Ignore the current bay vehicle's background workshop ticks (shared L379417/L439407)
    const std::uint32_t curBayItem = g_state.shopCurVehItem.load(std::memory_order_relaxed);
    if (curBayItem != 0 && itemHash == curBayItem) return;

    const ULONGLONG now = GetTickCount64();

    // Queue into the 25ms burst filter (flushed in flushShopFocusTimeout):
    //   - Single car focused by user scroll -> distinct == 1 -> applied cleanly after 25ms!
    //   - List population on switching to "На хранении" -> 2+ distinct cars in <25ms -> dropped!
    AcquireSRWLockExclusive(&g_lists.lock);
    if (g_lists.shopFocusArmed && !g_lists.shopFocusHitVeh && now <= g_lists.shopFocusTick + 45ULL) {
        g_lists.shopFocusHitVeh = true;
        g_lists.shopFocusArmed = false;
    }
    if (!g_lists.varBurstPending || now > g_lists.varBurstTick + 25ULL) {
        g_lists.varBurstPending = true;
        g_lists.varBurstTick = now;
        g_lists.varBurstFirstItem = itemHash;
        g_lists.varBurstFirstVar = variantHash;
        g_lists.varBurstDistinct = 1;
    } else if (itemHash != g_lists.varBurstFirstItem) {
        ++g_lists.varBurstDistinct;
    }
    ReleaseSRWLockExclusive(&g_lists.lock);
    g_state.shopFocusArmTick.store(0ULL, std::memory_order_relaxed);
}

// Capture VEHICLE::_GET_VEHICLE_MODEL_FROM_ITEM(itemHash) -> modelHash64 inside Pay 'n' Spray.
inline void onVehModelFromItem(Call* c) {
    reinterpret_cast<Handler>(slots[3].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result || *c->result == 0) return;
    if (!g_state.shopMenuOpen.load(std::memory_order_relaxed)) return;

    const std::uint32_t itemHash = static_cast<std::uint32_t>(c->args[0]);
    const std::uint64_t model = *c->result;
    const ULONGLONG now = GetTickCount64();

    bool matched = false;
    std::int32_t idx = -1;
    AcquireSRWLockExclusive(&g_lists.lock);
    if (g_lists.shopFocusArmed && !g_lists.shopFocusHitVeh && now <= g_lists.shopFocusTick + 35ULL) {
        g_lists.shopFocusHitVeh = true;
        g_lists.shopFocusArmed = false;
        idx = g_lists.shopFocusIdx;
        matched = true;
    }
    ReleaseSRWLockExclusive(&g_lists.lock);
    if (!matched) {
        ULONGLONG eeTick = g_state.shopFocusArmTick.load(std::memory_order_relaxed);
        if (eeTick != 0 && now <= eeTick + 45ULL) {
            if (g_state.shopFocusArmTick.compare_exchange_strong(eeTick, 0ULL, std::memory_order_relaxed)) {
                matched = true;
                idx = -2;
            }
        }
    }
    if (matched) {
        char buf[192]{};
        std::snprintf(buf, sizeof(buf),
                      R"({"tabStorage":true,"focusIdx":%d,"itemHash":%u,"modelHex":"%016llX","panelReady":%s})",
                      idx, itemHash, static_cast<unsigned long long>(model),
                      g_state.shopStatPanelPtr.load(std::memory_order_relaxed) != 0 ? "true" : "false");
        g_state.pushEvent("ws:ui:shop_focus", buf);
        if (g_state.diagnostics()) {
            char msg[160]{};
            std::snprintf(msg, sizeof(msg),
                          "[WAiNK Scanner] storage focus (model): idx=%d item=0x%08X model=0x%016llX",
                          idx, itemHash, static_cast<unsigned long long>(model));
            g_state.diagLog(msg);
        }
    }
}

// Engine live fallback query for any vehicle model not in ws_vehicle_db.luau:
// Calls 0xC2CD1FDE5F355294(modelHash64, surface 0/1) -> 24-byte Cells3 (6 floats).
inline void processDbQuery(const vise_host_api_v1* api) {
    if (!api || !api->invoke_native) return;
    std::uint64_t model = 0;
    AcquireSRWLockExclusive(&g_state.lock);
    if (g_state.dbCmd.pending) {
        model = g_state.dbCmd.modelHash64;
        g_state.dbCmd.pending = false;
    }
    ReleaseSRWLockExclusive(&g_state.lock);
    if (model == 0) return;

    float roadF[6]{};
    float offF[6]{};
    bool okRoad = false, okOff = false;

    for (int surf = 0; surf < 2; ++surf) {
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 2;
        ctx.args[0] = model;
        ctx.args[1] = static_cast<std::uint64_t>(surf);
        if (api->invoke_native(api->ctx, NativeHash::kVehQueryBaseRatings, &ctx) == VISE_OK &&
            ctx.return_count >= 3) {
            if (surf == 0) {
                std::memcpy(roadF, ctx.returns, 24);
                okRoad = std::isfinite(roadF[0]) && roadF[0] >= 0.0f && roadF[0] < 5000.0f;
            } else {
                std::memcpy(offF, ctx.returns, 24);
                okOff = std::isfinite(offF[0]) && offF[0] >= 0.0f && offF[0] < 5000.0f;
            }
        }
    }

    if (okRoad || okOff) {
        auto clamp10 = [](float v) { return (!std::isfinite(v) || v < 0.0f) ? 0.0f : (v > 10.0f ? 10.0f : v); };
        const float s  = clamp10(roadF[1] / 100.0f);
        const float a  = clamp10(roadF[3] / 100.0f);
        const float hr = clamp10(roadF[2] / 100.0f);
        const float ho = clamp10(offF[2] / 100.0f);
        const float st = clamp10((okOff ? offF[5] : roadF[5]) * 10.0f);
        const int rr = okRoad ? static_cast<int>(std::floor(roadF[0])) : 0;
        const int ro = okOff  ? static_cast<int>(std::floor(offF[0])) : 0;
        char payload[256]{};
        std::snprintf(payload, sizeof(payload),
                      R"({"modelHex":"%016llX","bars":[%.2f,%.2f,%.2f,%.2f,%.2f],"road":%d,"offroad":%d})",
                      static_cast<unsigned long long>(model), s, a, hr, ho, st, rr, ro);
        g_state.pushEvent("ws:db:result", payload);
    }
}

inline unsigned start(const vise_host_api_v1* api, std::uint64_t) {
    unsigned mask = 0;
    for (std::size_t i = 0; i < std::size(slots); ++i) {
        auto& s = slots[i];
        vise_hook_desc_v1 d{};
        d.size = sizeof(d);
        d.target_rva = s.rva;
        d.expected = s.prologue.data();
        d.expected_len = static_cast<std::uint32_t>(s.prologue.size());
        d.detour = s.detour;
        d.original = &s.original;
        if (api->register_hook(api->ctx, &d, &s.handle) == VISE_OK) {
            mask |= (1u << i);
        } else {
            char msg[160]{};
            std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] WARN hook failed: %s @ +0x%08llX",
                          s.name, static_cast<unsigned long long>(s.rva));
            vise::Host(api).log(VISE_LOG_WARN, msg);
        }
    }
    hooks_scooter::g_fnDbRegister.store(slots[0].original, std::memory_order_release);
    hooks_scooter::g_fnDbUnregister.store(slots[1].original, std::memory_order_release);
    return mask;
}

inline void stop(const vise_host_api_v1* api) {
    for (auto& s : slots) {
        if (vise_handle_valid(s.handle) && api->unregister_hook(api->ctx, s.handle) == VISE_OK) {
            s.handle = {};
        }
    }
}

} // namespace ws::hooks_lists
