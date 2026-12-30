#pragma once
#include "ws_hooks_panel.hpp"

// Native WAiNK / Pay 'n' Spray own their managed lists. Use the existing
// auto-height LabelBanner with two lines; never insert C++ objects into a VM array.
namespace ws::bag_panel {
using bags::U32;
using bags::U64;
using bags::Screen;
using bags::Target;
using weapons::field;
namespace picker = hooks_scooter;
namespace ui = hooks_panel;

constexpr U32 kStorage = 0xD514BF5Eu, kSeats = 0x8FD61782u;
constexpr U32 kLines = 0x13B68C04u, kJoin = 0x84092EBCu;

struct Binding {
    Target target{};
    bags::Result result{};
    U64 row{}, type{}, original{}, title{}, value{};
    U32 label{};
    std::array<int, 16> pins{};
    std::size_t used{};

    U64 pin(U64 object) {
        const auto base = picker::g_imageBase.load();
        if (!object || !base || used >= pins.size()) return 0;
        const int h = reinterpret_cast<picker::FnGcPinObject>(base + picker::kRvaGcPinObject)(object);
        if (h < 0) return 0;
        pins[used++] = h;
        return object;
    }
    bool matches() const {
        return row && type && field<U64>(row, 0) == type && field<U32>(row, 8) == label;
    }
    bool intact() const {
        return matches() && title && value && field<U64>(row, 0x10) == title && field<U64>(row, 0x20) == value;
    }
    void clear() {
        if (matches()) {
            if (title && field<U64>(row, 0x10) == title && writeVal<U64>(row + 0x10, 0))
                ui::notifyFieldDirect(row + 0x10);
            if (value && field<U64>(row, 0x20) == value && writeVal<U64>(row + 0x20, original))
                ui::notifyFieldDirect(row + 0x20);
        }
        const auto base = picker::g_imageBase.load();
        if (base) while (used)
            reinterpret_cast<picker::FnGcUnpinObject>(base + picker::kRvaGcUnpinObject)(pins[--used]);
        *this = {};
    }
};
inline Binding active;
struct Badge {
    Binding roots{};
    U64 panel{}, text{};
    Target target{};
    void clear() {
        if (panel && text && field<U64>(panel,0)==roots.type &&
            field<U64>(panel,picker::kBadgeField)==text && writeVal<U64>(panel+picker::kBadgeField,0))
            ui::notifyFieldDirect(panel+picker::kBadgeField);
        roots.clear();
        *this = {};
    }
    void update(const vise_host_api_v1* api, U64 next, const Target& vehicle, int count) {
        const auto mask = vehicle.screen==Screen::Scanner ? 1u : 6u;
        if (count<=0 || !(bag_layout::loaded.load() & mask) || !next ||
            field<std::uint8_t>(next,0x50) || field<U64>(next,0)!=picker::g_statPanelTi.load()) next=0;
        if (panel && panel==next && vehicle==target && field<U64>(panel,picker::kBadgeField)==text) return;
        if (panel) clear();
        if (!next || field<U64>(next,picker::kBadgeField) || !writable(next+picker::kBadgeField,8)) return;
        roots.type=field<U64>(next,0);
        if (!roots.type || !roots.pin(next)) { clear(); return; }
        const auto icon=roots.pin(picker::badgeText(api));
        if (!icon || field<U64>(next,picker::kBadgeField) ||
            !writeVal<U64>(next+picker::kBadgeField,icon)) { clear(); return; }
        panel=next;
        target=vehicle;
        text=icon;
        ui::notifyFieldDirect(panel+picker::kBadgeField);
        hotel::log("[WS-BAGS] badge bound");
    }
};
inline Badge badge;
inline U64 idleSince{};
inline std::atomic<DWORD> scriptThread{};

inline U32 checkedLabel(U64 row, U64 capturedType = 0) {
    const auto type = capturedType ? capturedType : picker::g_detailRowTi.load();
    if (!type || field<U64>(row, 0) != type || !field<U64>(row, 0x20) ||
        field<U64>(row, 0x28) || field<std::uint8_t>(row, 0x30) != 1) return 0;
    const auto key = field<U32>(row, 8);
    return key == kStorage || key == kSeats ? key : 0;
}

inline U64 detailRow(U64 panel, U64 capturedType = 0) {
    if (!panel) return 0;
    const auto list = field<U64>(panel, 0x98);
    const auto count = field<U32>(list, 0x10);
    if (!count || count > 16) return 0;
    U64 seats{}, storage{};
    for (U32 i = 0; i < count; ++i) {
        const auto row = weapons::listItem(list, i);
        const auto lbl = checkedLabel(row,capturedType);
        if (lbl == kStorage) storage = row;
        if (lbl == kSeats) seats = row;
    }
    return storage ? storage : seats;
}

inline U32 boundLabel(U64 row, Screen screen) {
    if (screen!=Screen::Scanner) return checkedLabel(row);
    AcquireSRWLockShared(&g_state.lock);
    const auto type=ui::scanner.detailType;
    ReleaseSRWLockShared(&g_state.lock);
    return checkedLabel(row,type);
}

inline void apply(const vise_host_api_v1* api, U64 row, const Target& target) {
    const auto result = bags::forTarget(target);
    if (row && active.row == row && active.target == target && active.result == result && active.intact()) return;
    if (active.row) active.clear();
    const auto label = boundLabel(row,target.screen);
    if (!label || field<U64>(row, 0x10) || !writable(row + 0x10, 0x18)) return;
    auto& b = active;
    b.row = row;
    b.target = target;
    b.result = result;
    b.label = label;
    b.type = field<U64>(row, 0);
    b.original = field<U64>(row, 0x20);
    if (!b.pin(row) || !b.pin(b.original)) { b.clear(); return; }
    auto pin = [&b](U64 v) { return b.pin(v); };
    const auto line = picker::bagLine(api, result, pin);
    const auto pair = line.count ? pin(ui::createNativeLoc2Args(kJoin, line.count, line.amount)) : line.amount;
    const auto first = pin(ui::createNativeLabelLocText(label));
    const auto second = pin(ui::createNativeLabelLocText(picker::kBagsLabel));
    b.title = pin(ui::createNativeLoc2Args(kLines, first, second));
    b.value = pin(ui::createNativeLoc2Args(kLines, b.original, pair));
    if (!b.title || !b.value || !b.matches() || field<U64>(row, 0x10) || field<U64>(row, 0x20) != b.original ||
        !writeVal<U64>(row + 0x10, b.title) || !writeVal<U64>(row + 0x20, b.value)) {
        b.clear();
        return;
    }
    ui::notifyFieldDirect(row + 0x10);
    ui::notifyFieldDirect(row + 0x20);
    if (g_state.diagnostics()) {
        char msg[152]{};
        std::snprintf(msg, sizeof(msg), "[WS-BAGS] bound screen=%s row=%08X count=%d max=%d icon=%d",
            bags::name(target.screen), label, result.count, result.maximum, int(line.icon));
        hotel::log(msg);
    }
}

inline Target current(const PanelApplyCmd& stored, U64& row, U64* outPanel = nullptr) {
    row = 0;
    if (outPanel) *outPanel=0;
    if (g_state.shopMenuOpen.load()) {
        const auto panel=g_state.shopStatPanelPtr.load();
        if (!panel) return {};
        row = detailRow(panel);
        if (outPanel) *outPanel=panel;
        if (g_state.inStorageTab.load()) {
            if (!stored.modelHash64) return {};
            return {Screen::Storage, stored.modelHash64, stored.itemHash};
        }
        const auto base = g_state.getBaseline();
        if (!handleZero(base.currentVeh)) return {Screen::Bay, 0, 0, 0, base.currentVeh};
        if (base.baselineModel && g_state.shopCurVehItem.load())
            return {Screen::Bay, base.baselineModel, g_state.shopCurVehItem.load()};
        return {};
    }
    if (picker::g_scooterOpen.load()) return picker::scooterTarget();
    AcquireSRWLockShared(&g_state.lock);
    const auto seen = ui::scanner;
    ReleaseSRWLockShared(&g_state.lock);
    if (!seen.panel || handleZero(seen.entity) || !ui::isHudPanel(seen.panel)) return {};
    const auto header = field<U64>(seen.panel, StatPanelOffsets::kModelLoc);
    const auto live = detailRow(seen.panel,seen.detailType);
    const bool pairedStorage = seen.storage && checkedLabel(seen.storage,seen.detailType)==kStorage &&
        (field<U64>(seen.storage,0x20)==seen.capacity || (active.row==seen.storage && active.intact()));
    // WAiNK can regenerate the model's localized text after filling the row.
    // In that case the exact storage object must still be in the live list.
    if ((!header || header!=seen.header) && !(pairedStorage && live==seen.storage)) return {};
    if (outPanel) *outPanel=seen.panel;
    if ((live==seen.storage && pairedStorage) ||
        !field<std::uint8_t>(seen.panel, StatPanelOffsets::kShowRacingClass)) {
        // The game can replace or relocate a wrapper between notifications.
        // Prefer live contents and also accept the paired storage row itself
        // while the list is being populated. Do not compare the seat text
        // object to identify a separate storage row.
        row = live;
        if (pairedStorage && (!live || live==seen.seats)) row=seen.storage;
        if (!row && seen.seats && checkedLabel(seen.seats,seen.detailType)==kSeats &&
            (field<U64>(seen.seats,0x20)==seen.value ||
             (active.row==seen.seats && active.intact()))) row=seen.seats;
    }
    return {Screen::Scanner, 0, 0, 0, seen.entity};
}

inline void tick(const vise_host_api_v1* api, const PanelApplyCmd& stored) {
    if (!hotel::supported) return;
    scriptThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    const auto now = GetTickCount64();
    const auto focus = picker::g_hotelFocus;
    U64 row{}, panel{};
    const auto cfg = g_state.getConfig();
    if (!cfg.enabled) {
        if (active.row) active.clear();
        if (badge.panel) badge.clear();
        if (!picker::g_pickerRegistered && picker::g_bagBlip) picker::releaseBagBlip(api);
        bags::external(api, {}, now);
        return;
    }
    auto target = focus.model ? Target{} : current(stored, row, &panel);
    if (!cfg.storageTabSwitch && (target.screen == Screen::Scooter || target.screen == Screen::Storage)) {
        target = {};
        row = panel = 0;
    }
    if (g_state.diagnostics()) {
        static unsigned lastLayout=UINT32_MAX, lastRejected{};
        const auto layout=bag_layout::loaded.load();
        if (layout!=lastLayout || lastRejected!=bag_layout::rejected.load()) {
            lastLayout=layout;
            lastRejected=bag_layout::rejected.load();
            char status[128]{};
            std::snprintf(status,sizeof(status),"[WS-BAGS] layout hook=%d mask=%u rejected=%u",
                int(vise_handle_valid(bag_layout::handle)),layout,bag_layout::rejected.load());
            hotel::log(status);
        }
        if (const auto trace = ui::scannerTrace.exchange(0)) {
            AcquireSRWLockShared(&g_state.lock);
            const auto seen=ui::scanner;
            ReleaseSRWLockShared(&g_state.lock);
            char msg[240]{};
            std::snprintf(msg, sizeof(msg),
                "[WS-BAGS] scan-ui header=%u seats=%u unpaired=%u missingPanel=%u storage=%u panel=%d row=%08X "
                "screen=%s sameTitle=%d racing=%u items=%u captured=%08X",
                trace & 1u, (trace >> 3) & 1u, (trace >> 1) & 1u, (trace >> 2) & 1u,
                (trace >> 4) & 1u, int(panel!=0),
                target.screen == Screen::Scanner ? boundLabel(row,target.screen) : 0u, bags::name(target.screen),
                int(seen.header==field<U64>(seen.panel,0x40)),unsigned(field<std::uint8_t>(seen.panel,0xE8)),
                field<U32>(field<U64>(seen.panel,0x98),0x10),checkedLabel(seen.storage,seen.detailType));
            hotel::log(msg);
        }
    }
    const bool changed = focus.model ? bags::tick(api, focus.id, focus.model, focus.revision, now)
                                     : bags::external(api, target, now);
    if (changed && (focus.model || target.screen == Screen::Scooter))
        picker::g_panelDirty = true;
    badge.update(api,panel,target,bags::forTarget(target).count);
    // While an inventory read spans ticks keep the native row untouched. Do
    // not bind a temporary dash and immediately replace it with the real value.
    const bool waiting = !bags::context.ready ||
        ((bags::context.id || bags::context.direct) && !bags::probe.done);
    if (row && target.screen != Screen::None && !waiting) apply(api, row, target);
    else if (active.row && (active.row != row || target != active.target || !active.intact())) active.clear();
    if (focus.model || target.screen != Screen::None || picker::g_pickerRegistered) idleSince = 0;
    else if (!idleSince) idleSince = now;
    else if (now - idleSince > 1500 && picker::g_bagBlip) picker::releaseBagBlip(api);
}
inline void stop(const vise_host_api_v1* api) {
    ui::clearScanner();
    // As with picker GC pins, never call the VM from the loader teardown thread.
    if (scriptThread.exchange(0) == GetCurrentThreadId()) {
        active.clear();
        badge.clear();
        picker::releaseBagBlip(api);
    }
    active = {};
    badge = {};
    picker::g_bagBlip = 0;
    idleSince = 0;
}
} // namespace ws::bag_panel
