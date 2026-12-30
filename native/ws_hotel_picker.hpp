#pragma once
#include "ws_hotel.hpp"
#include "ws_hooks_scooter.hpp"
#include <mutex>

// shared::61F6C2 builds the property picker, 85DB69 indexes a private ID array.
// Keep that array and all stock options intact. Only appended indices belong to us.
namespace ws::hotel::picker {
constexpr U32 kPersonal = 0xFE379282u; // paired localized name and L/J blip
constexpr U32 kStored = 0x66652603u;
constexpr U32 kEmpty = 0x21D06C01u;    // shared by other menus, requires hotel lots
constexpr U64 kSetHighlight = 0x2C6E0E183E98C78FULL; // HUD::_SET_ENTITY_LIST_MENU_HIGHLIGHT
constexpr U32 kLeadingSpacers = 2;
constexpr U32 kChannel = joaat32_ci("PROMPT_PICKER");
constexpr U32 kSelect = joaat32_ci("SELECT"), kBack = joaat32_ci("back");
static_assert(kChannel == 0x26B62001u && kSelect == 0x45021B6Fu && kBack == 0x37418674u);

struct Row {
    U32 id{};
    HandleBytes guid{};
    bool disabled{};
    U64 lo{}, hi{};
};
struct Session {
    U32 serial{}, property{}, focus{};
    U64 opened{}, selected{};
    std::vector<Row> rows;
    size_t stock{}, cursor{};
    bool ready{}, cancelled{}, complete{}, syncEdge{};
};
inline Session menu;
inline std::mutex mutex;
inline std::atomic<bool> available{}, collecting{};
inline U32 generation{}, revision{};
inline U64 awaiting{}, expires{};

// A stock row is constructed synchronously on the script thread. Correlate
// the two exact LocalizedText references, not a global lookup or a keypress.
struct Evidence {
    U32 serial{}, decor{}, kind{};
    HandleBytes guid{};
    U64 title{}, blip{}, lo{}, hi{};
};
inline thread_local Evidence evidence;
inline std::atomic<U32> building{};
inline bool vehicleLabel(U32 h) { return h == kPersonal || h == kStored || h == kEmpty; }

inline void open() {
    std::lock_guard guard(mutex);
    collecting = false;
    building = 0;
    menu = {};
    if (!available || !g_state.getConfig().hotelEnabled) return;
    if (++generation == UINT32_MAX) generation = 1;
    menu.opened = GetTickCount64();
    menu.serial = generation;
    building = generation;
    collecting = true;
    evidence = {generation};
}
inline void lots(U32 hash) {
    if (!collecting || (hash != 0x23901020u && hash != 0xE8E19F36u)) return;
    std::lock_guard guard(mutex);
    if (menu.serial && !menu.ready) menu.property = hash;
}
inline void localized(U32 label, U64 object) {
    if (!object || !collecting || evidence.serial != building.load()) return;
    if (label == kPersonal && evidence.kind == label && evidence.title) {
        evidence.blip = object;
    } else {
        evidence.kind = label;
        evidence.title = object;
        evidence.blip = 0;
    }
}
inline void stockRow(U64 title, U64 blip, bool enabled) {
    if (!collecting) return;
    const auto e = evidence;
    evidence = {building.load()};
    std::lock_guard guard(mutex);
    if (!menu.serial || menu.ready || menu.cancelled) return;
    const bool paired = e.kind == kPersonal && blip && blip == e.blip;
    const bool single = !blip && (e.kind == kStored || (e.kind == kEmpty && menu.property));
    if (menu.serial != e.serial || !title || title != e.title || !(paired || single)) {
        if (menu.property || e.kind) {
            if (g_state.diagnostics()) {
                char buf[128]{};
                std::snprintf(buf,sizeof(buf),"[WS-HOTEL] unrecognized row kind=%08X titleMatch=%d blipMatch=%d",
                    e.kind,int(title == e.title),int(blip == e.blip));
                log(buf);
            }
        }
        menu.cancelled = true;
        collecting = false;
        return;
    }
    Row row{};
    row.disabled = !enabled || e.kind == kEmpty;
    if (paired) { row.id = e.decor; row.lo = e.lo; row.hi = e.hi; }
    else if (e.kind == kStored) row.guid = e.guid;
    menu.rows.push_back(row);
    if (++menu.stock == 1) {
        awaiting = 0;
        request = menu.serial;
        log("[WS-HOTEL] native vehicle picker recognized");
    }
}

// shared::5CFAA6 subtracts the two leading spacer entries from the UI index.
// The UI thread never invokes a game native, touches a VM pointer or reads the scan.
struct Message { U32 type, index, param, reserved, target, pad; };
static_assert(sizeof(Message) == 24);
inline bool route(Message& msg) {
    if (msg.type != hooks_scooter::kMsgFocused && msg.type != hooks_scooter::kMsgAction) return false;
    std::lock_guard guard(mutex);
    if (!menu.serial || menu.cancelled || menu.selected || !g_state.getConfig().hotelEnabled) return false;
    if (msg.type == hooks_scooter::kMsgAction && msg.param == kBack) {
        menu.cancelled = true;
        return false;
    }
    if (msg.index < kLeadingSpacers) return false;
    const U32 index = msg.index - kLeadingSpacers;
    if (msg.type == hooks_scooter::kMsgFocused) {
        // Both ends have non-vehicle spacer elements. Never let a transient
        // virtualized item, or the echo of our own highlight, replace the focus.
        if (index >= menu.rows.size() || index == menu.focus) return false;
        menu.focus = index;
        // A second event before the script tick replaces any pending edge.
        menu.syncEdge = menu.rows.size() > menu.stock &&
                        (index == 0 || index + 1 == menu.rows.size());
        return false;
    }
    if (msg.param != kSelect || index >= menu.rows.size()) return false;
    menu.syncEdge = false;
    if (index < menu.stock) return false;
    const Row& row = menu.rows[index];
    if (!row.id || row.disabled) return false;
    menu.selected = (U64(menu.serial) << 32) | row.id;
    // The vanilla Back callback unwinds its camera and unregisters the picker.
    // The stock select callback would discard an index outside its private array.
    msg.param = kBack;
    return true;
}
inline void close() {
    std::lock_guard guard(mutex);
    collecting = false;
    building = 0;
    if (menu.selected && !menu.cancelled) {
        awaiting = menu.selected;
        expires = GetTickCount64() + 10000;
        if (g_state.diagnostics()) {
            char buf[96]{};
            std::snprintf(buf,sizeof(buf),"[WS-HOTEL] confirmed id=%08X session=%u",U32(awaiting),menu.serial);
            log(buf);
        }
    }
    menu = {};
}
inline void reset() {
    std::lock_guard guard(mutex);
    available = collecting = false;
    building = 0;
    menu = {};
    awaiting = expires = 0;
    evidence = {};
}
inline hooks_scooter::HotelFocus focus() {
    if (menu.cancelled || !menu.ready || menu.focus >= menu.rows.size() || menu.selected) return {};
    const auto& row = menu.rows[menu.focus];
    const auto id = row.id;
    for (const auto& c : snapshot.cars) if (c.id == id) {
        const auto prev = hooks_scooter::g_hotelFocus;
        if (prev.id == id && prev.model == c.model) return prev;
        if (!++revision) ++revision;
        hooks_scooter::g_hotelVehicle = {row.lo,row.hi};
        return {c.model, id, revision};
    }
    return {};
}
inline void bindStock() {
    for (auto& row : menu.rows) {
        if (!row.id && !handleZero(row.guid)) {
            for (const auto& c : snapshot.cars)
                if (c.guid == row.guid) { row.id = c.id; break; }
        }
    }
    menu.ready = true;
}

using LabelFactory = U64 (*)(U32);
inline U64 tick(const vise_host_api_v1* api, LabelFactory label) {
    std::unique_lock guard(mutex);
    const auto now = GetTickCount64();
    U64 order = 0;
    const bool active = available && g_state.getConfig().hotelEnabled;
    // A native SELECT followed by the corresponding CLOSE is the only order source.
    // Back may synchronously reopen the parent prompt. Only a new vehicle list supersedes us.
    if (awaiting && active && now <= expires && !menu.stock) order = awaiting;
    awaiting = 0;
    if (!active || menu.cancelled || !menu.serial || menu.selected ||
        (menu.stock == 0 && now - menu.opened > 1500)) {
        collecting = false;
        hooks_scooter::showHotel({});
        return order;
    }
    if (!menu.stock || snapshot.serial != menu.serial || scan.serial || request.load()) {
        hooks_scooter::showHotel({});
        return order;
    }
    collecting = false;
    if (!menu.ready) bindStock();
    // Refresh only while this very picker is open. Delivery still rechecks the
    // GUID, owner, setup, model, flags and current character immediately before submission.
    snapshotUntil = now + 120000;
    const U32 session = menu.serial;
    if (!menu.complete && !snapshot.incomplete && label && canOrder) {
        Native n{api};
        for (int budget=0; budget<6 && menu.cursor<snapshot.cars.size(); ) {
            const auto& c = snapshot.cars[menu.cursor++];
            if (!c.label || std::any_of(menu.rows.begin(), menu.rows.end(),
                [&](const Row& row) { return row.id == c.id; })) continue;
            const bool disabled = (c.flags & 1024u) != 0;
            guard.unlock();
            const auto loc = label(c.label);
            if (loc) n.invoke(0x3D12B03B73A11760ULL, {loc, 1, disabled ? 0u : 1u, 1, UINT32_MAX});
            guard.lock();
            if (session != menu.serial || menu.cancelled || menu.selected) return order;
            if (!n.ok) {
                menu.complete = true;
                log("[WS-HOTEL] HUD insert unavailable, stopped appending");
                break;
            }
            if (loc) menu.rows.push_back({c.id, c.guid, disabled});
            ++budget;
        }
    }
    if (!menu.complete && (menu.cursor == snapshot.cars.size() || snapshot.incomplete || !canOrder)) {
        menu.complete = true;
        if (g_state.diagnostics()) {
            char buf[160]{};
            std::snprintf(buf,sizeof(buf),"[WS-HOTEL] PromptPicker property=%08X original=%zu rows=%zu inventory=%zu partial=%d",
                menu.property,menu.stock,menu.rows.size(),snapshot.cars.size(),int(snapshot.incomplete || snapshot.skipped));
            log(buf);
        }
    }
    // 0x23ADA12 resets the provider to the first row after a live append.
    // On a long wrap the virtualized viewport can lag behind navigation.
    // Anchor BOTH ends: 0x23AE515 ignores a repeated provider index. Pass
    // the car index directly (0x23ADF90 adds the two spacers internally).
    if (menu.syncEdge && menu.complete) {
        menu.syncEdge = false;
        const auto index = menu.focus;
        if ((index == 0 || index + 1 == menu.rows.size()) && !menu.rows[index].disabled) {
            guard.unlock();
            Native n{api};
            n.invoke(kSetHighlight,{index});
            guard.lock();
            if (session != menu.serial || menu.cancelled || menu.selected) return order;
            if (!n.ok) log("[WS-HOTEL] native highlight unavailable");
            else g_state.diagLog(index ? "[WS-HOTEL] highlight last" : "[WS-HOTEL] highlight first");
        }
    }
    hooks_scooter::showHotel(focus());
    return order;
}
} // namespace ws::hotel::picker
