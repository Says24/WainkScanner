#pragma once
#include "ws_bags.hpp"
#include "ws_bag_layout.hpp"
#include "ws_weapon_db.hpp"
#include "ws_mem.hpp"
#include "ws_rvas.hpp"
#include "ws_state.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ws::hooks_panel {
inline std::uint64_t createNativeIntLocText(std::int32_t value);
inline std::uint64_t createNativeIntLocTextWithLabel(std::uint32_t labelHash, std::int32_t value);
inline std::uint64_t createNativeLabelLocText(std::uint32_t labelHash);
inline std::uint64_t prefixBagIcon(std::uint32_t blip, std::uint64_t text);
inline std::uint64_t createNativeLoc2Args(std::uint32_t labelHash, std::uint64_t arg0, std::uint64_t arg1);
inline void notifyFieldDirect(std::uint64_t fieldAddr);
inline void writeBarComparison(std::uint64_t barAddr, float target, float base, bool doCompare,
                               bool useHost, const vise_host_api_v1* api);
inline void queryVehicleYearAndSeats(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                     std::int32_t& ioYear, std::int32_t& ioSeats);
inline std::uint32_t queryVehicleTypeTag(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                         bool& outIsMilitary);
inline std::uint32_t queryVehicleMarketSegmentLabel(const vise_host_api_v1* api, std::uint64_t modelHash64,
                                                    bool isMilitary);
inline std::uint32_t queryVehicleShopLabelByModel(std::uint64_t modelHash64);
inline std::int32_t lookupStorageCap(std::uint64_t modelHash64);
} // namespace ws::hooks_panel

namespace ws::hooks_scooter {

struct HookSlot {
    const char* name;
    std::uint64_t rva;
    std::array<std::uint8_t, 8> prologue;
    void* detour;
    void* original{};
    vise_handle_t handle{};
};

static constexpr std::uint32_t kHashHudProvider    = 0xC7258F1Eu; // UiHudDataProvider
static constexpr std::uint32_t kHashPickerProvider = 0x5AA04BB4u; // UiPickerPanelDataProvider
static constexpr std::uint32_t kHashScooterBros    = 0x824B06CFu; // UiVehicleManagement
static constexpr std::uint32_t kChanCellphone      = 0xC44A10D7u;
static constexpr std::uint32_t kMsgFocused         = 0x984750E7u;
static constexpr std::uint32_t kMsgAction          = 0xB841988Cu;
static constexpr std::uint32_t kParamVehicleCard   = joaat32_ci("VEHICLE_CARD"); // 0x2550B557: Select vehicle card (A -> enter Service submenu)
static constexpr std::uint32_t kParamExit          = joaat32_ci("EXIT");         // 0x728E4B44: Back (B)
static_assert(kParamVehicleCard == 0x2550B557u);
static_assert(kParamExit        == 0x728E4B44u);

static constexpr std::uint32_t kVisSlotPickerStatPanel = 0x6Bu; // UI_VISIBILITY_SLOT_PICKER_STAT_INFO_PANEL

using FnPeekMsgCore         = std::uint8_t (*)(std::uint64_t queueMgr, std::uint32_t channel, void* outMsg);
using FnUpdateVisTree       = void (*)(std::uint64_t slotNode, std::uint64_t mgr, std::uint32_t parentState);
using FnDbRegister          = void (*)(std::uint32_t, const std::uint64_t*);
using FnDbUnregister        = void (*)(const std::uint64_t*);
using FnNotifyArrayAll      = void (*)(std::uint64_t listFieldAddr);
using FnNotifyArrayAddedAt  = void (*)(std::uint64_t listFieldAddr, std::int32_t idx);

static constexpr std::uint64_t kRvaNotifyArrayAllInner   = Rvas1021::kNotifyArrayAllInner;
static constexpr std::uint64_t kRvaNotifyArrayAddedInner = Rvas1021::kNotifyArrayAddedInner;
static constexpr std::uint64_t kRvaGcPinObject           = Rvas1021::kGcPinObject;
static constexpr std::uint64_t kRvaGcUnpinObject         = Rvas1021::kGcUnpinObject;
using FnGcPinObject   = std::int32_t (*)(std::uint64_t obj);
using FnGcUnpinObject = void (*)(std::int32_t handle);
inline std::atomic<std::uint64_t> g_imageBase{0};

// RAGE VM GC root pins for LocalizedText* pointers stored in our static C++ structs
// (prevents RAGE VM GC from reclaiming makeLoc / modelLoc / Page 2 valueLoc / ratingLoc while visible!).
inline std::array<std::int32_t, 24> g_gcPins{};
inline std::size_t g_gcPinCount = 0;

inline void unpinAllLocTexts() {
    const std::uint64_t base = g_imageBase.load(std::memory_order_acquire);
    if (base == 0 || g_gcPinCount == 0) {
        g_gcPinCount = 0;
        return;
    }
    const auto fnUnpin = reinterpret_cast<FnGcUnpinObject>(base + kRvaGcUnpinObject);
    for (std::size_t i = 0; i < g_gcPinCount; ++i) {
        if (g_gcPins[i] >= 0) fnUnpin(g_gcPins[i]);
    }
    g_gcPinCount = 0;
}

inline std::uint64_t pinLocText(std::uint64_t loc) {
    if (loc == 0) return 0;
    const std::uint64_t base = g_imageBase.load(std::memory_order_acquire);
    if (base != 0 && g_gcPinCount < g_gcPins.size()) {
        const auto fnPin = reinterpret_cast<FnGcPinObject>(base + kRvaGcPinObject);
        const std::int32_t h = fnPin(loc);
        if (h >= 0) g_gcPins[g_gcPinCount++] = h;
    }
    return loc;
}

// Only an unplaced icon for formatted text, as in 0x28810676::00FFD1.
// Never modify the vehicle's actual map blip.
inline std::uint32_t g_bagBlip{};
inline std::uint32_t bagBlip(const vise_host_api_v1* api) {
    weapons::Natives n{api};
    if (g_bagBlip && n.invoke(0xBF7F4C4E327D05E8ULL, {g_bagBlip})) return g_bagBlip;
    g_bagBlip = std::uint32_t(n.invoke(0x3D69D139C1A6C206ULL, {0xF2EDB419u}));
    if (!g_bagBlip || g_bagBlip == UINT32_MAX || !n.invoke(0xBF7F4C4E327D05E8ULL, {g_bagBlip}))
        g_bagBlip = 0;
    return g_bagBlip;
}
inline void releaseBagBlip(const vise_host_api_v1* api) {
    if (!g_bagBlip) return;
    weapons::Natives n{api};
    alignas(16) std::uint64_t handle = g_bagBlip;
    if (n.invoke(0xBF7F4C4E327D05E8ULL, {handle}))
        n.invoke(0xB8555AB50D3C3625ULL, {reinterpret_cast<std::uint64_t>(&handle)});
    if (n.ok) g_bagBlip = 0;
}

constexpr std::uint32_t kBagsLabel = 0x9278A4D0u;
constexpr std::uint64_t kBadgeField = 0x68; // _secondaryLabelSubheaderRawText
inline std::uint64_t badgeText(const vise_host_api_v1* api) {
    const auto blip = bagBlip(api);
    return blip ? hooks_panel::createNativeIntLocTextWithLabel(0x181F2823u, static_cast<int>(blip)) : 0;
}
struct BagLine {
    std::uint64_t count{}, amount{};
    bool icon{};
};
template<class Pin>
inline BagLine bagLine(const vise_host_api_v1* api, bags::Result data, Pin pin) {
    BagLine line{};
    if (data.count < 0) {
        line.amount = pin(hooks_panel::createNativeLabelLocText(0x9F59F80Au));
        return line;
    }
    line.count = pin(hooks_panel::createNativeIntLocTextWithLabel(0xC777F9C9u, data.count));
    if (!line.count) return {};
    line.amount = pin(data.maximum >= 0
        ? hooks_panel::createNativeIntLocTextWithLabel(0x381448CEu, data.maximum)
        : hooks_panel::createNativeLabelLocText(0x9F59F80Au));
    if (!line.amount) return {};
    if (const auto blip = bagBlip(api)) {
        if (const auto text = pin(hooks_panel::prefixBagIcon(blip, line.amount))) {
            line.amount = text;
            line.icon = true;
        }
    }
    return line;
}

// Captured permanent RAGE VM typeInfo pointers (never move with GC!)
inline std::atomic<std::uint64_t> g_hudProviderTi{0};
inline std::atomic<std::uint64_t> g_statPanelTi{0};
inline std::atomic<std::uint64_t> g_listTi{0};
inline std::atomic<std::uint64_t> g_arrTi{0};
// Verified permanent offsets from StatPanel typeInfo (spTi) on build 1.0.2.1:
//   barTi       = spTi + 0x2A80   (+10880)
//   wrapperTi   = spTi + 0x262F0  (+156400)
//   detailRowTi = spTi - 0x18458  (-99416)
// Verified MV_HUD rage__fwuiUIItemCreatorConversion case-sensitive JOAAT32 keys:
//   uiInfoPanelStatMeterItem = 0x595E9DB1
//   LabelBanner              = 0x3CDA1865
static constexpr std::uint64_t kDeltaBarTi        = 0x2A80ULL;
static constexpr std::uint64_t kDeltaWrapperTi    = 0x262F0ULL;
static constexpr std::uint64_t kDeltaDetailRowTi  = 0x18458ULL; // subtracted from spTi
static constexpr std::uint32_t kKeyStatMeterItem  = 0x595E9DB1u;
static constexpr std::uint32_t kKeyLabelBanner    = 0x3CDA1865u;

inline std::atomic<std::uint64_t> g_barTi{0};
inline std::atomic<std::uint64_t> g_rcTi{0};
inline std::atomic<std::uint64_t> g_wrapperTi{0};
inline std::atomic<std::uint32_t> g_wrapperKey{kKeyStatMeterItem};
inline std::atomic<std::uint32_t> g_arrStride{8};
inline std::atomic<std::uint64_t> g_detailRowTi{0};
inline std::atomic<std::uint32_t> g_detailKey{kKeyLabelBanner};
inline std::atomic<std::uint64_t> g_scooterTi{0};
inline std::atomic<std::int32_t>  g_scooterPage{0}; // 0=Stats (5 bars), 1=Specs (details)
inline std::atomic<bool>          g_prevR3Down{false};
inline std::array<std::uint8_t, 0x28> g_arrHeaderBytes{};
inline std::atomic<bool> g_hasArrHeader{false};

static constexpr std::uint64_t kNativeGetMakeNameHashFromModel = 0xC25D404CF77FA2CDULL;
static constexpr std::uint64_t kNativeGetDisplayNameFromModel  = 0x18E48FD30685E9FAULL;
static constexpr std::uint64_t kNativeIsControlJustPressed     = 0xE224B6D0A7FBE8EFULL;
static constexpr std::uint64_t kNativeIsControlPressed         = 0x6A8DA5B50C5DE432ULL;
static constexpr std::uint64_t kNativeSetControlValueNextFrame = 0x045C4FA1175DA798ULL;
static constexpr std::uint64_t kNativeGetPauseStateFlags       = 0x720E1FEEB8C2F549ULL;
static constexpr std::uint32_t kInputGameMenuRs                = joaat32_ci("INPUT_GAME_MENU_RS");
static constexpr std::uint32_t kVisSlotCash                    = 5u; // UI_VISIBILITY_SLOT_CASH (auto-hides in Pause/Photo/Cutscene)

inline std::atomic<bool>      g_pauseOrOverlayActive{false};
inline std::atomic<bool>      g_inSubmenu{false};
inline std::atomic<ULONGLONG> g_lastPageFlipTick{0};
inline std::atomic<ULONGLONG> g_lastRegTick{0};
inline std::atomic<ULONGLONG> g_waitOvrStartTick{0};

struct LuauScooterOverride {
    std::uint64_t modelHash64 = 0;
    bool hasStats = false;
    std::array<float, 5> bars{};
    std::int32_t road = 0;
    std::int32_t offroad = 0;
    std::int32_t storageCap = 0;
    std::uint32_t typeHash = 0;
};
inline SRWLOCK g_ovrLock = SRWLOCK_INIT;
inline LuauScooterOverride g_luauOvr{};
inline std::uint64_t g_lastEmittedFocusModel = 0;

// One native UiPickerPanelDataProvider. Hotel focus is supplied by the
// interaction menu on the script thread, never by a fake phone card.
struct HotelFocus {
    std::uint64_t model{};
    std::uint32_t id{}, revision{};
    bool operator==(const HotelFocus&) const = default;
};
inline HotelFocus g_hotelFocus{}, g_hotelReply{};
inline std::array<std::uint64_t,2> g_hotelVehicle{}; // Script thread, valid only with the matching focus.
inline LuauScooterOverride g_hotelStats{};

inline int hotelSeatCount(const vise_host_api_v1* api, const HotelFocus& focus,
                          const std::array<std::uint64_t,2>& vehicle, int fallback) {
    const auto [lo,hi] = vehicle;
    if (!(lo || hi)) return fallback;
    weapons::Natives n{api};
    if (!n.invoke(0xD1F0E9882BD42914ULL,{lo,hi}) ||
        n.invoke(0x6DEF2C9A2589560CULL,{lo,hi}) != focus.model ||
        std::uint32_t(n.invoke(0x889D0264BB249D8DULL,{lo,hi,0x45EEBD7Du})) != focus.id)
        return fallback;
    const auto usable = n.invoke(NativeHash::kAvailableSeats,{lo,hi,1});
    return usable > 0 && usable <= 20 ? static_cast<int>(usable) : fallback;
}

// Direct pointers to inner DATABINDING register/unregister functions (set by ws_hooks_lists)
inline std::atomic<void*> g_fnDbRegister{nullptr};
inline std::atomic<void*> g_fnDbUnregister{nullptr};

// Live Scooter Bros tracking
struct ScooterCard {
    std::uint64_t modelHash64 = 0;
    std::uint64_t makeTexHash = 0;
    bool isEmpty = false;
    bool valid = false;
};

static constexpr std::int32_t kMaxScooterCards = 512; // supports vanilla garages + ViceGarage (up to 400+ vehicles)
inline SRWLOCK g_scLock = SRWLOCK_INIT;
inline std::array<ScooterCard, static_cast<std::size_t>(kMaxScooterCards)> g_cards{};
inline std::uint64_t g_pendingModel = 0;
inline std::uint64_t g_pendingMakeTex = 0;
inline ULONGLONG     g_pendingModelTick = 0;

inline std::atomic<std::uint64_t> g_scooterPtr{0};
inline std::atomic<bool>          g_scooterOpen{false};
inline std::atomic<std::int32_t>  g_focusedUid{-1};
inline bags::Target scooterTarget() {
    const int uid = g_focusedUid.load();
    if (!g_scooterOpen.load() || uid < 0 || uid >= kMaxScooterCards) return {};
    AcquireSRWLockShared(&g_scLock);
    const auto card = g_cards[static_cast<std::size_t>(uid)];
    ReleaseSRWLockShared(&g_scLock);
    if (!card.valid || card.isEmpty || !card.modelHash64) return {};
    return {bags::Screen::Scooter, card.modelHash64, 0, std::uint32_t(uid)};
}
inline std::atomic<bool>          g_panelDirty{false};
inline std::atomic<bool>          g_panelHide{false};
inline std::atomic<std::uint64_t> g_lastPeekSig{0};

// Static C++ DataBinding backing structures (outside RAGE VM GC heap!)
struct alignas(16) FakeObjArray6 {
    std::uint64_t typeInfo;   // +0x00
    std::uint32_t len;        // +0x08
    std::uint32_t pad0C;      // +0x0C
    std::uint32_t stride;     // +0x10
    std::uint32_t pad14[5];   // +0x14..+0x27
    std::uint64_t elems[6];   // +0x28..+0x57
    std::uint64_t pad58;
};
static_assert(offsetof(FakeObjArray6, len)    == 0x08);
static_assert(offsetof(FakeObjArray6, stride) == 0x10);
static_assert(offsetof(FakeObjArray6, elems)  == 0x28);

struct alignas(16) FakeListObj {
    std::uint64_t typeInfo;   // +0x00
    std::uint64_t arrPtr;     // +0x08
    std::int32_t  count;      // +0x10
    std::int32_t  version;    // +0x14
    std::uint64_t pad18;      // +0x18 (16-byte alignment padding)
};
static_assert(offsetof(FakeListObj, arrPtr) == 0x08);
static_assert(offsetof(FakeListObj, count)  == 0x10);

struct alignas(16) FakeStatPanel {
    std::uint8_t bytes[0x110]{};
};

struct alignas(16) FakeHudProvider {
    std::uint64_t typeInfo;   // +0x00 (UiHudDataProvider typeInfo, has 0x15E46DAB at +0x18!)
    std::uint64_t pad08;      // +0x08
    std::uint64_t pad10;      // +0x10
    std::uint64_t panelPtr;   // +0x18 (_statInfoPanelData)
    std::uint64_t pad20[12];  // +0x20..+0x7F zeroed safely
};
static_assert(offsetof(FakeHudProvider, panelPtr) == 0x18);

struct alignas(16) FakeBarWrapper {
    std::uint64_t typeInfo;   // +0x00 (wrapper typeInfo)
    std::uint64_t itemPtr;    // +0x08 (f_8 = StatBarData*)
    std::uint32_t templateId; // +0x10 (f_10 = template key)
    std::uint32_t pad14;      // +0x14
    std::uint64_t pad18;      // +0x18
};
static_assert(offsetof(FakeBarWrapper, itemPtr)    == 0x08);
static_assert(offsetof(FakeBarWrapper, templateId) == 0x10);

struct alignas(16) FakeDetailRow {
    std::uint64_t typeInfo;   // +0x00 (type_139BF5C754FA8099 = LabelBanner)
    std::uint32_t labelHash;  // +0x08 (0x8009F4BA Type, 0xE4C7375A Era, 0x8FD61782 Seats, 0xD514BF5E Storage)
    std::uint32_t pad0C;      // +0x0C
    std::uint64_t pad10;      // +0x10
    std::uint64_t pad18;      // +0x18
    std::uint64_t valueLoc;   // +0x20 (LocalizedText* _valueRawText)
    std::uint64_t secondaryLoc; // +0x28 _valueSecondaryRawText
    std::uint8_t  hasValue;   // +0x30 (bool)
    std::uint8_t  hasSecondary;
    std::uint8_t  pad32[0x1E]; // includes color fields and texture through +0x40
};
static_assert(offsetof(FakeDetailRow, labelHash) == 0x08);
static_assert(offsetof(FakeDetailRow, valueLoc)  == 0x20);
static_assert(offsetof(FakeDetailRow, hasValue)  == 0x30);
static_assert(offsetof(FakeDetailRow, secondaryLoc) == 0x28);
static_assert(offsetof(FakeDetailRow, hasSecondary) == 0x31 && sizeof(FakeDetailRow) == 0x50);

// Permanent single-instance DataBinding backing objects (registered ONCE per Scooter Bros session,
// updated in-place via native notifyFieldDirect / fnNotifyArrayAll - zero fnUnreg/fnReg churn!).
inline FakeHudProvider g_fakeProvider{};
inline FakeStatPanel   g_fakePanel{};
inline FakeListObj     g_fakeList{};
inline FakeObjArray6   g_fakeArr{};
inline FakeBarWrapper  g_barWrappers[5]{};
inline StatBarData     g_bars[5]{};
inline FakeBarWrapper  g_detailWrappers[6]{};
inline FakeDetailRow   g_details[6]{};
inline RacingClassData g_rc{};

struct SpecRowDef {
    std::uint32_t lbl;
    std::uint64_t val, secondary{};
};
inline void bindDetails(const SpecRowDef (&specs)[6], std::uint64_t dTi, std::uint64_t wTi, std::uint32_t dKey) {
    for (std::size_t i = 0; i < std::size(specs); ++i) {
        auto& r = g_details[i];
        auto& w = g_detailWrappers[i];
        r = {};
        w = {};
        g_fakeArr.elems[i] = 0;
        if (i >= g_fakeArr.len) continue;
        r.typeInfo = dTi;
        r.labelHash = specs[i].lbl;
        r.valueLoc = specs[i].val;
        r.hasValue = r.valueLoc != 0;
        r.secondaryLoc = specs[i].secondary; // SP_Banner_Values renders secondary first.
        r.hasSecondary = r.secondaryLoc != 0;
        w.typeInfo = wTi;
        w.itemPtr = reinterpret_cast<std::uint64_t>(&r);
        w.templateId = dKey;
        g_fakeArr.elems[i] = reinterpret_cast<std::uint64_t>(&w);
    }
}

inline std::uint64_t g_fakeProviderPtr = 0;
inline bool          g_pickerRegistered = false;
inline ULONGLONG     g_pendingFinalUnregTick = 0; // start tick of visible=0 flush phase before final fnUnreg
inline std::int32_t  g_lastRenderedPage = -1;
inline std::atomic<bool>          g_forcePickerVisible{false};
inline std::atomic<bool>          g_pickerClearing{false};
inline std::atomic<std::uint32_t> g_pickerClearUiFrames{0};
inline std::atomic<bool>          g_pickerSlotWasForced{false};
inline std::atomic<bool>          g_pickerEverShown{false};
// Track legitimate vanilla 0x5AA04BB4 (UiPickerPanelDataProvider) registrations so our slot 0x6B guard
// blocks stale car panels in non-stat Pickers (gym weights, races) while leaving vanilla stat Pickers untouched.
inline std::atomic<std::uint64_t> g_vanillaPickerPtr{0};
inline std::atomic<std::uint64_t> g_vanillaPickerTi{0};
inline std::atomic<bool>          g_vanillaPickerActive{false};

// Pay 'n' Spray: skip redundant empty collapsed 3rd page (shared func_80B6D9 -> 0x044629E0(0))
// by waiting for R3 release and pulsing INPUT_GAME_MENU_RS once via PAD::SET_CONTROL_VALUE_NEXT_FRAME!
// State: 0=idle, 1=armed (wait R3 release), 2=pulsed group 2 (wait wrap), 3=pulsed group 0 fallback.
inline std::atomic<int>       g_shopSkipState{0};
inline std::atomic<ULONGLONG> g_shopSkipArmTick{0};
inline std::atomic<ULONGLONG> g_shopSkipPulseTick{0};

inline void requestShopSkipCollapsedPage() {
    const ULONGLONG now = GetTickCount64();
    g_shopSkipArmTick.store(now, std::memory_order_relaxed);
    g_shopSkipState.store(1, std::memory_order_release);
}

inline bool showHotel(HotelFocus next) {
    if (g_scooterOpen.load() || g_vanillaPickerActive.load() || g_state.shopMenuOpen.load() ||
        g_state.cameraAppOpen.load() || !g_state.getConfig().hotelEnabled) next = {};
    if (next == g_hotelFocus) return next.model != 0;
    if (!g_hotelFocus.model || !next.model) g_scooterPage = 0;
    AcquireSRWLockExclusive(&g_ovrLock);
    g_hotelFocus = next;
    ReleaseSRWLockExclusive(&g_ovrLock);
    g_lastEmittedFocusModel = 0;
    if (next.model) {
        char payload[128]{};
        std::snprintf(payload, sizeof(payload),
            R"({"modelHex":"%016llX","id":%u,"revision":%u})", next.model, next.id, next.revision);
        g_state.pushEvent("ws:hotel:focus", payload);
        g_waitOvrStartTick = GetTickCount64();
        g_panelDirty = true;
    } else {
        g_panelHide = true;
    }
    return next.model != 0;
}

inline void onApplyFromLuau(std::string_view sv) {
    const std::uint64_t model = jsonHex64(sv, "modelHex", 0);
    if (model == 0) return;
    LuauScooterOverride next{};
    next.modelHash64 = model;
    next.hasStats    = jsonFloatArray5(sv, "bars", next.bars);
    next.road        = jsonInt(sv, "road", 0);
    next.offroad     = jsonInt(sv, "offroad", 0);
    next.storageCap  = jsonInt(sv, "storageCap", 0);
    next.typeHash    = jsonU32(sv, "typeHash", 0);

    AcquireSRWLockExclusive(&g_ovrLock);
    const auto revision = jsonU32(sv, "revision", 0);
    if (revision) {
        const HotelFocus reply{model, jsonU32(sv, "id", 0), revision};
        if (reply != g_hotelFocus) {
            ReleaseSRWLockExclusive(&g_ovrLock);
            return;
        }
        g_hotelReply = reply;
        g_hotelStats = next;
    } else g_luauOvr = next;
    ReleaseSRWLockExclusive(&g_ovrLock);

    if (revision || g_scooterOpen.load(std::memory_order_relaxed)) {
        g_panelDirty.store(true, std::memory_order_release);
    }
}

inline void probeLog(const char* msg) {
    if (!msg) return;
    g_state.diagLog(msg);
}

inline std::uint64_t safeQword(std::uint64_t addr) {
    std::uint64_t v = 0;
    if (isCanonicalAddr(addr, 8)) readVal(addr, v);
    return v;
}

inline void onDbRegister(std::uint32_t hash, std::uint64_t ptr) {
    if (hash == kHashHudProvider && isCanonicalAddr(ptr, 0x20)) {
        const std::uint64_t hudTi = safeQword(ptr);
        const std::uint64_t p18   = safeQword(ptr + 0x18ULL);
        const std::uint64_t spTi  = safeQword(p18);
        const std::uint64_t lPtr  = safeQword(p18 + 0x98ULL);
        const std::uint64_t lTi   = safeQword(lPtr);
        const std::uint64_t aPtr  = safeQword(lPtr + 0x08ULL);
        const std::uint64_t aTi   = safeQword(aPtr);
        const std::uint64_t rcPtr = safeQword(p18 + 0xF0ULL);
        const std::uint64_t rcTi  = safeQword(rcPtr);

        if (hudTi) g_hudProviderTi.store(hudTi, std::memory_order_relaxed);
        if (spTi) {
            g_statPanelTi.store(spTi, std::memory_order_relaxed);
            const std::uint64_t candBarTi = spTi + kDeltaBarTi;
            if (isCanonicalAddr(candBarTi, 0x20)) {
                g_barTi.store(candBarTi, std::memory_order_release);
            }
            const std::uint64_t candWrapTi = spTi + kDeltaWrapperTi;
            if (isCanonicalAddr(candWrapTi, 0x20)) {
                g_wrapperTi.store(candWrapTi, std::memory_order_release);
            }
            if (spTi > kDeltaDetailRowTi + 0x10000ULL) {
                const std::uint64_t candDetTi = spTi - kDeltaDetailRowTi;
                if (isCanonicalAddr(candDetTi, 0x20)) {
                    g_detailRowTi.store(candDetTi, std::memory_order_release);
                }
            }
        }
        if (lTi)   g_listTi.store(lTi, std::memory_order_relaxed);
        if (aTi) {
            g_arrTi.store(aTi, std::memory_order_relaxed);
            std::array<std::uint8_t, 0x28> hdr{};
            if (isCanonicalAddr(aPtr, 0x28) && readable(aPtr, hdr.data(), hdr.size())) {
                g_arrHeaderBytes = hdr;
                g_hasArrHeader.store(true, std::memory_order_release);
            }
        }
        if (rcTi)  g_rcTi.store(rcTi, std::memory_order_relaxed);

        if (g_state.diagnostics()) {
            char buf[256]{};
            std::snprintf(buf, sizeof(buf),
                          "[WS-SC] boot TIs: hud=0x%llX panel=0x%llX list=0x%llX arr=0x%llX rc=0x%llX bar=0x%llX",
                          static_cast<unsigned long long>(hudTi),
                          static_cast<unsigned long long>(spTi),
                          static_cast<unsigned long long>(lTi),
                          static_cast<unsigned long long>(aTi),
                          static_cast<unsigned long long>(rcTi),
                          static_cast<unsigned long long>(g_barTi.load(std::memory_order_relaxed)));
            probeLog(buf);
        }
    } else if (hash == kHashPickerProvider) {
        const std::uint64_t selfPtr = reinterpret_cast<std::uint64_t>(&g_fakeProvider);
        if (ptr != 0 && ptr != selfPtr) {
            g_vanillaPickerPtr.store(ptr, std::memory_order_relaxed);
            const std::uint64_t vTi = safeQword(ptr);
            if (vTi != 0) g_vanillaPickerTi.store(vTi, std::memory_order_relaxed);
            g_vanillaPickerActive.store(true, std::memory_order_release);
            // Yield slot 0x6B immediately if we were in the middle of a Scooter Bros clear flush
            if (g_pickerClearing.exchange(false, std::memory_order_acq_rel)) {
                g_forcePickerVisible.store(false, std::memory_order_release);
            }
            if (g_state.diagnostics()) {
                char buf[128]{};
                std::snprintf(buf, sizeof(buf), "[WS-SC] vanilla 0x5AA04BB4 REGISTERED ptr=0x%llX",
                              static_cast<unsigned long long>(ptr));
                probeLog(buf);
            }
        }
    } else if (hash == kHashScooterBros) {
        const std::uint64_t scTi = safeQword(ptr);
        if (scTi != 0) g_scooterTi.store(scTi, std::memory_order_relaxed);
        g_scooterPtr.store(ptr, std::memory_order_relaxed);
        g_scooterOpen.store(true, std::memory_order_relaxed);
        g_inSubmenu.store(false, std::memory_order_relaxed);
        g_focusedUid.store(-1, std::memory_order_relaxed);
        g_scooterPage.store(0, std::memory_order_relaxed);
        g_waitOvrStartTick.store(0, std::memory_order_relaxed);
        g_lastPeekSig.store(0, std::memory_order_relaxed);
        AcquireSRWLockExclusive(&g_scLock);
        g_cards = {};
        g_pendingModel = 0;
        g_pendingMakeTex = 0;
        g_pendingModelTick = 0;
        ReleaseSRWLockExclusive(&g_scLock);
        if (g_state.diagnostics()) {
            char buf[128]{};
            std::snprintf(buf, sizeof(buf), "[WS-SC] ScooterBros OPEN ptr=0x%llX ti=0x%llX",
                          static_cast<unsigned long long>(ptr), static_cast<unsigned long long>(scTi));
            probeLog(buf);
        }
    }
}

inline void onDbUnregister(std::uint64_t ptr) {
    if (ptr == 0 || ptr == reinterpret_cast<std::uint64_t>(&g_fakeProvider)) return;
    if (g_vanillaPickerActive.load(std::memory_order_acquire)) {
        const std::uint64_t vPtr = g_vanillaPickerPtr.load(std::memory_order_relaxed);
        const std::uint64_t vTi  = g_vanillaPickerTi.load(std::memory_order_relaxed);
        if ((vPtr != 0 && ptr == vPtr) || (vTi != 0 && safeQword(ptr) == vTi)) {
            g_vanillaPickerActive.store(false, std::memory_order_release);
            g_vanillaPickerPtr.store(0, std::memory_order_relaxed);
            probeLog("[WS-SC] vanilla 0x5AA04BB4 UNREGISTERED");
        }
    }
    const std::uint64_t scPtr = g_scooterPtr.load(std::memory_order_relaxed);
    const std::uint64_t scTi  = g_scooterTi.load(std::memory_order_relaxed);
    const bool matchPtr = (scPtr != 0 && ptr == scPtr);
    const bool matchTi  = (scTi != 0 && g_scooterOpen.load(std::memory_order_relaxed) && safeQword(ptr) == scTi);
    if (matchPtr || matchTi) {
        g_scooterOpen.store(false, std::memory_order_relaxed);
        g_inSubmenu.store(false, std::memory_order_relaxed);
        g_scooterPtr.store(0, std::memory_order_relaxed);
        g_panelDirty.store(false, std::memory_order_relaxed);
        g_panelHide.store(true, std::memory_order_release);
        if (g_state.diagnostics()) {
            char buf[128]{};
            std::snprintf(buf, sizeof(buf), "[WS-SC] ScooterBros CLOSED (matchPtr=%d matchTi=%d ptr=0x%llX)",
                          matchPtr ? 1 : 0, matchTi ? 1 : 0, static_cast<unsigned long long>(ptr));
            probeLog(buf);
        }
    }
}

inline void onDetailRowSeen(std::uint64_t rowAddr) {
    if (g_detailRowTi.load(std::memory_order_relaxed) == 0 && isCanonicalAddr(rowAddr, 8)) {
        const std::uint64_t ti = safeQword(rowAddr);
        if (ti != 0) {
            g_detailRowTi.store(ti, std::memory_order_release);
            if (g_state.diagnostics()) {
                const std::uint64_t spTi = g_statPanelTi.load(std::memory_order_relaxed);
                char buf[160]{};
                std::snprintf(buf, sizeof(buf), "[WS-SC] captured detailRowTi=0x%llX (dSp=%+lld)",
                              static_cast<unsigned long long>(ti),
                              static_cast<long long>(static_cast<std::int64_t>(ti - spTi)));
                probeLog(buf);
            }
        }
    }
}

inline void onBarWrapperSeen(std::uint64_t wrapperAddr, std::uint64_t barAddr, std::uint64_t arrAddr);

inline void onLivePanelSeen(std::uint64_t panelAddr) {
    if (!isCanonicalAddr(panelAddr, 0x100)) return;

    // One-time dump of live panel header fields (0x08..0x58) + _dynamicItems wrapper structure!
    static std::atomic<bool> s_dumpedPanel{false};
    std::uint64_t listObj = 0, arrObj = 0;
    std::uint32_t count = 0, stride = 0;
    if (!readVal(panelAddr + 0x98ULL, listObj) || !isCanonicalAddr(listObj, 0x18)) return;
    if (!readVal(listObj + 0x08ULL, arrObj) || !readVal(listObj + 0x10ULL, count)) return;
    if (!isCanonicalAddr(arrObj, 0x30) || count < 1 || count > 16) return;
    if (!readVal(arrObj + 0x10ULL, stride)) return;

    if (g_state.diagnostics() && !s_dumpedPanel.exchange(true, std::memory_order_relaxed)) {
        std::uint64_t p28 = safeQword(panelAddr + 0x28ULL);
        std::uint64_t p30 = safeQword(panelAddr + 0x30ULL);
        std::uint64_t p40 = safeQword(panelAddr + 0x40ULL);
        std::uint64_t p48 = safeQword(panelAddr + 0x48ULL);
        std::uint64_t p50 = safeQword(panelAddr + 0x50ULL);
        std::uint64_t p58 = safeQword(panelAddr + 0x58ULL);
        std::uint64_t e0  = safeQword(arrObj + 0x28ULL);
        std::uint64_t e1  = safeQword(arrObj + 0x30ULL);
        std::uint64_t e2  = safeQword(arrObj + 0x38ULL);
        char buf[320]{};
        std::snprintf(buf, sizeof(buf),
                      "[WS-SC] livePanel cnt=%u stride=%u p28=0x%llX p48=0x%llX p50=0x%llX p58=0x%llX | e0=0x%llX e1=0x%llX e2=0x%llX",
                      count, stride,
                      static_cast<unsigned long long>(p28), static_cast<unsigned long long>(p48),
                      static_cast<unsigned long long>(p50), static_cast<unsigned long long>(p58),
                      static_cast<unsigned long long>(e0), static_cast<unsigned long long>(e1),
                      static_cast<unsigned long long>(e2));
        probeLog(buf);
        (void)p30; (void)p40;
    }

    if (stride == 8) {
        const std::uint64_t entry = safeQword(arrObj + 0x28ULL);
        if (isCanonicalAddr(entry, 0x18)) {
            const std::uint64_t inner = safeQword(entry + 0x08ULL);
            StatBarData check{};
            if (isCanonicalAddr(inner, sizeof(StatBarData)) && readVal(inner, check) &&
                GameHash::statIndex(check.labelHash) >= 0 && validStatBar(check)) {
                onBarWrapperSeen(entry, inner, arrObj);
            } else {
                // Dump entry[0..0x20] once so we see exact layout even if inner wasn't at +0x08!
                static std::atomic<bool> s_dumpedEntry{false};
                if (g_state.diagnostics() && !s_dumpedEntry.exchange(true, std::memory_order_relaxed)) {
                    char buf[256]{};
                    std::snprintf(buf, sizeof(buf),
                                  "[WS-SC] entry0 @0x%llX: q0=0x%llX q8=0x%llX q10=0x%llX q18=0x%llX",
                                  static_cast<unsigned long long>(entry),
                                  static_cast<unsigned long long>(safeQword(entry + 0x00ULL)),
                                  static_cast<unsigned long long>(safeQword(entry + 0x08ULL)),
                                  static_cast<unsigned long long>(safeQword(entry + 0x10ULL)),
                                  static_cast<unsigned long long>(safeQword(entry + 0x18ULL)));
                    probeLog(buf);
                }
            }
        }
    }
}

inline void onBarWrapperSeen(std::uint64_t wrapperAddr, std::uint64_t barAddr, std::uint64_t arrAddr) {
    const std::uint64_t wTi = safeQword(wrapperAddr);
    const std::uint64_t bTi = safeQword(barAddr);
    std::uint32_t key = 0;
    readVal(wrapperAddr + 0x10ULL, key);

    const bool firstW = (wTi != 0 && g_wrapperTi.exchange(wTi, std::memory_order_release) == 0);
    if (bTi != 0) g_barTi.store(bTi, std::memory_order_release);
    if (key != 0) g_wrapperKey.store(key, std::memory_order_release);

    if (firstW) {
        std::array<std::uint8_t, 0x28> hdr{};
        if (isCanonicalAddr(arrAddr, 0x28) && readable(arrAddr, hdr.data(), hdr.size())) {
            g_arrHeaderBytes = hdr;
            g_hasArrHeader.store(true, std::memory_order_release);
        }
        if (g_state.diagnostics()) {
            const std::uint64_t spTi = g_statPanelTi.load(std::memory_order_relaxed);
            const std::int64_t dWrap = static_cast<std::int64_t>(wTi - spTi);
            const std::int64_t dBar  = static_cast<std::int64_t>(bTi - spTi);
            char buf[256]{};
            std::snprintf(buf, sizeof(buf),
                          "[WS-SC] captured wrapperTi=0x%llX (dSp=%+lld) barTi=0x%llX (dSp=%+lld) key=0x%08X",
                          static_cast<unsigned long long>(wTi), static_cast<long long>(dWrap),
                          static_cast<unsigned long long>(bTi), static_cast<long long>(dBar),
                          key);
            probeLog(buf);
        }
    }
}

inline void onBarTypeSeen(std::uint64_t barAddr, std::uint64_t rcAddr) {
    if (g_barTi.load(std::memory_order_relaxed) == 0 && isCanonicalAddr(barAddr, 8)) {
        const std::uint64_t ti = safeQword(barAddr);
        if (ti != 0) {
            g_barTi.store(ti, std::memory_order_relaxed);
            if (g_state.diagnostics()) {
                char buf[128]{};
                std::snprintf(buf, sizeof(buf), "[WS-SC] captured barTi=0x%llX", static_cast<unsigned long long>(ti));
                probeLog(buf);
            }
        }
    }
    if (g_rcTi.load(std::memory_order_relaxed) == 0 && isCanonicalAddr(rcAddr, 8)) {
        const std::uint64_t ti = safeQword(rcAddr);
        if (ti != 0) {
            g_rcTi.store(ti, std::memory_order_relaxed);
            if (g_state.diagnostics()) {
                char buf[128]{};
                std::snprintf(buf, sizeof(buf), "[WS-SC] captured rcTi=0x%llX", static_cast<unsigned long long>(ti));
                probeLog(buf);
            }
        }
    }
}

// Observe Scooter Bros card _uniqueId (+0x08) and _vehicleMakeTiledTextureId (+0x28, for uid=0) notifications.
inline void onFieldChangedScooter(std::uint64_t fieldAddr) {
    if (!g_scooterOpen.load(std::memory_order_relaxed)) return;
    if (fieldAddr < 0x10028ULL || (fieldAddr % 8ULL) != 0) return;

    const ULONGLONG now = GetTickCount64();

    // Case 1: &card->f_28 (makeTex) catches uid=0 (whose f_8 starts at 0 and skips notifying f_8!)
    {
        const std::uint64_t card0 = fieldAddr - 0x28ULL;
        std::uint64_t makeTex0 = 0;
        std::int32_t uid0 = -1;
        if (readVal(card0 + 0x28ULL, makeTex0) && makeTex0 != 0 &&
            readVal(card0 + 0x08ULL, uid0) && uid0 == 0) {
            bool rec0 = false;
            std::uint64_t m0 = 0;
            AcquireSRWLockExclusive(&g_scLock);
            if (!g_cards[0].valid && g_pendingModel != 0 && now <= g_pendingModelTick + 100ULL &&
                makeTex0 == g_pendingMakeTex) {
                g_cards[0] = {g_pendingModel, g_pendingMakeTex, false, true};
                m0 = g_pendingModel;
                g_pendingModel = 0;
                g_pendingMakeTex = 0;
                rec0 = true;
            }
            ReleaseSRWLockExclusive(&g_scLock);
            if (rec0) {
                if (g_state.diagnostics()) {
                    char buf[160]{};
                    std::snprintf(buf, sizeof(buf), "[WS-SC] map uid=0 -> empty=0 model=0x%016llX",
                                  static_cast<unsigned long long>(m0));
                    probeLog(buf);
                }
                return;
            }
        }
    }

    // Case 2: &card->f_8 (_uniqueId) catches uid=1..63 (both vehicles and empty "Пусто" slots)
    const std::uint64_t cardAddr = fieldAddr - 0x08ULL;
    std::int32_t uid = -1;
    std::uint8_t isEmpty = 0;
    std::uint64_t makeTex = 0;
    if (!readVal(cardAddr + 0x08ULL, uid) || uid < 0 || uid >= kMaxScooterCards) return;
    if (!readVal(cardAddr + 0x30ULL, isEmpty) || isEmpty > 1) return;
    readVal(cardAddr + 0x28ULL, makeTex);

    bool recorded = false;
    std::uint64_t recModel = 0;
    bool recEmpty = false;

    AcquireSRWLockExclusive(&g_scLock);
    if (isEmpty == 1) {
        if (!g_cards[static_cast<std::size_t>(uid)].valid) {
            g_cards[static_cast<std::size_t>(uid)] = {0ULL, 0ULL, true, true};
            recorded = true;
            recEmpty = true;
        }
    } else if (g_pendingModel != 0 && now <= g_pendingModelTick + 100ULL &&
               (makeTex == g_pendingMakeTex || makeTex != 0)) {
        g_cards[static_cast<std::size_t>(uid)] = {g_pendingModel, g_pendingMakeTex, false, true};
        recModel = g_pendingModel;
        g_pendingModel = 0;
        g_pendingMakeTex = 0;
        recorded = true;
    }
    ReleaseSRWLockExclusive(&g_scLock);

    if (recorded) {
        if (g_state.diagnostics()) {
            char buf[160]{};
            std::snprintf(buf, sizeof(buf), "[WS-SC] map uid=%d -> empty=%d model=0x%016llX",
                          uid, recEmpty ? 1 : 0, static_cast<unsigned long long>(recModel));
            probeLog(buf);
        }
    }
}

inline void onGetMakeText(Call* c);
inline std::uint8_t onPeekMessageCore(std::uint64_t queueMgr, std::uint32_t chan, void* outMsg);
inline void onUpdateVisTree(std::uint64_t slotNode, std::uint64_t mgr, std::uint32_t parentState);
inline void onGetStatPanelExpanded(Call* c);
inline void onSetStatPanelExpanded(Call* c);

inline HookSlot slots[] = {
    {"SCOOTER VEHICLE::_GET_VEHICLE_MAKE_TEXT_FROM_MODEL", Rvas1021::kGetMakeTextFromModel, Rvas1021::kPrologueGetMakeTextFromModel, reinterpret_cast<void*>(onGetMakeText)},
    {"SCOOTER UIEVENTS::EVENTS_UI_PEEK_MESSAGE (core)",    Rvas1021::kEventsUiPeekMsgCore, Rvas1021::kPrologueEventsUiPeekMsgCore, reinterpret_cast<void*>(onPeekMessageCore)},
    {"SCOOTER uiVisibilityManager::UpdateTree",            Rvas1021::kUpdateVisTree, Rvas1021::kPrologueUpdateVisTree, reinterpret_cast<void*>(onUpdateVisTree)},
    {"SHOP STAT_PANEL_GET_EXPANDED_PREF",                  Rvas1021::kStatPanelGetExpanded, Rvas1021::kPrologueStatPanelGetExpanded, reinterpret_cast<void*>(onGetStatPanelExpanded)},
    {"SHOP STAT_PANEL_SET_EXPANDED_PREF",                  Rvas1021::kStatPanelSetExpanded, Rvas1021::kPrologueStatPanelSetExpanded, reinterpret_cast<void*>(onSetStatPanelExpanded)},
};

// Always report stat info panel expanded preference as true so Pay 'n' Spray opens on Page 1 (Stats Bars),
// never on the empty collapsed header-only page! (Only caller in game scripts: shared func_81F1EA L384479.)
inline void onGetStatPanelExpanded(Call* c) {
    reinterpret_cast<Handler>(slots[3].original)(c);
    if (c && c->flags >= 0 && c->result && g_state.getConfig().enabled) {
        *c->result = 1ULL;
    }
}

// Intercept shared func_80B6D9 / func_80B783 saving collapsed state (arg=0) when cycling R3 past Page 2 (Specs)
// into the empty collapsed 3rd page: keep saved pref expanded (arg=1) and trigger immediate wrap back to Page 1!
inline void onSetStatPanelExpanded(Call* c) {
    if (c && c->flags >= 0 && c->args && g_state.getConfig().enabled && g_state.shopMenuOpen.load(std::memory_order_relaxed)) {
        const bool expanded = (static_cast<std::uint32_t>(c->args[0]) != 0u);
        if (!expanded) {
            c->args[0] = 1ULL; // never persist collapsed state to profile setting 0x457
            requestShopSkipCollapsedPage();
        } else {
            // Successfully wrapped from collapsed page 2 back to page 0 (Stats Bars)!
            g_shopSkipState.store(0, std::memory_order_release);
        }
    }
    reinterpret_cast<Handler>(slots[4].original)(c);
}

inline void onUpdateVisTree(std::uint64_t slotNode, std::uint64_t mgr, std::uint32_t parentState) {
    const bool wantVis      = g_forcePickerVisible.load(std::memory_order_acquire);
    const bool clearing     = g_pickerClearing.load(std::memory_order_acquire);
    const bool wasForced    = g_pickerSlotWasForced.load(std::memory_order_relaxed);
    const bool everShown    = g_pickerEverShown.load(std::memory_order_acquire);
    const bool vanillaOwner = g_vanillaPickerActive.load(std::memory_order_acquire);
    if ((wantVis || clearing || wasForced || (everShown && !vanillaOwner)) &&
        isCanonicalAddr(mgr, 0x20 + (kVisSlotPickerStatPanel + 1) * 8) &&
        isCanonicalAddr(slotNode, 8)) {
        std::uint64_t pickerSlot = 0;
        if (readVal(mgr + 0x20ULL + static_cast<std::uint64_t>(kVisSlotPickerStatPanel) * 8ULL, pickerSlot) &&
            slotNode == pickerSlot) {
            // Read engine pause booleans directly on UI thread (works even while script tick is paused by Esc/Photo Mode!):
            //   0x07446278 (bit 0), 0x0ABBE2E0 (bit 1), 0x0ABBE2E1 (bit 2) from MISC::_GET_PAUSE_STATE_FLAGS (0x3EB0870).
            bool paused = false;
            const std::uint64_t imgBase = g_imageBase.load(std::memory_order_acquire);
            if (imgBase != 0) {
                std::uint8_t b0 = 0, b1 = 0, b2 = 0;
                readVal(imgBase + 0x07446278ULL, b0);
                readVal(imgBase + 0x0ABBE2E0ULL, b1);
                readVal(imgBase + 0x0ABBE2E1ULL, b2);
                paused = (b0 != 0u || b1 != 0u || b2 != 0u);
            }
            const bool overlayBlocked = paused || ((parentState & 0x0Au) != 0u);
            g_pauseOrOverlayActive.store(overlayBlocked, std::memory_order_relaxed);

            if ((wantVis || clearing) && !overlayBlocked && !vanillaOwner) {
                writeVal<std::uint32_t>(slotNode + 0x04ULL, 1u); // UI_VISIBILITY_STATE_VISIBLE
                parentState = 0u;
                if (!g_pickerSlotWasForced.exchange(true, std::memory_order_relaxed)) {
                    probeLog("[WS-SC] vis slot 0x6B FORCED VISIBLE");
                }
                if (clearing) {
                    g_pickerClearUiFrames.fetch_add(1u, std::memory_order_release);
                }
            } else if (!vanillaOwner && (wasForced || everShown)) {
                // Hard failsafe: once Scooter Bros has used slot 0x6B, keep it HIDDEN whenever Scooter Bros
                // is closed and no vanilla stat Picker has registered 0x5AA04BB4 (prevents Gym / Race leaks!).
                writeVal<std::uint32_t>(slotNode + 0x04ULL, 2u); // UI_VISIBILITY_STATE_HIDDEN
                if (g_pickerSlotWasForced.exchange(false, std::memory_order_relaxed)) {
                    probeLog("[WS-SC] vis slot 0x6B RESTORED HIDDEN");
                }
            }
        }
    }
    reinterpret_cast<FnUpdateVisTree>(slots[2].original)(slotNode, mgr, parentState);
}

inline void onGetMakeText(Call* c) {
    reinterpret_cast<Handler>(slots[0].original)(c);
    if (!g_scooterOpen.load(std::memory_order_relaxed)) return;
    if (!c || c->flags < 0 || !c->args || c->args[0] == 0) return;

    const std::uint64_t model = c->args[0];
    const std::uint64_t makeTex = c->result ? *c->result : 0ULL;
    AcquireSRWLockExclusive(&g_scLock);
    g_pendingModel = model;
    g_pendingMakeTex = makeTex;
    g_pendingModelTick = GetTickCount64();
    ReleaseSRWLockExclusive(&g_scLock);
}

inline std::uint8_t onPeekMessageCore(std::uint64_t queueMgr, std::uint32_t chan, void* outMsg) {
    const std::uint8_t ret = reinterpret_cast<FnPeekMsgCore>(slots[1].original)(queueMgr, chan, outMsg);
    if (ret == 0 || chan != kChanCellphone || !outMsg) return ret;
    if (!g_scooterOpen.load(std::memory_order_relaxed)) return ret;

    const auto outPtr = reinterpret_cast<std::uint64_t>(outMsg);
    if (!isCanonicalAddr(outPtr, 16)) return ret;

    std::uint32_t d[4]{};
    if (!readable(static_cast<std::uintptr_t>(outPtr), d, sizeof(d))) {
        return ret;
    }

    if (d[0] == kMsgAction) {
        if (g_state.diagnostics()) {
            char abuf[128]{};
            std::snprintf(abuf, sizeof(abuf), "[WS-SC] ACTION d1=0x%08X d2=0x%08X d3=0x%08X sub=%d",
                          d[1], d[2], d[3], g_inSubmenu.load(std::memory_order_relaxed) ? 1 : 0);
            probeLog(abuf);
        }
        if (d[2] == kParamVehicleCard) {
            // Entered Vehicle Service submenu (Deliver / Waypoint / Rename): keep panel locked on current vehicle!
            g_inSubmenu.store(true, std::memory_order_relaxed);
        } else if (d[2] == kParamExit) {
            // Pressed Back (B): if we were in the submenu, unlock list focus updates!
            // (If we were on the main list, onDbUnregister closes the panel cleanly.)
            g_inSubmenu.store(false, std::memory_order_relaxed);
        }
    } else if (d[0] == kMsgFocused) {
        // Ignore submenu action button focus (Deliver=0, Waypoint=1, Rename=2) while inside submenu!
        if (!g_inSubmenu.load(std::memory_order_relaxed)) {
            const std::int32_t uid = static_cast<std::int32_t>(d[2]);
            if (uid >= 0 && uid < kMaxScooterCards && g_focusedUid.exchange(uid, std::memory_order_relaxed) != uid) {
                g_waitOvrStartTick.store(GetTickCount64(), std::memory_order_relaxed);
                g_panelDirty.store(true, std::memory_order_release);
            }
        }
    }
    return ret;
}

inline void hidePickerPanel(bool onScriptThread = true) {
    g_lastRenderedPage = -1;
    const auto fnUnreg = reinterpret_cast<FnDbUnregister>(g_fnDbUnregister.load(std::memory_order_acquire));
    if (g_pickerRegistered) {
        g_pickerRegistered = false;
        if (onScriptThread && !g_vanillaPickerActive.load(std::memory_order_acquire)) {
            // Clear the LIVE registered panel in-place and fire native field + array notifications
            // (matching vanilla shared::func_57B911) BEFORE hiding slot 0x6B or unregistering 0x5AA04BB4!
            // Keep slot 0x6B visible (while visible=0 keeps the widget invisible on screen) until
            // onUpdateVisTree confirms >= 6 real UI frames so MV_HUD always flushes visible=0 cleanly.
            auto* p = g_fakePanel.bytes;
            *(p + 0x08) = 0; // visible = false
            *(p + 0x09) = 0; // _showPageSwitch = false
            *(p + 0x29) = 0; // _showTitle = false
            *reinterpret_cast<std::uint64_t*>(p + 0x30) = 0; // makeLoc = null
            *reinterpret_cast<std::uint64_t*>(p + 0x40) = 0; // modelLoc = null
            *reinterpret_cast<std::uint64_t*>(p + 0x48) = 0; // brandTex = 0
            *reinterpret_cast<std::uint64_t*>(p + kBadgeField) = 0;
            *(p + 0x90) = 0; // _showStatsGroup = false
            *(p + 0xE8) = 0; // _showRacingClass = false
            g_fakeArr.len = 0;
            g_fakeList.count = 0;
            g_fakeList.version += 1;

            const std::uint64_t pAddr = reinterpret_cast<std::uint64_t>(&g_fakePanel);
            hooks_panel::notifyFieldDirect(pAddr + 0x08ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0x09ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0x29ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0x30ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0x40ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0x48ULL);
            hooks_panel::notifyFieldDirect(pAddr + kBadgeField);
            hooks_panel::notifyFieldDirect(pAddr + 0x90ULL);
            hooks_panel::notifyFieldDirect(pAddr + 0xE8ULL);
            const std::uint64_t baseAddr = g_imageBase.load(std::memory_order_acquire);
            if (baseAddr != 0) {
                const auto fnAll = reinterpret_cast<FnNotifyArrayAll>(baseAddr + kRvaNotifyArrayAllInner);
                fnAll(pAddr + 0x98ULL);
            }

            g_pickerClearUiFrames.store(0u, std::memory_order_release);
            g_pickerClearing.store(true, std::memory_order_release);
            g_forcePickerVisible.store(true, std::memory_order_release);
            g_pendingFinalUnregTick = GetTickCount64();
            probeLog("[WS-SC] PickerPanel CLEARING in-place (visible=0 + field notifies, waiting >=6 UI frames)");
            return; // unpinAllLocTexts() deferred until final fnUnreg completes!
        }

        // Non-script thread shutdown or vanilla Picker already took 0x5AA04BB4: unregister immediately
        g_pickerClearing.store(false, std::memory_order_release);
        g_forcePickerVisible.store(false, std::memory_order_release);
        if (fnUnreg && g_fakeProviderPtr != 0) {
            fnUnreg(&g_fakeProviderPtr);
        }
        g_pendingFinalUnregTick = 0;
        probeLog("[WS-SC] PickerPanel HIDDEN (immediate unreg 0x5AA04BB4)");
    } else if (!onScriptThread && g_pendingFinalUnregTick != 0) {
        g_pickerClearing.store(false, std::memory_order_release);
        g_forcePickerVisible.store(false, std::memory_order_release);
        if (fnUnreg && g_fakeProviderPtr != 0) fnUnreg(&g_fakeProviderPtr);
        g_pendingFinalUnregTick = 0;
    } else if (!g_pickerClearing.load(std::memory_order_acquire)) {
        g_forcePickerVisible.store(false, std::memory_order_release);
    }
    if (onScriptThread) unpinAllLocTexts();
}

inline bool pollPageFlipInput(const vise_host_api_v1* api) {
    // 1) Native PAD frontend & gameplay control check (R3 / C)
    if (api && api->invoke_native) {
        for (std::uint64_t grp : {2ULL, 0ULL}) {
            vise_native_ctx_v1 pctx{};
            pctx.size = sizeof(pctx);
            pctx.arg_count = 2;
            pctx.args[0] = grp;
            pctx.args[1] = static_cast<std::uint64_t>(kInputGameMenuRs);
            if (api->invoke_native(api->ctx, kNativeIsControlJustPressed, &pctx) == VISE_OK &&
                pctx.return_count >= 1 && pctx.returns[0] != 0) {
                return true;
            }
        }
    }
    // 2) Hardware edge-triggered fallback (XInput R3 only; keyboard relies strictly on native INPUT_GAME_MENU_RS
    //    so custom keybind mods like JF PC Native Controls never get false page flips on 'C')
    bool downNow = false;
    {
        struct XInputGamepad {
            std::uint16_t wButtons;
            std::uint8_t  bLeftTrigger, bRightTrigger;
            std::int16_t  sThumbLX, sThumbLY, sThumbRX, sThumbRY;
        };
        struct XInputState {
            std::uint32_t dwPacketNumber;
            XInputGamepad Gamepad;
        };
        using FnXInputGetState = std::uint32_t (WINAPI*)(std::uint32_t, XInputState*);
        static FnXInputGetState s_xinput = []() -> FnXInputGetState {
            HMODULE m = GetModuleHandleA("xinput1_4.dll");
            if (!m) m = GetModuleHandleA("xinput1_3.dll");
            if (!m) m = GetModuleHandleA("xinput9_1_0.dll");
            return m ? reinterpret_cast<FnXInputGetState>(GetProcAddress(m, "XInputGetState")) : nullptr;
        }();
        if (s_xinput) {
            for (std::uint32_t idx = 0; idx < 4; ++idx) {
                XInputState st{};
                if (s_xinput(idx, &st) == 0u && (st.Gamepad.wButtons & 0x0080u) != 0u) { // XINPUT_GAMEPAD_RIGHT_THUMB
                    downNow = true;
                    break;
                }
            }
        }
    }
    const bool prev = g_prevR3Down.exchange(downNow, std::memory_order_relaxed);
    return downNow && !prev;
}

inline void processShopSkipCollapsed(const vise_host_api_v1* api) {
    const int st = g_shopSkipState.load(std::memory_order_acquire);
    if (st == 0) return;

    if (!g_state.getConfig().enabled || !g_state.shopMenuOpen.load(std::memory_order_relaxed) || !api || !api->invoke_native) {
        g_shopSkipState.store(0, std::memory_order_release);
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (st == 1) {
        // Wait briefly for user to release R3/C so IInputAction sees a clean 0 -> 1 rising edge
        bool isDown = false;
        for (std::uint64_t grp : {2ULL, 0ULL}) {
            vise_native_ctx_v1 pctx{};
            pctx.size = sizeof(pctx);
            pctx.arg_count = 2;
            pctx.args[0] = grp;
            pctx.args[1] = static_cast<std::uint64_t>(kInputGameMenuRs);
            if (api->invoke_native(api->ctx, kNativeIsControlPressed, &pctx) == VISE_OK &&
                pctx.return_count >= 1 && pctx.returns[0] != 0) {
                isDown = true;
                break;
            }
        }
        const ULONGLONG armTick = g_shopSkipArmTick.load(std::memory_order_relaxed);
        if (isDown && now < armTick + 450ULL) return;

        vise_native_ctx_v1 sctx{};
        sctx.size = sizeof(sctx);
        sctx.arg_count = 3;
        sctx.args[0] = 2ULL; // FRONTEND_CONTROL (INPUT_GAME_MENU_RS)
        sctx.args[1] = static_cast<std::uint64_t>(kInputGameMenuRs);
        sctx.args[2] = 0x3F800000ULL; // 1.0f
        api->invoke_native(api->ctx, kNativeSetControlValueNextFrame, &sctx);
        g_shopSkipPulseTick.store(now, std::memory_order_relaxed);
        g_shopSkipState.store(2, std::memory_order_release);
    } else if (st == 2) {
        // If frontend control group 2 didn't trigger wrap within 65ms, fall back to player control group 0
        if (now >= g_shopSkipPulseTick.load(std::memory_order_relaxed) + 65ULL) {
            vise_native_ctx_v1 sctx{};
            sctx.size = sizeof(sctx);
            sctx.arg_count = 3;
            sctx.args[0] = 0ULL; // PLAYER_CONTROL fallback
            sctx.args[1] = static_cast<std::uint64_t>(kInputGameMenuRs);
            sctx.args[2] = 0x3F800000ULL; // 1.0f
            api->invoke_native(api->ctx, kNativeSetControlValueNextFrame, &sctx);
            g_shopSkipPulseTick.store(now, std::memory_order_relaxed);
            g_shopSkipState.store(3, std::memory_order_release);
        }
    } else if (st == 3) {
        if (now >= g_shopSkipPulseTick.load(std::memory_order_relaxed) + 100ULL) {
            g_shopSkipState.store(0, std::memory_order_release);
        }
    }
}

// Executed safely on the script tick thread!
inline void processScooterPanel(const vise_host_api_v1* api) {
    processShopSkipCollapsed(api);

    // Complete deferred final unregister only after MV_HUD has processed visible=0 on real UI frames!
    if (g_pendingFinalUnregTick != 0) {
        const ULONGLONG nowTick = GetTickCount64();
        const ULONGLONG elapsed = nowTick - g_pendingFinalUnregTick;
        const std::uint32_t uiFrames = g_pickerClearUiFrames.load(std::memory_order_acquire);
        const bool vanillaTookOver = g_vanillaPickerActive.load(std::memory_order_acquire);
        if (vanillaTookOver || (uiFrames >= 6u && elapsed >= 150ULL) || elapsed >= 1500ULL) {
            g_pickerClearing.store(false, std::memory_order_release);
            g_forcePickerVisible.store(false, std::memory_order_release);
            g_pendingFinalUnregTick = 0;
            const auto fnUnreg = reinterpret_cast<FnDbUnregister>(g_fnDbUnregister.load(std::memory_order_acquire));
            if (fnUnreg && g_fakeProviderPtr != 0) {
                fnUnreg(&g_fakeProviderPtr);
            }
            unpinAllLocTexts();
            if (g_state.diagnostics()) {
                char fbuf[128]{};
                std::snprintf(fbuf, sizeof(fbuf),
                              "[WS-SC] PickerPanel FINAL UNREGISTERED (uiFrames=%u elapsed=%llu vanilla=%d)",
                              uiFrames, static_cast<unsigned long long>(elapsed), vanillaTookOver ? 1 : 0);
                probeLog(fbuf);
            }
        }
    }

    // Hard failsafe: hide panel if storage/garage stats are disabled or inside Pay 'n' Spray!
    const bool hotel = g_hotelFocus.model != 0;
    if ((!hotel && !g_state.getConfig().storageTabSwitch) || g_state.shopMenuOpen.load(std::memory_order_relaxed)) {
        if (g_pickerRegistered || (g_forcePickerVisible.load(std::memory_order_relaxed) && !g_pickerClearing.load(std::memory_order_acquire))) {
            if (g_state.shopMenuOpen.load(std::memory_order_relaxed)) {
                g_scooterOpen.store(false, std::memory_order_relaxed);
            }
            hidePickerPanel();
        }
        return;
    }

    if (g_panelHide.exchange(false, std::memory_order_acq_rel)) {
        g_prevR3Down.store(false, std::memory_order_relaxed);
        g_lastEmittedFocusModel = 0;
        hidePickerPanel();
        return;
    }

    // Listen for R3 / C while Scooter Bros panel is open (and not paused) with 120ms debounce
    if ((hotel || g_scooterOpen.load(std::memory_order_relaxed)) && g_pickerRegistered &&
        !g_pauseOrOverlayActive.load(std::memory_order_relaxed)) {
        const ULONGLONG now = GetTickCount64();
        if (pollPageFlipInput(api) && now >= g_lastPageFlipTick.load(std::memory_order_relaxed) + 120ULL) {
            g_lastPageFlipTick.store(now, std::memory_order_relaxed);
            const std::int32_t nextPage = (g_scooterPage.load(std::memory_order_relaxed) == 0) ? 1 : 0;
            g_scooterPage.store(nextPage, std::memory_order_relaxed);
            g_panelDirty.store(true, std::memory_order_release);
        }
    }

    if (!g_panelDirty.load(std::memory_order_acquire)) return;
    if ((!hotel && !g_scooterOpen.load(std::memory_order_relaxed)) || !api || !api->invoke_native) {
        g_panelDirty.store(false, std::memory_order_relaxed);
        return;
    }

    const std::int32_t uid = hotel ? -1 : g_focusedUid.load(std::memory_order_relaxed);
    if (!hotel && (uid < 0 || uid >= kMaxScooterCards)) {
        g_panelDirty.store(false, std::memory_order_relaxed);
        hidePickerPanel();
        return;
    }

    ScooterCard card{};
    if (hotel) {
        card = {g_hotelFocus.model, 0, false, true};
    } else {
        AcquireSRWLockShared(&g_scLock);
        card = g_cards[static_cast<std::size_t>(uid)];
        ReleaseSRWLockShared(&g_scLock);
    }

    if (!card.valid || card.isEmpty || card.modelHash64 == 0) {
        g_panelDirty.store(false, std::memory_order_relaxed);
        g_lastEmittedFocusModel = 0;
        hidePickerPanel();
        return;
    }

    const ULONGLONG now = GetTickCount64();

    // Notify Luau to resolve FleetCache (tuned stats + real Strength + persistent trunk storageCap)
    if (!hotel && g_lastEmittedFocusModel != card.modelHash64) {
        g_lastEmittedFocusModel = card.modelHash64;
        g_waitOvrStartTick.store(now, std::memory_order_relaxed);
        char ev[96]{};
        std::snprintf(ev, sizeof(ev), R"({"modelHex":"%016llX"})",
                      static_cast<unsigned long long>(card.modelHash64));
        g_state.pushEvent("ws:ui:scooter_focus", ev);
    }

    // Check if Luau FleetCache/VehicleDB reply has arrived for this model
    LuauScooterOverride ovr{};
    AcquireSRWLockShared(&g_ovrLock);
    if (hotel) {
        if (g_hotelReply == g_hotelFocus) ovr = g_hotelStats;
    } else if (g_luauOvr.modelHash64 == card.modelHash64) {
        ovr = g_luauOvr;
    }
    ReleaseSRWLockShared(&g_ovrLock);

    // Coalesce: wait up to 60ms (~1-2 ticks) for Luau's tuned FleetCache reply so we only call
    // fnUnreg + fnReg ONCE per focus change (never twice 16ms apart!). Also enforce 80ms cooldown
    // between consecutive fnUnreg + fnReg cycles so rapid R3 spam can never race the UI thread!
    const ULONGLONG waitStart = g_waitOvrStartTick.load(std::memory_order_relaxed);
    if (!ovr.hasStats && waitStart != 0 && now < waitStart + 60ULL) {
        return; // keep g_panelDirty = true until Luau replies next tick!
    }
    const ULONGLONG lastReg = g_lastRegTick.load(std::memory_order_relaxed);
    if (g_pickerRegistered && lastReg != 0 && now < lastReg + 80ULL) {
        return; // defer briefly so MV_HUD finishes binding the previous frame cleanly
    }
    g_panelDirty.store(false, std::memory_order_relaxed);

    const std::uint64_t hudTi = g_hudProviderTi.load(std::memory_order_relaxed);
    const std::uint64_t spTi  = g_statPanelTi.load(std::memory_order_relaxed);
    const std::uint64_t lTi   = g_listTi.load(std::memory_order_relaxed);
    const std::uint64_t aTi   = g_arrTi.load(std::memory_order_relaxed);
    const std::uint64_t bTi   = g_barTi.load(std::memory_order_relaxed);
    const std::uint64_t rTi   = g_rcTi.load(std::memory_order_relaxed);
    const auto fnReg = reinterpret_cast<FnDbRegister>(g_fnDbRegister.load(std::memory_order_acquire));

    if (!hudTi || !spTi || !lTi || !aTi || !bTi || !rTi || !fnReg) {
        return;
    }

    std::array<float, 5> bars{};
    std::int32_t road = 0;
    std::int32_t offroad = 0;

    if (ovr.hasStats && (ovr.road > 0 || ovr.offroad > 0)) {
        bars    = ovr.bars;
        road    = ovr.road;
        offroad = ovr.offroad;
    } else {
        // Immediate stock fallback via engine native 0xC2CD1FDE5F355294 (until Luau replies 1 tick later)
        float roadF[6]{};
        float offF[6]{};
        bool okRoad = false, okOff = false;
        for (int surf = 0; surf < 2; ++surf) {
            vise_native_ctx_v1 ctx{};
            ctx.size = sizeof(ctx);
            ctx.arg_count = 2;
            ctx.args[0] = card.modelHash64;
            ctx.args[1] = static_cast<std::uint64_t>(surf);
            if (api->invoke_native(api->ctx, NativeHash::kVehQueryBaseRatings, &ctx) == VISE_OK && ctx.return_count >= 3) {
                if (surf == 0) { std::memcpy(roadF, ctx.returns, 24); okRoad = std::isfinite(roadF[0]) && roadF[0] >= 0.0f; }
                else           { std::memcpy(offF,  ctx.returns, 24); okOff  = std::isfinite(offF[0])  && offF[0]  >= 0.0f; }
            }
        }
        if (!okRoad && !okOff) return;

        auto clamp10 = [](float v) { return (!std::isfinite(v) || v < 0.0f) ? 0.0f : (v > 10.0f ? 10.0f : v); };
        const float rawSt = okOff ? offF[5] : roadF[5];
        const float stBar = (std::isfinite(rawSt) && rawSt > 0.0f) ? clamp10(rawSt * 10.0f) : 3.0f;
        bars = {
            clamp10(roadF[1] / 100.0f),
            clamp10(roadF[3] / 100.0f),
            clamp10(roadF[2] / 100.0f),
            clamp10(offF[2]  / 100.0f),
            stBar,
        };
        road    = okRoad ? static_cast<std::int32_t>(std::floor(roadF[0])) : 0;
        offroad = okOff  ? static_cast<std::int32_t>(std::floor(offF[0]))  : 0;
    }

    // Query brand logo texture hash + Make/Model text label hashes
    std::uint64_t brandTex = 0;
    std::uint32_t makeHash = 0;
    std::uint32_t modelHash = 0;
    {
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 1;
        ctx.args[0] = card.modelHash64;
        if (api->invoke_native(api->ctx, NativeHash::kVehGetManufacturerTexFromModel, &ctx) == VISE_OK && ctx.return_count >= 1) {
            brandTex = ctx.returns[0];
        }
    }
    {
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 1;
        ctx.args[0] = card.modelHash64;
        if (api->invoke_native(api->ctx, kNativeGetMakeNameHashFromModel, &ctx) == VISE_OK && ctx.return_count >= 1) {
            makeHash = static_cast<std::uint32_t>(ctx.returns[0]);
        }
    }
    {
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = 1;
        ctx.args[0] = card.modelHash64;
        if (api->invoke_native(api->ctx, kNativeGetDisplayNameFromModel, &ctx) == VISE_OK && ctx.return_count >= 1) {
            modelHash = static_cast<std::uint32_t>(ctx.returns[0]);
        }
    }
    // Unregister BEFORE modifying static C++ backing structs (and release previous GC pins)
    // so MV_HUD on the UI thread can never read half-written or GC-reclaimed LocalizedText pointers!
    if (g_pickerRegistered || g_pendingFinalUnregTick != 0) {
        g_pickerClearing.store(false, std::memory_order_release);
        const auto fnUnreg = reinterpret_cast<FnDbUnregister>(g_fnDbUnregister.load(std::memory_order_acquire));
        if (fnUnreg && g_fakeProviderPtr != 0) fnUnreg(&g_fakeProviderPtr);
        g_pickerRegistered = false;
        g_pendingFinalUnregTick = 0;
    }
    unpinAllLocTexts();

    const std::uint64_t makeLoc  = pinLocText(makeHash  != 0 ? hooks_panel::createNativeLabelLocText(makeHash)  : 0ULL);
    const std::uint64_t modelLoc = pinLocText(modelHash != 0 ? hooks_panel::createNativeLabelLocText(modelHash) : 0ULL);

    const BaselineState base = g_state.getBaseline();
    const auto comparisons = g_state.getConfig();
    const bool doCompare = base.valid && (base.baselineModel != card.modelHash64);
    const bool compareBars = doCompare && comparisons.compareStatBars;

    // Populate static DataBinding objects (reusing permanent &g_fakeProvider address)
    const std::uint64_t wTi   = g_wrapperTi.load(std::memory_order_acquire);
    const std::uint32_t wKey  = g_wrapperKey.load(std::memory_order_acquire);
    const std::uint64_t dTi   = g_detailRowTi.load(std::memory_order_acquire);
    const std::uint32_t dKey  = g_detailKey.load(std::memory_order_acquire);
    const std::int32_t page   = g_scooterPage.load(std::memory_order_relaxed);
    const bool details = page == 1 && dTi && wTi;
    const auto data = hotel ? bags::forPanel(g_hotelFocus.id, g_hotelFocus.model, g_hotelFocus.revision)
        : bags::forTarget({bags::Screen::Scooter, card.modelHash64, 0, std::uint32_t(uid)});
    const auto pin = [](std::uint64_t text) {
        const auto before = g_gcPinCount;
        pinLocText(text);
        return before < g_gcPinCount ? text : 0ULL;
    };
    const auto badge = data.count > 0 && (bag_layout::loaded.load() & 1u) ? pin(badgeText(api)) : 0ULL;
    const BagLine bag = details ? bagLine(api, data, pin) : BagLine{};
    const std::int32_t kItemCount = bag.amount ? 6 : 5;

    if (g_hasArrHeader.load(std::memory_order_acquire)) {
        std::memcpy(&g_fakeArr, g_arrHeaderBytes.data(), g_arrHeaderBytes.size());
    } else {
        std::memset(&g_fakeArr, 0, sizeof(g_fakeArr));
        g_fakeArr.typeInfo = aTi;
    }
    g_fakeArr.len    = kItemCount;
    g_fakeArr.stride = 8;
    g_fakeArr.elems[5] = 0;

    if (details) {
        // Page 2: Vehicle Specifications (Type, Era+Segment, Passengers, Trunk Storage, Specialty Profile)
        std::int32_t year = 0, seats = 0;
        hooks_panel::queryVehicleYearAndSeats(api, card.modelHash64, year, seats);
        if (hotel) seats = hotelSeatCount(api,g_hotelFocus,g_hotelVehicle,seats);
        bool isMilitary = false;
        std::uint32_t typeHash = ovr.typeHash;
        if (typeHash == 0) typeHash = hooks_panel::queryVehicleTypeTag(api, card.modelHash64, isMilitary);
        const std::uint32_t segHash  = hooks_panel::queryVehicleMarketSegmentLabel(api, card.modelHash64, isMilitary);
        const std::uint32_t shopHash = hooks_panel::queryVehicleShopLabelByModel(card.modelHash64);
        const std::int32_t  cap      = (ovr.storageCap > 0) ? ovr.storageCap : hooks_panel::lookupStorageCap(card.modelHash64);
        constexpr std::uint32_t kFallbackNone = 0x2244E4C5u;

        std::uint64_t eraLoc = 0;
        const std::uint64_t decLoc = pinLocText((year >= 1900 && year <= 2099)
            ? hooks_panel::createNativeIntLocTextWithLabel(0x3731983Cu, year / 10) : 0ULL);
        const std::uint64_t segLoc = pinLocText(segHash != 0 ? hooks_panel::createNativeLabelLocText(segHash) : 0ULL);
        if (decLoc != 0 && segLoc != 0) {
            eraLoc = pinLocText(hooks_panel::createNativeLoc2Args(0x84092EBCu, decLoc, segLoc));
            if (eraLoc == 0) eraLoc = decLoc;
        } else {
            eraLoc = decLoc != 0 ? decLoc : segLoc;
        }

        std::uint64_t seatsLoc = 0;
        if (seats > 0 && seats <= 20) {
            seatsLoc = pinLocText(hooks_panel::createNativeIntLocTextWithLabel(0xC777F9C9u, seats));
            if (seatsLoc == 0) seatsLoc = pinLocText(hooks_panel::createNativeIntLocText(seats));
        }

        std::uint64_t capLoc = 0;
        if (cap > 0 && cap <= 99) {
            capLoc = pinLocText(hooks_panel::createNativeIntLocTextWithLabel(0xC777F9C9u, cap));
            if (capLoc == 0) capLoc = pinLocText(hooks_panel::createNativeIntLocText(cap));
        }

        const SpecRowDef specs[6] = {
            {0x8009F4BAu, pinLocText(typeHash != 0 ? hooks_panel::createNativeLabelLocText(typeHash) : hooks_panel::createNativeLabelLocText(kFallbackNone))},
            {0xE4C7375Au, eraLoc   != 0 ? eraLoc   : pinLocText(hooks_panel::createNativeLabelLocText(kFallbackNone))},
            {0x8FD61782u, seatsLoc != 0 ? seatsLoc : pinLocText(hooks_panel::createNativeLabelLocText(kFallbackNone))},
            {0xD514BF5Eu, capLoc   != 0 ? capLoc   : pinLocText(hooks_panel::createNativeLabelLocText(kFallbackNone))},
            {0x8762FC71u, pinLocText(shopHash != 0 ? hooks_panel::createNativeLabelLocText(shopHash) : hooks_panel::createNativeLabelLocText(kFallbackNone))},
            {kBagsLabel, bag.amount, bag.count},
        };
        bindDetails(specs, dTi, wTi, dKey);

        if (g_state.diagnostics()) {
            char p2log[192]{};
            std::snprintf(p2log, sizeof(p2log),
                          "[WS-SC] page2 uid=%d type=0x%08X year=%d seats=%d cap=%d shop=0x%08X",
                          uid, typeHash, year, seats, cap, shopHash);
            probeLog(p2log);
        }
    } else {
        // Page 1: 5 Native Stat Bars (with green/red comparison vs current/last active vehicle)
        static constexpr std::uint32_t kBarLabels[5] = {
            GameHash::kStatSpeed, GameHash::kStatAccel, GameHash::kStatAsphalt,
            GameHash::kStatOffroad, GameHash::kStatStrength
        };
        for (int i = 0; i < 5; ++i) {
            auto& b = g_bars[i];
            b.header     = bTi;
            b.labelHash  = kBarLabels[i];
            b.minVal     = 0.0f;
            b.maxVal     = 10.0f;
            b.showBar    = 1;
            b.showPot    = 0;
            b.potential  = 0.0f;
            b.compState  = -1;
            hooks_panel::writeBarComparison(
                reinterpret_cast<std::uint64_t>(&b),
                bars[static_cast<std::size_t>(i)],
                compareBars ? base.bars[static_cast<std::size_t>(i)] : bars[static_cast<std::size_t>(i)],
                compareBars, false, nullptr);

            if (wTi != 0) {
                auto& w = g_barWrappers[i];
                w.typeInfo   = wTi;
                w.itemPtr    = reinterpret_cast<std::uint64_t>(&b);
                w.templateId = wKey;
                g_fakeArr.elems[i] = reinterpret_cast<std::uint64_t>(&w);
            } else {
                g_fakeArr.elems[i] = reinterpret_cast<std::uint64_t>(&b);
            }
        }
    }

    g_fakeList.typeInfo = lTi;
    g_fakeList.arrPtr   = reinterpret_cast<std::uint64_t>(&g_fakeArr);
    g_fakeList.count    = kItemCount;
    g_fakeList.version += 1;

    // Update RacingClassData in place (all LocalizedText* pinned as GC roots)
    g_rc.header            = rTi;
    g_rc.labelLoc          = pinLocText(hooks_panel::createNativeLabelLocText(GameHash::kLabelRacingClass));
    g_rc.primaryIcon       = 0;
    g_rc.primaryValLoc     = pinLocText(hooks_panel::createNativeIntLocText(road));
    g_rc.primaryCompType   = 0;
    g_rc.primaryDeltaLoc   = 0;
    g_rc.secondaryVis      = 1;
    g_rc.secondaryIcon     = 1;
    g_rc.secondaryValLoc   = pinLocText(hooks_panel::createNativeIntLocText(offroad));
    g_rc.secondaryCompType = 0;
    g_rc.secondaryDeltaLoc = 0;
    if (doCompare && comparisons.compareRacingClass) {
        if (road > 0 && base.road > 0) {
            const std::int32_t rd = road - base.road;
            if (rd != 0) {
                g_rc.primaryCompType = (rd > 0) ? 1u : 2u;
                g_rc.primaryDeltaLoc = pinLocText(hooks_panel::createNativeIntLocText(rd > 0 ? rd : -rd));
            }
        }
        if (offroad > 0 && base.offroad > 0) {
            const std::int32_t od = offroad - base.offroad;
            if (od != 0) {
                g_rc.secondaryCompType = (od > 0) ? 1u : 2u;
                g_rc.secondaryDeltaLoc = pinLocText(hooks_panel::createNativeIntLocText(od > 0 ? od : -od));
            }
        }
    }

    // Populate StatPanel & Provider, then cleanly unregister + re-register SAME &g_fakeProvider!
    // Note: static C++ objects outside RAGE VM GC heap refresh MV_HUD bindings on register (coalesced >=80ms apart).
    auto* p = g_fakePanel.bytes;
    std::memset(p, 0, sizeof(g_fakePanel.bytes));
    *reinterpret_cast<std::uint64_t*>(p + 0x00) = spTi;
    *(p + 0x08) = 1; // visible
    *(p + 0x09) = 1; // _showPageSwitch
    *reinterpret_cast<std::int32_t*>(p + 0x0C)  = page;
    *reinterpret_cast<std::int32_t*>(p + 0x10)  = 2; // 2 pages: Stats + Specs
    *reinterpret_cast<std::int32_t*>(p + 0x14)  = -1;
    *(p + 0x29) = (makeLoc != 0 || modelLoc != 0) ? 1u : 0u;
    *reinterpret_cast<std::uint64_t*>(p + 0x30) = makeLoc;
    *reinterpret_cast<std::uint64_t*>(p + 0x40) = modelLoc;
    *reinterpret_cast<std::uint64_t*>(p + 0x48) = brandTex;
    *reinterpret_cast<std::uint64_t*>(p + kBadgeField) = badge;
    *(p + 0x90) = 1; // _showStatsGroup
    *reinterpret_cast<std::uint64_t*>(p + 0x98) = reinterpret_cast<std::uint64_t>(&g_fakeList);
    *(p + 0xE8) = (page == 0) ? 1u : 0u;
    *reinterpret_cast<std::uint64_t*>(p + 0xF0) = reinterpret_cast<std::uint64_t>(&g_rc);

    std::memset(&g_fakeProvider, 0, sizeof(g_fakeProvider));
    g_fakeProvider.typeInfo = hudTi;
    g_fakeProvider.panelPtr = reinterpret_cast<std::uint64_t>(&g_fakePanel);
    g_fakeProviderPtr = reinterpret_cast<std::uint64_t>(&g_fakeProvider);

    // Register cleanly now that every backing struct is 100% populated!
    fnReg(kHashPickerProvider, &g_fakeProviderPtr);
    g_pickerRegistered = true;
    g_lastRegTick.store(now, std::memory_order_relaxed);

    // Notify MV_HUD for every child on the active page.
    const std::uint64_t pAddr = reinterpret_cast<std::uint64_t>(&g_fakePanel);
    const std::uint64_t baseAddr = g_imageBase.load(std::memory_order_acquire);
    if (baseAddr != 0) {
        const auto fnAll = reinterpret_cast<FnNotifyArrayAll>(baseAddr + kRvaNotifyArrayAllInner);
        const auto fnAdd = reinterpret_cast<FnNotifyArrayAddedAt>(baseAddr + kRvaNotifyArrayAddedInner);
        fnAll(pAddr + 0x98ULL);
        for (std::int32_t i = 0; i < kItemCount; ++i) {
            fnAdd(pAddr + 0x98ULL, i);
        }
    }
    if (details) {
        for (int i = 0; i < kItemCount; ++i) {
            const auto rAddr = reinterpret_cast<std::uint64_t>(&g_details[i]);
            hooks_panel::notifyFieldDirect(rAddr + offsetof(FakeDetailRow, valueLoc));
            hooks_panel::notifyFieldDirect(rAddr + offsetof(FakeDetailRow, hasValue));
            if (i == 5) {
                hooks_panel::notifyFieldDirect(rAddr + offsetof(FakeDetailRow, secondaryLoc));
                hooks_panel::notifyFieldDirect(rAddr + offsetof(FakeDetailRow, hasSecondary));
            }
        }
    }

    g_lastRenderedPage = page;
    g_pickerEverShown.store(true, std::memory_order_release);
    g_pickerClearing.store(false, std::memory_order_release);
    g_forcePickerVisible.store(true, std::memory_order_release);

    if (g_state.diagnostics()) {
        char logbuf[192]{};
        std::snprintf(logbuf, sizeof(logbuf),
                      "[WS-SC] SHOWN 0x5AA04BB4 uid=%d page=%d model=0x%016llX st=%.1f road=%d off=%d cmp=%d ovr=%d",
                      uid, page, static_cast<unsigned long long>(card.modelHash64),
                      bars[4], road, offroad, doCompare ? 1 : 0, ovr.hasStats ? 1 : 0);
        probeLog(logbuf);
        if (hotel) {
            std::snprintf(logbuf,sizeof(logbuf),"[WS-HOTEL] stats id=%08X page=%d tuned=%d rows=%d bagCountLoc=%d bagValueLoc=%d icon=%d",
                g_hotelFocus.id, page, int(ovr.hasStats), kItemCount, int(bag.count != 0), int(bag.amount != 0), int(bag.icon));
            probeLog(logbuf);
        }
    }
}

inline unsigned start(const vise_host_api_v1* host, std::uint64_t imageBase) {
    g_imageBase.store(imageBase, std::memory_order_release);
    if (!host || !host->register_hook) return 0;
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
        if (host->register_hook(host->ctx, &d, &s.handle) == VISE_OK) {
            mask |= (1u << i);
        } else {
            char msg[160]{};
            std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] WARN hook failed: %s @ +0x%08llX",
                          s.name, static_cast<unsigned long long>(s.rva));
            vise::Host(host).log(VISE_LOG_WARN, msg);
        }
    }
    return mask;
}

inline void stop(const vise_host_api_v1* host) {
    g_hotelFocus = g_hotelReply = {};
    g_hotelStats = {};
    hidePickerPanel(false);
    if (!host || !host->unregister_hook) return;
    for (auto& s : slots) {
        if (vise_handle_valid(s.handle)) {
            host->unregister_hook(host->ctx, s.handle);
            s.handle = {};
            s.original = nullptr;
        }
    }
}

} // namespace ws::hooks_scooter
