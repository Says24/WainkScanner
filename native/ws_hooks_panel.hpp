#pragma once
#include "ws_hooks_scooter.hpp"
#include "ws_hooks_weapons.hpp"
#include "ws_hotel_picker.hpp"
#include "ws_vehicle_seats.hpp"
#include "ws_state.hpp"
#include <cmath>
#include <cstdlib>

namespace ws::hooks_panel {

struct HookSlot {
    const char* name;
    std::uint64_t rva;
    std::array<std::uint8_t, 8> prologue;
    void* detour;
    void* original{};
    vise_handle_t handle{};
};

// Inner C++ engine function signatures (bypassing VISE-detoured script wrappers and
// ViceGarage's 0x01517F10 hook so both mods coexist cleanly under VISE):
//   0x03758AE0: uint64_t(uint64_t* outLoc, int32_t context, uint32_t labelHash, uint64_t argsArr)
//   0x01517F10: void(uint64_t fieldAddr)
//   0x01517F60: void(uint64_t mgr, uint64_t fieldAddr, const uint32_t* changeType, uint32_t mode)
using FnHudCreateLocText       = std::uint64_t (*)(std::uint64_t*, std::int32_t, std::uint32_t, std::uint64_t);
using FnNotifyFieldChanged     = void (*)(std::uint64_t);
using FnNotifyFieldChangedCore = void (*)(std::uint64_t, std::uint64_t, const std::uint32_t*, std::uint32_t);

inline std::atomic<std::uint64_t> g_panelImageBase{0};

inline std::uint64_t onHudCreateLocText(std::uint64_t* outLoc, std::int32_t context,
                                        std::uint32_t labelHash, std::uint64_t argsArr);
inline void onNotifyFieldChangedCore(std::uint64_t mgr, std::uint64_t fieldAddr,
                                     const std::uint32_t* changeType, std::uint32_t mode);

inline HookSlot slots[] = {
    {"HUD::_CREATE_LOCALIZED_TEXT (inner)", Rvas1021::kHudCreateLocalizedText, Rvas1021::kPrologueHudCreateLocalizedText, reinterpret_cast<void*>(onHudCreateLocText)},
    {"UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED (core)", Rvas1021::kUiEventsNotifyFieldChangedCore, Rvas1021::kPrologueUiEventsNotifyFieldChangedCore, reinterpret_cast<void*>(onNotifyFieldChangedCore)},
};

inline thread_local ULONGLONG t_lastCmpLog = 0;
inline thread_local ULONGLONG t_lastEeLog = 0;
inline thread_local std::uint64_t t_lastNotifyAddr = 0;
inline thread_local ULONGLONG t_lastNotifyTick = 0;

// Re-entrancy guard when our hook emits native field notifications or delta LocalizedText.
inline thread_local bool t_inPanelHook = false;

// Captured boxed int32 typeInfo pointer from real engine HUD::_CREATE_LOCALIZED_TEXT(0xD22A124D) calls.
// Verified against 0x03758BB0 disassembly: allows creating 100% genuine native integer LocalizedText!
inline std::atomic<std::uint64_t> g_boxedIntTypeInfo{0};

inline std::uint64_t createNativeIntLocTextWithLabel(std::uint32_t labelHash, std::int32_t value) {
    const std::uint64_t typeInfo = g_boxedIntTypeInfo.load(std::memory_order_acquire);
    if (!slots[0].original || typeInfo == 0) return 0;

    // Exact binary-verified layout read by 0x03758BB0 + 0x014BFEE0:
    //   arr + 0x08 = len (1), arr + 0x10 = stride (8), arr + 0x28 = &boxedInt
    //   boxedInt + 0x00 = typeInfo (type_8000000B), boxedInt + 0x08 = int32 value
    struct alignas(16) FakeBoxedInt {
        std::uint64_t typeInfoPtr;
        std::int32_t  val;
        std::uint32_t pad;
    };
    struct alignas(16) FakeArgsArr {
        std::uint64_t header;
        std::uint32_t len;
        std::uint32_t pad0C;
        std::uint32_t stride;
        std::uint32_t pad14[5];
        std::uint64_t elem0;
    };
    static_assert(offsetof(FakeArgsArr, len)    == 0x08);
    static_assert(offsetof(FakeArgsArr, stride) == 0x10);
    static_assert(offsetof(FakeArgsArr, elem0)  == 0x28);
    static_assert(offsetof(FakeBoxedInt, val)   == 0x08);

    FakeBoxedInt boxed{typeInfo, value, 0};
    FakeArgsArr arr{};
    arr.len = 1;
    arr.stride = 8;
    arr.elem0 = reinterpret_cast<std::uint64_t>(&boxed);

    std::uint64_t outLoc = 0;
    const bool prev = t_inPanelHook;
    t_inPanelHook = true;
    reinterpret_cast<FnHudCreateLocText>(slots[0].original)(
        &outLoc, 0, labelHash, reinterpret_cast<std::uint64_t>(&arr));
    t_inPanelHook = prev;
    return outLoc;
}

inline std::uint64_t createNativeLabelLocText(std::uint32_t labelHash) {
    if (!slots[0].original || labelHash == 0) return 0;
    std::uint64_t outLoc = 0;
    const bool prev = t_inPanelHook;
    t_inPanelHook = true;
    reinterpret_cast<FnHudCreateLocText>(slots[0].original)(&outLoc, 0, labelHash, 0ULL);
    t_inPanelHook = prev;
    return outLoc;
}

inline std::uint64_t createNativeLoc2Args(std::uint32_t labelHash, std::uint64_t arg0, std::uint64_t arg1) {
    if (!slots[0].original || labelHash == 0 || arg0 == 0 || arg1 == 0) return 0;
    struct alignas(16) FakeArgsArr2 {
        std::uint64_t header;
        std::uint32_t len;
        std::uint32_t pad0C;
        std::uint32_t stride;
        std::uint32_t pad14[5];
        std::uint64_t elem0;
        std::uint64_t elem1;
        std::uint64_t pad38;
    };
    static_assert(offsetof(FakeArgsArr2, len)    == 0x08);
    static_assert(offsetof(FakeArgsArr2, stride) == 0x10);
    static_assert(offsetof(FakeArgsArr2, elem0)  == 0x28);
    static_assert(offsetof(FakeArgsArr2, elem1)  == 0x30);

    FakeArgsArr2 arr{};
    arr.len = 2;
    arr.stride = 8;
    arr.elem0 = arg0;
    arr.elem1 = arg1;

    std::uint64_t outLoc = 0;
    const bool prev = t_inPanelHook;
    t_inPanelHook = true;
    reinterpret_cast<FnHudCreateLocText>(slots[0].original)(
        &outLoc, 0, labelHash, reinterpret_cast<std::uint64_t>(&arr));
    t_inPanelHook = prev;
    return outLoc;
}

inline std::uint64_t prefixBagIcon(std::uint32_t blip, std::uint64_t text) {
    const auto ti = g_boxedIntTypeInfo.load();
    if (!ti || !blip || !text) return 0;
    alignas(16) std::uint64_t boxed[2]{ti, blip};
    return createNativeLoc2Args(0xFE379282u, reinterpret_cast<std::uint64_t>(boxed), text);
}

inline std::uint64_t createNativeIntLocText(std::int32_t value) {
    return createNativeIntLocTextWithLabel(GameHash::kLabelNumFormat, value);
}

inline bool isBodyConditionLabel(std::uint32_t h) {
    return h == 0xF9A660CFu || h == 0xEE73016Cu || h == 0x8EF73051u ||
           h == 0x0A17D8C5u || h == 0x3E6674FEu;
}

inline thread_local std::uint64_t t_lastC7Loc = 0;
inline thread_local std::int32_t  t_lastC7Val = 0;
// shared::6094F9 notifies panel+48 immediately before 0435AC asks about
// the tagged vehicle. The viewfinder can already be closed at this point.
struct ScannerPanel {
    std::uint64_t panel{}, header{}, seats{}, value{};
    HandleBytes entity{};
    std::uint64_t storage{}, capacity{};
    std::uint64_t detailType{};
};
inline ScannerPanel scanner{}; // protected by g_state.lock
struct SeatQuery {
    HandleBytes entity{};
    std::uint64_t at{};
    int count{};
};
inline thread_local SeatQuery t_seatQuery{};
inline thread_local std::uint64_t t_scannerSeats{};
inline std::atomic<std::uint64_t> liveHudPanel{};
inline std::atomic<unsigned> scannerTrace{};

inline bool isHudPanel(std::uint64_t panel) {
    const auto type = hooks_scooter::g_statPanelTi.load();
    return type && panel && panel != reinterpret_cast<std::uint64_t>(&hooks_scooter::g_fakePanel) &&
        weapons::field<std::uint64_t>(panel, 0) == type && weapons::field<std::uint64_t>(panel, 0x98);
}
inline void scannerHeader(const std::uint64_t* args) {
    if (!args || g_state.shopMenuOpen.load() || t_lastNotifyAddr < 0x10048 ||
        GetTickCount64() - t_lastNotifyTick > 100) return;
    const auto panel = t_lastNotifyAddr - StatPanelOffsets::kBrandTex;
    if (!isHudPanel(panel)) return;
    ScannerPanel next{};
    next.panel = panel;
    next.header = weapons::field<std::uint64_t>(panel, StatPanelOffsets::kModelLoc);
    std::memcpy(next.entity.data(), args + 1, next.entity.size());
    if (handleZero(next.entity) || !next.header) return;
    t_seatQuery = {};
    liveHudPanel = panel;
    AcquireSRWLockExclusive(&g_state.lock);
    scanner = next;
    ReleaseSRWLockExclusive(&g_state.lock);
    if (g_state.diagnostics()) scannerTrace.fetch_or(1u);
}

// 0439F7 pairs the seat query with the numeric LabelBanner on the same thread.
// The handle belongs to the displayed vehicle even when aim has since moved.
inline void scannerSeats(const Call* c) {
    t_seatQuery = {};
    t_scannerSeats = 0;
    if (!c || c->flags < 0 || !c->args || !c->result || c->args[2] != 1 ||
        *c->result == 0 || *c->result > 99 || g_state.shopMenuOpen.load() ||
        hooks_scooter::g_scooterOpen.load() || t_inPanelHook) return;
    std::memcpy(t_seatQuery.entity.data(), c->args, t_seatQuery.entity.size());
    t_seatQuery.at = GetTickCount64();
    t_seatQuery.count = int(*c->result);
}
inline void scannerSeatRow(std::uint64_t row, std::uint64_t value) {
    const auto query = t_seatQuery;
    t_seatQuery = {};
    if (handleZero(query.entity) || GetTickCount64() - query.at > 100 ||
        query.count != t_lastC7Val || !value || value != t_lastC7Loc) {
        if (g_state.diagnostics()) scannerTrace.fetch_or(2u);
        return;
    }
    auto panel = liveHudPanel.load();
    if (!isHudPanel(panel)) panel = 0;
    const auto header = weapons::field<std::uint64_t>(panel, StatPanelOffsets::kModelLoc);
    if (!panel) {
        if (g_state.diagnostics()) scannerTrace.fetch_or(4u);
        return;
    }
    const auto type=weapons::field<std::uint64_t>(row,0);
    AcquireSRWLockExclusive(&g_state.lock);
    scanner = {panel, header, row, value, query.entity, 0, 0, type};
    t_scannerSeats = row;
    ReleaseSRWLockExclusive(&g_state.lock);
    if (g_state.diagnostics()) scannerTrace.fetch_or(8u);
}
inline void clearScanner() {
    t_seatQuery = {};
    t_scannerSeats = 0;
    liveHudPanel = 0;
    scannerTrace = 0;
    AcquireSRWLockExclusive(&g_state.lock);
    scanner = {};
    ReleaseSRWLockExclusive(&g_state.lock);
}
inline thread_local std::uint64_t t_lastCondLoc = 0;
inline thread_local std::uint32_t t_lastCondHash = 0;
inline thread_local std::uint64_t t_lastTypeLoc = 0;
inline thread_local std::uint32_t t_lastTypeHash = 0;
inline bool isVehicleClassTag(std::uint32_t tag);

// Live state captured during shared::func_044960 (same thread, sequential calls).
struct RacingCapture {
    int phase = 0;               // 0=idle, 1=expecting Road, 2=expecting Off-Road
    int callsInPhase = 0;
    ULONGLONG startTick = 0;
    std::uint64_t candPanelAddr = 0; // p0 captured from &p0.f_E8 immediately before 0x00E253A3
    std::uint64_t rcAddr = 0;        // p0.f_F0 live address
    bool hasNativeDelta[2]{};
    std::int32_t score[2]{};     // [0]=Road, [1]=Off-Road
    std::uint32_t pendingComp[2]{};
    std::uint64_t pendingDeltaLoc[2]{};
};
inline thread_local RacingCapture t_rc{};

// Saved live pointers & restore snapshot for the bottom-right Service/ModShop stat_info_panel.
struct ShopPanelSnapshot {
    bool hasSnapshot = false;
    bool overwritten = false;
    std::uint64_t panelAddr = 0;
    std::uint64_t rcAddr = 0;
    std::array<std::uint64_t, 5> barAddrs{};
    std::array<StatBarData, 5> origBars{};
    RacingClassData origRc{};
    std::int32_t origRoad = 0;
    std::int32_t origOffroad = 0;
    std::int32_t origStorageCap = 0;
    std::uint32_t origCondHash = 0;
    std::uint8_t origBoostVis = 0;
    std::uint8_t origHasMake = 0;
    std::uint64_t origMakeLoc = 0;
    std::uint64_t origModelLoc = 0;
    std::uint64_t origBrandTex = 0;
};

struct StorageCapEntry {
    std::uint64_t modelHash64 = 0;
    std::int32_t  capacity = 0;
};

struct TypeTagEntry {
    std::uint64_t modelHash64 = 0;
    std::uint32_t typeHash = 0;
};

struct PendingOffroadInject {
    bool pending = false;
    std::uint64_t rcAddr = 0;
    std::uint32_t compType = 0;
    std::uint64_t deltaLoc = 0;
};

struct LiveBarTracker {
    SRWLOCK lock = SRWLOCK_INIT;
    std::array<std::uint64_t, 5> barAddrs{};
    std::array<float, 5> barVals{};
    std::uint64_t lastRcAddr = 0;
    ShopPanelSnapshot shop{};
    PendingOffroadInject offroadInject{};
    std::array<StorageCapEntry, 256> storageCaps{};
    std::size_t storageCapNext = 0;
    std::array<TypeTagEntry, 256> typeTags{};
    std::size_t typeTagNext = 0;
};
inline LiveBarTracker g_tracker{};

inline void cacheTypeTag(std::uint64_t modelHash64, std::uint32_t typeHash) {
    if (modelHash64 == 0 || typeHash == 0 || !isVehicleClassTag(typeHash)) return;
    AcquireSRWLockExclusive(&g_tracker.lock);
    for (auto& e : g_tracker.typeTags) {
        if (e.modelHash64 == modelHash64) {
            e.typeHash = typeHash;
            ReleaseSRWLockExclusive(&g_tracker.lock);
            return;
        }
    }
    auto& slot = g_tracker.typeTags[g_tracker.typeTagNext % g_tracker.typeTags.size()];
    slot.modelHash64 = modelHash64;
    slot.typeHash = typeHash;
    ++g_tracker.typeTagNext;
    ReleaseSRWLockExclusive(&g_tracker.lock);
}

inline std::uint32_t lookupTypeTag(std::uint64_t modelHash64) {
    if (modelHash64 == 0) return 0;
    AcquireSRWLockShared(&g_tracker.lock);
    std::uint32_t res = 0;
    for (const auto& e : g_tracker.typeTags) {
        if (e.modelHash64 == modelHash64) {
            res = e.typeHash;
            break;
        }
    }
    ReleaseSRWLockShared(&g_tracker.lock);
    return res;
}

// Read the genuine vehicle class tag (SUV / Pickup / Muscle / Lowrider / etc.) directly from a live
// vehicle entity's 160-bit tag bitset ([vehExt + 0x680] -> 0x032EBDC0), matching VEHICLE::_GET_ALL_VEHICLE_TAGS.
inline std::uint32_t queryEntityTypeTag(const HandleBytes& vehHandle) {
    if (handleZero(vehHandle)) return 0;
    const std::uint64_t imgBase = ws::hooks_scooter::g_imageBase.load(std::memory_order_acquire);
    if (imgBase == 0) return 0;

    using FnResolveEntity = std::uint64_t (*)(const HandleBytes*);
    using FnGetVehExt     = std::uint64_t (*)(std::uint32_t);
    using FnExtractTags   = void (*)(std::uint64_t bitsetAddr, void* outVec);
    using FnFreeTags      = void (*)(std::uint64_t ptr);

    const std::uint64_t ent = reinterpret_cast<FnResolveEntity>(imgBase + Rvas1021::kResolveEntity)(&vehHandle);
    if (!isCanonicalAddr(ent, 0xA0)) return 0;
    std::uint32_t extIdx = 0;
    if (!readVal(ent + 0x9CULL, extIdx) || extIdx == 0) return 0;
    const std::uint64_t vehExt = reinterpret_cast<FnGetVehExt>(imgBase + Rvas1021::kGetVehExt)(extIdx);
    if (!isCanonicalAddr(vehExt, 0x698)) return 0;

    struct alignas(16) TagVec {
        std::uint32_t cap = 0;
        std::uint32_t count = 0;
        std::uint64_t ptr = 0;
    };
    TagVec vec{};
    reinterpret_cast<FnExtractTags>(imgBase + Rvas1021::kExtractVehTags)(vehExt + 0x680ULL, &vec);

    std::uint32_t matched = 0;
    if (vec.ptr != 0 && vec.count > 0 && vec.count <= 160 &&
        isCanonicalAddr(vec.ptr, static_cast<std::size_t>(vec.count) * 4)) {
        for (std::uint32_t i = 0; i < vec.count; ++i) {
            std::uint32_t tag = 0;
            if (!readVal(vec.ptr + static_cast<std::uint64_t>(i) * 4ULL, tag)) break;
            if (isVehicleClassTag(tag)) {
                matched = tag;
                break;
            }
        }
    }
    if (vec.ptr != 0) {
        reinterpret_cast<FnFreeTags>(imgBase + Rvas1021::kFreeVehTags)(vec.ptr);
    }
    return matched;
}

inline void cacheStorageCap(std::uint64_t modelHash64, std::int32_t cap) {
    if (modelHash64 == 0 || cap <= 0 || cap > 99) return;
    AcquireSRWLockExclusive(&g_tracker.lock);
    for (auto& e : g_tracker.storageCaps) {
        if (e.modelHash64 == modelHash64) {
            e.capacity = cap;
            ReleaseSRWLockExclusive(&g_tracker.lock);
            return;
        }
    }
    auto& slot = g_tracker.storageCaps[g_tracker.storageCapNext % g_tracker.storageCaps.size()];
    slot.modelHash64 = modelHash64;
    slot.capacity = cap;
    ++g_tracker.storageCapNext;
    ReleaseSRWLockExclusive(&g_tracker.lock);
}

inline std::int32_t lookupStorageCap(std::uint64_t modelHash64) {
    if (modelHash64 == 0) return 0;
    AcquireSRWLockShared(&g_tracker.lock);
    std::int32_t res = 0;
    for (const auto& e : g_tracker.storageCaps) {
        if (e.modelHash64 == modelHash64) {
            res = e.capacity;
            break;
        }
    }
    ReleaseSRWLockShared(&g_tracker.lock);
    return res;
}

inline bool hasShopSnapshot() {
    AcquireSRWLockShared(&g_tracker.lock);
    const bool ready = g_tracker.shop.hasSnapshot;
    ReleaseSRWLockShared(&g_tracker.lock);
    return ready;
}

inline void notifyFieldDirect(std::uint64_t fieldAddr) {
    const std::uint64_t imgBase = g_panelImageBase.load(std::memory_order_acquire);
    if (imgBase == 0 || !isValidUserAddr(fieldAddr, 1)) return;
    const bool prev = t_inPanelHook;
    t_inPanelHook = true;
    reinterpret_cast<FnNotifyFieldChanged>(imgBase + Rvas1021::kUiEventsNotifyFieldChanged)(fieldAddr);
    t_inPanelHook = prev;
}

inline void flushPendingOffroad() {
    PendingOffroadInject cmd{};
    AcquireSRWLockExclusive(&g_tracker.lock);
    if (g_tracker.offroadInject.pending) {
        cmd = g_tracker.offroadInject;
        g_tracker.offroadInject.pending = false;
    }
    ReleaseSRWLockExclusive(&g_tracker.lock);

    if (!cmd.pending || !isCanonicalAddr(cmd.rcAddr, sizeof(RacingClassData))) return;
    std::uint32_t curComp = 0;
    if (readVal(cmd.rcAddr + offsetof(RacingClassData, secondaryCompType), curComp) && curComp == 0) {
        writeVal<std::uint32_t>(cmd.rcAddr + offsetof(RacingClassData, secondaryCompType), cmd.compType);
        writeVal<std::uint64_t>(cmd.rcAddr + offsetof(RacingClassData, secondaryDeltaLoc), cmd.deltaLoc);
        notifyFieldDirect(cmd.rcAddr + offsetof(RacingClassData, secondaryCompType));
        notifyFieldDirect(cmd.rcAddr + offsetof(RacingClassData, secondaryDeltaLoc));
    }
}

inline void notifyFieldViaHost(const vise_host_api_v1*, std::uint64_t fieldAddr) {
    // Call inner UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED (0x01517F10) directly instead of
    // invoking the VISE-detoured script wrapper (0x044CC9A0), avoiding script-heap trampoline faults.
    notifyFieldDirect(fieldAddr);
}

inline int quantizeBar10(float v) {
    if (!std::isfinite(v)) return 0;
    if (v < 0.0f) v = 0.0f;
    if (v > 10.0f) v = 10.0f;
    return static_cast<int>(std::lround(v * 10.0f));
}

inline void writeBarComparison(std::uint64_t barAddr, float target, float base, bool doCompare,
                               bool useHost, const vise_host_api_v1* api) {
    if (!isCanonicalAddr(barAddr, sizeof(StatBarData))) return;
    const int t10 = quantizeBar10(target);
    const int b10 = doCompare ? quantizeBar10(base) : t10;
    const int d10 = t10 - b10;

    const float fBase   = static_cast<float>(b10) / 10.0f;
    const float fTarget = static_cast<float>(t10) / 10.0f;
    const float fDelta  = static_cast<float>(d10) / 10.0f;
    const std::int32_t compState = (d10 > 0) ? 0 : (d10 < 0 ? 1 : -1);

    writeVal<std::uint8_t>(barAddr + offsetof(StatBarData, showBar), 1);
    writeVal<float>(barAddr + offsetof(StatBarData, baseVal), fBase);
    writeVal<float>(barAddr + offsetof(StatBarData, targetVal), fTarget);
    writeVal<float>(barAddr + offsetof(StatBarData, value), fTarget);
    writeVal<float>(barAddr + offsetof(StatBarData, delta), fDelta);
    writeVal<std::int32_t>(barAddr + offsetof(StatBarData, compState), compState);

    auto notify = [&](std::size_t off) {
        if (useHost) notifyFieldViaHost(api, barAddr + off);
        else notifyFieldDirect(barAddr + off);
    };
    notify(offsetof(StatBarData, showBar));
    notify(offsetof(StatBarData, baseVal));
    notify(offsetof(StatBarData, targetVal));
    notify(offsetof(StatBarData, value));
    notify(offsetof(StatBarData, delta));
    notify(offsetof(StatBarData, compState));
}

// Intercept inner HUD::_CREATE_LOCALIZED_TEXT (0x03758AE0) to capture live Road & Off-Road
// ratings and synthesize genuine engine-allocated LocalizedText deltas for _labelRacingClass.
inline std::uint64_t onHudCreateLocText(std::uint64_t* outLoc, std::int32_t context,
                                        std::uint32_t labelHash, std::uint64_t argsArr) {
    const auto orig = reinterpret_cast<FnHudCreateLocText>(slots[0].original);
    if (t_inPanelHook || !outLoc) {
        return orig(outLoc, context, labelHash, argsArr);
    }

    const ULONGLONG now = GetTickCount64();

    if (hotel::picker::vehicleLabel(labelHash)) {
        const auto result = orig(outLoc, context, labelHash, argsArr);
        hotel::picker::localized(labelHash, *outLoc);
        return result;
    }

    // Capture boxed int32 typeInfo (type_8000000B) from ANY localized text call with an int arg
    // so createNativeIntLocText() works immediately at boot (before any WAiNK scan).
    if (g_boxedIntTypeInfo.load(std::memory_order_relaxed) == 0 && argsArr != 0) {
        std::uint64_t va = 0;
        std::int32_t v = 0;
        if (findBoxedInt32Addr(argsArr, va, v) && va >= 0x10008ULL) {
            std::uint64_t ti = 0;
            if (readVal(va - 0x08ULL, ti) && isCanonicalAddr(ti, 0x20)) {
                g_boxedIntTypeInfo.store(ti, std::memory_order_release);
            }
        }
    }

    if (labelHash == bags::kTooltip && g_state.diagnostics()) bags::observeMap(argsArr);

    if (labelHash == GameHash::kMagFormat) {
        std::uint64_t addr{};
        std::int32_t value{};
        const bool ok = findBoxedInt32Addr(argsArr, addr, value);
        const auto result = orig(outLoc, context, labelHash, argsArr);
        if (ok && *outLoc) weapons::observeMagText(*outLoc, value);
        return result;
    }

    if (labelHash == GameHash::kLabelRacingClass) {
        t_rc = {};
        t_rc.phase = 1;
        t_rc.startTick = now;
        // shared::func_044960 (L12894-12898) ALWAYS notifies &p0.f_E8 right before HUD::_CREATE_LOCALIZED_TEXT(0x00E253A3)!
        if (t_lastNotifyAddr >= 0x100E8ULL && now <= t_lastNotifyTick + 15ULL) {
            const std::uint64_t candP0 = t_lastNotifyAddr - StatPanelOffsets::kShowRacingClass;
            if (isCanonicalAddr(candP0, 0xF8)) {
                t_rc.candPanelAddr = candP0;
            }
        }
        return orig(outLoc, context, labelHash, argsArr);
    }

    if (labelHash == GameHash::kLabelNumFormat && t_rc.phase >= 1 && t_rc.phase <= 2 &&
        now <= t_rc.startTick + 80ULL) {
        const int idx = t_rc.phase - 1;
        ++t_rc.callsInPhase;

        std::uint64_t valAddr = 0;
        std::int32_t val = 0;
        const bool gotInt = findBoxedInt32Addr(argsArr, valAddr, val);
        if (gotInt && g_boxedIntTypeInfo.load(std::memory_order_relaxed) == 0 && valAddr >= 0x10008ULL) {
            std::uint64_t ti = 0;
            if (readVal(valAddr - 0x08ULL, ti) && isCanonicalAddr(ti, 0x20)) {
                g_boxedIntTypeInfo.store(ti, std::memory_order_release);
            }
        }

        const std::uint64_t ret = orig(outLoc, context, labelHash, argsArr);

        if (!gotInt) return ret;

        // If func_041716 called 0xD22A124D twice in the same phase, vanilla already computed a
        // ModShop upgrade delta (call 1 = absDelta, call 2 = score); do not override it.
        if (t_rc.callsInPhase >= 2) {
            t_rc.hasNativeDelta[idx] = true;
            t_rc.score[idx] = val;
            t_rc.pendingComp[idx] = 0;
            t_rc.pendingDeltaLoc[idx] = 0;
            g_state.inStorageTab.store(false, std::memory_order_relaxed);
            return ret;
        }

        t_rc.score[idx] = val;

        const Config cfg = g_state.getConfig();
        const BaselineState base = g_state.getBaseline();
        const bool inShop = g_state.shopMenuOpen.load(std::memory_order_relaxed);
        const bool sameBase = g_state.isFocusSameAsBaseline();

        if (g_state.diagnostics() && idx == 0 && now > t_lastCmpLog + 1000ULL) {
            t_lastCmpLog = now;
            char msg[192]{};
            std::snprintf(msg, sizeof(msg),
                          "[WAiNK Scanner] racing[0] seen: val=%d baseValid=%d baseRoad=%d inShop=%d sameBase=%d",
                          val, base.valid ? 1 : 0, base.road, inShop ? 1 : 0, sameBase ? 1 : 0);
            g_state.diagLog(msg);
        }

        // Inject comparison deltas in WAiNK (WAiNK runs via context 0xAF1BD607, NOT UiCameraApp).
        // Never inject bogus deltas onto the player's own baseline vehicle or inside ModShop.
        if (cfg.compareRacingClass && base.valid && !inShop && !sameBase) {
            const std::int32_t baseScore = (idx == 0) ? base.road : base.offroad;
            if (baseScore > 0 && val > 0 && val != baseScore && writable(valAddr, sizeof(std::int32_t))) {
                const std::int32_t delta = val - baseScore;
                const std::int32_t absDelta = (delta > 0) ? delta : -delta;
                const std::uint32_t compType = (delta > 0) ? 1u : 2u;

                std::uint64_t deltaRes = 0;
                t_inPanelHook = true;
                writeVal<std::int32_t>(valAddr, absDelta);
                orig(&deltaRes, context, labelHash, argsArr);
                writeVal<std::int32_t>(valAddr, val);
                t_inPanelHook = false;

                if (deltaRes != 0) {
                    t_rc.pendingComp[idx] = compType;
                    t_rc.pendingDeltaLoc[idx] = deltaRes;
                    if (g_state.diagnostics() && now > t_lastCmpLog + 1000ULL) {
                        t_lastCmpLog = now;
                        char msg[160]{};
                        std::snprintf(msg, sizeof(msg),
                                      "[WAiNK Scanner] cmp racing[%d]: val=%d base=%d delta=%+d comp=%u",
                                      idx, val, baseScore, delta, compType);
                        g_state.diagLog(msg);
                    }
                }
            }
        }
        return ret;
    }

    if (labelHash == 0xC777F9C9u) {
        std::uint64_t valAddr = 0;
        std::int32_t val = 0;
        const bool gotInt = findBoxedInt32Addr(argsArr, valAddr, val);
        if (gotInt && g_boxedIntTypeInfo.load(std::memory_order_relaxed) == 0 && valAddr >= 0x10008ULL) {
            std::uint64_t ti = 0;
            if (readVal(valAddr - 0x08ULL, ti) && isCanonicalAddr(ti, 0x20)) {
                g_boxedIntTypeInfo.store(ti, std::memory_order_release);
            }
        }
        const std::uint64_t ret = orig(outLoc, context, labelHash, argsArr);
        if (gotInt && *outLoc != 0) {
            t_lastC7Loc = *outLoc;
            t_lastC7Val = val;
        }
        return ret;
    }

    if (isBodyConditionLabel(labelHash)) {
        const std::uint64_t ret = orig(outLoc, context, labelHash, argsArr);
        if (*outLoc != 0) {
            t_lastCondLoc = *outLoc;
            t_lastCondHash = labelHash;
        }
        return ret;
    }

    if (isVehicleClassTag(labelHash)) {
        const std::uint64_t ret = orig(outLoc, context, labelHash, argsArr);
        if (*outLoc != 0) {
            t_lastTypeLoc = *outLoc;
            t_lastTypeHash = labelHash;
        }
        return ret;
    }

    const auto result=orig(outLoc, context, labelHash, argsArr);
    if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) weapons::observeShopTitle(*outLoc,labelHash);
    return result;
}

// Intercept core UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED callee (0x01517F60) to:
//   (a) track & natively compare all 5 stat bars (type_7476FE65D0323C89),
//   (b) track & inject Road/Off-Road comparison arrows/deltas into _labelRacingClass (p0.f_F0),
//   (c) capture the Service/ModShop stat_info_panel baseline snapshot for the Storage tab (0x79EE712B),
//   (d) emit live tuned vehicle stats to Luau for Fleet Cache & Baseline tracking.
inline void onNotifyFieldChangedCore(std::uint64_t mgr, std::uint64_t fieldAddr,
                                     const std::uint32_t* changeType, std::uint32_t mode) {
    const auto orig = reinterpret_cast<FnNotifyFieldChangedCore>(slots[1].original);
    orig(mgr, fieldAddr, changeType, mode);
    if (t_inPanelHook || mode != 2u || !changeType || !isValidUserAddr(fieldAddr, 1)) return;
    // Filter strictly to script UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED calls (0x01517F10 passes
    // changeType = 0x3E97B7D7). Rejects 90+ unrelated C++ UI-thread callers (0x18872D8F).
    if (!isCanonicalAddr(reinterpret_cast<std::uintptr_t>(changeType), sizeof(std::uint32_t)) ||
        *changeType != GameHash::kUiNotifyScriptChangeType) {
        return;
    }
    // shared::0D412A / 6315BF emit pageCount, showPageSwitch, then
    // 647C09 emits showRacingClass for this same panel. Reacquire after VM moves.
    if (fieldAddr > 0x100E8 && fieldAddr == t_lastNotifyAddr + (0xE8 - 9) &&
        !g_state.shopMenuOpen.load() && isHudPanel(fieldAddr - 0xE8)) {
        liveHudPanel = fieldAddr - 0xE8;
        t_scannerSeats = 0;
        AcquireSRWLockExclusive(&g_state.lock);
        scanner.seats = scanner.value = scanner.storage = scanner.capacity = 0;
        ReleaseSRWLockExclusive(&g_state.lock);
    }
    if (fieldAddr>0x100E5 && g_state.shopMenuOpen.load(std::memory_order_relaxed)) {
        // Standalone inspections don't necessarily emit the E4/E5 pair.
        // 837F5D writes panel.f_30 immediately before menu.f_20.
        if ((fieldAddr&7)==5) weapons::observeShopMenu(fieldAddr-0xE5);
        else if ((fieldAddr&7)==4) weapons::observeShopMenu(fieldAddr-0xE4);
        else if (!(fieldAddr&7) && t_lastNotifyAddr==weapons::liveShopPanel.load()+0x30)
            weapons::observeShopMenu(fieldAddr-0x20);
    }
    t_lastNotifyAddr = fieldAddr;
    t_lastNotifyTick = GetTickCount64();
    const auto hud = liveHudPanel.load();
    if (hud && fieldAddr==hud+StatPanelOffsets::kModelLoc &&
        !weapons::field<std::uint64_t>(hud,StatPanelOffsets::kModelLoc)) {
        AcquireSRWLockExclusive(&g_state.lock);
        scanner = {};
        ReleaseSRWLockExclusive(&g_state.lock);
        t_scannerSeats = 0;
    }

    // Track shop_controller_menu list focus changes: shared::func_846456 (L536771) unconditionally
    // notifies &(shopMenuPtr->f_F8)->f_EE (2-byte aligned!) right before calling func_85BFD7 -> _GET_ITEM_VARIANT!
    if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) {
        std::uint64_t listPtr = g_state.shopListPanelPtr.load(std::memory_order_relaxed);
        if (listPtr == 0) {
            const std::uint64_t smPtr = g_state.shopMenuPtr.load(std::memory_order_relaxed);
            std::uint64_t cand = 0;
            if (isCanonicalAddr(smPtr, 0x100) && readVal(smPtr + 0xF8, cand) && isCanonicalAddr(cand, 0xF0)) {
                g_state.shopListPanelPtr.store(cand, std::memory_order_relaxed);
                listPtr = cand;
                if (g_state.diagnostics()) {
                    char msg[160]{};
                    std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] shop listPtr resolved lazily: 0x%llX",
                                  static_cast<unsigned long long>(cand));
                    g_state.diagLog(msg);
                }
            }
        }
        if (listPtr != 0 && fieldAddr == listPtr + 0xEEULL) {
            const ULONGLONG nowEe = GetTickCount64();
            // Arm timeout restore on EVERY f_F8+0xEE notification (shared::func_846456 L536771):
            // if a stored vehicle is focused, onVehItemVariant cancels this within <1ms;
            // if "Пусто", garage header, or tab switch, flushShopFocusTimeout restores the current bay car!
            g_state.shopFocusArmTick.store(nowEe, std::memory_order_relaxed);
            weapons::onShopFocusChange(false);
            if (g_state.diagnostics() && nowEe > t_lastEeLog + 500ULL) {
                std::uint8_t eeVal = 0;
                readVal(fieldAddr, eeVal);
                t_lastEeLog = nowEe;
                char emsg[96]{};
                std::snprintf(emsg, sizeof(emsg), "[WAiNK Scanner] shop list f_F8+0xEE val=%u", eeVal);
                g_state.diagLog(emsg);
            }
            return;
        }
        // Tab switch ("Услуги" <-> "На хранении"): shared::Method_12 notifies &shopMenuPtr->f_D8.
        // Immediately restore bay vehicle and do NOT arm shopFocusArmTick so the tab's list-build
        // loop cannot latch onto the first/last vehicle in the newly built list!
        const std::uint64_t smPtr = g_state.shopMenuPtr.load(std::memory_order_relaxed);
        if (smPtr != 0 && fieldAddr == smPtr + 0xD8ULL) {
            g_state.shopFocusArmTick.store(0ULL, std::memory_order_relaxed);
            weapons::onShopFocusChange(true);
            if (g_state.inStorageTab.exchange(false, std::memory_order_relaxed)) {
                g_state.shopReapplyTicks.store(0, std::memory_order_relaxed);
                g_state.pushEvent("ws:ui:shop_focus", R"({"tabStorage":false,"focusIdx":-4,"itemHash":0,"modelHex":""})");
            }
            return;
        }
        // Pay 'n' Spray: remap 3-dot page indicator (f_10=3, f_C=1/2) to clean 2-dot indicator (f_10=2, f_C=0/1)
        // matching our auto-skip of the empty collapsed 3rd page (f_30 == 2).
        // Also track compacted 2-page weapon stat_info_panel pointers on f_10==2 without hot-path overhead.
        const std::uint64_t spPtr = g_state.shopStatPanelPtr.load(std::memory_order_relaxed);
        if ((fieldAddr % 4ULL) == 0) {
            if (spPtr != 0 && (fieldAddr == spPtr + 0x0CULL || fieldAddr == spPtr + 0x10ULL)) {
                std::int32_t f10 = 0;
                if (g_state.getConfig().enabled && readVal(spPtr + 0x10ULL, f10) && f10 == 3) {
                    std::int32_t fC = -1;
                    if (readVal(spPtr + 0x0CULL, fC) && (fC == 1 || fC == 2)) {
                        writeVal<std::int32_t>(spPtr + 0x0CULL, fC - 1);
                        notifyFieldDirect(spPtr + 0x0CULL);
                    }
                    writeVal<std::int32_t>(spPtr + 0x10ULL, 2);
                    notifyFieldDirect(spPtr + 0x10ULL);
                }
            } else if (fieldAddr >= 0x10010ULL && !weapons::hasValidShopPanel()) {
                weapons::observeShopPanelCount(fieldAddr);
            }
        }
        // Detect empty personal/garage slot "Пусто" (shared::func_9AC870 L487016 writes 0x187B491C & notifies!)
        if (g_state.inStorageTab.load(std::memory_order_relaxed) && (fieldAddr % 4ULL) == 0) {
            std::uint32_t val32 = 0;
            if (readVal(fieldAddr, val32) && val32 == 0x187B491Cu) {
                g_state.inStorageTab.store(false, std::memory_order_relaxed);
                g_state.shopReapplyTicks.store(0, std::memory_order_relaxed);
                g_state.pushEvent("ws:ui:shop_focus", R"({"tabStorage":false,"focusIdx":-3,"itemHash":0,"modelHex":""})");
                return;
            }
            // Detect R3 page switch or header overwrite on stat_info_panel while a stored car is focused:
            // re-apply the selected stored car on the next 2 ticks so both pages stay consistent!
            if (spPtr != 0 &&
                (fieldAddr == spPtr + 0x0CULL || fieldAddr == spPtr + 0x40ULL || fieldAddr == spPtr + 0x90ULL)) {
                g_state.shopReapplyTicks.store(2, std::memory_order_relaxed);
            }
        }
    }

    if ((fieldAddr % 4ULL) != 0) return;
    hooks_scooter::onFieldChangedScooter(fieldAddr);

    // UiCameraApp.f_30 is the viewfinder, not the lifetime of the camera session.
    // Handles RAGE VM GC compaction by matching cameraAppTi when cameraAppPtr moved.
    const std::uint64_t camPtr = g_state.cameraAppPtr.load(std::memory_order_relaxed);
    const std::uint64_t camTi  = g_state.cameraAppTi.load(std::memory_order_relaxed);
    // func_018D51 publishes progress=1.0, state=2 independently of viewfinder visibility.
    if (camPtr && fieldAddr == camPtr + 0xB0ULL && g_state.diagnostics()) {
        std::uint32_t state = 0;
        float progress = 0.0f;
        if (readVal(fieldAddr, state) && state == 2 && readVal(camPtr + 0xACULL, progress) && progress == 1.0f)
            g_state.diagLog("[WAiNK Scanner] scan progress=100% (f_AC=1 f_B0=2)");
    }
    bool isCamF30 = (camPtr != 0 && fieldAddr == camPtr + 0x30ULL);
    std::uint64_t resolvedCamPtr = camPtr;
    if (!isCamF30 && camPtr != 0 && camTi != 0 && fieldAddr >= 0x10030ULL && (fieldAddr & 7ULL) == 0) {
        std::uint64_t candTi = 0;
        if (readVal(fieldAddr - 0x30ULL, candTi) && candTi == camTi) {
            resolvedCamPtr = fieldAddr - 0x30ULL;
            g_state.cameraAppPtr.store(resolvedCamPtr, std::memory_order_relaxed);
            isCamF30 = true;
        }
    }
    if (isCamF30) {
        std::uint8_t vis = 0;
        if (!readVal(fieldAddr, vis)) return;
        // gamemodes func_1BBE8E sets progress to 100 and hides f_30. Dropping the
        // vehicle bypass here makes the next camera update call Method_7 before
        // func_018D51 can commit the scan. Actual close is handled by unregister,
        // shop entry or the Luau cancel/flag fallback.
        if (vis == 0) {
            if (g_state.cameraAppOpen.load(std::memory_order_relaxed))
                g_state.diagLog("[WAiNK Scanner] scan result: viewfinder hidden, camera retained");
            return;
        }
        if (!g_state.cameraAppOpen.exchange(true, std::memory_order_relaxed)) {
            g_state.diagLog("[WAiNK Scanner] UiCameraApp active=1 (f_30)");
            char ev[96]{};
            std::snprintf(ev, sizeof(ev), R"({"screen":"camera","open":true,"ptr":"0x%llX"})",
                          static_cast<unsigned long long>(resolvedCamPtr));
            g_state.pushEvent("ws:ui:screen", ev);
        }
        return;
    }

    // --- Part A0: Capture real Page 2 Storage Capacity (both Pay 'n' Spray AND WAiNK!) & Body Condition ---
    // Note: Our own updateDetailPageRows runs with t_inPanelHook=true, so any live Method_22(1) / func_043AF8
    // notification is genuine engine data that we cache persistently to disk via ws:panel:storage_cap!
    if (fieldAddr >= 0x10020ULL) {
        const std::uint64_t rowAddr = fieldAddr - 0x20ULL;
        std::uint32_t rowLbl = 0;
        std::uint64_t rowVal = 0;
        if (readVal(rowAddr + 0x08ULL, rowLbl) && readVal(rowAddr + 0x20ULL, rowVal) && rowVal != 0) {
            const bool inShopNow = g_state.shopMenuOpen.load(std::memory_order_relaxed);
            if (!inShopNow && rowLbl == 0x8FD61782u) scannerSeatRow(rowAddr, rowVal);
            if (!inShopNow && rowLbl == 0xD514BF5Eu && t_scannerSeats && rowVal == t_lastC7Loc) {
                AcquireSRWLockExclusive(&g_state.lock);
                if (scanner.seats == t_scannerSeats) {
                    scanner.storage = rowAddr;
                    scanner.capacity = rowVal;
                    if (g_state.diagnostics()) scannerTrace.fetch_or(16u);
                }
                ReleaseSRWLockExclusive(&g_state.lock);
                t_scannerSeats = 0;
            }
            if (rowLbl == 0xD514BF5Eu && rowVal == t_lastC7Loc && t_lastC7Val > 0 && t_lastC7Val <= 99) {
                if (inShopNow) {
                    AcquireSRWLockExclusive(&g_tracker.lock);
                    g_tracker.shop.origStorageCap = t_lastC7Val;
                    ReleaseSRWLockExclusive(&g_tracker.lock);
                    const BaselineState b = g_state.getBaseline();
                    if (b.baselineModel != 0) {
                        cacheStorageCap(b.baselineModel, t_lastC7Val);
                        char ev[128]{};
                        std::snprintf(ev, sizeof(ev), R"({"src":"shop","cap":%d,"modelHex":"%016llX"})",
                                      t_lastC7Val, static_cast<unsigned long long>(b.baselineModel));
                        g_state.pushEvent("ws:panel:storage_cap", ev);
                    }
                } else {
                    HandleBytes focus{};
                    ULONGLONG fTick = 0;
                    AcquireSRWLockShared(&g_state.lock);
                    focus = g_state.lastFocusVeh;
                    fTick = g_state.lastFocusTick;
                    ReleaseSRWLockShared(&g_state.lock);
                    if (!handleZero(focus) && GetTickCount64() <= fTick + 5000ULL) {
                        char fhex[33]{};
                        formatHexBytes16(focus, fhex);
                        char ev[128]{};
                        std::snprintf(ev, sizeof(ev), R"({"src":"waink","cap":%d,"focusHex":"%s"})",
                                      t_lastC7Val, fhex);
                        g_state.pushEvent("ws:panel:storage_cap", ev);
                    }
                }
            } else if (rowLbl == 0x8009F4BAu && rowVal == t_lastTypeLoc && t_lastTypeHash != 0) {
                if (inShopNow) {
                    const BaselineState b = g_state.getBaseline();
                    if (b.baselineModel != 0) {
                        cacheTypeTag(b.baselineModel, t_lastTypeHash);
                        char ev[128]{};
                        std::snprintf(ev, sizeof(ev), R"({"src":"shop","typeHash":%u,"modelHex":"%016llX"})",
                                      t_lastTypeHash, static_cast<unsigned long long>(b.baselineModel));
                        g_state.pushEvent("ws:panel:type_tag", ev);
                    }
                } else {
                    HandleBytes focus{};
                    ULONGLONG fTick = 0;
                    AcquireSRWLockShared(&g_state.lock);
                    focus = g_state.lastFocusVeh;
                    fTick = g_state.lastFocusTick;
                    ReleaseSRWLockShared(&g_state.lock);
                    if (!handleZero(focus) && GetTickCount64() <= fTick + 5000ULL) {
                        char fhex[33]{};
                        formatHexBytes16(focus, fhex);
                        char ev[128]{};
                        std::snprintf(ev, sizeof(ev), R"({"src":"waink","typeHash":%u,"focusHex":"%s"})",
                                      t_lastTypeHash, fhex);
                        g_state.pushEvent("ws:panel:type_tag", ev);
                    }
                }
            } else if (inShopNow && rowLbl == 0x74B4D565u && rowVal == t_lastCondLoc && t_lastCondHash != 0) {
                AcquireSRWLockExclusive(&g_tracker.lock);
                g_tracker.shop.origCondHash = t_lastCondHash;
                ReleaseSRWLockExclusive(&g_tracker.lock);
            }
        }
    }

    // Also capture Page 2 DetailRow typeInfo (type_139BF5C754FA8099) during WAiNK / Pay 'n' Spray
    if (fieldAddr >= 0x10020ULL) {
        const std::uint64_t rowAddr = fieldAddr - 0x20ULL;
        std::uint32_t lbl = 0;
        if (readVal(rowAddr + 0x08ULL, lbl) &&
            (lbl == 0x8009F4BAu || lbl == 0xE4C7375Au || lbl == 0x8FD61782u || lbl == 0xD514BF5Eu)) {
            hooks_scooter::onDetailRowSeen(rowAddr);
        }
    }

    // --- Part A: Check if this notification is &bar->targetVal (+0x20) of one of the 5 stat bars ---
    if (fieldAddr >= 0x10020ULL) {
        const std::uint64_t barAddr = fieldAddr - offsetof(StatBarData, targetVal);
        StatBarData bar{};
        if (readVal(barAddr, bar)) {
            weapons::observeRow(barAddr, bar);
            const int idx = GameHash::statIndex(bar.labelHash);
            if (idx >= 0 && validStatBar(bar)) {
                // Note: in Pay 'n' Spray (shared L247437), targetVal (+0x20) is written BEFORE value (+0x10)!
                // Using targetVal ensures we never capture 0.0f before value is written two instructions later.
                const float liveVal = (bar.targetVal > 0.0f) ? bar.targetVal : bar.value;
                StatBarData snapBar = bar;
                snapBar.value = liveVal;

                const bool inShop = g_state.shopMenuOpen.load(std::memory_order_relaxed);
                const bool inStorage = g_state.inStorageTab.load(std::memory_order_relaxed);
                hooks_scooter::onBarTypeSeen(barAddr, 0ULL);

                AcquireSRWLockExclusive(&g_tracker.lock);
                g_tracker.barAddrs[static_cast<std::size_t>(idx)] = barAddr;
                g_tracker.barVals[static_cast<std::size_t>(idx)] = liveVal;
                if (inShop && !inStorage && !g_tracker.shop.overwritten && bar.compState == -1) {
                    g_tracker.shop.barAddrs[static_cast<std::size_t>(idx)] = barAddr;
                    g_tracker.shop.origBars[static_cast<std::size_t>(idx)] = snapBar;
                }
                ReleaseSRWLockExclusive(&g_tracker.lock);

                // Inject native 5-bar green/red comparison in WAiNK!
                // Note: WAiNK uses context 0xAF1BD607 (not UiCameraApp), so gate on !inShop + !isFocusSameAsBaseline.
                const Config cfg = g_state.getConfig();
                if (!inShop && cfg.compareStatBars &&
                    bar.compState == -1 && std::fabs(bar.delta) < 1e-4f &&
                    !g_state.isFocusSameAsBaseline()) {
                    const BaselineState base = g_state.getBaseline();
                    if (base.valid) {
                        const float bVal = base.bars[static_cast<std::size_t>(idx)];
                        if (bVal > 0.0f || base.road > 0) {
                            writeBarComparison(barAddr, liveVal, bVal, true, false, nullptr);
                        }
                    }
                }
                return;
            }
        }
    }

    // --- Part B: Track _labelRacingClass (p0.f_F0) during func_044960 ---
    // Note: In shared::func_044960 (L12927 & L12978), primaryValLoc (+0x18) and secondaryValLoc (+0x40)
    // ALWAYS fire notify (whereas primaryDeltaLoc/secondaryDeltaLoc are skipped when delta == 0!).
    const ULONGLONG now = GetTickCount64();
    if (t_rc.phase == 0 || now > t_rc.startTick + 120ULL) return;

    // 1) Road primaryValLoc (+0x18, L12927): anchor rcAddr and advance to phase 2 (Off-Road)
    if (t_rc.phase == 1 && t_rc.rcAddr == 0 && fieldAddr >= 0x10018ULL) {
        const std::uint64_t candRc = fieldAddr - offsetof(RacingClassData, primaryValLoc);
        RacingClassData rc{};
        if (readVal(candRc, rc) && rc.labelLoc != 0 && rc.primaryValLoc != 0 && rc.primaryIcon == 0) {
            t_rc.rcAddr = candRc;
            t_rc.phase = 2;
            t_rc.callsInPhase = 0;
            std::uint64_t verifiedPanel = 0;
            if (t_rc.candPanelAddr != 0) {
                std::uint64_t rcPtrCheck = 0;
                if (readVal(t_rc.candPanelAddr + StatPanelOffsets::kRacingClassPtr, rcPtrCheck) &&
                    rcPtrCheck == candRc) {
                    verifiedPanel = t_rc.candPanelAddr;
                }
            }
            AcquireSRWLockExclusive(&g_tracker.lock);
            g_tracker.lastRcAddr = candRc;
            const std::uint64_t bar0Snap = g_tracker.barAddrs[0];
            if (g_state.shopMenuOpen.load(std::memory_order_relaxed) && !g_tracker.shop.overwritten) {
                g_tracker.shop.rcAddr = candRc;
                if (verifiedPanel != 0) {
                    g_tracker.shop.panelAddr = verifiedPanel;
                    g_state.shopStatPanelPtr.store(verifiedPanel, std::memory_order_relaxed);
                }
            }
            ReleaseSRWLockExclusive(&g_tracker.lock);
            hooks_scooter::onBarTypeSeen(bar0Snap, candRc);
            if (verifiedPanel != 0) {
                if (!g_state.shopMenuOpen.load() && isHudPanel(verifiedPanel)) liveHudPanel = verifiedPanel;
                hooks_scooter::onLivePanelSeen(verifiedPanel);
            }
        }
        return;
    }

    if (t_rc.rcAddr == 0) return;

    // 2) Off-Road secondaryValLoc (+0x40, L12978):
    //    - Road block (L12929..12952) has ALREADY finished, so inject Road compType/deltaLoc safely NOW!
    //    - Queue Off-Road compType/deltaLoc for immediate post-func_044960 tick flush (avoids L12987 overwrite).
    //    - Capture full ModShop snapshot (hasSnapshot=true) and emit live_stats for Fleet Cache & Baseline.
    if (t_rc.phase == 2 && fieldAddr == t_rc.rcAddr + offsetof(RacingClassData, secondaryValLoc)) {
        if (t_rc.pendingComp[0] != 0 && t_rc.pendingDeltaLoc[0] != 0 && !t_rc.hasNativeDelta[0]) {
            std::uint32_t curComp = 0;
            if (readVal(t_rc.rcAddr + offsetof(RacingClassData, primaryCompType), curComp) && curComp == 0) {
                writeVal<std::uint32_t>(t_rc.rcAddr + offsetof(RacingClassData, primaryCompType), t_rc.pendingComp[0]);
                writeVal<std::uint64_t>(t_rc.rcAddr + offsetof(RacingClassData, primaryDeltaLoc), t_rc.pendingDeltaLoc[0]);
                notifyFieldDirect(t_rc.rcAddr + offsetof(RacingClassData, primaryCompType));
                notifyFieldDirect(t_rc.rcAddr + offsetof(RacingClassData, primaryDeltaLoc));
            }
        }

        const bool inShop = g_state.shopMenuOpen.load(std::memory_order_relaxed);
        const bool inStorage = g_state.inStorageTab.load(std::memory_order_relaxed);
        std::array<float, 5> bars{};
        bool justSnapshotted = false;
        int snapBars = 0;
        std::uint64_t snapPanel = 0;

        AcquireSRWLockExclusive(&g_tracker.lock);
        bars = g_tracker.barVals;

        if (t_rc.pendingComp[1] != 0 && t_rc.pendingDeltaLoc[1] != 0 && !t_rc.hasNativeDelta[1]) {
            g_tracker.offroadInject.pending = true;
            g_tracker.offroadInject.rcAddr = t_rc.rcAddr;
            g_tracker.offroadInject.compType = t_rc.pendingComp[1];
            g_tracker.offroadInject.deltaLoc = t_rc.pendingDeltaLoc[1];
        }

        if (inShop && !inStorage && !g_tracker.shop.overwritten && !t_rc.hasNativeDelta[0] && !t_rc.hasNativeDelta[1]) {
            RacingClassData rcSnap{};
            if (readVal(t_rc.rcAddr, rcSnap)) {
                g_tracker.shop.rcAddr = t_rc.rcAddr;
                g_tracker.shop.origRc = rcSnap;
                if (t_rc.score[0] > 0) g_tracker.shop.origRoad = t_rc.score[0];
                if (t_rc.score[1] > 0) g_tracker.shop.origOffroad = t_rc.score[1];
                const std::uint64_t sp = g_state.shopStatPanelPtr.load(std::memory_order_relaxed);
                if (isCanonicalAddr(sp, 0xF8)) {
                    g_tracker.shop.panelAddr = sp;
                    readVal(sp + StatPanelOffsets::kBoostVisible, g_tracker.shop.origBoostVis);
                    readVal(sp + StatPanelOffsets::kHasMake, g_tracker.shop.origHasMake);
                    readVal(sp + StatPanelOffsets::kMakeLoc, g_tracker.shop.origMakeLoc);
                    readVal(sp + StatPanelOffsets::kModelLoc, g_tracker.shop.origModelLoc);
                    readVal(sp + StatPanelOffsets::kBrandTex, g_tracker.shop.origBrandTex);
                }
                for (std::size_t i = 0; i < 5; ++i) {
                    if (g_tracker.shop.barAddrs[i] != 0) ++snapBars;
                }
                justSnapshotted = !g_tracker.shop.hasSnapshot;
                snapPanel = g_tracker.shop.panelAddr;
                g_tracker.shop.hasSnapshot = true;
            }
        }
        ReleaseSRWLockExclusive(&g_tracker.lock);

        if (justSnapshotted && g_state.diagnostics()) {
            char msg[192]{};
            std::snprintf(msg, sizeof(msg),
                          "[WAiNK Scanner] shop snapshot ready: bars=%d rc=0x%llX panel=0x%llX",
                          snapBars, static_cast<unsigned long long>(t_rc.rcAddr),
                          static_cast<unsigned long long>(snapPanel));
            g_state.diagLog(msg);
        }

        if (t_rc.score[0] > 0 || t_rc.score[1] > 0) {
            const char* src = inShop ? "shop" : (g_state.cameraAppOpen.load(std::memory_order_relaxed) ? "waink" : "hud");
            char payload[256]{};
            std::snprintf(
                payload, sizeof(payload),
                R"({"src":"%s","road":%d,"offroad":%d,"bars":[%.2f,%.2f,%.2f,%.2f,%.2f],"nativeDelta":%s})",
                src, t_rc.score[0], t_rc.score[1],
                bars[0], bars[1], bars[2], bars[3], bars[4],
                (t_rc.hasNativeDelta[0] || t_rc.hasNativeDelta[1]) ? "true" : "false");
            g_state.pushEvent("ws:panel:live_stats", payload);
        }

        t_rc.phase = 0;
    }
}

// Traverse live stat_info_panel->f_98 (List<Entry>, shared L247325 & L247402) and f_F0
// so GC-relocated bar / RacingClass objects are always resolved freshly at apply/restore time!
inline int resolveLivePanelPointers(std::uint64_t panelAddr,
                                    std::array<std::uint64_t, 5>& outBars,
                                    std::uint64_t& outRc) {
    outBars = {};
    outRc = 0;
    if (!isCanonicalAddr(panelAddr, 0xF8)) return 0;

    std::uint64_t rcPtr = 0;
    if (readVal(panelAddr + StatPanelOffsets::kRacingClassPtr, rcPtr) &&
        isCanonicalAddr(rcPtr, sizeof(RacingClassData))) {
        RacingClassData rc{};
        if (readVal(rcPtr, rc) && rc.labelLoc != 0 && rc.primaryValLoc != 0) {
            outRc = rcPtr;
        }
    }

    int found = 0;
    std::uint64_t listObj = 0;
    if (readVal(panelAddr + StatPanelOffsets::kStatListPtr, listObj) && isCanonicalAddr(listObj, 0x18)) {
        std::uint64_t arrObj = 0;
        std::uint32_t count = 0;
        if (readVal(listObj + 0x08, arrObj) && readVal(listObj + 0x10, count) &&
            isCanonicalAddr(arrObj, 0x30) && count >= 1 && count <= 16) {
            std::uint32_t stride = 0;
            if (readVal(arrObj + 0x10, stride) && (stride == 8 || stride == 16 || stride == 24 || stride == 32)) {
                auto tryBar = [&](std::uint64_t candBar) -> bool {
                    if (!isCanonicalAddr(candBar, sizeof(StatBarData))) return false;
                    StatBarData check{};
                    if (readVal(candBar, check) && validStatBar(check)) {
                        const int idx = GameHash::statIndex(check.labelHash);
                        if (idx >= 0 && idx < 5 && outBars[static_cast<std::size_t>(idx)] == 0) {
                            outBars[static_cast<std::size_t>(idx)] = candBar;
                            ++found;
                            return true;
                        }
                    }
                    return false;
                };
                for (std::uint32_t k = 0; k < count; ++k) {
                    const std::uint64_t elemAddr = arrObj + 0x28ULL + static_cast<std::uint64_t>(k) * stride;
                    if (stride == 8) {
                        std::uint64_t entry = 0;
                        if (!readVal(elemAddr, entry)) continue;
                        if (tryBar(entry)) continue;
                        std::uint64_t barPtr = 0;
                        if (isCanonicalAddr(entry, 0x18) && readVal(entry + 0x08, barPtr)) {
                            if (tryBar(barPtr)) {
                                ws::hooks_scooter::onBarWrapperSeen(entry, barPtr, arrObj);
                            }
                        }
                    } else {
                        // Inline struct element (Method_34(k)->f_8): check +0x00 and +0x08 pointers
                        std::uint64_t p0 = 0, p8 = 0;
                        if (readVal(elemAddr, p0) && tryBar(p0)) continue;
                        if (readVal(elemAddr + 0x08, p8)) tryBar(p8);
                    }
                }
            }
        }
    }
    return found;
}

inline bool isVehicleClassTag(std::uint32_t tag) {
    switch (tag) {
    case 0x79D9F935u: case 0x7B447DD1u: case 0x71951A8Cu: case 0x772201B8u:
    case 0x683C8F2Eu: case 0x6999A47Cu: case 0x5BA9602Cu: case 0x5C1A0CE8u:
    case 0x586D7D8Eu: case 0x58D5A45Bu: case 0x42BAA594u: case 0x503898DAu:
    case 0x380AEAA6u: case 0x389A1D6Au: case 0x2A117B00u: case 0x2B2E7451u:
    case 0x1ECA823Cu: case 0x274D14F6u: case 0x0EC93B76u: case 0x1A96ABFEu:
    case 0x0504AC68u: case 0x0C5ED8DEu: case 0xF33C44ACu: case 0xF441A965u:
    case 0xE6DE6B0Eu: case 0xF02AD8ABu: case 0xDB3F6097u: case 0xE6444FBBu:
    case 0xB7B874F9u: case 0xD0BBC886u: case 0x9FC0DCC8u: case 0xB144D462u:
        return true;
    default:
        return false;
    }
}

inline std::uint32_t mapShopTypeToLabel(std::int32_t shopType) {
    constexpr std::uint32_t kDefaultNone = 0x2244E4C5u;
    switch (shopType) {
    case 6:  return 0x95637E36u;
    case 4:  return 0xE52A8F2Cu;
    case 0:  return 0x90CE7CDAu;
    case 5:  return 0xE3F6138Bu;
    case 3:  return 0x939905DDu;
    case 10: return 0xFFCE56E8u;
    case 2:  return 0x5E6E42E9u;
    case 14: return 0xB36F4D29u;
    case 13: return 0x1C64FE32u;
    case 12: return 0xC69CEF01u;
    default: return kDefaultNone;
    }
}

inline std::uint32_t queryVehicleTypeTag(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                         bool& outIsMilitary) {
    outIsMilitary = false;
    if (modelHash64 == 0) return 0x75D5D338u;

    // 0) Cached real entity class tag (from live player vehicle / WAiNK / Pay 'n' Spray / FleetCache)
    if (const std::uint32_t cached = lookupTypeTag(modelHash64); cached != 0) {
        return cached;
    }

    std::uint32_t matched = 0;
    constexpr std::uint32_t kMilitaryHash = joaat32_ci("military");

    // 1) Direct read from engine Vehicle Model Catalog (0xA922F30 + 0xAB83EC0 -> 0x01EC9A0).
    //    Bypasses RAGE VM array allocation so it works reliably for all unstreamed garage models!
    const std::uint64_t imgBase = ws::hooks_scooter::g_imageBase.load(std::memory_order_acquire);
    if (imgBase != 0) {
        std::uint64_t catPtr = 0, poolBase = 0;
        if (readVal(imgBase + 0x0A922F30ULL, catPtr) && isCanonicalAddr(catPtr, 0x24) &&
            readVal(imgBase + 0x0AB83EC0ULL, poolBase) && isCanonicalAddr(poolBase, 0x10)) {
            std::uint32_t count = 0;
            std::uint64_t offsPtr = 0;
            if (readVal(catPtr + 0x14ULL, count) && readVal(catPtr + 0x18ULL, offsPtr) &&
                count > 0 && count <= 65536 && isCanonicalAddr(offsPtr, static_cast<std::size_t>(count) * 4)) {
                for (std::uint32_t i = 0; i < count; ++i) {
                    std::uint32_t off = 0;
                    if (!readVal(offsPtr + static_cast<std::uint64_t>(i) * 4ULL, off) || off == 0) continue;
                    const std::uint64_t entry = poolBase + off;
                    std::uint64_t mHash = 0;
                    std::uint8_t valid = 0;
                    if (!readVal(entry + 0x20ULL, mHash) || mHash != modelHash64) continue;
                    if (!readVal(entry + 0x19ULL, valid) || valid != 1u) break;
                    std::uint64_t rec = 0;
                    if (readVal(entry + 0x10ULL, rec) && isCanonicalAddr(rec, 8)) {
                        using FnGetModelTags = std::uint64_t (*)(std::uint64_t);
                        const auto tagList = reinterpret_cast<FnGetModelTags>(imgBase + Rvas1021::kGetModelTags)(rec);
                        std::uint32_t tagCount = 0;
                        std::uint64_t tagsPtr = 0;
                        if (isCanonicalAddr(tagList, 0x10) &&
                            readVal(tagList + 0x04ULL, tagCount) &&
                            readVal(tagList + 0x08ULL, tagsPtr) &&
                            tagCount > 0 && tagCount <= 128 &&
                            isCanonicalAddr(tagsPtr, static_cast<std::size_t>(tagCount) * 4)) {
                            for (std::uint32_t j = 0; j < tagCount; ++j) {
                                std::uint32_t tag = 0;
                                if (!readVal(tagsPtr + static_cast<std::uint64_t>(j) * 4ULL, tag)) break;
                                if (tag == kMilitaryHash) outIsMilitary = true;
                                if (matched == 0 && isVehicleClassTag(tag)) matched = tag;
                            }
                        }
                    }
                    break;
                }
            }
        }
    }

    // 2) Fallback via script native if direct catalog lookup yielded nothing
    if (matched == 0 && api && api->invoke_native) {
        std::uint64_t outArr = 0;
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 2;
        ctx.args[0] = modelHash64;
        ctx.args[1] = reinterpret_cast<std::uint64_t>(&outArr);
        if (api->invoke_native(api->ctx, NativeHash::kVehGetAllModelTags, &ctx) == VISE_OK &&
            isCanonicalAddr(outArr, 0x30)) {
            std::uint32_t len = 0;
            std::uint32_t stride = 0;
            if (readVal(outArr + 0x08ULL, len) && readVal(outArr + 0x10ULL, stride) &&
                stride == 4u && len > 0u && len <= 128u) {
                for (std::uint32_t i = 0; i < len; ++i) {
                    std::uint32_t tag = 0;
                    if (!readVal(outArr + 0x28ULL + static_cast<std::uint64_t>(i) * 4ULL, tag)) break;
                    if (tag == kMilitaryHash) outIsMilitary = true;
                    if (matched == 0 && isVehicleClassTag(tag)) matched = tag;
                }
            }
        }
    }
    if (matched != 0) return matched;
    if (modelHash64 == 0xC63881012176A9D4ULL) return 0x5BA9602Cu;
    return 0x75D5D338u;
}

inline std::uint32_t queryVehicleMarketSegmentLabel(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                                    bool isMilitary) {
    if (isMilitary) return 0x4F0C666Du;
    if (!api || !api->invoke_native || modelHash64 == 0) return 0u;

    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 1;
    ctx.args[0] = modelHash64;
    if (api->invoke_native(api->ctx, NativeHash::kVehGetMarketSegmentFromModel, &ctx) != VISE_OK ||
        ctx.return_count < 1) {
        return 0u;
    }
    switch (static_cast<std::uint32_t>(ctx.returns[0])) {
    case 0x6DE9287Du: return 0x4293056Au;
    case 0x97D12F8Fu: return 0xACF11F6Au;
    case 0x3199C528u: return 0x800D9143u;
    case 0x07BA1386u: return 0xEBE4027Au;
    case 0x139B2589u: return 0x36752CC6u;
    default:          return 0u;
    }
}

inline std::uint32_t queryVehicleShopLabelByModel(std::uint64_t modelHash64) {
    constexpr std::uint32_t kDefaultNone = 0x2244E4C5u;
    if (modelHash64 == 0) return kDefaultNone;
    const std::uint64_t imgBase = ws::hooks_scooter::g_imageBase.load(std::memory_order_acquire);
    if (imgBase == 0) return kDefaultNone;

    std::uint64_t catPtr = 0, poolBase = 0;
    if (!readVal(imgBase + 0x0A922F20ULL, catPtr) || !isCanonicalAddr(catPtr, 0x24) ||
        !readVal(imgBase + 0x0AB83EC0ULL, poolBase) || !isCanonicalAddr(poolBase, 0x10)) {
        return kDefaultNone;
    }
    std::uint32_t count = 0;
    std::uint64_t offsPtr = 0;
    if (!readVal(catPtr + 0x14ULL, count) || !readVal(catPtr + 0x18ULL, offsPtr) ||
        count == 0 || count > 4096 || !isCanonicalAddr(offsPtr, static_cast<std::size_t>(count) * 4)) {
        return kDefaultNone;
    }

    using FnGetModelFromItem = std::uint64_t (*)(std::uint32_t);
    using FnGetShopBits      = std::uint64_t (*)(std::uint64_t);
    const auto fnModel = reinterpret_cast<FnGetModelFromItem>(imgBase + Rvas1021::kGetModelFromItemDirect);
    const auto fnBits  = reinterpret_cast<FnGetShopBits>(imgBase + Rvas1021::kGetShopBits);

    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t off = 0;
        if (!readVal(offsPtr + static_cast<std::uint64_t>(i) * 4ULL, off) || off == 0) continue;
        const std::uint64_t entry = poolBase + off;
        std::uint8_t valid = 0;
        std::uint32_t itemHash = 0;
        if (!readVal(entry + 0x19ULL, valid) || valid != 1u) continue;
        if (!readVal(entry + 0x20ULL, itemHash) || itemHash == 0) continue;
        if (fnModel(itemHash) != modelHash64) continue;
        std::uint64_t rec = 0;
        if (!readVal(entry + 0x10ULL, rec) || !isCanonicalAddr(rec, 8)) continue;
        const std::uint64_t bitsAddr = fnBits(rec);
        if (!isCanonicalAddr(bitsAddr, 6)) continue;
        std::uint8_t bits[6]{};
        if (!readable(bitsAddr, bits, sizeof(bits))) continue;
        for (std::int32_t b = 0; b < 0x2B; ++b) {
            if (((bits[b >> 3] >> (b & 7)) & 1u) != 0u) {
                const std::uint32_t lbl = mapShopTypeToLabel(b);
                if (lbl != kDefaultNone) return lbl;
            }
        }
        break;
    }
    return kDefaultNone;
}

inline std::uint32_t queryVehicleShopLabel(const vise_host_api_v1* api, std::uint32_t itemHash) {
    constexpr std::uint32_t kDefaultNone = 0x2244E4C5u;
    if (itemHash == 0) return kDefaultNone;

    // 1) Direct read from engine Vehicle Item Catalog (0xA922F20 + 0xAB83EC0 -> 0x2A60F90)
    const std::uint64_t imgBase = ws::hooks_scooter::g_imageBase.load(std::memory_order_acquire);
    if (imgBase != 0) {
        std::uint64_t catPtr = 0, poolBase = 0;
        if (readVal(imgBase + 0x0A922F20ULL, catPtr) && isCanonicalAddr(catPtr, 0x24) &&
            readVal(imgBase + 0x0AB83EC0ULL, poolBase) && isCanonicalAddr(poolBase, 0x10)) {
            std::uint32_t count = 0;
            std::uint64_t offsPtr = 0;
            if (readVal(catPtr + 0x14ULL, count) && readVal(catPtr + 0x18ULL, offsPtr) &&
                count > 0 && count <= 4096 && isCanonicalAddr(offsPtr, static_cast<std::size_t>(count) * 4)) {
                using FnGetShopBits = std::uint64_t (*)(std::uint64_t);
                const auto fnBits = reinterpret_cast<FnGetShopBits>(imgBase + Rvas1021::kGetShopBits);
                for (std::uint32_t i = 0; i < count; ++i) {
                    std::uint32_t off = 0;
                    if (!readVal(offsPtr + static_cast<std::uint64_t>(i) * 4ULL, off) || off == 0) continue;
                    const std::uint64_t entry = poolBase + off;
                    std::uint32_t ih = 0;
                    std::uint8_t valid = 0;
                    if (!readVal(entry + 0x20ULL, ih) || ih != itemHash) continue;
                    if (!readVal(entry + 0x19ULL, valid) || valid != 1u) break;
                    std::uint64_t rec = 0;
                    if (readVal(entry + 0x10ULL, rec) && isCanonicalAddr(rec, 8)) {
                        const std::uint64_t bitsAddr = fnBits(rec);
                        std::uint8_t bits[6]{};
                        if (isCanonicalAddr(bitsAddr, 6) && readable(bitsAddr, bits, sizeof(bits))) {
                            for (std::int32_t b = 0; b < 0x2B; ++b) {
                                if (((bits[b >> 3] >> (b & 7)) & 1u) != 0u) {
                                    const std::uint32_t lbl = mapShopTypeToLabel(b);
                                    if (lbl != kDefaultNone) return lbl;
                                }
                            }
                        }
                    }
                    break;
                }
            }
        }
    }

    if (!api || !api->invoke_native) return kDefaultNone;
    std::uint64_t outArr = 0;
    vise_native_ctx_v1 ctx{};
    ctx.size = sizeof(ctx);
    ctx.arg_count = 2;
    ctx.args[0] = static_cast<std::uint64_t>(itemHash);
    ctx.args[1] = reinterpret_cast<std::uint64_t>(&outArr);

    if (api->invoke_native(api->ctx, NativeHash::kVehGetShopTypesForItem, &ctx) == VISE_OK &&
        isCanonicalAddr(outArr, 0x30)) {
        std::uint32_t len = 0;
        std::uint32_t stride = 0;
        if (readVal(outArr + 0x08ULL, len) && readVal(outArr + 0x10ULL, stride) &&
            stride == 4u && len > 0u && len <= 64u) {
            std::int32_t shopType = -1;
            if (readVal(outArr + 0x28ULL, shopType)) {
                return mapShopTypeToLabel(shopType);
            }
        }
    }
    return kDefaultNone;
}

inline void queryVehicleYearAndSeats(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                     std::int32_t& year, std::int32_t& seats) {
    if (!api || !api->invoke_native || modelHash64 == 0) return;

    vise_native_ctx_v1 yctx{};
    yctx.size = sizeof(yctx);
    yctx.arg_count = 1;
    yctx.args[0] = modelHash64;
    if (api->invoke_native(api->ctx, NativeHash::kVehGetYearFromModel, &yctx) == VISE_OK &&
        yctx.return_count >= 1) {
        const auto y = static_cast<std::int32_t>(yctx.returns[0]);
        if (y >= 1900 && y <= 2099) year = y;
    }

    seats = vehicle_seats::fromModel(hooks_scooter::g_imageBase.load(std::memory_order_acquire),modelHash64);
    // Verified COMET7 / Comet S2 cabin, even when streaming has no seat table yet.
    if (!seats && modelHash64 == 0xF061C09618DF81F2ULL) seats = 2;
}

struct DetailRowAudit {
    int updated = 0;
    std::int32_t year = 0;
    std::int32_t seats = 0;
    std::int32_t storageCap = 0;
    std::uint32_t typeHash = 0;
    std::uint32_t segHash = 0;
    std::uint32_t shopHash = 0;
};

// Update ALL 6 Page 2 Details rows (type_139BF5C754FA8099 in panel->f_98) with genuine engine
// metadata for the selected stored vehicle (Type, Period+Segment, Seats, Storage, Condition, Shop)
// or restore the current bay vehicle cleanly with fresh LocalizedText objects!
// Verified offsets from shared::type_3C07A8C8F4DE43FA::Method_22 (L798915-799070):
//   +0x08 (u32): labelHash (0x8009F4BA Type, 0xE4C7375A Era, 0x8FD61782 Seats,
//                           0xD514BF5E Storage, 0x74B4D565 Condition, 0x8762FC71 Shop)
//   +0x20 (u64): LocalizedText* _valueRawText
//   +0x30 (u8):  bool hasValue
inline DetailRowAudit updateDetailPageRows(const vise_host_api_v1* api, const ShopPanelSnapshot& snap,
                                           const PanelApplyCmd& cmd, bool restoring) {
    DetailRowAudit out{};
    if (!isCanonicalAddr(snap.panelAddr, 0xF8)) return out;
    std::uint64_t listObj = 0;
    if (!readVal(snap.panelAddr + StatPanelOffsets::kStatListPtr, listObj) || !isCanonicalAddr(listObj, 0x18))
        return out;
    std::uint64_t arrObj = 0;
    std::uint32_t count = 0;
    if (!readVal(listObj + 0x08, arrObj) || !readVal(listObj + 0x10, count) ||
        !isCanonicalAddr(arrObj, 0x30) || count < 1 || count > 16)
        return out;
    std::uint32_t stride = 0;
    if (!readVal(arrObj + 0x10, stride) || (stride != 8 && stride != 16 && stride != 24 && stride != 32))
        return out;

    auto isDetailLabel = [](std::uint32_t h) -> bool {
        return h == 0x8009F4BAu || h == 0xE4C7375Au || h == 0x8FD61782u ||
               h == 0xD514BF5Eu || h == 0x74B4D565u || h == 0x8762FC71u;
    };

    // Quick pre-scan: only query metadata natives if panel->f_98 actually contains Page 2 detail rows!
    bool hasAnyDetail = false;
    auto checkRow = [&](std::uint64_t rowPtr) -> bool {
        if (!isCanonicalAddr(rowPtr, 0x34)) return false;
        std::uint32_t lbl = 0;
        return readVal(rowPtr + 0x08, lbl) && isDetailLabel(lbl);
    };
    for (std::uint32_t k = 0; k < count && !hasAnyDetail; ++k) {
        const std::uint64_t elemAddr = arrObj + 0x28ULL + static_cast<std::uint64_t>(k) * stride;
        if (stride == 8) {
            std::uint64_t entry = 0;
            if (!readVal(elemAddr, entry)) continue;
            if (checkRow(entry)) { hasAnyDetail = true; break; }
            std::uint64_t ptr = 0;
            if (isCanonicalAddr(entry, 0x10) && readVal(entry + 0x08, ptr) && checkRow(ptr)) {
                hasAnyDetail = true;
            }
        } else {
            std::uint64_t p0 = 0, p8 = 0;
            if ((readVal(elemAddr, p0) && checkRow(p0)) || (readVal(elemAddr + 0x08, p8) && checkRow(p8))) {
                hasAnyDetail = true;
            }
        }
    }
    if (!hasAnyDetail) return out;

    // Query fresh native vehicle metadata directly from engine tables (zero entity spawning needed)
    out.year = cmd.year;
    queryVehicleYearAndSeats(api, cmd.modelHash64, out.year, out.seats);

    bool isMilitary = false;
    out.typeHash = queryVehicleTypeTag(api, cmd.modelHash64, isMilitary);
    out.segHash  = queryVehicleMarketSegmentLabel(api, cmd.modelHash64, isMilitary);
    out.shopHash = queryVehicleShopLabel(api, cmd.itemHash);
    if (restoring) {
        out.storageCap = snap.origStorageCap > 0 ? snap.origStorageCap
                                                 : (cmd.storageCap > 0 ? cmd.storageCap : lookupStorageCap(cmd.modelHash64));
    } else {
        out.storageCap = cmd.storageCap > 0 ? cmd.storageCap : lookupStorageCap(cmd.modelHash64);
    }

    constexpr std::uint32_t kFallbackNone = 0x2244E4C5u;
    auto writeRowLoc = [&](std::uint64_t rowPtr, std::uint64_t loc) {
        if (loc == 0) loc = createNativeLabelLocText(kFallbackNone);
        writeVal<std::uint64_t>(rowPtr + 0x20, loc);
        writeVal<std::uint8_t>(rowPtr + 0x30, loc != 0 ? 1u : 0u);
        notifyFieldViaHost(api, rowPtr + 0x30);
        notifyFieldViaHost(api, rowPtr + 0x20);
        ++out.updated;
    };

    auto processRow = [&](std::uint64_t rowPtr) -> bool {
        if (!isCanonicalAddr(rowPtr, 0x34)) return false;
        std::uint32_t lbl = 0;
        if (!readVal(rowPtr + 0x08, lbl) || !isDetailLabel(lbl)) return false;

        switch (lbl) {
        case 0x8009F4BAu: { // Type / Class (e.g. Купе, Внедорожник, Пикап, Лоурайдер)
            writeRowLoc(rowPtr, createNativeLabelLocText(out.typeHash));
            return true;
        }
        case 0xE4C7375Au: { // Period + Market Segment (e.g. "1970-Е\nКЛАССИКА")
            const std::uint64_t decLoc = (out.year >= 1900 && out.year <= 2099)
                ? createNativeIntLocTextWithLabel(0x3731983Cu, out.year / 10)
                : 0ULL;
            const std::uint64_t segLoc = out.segHash != 0 ? createNativeLabelLocText(out.segHash) : 0ULL;
            std::uint64_t eraLoc = 0;
            if (decLoc != 0 && segLoc != 0) {
                eraLoc = createNativeLoc2Args(0x84092EBCu, decLoc, segLoc);
                if (eraLoc == 0) eraLoc = decLoc;
            } else {
                eraLoc = decLoc != 0 ? decLoc : segLoc;
            }
            writeRowLoc(rowPtr, eraLoc);
            return true;
        }
        case 0x8FD61782u: { // Seats ("2", "4")
            std::uint64_t loc = 0;
            if (out.seats > 0 && out.seats <= 20) {
                loc = createNativeIntLocTextWithLabel(0xC777F9C9u, out.seats);
                if (loc == 0) loc = createNativeIntLocText(out.seats);
            }
            writeRowLoc(rowPtr, loc);
            return true;
        }
        case 0xD514BF5Eu: { // Storage / Trunk Capacity (cached or bay car; "-" if uncached stored car)
            std::uint64_t loc = 0;
            if (out.storageCap > 0 && out.storageCap <= 99) {
                loc = createNativeIntLocTextWithLabel(0xC777F9C9u, out.storageCap);
                if (loc == 0) loc = createNativeIntLocText(out.storageCap);
            }
            writeRowLoc(rowPtr, loc);
            return true;
        }
        case 0x74B4D565u: { // Body Condition (live entity damage: restore bay car hash; "-" for unspawned stored car)
            const std::uint32_t condHash = (restoring && snap.origCondHash != 0) ? snap.origCondHash : kFallbackNone;
            writeRowLoc(rowPtr, createNativeLabelLocText(condHash));
            return true;
        }
        case 0x8762FC71u: { // Specialty Shop / Profile (e.g. Лоурайдеры + icon, Вездеходы + icon)
            writeRowLoc(rowPtr, createNativeLabelLocText(out.shopHash));
            return true;
        }
        default:
            return false;
        }
    };

    for (std::uint32_t k = 0; k < count; ++k) {
        const std::uint64_t elemAddr = arrObj + 0x28ULL + static_cast<std::uint64_t>(k) * stride;
        if (stride == 8) {
            std::uint64_t entry = 0;
            if (!readVal(elemAddr, entry)) continue;
            if (processRow(entry)) continue;
            std::uint64_t ptr = 0;
            if (isCanonicalAddr(entry, 0x10) && readVal(entry + 0x08, ptr)) {
                processRow(ptr);
            }
        } else {
            std::uint64_t p0 = 0, p8 = 0;
            if (readVal(elemAddr, p0) && processRow(p0)) continue;
            if (readVal(elemAddr + 0x08, p8)) processRow(p8);
        }
    }
    return out;
}

// Called on script tick thread: apply selected stored vehicle stats directly into the
// bottom-right native stat_info_panel (shop_controller_menu->f_108) on tab 0x79EE712B.
// Keep both visible pages (Stats and Details) in sync.
inline bool applyStoragePanel(const vise_host_api_v1* api, const PanelApplyCmd& cmd) {
    if (!api || !g_state.shopMenuOpen.load(std::memory_order_relaxed))
        return false;

    AcquireSRWLockExclusive(&g_tracker.lock);
    auto& sp = g_tracker.shop;
    const std::uint64_t livePanelPtr = g_state.shopStatPanelPtr.load(std::memory_order_relaxed);
    if (isCanonicalAddr(livePanelPtr, 0xF8) && (sp.panelAddr == 0 || !sp.overwritten)) {
        if (sp.panelAddr != livePanelPtr) {
            sp.panelAddr = livePanelPtr;
            readVal(livePanelPtr + StatPanelOffsets::kBoostVisible, sp.origBoostVis);
            readVal(livePanelPtr + StatPanelOffsets::kHasMake, sp.origHasMake);
            readVal(livePanelPtr + StatPanelOffsets::kMakeLoc, sp.origMakeLoc);
            readVal(livePanelPtr + StatPanelOffsets::kModelLoc, sp.origModelLoc);
            readVal(livePanelPtr + StatPanelOffsets::kBrandTex, sp.origBrandTex);
        }
    }

    // 1) Resolve fresh post-GC bar & RacingClass pointers directly from panelAddr->f_98 and panelAddr->f_F0
    std::array<std::uint64_t, 5> liveBars{};
    std::uint64_t liveRc = 0;
    int validBars = resolveLivePanelPointers(sp.panelAddr, liveBars, liveRc);
    if (liveRc != 0) {
        if (!sp.overwritten) {
            sp.rcAddr = liveRc;
            readVal(liveRc, sp.origRc);
        } else {
            sp.rcAddr = liveRc;
        }
    } else if (sp.rcAddr == 0 && isCanonicalAddr(g_tracker.lastRcAddr, sizeof(RacingClassData))) {
        sp.rcAddr = g_tracker.lastRcAddr;
        readVal(sp.rcAddr, sp.origRc);
    }

    // 2) Fill any bar slots from cached barAddrs if f_98 traversal missed them (only on Stats page)
    for (std::size_t i = 0; i < 5; ++i) {
        if (liveBars[i] != 0) {
            StatBarData check{};
            if (!sp.overwritten && readVal(liveBars[i], check)) {
                sp.origBars[i] = check;
            }
            sp.barAddrs[i] = liveBars[i];
            continue;
        }
        std::uint64_t addr = sp.barAddrs[i] ? sp.barAddrs[i] : g_tracker.barAddrs[i];
        StatBarData check{};
        if (addr && readVal(addr, check) && GameHash::statIndex(check.labelHash) == static_cast<int>(i) && validStatBar(check)) {
            if (!sp.overwritten) {
                sp.barAddrs[i] = addr;
                sp.origBars[i] = check;
            }
            liveBars[i] = addr;
            ++validBars;
        }
    }

    const bool hasRc = isCanonicalAddr(sp.rcAddr, sizeof(RacingClassData));
    std::uint64_t rcCheck = 0;
    const bool hasPanel = isCanonicalAddr(sp.panelAddr, 0xF8) && hasRc &&
                          readVal(sp.panelAddr + StatPanelOffsets::kRacingClassPtr, rcCheck) &&
                          rcCheck == sp.rcAddr;
    if (!sp.hasSnapshot || (!hasPanel && validBars < 5)) {
        ReleaseSRWLockExclusive(&g_tracker.lock);
        return false;
    }

    if (!sp.overwritten) {
        sp.hasSnapshot = true;
        sp.overwritten = true;
    }
    const ShopPanelSnapshot snap = sp;
    ReleaseSRWLockExclusive(&g_tracker.lock);

    // 1. Update native header (Make, Model Name, Manufacturer Watermark, Boost badge) on ALL pages!
    if (hasPanel) {
        writeVal<std::uint8_t>(snap.panelAddr + StatPanelOffsets::kBoostVisible, cmd.hasBoost ? 1u : 0u);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kBoostVisible);

        const std::uint64_t freshMakeLoc = cmd.makeHash != 0 ? createNativeLabelLocText(cmd.makeHash) : cmd.makeLoc;
        const std::uint64_t freshModelLoc = cmd.modelHash != 0 ? createNativeLabelLocText(cmd.modelHash) : cmd.modelLoc;
        if (freshMakeLoc != 0) {
            writeVal<std::uint8_t>(snap.panelAddr + StatPanelOffsets::kHasMake, 1u);
            writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kMakeLoc, freshMakeLoc);
            notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kHasMake);
            notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kMakeLoc);
        }
        if (freshModelLoc != 0) {
            writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kModelLoc, freshModelLoc);
            notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kModelLoc);
        }
        if (cmd.modelHash64 != 0 && api->invoke_native) {
            vise_native_ctx_v1 mctx{};
            mctx.size = sizeof(mctx);
            mctx.arg_count = 1;
            mctx.args[0] = cmd.modelHash64;
            if (api->invoke_native(api->ctx, NativeHash::kVehGetManufacturerTexFromModel, &mctx) == VISE_OK &&
                mctx.return_count >= 1 && mctx.returns[0] != 0) {
                writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kBrandTex, mctx.returns[0]);
                notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kBrandTex);
            }
        }
    }

    // 2. If currently on Page 2 (Details: type_139BF5C754FA8099 rows), update ALL 6 detail rows!
    const DetailRowAudit detailAudit = hasPanel ? updateDetailPageRows(api, snap, cmd, false) : DetailRowAudit{};

    // 3. If currently on Page 1 (Stats: 5 stat bars), update all 5 bars with green/red comparison vs current car!
    if (validBars >= 5 && detailAudit.updated == 0) {
        for (std::size_t i = 0; i < 5; ++i) {
            if (!snap.barAddrs[i]) continue;
            const float baseVal = cmd.hasBase ? cmd.baseBars[i] : snap.origBars[i].value;
            writeBarComparison(snap.barAddrs[i], cmd.bars[i], baseVal, cmd.compareBars, true, api);
        }
    }

    // 4. Update native bottom _labelRacingClass (Road & Off-Road + green/red arrows & deltas!)
    //    Synthesize genuine native integer LocalizedText via 0xD22A124D ("~1~") directly in C++!
    std::uint64_t roadLoc = cmd.roadValLoc;
    std::uint64_t offLoc  = cmd.offValLoc;
    std::uint64_t rDelLoc = cmd.roadDeltaLoc;
    std::uint64_t oDelLoc = cmd.offDeltaLoc;
    if (hasRc) {
        if (cmd.road > 0) {
            const std::uint64_t nat = createNativeIntLocText(cmd.road);
            if (nat != 0) roadLoc = nat;
        }
        if (cmd.offroad > 0) {
            const std::uint64_t nat = createNativeIntLocText(cmd.offroad);
            if (nat != 0) offLoc = nat;
        }
        const std::uint32_t rComp = cmd.compareRacing ? cmd.roadComp : 0u;
        if (rComp != 0 && cmd.roadAbsDelta > 0) {
            const std::uint64_t nat = createNativeIntLocText(cmd.roadAbsDelta);
            if (nat != 0) rDelLoc = nat;
        }
        const std::uint32_t oComp = cmd.compareRacing ? cmd.offComp : 0u;
        if (oComp != 0 && cmd.offAbsDelta > 0) {
            const std::uint64_t nat = createNativeIntLocText(cmd.offAbsDelta);
            if (nat != 0) oDelLoc = nat;
        }

        if (roadLoc != 0) {
            writeVal<std::uint64_t>(snap.rcAddr + offsetof(RacingClassData, primaryValLoc), roadLoc);
            notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, primaryValLoc));
        }
        writeVal<std::uint32_t>(snap.rcAddr + offsetof(RacingClassData, primaryCompType), rComp);
        writeVal<std::uint64_t>(snap.rcAddr + offsetof(RacingClassData, primaryDeltaLoc), rComp ? rDelLoc : 0ULL);
        notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, primaryCompType));
        notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, primaryDeltaLoc));

        if (offLoc != 0) {
            writeVal<std::uint64_t>(snap.rcAddr + offsetof(RacingClassData, secondaryValLoc), offLoc);
            notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, secondaryValLoc));
        }
        writeVal<std::uint32_t>(snap.rcAddr + offsetof(RacingClassData, secondaryCompType), oComp);
        writeVal<std::uint64_t>(snap.rcAddr + offsetof(RacingClassData, secondaryDeltaLoc), oComp ? oDelLoc : 0ULL);
        notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, secondaryCompType));
        notifyFieldViaHost(api, snap.rcAddr + offsetof(RacingClassData, secondaryDeltaLoc));
    }

    if (g_state.diagnostics()) {
        char msg[256]{};
        std::snprintf(msg, sizeof(msg),
                      "[WAiNK Scanner] applyStoragePanel OK: model=0x%016llX item=0x%08X b0=%.1f rd=%d off=%d details=%d yr=%d st=%d tp=0x%08X sp=0x%08X",
                      static_cast<unsigned long long>(cmd.modelHash64), cmd.itemHash, cmd.bars[0],
                      cmd.road, cmd.offroad, detailAudit.updated,
                      detailAudit.year, detailAudit.seats, detailAudit.typeHash, detailAudit.shopHash);
        g_state.diagLog(msg);
    }
    return true;
}

// Restore the current car's (this.f_98) original native stat_info_panel state cleanly with
// FRESH LocalizedText objects (never stale GC-reclaimed origMakeLoc/origModelLoc/origRc pointers!).
inline void restoreShopPanel(const vise_host_api_v1* api, const PanelApplyCmd& cmd) {
    AcquireSRWLockExclusive(&g_tracker.lock);
    if (!g_tracker.shop.overwritten || !g_tracker.shop.hasSnapshot) {
        g_tracker.shop.overwritten = false;
        ReleaseSRWLockExclusive(&g_tracker.lock);
        return;
    }
    const ShopPanelSnapshot snap = g_tracker.shop;
    g_tracker.shop.overwritten = false;
    ReleaseSRWLockExclusive(&g_tracker.lock);

    if (!api || !g_state.shopMenuOpen.load(std::memory_order_relaxed))
        return;

    std::array<std::uint64_t, 5> liveBars{};
    std::uint64_t liveRc = 0;
    resolveLivePanelPointers(snap.panelAddr, liveBars, liveRc);

    for (std::size_t i = 0; i < 5; ++i) {
        const std::uint64_t bAddr = liveBars[i] ? liveBars[i] : snap.barAddrs[i];
        if (!bAddr) continue;
        StatBarData check{};
        if (!readVal(bAddr, check) || GameHash::statIndex(check.labelHash) != static_cast<int>(i))
            continue;
        writeBarComparison(bAddr, snap.origBars[i].value, snap.origBars[i].value, false, true, api);
    }

    if (isCanonicalAddr(snap.panelAddr, 0xF8)) {
        writeVal<std::uint8_t>(snap.panelAddr + StatPanelOffsets::kBoostVisible, snap.origBoostVis);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kBoostVisible);

        const std::uint64_t makeLoc = cmd.makeHash != 0 ? createNativeLabelLocText(cmd.makeHash)
                                                        : (cmd.makeLoc != 0 ? cmd.makeLoc : snap.origMakeLoc);
        const std::uint64_t modelLoc = cmd.modelHash != 0 ? createNativeLabelLocText(cmd.modelHash)
                                                          : (cmd.modelLoc != 0 ? cmd.modelLoc : snap.origModelLoc);
        writeVal<std::uint8_t>(snap.panelAddr + StatPanelOffsets::kHasMake, makeLoc != 0 ? 1u : snap.origHasMake);
        if (makeLoc != 0) writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kMakeLoc, makeLoc);
        if (modelLoc != 0) writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kModelLoc, modelLoc);
        writeVal<std::uint64_t>(snap.panelAddr + StatPanelOffsets::kBrandTex, snap.origBrandTex);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kHasMake);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kMakeLoc);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kModelLoc);
        notifyFieldViaHost(api, snap.panelAddr + StatPanelOffsets::kBrandTex);

        // Restore Page 2 detail rows cleanly for current bay car with fresh LocalizedText!
        updateDetailPageRows(api, snap, cmd, true);
    }

    const std::uint64_t rcAddr = liveRc ? liveRc : snap.rcAddr;
    if (isCanonicalAddr(rcAddr, sizeof(RacingClassData))) {
        const std::int32_t roadVal = snap.origRoad > 0 ? snap.origRoad : cmd.road;
        const std::int32_t offVal  = snap.origOffroad > 0 ? snap.origOffroad : cmd.offroad;
        const std::uint64_t freshRoadLoc = roadVal > 0 ? createNativeIntLocText(roadVal) : snap.origRc.primaryValLoc;
        const std::uint64_t freshOffLoc  = offVal  > 0 ? createNativeIntLocText(offVal)  : snap.origRc.secondaryValLoc;

        if (freshRoadLoc != 0) {
            writeVal<std::uint64_t>(rcAddr + offsetof(RacingClassData, primaryValLoc), freshRoadLoc);
        }
        writeVal<std::uint32_t>(rcAddr + offsetof(RacingClassData, primaryCompType), 0u);
        writeVal<std::uint64_t>(rcAddr + offsetof(RacingClassData, primaryDeltaLoc), 0ULL);
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, primaryValLoc));
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, primaryCompType));
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, primaryDeltaLoc));

        if (freshOffLoc != 0) {
            writeVal<std::uint64_t>(rcAddr + offsetof(RacingClassData, secondaryValLoc), freshOffLoc);
        }
        writeVal<std::uint32_t>(rcAddr + offsetof(RacingClassData, secondaryCompType), 0u);
        writeVal<std::uint64_t>(rcAddr + offsetof(RacingClassData, secondaryDeltaLoc), 0ULL);
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, secondaryValLoc));
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, secondaryCompType));
        notifyFieldViaHost(api, rcAddr + offsetof(RacingClassData, secondaryDeltaLoc));
    }
    g_state.diagLog("[WAiNK Scanner] restoreShopPanel OK (fresh LocalizedText)");
}

inline void clearShopSnapshot() {
    AcquireSRWLockExclusive(&g_tracker.lock);
    g_tracker.shop = {};
    ReleaseSRWLockExclusive(&g_tracker.lock);
}

inline unsigned start(const vise_host_api_v1* api, std::uint64_t imageBase) {
    g_panelImageBase.store(imageBase, std::memory_order_release);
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
    clearShopSnapshot();
    for (auto& s : slots) {
        if (vise_handle_valid(s.handle) && api->unregister_hook(api->ctx, s.handle) == VISE_OK) {
            s.handle = {};
        }
    }
}

} // namespace ws::hooks_panel
