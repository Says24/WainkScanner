#pragma once
#include "ws_state.hpp"
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>

// Weapon inventory traversal, stock preset mapping (shared::func_1A3D0B),
// and tick-thread ITEMDATABASE metadata/effect caching for Scarlett 1.0.2.1.
namespace ws::weapons {

using U64 = std::uint64_t;
using U32 = std::uint32_t;
using Stats = std::array<int, 4>;

constexpr std::array<U32, 4> labels{0x11C4AAB3u, 0xE6802F30u, 0xF0F0D04Du, 0x7E67E7ABu};
constexpr std::array<U32, 4> effects{0x274FD2E4u, 0x923A16FEu, 0x0E0EA75Bu, 0x1D7F9A9Eu};
constexpr U64 kEmptyTrunkIcon = 0x9219E844E8BFE195ULL;
constexpr U32 kTagUniqueFrame = 0x3AA8CD12u;
constexpr U32 kInvalidSlot    = 0xA1212100u;

constexpr int indexOf(const std::array<U32, 4>& keys, U32 key) {
    for (int i = 0; i < 4; ++i) if (keys[i] == key) return i;
    return -1;
}

template<class T> inline T field(U64 object, unsigned offset, T fallback = {}) {
    T value{};
    return isCanonicalAddr(object, offset + sizeof(T)) && readVal(object + offset, value) ? value : fallback;
}

inline void logInit(const char* fmt, ...) {
    if (!kDeveloperBuild) return;
    auto api = g_state.hostApi.load(std::memory_order_acquire);
    if (!api || !api->log) return;
    char msg[512]{};
    const int prefix = std::snprintf(msg, sizeof(msg), "[WS weapons] ");
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg + prefix, sizeof(msg) - prefix, fmt, args);
    va_end(args);
    api->log(api->ctx, VISE_LOG_INFO, {msg, std::strlen(msg)});
}

// Diagnostic logging strictly gated on user's debugLog setting (zero spam in release gameplay).
inline void log(const char* fmt, ...) {
    if (!g_state.diagnostics()) return;
    auto api = g_state.hostApi.load(std::memory_order_acquire);
    if (!api || !api->log) return;
    char msg[512]{};
    const int prefix = std::snprintf(msg, sizeof(msg), "[WS weapons] t=%llu ", GetTickCount64());
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg + prefix, sizeof(msg) - prefix, fmt, args);
    va_end(args);
    api->log(api->ctx, VISE_LOG_INFO, {msg, std::strlen(msg)});
}

// Exact stock preset table from shared::func_1A3D0B (Scarlett 1.0.2.1).
// Only used to verify the identity of a weapon against the panel potential.
constexpr U32 stockPresetForModel(U32 model) {
    switch (model) {
    case joaat32_ci("weaponspec_pistol_military_default"): return joaat32_ci("weaponpreset_pistol_military_standard");
    case 0xB46F4EFEu: return 0x80C910BEu;
    case 0xA0F6D6A7u: return joaat32_ci("weaponpreset_pistol_civilian_standard");
    case 0x63701876u: return joaat32_ci("weaponpreset_pistol_service_standard");
    case 0x5875B5DCu: return joaat32_ci("weaponpreset_pistol_polymer_standard");
    case 0x58A6DAA2u: return joaat32_ci("weaponpreset_pistol_polymer_auto");
    case 0x9FCAD864u: return joaat32_ci("weaponpreset_pistol_tactical_standard");
    case 0x29EB8AE0u: return 0x120DD084u;
    case 0x40C2BFB8u: return joaat32_ci("weaponpreset_revolver_compact_standard");
    case 0xB0942FB7u: return joaat32_ci("weaponpreset_revolver_civilian_standard");
    case 0x63900E61u: return 0x0B5A2363u;
    case 0xA96D4140u: return joaat32_ci("weaponpreset_revolver_heavy_standard");
    case 0x796A1F2Au: return 0x2E6B942Du;
    case 0x241C85A2u: return joaat32_ci("weaponpreset_smg_micro_standard");
    case 0x817F229Bu: return 0x742AB553u;
    case 0x3B209582u: return joaat32_ci("weaponpreset_smg_tactical_standard");
    case 0xEDDA1BF8u: return joaat32_ci("weaponpreset_smg_compact_short");
    case 0x5EA6E528u: return 0x974CE4E8u;
    case 0x42A2194Au: return 0xEFCA4C63u;
    case 0x9B877501u: return joaat32_ci("weaponpreset_smg_compact_standard");
    case 0x78F78BADu: return joaat32_ci("weaponpreset_smg_assault_standard");
    case 0xF238661Cu: return joaat32_ci("weaponpreset_shotgun_pumpaction_standard");
    case 0x73C0E6BDu: return joaat32_ci("weaponpreset_shotgun_pumpaction_short");
    case 0x3A7F4DE1u: return 0xE6FF6BE3u;
    case 0xF6A49C8Cu: return joaat32_ci("weaponpreset_shotgun_sbs_short");
    case 0x6EE185ACu: return joaat32_ci("weaponpreset_shotgun_double_standard");
    case 0xDD26FA33u: return 0xF00DD5F0u;
    case 0x2E40179Cu: return joaat32_ci("weaponpreset_shotgun_semiauto_standard");
    case 0xA4C51AAEu: return 0x43530BB0u;
    case 0x62315124u: return 0xA99DEB62u;
    case 0x8A47693Cu: return joaat32_ci("weaponpreset_shotgun_assault_standard");
    case 0x218CBD7Du: return joaat32_ci("weaponpreset_shotgun_semiauto_short");
    case 0x5DD5E66Du: return joaat32_ci("weaponpreset_autorifle_assault_standard");
    case 0x01B42DD9u: return 0xDB9665D3u;
    case 0x298D4E30u: return joaat32_ci("weaponpreset_autorifle_carbine_standard");
    case 0x1CDD313Eu: return joaat32_ci("weaponpreset_autorifle_bullpup_standard");
    case 0xB371B958u: return 0xC8F6B31Du;
    case 0xD20C3144u: return 0xB5717120u;
    case 0x5694B416u: return 0xF454B5BAu;
    case 0xACBF3E81u: return 0x57F5ACD1u;
    case 0xCF339C0Du: return 0xEC59ED87u;
    case 0xE685E32Fu: return joaat32_ci("weaponpreset_tacrifle_carbine_standard");
    case 0x77080F3Eu: return 0x43A642C7u;
    case 0x13A8DC79u: return joaat32_ci("weaponpreset_sniper_country_standard");
    case 0x3DB03763u: return 0xAE75AEDBu;
    case 0xC4E9D4EDu: return 0xD5ED826Du;
    case 0x2F824957u: return 0x85C04711u;
    case 0xF6F083A9u: return 0xB5F1F0BFu;
    case 0xD1882243u: return joaat32_ci("weaponpreset_heavy_combatmg_standard");
    case 0xF2FB85F4u: return joaat32_ci("weaponpreset_heavy_gpmg_standard");
    case 0x9A605B86u: return joaat32_ci("weaponpreset_launched_compactgl_standard");
    case 0x7115D13Au: return joaat32_ci("weaponpreset_launched_grenade_standard");
    case 0x1FEF3CBDu: return joaat32_ci("weaponpreset_launched_rpg_standard");
    case 0x5DDF8E20u: return joaat32_ci("weaponpreset_launched_rpg_homing");
    case 0x6B992EEEu: return joaat32_ci("weaponpreset_melee_knife_hunter");
    case 0xA17B7528u: return joaat32_ci("weaponpreset_melee_knife_survival");
    case 0x8D6185FCu: return joaat32_ci("weaponpreset_melee_knife_fixed");
    case 0xEC26DA4Au: return joaat32_ci("weaponpreset_melee_knife_diver");
    case 0x4969611Cu: return joaat32_ci("weaponpreset_melee_knife_combat");
    case 0xBB98E9A9u: return joaat32_ci("weaponpreset_melee_knife_edc");
    case 0x3DEF9F33u: return joaat32_ci("weaponpreset_melee_knife_switchblade");
    case 0xE9578D10u: return joaat32_ci("weaponpreset_melee_knuckle_standard");
    case 0x304358EDu: return joaat32_ci("weaponpreset_melee_baton_standard");
    case 0x29E48687u: return joaat32_ci("weaponpreset_melee_bat_wood");
    case 0xA856495Au: return joaat32_ci("weaponpreset_melee_bat_metal");
    case 0xCECD88ABu: return 0xA6DC2F7Fu;
    case 0xCCCA787Du: return 0x8603B6C8u;
    case 0x25EAE03Cu: return joaat32_ci("weaponpreset_thrown_bomb_standard");
    case 0x82ACE2D4u: return joaat32_ci("weaponpreset_thrown_flashbang_standard");
    case 0xC24E18BFu: return 0x400F8BB1u;
    case 0x517AB3F0u: return 0x3DC9A051u;
    default: return 0u;
    }
}

struct Natives {
    const vise_host_api_v1* api;
    bool ok{true};
    U64 invoke(U64 hash, std::initializer_list<U64> args, U64* high = nullptr) {
        if (!ok || !api || !api->invoke_native) return 0;
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = static_cast<U32>(args.size());
        std::copy(args.begin(), args.end(), ctx.args);
        const auto status = api->invoke_native(api->ctx, hash, &ctx);
        if (status != VISE_OK) {
            log("native=%016llX status=%d", hash, static_cast<int>(status));
            ok = false;
            return 0;
        }
        if (high) *high = ctx.returns[1];
        return ctx.returns[0];
    }
    // Optional native probe that does not poison n.ok if unavailable (e.g. unit test mocks).
    bool tryInvoke(U64 hash, std::initializer_list<U64> args, U64& out0, U64* high = nullptr) const {
        out0 = 0;
        if (!api || !api->invoke_native) return false;
        vise_native_ctx_v1 ctx{};
        ctx.size = sizeof(ctx);
        ctx.arg_count = static_cast<U32>(args.size());
        std::copy(args.begin(), args.end(), ctx.args);
        if (api->invoke_native(api->ctx, hash, &ctx) != VISE_OK) return false;
        out0 = ctx.returns[0];
        if (high) *high = ctx.returns[1];
        return true;
    }
};

struct Keys {
    std::array<U32, 64> values{};
    U32 size{};
    bool copy(U64 ptr) {
        if (!ptr) return true;
        size = field<U32>(ptr, 8, 0xFFFFFFFFu);
        if (size == 0) return true;
        if (size > values.size() || field<U32>(ptr, 0x10) != 4) return false;
        return readable(ptr + 0x28, values.data(), size * sizeof(U32));
    }
};

enum class Class { Other, Short, Long };
struct Name { U32 title{}, sub{}; };

inline bool capacity(int value) { return value > 0 && value <= 9999; }

// Fixed-size tick-thread caches for immutable ITEMDATABASE metadata.
// Eliminates 150-250+ native calls per LB press after initial warmup.
struct EffectCacheEntry {
    U32 key{};
    bool valid{};
    Stats delta{};
};

struct ModelMeta {
    U32 model{};
    bool valid{};
    bool firearm{};
    Class kind{Class::Other};
    Name name{};
    U32 defaultSubItem{};
    U32 stockPreset{};
    Stats stockStats{};
    bool hasStockStats{};
};

inline std::array<EffectCacheEntry, 512> effectCache{};
inline std::size_t effectCacheNext{};
inline std::array<ModelMeta, 128> modelCache{};
inline std::size_t modelCacheNext{};

inline void clearCaches() {
    effectCache = {};
    effectCacheNext = 0;
    modelCache = {};
    modelCacheNext = 0;
}

inline bool queryItemEffectDelta(Natives& n, U32 item, Stats& outDelta) {
    outDelta = {};
    if (!item) return true;
    for (const auto& e : effectCache) {
        if (e.key == item) {
            outDelta = e.delta;
            return e.valid;
        }
    }
    U64 array{};
    const auto found = n.invoke(0x23AA44196C86419FULL, {item, reinterpret_cast<U64>(&array), 0});
    bool ok = n.ok;
    if (found && ok) {
        Keys ids{};
        if (!ids.copy(array)) {
            ok = false;
        } else {
            for (U32 i = 0; i < ids.size; ++i) {
                alignas(16) std::array<std::int32_t, 8> info{};
                if (!n.invoke(0xD802E54030D2C9F2ULL, {ids.values[i], reinterpret_cast<U64>(&info), 0})) {
                    ok = false;
                    break;
                }
                const int idx = indexOf(effects, static_cast<U32>(info[1]));
                if (idx >= 0) {
                    if (info[2] < -10000 || info[2] > 10000) { ok = false; break; }
                    outDelta[idx] += info[2];
                }
            }
        }
    }
    if (n.ok) {
        auto& slot = effectCache[effectCacheNext++ % effectCache.size()];
        slot = {item, ok, outDelta};
    }
    return ok;
}

inline bool addItem(Natives& n, U32 item, Stats& stats) {
    Stats delta{};
    if (!queryItemEffectDelta(n, item, delta)) return false;
    for (int i = 0; i < 4; ++i) stats[i] += delta[i];
    return true;
}

inline bool itemHasTag(const Natives& n, U32 item, U32 tag) {
    if (!item || !tag) return false;
    U64 ret{};
    return n.tryInvoke(0xA52A97A900A04A9FULL, {item, tag, 0}, ret) && ret != 0;
}

// Mirror of type_4A502200C76ABCC5::Method_19 (shared::func_1A3BD2):
// resolves the attachment's default slot hash under defaultSubItem (receiver) or model.
inline U32 resolveItemSlot(const Natives& n, U32 model, U32 defaultSubItem, U32 item) {
    if (!item) return kInvalidSlot;
    auto querySlot = [&](U32 parent) -> U32 {
        if (!parent) return kInvalidSlot;
        U64 validItem{}, validParent{}, slotRaw{};
        if (n.tryInvoke(0x77CCC02E92A2AE4EULL, {item, 0}, validItem) && validItem == 0) return kInvalidSlot;
        if (n.tryInvoke(0x77CCC02E92A2AE4EULL, {parent, 0}, validParent) && validParent == 0) return kInvalidSlot;
        if (!n.tryInvoke(0xA827E8BD9BAD4E2CULL, {item, parent, 0}, slotRaw)) return kInvalidSlot;
        const U32 slot = static_cast<U32>(slotRaw);
        return slot ? slot : kInvalidSlot;
    };
    if (item == defaultSubItem || itemHasTag(n, item, kTagUniqueFrame)) {
        return querySlot(model);
    }
    if (defaultSubItem) {
        const U32 subSlot = querySlot(defaultSubItem);
        if (subSlot != kInvalidSlot) return subSlot;
    }
    return querySlot(model);
}

// Slot-deduplicated attachment map mirroring type_EE440B7B700DC55B::Method_32 (func_3D067D).
struct SlotMap {
    struct Entry {
        U32 slotKey{};
        U32 item{};
    };
    std::array<Entry, 32> entries{};
    U32 count{};

    void put(U32 slot, U32 item) {
        if (!item) return;
        const U32 key = (slot != 0 && slot != kInvalidSlot) ? slot : item;
        for (U32 i = 0; i < count; ++i) {
            if (entries[i].slotKey == key || entries[i].item == item) {
                entries[i].slotKey = key;
                entries[i].item = item;
                return;
            }
        }
        if (count < entries.size()) {
            entries[count++] = {key, item};
        }
    }

    bool containsItem(U32 item) const {
        for (U32 i = 0; i < count; ++i) if (entries[i].item == item) return true;
        return false;
    }
};

inline Class weaponClass(Natives& n, U32 model) {
    if (!model) return Class::Other;
    for (const auto& e : modelCache) {
        if (e.model == model && e.valid) return e.kind;
    }
    if (n.invoke(0x0F57373710CB6546ULL, {model})) return Class::Short;
    if (n.invoke(0xDCA728E5A6798C28ULL, {model})) return Class::Long;
    return Class::Other;
}

// shared::func_377839 and func_377D11 select title/subtitle text hashes from ITEMDATABASE UI data.
inline Name weaponName(Natives& n, U32 model) {
    alignas(16) U64 data[4]{};
    Name name{};
    U64 ret{};
    if (!model || !n.tryInvoke(0x2398539F4790833DULL, {model, reinterpret_cast<U64>(data), 0}, ret) || !ret)
        return {model, 0};
    const auto arr = data[2];
    const auto count = field<U32>(arr, 8);
    if (!count || count > 128 || field<U32>(arr, 0x10) != 8) return {model, 0};
    for (U32 i = 0; i < count; ++i) {
        const auto key = field<U64>(arr, 0x28 + i * 8);
        if ((key >> 32) == 0x73186832u && !name.title) name.title = static_cast<U32>(key);
        if ((key >> 32) == 0x6226C767u && !name.sub) name.sub = static_cast<U32>(key);
    }
    if (!name.title) name.title = model;
    return name;
}

// Compute stock weapon stats from model + WEAPON::_GET_WEAPON_LINKED_ITEMS(stockPreset)
// mirroring type_A8FEB8BD581E4290 constructor (shared::func_3D03E9).
inline bool stockParts(Natives& n, const ModelMeta& meta, SlotMap& map) {
    if (!meta.stockPreset) return false;
    U64 linkedArr{};
    U64 dummyRet{};
    if (!n.tryInvoke(0x5908565E92A7BEBFULL, {meta.stockPreset, reinterpret_cast<U64>(&linkedArr)}, dummyRet))
        return false;
    Keys linked{};
    if (!linkedArr || !linked.copy(linkedArr) || linked.size == 0) return false;

    map={};
    for (U32 i = 0; i < linked.size; ++i) {
        const U32 item = linked.values[i];
        if (!item || item == meta.model) continue;
        map.put(resolveItemSlot(n, meta.model, meta.defaultSubItem, item), item);
    }
    return true;
}

inline void computeStockStats(Natives& n, ModelMeta& meta) {
    SlotMap map{};
    if (!stockParts(n,meta,map)) return;
    Stats s{};
    bool ok = addItem(n, meta.model, s);
    for (U32 i = 0; ok && i < map.count; ++i) {
        ok = addItem(n, map.entries[i].item, s);
    }
    if (!ok) return;
    for (auto& v : s) v = std::clamp(v, 0, 100);
    if (s != Stats{}) {
        meta.stockStats = s;
        meta.hasStockStats = true;
    }
}

inline const ModelMeta* resolveModelMeta(Natives& n, U32 model) {
    if (!model) return nullptr;
    for (const auto& e : modelCache) if (e.model==model && e.valid) return &e;
    ModelMeta meta{};
    meta.model = model;
    meta.firearm = n.invoke(0x114246A28FA41D68ULL, {model}) != 0;
    if (!n.ok) return nullptr;
    if (meta.firearm) {
        meta.kind = weaponClass(n, model);
        meta.name = weaponName(n, model);
        U64 subRaw{};
        if (n.tryInvoke(0x2E5B68EBD9A750A6ULL, {model}, subRaw))
            meta.defaultSubItem = static_cast<U32>(subRaw);
        meta.stockPreset = stockPresetForModel(model);
        computeStockStats(n, meta);
    }
    meta.valid = true;
    auto& slot = modelCache[modelCacheNext++ % modelCache.size()];
    slot = meta;
    return &slot;
}

inline bool matchesStockStats(const ModelMeta* meta, const Stats& barStock) {
    if (!meta || !meta->hasStockStats) return true;
    for (int i = 0; i < 4; ++i) {
        if (std::abs(meta->stockStats[i] - barStock[i]) > 1) return false;
    }
    return true;
}

struct Gun {
    HandleBytes guid{};
    U32 model{};
    Stats stats{};
    bool valid{};
    bool firearm{};
    int mag{};
    bool equipped{};
    Class kind{};
    Name name{};
};

// 8-cell (64-byte) InventoryItemData from INVENTORY_GET_INVENTORY_ITEM / _INVENTORY_GET_INVENTORY_ITEM_CHILD.
// Verified in shared::Method_33 (L520117-520146): p1..p2 = guid (+0x00), (int)p3 = model (+0x10), (int)p8 = childCount (+0x38).
struct alignas(16) InventoryItem {
    HandleBytes guid{};
    U32 model{};
    U32 pad14[7]{};
    std::int32_t quantity{}; // gamemodes::010554, extract_u64 +0x30, i64_to_i32
    U32 pad34{};
    std::int32_t childCount{};
    U32 pad3C{};
};
static_assert(sizeof(InventoryItem) == 64 &&
              offsetof(InventoryItem, model) == 0x10 &&
              offsetof(InventoryItem, quantity) == 0x30 &&
              offsetof(InventoryItem, childCount) == 0x38);

struct ChildList {
    std::array<InventoryItem, 64> items{};
    U32 count{};
    bool apiSupported{true};
};

// Recursive 2-3 level inventory tree walk mirroring Method_34 -> Method_33 (shared L520117-520182).
inline void walkInventoryChildren(const Natives& n, U32 inventory, const InventoryItem& parent,
                                  int depth, ChildList& out) {
    if (depth > 3 || out.count >= out.items.size() || parent.childCount <= 0) return;
    const int limit = std::min<int>(parent.childCount, 32);
    alignas(16) HandleBytes parentGuid = parent.guid;
    for (int i = 0; i < limit && out.count < out.items.size(); ++i) {
        InventoryItem child{};
        U64 ok{};
        if (!n.tryInvoke(0xD4C7C4BB3265B7A0ULL,
                         {inventory, reinterpret_cast<U64>(&parentGuid), static_cast<U64>(i), reinterpret_cast<U64>(&child)},
                         ok)) {
            out.apiSupported = false;
            return;
        }
        if (!ok || handleZero(child.guid)) continue;
        // Cycle guard
        bool seen = (child.guid == parent.guid);
        for (U32 j = 0; !seen && j < out.count; ++j) {
            if (out.items[j].guid == child.guid) seen = true;
        }
        if (seen) continue;
        out.items[out.count++] = child;
        if (child.childCount > 0) {
            walkInventoryChildren(n, inventory, child, depth + 1, out);
            if (!out.apiSupported) return;
        }
    }
}

// Title keys in 1.0.2.1 idb_weapon_mod. The same key is used in all
// languages. These describe the specific part, independent of weapon model.
constexpr int magazineRounds(U32 title) {
    switch (title) {
    case 0x0A640294: case 0x56F1E28C: case 0x80F57CC2: return 5;
    case 0x4576698D: return 7;
    case 0x2F343106: return 8;
    case 0x43BF0891: case 0x96FE937F: case 0xB66998BC: return 10;
    case 0x430E429F: return 12;
    case 0x1E275158: return 15;
    case 0xC1AAB681: return 17;
    case 0x289CE2CB: return 19;
    case 0x20290761: case 0xE1084067: case 0xF70F9646: return 20;
    case 0x6813E78F: return 21;
    case 0x6FEE558A: return 24;
    case 0x3F1BDCFD: return 25;
    case 0x0BDC9000: case 0x6E9FDDF5: case 0x91AD6619: return 30;
    case 0xCFDCAF23: return 33;
    case 0xE74B1F1B: return 36;
    case 0x414E8102: case 0xE4546343: case 0xF21089B2: return 40;
    case 0x1C29B99E: return 50;
    case 0xEAFE1260: return 100;
    case 0x15D77A5B: return 200;
    default: return 0;
    }
}

constexpr U32 kMagazineTag=0x79FF1C54u;
inline int partCapacity(Natives& n, U32 part) {
    const auto title=weaponName(n,part).title;
    const auto rounds=magazineRounds(title);
    log("magazine part=%08X title=%08X rounds=%d",part,title,rounds);
    return rounds;
}

// The gun object and WITH_COMPONENTS(all keys) both returned 8 on a
// modified 63701876. Follow the receiver tree used by the shop (68C32D).
// Only an installed magazine can override the number on the detail page.
inline int installedMag(Natives& n, U32 inventory, const HandleBytes& id, U32 model) {
    if (!inventory || !model || handleZero(id)) return 0;
    alignas(16) HandleBytes guid = id;
    const auto ref = reinterpret_cast<U64>(&guid);
    InventoryItem item{};
    U64 ok{}, array{}, result{};
    if (!n.tryInvoke(0x3B546F7668FF1710ULL, {inventory, ref, reinterpret_cast<U64>(&item), 0}, ok) ||
        !ok || item.guid != id || item.model != model) return 0;
    ChildList children{};
    walkInventoryChildren(n,inventory,item,0,children);
    U32 part=0;
    for (U32 i=0; i<children.count && children.apiSupported; ++i) {
        const auto& child=children.items[i];
        if (!itemHasTag(n,child.model,kMagazineTag)) continue;
        alignas(16) HandleBytes childGuid=child.guid;
        if (!n.tryInvoke(0x0AAC99DD4E228B5EULL,{inventory,reinterpret_cast<U64>(&childGuid)},ok) || !ok) continue;
        if (part && part!=child.model) return 0;
        part=child.model;
    }
    if (part) {
        const int rounds=partCapacity(n,part);
        if (rounds) return rounds;
    }
    // Read the native array immediately. Only copied keys survive further calls.
    Keys keys{};
    if (!n.tryInvoke(0x63D7BB8E3FF9C42EULL, {inventory, ref, reinterpret_cast<U64>(&array)}, ok) ||
        !ok || !field<U64>(array, 0) || !keys.copy(array) || !keys.size ||
        keys.size > field<U32>(array, 0xC)) return 0;
    n.tryInvoke(0xFE41ADD8B7FECF66ULL, {model, array}, result);
    U32 key=0;
    for (U32 i=0; i<keys.size; ++i) {
        if (!itemHasTag(n,keys.values[i],kMagazineTag)) continue;
        if (key && key!=keys.values[i]) return 0;
        key=keys.values[i];
    }
    if (!key || (part && key!=part)) return 0;
    const int rounds=partCapacity(n,key);
    if (rounds) return rounds;
    return capacity(static_cast<int>(result)) ? static_cast<int>(result) : 0;
}

// Exact mirror of shared::func_68C32D + type_EE440B7B700DC55B::Method_32:
// 1. Recursively collects all children under weaponGuid (Level 1 receiver -> Level 2 attachments).
// 2. Filters to installed children via 0x0AAC99DD4E228B5E (Method_50 / _INVENTORY_GET_ITEM_IS_NEW).
// 3. Includes defaultSubItem (_0x2E5B68EBD9A750A6) if no child has unique-frame tag 0x3AA8CD12.
// 4. Deduplicates by slot via ITEMDATABASE::_ITEMDATABASE_GET_DEFAULT_ITEM_SLOT and sums cached effects.
inline Gun inspectGun(Natives& n, U32 inventory, HandleBytes id, int point, U32 carriedModel = 0,
                      SlotMap* installed = nullptr, Stats* raw = nullptr) {
    alignas(16) HandleBytes guid = id;
    const auto ref = reinterpret_cast<U64>(&guid);
    InventoryItem item{};
    const bool found = n.invoke(0x3B546F7668FF1710ULL, {inventory, ref, reinterpret_cast<U64>(&item), 0}) != 0;
    const auto model = found && item.guid == id && item.model ? item.model : carriedModel;
    char hex[33]{};
    if (g_state.diagnostics()) formatHexBytes16(id, hex);
    Gun gun{id, model};
    const auto* meta = model ? resolveModelMeta(n, model) : nullptr;
    if (!meta || !meta->firearm) {
        log("point=%d guid=%s model=%08X firearm=0", point, hex, model);
        return gun;
    }
    gun.firearm = true;
    gun.kind = meta->kind;
    gun.name = meta->name;
    gun.mag = static_cast<int>(n.invoke(0x8110F5FB7875F2D7ULL, {inventory, ref}));

    bool ok = addItem(n, model, gun.stats);
    const auto base = gun.stats;
    int modsCount = 0;
    bool gotMods = false;

    if (ok && found && item.childCount > 0) {
        ChildList children{};
        walkInventoryChildren(n, inventory, item, 0, children);
        if (children.apiSupported) {
            bool eqApiOk = true;
            bool hasUniqueFrame = false;
            SlotMap equippedMap{};
            for (U32 i = 0; i < children.count; ++i) {
                const auto& ch = children.items[i];
                if (!ch.model || ch.model == model) continue;
                if (itemHasTag(n, ch.model, kTagUniqueFrame)) {
                    hasUniqueFrame = true;
                }
                alignas(16) HandleBytes chGuid = ch.guid;
                U64 isInstalled{};
                if (!n.tryInvoke(0x0AAC99DD4E228B5EULL, {inventory, reinterpret_cast<U64>(&chGuid)}, isInstalled)) {
                    eqApiOk = false;
                    break;
                }
                if (isInstalled != 0) {
                    equippedMap.put(resolveItemSlot(n, model, meta->defaultSubItem, ch.model), ch.model);
                }
            }
            if (eqApiOk) {
                if (!hasUniqueFrame && meta->defaultSubItem && meta->defaultSubItem != model &&
                    !equippedMap.containsItem(meta->defaultSubItem)) {
                    equippedMap.put(resolveItemSlot(n, model, meta->defaultSubItem, meta->defaultSubItem),
                                    meta->defaultSubItem);
                }
                modsCount = static_cast<int>(equippedMap.count);
                for (U32 i = 0; ok && i < equippedMap.count; ++i) {
                    const U32 key=equippedMap.entries[i].item;
                    if (itemHasTag(n,key,kMagazineTag)) {
                        const int rounds=partCapacity(n,key);
                        if (rounds) gun.mag=rounds;
                    }
                    ok = addItem(n, key, gun.stats);
                }
                if (ok && item.guid==id && item.model==model && installed) {
                    *installed=equippedMap;
                    if (raw) *raw=gun.stats;
                }
                gotMods = true;
            }
        }
    }

    if (!gotMods && ok) {
        // Fallback when childCount==0 or recursive child natives are unavailable (e.g. unit mocks).
        U64 array{};
        Keys mods{};
        gotMods = n.invoke(0x63D7BB8E3FF9C42EULL, {inventory, ref, reinterpret_cast<U64>(&array)}) && mods.copy(array);
        if (gotMods) {
            modsCount = static_cast<int>(mods.size);
            for (U32 i = 0; ok && i < mods.size; ++i)
                if (mods.values[i] && mods.values[i] != model) ok = addItem(n, mods.values[i], gun.stats);
        }
    }

    for (auto& value : gun.stats) value = std::clamp(value, 0, 100);
    gun.valid = n.ok && gotMods && ok && gun.stats != Stats{};
    const auto type = gun.kind == Class::Short ? "short" : gun.kind == Class::Long ? "long" : "other";
    log("point=%d guid=%s model=%08X class=%s mag=%d children=%d eqMods=%d base10=%d,%d,%d,%d calc10=%d,%d,%d,%d valid=%d",
        point, hex, model, type, gun.mag, item.childCount, modsCount,
        base[0], base[1], base[2], base[3], gun.stats[0], gun.stats[1], gun.stats[2], gun.stats[3], gun.valid);
    return gun;
}

} // namespace ws::weapons
