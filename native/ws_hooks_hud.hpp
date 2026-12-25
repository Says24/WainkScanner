#pragma once
#include "ws_state.hpp"

namespace ws::hooks_hud {

struct HookSlot {
    const char* name;
    std::uint64_t rva;
    std::array<std::uint8_t, 8> prologue;
    void* detour;
    void* original{};
    vise_handle_t handle{};
};

// Native C++ signatures verified from game_scarlett_master.exe (build 1.0.2.1):
//   0x0234E6E0: uint32_t* uiAnimationIntDictionaryDataBindingTriggerBehavior::GetAnimationToPlay(void* self, uint32_t* outAnimHash)
//   0x003896E0: void playerInfo_vehicle::UpdateEngine(void* self, void* veh, uint8_t engineRunning, void* ctx, void* pathStack)
//   0x00389C20: void playerInfo_vehicle::UpdateBoost(void* self, void* vehComp, uint8_t engineRunning, void* ctx, void* pathStack)
//   0x00389DD0: void playerInfo_vehicle::UpdateFuel(void* self, void* vehComp, uint8_t engineRunning, void* veh, void* ctx, void* pathStack)
using FnGetAnimHash  = std::uint32_t* (*)(void*, std::uint32_t*);
using FnUpdateEngine = void (*)(void*, void*, std::uint8_t, void*, void*);
using FnUpdateBoost  = void (*)(void*, void*, std::uint8_t, void*, void*);
using FnUpdateFuel   = void (*)(void*, void*, std::uint8_t, void*, void*, void*);

inline std::uint32_t* onGetIdleMeterAnim(void* self, std::uint32_t* outAnimHash);
inline void onUpdateEngine(void* self, void* veh, std::uint8_t engineRunning, void* ctx, void* pathStack);
inline void onUpdateBoost(void* self, void* vehComp, std::uint8_t engineRunning, void* ctx, void* pathStack);
inline void onUpdateFuel(void* self, void* vehComp, std::uint8_t engineRunning, void* veh, void* ctx, void* pathStack);

inline HookSlot slots[] = {
    {"uiAnimationIntDict::GetAnimationToPlay", Rvas1021::kUiAnimIntDictGetAnim, Rvas1021::kPrologueUiAnimIntDictGetAnim, reinterpret_cast<void*>(onGetIdleMeterAnim)},
    {"playerInfo.vehicle::UpdateEngine",       Rvas1021::kVehHudUpdateEngine,   Rvas1021::kPrologueVehHudUpdateEngine,   reinterpret_cast<void*>(onUpdateEngine)},
    {"playerInfo.vehicle::UpdateBoost",        Rvas1021::kVehHudUpdateBoost,    Rvas1021::kPrologueVehHudUpdateBoost,    reinterpret_cast<void*>(onUpdateBoost)},
    {"playerInfo.vehicle::UpdateFuel",         Rvas1021::kVehHudUpdateFuel,     Rvas1021::kPrologueVehHudUpdateFuel,     reinterpret_cast<void*>(onUpdateFuel)},
};

// Track which uiAnimationIntDictionaryDataBindingTriggerBehavior instances are already in
// vehicle_limit_indicator_idle_active so 4/5 -> 6 transitions don't replay a 0->100 fade flicker.
struct ActiveAnimCache {
    struct Entry {
        std::uintptr_t ptr = 0;
        bool active = false;
    };
    SRWLOCK lock = SRWLOCK_INIT;
    std::array<Entry, 16> entries{};
    std::size_t nextSlot = 0;
    std::uint32_t gen = 0;

    void clearLocked() {
        entries = {};
        nextSlot = 0;
    }

    void clear() {
        AcquireSRWLockExclusive(&lock);
        clearLocked();
        ReleaseSRWLockExclusive(&lock);
    }

    bool syncAndCheck(std::uintptr_t ptr, std::uint32_t curGen, bool newActive) {
        AcquireSRWLockExclusive(&lock);
        if (gen != curGen) {
            clearLocked();
            gen = curGen;
        }
        bool wasActive = false;
        for (auto& e : entries) {
            if (e.ptr == ptr) {
                wasActive = e.active;
                e.active = newActive;
                ReleaseSRWLockExclusive(&lock);
                return wasActive;
            }
        }
        auto& slot = entries[nextSlot % entries.size()];
        slot.ptr = ptr;
        slot.active = newActive;
        ++nextSlot;
        ReleaseSRWLockExclusive(&lock);
        return false;
    }
};

inline ActiveAnimCache g_animCache{};

// Per-updater refresh generation & last vehicle pointer (all run on the HUD update thread).
inline std::atomic<std::uintptr_t> g_lastHudVeh{0};
inline std::atomic<std::uint32_t>  g_lastGenEngine{0};
inline std::atomic<std::uint32_t>  g_lastGenBoost{0};
inline std::atomic<std::uint32_t>  g_lastGenFuel{0};

// 1. Keep healthy/ready meters (status == 6) in vehicle_limit_indicator_idle_active whenever
//    SP_Vehicle_Icons_Idle is shown (nitro, low fuel, damaged engine, active tracker).
//    Does not touch forceShowUI, so meters still appear ONLY when the game shows them.
inline std::uint32_t* onGetIdleMeterAnim(void* self, std::uint32_t* outAnimHash) {
    const auto orig = reinterpret_cast<FnGetAnimHash>(slots[0].original);
    std::uint32_t* ret = orig(self, outAnimHash);
    if (!self || !outAnimHash) return ret;

    const std::uint32_t hash = *outAnimHash;
    if (hash != GameHash::kAnimVehLimitIdleInactive && hash != GameHash::kAnimVehLimitIdleActive) {
        return ret;
    }

    const auto selfAddr = reinterpret_cast<std::uintptr_t>(self);
    const std::uint32_t curGen = g_state.hudMetersRefreshGen.load(std::memory_order_relaxed);
    const bool enabled = g_state.showIdleVehicleMeters.load(std::memory_order_relaxed);

    if (hash == GameHash::kAnimVehLimitIdleInactive) {
        std::int32_t key = -1;
        if (enabled && readVal(selfAddr + 0x188ULL, key) && key == 6) {
            const bool wasActive = g_animCache.syncAndCheck(selfAddr, curGen, true);
            // TriggerAnimation (0x05A9486D) treats hash == 0 as a clean no-op when ForcePlayAnimation == 0,
            // preserving Alpha = 100 without re-tweening 0 -> 100 on 4/5 -> 6 transitions.
            *outAnimHash = wasActive ? 0u : GameHash::kAnimVehLimitIdleActive;
            return ret;
        }
        g_animCache.syncAndCheck(selfAddr, curGen, false);
        return ret;
    }

    // hash == kAnimVehLimitIdleActive (vanilla status 4 or 5)
    g_animCache.syncAndCheck(selfAddr, curGen, true);
    return ret;
}

// 2. Keep live engine health meter readings active even when the engine is turned off (engineRunning == 0),
//    while preserving vanilla destroyed-engine red status (4) if engine health classifies as destroyed (3).
inline void onUpdateEngine(void* self, void* veh, std::uint8_t engineRunning, void* ctx, void* pathStack) {
    const auto orig = reinterpret_cast<FnUpdateEngine>(slots[1].original);
    if (!self) {
        orig(self, veh, engineRunning, ctx, pathStack);
        return;
    }

    const auto vehAddr = reinterpret_cast<std::uintptr_t>(veh);
    if (g_lastHudVeh.exchange(vehAddr, std::memory_order_relaxed) != vehAddr) {
        g_animCache.clear();
    }

    const auto selfAddr = reinterpret_cast<std::uintptr_t>(self);
    const std::uint32_t curGen = g_state.hudMetersRefreshGen.load(std::memory_order_relaxed);
    if (g_lastGenEngine.exchange(curGen, std::memory_order_relaxed) != curGen) {
        std::uint8_t curStatus = 0;
        if (readVal(selfAddr + 0x5EULL, curStatus) && curStatus != 0) {
            // Force immediate status re-evaluation and DataBinding notification on config toggle / initial attach.
            writeVal<std::uint8_t>(selfAddr + 0x5EULL, 2u);
            writeVal<std::uint8_t>(selfAddr + 0x62ULL, 0u);
        }
    }

    if (engineRunning == 0 && g_state.showIdleVehicleMeters.load(std::memory_order_relaxed)) {
        orig(self, veh, 1u, ctx, pathStack);
        std::uint8_t newStatus = 0;
        if (readVal(selfAddr + 0x5EULL, newStatus) && newStatus == 3u) {
            // Destroyed engine while turned off: fall back to vanilla so it keeps status 4 (red warning).
            orig(self, veh, 0u, ctx, pathStack);
        }
        return;
    }

    orig(self, veh, engineRunning, ctx, pathStack);
}

// 3. Keep live boost/nitro meter readings active even when the engine is turned off (engineRunning == 0).
inline void onUpdateBoost(void* self, void* vehComp, std::uint8_t engineRunning, void* ctx, void* pathStack) {
    const auto orig = reinterpret_cast<FnUpdateBoost>(slots[2].original);
    if (!self) {
        orig(self, vehComp, engineRunning, ctx, pathStack);
        return;
    }

    const auto selfAddr = reinterpret_cast<std::uintptr_t>(self);
    const std::uint32_t curGen = g_state.hudMetersRefreshGen.load(std::memory_order_relaxed);
    if (g_lastGenBoost.exchange(curGen, std::memory_order_relaxed) != curGen) {
        std::uint8_t curStatus = 0;
        if (readVal(selfAddr + 0x60ULL, curStatus) && curStatus != 0) {
            writeVal<std::uint8_t>(selfAddr + 0x60ULL, 2u);
        }
    }

    if (engineRunning == 0 && g_state.showIdleVehicleMeters.load(std::memory_order_relaxed)) {
        orig(self, vehComp, 1u, ctx, pathStack);
        return;
    }

    orig(self, vehComp, engineRunning, ctx, pathStack);
}

// 4. Keep live fuel meter readings active even when the engine is turned off (engineRunning == 0),
//    while preserving vanilla empty-tank pulsing red alert (status 4 + fuelIsLow) when tank is at 0%.
inline void onUpdateFuel(void* self, void* vehComp, std::uint8_t engineRunning, void* veh, void* ctx, void* pathStack) {
    const auto orig = reinterpret_cast<FnUpdateFuel>(slots[3].original);
    if (!self) {
        orig(self, vehComp, engineRunning, veh, ctx, pathStack);
        return;
    }

    const auto selfAddr = reinterpret_cast<std::uintptr_t>(self);
    const std::uint32_t curGen = g_state.hudMetersRefreshGen.load(std::memory_order_relaxed);
    if (g_lastGenFuel.exchange(curGen, std::memory_order_relaxed) != curGen) {
        std::uint8_t curStatus = 0;
        if (readVal(selfAddr + 0x5DULL, curStatus) && curStatus != 0) {
            writeVal<std::uint8_t>(selfAddr + 0x5DULL, 2u);
        }
    }

    if (engineRunning == 0 && g_state.showIdleVehicleMeters.load(std::memory_order_relaxed)) {
        orig(self, vehComp, 1u, veh, ctx, pathStack);
        std::uint8_t newStatus = 0;
        if (readVal(selfAddr + 0x5DULL, newStatus) && newStatus == 3u) {
            // Empty fuel tank while turned off: fall back to vanilla so it keeps status 4 (red + critical pulse).
            orig(self, vehComp, 0u, veh, ctx, pathStack);
        }
        return;
    }

    orig(self, vehComp, engineRunning, veh, ctx, pathStack);
}

inline unsigned start(const vise_host_api_v1* api) {
    g_animCache.clear();
    g_lastHudVeh.store(0, std::memory_order_relaxed);
    g_lastGenEngine.store(0, std::memory_order_relaxed);
    g_lastGenBoost.store(0, std::memory_order_relaxed);
    g_lastGenFuel.store(0, std::memory_order_relaxed);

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
    return mask;
}

inline void stop(const vise_host_api_v1* api) {
    for (auto& s : slots) {
        if (vise_handle_valid(s.handle) && api->unregister_hook(api->ctx, s.handle) == VISE_OK) {
            s.handle = {};
        }
    }
    g_animCache.clear();
    g_lastHudVeh.store(0, std::memory_order_relaxed);
}

} // namespace ws::hooks_hud
