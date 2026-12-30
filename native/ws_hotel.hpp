#pragma once
#include "ws_mem.hpp"
#include "ws_state.hpp"
#include "ws_weapon_db.hpp"
#include <algorithm>
#include <atomic>
#include <vector>

namespace ws::hotel {
using U32 = std::uint32_t;
using U64 = std::uint64_t;
using Native = weapons::Natives;

// InventoryItemData, Scarlett 1.0.2.1. All native out buffers are owned by this tick.
using Item = weapons::InventoryItem;

struct Node {
    Item item;
    U32 inv;
    int depth;
    int next{};
    U32 slot{}; // Non-zero for the property directory, not ordinary item children.
};
struct Car {
    U32 id, owner, flags, setup, label;
    U64 model;
    U32 inv;
    HandleBytes guid;
    U32 itemHash{};
};
struct Scan {
    U32 serial{}, character{};
    std::vector<Node> nodes;
    std::vector<Car> cars;
    size_t cursor{};
    int reads{}, properties{}, skipped{};
    bool incomplete{};
};
inline Scan scan, snapshot;
inline U64 snapshotUntil{};
inline std::atomic<bool> canOrder{};
inline std::atomic<U32> request{};
inline bool supported{};
inline void log(const char* msg) {
    g_state.diagLog(msg);
}

inline U64 ptr(const void* p) { return reinterpret_cast<U64>(p); }
constexpr U32 kProperties = 0x7802A00Fu;
inline void enqueue(Scan& work, const Item& item, U32 inv, int depth, U32 slot = 0) {
    if (item.childCount <= 0 || handleZero(item.guid)) return;
    for (const auto& v : work.nodes)
        if (v.inv == inv && v.slot == slot && v.item.guid == item.guid) return;
    if (depth >= 8) { work.incomplete = true; return; }
    work.nodes.push_back({item, inv, depth, 0, slot});
}
inline void seed(Scan& work, Native& n, U32 inv) {
    if (inv == UINT32_MAX) return;
    for (U32 slot : {7u, 8u}) {
        alignas(16) HandleBytes guid{};
        if (!n.invoke(0x1CBF7518D855D957ULL, {inv, slot, ptr(&guid)}) || handleZero(guid)) continue;
        Item root{};
        if (n.invoke(0x3B546F7668FF1710ULL, {inv, ptr(&guid), ptr(&root), 0}) && root.childCount > 0) {
            root.guid = guid;
            enqueue(work, root, inv, 0);
        }
    }
    // shared::728D50 adds *all* property GUIDs, not just the default at slot 8.
    // The root native fills a GUID by reference; its return value is not a success flag.
    Item directory{};
    n.invoke(0xD3DDBD29249CD056ULL, {inv, ptr(&directory.guid)});
    if (handleZero(directory.guid)) return;
    directory.childCount = static_cast<std::int32_t>(
        n.invoke(0x60C53ABAFCC11B47ULL, {inv, ptr(&directory.guid), kProperties}));
    enqueue(work, directory, inv, 0, kProperties);
}

inline void consider(Scan& work, Native& n, U32 inv, Item& child) {
    if (!child.model || handleZero(child.guid)) return;
    alignas(16) U32 info[16]{};
    if (!n.invoke(0x4023EC4D016F5443ULL, {child.model, ptr(info), 0}) || !info[6] || info[1] == 0x5E6761A0u) return;
    const auto model = n.invoke(0x745232A5EAF4CDBFULL, {info[6]});
    if (!model || !n.invoke(0xD21824F5CAB09D98ULL, {model})) return;
    const auto data = n.invoke(0x4FC0409EFDA5E4E0ULL, {inv, ptr(&child.guid)});
    U32 record[10]{};
    if (!isCanonicalAddr(data, sizeof(record)) || !readable(data, record, sizeof(record))) {
        ++work.skipped;
        return;
    }
    const U32 id = record[5], owner = record[4], flags = record[9];
    if (!id || id == UINT32_MAX || (flags & 65536u)) return;
    for (auto& car : work.cars) {
        if (car.id == id) {
            if (car.model != model) work.incomplete = true;
            return;
        }
    }
    const auto label = static_cast<U32>(n.invoke(0x18E48FD30685E9FAULL, {model}));
    work.cars.push_back({id, owner, flags, record[8], label, model, inv, child.guid, info[6]});
}

inline bool recheck(Native& n, const Car& car) {
    alignas(16) auto guid = car.guid;
    Item item{};
    if (!n.invoke(0x3B546F7668FF1710ULL, {car.inv,ptr(&guid),ptr(&item),0}) || item.guid != guid) return false;
    alignas(16) U32 info[16]{};
    if (!n.invoke(0x4023EC4D016F5443ULL, {item.model,ptr(info),0}) || !info[6] ||
        n.invoke(0x745232A5EAF4CDBFULL,{info[6]}) != car.model) return false;
    const auto data = n.invoke(0x4FC0409EFDA5E4E0ULL, {car.inv, ptr(&guid)});
    U32 rec[10]{};
    return n.ok && isCanonicalAddr(data, sizeof(rec)) && readable(data,rec,sizeof(rec)) &&
        car.id == rec[5] && car.owner == rec[4] && car.setup == rec[8] && car.flags == rec[9];
}

// Shared inventory traversal. Only the hotel scan may publish picker events.
inline void beginInventory(Scan& work, Native& n) {
    const auto player = n.invoke(0x26A8372BB81C7A4FULL, {});
    work.character = static_cast<U32>(n.invoke(0x6BB683FC651CCE47ULL, {player}));
    if (work.character == 0xD058819Fu || work.character == 0x072B3FF4u) {
        auto own = static_cast<U32>(n.invoke(0xE31904351FEC1B2AULL, {work.character}));
        auto other = static_cast<U32>(n.invoke(0xE31904351FEC1B2AULL,
            {work.character == 0xD058819Fu ? 0x072B3FF4u : 0xD058819Fu}));
        seed(work, n, own);
        if (other != own) seed(work, n, other);
    }
}
inline bool advanceInventory(Scan& work, Native& n, int limit, bool emit) {
    char msg[240]{};
    for (int budget = 0; budget < limit && n.ok && work.cursor < work.nodes.size(); ++budget) {
        auto& node = work.nodes[work.cursor];
        if (node.next >= node.item.childCount) { ++work.cursor; continue; }
        if (++work.reads > 4096) { work.incomplete = true; break; }
        const auto inv = node.inv;
        const auto depth = node.depth + 1;
        Item item{};
        const auto index = static_cast<U32>(node.next++);
        if (node.slot) {
            if (n.invoke(0x4DA0A53541FEDA8EULL, {inv,ptr(&node.item.guid),node.slot,index,ptr(&item)})) {
                ++work.properties;
                enqueue(work, item, inv, depth);
            } else ++work.skipped;
            continue;
        }
        if (!n.invoke(0xD4C7C4BB3265B7A0ULL, {inv, ptr(&node.item.guid), index, ptr(&item)})) {
            ++work.skipped;
            continue;
        }
        if (item.model == 0xD74179C5u || item.model == 0x25C809AFu) {
            enqueue(work, item, inv, depth);
            continue;
        }
        const auto count = work.cars.size();
        consider(work, n, inv, item);
        if (count != work.cars.size()) {
            if (!emit || !kDeveloperBuild) continue;
            const auto& c = work.cars.back();
            std::snprintf(msg, sizeof(msg),
                R"({"serial":%u,"id":%u,"modelHex":"%016llX","label":%u,"owner":%u,"personal":%s,"setup":%u,"restricted":%s})",
                work.serial, c.id, c.model, c.label, c.owner, (c.flags & 2048) ? "true" : "false", c.setup,
                (c.flags & 1024) ? "true" : "false");
            g_state.pushEvent("ws:hotel:car", msg);
        } else {
            enqueue(work, item, inv, depth);
        }
    }
    return !n.ok || work.cursor >= work.nodes.size() || work.reads > 4096;
}

inline void tick(const vise_host_api_v1* api) {
    if (!supported) return;
    Native n{api};
    if (const auto serial = request.exchange(0)) {
        scan = {};
        snapshot = {};
        if (serial == UINT32_MAX) return;
        scan.serial = serial;
        beginInventory(scan, n);
    }
    if (!scan.serial || !advanceInventory(scan, n, 24, true)) return;
    char msg[240]{};
    scan.incomplete |= !n.ok;
    if (kDeveloperBuild) {
        std::snprintf(msg, sizeof(msg),
            R"({"serial":%u,"active":%u,"count":%zu,"reads":%d,"properties":%d,"skipped":%d,"ready":%s,"partial":%s})",
            scan.serial, scan.character, scan.cars.size(), scan.reads, scan.properties, scan.skipped,
            (canOrder.load() && !scan.incomplete) ? "true" : "false", (scan.incomplete || scan.skipped) ? "true" : "false");
        g_state.pushEvent("ws:hotel:done", msg);
    }
    snapshotUntil = GetTickCount64() + 120000;
    snapshot = std::move(scan);
    scan = {};
}
inline void reset() {
    supported = false;
    snapshot = {};
    canOrder = false;
    request = 0;
    snapshotUntil = 0;
    scan = {};
}
} // namespace ws::hotel
