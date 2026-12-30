#pragma once
#include "ws_mem.hpp"
#include "ws_rvas.hpp"
#include <vise.hpp>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace ws {

inline constexpr bool kDeveloperBuild = std::string_view(WS_VERSION).ends_with("-dev");

using HandleBytes = std::array<std::uint8_t, 16>;

inline bool handleZero(const HandleBytes& h) {
    for (auto b : h) if (b != 0) return false;
    return true;
}

inline bool parseHexBytes16(std::string_view hex, HandleBytes& out) {
    out = {};
    if (hex.size() != 32) return false;
    for (std::size_t i = 0; i < 16; ++i) {
        unsigned v = 0;
        const char* p = hex.data() + i * 2;
        if (std::from_chars(p, p + 2, v, 16).ptr != p + 2 || v > 255u)
            return false;
        out[i] = static_cast<std::uint8_t>(v);
    }
    return true;
}

inline bool parseHexU64(std::string_view s, std::uint64_t& out) {
    out = 0;
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s.remove_prefix(2);
    if (s.empty() || s.size() > 16) return false;
    std::uint64_t v = 0;
    if (std::from_chars(s.data(), s.data() + s.size(), v, 16).ptr != s.data() + s.size())
        return false;
    out = v;
    return true;
}

inline void formatHexBytes16(const HandleBytes& h, char out[33]) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (std::size_t i = 0; i < 16; ++i) {
        out[i * 2]     = kHex[h[i] >> 4];
        out[i * 2 + 1] = kHex[h[i] & 0x0Fu];
    }
    out[32] = '\0';
}

// Tiny zero-allocation JSON field readers for trusted Luau -> C++ event payloads.
inline bool jsonFindValue(std::string_view json, std::string_view key, std::string_view& out) {
    char needle[64]{};
    if (key.size() + 2 >= sizeof(needle)) return false;
    needle[0] = '"';
    std::memcpy(needle + 1, key.data(), key.size());
    needle[key.size() + 1] = '"';
    const std::string_view kview(needle, key.size() + 2);
    std::size_t pos = json.find(kview);
    while (pos != std::string_view::npos) {
        std::size_t i = pos + kview.size();
        while (i < json.size() && (json[i] == ' ' || json[i] == '\t')) ++i;
        if (i < json.size() && json[i] == ':') {
            ++i;
            while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) ++i;
            if (i >= json.size()) return false;
            if (json[i] == '"') {
                const std::size_t start = i + 1;
                const std::size_t end = json.find('"', start);
                if (end == std::string_view::npos) return false;
                out = json.substr(start, end - start);
                return true;
            }
            if (json[i] == '[') {
                const std::size_t end = json.find(']', i);
                if (end == std::string_view::npos) return false;
                out = json.substr(i + 1, end - i - 1);
                return true;
            }
            std::size_t end = i;
            while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ']' &&
                   json[end] != ' ' && json[end] != '\t' && json[end] != '\r' && json[end] != '\n') {
                ++end;
            }
            out = json.substr(i, end - i);
            return !out.empty();
        }
        pos = json.find(kview, pos + 1);
    }
    return false;
}

inline bool jsonBool(std::string_view json, std::string_view key, bool fallback) {
    std::string_view v;
    if (!jsonFindValue(json, key, v)) return fallback;
    if (v == "true" || v == "1") return true;
    if (v == "false" || v == "0") return false;
    return fallback;
}

inline std::int32_t jsonInt(std::string_view json, std::string_view key, std::int32_t fallback) {
    std::string_view v;
    if (!jsonFindValue(json, key, v)) return fallback;
    std::int32_t out = fallback;
    if (std::from_chars(v.data(), v.data() + v.size(), out).ptr != v.data() + v.size())
        return fallback;
    return out;
}

inline float jsonFloat(std::string_view json, std::string_view key, float fallback) {
    std::string_view v;
    if (!jsonFindValue(json, key, v)) return fallback;
    float out = fallback;
    if (std::from_chars(v.data(), v.data() + v.size(), out).ec != std::errc{})
        return fallback;
    return std::isfinite(out) ? out : fallback;
}

inline std::uint32_t jsonU32(std::string_view json, std::string_view key, std::uint32_t fallback) {
    std::string_view v;
    if (!jsonFindValue(json, key, v)) return fallback;
    std::uint32_t out = fallback;
    if (v.size() >= 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
        if (std::from_chars(v.data() + 2, v.data() + v.size(), out, 16).ptr == v.data() + v.size())
            return out;
        return fallback;
    }
    if (std::from_chars(v.data(), v.data() + v.size(), out).ptr != v.data() + v.size())
        return fallback;
    return out;
}

inline std::uint64_t jsonHex64(std::string_view json, std::string_view key, std::uint64_t fallback = 0) {
    std::string_view v;
    if (!jsonFindValue(json, key, v)) return fallback;
    std::uint64_t out = fallback;
    return parseHexU64(v, out) ? out : fallback;
}

inline bool jsonFloatArray5(std::string_view json, std::string_view key, std::array<float, 5>& out) {
    std::string_view arr;
    if (!jsonFindValue(json, key, arr)) return false;
    std::array<float, 5> tmp{};
    std::size_t idx = 0;
    std::size_t pos = 0;
    while (pos < arr.size() && idx < 5) {
        while (pos < arr.size() && (arr[pos] == ' ' || arr[pos] == ',' || arr[pos] == '\t')) ++pos;
        if (pos >= arr.size()) break;
        std::size_t end = pos;
        while (end < arr.size() && arr[end] != ',' && arr[end] != ' ') ++end;
        float val = 0.0f;
        if (std::from_chars(arr.data() + pos, arr.data() + end, val).ec != std::errc{})
            return false;
        tmp[idx++] = val;
        pos = end;
    }
    if (idx != 5) return false;
    out = tmp;
    return true;
}

struct Config {
    bool enabled                = true;
    bool unlockWainkStats       = true;
    bool allowInVehicle         = true;
    bool compareRacingClass     = true;
    bool compareStatBars        = true;
    bool hotelEnabled           = true;
    bool storageTabSwitch       = true;
    bool showIdleVehicleMeters  = true;
    bool debugLog               = false;
};

struct BaselineState {
    bool valid = false;
    HandleBytes playerPed{};
    HandleBytes currentVeh{};
    HandleBytes baselineVeh{};
    std::uint64_t baselineModel = 0;
    std::array<float, 5> bars{}; // 0..10
    std::int32_t road = 0;
    std::int32_t offroad = 0;
};

struct InCarTargetState {
    HandleBytes target{};
    ULONGLONG expiresTick = 0;
};

struct PanelApplyCmd {
    bool pending = false;
    bool restore = false;
    std::array<float, 5> bars{};
    std::array<float, 5> baseBars{};
    bool hasBase = false;
    bool compareBars = true;
    bool compareRacing = true;
    bool hasBoost = false;
    std::uint32_t roadComp = 0;
    std::uint32_t offComp = 0;
    std::int32_t road = 0;
    std::int32_t offroad = 0;
    std::int32_t roadAbsDelta = 0;
    std::int32_t offAbsDelta = 0;
    std::int32_t year = 0;
    std::int32_t storageCap = 0;
    std::uint32_t itemHash = 0;
    std::uint32_t makeHash = 0;
    std::uint32_t modelHash = 0;
    std::uint64_t makeLoc = 0;
    std::uint64_t modelLoc = 0;
    std::uint64_t roadValLoc = 0;
    std::uint64_t roadDeltaLoc = 0;
    std::uint64_t offValLoc = 0;
    std::uint64_t offDeltaLoc = 0;
    std::uint64_t modelHash64 = 0;
};

struct DbQueryCmd {
    bool pending = false;
    std::uint64_t modelHash64 = 0;
};

struct InCarProbeCmd {
    bool pending = false;
    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    float dist = 60.0f;
};

struct OutEvent {
    char name[48]{};
    char payload[384]{};
};

struct SharedState {
    SRWLOCK lock = SRWLOCK_INIT;
    Config cfg{};
    BaselineState base{};
    InCarTargetState incarTarget{};
    PanelApplyCmd panelCmd{};
    DbQueryCmd dbCmd{};
    InCarProbeCmd probeCmd{};

    // Fast lock-free screen flags read directly from hooks
    std::atomic<bool> cameraAppOpen{false};
    std::atomic<bool> incarScanIntent{false};
    std::atomic<bool> shopMenuOpen{false};
    std::atomic<bool> inStorageTab{false};
    std::atomic<bool> showIdleVehicleMeters{true};
    std::atomic<std::uint32_t> hudMetersRefreshGen{1u};
    std::atomic<bool> debugLogEnabled{false};
    std::atomic<std::uint64_t> cameraAppPtr{0};
    std::atomic<std::uint64_t> cameraAppTi{0};
    std::atomic<std::uint64_t> shopMenuPtr{0};
    std::atomic<std::uint64_t> shopListPanelPtr{0}; // shop_controller_menu->f_F8 (focus trigger +0xEE)
    std::atomic<std::uint64_t> shopStatPanelPtr{0}; // shop_controller_menu->f_108 (stat_info_panel)
    std::atomic<std::uint32_t> shopCurVehItem{0};   // current bay vehicle itemHash (filtered out of storage focus)
    std::atomic<ULONGLONG>     shopFocusArmTick{0};
    std::atomic<int>           shopReapplyTicks{0}; // re-apply counter when R3 flips panel page in storage tab

    // Focus entity currently locked by WAiNK (updated by focus hook)
    HandleBytes lastFocusVeh{};
    ULONGLONG lastFocusTick = 0;

    // Outbound event ring buffer (C++ hooks -> Luau on script tick)
    static constexpr std::size_t kQueueCap = 64;
    std::array<OutEvent, kQueueCap> queue{};
    std::size_t qHead = 0;
    std::size_t qCount = 0;

    // A public build ignores even a stale debug preference or a direct config event.
    std::atomic<const vise_host_api_v1*> hostApi{nullptr};

    bool diagnostics() const {
        return kDeveloperBuild && debugLogEnabled.load(std::memory_order_relaxed);
    }

    void diagLog(const char* msg) const {
        if (!msg || !diagnostics()) return;
        const auto* api = hostApi.load(std::memory_order_acquire);
        if (api && api->log) {
            api->log(api->ctx, VISE_LOG_INFO, {msg, std::strlen(msg)});
        }
    }

    void pushEvent(const char* name, const char* payload) {
        if (!name || !payload) return;
        AcquireSRWLockExclusive(&lock);
        if (qCount < kQueueCap) {
            auto& slot = queue[(qHead + qCount) % kQueueCap];
            std::snprintf(slot.name, sizeof(slot.name), "%s", name);
            std::snprintf(slot.payload, sizeof(slot.payload), "%s", payload);
            ++qCount;
        }
        ReleaseSRWLockExclusive(&lock);
    }

    Config getConfig() {
        AcquireSRWLockShared(&lock);
        const Config c = cfg;
        ReleaseSRWLockShared(&lock);
        return c;
    }

    BaselineState getBaseline() {
        AcquireSRWLockShared(&lock);
        const BaselineState b = base;
        ReleaseSRWLockShared(&lock);
        return b;
    }

    bool isFocusSameAsBaseline() {
        AcquireSRWLockShared(&lock);
        const bool same = base.valid &&
                          !handleZero(base.baselineVeh) &&
                          !handleZero(lastFocusVeh) &&
                          GetTickCount64() <= lastFocusTick + 2500ULL &&
                          lastFocusVeh == base.baselineVeh;
        ReleaseSRWLockShared(&lock);
        return same;
    }

    void flushEvents(const vise_host_api_v1* api) {
        if (!api || !api->emit_event) return;
        std::array<OutEvent, 16> batch{};
        std::size_t n = 0;
        AcquireSRWLockExclusive(&lock);
        while (qCount > 0 && n < batch.size()) {
            batch[n++] = queue[qHead];
            qHead = (qHead + 1) % kQueueCap;
            --qCount;
        }
        ReleaseSRWLockExclusive(&lock);
        for (std::size_t i = 0; i < n; ++i) {
            api->emit_event(
                api->ctx,
                {batch[i].name, std::strlen(batch[i].name)},
                {batch[i].payload, std::strlen(batch[i].payload)},
                VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF);
        }
    }

    void reset() {
        AcquireSRWLockExclusive(&lock);
        cfg = {};
        base = {};
        incarTarget = {};
        panelCmd = {};
        dbCmd = {};
        probeCmd = {};
        lastFocusVeh = {};
        lastFocusTick = 0;
        qHead = qCount = 0;
        ReleaseSRWLockExclusive(&lock);
        cameraAppOpen.store(false, std::memory_order_relaxed);
        incarScanIntent.store(false, std::memory_order_relaxed);
        shopMenuOpen.store(false, std::memory_order_relaxed);
        inStorageTab.store(false, std::memory_order_relaxed);
        showIdleVehicleMeters.store(true, std::memory_order_relaxed);
        hudMetersRefreshGen.store(1u, std::memory_order_relaxed);
        debugLogEnabled.store(false, std::memory_order_relaxed);
        cameraAppPtr.store(0, std::memory_order_relaxed);
        cameraAppTi.store(0, std::memory_order_relaxed);
        shopMenuPtr.store(0, std::memory_order_relaxed);
        shopListPanelPtr.store(0, std::memory_order_relaxed);
        shopStatPanelPtr.store(0, std::memory_order_relaxed);
        shopCurVehItem.store(0, std::memory_order_relaxed);
        shopFocusArmTick.store(0, std::memory_order_relaxed);
        shopReapplyTicks.store(0, std::memory_order_relaxed);
    }
};

inline SharedState g_state{};

} // namespace ws
