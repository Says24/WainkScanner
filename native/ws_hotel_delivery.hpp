#pragma once
#include "ws_hotel_picker.hpp"
#include "ws_hooks_scooter.hpp"
#include "ws_rvas.hpp"
#include <bit>

// Scarlett 1.0.2.1 type records (hash at +8, byte size at +0x60):
// native::9777103E0D8B32B2 is the 32-byte garage request (gamemodes::23C173).
// shared::1496655667531DAB is the 4-byte hotel request (shared::85DB69).
namespace ws::hotel::delivery {
constexpr U32 kGarageRequest = 0x8AE82C70u;
constexpr U32 kHotelRequest = 0xE56DDF90u;

struct Payload {
    U32 id, owner;
    U64 model;
    std::uint8_t flags[8];
    U32 price;
    std::uint8_t alternate;
    std::uint8_t pad[3];
};
static_assert(sizeof(Payload) == 32 && offsetof(Payload, price) == 24);
struct Entity { U64 lo{}, hi{}; bool operator==(const Entity&) const = default; };
using Submit = void(*)(U32, const void*, U32);
using Dispatch = U64(*)(U64, U32, picker::Message*);

inline SRWLOCK lock = SRWLOCK_INIT;
inline Entity observed{};
inline std::atomic<U32> expected{};
inline std::atomic<U64> order{};
inline std::atomic<bool> superseded{};
inline bool enabled{};
inline U64 deadline{}, pollAt{}, stableSince{}, cooldown{};
inline Entity actor{}, candidate{};
inline Car selected{};
inline U32 active{}, interior{};
inline bool seating{};
inline const char* waitingFor{};
struct Pending {
    U64 ticket{}, until{}, retryAt{};
    Entity player{};
    U32 room{};
    bool waiting{};
};
inline Pending pending{};

inline void onEvent(U32, const void*, U32);
inline void getDecor(Call*);
inline void setDecor(Call*);
inline void openMenu(Call*);
inline void closeMenu(Call*);
inline void plainRow(Call*);
inline void blipRow(Call*);
inline void realEstate(Call*);
inline void inventoryItem(Call*);
inline U64 onDispatch(U64, U32, picker::Message*);

inline hooks_scooter::HookSlot slots[] = {
    {"Story event submission", Rvas1021::kStoryEventSubmit, Rvas1021::kPrologueStoryEventSubmit, reinterpret_cast<void*>(onEvent)},
    {"DECOR_GET_INT", Rvas1021::kDecorGetInt, Rvas1021::kPrologueDecorGetInt, reinterpret_cast<void*>(getDecor)},
    {"DECOR_SET_INT", Rvas1021::kDecorSetInt, Rvas1021::kPrologueDecorSetInt, reinterpret_cast<void*>(setDecor)},
    {"HUD open picker", Rvas1021::kHotelOpen, Rvas1021::kPrologueHotelOpen, reinterpret_cast<void*>(openMenu)},
    {"HUD close picker", Rvas1021::kHotelClose, Rvas1021::kPrologueHotelClose, reinterpret_cast<void*>(closeMenu)},
    {"HUD picker item", Rvas1021::kHotelRow, Rvas1021::kPrologueHotelRow, reinterpret_cast<void*>(plainRow)},
    {"HUD picker item + blip", Rvas1021::kHotelBlipRow, Rvas1021::kPrologueHotelBlipRow, reinterpret_cast<void*>(blipRow)},
    {"Property parking lots", Rvas1021::kHotelLots, Rvas1021::kPrologueHotelLots, reinterpret_cast<void*>(realEstate)},
    {"Inventory item", Rvas1021::kHotelItem, Rvas1021::kPrologueHotelItem, reinterpret_cast<void*>(inventoryItem)},
    {"UI script event dispatch", Rvas1021::kHotelUiEvent, Rvas1021::kPrologueHotelUiEvent, reinterpret_cast<void*>(onDispatch)},
};

inline bool normal(Call* c) { return c && c->flags >= 0 && c->args; }
inline void openMenu(Call* c) {
    reinterpret_cast<Handler>(slots[3].original)(c);
    if (normal(c)) picker::open();
}
inline void closeMenu(Call* c) {
    if (c && c->flags >= 0) picker::close();
    reinterpret_cast<Handler>(slots[4].original)(c);
}
inline void plainRow(Call* c) {
    if (normal(c)) picker::stockRow(c->args[0],0,c->args[2] != 0);
    reinterpret_cast<Handler>(slots[5].original)(c);
}
inline void blipRow(Call* c) {
    if (normal(c)) picker::stockRow(c->args[0],c->args[1],c->args[3] != 0);
    reinterpret_cast<Handler>(slots[6].original)(c);
}
inline void realEstate(Call* c) {
    if (normal(c)) picker::lots(U32(c->args[0]));
    reinterpret_cast<Handler>(slots[7].original)(c);
}
inline void inventoryItem(Call* c) {
    reinterpret_cast<Handler>(slots[8].original)(c);
    if (picker::collecting && normal(c) && c->result && c->result[0] && c->args[2]) {
        HandleBytes guid{};
        if (readVal(c->args[2],guid)) picker::evidence.guid = guid;
    }
}
inline U64 onDispatch(U64 mgr, U32 channel, picker::Message* input) {
    const auto orig = reinterpret_cast<Dispatch>(slots[9].original);
    if (channel == picker::kChannel && input && picker::building.load()) {
        alignas(16) auto msg = *input;
        if (picker::route(msg)) return orig(mgr,channel,&msg);
    }
    return orig(mgr,channel,input);
}

inline bool regular(const Payload& p) {
    return p.id && p.id != UINT32_MAX && p.model && p.price <= 10000000 &&
        (!p.owner || p.owner == UINT32_MAX || p.owner == 0xD058819Fu || p.owner == 0x072B3FF4u) &&
        p.flags[0] <= 1 && p.flags[1] <= 1 && !p.flags[2] && !p.flags[3] &&
        p.flags[4] <= 1 && p.alternate <= 1;
}

inline void onEvent(U32 type, const void* data, U32 size) {
    bags::observeEvent(type, data, size);
    // Stock calls must always win over an earlier outstanding mod request.
    // Our own two submits use the original trampoline and never re-enter this hook.
    if (type == kGarageRequest || type == kHotelRequest) superseded = true;
    reinterpret_cast<Submit>(slots[0].original)(type, data, size);
}

inline void observeDecor(Call* c, U32 id) {
    if (id && expected.load() == id && static_cast<U32>(c->args[2]) == 0x45EEBD7Du) {
        AcquireSRWLockExclusive(&lock);
        observed = {c->args[0], c->args[1]};
        ReleaseSRWLockExclusive(&lock);
    }
}
inline void getDecor(Call* c) {
    reinterpret_cast<Handler>(slots[1].original)(c);
    if ((!picker::collecting && !expected.load()) || !normal(c) || !c->result) return;
    if (picker::collecting && U32(c->args[2]) == 0x45EEBD7Du) {
        picker::evidence.decor = U32(c->result[0]);
        picker::evidence.lo = c->args[0];
        picker::evidence.hi = c->args[1];
    }
    if (expected.load()) observeDecor(c, U32(c->result[0]));
}
inline void setDecor(Call* c) {
    reinterpret_cast<Handler>(slots[2].original)(c);
    if (expected.load() && c && c->args) observeDecor(c, static_cast<U32>(c->args[3]));
}
inline void report(const char* state, U32 id = 0) {
    if (!kDeveloperBuild) return;
    char buf[100]{};
    std::snprintf(buf, sizeof(buf), R"({"status":"%s"})", state);
    g_state.pushEvent("ws:hotel:status", buf);
    if (g_state.diagnostics()) {
        std::snprintf(buf, sizeof(buf), "[WS-HOTEL] %s id=%08X", state, id ? id : selected.id);
        log(buf);
    }
}
inline void finish(const char* status) {
    expected = 0;
    deadline = stableSince = pollAt = 0;
    seating = false;
    waitingFor = nullptr;
    report(status);
    selected = {};
}
inline Entity ped(Native& n) {
    Entity h{};
    h.lo = n.invoke(0x6471F11FF69D8A77ULL, {}, &h.hi);
    return h;
}
inline bool exists(Native& n, Entity h) {
    return (h.lo || h.hi) && n.invoke(0xD1F0E9882BD42914ULL, {h.lo,h.hi}) != 0;
}
inline bool samePlayer(Native& n, Entity player, U32 character) {
    auto index = n.invoke(0x26A8372BB81C7A4FULL, {});
    return exists(n, player) &&
        static_cast<U32>(n.invoke(0x6BB683FC651CCE47ULL, {index})) == character &&
        // IS_PLAYER_CONTROL_ON in Scarlett validates a prompt ID, not a player.
        !n.invoke(0x5649534553544F02ULL, {}) && // VISE story mission_active_hash
        !n.invoke(0x7736AFC7CCE82124ULL, {player.lo,player.hi,1}) &&
        !n.invoke(0xE2DA35F466854298ULL, {player.lo,player.hi,0,0,1}) && n.ok;
}
inline bool readyOnFoot(Native& n, Entity player) {
    return !n.invoke(0x5729033625EDA6F2ULL,{}) &&
        n.invoke(0x4C80A64DFE011982ULL,{player.lo,player.hi}) && n.ok;
}
inline bool matching(Native& n, Entity vehicle, const Car& car) {
    return exists(n, vehicle) && n.invoke(0x6DEF2C9A2589560CULL, {vehicle.lo,vehicle.hi}) == car.model &&
        static_cast<U32>(n.invoke(0x889D0264BB249D8DULL, {vehicle.lo,vehicle.hi,0x45EEBD7Du})) == car.id && n.ok;
}
inline Entity driverOf(Native& n, Entity h) {
    Entity driver{};
    driver.lo = n.invoke(0x9C8175D8D69C4A3EULL,{h.lo,h.hi},&driver.hi);
    return driver;
}
inline void waitFor(const char* reason) {
    stableSince = 0;
    if (!g_state.diagnostics()) return;
    if (waitingFor && std::strcmp(waitingFor,reason)==0) return;
    waitingFor = reason;
    char buf[128]{};
    std::snprintf(buf,sizeof(buf),"[WS-HOTEL] waiting=%s id=%08X",reason,selected.id);
    log(buf);
}

inline void submit(const Car& car, U32 character, U64 now, const Pending& requestData) {
    if (!enabled || !slots[0].original) { report("unavailable"); return; }
    if (car.flags & (65536u | 1024u)) { report("blocked",car.id); return; }
    if (now < cooldown || expected.load() || hooks_scooter::g_scooterOpen.load()) { report("busy",car.id); return; }
    // Normal, no impound recovery, no alternate delivery. Hotel calls have no quoted fee.
    Payload payload{car.id,car.owner,car.model,{},0,0,{}};
    if (!regular(payload)) { report("blocked",car.id); return; }
    actor = requestData.player;
    interior = requestData.room;
    selected = car;
    active = character;
    AcquireSRWLockExclusive(&lock);
    observed = {};
    ReleaseSRWLockExclusive(&lock);
    candidate = {};
    waitingFor = nullptr;
    expected = car.id;
    pollAt = now + 1200;
    deadline = now + 60000;
    cooldown = now + 1500;
    reinterpret_cast<Submit>(slots[0].original)(kGarageRequest, &payload, sizeof(payload));
    report("sent");
}

inline void tick(const vise_host_api_v1* api) {
    if (!enabled) return;
    const auto now = GetTickCount64();
    if (!g_state.getConfig().hotelEnabled || superseded.exchange(false)) {
        order = 0;
        pending = {};
        if (expected.load()) finish("cancel");
        return;
    }
    canOrder = (slots[0].original != nullptr);
    Native n{api};
    if (const auto cmd = order.exchange(0)) {
        pending = {};
        if (cmd == UINT64_MAX) {
            if (expected.load()) finish("cancel");
            return;
        }
        if (expected.load()) { report("busy",U32(cmd)); return; }
        const auto player = ped(n);
        if (!exists(n,player)) { report("no player",U32(cmd)); return; }
        const auto room = U32(n.invoke(0xA89B909E4BE89767ULL,{player.lo,player.hi}));
        if (!n.ok) { report("no interior",U32(cmd)); return; }
        pending = {cmd,now+8000,now,player,room};
    }
    if (pending.ticket && now >= pending.retryAt) {
        const auto attempt = pending;
        pending = {};
        const U32 id = U32(attempt.ticket), seq = U32(attempt.ticket >> 32);
        if (!snapshot.serial || seq != snapshot.serial || now > snapshotUntil || snapshot.incomplete) {
            report("stale",id); return;
        }
        if (now > attempt.until || ped(n) != attempt.player ||
            U32(n.invoke(0xA89B909E4BE89767ULL,{attempt.player.lo,attempt.player.hi})) != attempt.room ||
            !samePlayer(n,attempt.player,snapshot.character)) {
            report(n.ok ? "player unavailable" : "player check failed",id);
            return;
        }
        // The native close can precede the end of the phone animation.
        if (!readyOnFoot(n,attempt.player)) {
            if (!n.ok) { report("animation check failed",id); return; }
            if (!attempt.waiting) report("waiting for phone",id);
            pending = attempt;
            pending.waiting = true;
            pending.retryAt = now + 100;
            return;
        }
        auto it = std::find_if(snapshot.cars.begin(),snapshot.cars.end(),[&](const auto& c){return c.id == id;});
        if (it == snapshot.cars.end() || !recheck(n, *it)) { report("stale",id); return; }
        submit(*it, snapshot.character, now, attempt);
    }
    if (!expected.load() || now < pollAt) return;
    if (now >= deadline) { finish("timeout"); return; }
    pollAt = now + 200;
    if (ped(n) != actor || !n.ok) { finish("cancel"); return; }
    if (seating) {
        if (!matching(n, candidate, selected)) { finish("manual"); return; }
        const auto driver = driverOf(n,candidate);
        if (n.ok && driver == actor) finish("seated");
        else if (!n.ok || (driver.lo || driver.hi)) finish("manual");
        return;
    }
    if (U32(n.invoke(0xA89B909E4BE89767ULL, {actor.lo,actor.hi})) != interior || !n.ok) {
        finish("left hotel"); return;
    }
    AcquireSRWLockShared(&lock);
    const auto h = observed;
    ReleaseSRWLockShared(&lock);
    if (h != candidate) { candidate = h; stableSince = 0; }
    // Hotel rooms and garage spawn points need not be within 120 m. The
    // property script moves the exact registered vehicle to the driveway.
    if (!matching(n,h,selected)) return waitFor("vehicle");
    if (driverOf(n,h) != Entity{} || !n.ok) return waitFor("driver");
    if (!n.invoke(0x355B131B1FAD3E4EULL,{h.lo,h.hi,UINT32_MAX})) return waitFor("seat");
    const auto speed = std::bit_cast<float>(U32(n.invoke(0x5ACC207E04945AEFULL,{h.lo,h.hi})));
    if (!n.ok || !(speed < 0.6f)) return waitFor("stop");
    if (!samePlayer(n,actor,active)) { finish("cancel"); return; }
    if (!readyOnFoot(n,actor)) return waitFor("player");
    if (!stableSince) { stableSince = now; waitingFor = nullptr; return; }
    if (now - stableSince < 1600) return;
    // shared::991818 looks up an already instantiated vehicle. Once it
    // exists, let the property script handle the driveway, camera and seats.
    seating = true;
    pollAt = now + 600;
    deadline = now + 32000;
    const U32 ticket = selected.id;
    reinterpret_cast<Submit>(slots[0].original)(kHotelRequest, &ticket, sizeof(ticket));
    report("valet");
}

inline unsigned start(const vise_host_api_v1* host) {
    if (!host || !host->register_hook) return 0;
    unsigned mask = 0;
    for (size_t i = 0; i < std::size(slots); ++i) {
        auto& s = slots[i];
        vise_hook_desc_v1 d{};
        d.size = sizeof(d);
        d.target_rva = s.rva;
        d.expected = s.prologue.data();
        d.expected_len = 8;
        d.detour = s.detour;
        d.original = &s.original;
        if (host->register_hook(host->ctx, &d, &s.handle) == VISE_OK) {
            mask |= 1u << i;
        } else {
            char msg[160]{};
            std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] WARN hook failed: %s @ +0x%08llX",
                          s.name, static_cast<unsigned long long>(s.rva));
            vise::Host(host).log(VISE_LOG_WARN, msg);
        }
    }
    enabled = (mask & 1u) != 0 && ((mask & 6u) != 0);
    // Refuse to extend a menu without native lifecycle, both row formats, ID/GUID capture and dispatch.
    picker::available = enabled && (mask & 0x37Au) == 0x37Au;
    return mask;
}

inline void stop(const vise_host_api_v1* host) {
    enabled = false;
    pending = {};
    picker::reset();
    if (host && host->unregister_hook) for (auto& s : slots) {
        if (vise_handle_valid(s.handle)) {
            host->unregister_hook(host->ctx,s.handle);
            s.handle = {};
            s.original = nullptr;
        }
    }
    expected = 0;
    AcquireSRWLockExclusive(&lock);
    observed = {};
    ReleaseSRWLockExclusive(&lock);
    actor = {};
    candidate = {};
    selected = {};
    active = interior = 0;
    superseded = false;
    order = 0;
    cooldown = deadline = stableSince = pollAt = 0;
    seating = false;
}
} // namespace ws::hotel::delivery
