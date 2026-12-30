#pragma once
#include "ws_hotel.hpp"

// Script-thread, read-only view of the same sale records used by
// ITEMDATABASE_FILLOUT_ITEM_BY_NAME (slot 7). No managed arrays escape the tick.
namespace ws::bags::prices {
using hotel::U32;
using hotel::U64;
using hotel::Native;
using hotel::Item;
using hotel::ptr;
constexpr U32 kDefault = joaat32_ci("sell_shop_default");
constexpr U32 kCash = joaat32_ci("currency_cash");
static_assert(kCash == 0x7C407083u && kDefault == 0x30AA1CF3u);
constexpr std::array<U32, 3> kCategories{0xCF6CFB06u, 0xF7F74450u, 0xAFE0B0D0u};
using Priorities = std::array<U32, 3>;
using Shops = std::array<U32, 6>;
using Costs = std::array<int, 6>;

struct Table {
    U64 rows{};
    std::uint16_t size{};
    std::uint16_t reserved[3]{};
};
struct Record {
    U32 key{}, pad[5]{};
    Table offers;
};
struct Offer {
    U32 shop{}, pad[3]{};
    Table components;
    U64 unused[2]{};
};
struct Component { U32 currency; int amount; };
static_assert(sizeof(Record) == 0x28 && offsetof(Record, offers) == 0x18);
static_assert(sizeof(Offer) == 0x30 && offsetof(Offer, components) == 0x10);
static_assert(sizeof(Component) == 8 && offsetof(Table, size) == 8);

struct Source {
    U64 shops{}, database{};
};
inline Source source{};
inline bool init(U64 base, U64 size) {
    source = {};
    using R = Rvas1021;
    if (!base || size < R::kSellTable + sizeof(U64)) return false;
    auto matches = [base](U64 offset, auto expected) {
        auto bytes = expected;
        return readable(base + offset, bytes.data(), bytes.size()) && bytes == expected;
    };
    if (!matches(R::kSellShopsWriter, R::kPrologueSellShopsWriter) ||
        !matches(R::kSellTableLoad, R::kPrologueSellTableLoad)) return false;
    source = {base + R::kSellShops, base + R::kSellTable};
    return true;
}

// Changes to the game's per-category priorities invalidate an open panel.
// The bag calculation itself evaluates all five eligible buyers, not just these three.
inline Priorities priorities() {
    Priorities out{};
    if (!source.shops || !readVal(source.shops, out)) return {};
    return out;
}

// gamemodes::010771 constant 11, shared::18F9F8 and story000 L14351-14479.
// The first unlocked tier of each contact selects its price list (33E69A, 18D615).
inline bool available(Native& n, Shops& out) {
    auto active = [&](U64 lo, U64 hi) {
        return n.invoke(0x4EF42D5028285F5FULL, {lo,hi}) != 0;
    };
    auto condition = [&](U32 key) { return n.invoke(0xD0D3FDB70A5FEE95ULL, {key}) != 0; };
    auto unlocked = [&](U32 key) { return n.invoke(0x49FBF18A3B499F38ULL, {key,0}) != 0; };
    out = {kDefault};
    if (active(0x47BE71947FD05039ULL,0x56627DEF3CCC188EULL) || !condition(0x827E616Cu))
        out[1] = unlocked(0xF1438300u) ? kDefault : 0x6F688CC0u;
    if (active(0x4E64283CD66FE103ULL,0x0DFCDD070BF46496ULL) && !condition(0x2178D57Bu))
        out[2] = 0xABD38887u;
    if (condition(0xAA156CBBu)) out[3] = 0x5715EA7Cu;
    if (active(0x460B182BEF486078ULL,0x0C3593BE8F52D6B8ULL))
        out[4] = unlocked(0x1D68E3EFu) ? 0x146822EFu : 0x79DA8F4Du;
    if (active(0x4F2B1F1F4D693D2FULL,0xEC018C09026BAD85ULL))
        out[5] = unlocked(0x6AC4901Fu) ? 0x89DC80BDu : 0x07953648u;
    return n.ok;
}

inline bool table(Table& out) {
    U64 db{};
    return source.database && readVal(source.database, db) && isCanonicalAddr(db, 0x70) &&
        readVal(db + 0x60, out) && out.size && isCanonicalAddr(out.rows, sizeof(Record) * out.size);
}
inline bool find(const Table& records, U32 key, Record& row) {
    unsigned first = 0, last = records.size;
    while (first < last) {
        const auto mid = first + (last - first) / 2;
        if (!readVal(records.rows + mid * sizeof(Record), row)) return false;
        if (row.key == key) return true;
        if (row.key < key) first = mid + 1;
        else last = mid;
    }
    return false;
}

// Compare the default rate and each distinct active shop for the whole category.
// As in gamemodes::010554 the first matching offer wins, only cash contributes.
inline bool unitPrices(U32 key, const Shops& shops, Costs& out) {
    Table records{};
    Record row{};
    if (!key || !table(records) || !find(records, key, row) || !row.offers.size ||
        row.offers.size > 128 || !isCanonicalAddr(row.offers.rows, row.offers.size * sizeof(Offer))) return false;
    std::array<bool, 6> seen{};
    out = {};
    for (unsigned i = 0; i < row.offers.size; ++i) {
        Offer offer{};
        if (!readVal(row.offers.rows + i * sizeof(Offer), offer)) return false;
        auto it = std::find(shops.begin(), shops.end(), offer.shop);
        if (!offer.shop || it == shops.end()) continue;
        const auto index = std::size_t(it - shops.begin());
        if (seen[index]) continue;
        seen[index] = true;
        const auto& parts = offer.components;
        if (parts.size > 64 || (parts.size && !isCanonicalAddr(parts.rows, parts.size * sizeof(Component)))) return false;
        for (unsigned j = 0; j < parts.size; ++j) {
            Component part{};
            if (!readVal(parts.rows + j * sizeof(Component), part)) return false;
            if (part.currency != kCash) continue;
            if (part.amount < 0 || part.amount > INT32_MAX - out[index]) return false;
            out[index] += part.amount;
        }
    }
    return std::find(seen.begin(), seen.end(), true) != seen.end();
}

struct Bag {
    std::array<Costs, kCategories.size()> totals{};
    int children{-1}, cursor{};

    bool add(std::size_t category, const Costs& prices, int quantity) {
        if (quantity <= 0 || category >= totals.size()) return false;
        auto& sums = totals[category];
        for (std::size_t i = 0; i < sums.size(); ++i) {
            if (prices[i] < 0 || prices[i] > (INT32_MAX - sums[i]) / quantity) return false;
            sums[i] += prices[i] * quantity;
        }
        return true;
    }
    int value() const {
        int total = 0;
        for (const auto& category : totals) {
            const int best = *std::max_element(category.begin(), category.end());
            if (best > INT32_MAX - total) return -1;
            total += best;
        }
        return total;
    }
};

struct Valuation {
    Priorities priority{};
    Shops shops{};
    Bag bag{};
    int index{}, total{}, positions{};
    U32 lastKey{}, lastType{};

    // Matches Method_34(guid, false). Only direct contents of each bag are loot.
    // Returns a failure reason without exposing a partial price.
    const char* advance(Native& n, U32 inv, const HandleBytes* guids, int count, U32 id) {
        int budget = 8;
        while (index < count && budget > 0) {
            alignas(16) auto guid = guids[index];
            Item full{};
            if (!n.invoke(0x3B546F7668FF1710ULL, {inv, ptr(&guid), ptr(&full), 0}) ||
                full.guid != guid || full.childCount < 0 || full.childCount > 512) return "bag";
            if (bag.children < 0) bag.children = full.childCount;
            if (bag.children != full.childCount) return "bag-changed";
            --budget;
            while (bag.cursor < bag.children && budget > 0) {
                --budget;
                Item item{};
                if (!n.invoke(0xD4C7C4BB3265B7A0ULL, {inv, ptr(&guid), U32(bag.cursor), ptr(&item)}) ||
                    !item.model || handleZero(item.guid)) return "contents";
                ++bag.cursor;
                ++positions;
                lastKey = item.model;
                alignas(16) U32 info[16]{};
                if (!n.invoke(0x4023EC4D016F5443ULL, {item.model, ptr(info), 0})) return "loot-info";
                lastType = info[1];
                const auto it = std::find(kCategories.begin(), kCategories.end(), lastType);
                if (it == kCategories.end()) continue;
                Costs costs{};
                if (!shops[0] && !available(n, shops)) return "shops";
                if (!unitPrices(info[0], shops, costs)) return "prices";
                if (!bag.add(std::size_t(it - kCategories.begin()), costs, item.quantity)) return "quantity";
            }
            if (bag.cursor < bag.children) break;
            const int amount = bag.value();
            if (amount < 0 || amount > INT32_MAX - total) return "overflow";
            total += amount;
            if (g_state.diagnostics()) {
                char msg[128]{};
                std::snprintf(msg, sizeof(msg), "[WS-BAGS] bag id=%08X index=%d stacks=%d value=%d",
                              id, index, bag.children, amount);
                hotel::log(msg);
            }
            ++index;
            bag = {};
        }
        return nullptr;
    }
};
} // namespace ws::bags::prices
