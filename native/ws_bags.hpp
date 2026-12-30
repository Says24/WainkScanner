#pragma once
#include "ws_bag_prices.hpp"

// Read-only probe for Scarlett 1.0.2.1. Hooks only copy observations.
// Inventory, logging and the panel state belong to the game tick.
namespace ws::bags {
using hotel::U32;
using hotel::U64;
using hotel::ptr;
using hotel::Item;
using hotel::Native;

constexpr U32 kPersonal = 0xE16ABEA4u, kOther = 0x0AE1D2E2u; // gamemodes::2335EF
constexpr U32 kTooltip = 0xD4AC6373u;
constexpr U32 kTrunk = 0x23C538BEu, kBag = 0x5E6761A0u;

struct Payload {
    U32 id;
    std::uint8_t positive, pad[3];
    std::int32_t maximum, animals;
};
static_assert(sizeof(Payload) == 16 && offsetof(Payload, maximum) == 8);

struct Sample {
    Payload value{};
    U32 type{};
};
inline SRWLOCK lock = SRWLOCK_INIT;
inline std::array<Sample, 32> pending{};
inline std::size_t used{};
inline std::atomic<bool> dirty{};
inline std::atomic<int> tooltip{-2};
inline U64 rejected{};
inline int lastMap = -2;
inline U64 lastMapAt{};

inline void observeMap(U64 args) {
    if (!g_state.diagnostics()) return;
    U64 addr{};
    std::int32_t amount{};
    tooltip = findBoxedInt32Addr(args, addr, amount) && amount >= 0 ? amount : -1;
}

inline void observeEvent(U32 type, const void* data, U32 size) {
    if (type != kPersonal && type != kOther) return;
    Payload p{};
    if (size != sizeof(p) || !readable(ptr(data), &p, sizeof(p)) ||
        !p.id || p.id == UINT32_MAX || p.maximum < 0 || p.animals < 0 ||
        p.positive != (p.maximum > 0)) {
        AcquireSRWLockExclusive(&lock);
        used = 0;
        rejected = (U64(type) << 32) | size;
        dirty = true;
        ReleaseSRWLockExclusive(&lock);
        return;
    }
    AcquireSRWLockExclusive(&lock);
    std::size_t i = 0;
    while (i < used && pending[i].value.id != p.id) ++i;
    if (i == pending.size()) {
        // A burst larger than the queue invalidates the current read.
        used = i = 0;
        rejected = U64(type) << 32;
    }
    if (i == used) ++used;
    pending[i] = {p, type};
    dirty = true;
    ReleaseSRWLockExclusive(&lock);
}

// A notification requests a fresh inventory read. Money in the payload is log-only.
inline bool flush(U64 now, U32 selected) {
    bool refresh = false;
    char msg[180]{};
    if (dirty.load()) {
        std::array<Sample, pending.size()> batch{};
        AcquireSRWLockExclusive(&lock);
        const auto count = used;
        const auto bad = rejected;
        rejected = 0;
        std::copy_n(pending.begin(), count, batch.begin());
        used = 0;
        dirty = false;
        ReleaseSRWLockExclusive(&lock);
        if (bad) {
            refresh = true;
            if (g_state.diagnostics()) {
                std::snprintf(msg, sizeof(msg), "[WS-BAGS] rejected type=%08X size=%u refresh=1",
                    U32(bad >> 32), U32(bad));
                hotel::log(msg);
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto& s = batch[i];
            const auto& p = s.value;
            if (selected == p.id) refresh = true;
            if (g_state.diagnostics()) {
                std::snprintf(msg, sizeof(msg), "[WS-BAGS] event type=%08X id=%08X max=%d animals=%d",
                    s.type, p.id, p.maximum, p.animals);
                hotel::log(msg);
            }
        }
    }
    const int amount = g_state.diagnostics() ? tooltip.exchange(-2) : -2;
    if (amount != -2) {
        if (amount != lastMap || now - lastMapAt > 1500) {
            std::snprintf(msg, sizeof(msg), "[WS-BAGS] map max=%d", amount);
            hotel::log(msg);
        }
        lastMap = amount;
        lastMapAt = now;
    }
    return refresh;
}

struct Result {
    int count{-1}, maximum{-1};
    bool operator==(const Result&) const = default;
};
enum class Screen { None, Hotel, Scooter, Storage, Bay, Scanner };
inline const char* name(Screen screen) {
    switch (screen) {
        case Screen::Hotel: return "hotel";
        case Screen::Scooter: return "scooter";
        case Screen::Storage: return "storage";
        case Screen::Bay: return "bay";
        case Screen::Scanner: return "scanner";
        default: return "none";
    }
}
struct Target {
    Screen screen{};
    U64 model{};
    U32 item{}, position{};
    HandleBytes entity{};
    bool operator==(const Target&) const = default;
};
struct Context {
    Target target{};
    hotel::Scan inventory{};
    U64 started{}, model{};
    U32 revision{}, id{};
    bool ready{}, direct{}, resolved{};
};
inline Context context;
struct Probe {
    Screen screen{};
    U32 id{}, revision{}, serial{};
    U64 model{}, start{};
    prices::Valuation valuation{};
    int slots{-1}, children{-1}, cursor{}, found{};
    std::array<HandleBytes, 32> guids{};
    HandleBytes trunkGuid{};
    bool done{};
    Result result{};
};
inline Probe probe;

inline bool finish(const char* reason, bool counted = false, int maximum = -1) {
    auto& p = probe;
    p.done = true;
    if (counted) p.result = {p.found, maximum};
    if (g_state.diagnostics()) {
        const auto& v = p.valuation;
        char msg[320]{};
        std::snprintf(msg, sizeof(msg),
            "[WS-BAGS] %s id=%08X model=%016llX serial=%u rev=%u slots=%d children=%d read=%d count=%d "
            "stacks=%d key=%08X category=%08X shops=%08X/%08X/%08X/%08X/%08X max=%d status=%s source=inventory",
            name(p.screen), p.id, p.model, p.serial, p.revision, p.slots, p.children, p.cursor,
            p.result.count, v.positions, v.lastKey, v.lastType, v.shops[1], v.shops[2], v.shops[3],
            v.shops[4], v.shops[5], p.result.maximum, reason);
        hotel::log(msg);
    }
    return true;
}

inline bool readTrunk(Native& n, const hotel::Car& car, Item& full) {
    alignas(16) auto guid = car.guid;
    probe.slots = static_cast<int>(n.invoke(0x60C53ABAFCC11B47ULL, {car.inv, ptr(&guid), kTrunk}));
    Item trunk{};
    return n.ok && probe.slots == 1 &&
        n.invoke(0x4DA0A53541FEDA8EULL, {car.inv, ptr(&guid), kTrunk, 0, ptr(&trunk)}) &&
        !handleZero(trunk.guid) && trunk.guid != car.guid &&
        n.invoke(0x3B546F7668FF1710ULL, {car.inv, ptr(&trunk.guid), ptr(&full), 0}) &&
        full.guid == trunk.guid;
}

inline bool inspect(const vise_host_api_v1* api, const hotel::Scan& snap, Screen screen,
                    U32 id, U64 model, U32 revision, U64 now, bool direct = false) {
    auto& p = probe;
    if ((!id && !direct) || !model || !revision || !snap.serial || snap.incomplete) {
        const bool changed = p.revision != 0;
        if (changed) p = {};
        return changed;
    }
    const auto priority = prices::priorities();
    const bool restart = p.screen != screen || p.id != id || p.model != model || p.revision != revision ||
                         p.serial != snap.serial || p.valuation.priority != priority;
    if (restart) {
        p = {};
        p.screen = screen;
        p.id = id;
        p.model = model;
        p.revision = revision;
        p.serial = snap.serial;
        p.start = now;
        p.valuation.priority = priority;
    }
    if (p.done) return false;
    if (now - p.start > 2000) return finish("timeout", p.children >= 0 && p.cursor == p.children);
    const hotel::Car* selected = nullptr;
    for (const auto& car : snap.cars) {
        if (car.id != id) continue;
        if (selected || car.model != model || handleZero(car.guid)) return finish("identity");
        selected = &car;
    }
    Native n{api};
    if (!selected || (!direct && !hotel::recheck(n, *selected))) return finish("recheck");
    Item current{};
    if (!readTrunk(n, *selected, current)) return finish("trunk");
    if (restart) {
        p.trunkGuid = current.guid;
        p.children = current.childCount;
        if (p.children < 0 || p.children > int(p.guids.size())) return finish("bounds");
    } else if (p.trunkGuid != current.guid || p.children != current.childCount) return finish("changed");

    for (int budget = 4; p.cursor < p.children && budget > 0; --budget, ++p.cursor) {
        Item child{};
        if (!n.invoke(0xD4C7C4BB3265B7A0ULL, {selected->inv, ptr(&current.guid), U32(p.cursor), ptr(&child)}) ||
            handleZero(child.guid) || !child.model) return finish("child");
        alignas(16) U32 info[16]{};
        if (!n.invoke(0x4023EC4D016F5443ULL, {child.model, ptr(info), 0})) return finish("item-info");
        if (g_state.diagnostics() && p.cursor < 4) {
            char msg[140]{};
            std::snprintf(msg, sizeof(msg), "[WS-BAGS] item id=%08X index=%d key=%08X type=%08X bag=%d",
                id, p.cursor, child.model, info[1], int(info[1] == kBag));
            hotel::log(msg);
        }
        if (info[1] != kBag) continue;
        const auto end = p.guids.begin() + p.found;
        if (std::find(p.guids.begin(), end, child.guid) == end) p.guids[p.found++] = child.guid;
    }
    if (p.cursor < p.children) return restart;
    const auto failure = p.valuation.advance(n, selected->inv, p.guids.data(), p.found, id);
    if (!failure && p.valuation.index < p.found) return restart;
    Native verify{api};
    if (!direct && !hotel::recheck(verify, *selected)) return finish("changed");
    if (failure) return finish(failure, true);
    return finish("ok", true, p.valuation.total);
}

inline bool tick(const vise_host_api_v1* api, U32 id, U64 model, U32 revision, U64 now = GetTickCount64()) {
    if (!hotel::supported) return false;
    if (flush(now, probe.id)) probe = {};
    if (context.target.screen != Screen::None) context = {};
    if (hotel::request.load() || hotel::scan.serial || now >= hotel::snapshotUntil) id = 0;
    return inspect(api, hotel::snapshot, Screen::Hotel, id, model, revision, now);
}

// Card positions and vehicle item hashes are not persistent vehicle IDs. A partial
// index cannot establish uniqueness. A live entity must match its actual decor ID.
inline const hotel::Car* resolve(const hotel::Scan& index, U64 model, U32 item, U32 id) {
    if (index.incomplete || (!id && index.skipped)) return nullptr;
    const hotel::Car* found = nullptr;
    for (const auto& car : index.cars) {
        if (car.model != model || (id && car.id != id) || (item && car.itemHash != item)) continue;
        if (found) return nullptr;
        found = &car;
    }
    return found;
}

inline bool identify(Native& n, const HandleBytes& handle, U64& model, U32& id, U32* inventory = nullptr) {
    U64 lo{}, hi{};
    std::memcpy(&lo, handle.data(), 8);
    std::memcpy(&hi, handle.data() + 8, 8);
    if (!(lo || hi) || !n.invoke(0xD1F0E9882BD42914ULL, {lo, hi}) ||
        !n.invoke(0xA03313B33C26950BULL, {lo, hi})) return false;
    const auto actual = n.invoke(0x6DEF2C9A2589560CULL, {lo, hi});
    if (!actual || (model && model != actual) || !n.invoke(0xD21824F5CAB09D98ULL, {actual})) return false;
    model = actual;
    id = U32(n.invoke(0x889D0264BB249D8DULL, {lo, hi, 0x45EEBD7Du}));
    if (id == UINT32_MAX) id = 0;
    if (inventory) *inventory = U32(n.invoke(0xE4281958371DFEECULL, {lo, hi}));
    return n.ok;
}

inline bool liveRoot(Native& n, Context& c, U64 model, U32 id) {
    U32 inv{}, current{};
    if (!identify(n, c.target.entity, model, current, &inv) || current != id || inv == UINT32_MAX) return false;
    alignas(16) HandleBytes guid{};
    n.invoke(0xD3DDBD29249CD056ULL, {inv, ptr(&guid)});
    if (!n.ok || handleZero(guid)) return false;
    c.inventory.cars = {{id, 0, 0, 0, 0, model, inv, guid}};
    c.inventory.incomplete = false;
    c.direct = true;
    return true;
}

inline bool external(const vise_host_api_v1* api, const Target& target, U64 now = GetTickCount64()) {
    if (!hotel::supported) return false;
    if (flush(now, probe.id)) probe = {};
    auto& c = context;
    if (target.screen == Screen::None) {
        if (c.target.screen != Screen::None) c = {};
        if (probe.revision) probe = {};
        return false;
    }
    Native n{api};
    const bool changed = target != c.target;
    if (changed) {
        const bool sameMenu = c.target.screen == target.screen && now - c.started < 30000 && !c.direct;
        if (!sameMenu) {
            c = {};
            c.started = now;
            c.inventory.serial = 1;
            hotel::beginInventory(c.inventory, n);
        }
        c.target = target;
        ++c.revision;
        c.resolved = false;
        probe = {};
    }
    if (!c.ready) {
        if (!hotel::advanceInventory(c.inventory, n, 16, false)) return changed;
        c.inventory.incomplete |= !n.ok;
        c.ready = true;
    }
    const bool live = !handleZero(target.entity);
    if (!c.resolved) {
        c.resolved = true;
        U64 model = target.model;
        U32 id = 0;
        const bool valid = !live || identify(n, target.entity, model, id);
        const auto* car = valid && (!live || id) ? resolve(c.inventory, model, target.item, id) : nullptr;
        if (car) id = car->id;
        else if (!valid || !live || !liveRoot(n, c, model, id)) {
            if (g_state.diagnostics()) {
                char msg[168]{};
                std::snprintf(msg, sizeof(msg), "[WS-BAGS] %s unresolved model=%016llX item=%08X id=%08X cars=%zu skipped=%d",
                    name(target.screen), model, target.item, id, c.inventory.cars.size(), c.inventory.skipped);
                hotel::log(msg);
            }
            c.id = 0;
            return true;
        }
        c.id = id;
        c.model = model;
        c.inventory.serial = c.revision;
    }
    if (!c.id && !c.direct) return changed;
    if (live && (!probe.done || prices::priorities() != probe.valuation.priority)) {
        U64 verified = c.model;
        U32 actual{}, inv{};
        if (!identify(n, target.entity, verified, actual, c.direct ? &inv : nullptr) || actual != c.id ||
            (c.direct && inv != c.inventory.cars[0].inv)) {
            c = {};
            probe = {};
            return true;
        }
    }
    return inspect(api, c.inventory, target.screen, c.id, c.model, c.revision, now, c.direct) || changed;
}

inline Result forTarget(const Target& target) {
    return probe.done && target == context.target && probe.screen == target.screen &&
           probe.revision == context.revision ? probe.result : Result{};
}

inline Result forPanel(U32 id, U64 model, U32 revision) {
    const auto& p = probe;
    return p.done && p.screen == Screen::Hotel && id == p.id && model == p.model && revision == p.revision &&
           p.serial == hotel::snapshot.serial ? p.result : Result{};
}

inline void reset() {
    context = {};
    used = 0;
    dirty = false;
    rejected = 0;
    tooltip = lastMap = -2;
    lastMapAt = 0;
    prices::source = {};
    probe = {};
}
} // namespace ws::bags
