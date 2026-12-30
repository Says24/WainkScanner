#pragma once
#include "ws_state.hpp"
#include "ws_hooks_panel.hpp"

namespace ws::hooks_waink {

struct HookSlot {
    const char* name;
    std::uint64_t rva;
    std::array<std::uint8_t, 8> prologue;
    Handler detour;
    void* original{};
    vise_handle_t handle{};
};

// Thread-local surgical pairing counters for in-vehicle WAiNK checks.
// In gamemodes, all 10 WAiNK/camera launch checks call MOBILE::_CAN_PED_USE_MOBILE_PHONE
// immediately before PED::IS_PED_IN_ANY_VEHICLE(playerPed, 0, 0, 1) on the same thread.
inline thread_local int t_canPhoneArm = 0;
inline thread_local ULONGLONG t_canPhoneTick = 0;
inline thread_local int t_canCamArm = 0;
inline thread_local ULONGLONG t_canCamTick = 0;
inline thread_local ULONGLONG t_lastInVehLog = 0;
inline thread_local ULONGLONG t_lastFocusLog = 0;
inline thread_local ULONGLONG t_lastPhoneLog = 0;

inline void onTagged(Call* c);
inline void onCanPhone(Call* c);
inline void onCanCam(Call* c);
inline void onIsInVehicle(Call* c);
inline void onFocusEntity(Call* c);
inline void onSeatQuery(Call* c);

inline HookSlot slots[] = {
    {"_GET_HAS_PLAYER_TAGGED_VEHICLE", Rvas1021::kGetHasPlayerTaggedVehicle, Rvas1021::kPrologueGetHasPlayerTaggedVehicle, onTagged},
    {"MOBILE::_CAN_PED_USE_MOBILE_PHONE", Rvas1021::kMobileCanUsePhone, Rvas1021::kPrologueMobileCanUsePhone, onCanPhone},
    {"MOBILE::_CAN_PED_USE_PHONE_CAMERA", Rvas1021::kMobileCanUsePhoneCamera, Rvas1021::kPrologueMobileCanUsePhoneCamera, onCanCam},
    {"PED::IS_PED_IN_ANY_VEHICLE", Rvas1021::kPedIsInAnyVehicle, Rvas1021::kProloguePedIsInAnyVehicle, onIsInVehicle},
    {"PLAYER::_GET_PLAYER_CURRENT_FOCUS_ENTITY", Rvas1021::kPlayerGetFocusEntity, Rvas1021::kProloguePlayerGetFocusEntity, onFocusEntity},
    {"VEHICLE::_GET_NUM_AVAILABLE_VEHICLE_SEATS", Rvas1021::kScannerSeats, Rvas1021::kPrologueScannerSeats, onSeatQuery},
};

inline void onSeatQuery(Call* c) {
    reinterpret_cast<Handler>(slots[5].original)(c);
    hooks_panel::scannerSeats(c);
}

inline bool matchesPlayerPed(const std::uint64_t* args) {
    if (!args) return false;
    HandleBytes ped{};
    std::memcpy(ped.data(), args, 16);
    if (handleZero(ped)) return false;
    AcquireSRWLockShared(&g_state.lock);
    const bool match = !handleZero(g_state.base.playerPed) && ped == g_state.base.playerPed;
    ReleaseSRWLockShared(&g_state.lock);
    return match;
}

inline bool isPlayerSeatedInVehicle() {
    AcquireSRWLockShared(&g_state.lock);
    const bool inVeh = !handleZero(g_state.base.currentVeh);
    ReleaseSRWLockShared(&g_state.lock);
    return inVeh;
}

// 1. Unlock native 3-page WAiNK stats & nitrous/boost badge without sitting in vehicle first.
//    Leaves DISCOVERED (0x044FF880) completely untouched so Whip It Good progression works 100%.
inline void onTagged(Call* c) {
    reinterpret_cast<Handler>(slots[0].original)(c);
    if (!c || c->flags < 0 || !c->result) return;
    hooks_panel::scannerHeader(c->args);
    if (g_state.getConfig().unlockWainkStats) {
        *c->result = 1ULL;
    }
}

// 2. Allow MOBILE::_CAN_PED_USE_MOBILE_PHONE (actually CanUsePhoneCamera/WAiNK) inside a vehicle
//    and pair it with the immediate IS_PED_IN_ANY_VEHICLE(ped,0,0,1) check in phone menu & Hold-UP shortcut.
inline void onCanPhone(Call* c) {
    reinterpret_cast<Handler>(slots[1].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result) return;
    if (!g_state.getConfig().allowInVehicle || !matchesPlayerPed(c->args)) return;
    if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) return;

    const ULONGLONG now = GetTickCount64();
    if (isPlayerSeatedInVehicle()) {
        if (*c->result == 0) {
            *c->result = 1ULL;
        }
        t_canPhoneArm = 2;
        t_canPhoneTick = now;
        if (g_state.diagnostics() && now > t_lastPhoneLog + 3000ULL) {
            t_lastPhoneLog = now;
            g_state.diagLog("[WAiNK Scanner] onCanPhone in-car unlocked (0 -> 1)");
        }
    }
}

// 3. Allow phone camera check when player is seated in vehicle and WAiNK-in-car is enabled.
inline void onCanCam(Call* c) {
    reinterpret_cast<Handler>(slots[2].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result) return;
    const Config cfg = g_state.getConfig();
    if (!cfg.allowInVehicle || !matchesPlayerPed(c->args)) return;
    if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) return;
    t_canCamArm = 2;
    t_canCamTick = GetTickCount64();
    if (*c->result == 0 && isPlayerSeatedInVehicle()) {
        *c->result = 1ULL;
    }
}

// 4. Context-scoped bypass of PED::IS_PED_IN_ANY_VEHICLE(playerPed, 0, 0, 1) strictly for
//    phone/WAiNK launch checks (note: gamemodes checks IS_PED_IN_ANY_VEHICLE BEFORE
//    MOBILE::_CAN_PED_USE_PHONE_CAMERA, so incarScanIntent arms the bypass while UP/WAiNK is held).
inline void onIsInVehicle(Call* c) {
    reinterpret_cast<Handler>(slots[3].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result || *c->result == 0) return;
    if (c->args[2] != 0 || c->args[3] != 0 || c->args[4] != 1) return;
    // Never bypass vehicle check while Service/ModShop is open!
    if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) return;

    const ULONGLONG now = GetTickCount64();
    const bool phonePaired = (t_canPhoneArm > 0) && (now <= t_canPhoneTick + 4ULL);
    const bool camPaired   = (t_canCamArm > 0)   && (now <= t_canCamTick + 4ULL);
    if (t_canPhoneArm > 0) --t_canPhoneArm;
    if (t_canCamArm > 0) --t_canCamArm;

    const bool camActive = g_state.cameraAppOpen.load(std::memory_order_relaxed);
    const bool scanIntent = g_state.incarScanIntent.load(std::memory_order_relaxed);
    if (!phonePaired && !camPaired && !camActive && !scanIntent) return;

    if (!g_state.getConfig().allowInVehicle) return;
    if (!matchesPlayerPed(c->args)) return;

    *c->result = 0ULL;
    if (g_state.diagnostics() && now > t_lastInVehLog + 10000ULL) {
        t_lastInVehLog = now;
        char msg[160]{};
        std::snprintf(msg, sizeof(msg),
                      "[WAiNK Scanner] in-car bypass: phone=%d cam=%d intent=%d",
                      phonePaired ? 1 : 0, camActive ? 1 : 0, scanIntent ? 1 : 0);
        g_state.diagLog(msg);
    }
}

// 5. Track focused vehicle & filter out the player's own vehicle when scanning from inside a car.
inline void onFocusEntity(Call* c) {
    reinterpret_cast<Handler>(slots[4].original)(c);
    if (!c || c->flags < 0 || !c->args || !c->result) return;

    const std::uint64_t outPtr = c->args[1];
    if (!isCanonicalAddr(outPtr, 16)) return;

    HandleBytes got{};
    const bool hasNative = (*c->result != 0) && readable(outPtr, got.data(), 16) && !handleZero(got);

    HandleBytes curVeh{};
    HandleBytes overrideVeh{};
    ULONGLONG overrideUntil = 0;
    const ULONGLONG now = GetTickCount64();

    AcquireSRWLockShared(&g_state.lock);
    curVeh = g_state.base.currentVeh;
    overrideVeh = g_state.incarTarget.target;
    overrideUntil = g_state.incarTarget.expiresTick;
    ReleaseSRWLockShared(&g_state.lock);

    const bool camOpen = g_state.cameraAppOpen.load(std::memory_order_relaxed) ||
                         g_state.incarScanIntent.load(std::memory_order_relaxed);
    const bool inVeh = !handleZero(curVeh);

    if (camOpen && inVeh && g_state.getConfig().allowInVehicle) {
        const bool hitOwnCar = hasNative && (got == curVeh);
        const bool haveOverride = !handleZero(overrideVeh) && now < overrideUntil && overrideVeh != curVeh;
        if (hitOwnCar || !hasNative) {
            if (haveOverride && writable(outPtr, 16)) {
                std::memcpy(reinterpret_cast<void*>(outPtr), overrideVeh.data(), 16);
                *c->result = 1ULL;
                got = overrideVeh;
                if (g_state.diagnostics() && now > t_lastFocusLog + 2000ULL) {
                    t_lastFocusLog = now;
                    g_state.diagLog("[WAiNK Scanner] in-car focus override applied (external vehicle locked)");
                }
            } else if (hitOwnCar && writable(outPtr, 16)) {
                std::memset(reinterpret_cast<void*>(outPtr), 0, 16);
                *c->result = 0ULL;
                got = {};
            }
        }
    }

    if (*c->result != 0 && !handleZero(got)) {
        AcquireSRWLockExclusive(&g_state.lock);
        g_state.lastFocusVeh = got;
        g_state.lastFocusTick = now;
        ReleaseSRWLockExclusive(&g_state.lock);
    }
}

// 16-byte-aligned synchronous vehicle LOS raycast from camera (excludes player's own vehicle).
// Runs on script tick when scanning from inside a vehicle; feeds native WAiNK focus hook (0x04500AF0).
inline void processInCarProbe(const vise::Host& host) {
    if (!host) return;
    InCarProbeCmd cmd{};
    HandleBytes curVeh{};
    AcquireSRWLockExclusive(&g_state.lock);
    if (g_state.probeCmd.pending) {
        cmd = g_state.probeCmd;
        g_state.probeCmd.pending = false;
        curVeh = g_state.base.currentVeh;
    }
    ReleaseSRWLockExclusive(&g_state.lock);

    if (!cmd.pending) return;

    static constexpr std::uint64_t kHashStartLosProbe       = 0x5CE1AA79C886F927ULL;
    static constexpr std::uint64_t kHashGetShapeTestResult  = 0xAEF704E212175383ULL;
    static constexpr std::uint64_t kHashIsEntityAVehicle    = 0xA03313B33C26950BULL;

    vise::NativeHandle ignoreH{};
    std::memcpy(&ignoreH.lo, curVeh.data(), 8);
    std::memcpy(&ignoreH.hi, curVeh.data() + 8, 8);

    const float dist = (cmd.dist >= 10.0f && cmd.dist <= 150.0f) ? cmd.dist : 65.0f;

    // Build orthonormal basis (forward, right, up) around camera view direction so we can cast a
    // forgiving 9-ray cone (center + ±3.5°, ±7°, +10° offsets) instead of a 1-pixel needle ray!
    const float fx = cmd.dx, fy = cmd.dy, fz = cmd.dz;
    float rx = fy, ry = -fx, rz = 0.0f;
    const float rLen = std::sqrt(rx * rx + ry * ry);
    if (rLen > 1e-4f) {
        rx /= rLen; ry /= rLen;
    } else {
        rx = 1.0f; ry = 0.0f; rz = 0.0f;
    }
    const float ux = ry * fz - rz * fy;
    const float uy = rz * fx - rx * fz;
    const float uz = rx * fy - ry * fx;

    auto castRay = [&](float dx, float dy, float dz, HandleBytes& outHit) -> bool {
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 1e-4f) return false;
        dx /= len; dy /= len; dz /= len;
        const float sx = cmd.ox + dx * 0.8f;
        const float sy = cmd.oy + dy * 0.8f;
        const float sz = cmd.oz + dz * 0.8f;
        const float ex = cmd.ox + dx * dist;
        const float ey = cmd.oy + dy * dist;
        const float ez = cmd.oz + dz * dist;

        vise::NativeCall probeCall{};
        probeCall.push_vec3({sx, sy, sz});
        probeCall.push_vec3({ex, ey, ez});
        probeCall.push_i32(2); // vehicles only (ignores fences/world geometry)
        probeCall.push_handle(ignoreH);
        probeCall.push_i32(4);

        if (host.invoke_native(kHashStartLosProbe, probeCall) != VISE_OK) return false;
        const std::int32_t sh = probeCall.return_i32();
        if (sh == 0) return false;

        alignas(16) std::int32_t hit = 0;
        alignas(16) float endCoords[4]{};
        alignas(16) float surfaceNormal[4]{};
        alignas(16) std::uint64_t entityHit[2]{};
        vise::NativeCall resCall{};
        resCall.push_i32(sh);
        resCall.push_u64(reinterpret_cast<std::uintptr_t>(&hit));
        resCall.push_u64(reinterpret_cast<std::uintptr_t>(endCoords));
        resCall.push_u64(reinterpret_cast<std::uintptr_t>(surfaceNormal));
        resCall.push_u64(reinterpret_cast<std::uintptr_t>(entityHit));
        resCall.push_bool(false);
        if (host.invoke_native(kHashGetShapeTestResult, resCall) != VISE_OK || hit == 0 ||
            (entityHit[0] == 0 && entityHit[1] == 0)) {
            return false;
        }
        HandleBytes cand{};
        std::memcpy(cand.data(), entityHit, 16);
        if (cand == curVeh) return false;
        vise::NativeHandle vh{entityHit[0], entityHit[1]};
        vise::NativeCall chk{};
        chk.push_handle(vh);
        if (host.invoke_native(kHashIsEntityAVehicle, chk) == VISE_OK && chk.return_bool()) {
            outHit = cand;
            return true;
        }
        return false;
    };

    // Priority order: dead center -> inner cross (±3.5°) -> outer cross & upper-center (±7° / +10°).
    static constexpr float kOffsets[9][2] = {
        { 0.00f,  0.00f},
        { 0.00f,  0.06f},
        { 0.00f, -0.06f},
        { 0.06f,  0.00f},
        {-0.06f,  0.00f},
        { 0.00f,  0.12f},
        { 0.12f,  0.00f},
        {-0.12f,  0.00f},
        { 0.00f,  0.18f},
    };

    HandleBytes hitVeh{};
    for (const auto& o : kOffsets) {
        if (castRay(fx + rx * o[0] + ux * o[1],
                    fy + ry * o[0] + uy * o[1],
                    fz + rz * o[0] + uz * o[1],
                    hitVeh)) {
            break;
        }
    }

    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_state.lock);
    if (!handleZero(hitVeh)) {
        g_state.incarTarget.target = hitVeh;
        g_state.incarTarget.expiresTick = now + 500ULL;
    } else if (now >= g_state.incarTarget.expiresTick) {
        g_state.incarTarget = {};
    }
    ReleaseSRWLockExclusive(&g_state.lock);
}

inline unsigned start(const vise_host_api_v1* api) {
    unsigned mask = 0;
    for (std::size_t i = 0; i < std::size(slots); ++i) {
        auto& s = slots[i];
        vise_hook_desc_v1 d{};
        d.size = sizeof(d);
        d.target_rva = s.rva;
        d.expected = s.prologue.data();
        d.expected_len = static_cast<std::uint32_t>(s.prologue.size());
        d.detour = reinterpret_cast<void*>(s.detour);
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
    return mask;
}

inline void stop(const vise_host_api_v1* api) {
    for (auto& s : slots) {
        if (vise_handle_valid(s.handle) && api->unregister_hook(api->ctx, s.handle) == VISE_OK) {
            s.handle = {};
        }
    }
}

} // namespace ws::hooks_waink
