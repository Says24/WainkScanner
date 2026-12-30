#pragma once
#include "ws_weapon_db.hpp"
#include "ws_weapon_layout.hpp"

// Weapon comparisons for Scarlett 1.0.2.1. Hooks copy lightweight events,
// only the script tick invokes natives. Never store a VM array across calls.
namespace ws::weapons {

struct Clip {
    U64 panel{};
    HandleBytes guid{};
    U32 model{}, flags{};
    int capacity{};
    U32 inventory{};
};

struct Focus {
    HandleBytes guid{};
    bool equipped{};
    U64 at{};
};

struct ModelTrace {
    U32 model{};
    U64 at{};
};

// A shop header is built by shared::func_534D0B from the weapon's
// title. Match the actual panel label when the last ammo query was for
// a component instead. Only remember values, never dereference old labels.
struct ShopTitle { U64 text{}, at{}; U32 model{}; };
inline thread_local std::array<ShopTitle,8> titles{};
inline thread_local unsigned titleIndex{};
inline void observeShopTitle(U64 text,U32 model) {
    if (text && stockPresetForModel(model))
        titles[titleIndex++ % titles.size()]={text,GetTickCount64(),model};
}

inline thread_local ModelTrace trace{};

inline void observeModel(U32 model) {
    if (!model) return;
    trace.model = model;
    trace.at = GetTickCount64();
}

struct Ui {
    U64 (*label)(U32){};
    void (*notify)(U64){};
    U64 (*number)(U32, int){};
};
inline Ui ui{};
inline std::atomic<bool> showHeader{}, compareMag{}, compareCatalog{};
inline std::atomic<U64> menuType{}, panelDistance{};

struct Pending {
    std::array<U64, 4> bars{};
    std::array<float, 4> targets{};
    U64 magRow{}, magText{};
    int magValue{-1};
    Clip clip{};
    unsigned wheelChanges{};
    bool rows{};
    U64 headerPanel{};
    Focus focus{};
    ModelTrace item{};
};

inline SRWLOCK lock = SRWLOCK_INIT;
inline Pending pending{};
inline std::atomic<U64> wheel{};
inline std::atomic<U64> wheelType{}, shopPanelType{};
inline std::atomic<bool> wheelOpen{false};
inline std::atomic<bool> compareWheel{false};
inline std::atomic<bool> dirty{};
inline std::atomic<bool> configured{true};
inline std::atomic<U64> shopFocusChangedAt{0};
inline std::atomic<U32> shopSelection{};
inline std::atomic<bool> shopTabChanged{false};
inline std::atomic<bool> shopSnapshotDirty{false};
inline bool enabled{}, pressed{}, pollInput{};
inline U64 lastShop{}, lastUi{}, lastShopFirearmRowAt{};
inline thread_local bool querying{};
inline thread_local Focus lastEquipped{};
inline std::atomic<U64> liveShopPanel{};

inline bool isUiActive() {
    return configured.load(std::memory_order_relaxed) &&
           (wheelOpen.load(std::memory_order_relaxed) ||
            g_state.shopMenuOpen.load(std::memory_order_relaxed));
}

template<class F> inline void publish(F update) {
    AcquireSRWLockExclusive(&lock);
    update(pending);
    dirty.store(true, std::memory_order_release);
    ReleaseSRWLockExclusive(&lock);
}

inline void bindWheel(U64 ptr) {
    if (!isCanonicalAddr(ptr, 0x1C8)) return;
    wheelType.store(field<U64>(ptr, 0), std::memory_order_relaxed);
    wheel.store(ptr, std::memory_order_release);
    log("bind wheel=%llX type=%llX", ptr, wheelType.load(std::memory_order_relaxed));
}

inline void unbindWheel(U64 ptr) {
    if (wheel.compare_exchange_strong(ptr, 0)) {
        wheelType.store(0, std::memory_order_relaxed);
        wheelOpen.store(false, std::memory_order_relaxed);
        log("unbind wheel");
    }
}

inline void bindShopPanel(U64 ptr) {
    if (ptr) {
        const auto ti = field<U64>(ptr, 0);
        if (ti) shopPanelType.store(ti, std::memory_order_relaxed);
    } else {
        shopPanelType.store(0, std::memory_order_relaxed);
    }
    liveShopPanel.store(ptr, std::memory_order_release);
}

inline bool hasValidShopPanel() {
    const auto type = shopPanelType.load(std::memory_order_relaxed);
    const auto p = liveShopPanel.load(std::memory_order_relaxed);
    return type != 0 && p != 0 && field<U64>(p, 0) == type && field<int>(p, 0x10) == 2;
}

// Lightweight shop panel re-binder called ONLY inside shopMenuOpen when current shopStatPanelPtr is stale/compacted.
inline void observeShopPanelCount(U64 fieldAddr) {
    if ((fieldAddr & 7ULL) != 0) return;
    const auto type = shopPanelType.load(std::memory_order_relaxed);
    if (!type || fieldAddr < 0x10010ULL) return;
    int pageCount = 0;
    if (!readVal(fieldAddr, pageCount) || pageCount != 2) return;
    const U64 cand = fieldAddr - 0x10ULL;
    if (field<U64>(cand, 0) == type) {
        liveShopPanel.store(cand, std::memory_order_relaxed);
        g_state.shopStatPanelPtr.store(cand, std::memory_order_relaxed);
    }
}

// Called from shop focus/tab notifications so non-firearm items (melee, ammo, armor) clear any stale comparison header
// and tab switches trigger a fresh inventory snapshot after purchases or tuning.
inline void onShopFocusChange(bool isTabSwitch = false) {
    shopSelection.fetch_add(1, std::memory_order_relaxed);
    shopFocusChangedAt.store(GetTickCount64(), std::memory_order_relaxed);
    if (isTabSwitch) {
        shopTabChanged.store(true, std::memory_order_relaxed);
        shopSnapshotDirty.store(true, std::memory_order_relaxed);
    }
}

// gamemodes::func_2307D0 queries the exact focused GUID before refreshing the panel.
inline void observeEquipped(U64 ptr, bool equipped) {
    if (querying || !isUiActive()) return;
    HandleBytes id{};
    if (readVal(ptr, id) && !handleZero(id)) lastEquipped = {id, equipped, GetTickCount64()};
}

inline void wheelField(U64 addr) {
    U64 root = wheel.load(std::memory_order_acquire);
    if (!root) return;
    constexpr unsigned offsets[]{0xFC, 0x110, 0x114, 0x118, 0x162, 0x180, 0x182, 0xC, 0x6C, 0x88, 0x108};
    // VM compaction moves the singleton. Re-resolve via original typeInfo when needed.
    if (addr < root || addr >= root + 0x1C8) {
        const auto ti = wheelType.load(std::memory_order_relaxed);
        if (!ti || addr < 0x10200ULL) return;
        for (auto off : offsets) {
            const U64 candidate = addr - off;
            if ((candidate & 7ULL) || field<U64>(candidate, 0) != ti) continue;
            const auto list = field<U64>(candidate, 0x20);
            if (field<U32>(list, 0x10) != 8 || !isCanonicalAddr(field<U64>(candidate, 0x168), 0xA0)) continue;
            wheel.store(candidate, std::memory_order_release);
            root = candidate;
            break;
        }
    }
    // The trunk selector keeps +118 clear throughout LT/RT browsing.
    const bool shown = field<unsigned char>(root, 0x118, 0) != 0;
    const bool browsing=field<unsigned char>(root,0x162)==1 &&
        field<unsigned char>(root,0x108)==1 && field<U32>(root,0xFC,~0u)<8;
    wheelOpen.store(shown || browsing, std::memory_order_relaxed);
    for (unsigned i = 0; i < std::size(offsets); ++i) {
        if (addr - root == offsets[i]) {
            publish([&](Pending& p) { p.wheelChanges |= 1u << i; });
            break;
        }
    }
}

inline void observeRow(U64 address, const StatBarData& data) {
    const int index = indexOf(labels, data.labelHash);
    if (index < 0 && data.labelHash != GameHash::kMagSize) return;
    publish([&](Pending& p) {
        const auto now = GetTickCount64();
        if (index >= 0) {
            if (index == 0) {
                p.bars = {};
                p.magRow = p.magText = 0;
                p.item = {};
                p.clip = {};
                p.headerPanel = liveShopPanel.load(std::memory_order_relaxed);
                p.focus = now - lastEquipped.at <= 100 ? lastEquipped : Focus{};
                lastEquipped = {};
            }
            p.bars[index] = address;
            p.targets[index] = data.targetVal;
        } else {
            p.magRow = address;
            p.bars = {};
            p.headerPanel = liveShopPanel.load(std::memory_order_relaxed);
            p.focus = now - lastEquipped.at <= 100 ? lastEquipped : Focus{};
            lastEquipped = {};
        }
        if (now - trace.at <= 100) p.item = trace;
        if (index == 3 || index < 0) trace = {};
        p.rows = true;
    });
}

inline void observeMagText(U64 text, int value) {
    publish([&](Pending& p) {
        // A catalog item can replace an owned gun within a single tick,
        // including one with exactly the same formatted count.
        if (p.magText) {
            p.clip = {};
            p.item = {};
            p.magRow = 0;
        }
        p.magText = text;
        p.magValue = value;
        if (GetTickCount64() - trace.at <= 100) p.item = trace;
    });
}

// shared::func_535436 passes &this.f_8C. Ignore unrelated callers and our own inventory queries.
inline void observeClip(U64 guidPtr, int capacity, U32 inventory) {
    if (querying || !isUiActive() || guidPtr < 0x1008CULL) return;
    const U64 ctrl = guidPtr - 0x8CULL;
    const U64 panel = field<U64>(ctrl, 8);
    const U64 wPtr = wheel.load(std::memory_order_relaxed);
    const U64 spTi = shopPanelType.load(std::memory_order_relaxed);
    if (!panel || (panel != field<U64>(wPtr, 0x168) &&
                   panel != g_state.shopStatPanelPtr.load(std::memory_order_relaxed) &&
                   (!spTi || field<U64>(panel, 0) != spTi))) return;
    Clip clip{panel, field<HandleBytes>(ctrl, 0x8C), field<U32>(ctrl, 0x88),
              field<U32>(ctrl, 0x28), capacity, inventory};
    if (clip.model && !handleZero(clip.guid)) {
        if (g_state.shopMenuOpen.load(std::memory_order_relaxed) && spTi && field<U64>(panel, 0) == spTi) {
            liveShopPanel.store(panel, std::memory_order_relaxed);
            g_state.shopStatPanelPtr.store(panel, std::memory_order_relaxed);
        }
        publish([&](Pending& p) {
            p.magRow = p.magText = 0;
            p.magValue = -1;
            p.clip = clip;
        });
    }
}

struct Snapshot {
    std::array<Gun, 32> guns{};
    unsigned count{};
    HandleBytes hand{};
    HandleBytes preferred{}, handCandidate{};
    std::array<HandleBytes, 18> attached{};

    const Gun* unique(U32 model, Class kind) const {
        const Gun* result = nullptr;
        for (unsigned i = 0; i < count; ++i) {
            const auto& g = guns[i];
            if (!g.firearm || (!g.equipped && g.guid != hand) || g.kind != kind ||
                (model && g.model != model)) continue;
            if (result) return nullptr;
            result = &g;
        }
        return result;
    }

    const Gun* forClass(Class kind) const {
        if (kind == Class::Other) return nullptr;
        const Gun* selected = nullptr;
        for (unsigned i = 0; i < count; ++i) {
            const auto& g = guns[i];
            if (!g.firearm || !g.valid || g.kind != kind) continue;
            if (g.guid == hand) return &g;
            if (g.equipped && (!selected || g.guid == preferred)) selected = &g;
        }
        return selected;
    }

    const Gun* find(const HandleBytes& id) const {
        if (handleZero(id)) return nullptr;
        for (unsigned i = 0; i < count; ++i) if (guns[i].guid == id) return &guns[i];
        return nullptr;
    }
};

struct Carried {
    HandleBytes id{};
    U32 meta[4]{};
    U32 model{}, flags{};
};
static_assert(sizeof(Carried) == 40 && offsetof(Carried, model) == 0x20);

inline void readCarried(Natives& n, U64 lo, U64 hi, U32 inv, Snapshot& result) {
    const auto array = n.invoke(0xD809B4AB263B9F59ULL, {lo, hi});
    const auto count = field<U32>(array, 8);
    const auto stride = field<U32>(array, 0x10);
    log("carried count=%u stride=%u", count, stride);
    std::array<Carried, 64> entries{};
    if (!count || count > entries.size() || stride != sizeof(Carried) ||
        !readable(array + 0x28, entries.data(), count * sizeof(Carried))) return;
    for (U32 i = 0; i < count && n.ok; ++i) {
        const auto& entry = entries[i];
        alignas(16) HandleBytes guid = entry.id;
        if (handleZero(guid) || !entry.model) continue;
        const auto* meta = resolveModelMeta(n, entry.model);
        if (!meta || !meta->firearm) continue;
        const bool equipped = n.invoke(0xDF7F8024FCA558F1ULL, {inv, reinterpret_cast<U64>(&guid)}) != 0;
        if (!equipped && entry.id != result.handCandidate) continue;
        unsigned j = 0;
        while (j < result.count && result.guns[j].guid != entry.id) ++j;
        if (j >= result.guns.size()) continue;
        if (j == result.count || !result.guns[j].firearm) {
            result.guns[j] = inspectGun(n, inv, entry.id, -3, entry.model);
            if (j == result.count) ++result.count;
        }
        result.guns[j].equipped |= equipped;
        if (entry.id == result.handCandidate && result.guns[j].firearm) result.hand = entry.id;
    }
}

inline Snapshot initial{};

inline void snapshot(const vise_host_api_v1* api, const char* reason) {
    initial = {};
    Natives n{api};
    U64 hi{};
    const U64 lo = n.invoke(0x6471F11FF69D8A77ULL, {}, &hi);
    if (!(lo | hi)) return;
    const auto inv = static_cast<U32>(n.invoke(0x5C09919CEC2DCB5DULL, {lo, hi}));
    log("snapshot=%s inv=%u options wheel=%d catalog=%d header=%d mag=%d", reason, inv,
        compareWheel.load(std::memory_order_relaxed),
        compareCatalog.load(std::memory_order_relaxed), showHeader.load(std::memory_order_relaxed),
        compareMag.load(std::memory_order_relaxed));
    querying = true;
    for (int point = -2; point <= 17 && n.ok; ++point) {
        alignas(16) HandleBytes guid{};
        const auto ref = reinterpret_cast<U64>(&guid);
        if (point == -2) n.invoke(0xC498B5E24B6DE1D7ULL, {lo, hi, ref});
        else if (point == -1) n.invoke(0x4507AB24F1A1BD0EULL, {lo, hi, ref});
        else n.invoke(0xA71ADD9A96D61DDEULL, {lo, hi, ref, static_cast<U64>(point), 0});
        if (handleZero(guid)) continue;
        unsigned j = 0;
        while (j < initial.count && initial.guns[j].guid != guid) ++j;
        if (j == initial.count && j < initial.guns.size()) {
            initial.guns[j] = inspectGun(n, inv, guid, point);
            ++initial.count;
        }
        if (j >= initial.count) continue;
        auto& gun = initial.guns[j];
        if (point >= 0) initial.attached[point] = guid;
        if (point == -2) {
            initial.handCandidate = guid;
            if (gun.firearm) initial.hand = gun.guid;
        }
        if (point == -1) {
            gun.equipped = true;
            initial.preferred = gun.guid;
        }
        if (gun.firearm && point >= 0)
            gun.equipped |= n.invoke(0xDF7F8024FCA558F1ULL, {inv, ref}) != 0;
    }
    if (handleZero(initial.handCandidate)) {
        alignas(16) U32 current{};
        alignas(16) HandleBytes guid{};
        if (n.invoke(0x465FE2ABC5781BB4ULL, {lo, hi, reinterpret_cast<U64>(&current), 0, 0}) && current &&
            n.invoke(0xA71ADD9A96D61DDEULL, {lo, hi, reinterpret_cast<U64>(&guid), 0, 1}) && !handleZero(guid)) {
            const auto* gun = initial.find(guid);
            if (!gun && initial.count < initial.guns.size()) {
                auto& extra = initial.guns[initial.count++];
                extra = inspectGun(n, inv, guid, 0);
                gun = &extra;
            }
            if (gun && gun->firearm && gun->model == current) initial.hand = guid;
        }
    }
    Natives carried{api};
    readCarried(carried, lo, hi, inv, initial);
    querying = false;
}

// List<Wrapper> as used by shared::func_0433A9.
inline U64 listWrapper(U64 list, unsigned index) {
    const auto count = field<U32>(list, 0x10);
    if (count > 32 || index >= count) return 0;
    const auto array = field<U64>(list, 8);
    const auto stride = field<U32>(array, 0x10);
    if (stride != 8 && stride != 16 && stride != 24 && stride != 32) return 0;
    const unsigned offset = 0x28 + index * stride;
    const U64 wrapper = stride == 8 ? field<U64>(array, offset) : array + offset;
    return wrapper;
}

inline U64 listItem(U64 list, unsigned index) {
    return field<U64>(listWrapper(list,index), 8);
}

// The VM compacts menu, list and stat panel independently. On a stale
// registration look for exact references in the nearby UI allocation pages.
// A reference alone never authorizes a write. Revalidate live links below.
template<class F> inline U64 nearbyLink(U64 target,unsigned offset,F accept) {
    if (!isCanonicalAddr(target,8)) return 0;
    const auto page=target & ~U64(4095);
    std::array<U64,512> words{};
    for (int step=0;step<=32;++step) {
        const auto start=step%2 ? page-4096*((step+1)/2) : page+4096*(step/2);
        if (!readable(start,words.data(),sizeof(words))) continue;
        for (unsigned i=0;i<words.size();++i) if (words[i]==target) {
            const auto object=start+8*i-offset;
            if (accept(object)) return object;
        }
    }
    return 0;
}

inline U64 currentMenu(U64 shop, U64 panel) {
    const auto type=menuType.load();
    if (!shop || !panel || !type || !shopPanelType.load() ||
        field<U64>(panel,0)!=shopPanelType.load()) return 0;
    auto matches=[&](U64 menu) {
        return field<U64>(menu,0)==type && field<U64>(menu,0x108)==panel;
    };
    if (matches(shop)) return shop;
    const auto distance=panelDistance.load();
    auto menu=distance && panel>distance ? panel-distance : 0;
    if (!matches(menu)) {
        menu=nearbyLink(panel,0x108,[&](U64 candidate) {
            // The source is not required for a standalone display.
            // weaponList checks its backlink before accepting a carousel.
            return matches(candidate) && isCanonicalAddr(field<U64>(candidate,0xF8),0xF0);
        });
    }
    if (!menu || !g_state.shopMenuOpen.load() || !matches(menu) ||
        !g_state.shopMenuPtr.compare_exchange_strong(shop,menu)) return 0;
    g_state.shopListPanelPtr.store(field<U64>(menu,0xF8));
    g_state.shopStatPanelPtr.store(panel);
    log("shop rebound menu=%llX panel=%llX",menu,panel);
    return menu;
}

// shared L1092287, L1565736. A category change notifies +E4 then +E5.
// The menu and panel need not remain adjacent after compaction.
inline void observeShopMenu(U64 menu) {
    const auto type=menuType.load();
    const auto panelType=shopPanelType.load();
    if (!type || !panelType || field<U64>(menu,0)!=type) return;
    const auto panel=field<U64>(menu,0x108);
    const auto list=field<U64>(menu,0xF8);
    if (!isCanonicalAddr(list,0xF0) || field<U64>(panel,0)!=panelType ||
        !g_state.shopMenuOpen.load()) return;
    g_state.shopMenuPtr=menu;
    g_state.shopListPanelPtr=list;
    g_state.shopStatPanelPtr=panel;
    bindShopPanel(panel);
}

// Accept a live weapon carousel, never just a pair of pages or four neutral
// bars. scriptbase::6C33B551B9D9E4C0 owns seven D247... mod indicators.
// A highlighted slot belongs to the workbench, even on an unchanged preview.
inline bool weaponList(U64 shop, U64 panel) {
    if (!shop || !panel || !menuType.load() || !g_state.shopMenuOpen.load() || g_state.inStorageTab.load() ||
        g_state.shopMenuPtr.load()!=shop || field<U64>(shop,0)!=menuType.load() ||
        field<U64>(shop,0x108)!=panel || field<int>(panel,0x10)!=2 ||
        field<unsigned char>(shop,0x100)!=1) return false;
    // Method_12 hides the MODS strip on guns without customization.
    for (unsigned off=0xA0; off<=0xD0; off+=8)
        if (field<unsigned char>(field<U64>(panel,off),0x18,1)) return false;
    const auto source=field<U64>(shop,0x110);
    if (field<U64>(source,0x30)!=shop) return false;
    const auto list=field<U64>(source,0x10);
    const auto count=field<U32>(list,0x10);
    const auto array=field<U64>(list,8);
    if (!count || count>32 || field<U32>(array,0x10)!=8 || field<U32>(array,8)<count) return false;
    bool firearm=false;
    for (U32 i=0; i<count; ++i) {
        const auto tile=field<U64>(array,0x28+i*8);
        if (!tile) continue;
        if (field<U32>(tile,8)!=joaat32_ci("shop_item_tile_landscape")) return false;
        firearm=true;
    }
    return firearm;
}

// shared::837F5D creates a single exclusive preview with the workbench
// flags. Its owner holds BOTH the model and unique frame, with no owned
// weapon GUID. A real Modify screen must never qualify on flags alone.
struct Showcase {
    U64 menu{},panel{},owner{},ctrl{};
    U32 model{},frame{};
    unsigned menuOffset{0x48};
    // The menu and the panel can move into different VM pools. The weapon
    // controller itself always holds the panel at +8 (shared::534AE8).
    // Only on a fresh page event, search the panel's own allocation for
    // that exact backlink. Cache the controller across scroll positions.
    bool directCurrent(U64 shop,U64 live) const {
        if (menuOffset || !ctrl || menu!=shop || !shop || !live || panel!=live ||
            !g_state.shopMenuOpen.load() || g_state.inStorageTab.load() ||
            g_state.shopMenuPtr.load()!=shop || liveShopPanel.load()!=live ||
            g_state.shopStatPanelPtr.load()!=live || !hasValidShopPanel() ||
            field<U64>(ctrl,8)!=live || field<U32>(ctrl,0x88)!=model ||
            field<U32>(ctrl,0xB8)!=frame || !stockPresetForModel(model) ||
            field<unsigned short>(ctrl,0x30,65535)!=field<U32>(live,0xC,2) ||
            field<U32>(live,0xC,2)>1 || !field<U64>(ctrl,0x80) ||
            field<int>(ctrl,0x2C,-2)!=-1) return false;
        // 81F1EA(8) is the retail screen. 81F1EA(24) is also used
        // for exclusive frame previews, but never accept a personal GUID
        // or a normal workbench in that branch.
        const auto flags=field<U32>(ctrl,0x28)&0x49;
        if (flags!=9 && !(flags==0x49 && frame && !field<U32>(ctrl,0x9C) &&
            handleZero(field<HandleBytes>(ctrl,0x8C)))) return false;
        const auto listType=field<U64>(field<U64>(ctrl,0x70),0);
        if (!listType || field<U64>(field<U64>(ctrl,0x78),0)!=listType ||
            field<U64>(field<U64>(ctrl,0xB0),0)!=listType) return false;
        for (unsigned off=0xA0;off<=0xD0;off+=8)
            if (field<unsigned char>(field<U64>(live,off),0x18,1)) return false;
        return true;
    }
    bool bindPanel(U64 shop,U64 live) {
        if (!shop || !live || !hasValidShopPanel() || live!=liveShopPanel.load() ||
            g_state.inStorageTab.load()) return false;
        auto accept=[&](U64 c) {
            if (!c || field<U64>(c,8)!=live) return false;
            const Showcase next{shop,live,0,c,field<U32>(c,0x88),field<U32>(c,0xB8),0};
            if (!next.directCurrent(shop,live)) return false;
            *this=next;
            log("display controller=%llX model=%08X frame=%08X panel=%llX",ctrl,model,frame,panel);
            return true;
        };
        if (accept(ctrl)) return true;
        for (unsigned off=0xA0;off<=0xD0;off+=8)
            if (field<unsigned char>(field<U64>(live,off),0x18,1)) return false;
        if (nearbyLink(live,8,accept)) return true;
        // Never repeat an unsuccessful wide lookup every frame when a
        // native workbench or a transition keeps issuing row notifications.
        static U64 lastPanel{},lastMenu{},nextProbe{};
        const auto now=GetTickCount64();
        if (live==lastPanel && shop==lastMenu && now<nextProbe) return false;
        lastPanel=live; lastMenu=shop; nextProbe=now+350;
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void*>(live),&region,sizeof(region))) return false;
        // Older objects are grouped by size after compaction. Read only
        // committed blocks in the same reservation, never a guard page.
        constexpr U64 block=32768;
        const U64 center=live & ~(block-1);
        static std::array<U64,block/8> refs{}; // tick thread only
        for (U64 i=0;i<=256;++i) {
            const U64 addr=i%2 ? center-((i+1)/2)*block : center+(i/2)*block;
            MEMORY_BASIC_INFORMATION part{};
            if (!VirtualQuery(reinterpret_cast<const void*>(addr),&part,sizeof(part)) ||
                part.AllocationBase!=region.AllocationBase || part.State!=MEM_COMMIT ||
                (part.Protect & (PAGE_GUARD|PAGE_NOACCESS)) ||
                addr+block>reinterpret_cast<U64>(part.BaseAddress)+part.RegionSize ||
                !readable(addr,refs.data(),block)) continue;
            for (unsigned j=0;j<refs.size();++j)
                if (refs[j]==live && accept(addr+j*8-8)) { nextProbe=0; return true; }
        }
        if (g_state.diagnostics()) {
            log("display unresolved panel=%llX registered=%llX page=%u",live,shop,field<U32>(live,0xC));
        }
        return false;
    }
    bool current(U64 shop,U64 live) const {
        if (!menuOffset) return directCurrent(shop,live);
        if (!shop || menu!=shop || panel!=live || !model ||
            !g_state.shopMenuOpen.load() || g_state.inStorageTab.load() ||
            g_state.shopMenuPtr.load()!=shop || field<U64>(shop,0)!=menuType.load() ||
            field<U64>(shop,0x108)!=live || field<U64>(live,0)!=shopPanelType.load() ||
            field<int>(live,0x10)!=2 || field<U64>(owner,menuOffset)!=menu ||
            field<U64>(ctrl,8)!=panel || field<U32>(ctrl,0x88)!=model ||
            field<U32>(ctrl,0xB8)!=frame) return false;
        const auto flags=field<U32>(ctrl,0x28)&0x49;
        if (menuOffset==0x48) {
            if (!frame || field<U64>(owner,0xF8)!=ctrl || field<U32>(owner,0x7C)!=model ||
                field<U32>(owner,0x80)!=frame || field<U64>(owner,0x88)!=field<U64>(ctrl,0x80) ||
                !handleZero(field<HandleBytes>(ctrl,0x8C)) || flags!=0x49) return false;
        } else {
            // shared::95FC19 (display case) / 82CFF1 (owned listing).
            const bool display=menuOffset==0x40;
            if (flags!=9 || field<U64>(owner,display?0xE0:0xA8)!=ctrl ||
                !field<U64>(ctrl,0x80) || field<U64>(owner,display?0x60:0x20)!=field<U64>(ctrl,0x80) ||
                field<unsigned char>(shop,0x100)!=1 || field<unsigned char>(shop,0xD8)) return false;
        }
        for (unsigned off=0xA0; off<=0xD0; off+=8)
            if (field<unsigned char>(field<U64>(live,off),0x18)) return false;
        return true;
    }
    bool bind(U64 shop,U64 live) {
        if (current(shop,live)) return true;
        if (!menuOffset && panel==live && menu==shop && ctrl && field<U64>(ctrl,8)==live) {
            Showcase next=*this;
            next.model=field<U32>(ctrl,0x88);
            next.frame=field<U32>(ctrl,0xB8);
            if (next.directCurrent(shop,live)) { *this=next; return true; }
        }
        *this={};
        if (!shop || !live || field<U64>(shop,0x108)!=live || g_state.inStorageTab.load()) return false;
        for (unsigned off=0xA0; off<=0xD0; off+=8)
            if (field<unsigned char>(field<U64>(live,off),0x18)) return false;
        unsigned offset=0x48;
        auto accept=[&](U64 candidate) {
            if (field<U64>(candidate,offset)!=shop) return false;
            const auto controller=field<U64>(candidate,offset==0x48 ? 0xF8 : offset==0x40 ? 0xE0 : 0xA8);
            if (field<U64>(controller,8)!=live) return false;
            const Showcase next{shop,live,candidate,controller,field<U32>(controller,0x88),
                field<U32>(controller,0xB8),offset};
            if (!next.current(shop,live)) return false;
            *this=next;
            log("showcase model=%08X frame=%08X",model,frame);
            return true;
        };
        std::array<U64,7> refs{};
        const auto source=field<U64>(shop,0x110);
        if (field<U64>(source,0x30)==shop && readVal(field<U64>(source,0x38),refs))
            for (auto ref:refs) if (ref%8==0 && isCanonicalAddr(ref,0x110))
                for (unsigned skip:{0u,8u,16u}) if (accept(ref+skip)) return true;
        return nearbyLink(shop,0,[&](U64 link) {
            for (auto off:{0x48u,0x40u,0x60u}) {
                offset=off;
                if (accept(link-off)) return true;
            }
            return false;
        })!=0;
    }
};
inline Showcase showcase{};
inline bool catalogView(U64 shop,U64 panel) {
    return weaponList(shop,panel) || showcase.current(shop,panel);
}

inline bool rebindBars(U64 panel, Pending& p) {
    if (!p.rows || p.magRow || !p.bars[0] || field<int>(panel, 0xC, -1) != 0 ||
        field<int>(panel, 0x10) != 2) return false;
    const auto list = field<U64>(panel, 0x98);
    if (field<U32>(list, 0x10) != 4) return false;
    std::array<U64, 4> rows{};
    for (unsigned i = 0; i < rows.size(); ++i) {
        rows[i] = listItem(list, i);
        StatBarData b{};
        if (!p.bars[i] || !rows[i] || !readVal(rows[i], b) || b.labelHash != labels[i] ||
            !validStatBar(b) || b.targetVal != p.targets[i]) return false;
    }
    if (p.bars != rows) log("rebound bars panel=%llX first=%llX -> %llX", panel, p.bars[0], rows[0]);
    p.bars = rows;
    return true;
}

inline bool ownsRows(U64 panel, const Pending& p) {
    if (!panel) return false;
    if (p.clip.panel && panel == p.clip.panel && field<int>(panel, 0xC, -1) == 1) return true;
    const auto list = field<U64>(panel, StatPanelOffsets::kStatListPtr);
    if (p.magRow && listItem(list, 0) == p.magRow) return true;
    if (p.magText && field<int>(panel, 0xC, -1) == 1) {
        const auto row = listItem(list, 0);
        if (field<U32>(row, 8) == GameHash::kMagSize && field<U64>(row, 0x20) == p.magText) return true;
    }
    for (unsigned i = 0; i < p.bars.size(); ++i)
        if (p.bars[i] && listItem(list, i) == p.bars[i]) return true;
    return false;
}

using WriteBar = void (*)(U64, float, float, bool, bool, const vise_host_api_v1*);
struct BarSet {
    Stats live{}, stock{};
    bool hasStock{true};
};

// Validate all four rows are neutral before any write (protects vanilla bundles & workbench previews).
inline bool readNeutralBars(U64 panel, const Pending& p, BarSet& out) {
    if (!panel || p.magRow || field<int>(panel, 0xC, -1) != 0 || field<int>(panel, 0x10) != 2) return false;
    const auto list = field<U64>(panel, StatPanelOffsets::kStatListPtr);
    if (field<U32>(list, 0x10) != 4) return false;
    out = {};
    for (unsigned i = 0; i < p.bars.size(); ++i) {
        const auto addr = p.bars[i];
        StatBarData b{};
        if (!addr || listItem(list, i) != addr || !readVal(addr, b) ||
            b.labelHash != labels[i] || !validStatBar(b) || b.showBar != 1 ||
            b.compState != -1 || !(std::fabs(b.delta) < 1e-4f) ||
            b.targetVal < 0 || b.targetVal > 10 || std::fabs(b.baseVal - b.targetVal) >= 1e-4f ||
            std::fabs(b.value - b.targetVal) >= 1e-4f || !writable(addr, sizeof(b))) return false;
        out.live[i] = static_cast<int>(std::lround(b.targetVal * 10));
        if (b.showPot != 1 || !(b.potential >= 0 && b.potential <= 1)) out.hasStock = false;
        else out.stock[i] = static_cast<int>(std::lround(b.potential * 100));
    }
    return true;
}

// Keep only scalar copies. A child screen can reuse the same row without
// repopulating it. Undo a comparison only while every changed field still
// matches our write and the same panel still owns that row.
struct ShopBars {
    U64 panel{};
    std::array<U64,4> rows{};
    std::array<StatBarData,4> originals{}, applied{};
    void apply(U64 owner, const Pending& p, const Stats& live, const Stats& base, WriteBar write) {
        *this={};
        panel=owner;
        for (unsigned i=0; i<rows.size(); ++i) {
            if (live[i]==base[i] || !readVal(p.bars[i],originals[i])) continue;
            write(p.bars[i],live[i]/10.f,base[i]/10.f,true,false,nullptr);
            if (readVal(p.bars[i],applied[i])) rows[i]=p.bars[i];
        }
    }
    // The game can refresh the white potential tick or visibility flags
    // without replacing our delta. Compare the fields we own and the target.
    bool matches(unsigned i,U64 row,StatBarData& current) const {
        const auto& expected=applied[i];
        return row && readVal(row,current) && current.header==expected.header &&
            current.labelHash==labels[i] && current.targetVal==expected.targetVal &&
            current.value==expected.value && current.baseVal==expected.baseVal &&
            current.delta==expected.delta && current.compState==expected.compState;
    }
    bool intact(U64 owner) const {
        if (!panel) return true;
        if (owner!=panel) return false;
        const auto list=field<U64>(owner,0x98);
        for (unsigned i=0;i<rows.size();++i) {
            StatBarData current{};
            if (rows[i] && (listItem(list,i)!=rows[i] || !matches(i,rows[i],current))) return false;
        }
        return true;
    }
    void restore(U64 owner,bool followRows=false) {
        if (owner && owner==panel && field<U64>(owner,0)==shopPanelType.load() &&
            field<int>(owner,0xC,-1)==0 && ui.notify) {
            const auto list=field<U64>(owner,0x98);
            for (unsigned i=0; i<rows.size(); ++i) {
                StatBarData current{};
                if (!rows[i]) continue;
                const auto row=listItem(list,i);
                if ((!followRows && row!=rows[i]) || !matches(i,row,current) ||
                    !writable(row,sizeof(current))) continue;
                writeVal(row+0x1C,originals[i].baseVal);
                writeVal(row+0x0C,originals[i].delta);
                writeVal(row+0x2C,originals[i].compState);
                for (unsigned off : {0x1Cu,0x0Cu,0x2Cu}) ui.notify(row+off);
            }
        }
        *this={};
    }
};
inline ShopBars shopEdits{};

struct SlotBaseline {
    bool visited{}, fromInventory{}, emptyAtOpen{};
    HandleBytes guid{};
    Stats stats{};
    int index{};
    U64 texture{};
};

struct WheelSession {
    bool active{}, sampled{}, sawShow{};
    U64 openedAt{};
    std::array<SlotBaseline, 8> slots{};
    SlotBaseline hand{};
    void begin(const Snapshot& start) {
        *this = {};
        active = true;
        openedAt = GetTickCount64();
        const Gun* gun = start.find(start.hand);
        if (gun && gun->firearm) {
            hand.guid = gun->guid;
            hand.stats = gun->stats;
        }
    }
};
inline WheelSession session{};

inline Class slotClass(int slot) {
    if (slot == 0 || slot == 1) return Class::Short;
    if (slot == 4 || slot == 6) return Class::Long;
    return Class::Other;
}

inline U64 wheelItem(U64 root, int slot) {
    if (slot < 0 || slot >= 8) return 0;
    const auto item = listItem(field<U64>(root, 0x20), static_cast<unsigned>(slot));
    return field<int>(item, 0xC, -1) == slot ? item : 0;
}

inline int wheelIndex(U64 root, int slot) {
    return field<int>(wheelItem(root, slot), 0x70, -1);
}

inline const Gun* findAttachedByClass(Class kind, int preferredPoint, const HandleBytes& exclude) {
    if (preferredPoint >= 0 && preferredPoint < static_cast<int>(initial.attached.size())) {
        const auto* g = initial.find(initial.attached[preferredPoint]);
        if (g && g->firearm && g->kind == kind && g->valid && g->guid != exclude) return g;
    }
    for (int pt = 0; pt < static_cast<int>(initial.attached.size()); ++pt) {
        const auto* g = initial.find(initial.attached[pt]);
        if (g && g->firearm && g->kind == kind && g->valid && g->guid != exclude) return g;
    }
    return nullptr;
}

// Pin every original slot on the first visible frame.
// Explicitly detects empty trunk "+" slots (empty==1 OR scrollable slotIndex==0 OR texture==0/kEmptyTrunkIcon)
// AND binds both shortarm (0/1 -> attach 2/3) and longarm (4/6 -> attach 9/10) slots.
inline void freezeSlots(U64 root) {
    if (!session.active || session.sampled || !root || field<U64>(root, 0) != wheelType.load(std::memory_order_relaxed) ||
        field<unsigned char>(root, 0x108) != 1 || field<unsigned char>(root, 0x162) != 1) return;
    const auto list = field<U64>(root, 0x20);
    if (field<U32>(list, 0x10) != 8) return;
    auto slots = session.slots;
    HandleBytes assignedLong{};
    for (int i : {0, 1, 4, 6}) {
        const auto row = wheelItem(root, i);
        const auto empty = field<unsigned char>(row, 0x1F, 255);
        if (!row || empty > 1) return;
        auto& slot = slots[i];
        if (slot.visited) continue;
        slot.index = field<int>(row, 0x70);
        const int total = field<int>(row, 0x74, 0);
        slot.texture = field<U64>(row, 0x10);
        const bool isEmptySlot = (empty != 0) || (total > 1 && slot.index == 0) ||
                                 (slot.texture == 0) || (slot.texture == kEmptyTrunkIcon);
        if (isEmptySlot) {
            slot.visited = true;
            slot.emptyAtOpen = true;
            continue;
        }
        if (i <= 1) {
            const auto* gun = initial.find(initial.attached[2 + i]);
            if (gun && gun->firearm && gun->kind == Class::Short && gun->valid) {
                slot.guid = gun->guid;
                slot.stats = gun->stats;
                slot.visited = slot.fromInventory = true;
            }
        } else {
            const int prefPt = (i == 4) ? 9 : 10;
            const auto* gun = findAttachedByClass(Class::Long, prefPt, assignedLong);
            if (gun) {
                assignedLong = gun->guid;
                slot.guid = gun->guid;
                slot.stats = gun->stats;
                slot.visited = slot.fromInventory = true;
            }
        }
    }
    session.slots = slots;
    session.sampled = true;
}

inline const SlotBaseline* selectWheel(int slot, int index, bool scroll, const Focus& focus,
                                       U32 model, const Stats* live, U64 texture) {
    const auto kind = slotClass(slot);
    if (kind == Class::Other) return nullptr;
    auto& original = scroll ? session.slots[slot] : session.hand;
    if (scroll && original.emptyAtOpen) return nullptr; // Strict rule: empty "+" slot NEVER compares!
    const bool knownGuid = !handleZero(focus.guid);
    const auto* focused = knownGuid ? initial.find(focus.guid) : nullptr;
    if (focused && model && focused->model != model) focused = nullptr;
    const bool startPosition = (!original.index || original.index == index) &&
        (!original.texture || !texture || original.texture == texture);
    if (scroll && !original.visited && startPosition) {
        const auto* g = focused;
        if (!g && !knownGuid && model) g = initial.unique(model, kind);
        if (g && g->firearm && g->equipped && g->kind == kind && (live || g->valid)) {
            original.guid = g->guid;
            original.stats = live ? *live : g->stats;
            original.visited = true;
            original.fromInventory = !live;
            original.index = index;
        }
    }
    // A trunk can reorder holsters. The opening panel is authoritative
    // even if the script did not issue an equipped query for this slot.
    if (scroll && original.fromInventory && startPosition && !focused && model) {
        const auto* match=initial.unique(model,kind);
        if (match && match->equipped && match->valid) {
            original.guid=match->guid;
            original.stats=match->stats;
        }
    }
    const auto* gun = initial.find(original.guid);
    if (!gun || !gun->firearm) return nullptr;
    // Correct attach-point guess if the engine reports a different original equipped GUID at startPosition.
    if (scroll && original.fromInventory && startPosition && focused && focused->equipped &&
        focused->firearm && focused->kind == kind && focused->guid != gun->guid && (live || focused->valid)) {
        original.guid = focused->guid;
        original.stats = live ? *live : focused->stats;
        original.fromInventory = !live;
        return nullptr;
    }
    // A delayed equipped query may refer to another slot. A different
    // scroll position and icon are decisive in a frozen trunk list.
    const bool moved=scroll && original.index && index!=original.index &&
        original.texture && texture && original.texture!=texture;
    const bool same = !moved && ((scroll && original.index && startPosition) ||
        (knownGuid ? focus.guid == gun->guid :
        (scroll && original.index ? index == original.index : !model || model == gun->model)));
    if (same) {
        if (live && ((scroll && startPosition) || !model || model == gun->model) && (original.fromInventory || !original.visited)) {
            original.stats = *live;
            original.visited = true;
            original.fromInventory = false;
        }
        if (scroll && !original.index) original.index = index;
        return nullptr;
    }
    if (!original.visited && !gun->valid) return nullptr;
    return &original;
}

enum class Mode { None, Wheel, Catalog };
inline bool allowed(Mode mode) {
    if (!configured.load(std::memory_order_relaxed)) return false;
    switch (mode) {
    case Mode::Wheel: return compareWheel.load(std::memory_order_relaxed);
    case Mode::Catalog: return compareCatalog.load(std::memory_order_relaxed);
    default: return false;
    }
}

struct Screen {
    U64 panel{}, type{}, shop{};
    int slot{}, index{};
    U32 selection{shopSelection.load()};
    bool current() const {
        if (!panel || !type || field<U64>(panel, 0) != type || field<int>(panel, 0x10) != 2) return false;
        if (shop) return selection==shopSelection.load() && catalogView(shop,panel) &&
            shopPanelType.load(std::memory_order_relaxed)==type;
        const auto root = wheel.load(std::memory_order_relaxed);
        return root && session.active && !g_state.shopMenuOpen.load(std::memory_order_relaxed) &&
            field<U64>(root, 0) == wheelType.load(std::memory_order_relaxed) && field<U64>(root, 0x168) == panel &&
            field<unsigned char>(root, 0x108) == 1 && field<unsigned char>(root, 0x162) == 1 &&
            field<int>(root, 0xFC, -1) == slot && wheelIndex(root, slot) == index;
    }
};

inline int pickup(const vise_host_api_v1* api) {
    Natives n{api};
    U64 high{};
    const auto low = n.invoke(0x5C2CB31B3FF34ADBULL, {}, &high);
    return n.ok ? int((low | high) != 0) : -1;
}

// GC-compaction-resilient tracker for our PAN_Secondary_Header injection.
// Survives RAGE VM heap relocation of both stat_info_panel and LocalizedText via typeInfo + field invariants.
struct Header {
    bool active{};
    bool inShop{};
    Screen screen{};
    Mode mode{};
    U64 text{};
    U64 textType{};
    U32 title{}, sub{};

    bool checkOwned(U64 panel, bool rebind) {
        if (!active || !panel || !screen.type) return false;
        if (field<U64>(panel, 0) != screen.type || field<unsigned char>(panel, 0x50) != 1) return false;
        const U64 curText = field<U64>(panel, 0x58);
        if (!curText) return false;
        // Check GC compaction invariants (panel and/or LocalizedText relocated in RAGE VM heap):
        const bool sigOk = field<U32>(panel, 0x60) == sub &&
                           field<int>(panel, 0x14) == 3 &&
                           field<unsigned char>(panel, 0x18) == 1;
        if (!sigOk) return false;
        if (curText!=text && (panel==screen.panel || !textType || field<U64>(curText,0)!=textType))
            return false;
        if (rebind) {
            screen.panel = panel;
            text = curText;
        }
        return true;
    }

    bool ownedOn(U64 panel) { return checkOwned(panel, true); }
    bool owned() { return checkOwned(screen.panel, true); }
    bool matches(U64 panel, U32 t, U32 s) {
        return ownedOn(panel) && title == t && sub == s &&
               field<U32>(panel, 0x60) == s &&
               field<int>(panel, 0x14) == 3 &&
               field<unsigned char>(panel, 0x18) == 1;
    }
};
inline Header header{};

inline void clearHeader(U64 panel) {
    const U64 target = panel ? panel : header.screen.panel;
    if (target && header.ownedOn(target) && ui.notify && writable(target, 0x64)) {
        writeVal<unsigned char>(target + 0x50, 0);
        writeVal<U64>(target + 0x58, 0);
        writeVal<U32>(target + 0x60, 0);
        writeVal<unsigned char>(target + 0x18, 0);
        writeVal<int>(target + 0x14, -1);
        for (unsigned off : {0x50u, 0x58u, 0x60u, 0x18u, 0x14u}) ui.notify(target + off);
    }
    header = {};
}

// Reuse existing LocalizedText when the reference weapon hasn't changed across LT/RT scrolls
// to prevent unnecessary VM allocations, leaks, and UI flicker.
inline void setHeader(Screen screen, Mode mode, const Gun* g) {
    const auto a = screen.panel;
    if (g && !screen.current()) return;
    if (!g || !g->name.title || !showHeader.load(std::memory_order_relaxed) || !allowed(mode) || !ui.notify || !ui.label) {
        clearHeader(a);
        return;
    }
    if (header.matches(a, g->name.title, g->name.sub)) {
        header.screen = screen;
        header.mode = mode;
        return;
    }
    clearHeader(a);
    if (!screen.current() || field<int>(a, 0x14) != -1 || field<unsigned char>(a, 0x18) ||
        field<unsigned char>(a, 0x50) || field<U64>(a, 0x58) || field<U32>(a, 0x60) ||
        !writable(a, 0x64)) return;
    const auto text = ui.label(g->name.title);
    if (!text || !screen.current()) return;
    const auto textTi = field<U64>(text, 0);
    writeVal<U64>(a + 0x58, text);
    writeVal<U32>(a + 0x60, g->name.sub);
    writeVal<int>(a + 0x14, 3);
    writeVal<unsigned char>(a + 0x18, 1);
    writeVal<unsigned char>(a + 0x50, 1);
    header = {true, screen.shop != 0, screen, mode, text, textTi, g->name.title, g->name.sub};
    for (unsigned off : {0x58u, 0x60u, 0x14u, 0x18u, 0x50u}) ui.notify(a + off);
    log("header model=%08X name=%08X sub=%08X", g->model, g->name.title, g->name.sub);
}

inline const Gun* wheelComparison(U64 root, U64 panel, const Pending& p, int ground, WriteBar write) {
    if (!session.active || !root || !panel || field<U64>(root, 0) != wheelType.load(std::memory_order_relaxed) ||
        field<U64>(root, 0x168) != panel || field<unsigned char>(root, 0x108) != 1 ||
        field<unsigned char>(root, 0x162) != 1 ||
        (field<unsigned char>(panel, 0x50) != 0 && !header.ownedOn(panel)) ||
        ground != 0 || g_state.shopMenuOpen.load(std::memory_order_relaxed) ||
        !configured.load(std::memory_order_relaxed) || !compareWheel.load(std::memory_order_relaxed)) return nullptr;
    const auto slot = field<int>(root, 0xFC, -1);
    if (slot < 0 || slot >= 8) return nullptr;
    const auto item = listItem(field<U64>(root, 0x20), static_cast<unsigned>(slot));
    const auto empty = field<unsigned char>(item, 0x1F, 255);
    if (empty > 1 || field<int>(item, 0xC, -1) != slot) return nullptr;
    const int total = field<int>(item, 0x74, -1);
    const int index = field<int>(item, 0x70, -1);
    const bool scroll = total > 1;
    if (empty || total < 0 || total > 1024 || (scroll && (index < 1 || index > total))) return nullptr;
    BarSet bars{};
    Focus focus = p.focus;
    const bool clip = p.magRow && p.clip.panel == panel && !handleZero(p.clip.guid);
    if (clip) focus = {p.clip.guid, false, GetTickCount64()};
    const auto model = clip ? p.clip.model : p.item.model;
    if (!p.magRow && !readNeutralBars(panel, p, bars)) {
        if (g_state.diagnostics()) {
            log("skip wheel bars count=%u page=%d", field<U32>(field<U64>(panel, 0x98), 0x10), field<int>(panel, 0xC));
        }
        return nullptr;
    }
    const auto* base = selectWheel(slot, index, scroll, focus, model, p.magRow ? nullptr : &bars.live,
                                   field<U64>(item, 0x10));
    if (g_state.diagnostics()) {
        const auto& original = scroll ? session.slots[slot] : session.hand;
        char hex[33]{};
        formatHexBytes16(original.guid, hex);
        log("baseline slot=%d scroll=%d emptyOpen=%d initial=%s eligible=%d",
            slot, scroll, original.emptyAtOpen ? 1 : 0, hex, base != nullptr);
    }
    if (!base) return nullptr;
    if (!p.magRow && write && bars.live != base->stats) {
        for (unsigned i = 0; i < p.bars.size(); ++i)
            if (bars.live[i] != base->stats[i])
                write(p.bars[i], bars.live[i] / 10.f, base->stats[i] / 10.f, true, false, nullptr);
        log("applied wheel slot=%d scroll=%d delta10=%+d,%+d,%+d,%+d", slot, scroll,
            bars.live[0] - base->stats[0], bars.live[1] - base->stats[1],
            bars.live[2] - base->stats[2], bars.live[3] - base->stats[3]);
    }
    return initial.find(base->guid);
}

// Text and numeric banners both carry kMagSize. Only touch the exact
// LabelBanner template, never the workbench's UiInfoLabelBannerStat.
inline U64 firstBanner(U64 panel) {
    if (!panel || field<int>(panel,0xC,-1)!=1 || field<int>(panel,0x10)!=2) return 0;
    const auto wrapper=listWrapper(field<U64>(panel,0x98),0);
    if (field<U32>(wrapper,0x10)!=0x3CDA1865u) return 0;
    return field<U64>(wrapper,8);
}
inline U64 magazineRow(U64 panel) {
    const auto row=firstBanner(panel);
    return field<U32>(row,8)==GameHash::kMagSize && field<unsigned char>(row,0x30)==1 ? row : 0;
}

struct Magazine {
    Screen screen{};
    Mode mode{};
    U64 row{}, text{}, delta{};
    int original{};
};
inline Magazine magazine{};

inline void clearMag(U64 panel) {
    const auto m=magazine;
    magazine={};
    if (!m.row || !ui.notify || !panel || field<U64>(panel,0)!=m.screen.type) return;
    const auto row=firstBanner(panel);
    if (!row) return;
    const auto rank=field<U32>(row,0x40);
    if ((rank==weapon_layout::up || rank==weapon_layout::down) &&
        (row!=m.row || field<U64>(row,0x28)==m.delta)) {
        if (writeVal<U64>(row+0x28,0)) ui.notify(row+0x28);
        if (writeVal<U32>(row+0x40,0)) ui.notify(row+0x40);
    }
    // Never restore a cached VM pointer. Recreate the number only while the
    // displayed value is still ours and the game hasn't rebound the row.
    if (m.original && row==m.row && magazineRow(panel)==row && field<U64>(row,0x20)==m.text && ui.number) {
        const auto text=ui.number(GameHash::kMagFormat,m.original);
        if (text && magazineRow(panel)==row && field<U64>(row,0x20)==m.text &&
            writeVal(row+0x20,text)) ui.notify(row+0x20);
    }
}

inline void requestMag(Screen screen, Mode mode, const Pending& p, int shown, int base) {
    if (!allowed(mode) || !compareMag.load() || !capacity(shown) || !capacity(p.magValue) ||
        (p.clip.flags & 64) || !ui.number || !ui.notify || !p.magRow || !p.magText) return;
    const auto row=p.magRow;
    const auto current=[&](U64 text) {
        return !dirty.load() && screen.current() && magazineRow(screen.panel)==row &&
            field<U64>(row,0x20)==text;
    };
    if (!current(p.magText) || !writable(row,0x44) || field<U64>(row,0x28) ||
        field<U32>(row,0x1C) || field<U64>(row,0x38) || field<U32>(row,0x40)) return;
    const bool corrected=shown!=p.magValue;
    const auto text=corrected ? ui.number(GameHash::kMagFormat,shown) : p.magText;
    if (!text || !current(p.magText)) return;
    if (corrected) {
        if (!writeVal(row+0x20,text)) return;
        ui.notify(row+0x20);
        magazine={screen,mode,row,text,0,p.magValue};
    }
    if (!capacity(base) || shown==base) return;
    if (!weapon_layout::ready.load()) {
        log("R3 banner unavailable, kept number=%d",shown);
        return;
    }
    const auto delta=ui.number(GameHash::kMagFormat,std::abs(shown-base));
    if (!delta || !current(text) || !writeVal(row+0x28,delta)) return;
    if (!writeVal(row+0x40,shown>base ? weapon_layout::up : weapon_layout::down)) {
        writeVal<U64>(row+0x28,0);
        return;
    }
    magazine={screen,mode,row,text,delta,corrected ? p.magValue : 0};
    ui.notify(row+0x40);
    ui.notify(row+0x28);
    log("R3 native mode=%d shown=%d base=%d",int(mode),shown,base);
}

inline int selectedMagazine(Natives& n,const Pending& p) {
    const int installed=installedMag(n,p.clip.inventory,p.clip.guid,p.clip.model);
    return capacity(installed) ? installed : p.magValue;
}

// The wheel keeps its opening snapshot. The shop must see changes made
// after entering it, including an equip that finishes after the next focus.
struct ShopLoadout {
    Snapshot equipped{};
    U32 inventory{};
    U64 nextCheck{};
    std::array<HandleBytes,2> recent{};

    const Gun* reference(Class kind) const {
        if (kind==Class::Other) return nullptr;
        const auto* picked=equipped.find(recent[kind==Class::Short ? 0 : 1]);
        if (picked && picked->valid && picked->equipped && picked->kind==kind) return picked;
        return equipped.forClass(kind);
    }
    bool update(const vise_host_api_v1* api, U64 now, bool reset) {
        nextCheck=now+200;
        Natives n{api};
        U64 hi{};
        const auto lo=n.invoke(0x6471F11FF69D8A77ULL,{},&hi);
        const auto inv=(lo|hi) ? U32(n.invoke(0x5C09919CEC2DCB5DULL,{lo,hi})) : 0;
        Snapshot live{};
        reset |= inv!=inventory;
        if (inv) {
            alignas(16) HandleBytes hand{},preferred{};
            U64 unused{};
            n.tryInvoke(0xC498B5E24B6DE1D7ULL,{lo,hi,reinterpret_cast<U64>(&hand)},unused);
            n.tryInvoke(0x4507AB24F1A1BD0EULL,{lo,hi,reinterpret_cast<U64>(&preferred)},unused);
            const auto array=n.invoke(0xD809B4AB263B9F59ULL,{lo,hi});
            const auto count=field<U32>(array,8);
            std::array<Carried,64> entries{};
            // Copy before invoking any other native. Inventory equip flags
            // are authoritative even if the old gun is still in the hand.
            if (count && count<=entries.size() && field<U32>(array,0x10)==sizeof(Carried) &&
                readable(array+0x28,entries.data(),count*sizeof(Carried))) {
                for (U32 i=0; i<count && live.count<live.guns.size(); ++i) {
                    const auto& entry=entries[i];
                    alignas(16) HandleBytes id=entry.id;
                    if (!entry.model || handleZero(id) || live.find(id)) continue;
                    U64 active{};
                    if (!n.tryInvoke(0xDF7F8024FCA558F1ULL,{inv,reinterpret_cast<U64>(&id)},active) || !active) continue;
                    const Gun* prev=reset ? nullptr : equipped.find(id);
                    Gun gun{};
                    if (prev && prev->valid && prev->model==entry.model) gun=*prev;
                    else {
                        Natives probe{api};
                        gun=inspectGun(probe,inv,id,-3,entry.model);
                    }
                    if (!gun.firearm || gun.model!=entry.model) continue;
                    gun.equipped=true;
                    live.guns[live.count++]=gun;
                    if (id==hand) live.hand=id;
                    if (id==preferred) live.preferred=id;
                }
            }
        }
        auto nextRecent=recent;
        // A second holster can stay occupied. Keep the newly equipped
        // instance for this class, even if the old hand has not changed.
        for (auto kind : {Class::Short,Class::Long}) {
            auto& chosen=nextRecent[kind==Class::Short ? 0 : 1];
            if (reset || !live.find(chosen)) chosen={};
            if (reset) continue;
            const Gun* added=nullptr;
            for (unsigned i=0; i<live.count; ++i) {
                const auto& g=live.guns[i];
                if (g.kind!=kind || equipped.find(g.guid)) continue;
                if (added) { added=nullptr; break; }
                added=&g;
            }
            if (added) chosen=added->guid;
        }
        bool changed=reset;
        ShopLoadout next{live,inv,nextCheck,nextRecent};
        for (auto kind : {Class::Short,Class::Long}) {
            const auto* old=reference(kind);
            const auto* cur=next.reference(kind);
            if (reset || bool(old)!=bool(cur) || (old && cur && old->guid!=cur->guid)) {
                changed=true;
                log("shop equipped class=%s old=%08X current=%08X",
                    kind==Class::Short ? "short" : "long",old ? old->model : 0,cur ? cur->model : 0);
            }
        }
        *this=next;
        return changed;
    }
};
inline ShopLoadout loadout{};

struct Preview {
    U64 shop{}, panel{}, title{};
    U32 selection{};
    Pending rows{};
};
inline Preview preview{};
inline Preview deferredDisplay{};
inline U64 displayDue{};

inline const Gun* catalogGun(Natives& n, U32 model, const HandleBytes& id) {
    if (!allowed(Mode::Catalog) || !model) return nullptr;
    const auto* gun=loadout.reference(weaponClass(n,model));
    if (!gun || !gun->equipped || gun->guid==id) return nullptr;
    // The bars page has no guaranteed GUID. Avoid comparing a gun with
    // itself. On page two, distinct instances can be identified exactly.
    return gun->model==model && handleZero(id) ? nullptr : gun;
}

inline const Gun* shopBars(const vise_host_api_v1* api, Screen screen, const Pending& p, WriteBar write) {
    if (!screen.current() || !allowed(Mode::Catalog) || !write) return nullptr;
    const auto panel=screen.panel;
    if (field<unsigned char>(panel,0x50) && !header.ownedOn(panel)) return nullptr;
    BarSet bars{};
    if (!readNeutralBars(panel,p,bars) || !bars.hasStock) return nullptr;
    Natives n{api};
    const bool special=showcase.current(screen.shop,panel) && showcase.frame;
    const auto model=p.item.model;
    const auto* meta=resolveModelMeta(n,model);
    if (!meta || !meta->firearm || (!special && !matchesStockStats(meta,bars.stock))) {
        log("skip shop unidentified model=%08X potential=%d,%d,%d,%d",model,
            bars.stock[0],bars.stock[1],bars.stock[2],bars.stock[3]);
        return nullptr;
    }
    // The panel includes the actual effects of the installed parts. Keep
    // these exact values for the equipped instance when browsing onwards.
    if (const auto* own=loadout.equipped.unique(model,meta->kind); own && !special) {
        for (auto& gun : loadout.equipped.guns) if (gun.guid==own->guid) {
            gun.stats=bars.live;
            gun.valid=true;
            break;
        }
    }
    const auto* gun=special ? loadout.reference(meta->kind) : catalogGun(n,model,{});
    if (special && gun && (!gun->equipped || (gun->model==model && gun->stats==bars.live))) return nullptr;
    if (!gun) {
        log("shop no reference model=%08X class=%d equipped=%u",model,int(meta->kind),loadout.equipped.count);
        return nullptr;
    }
    if (!screen.current() || !readNeutralBars(panel,p,bars)) return nullptr;
    shopEdits.apply(panel,p,bars.live,gun->stats,write);
    log("applied shop model=%08X equipped=%08X delta10=%+d,%+d,%+d,%+d",model,gun->model,
        bars.live[0]-gun->stats[0],bars.live[1]-gun->stats[1],bars.live[2]-gun->stats[2],bars.live[3]-gun->stats[3]);
    return gun;
}

inline const Gun* shopMagazine(const vise_host_api_v1* api, Screen screen, const Pending& p) {
    if (!screen.current() || !p.magRow || magazineRow(screen.panel)!=p.magRow ||
        (p.clip.flags & 64) || !capacity(p.magValue) || !p.magText ||
        field<U64>(p.magRow,0x20)!=p.magText) return nullptr;
    if (field<unsigned char>(screen.panel,0x50) && !header.ownedOn(screen.panel)) return nullptr;
    const bool personal=p.clip.panel==screen.panel && p.clip.model && !handleZero(p.clip.guid);
    const auto model=personal ? p.clip.model : p.item.model;
    if (!model || (personal && p.clip.capacity!=p.magValue)) return nullptr;
    Natives n{api};
    const auto* gun=catalogGun(n,model,personal ? p.clip.guid : HandleBytes{});
    if (compareMag.load()) {
        const int shown=personal ? selectedMagazine(n,p) : p.magValue;
        // Correct a stale capacity even when there is no comparison.
        requestMag(screen,Mode::Catalog,p,shown,gun ? gun->mag : 0);
        log("R3 shop model=%08X shown=%d equipped=%08X base=%d",model,shown,
            gun ? gun->model : 0,gun ? gun->mag : 0);
    }
    return gun;
}

inline void drawShop(const vise_host_api_v1* api, Screen screen, Pending p, WriteBar write) {
    const auto title=field<U64>(screen.panel,StatPanelOffsets::kMakeLoc);
    if (title && !p.clip.panel) {
        for (unsigned i=0; i<titles.size(); ++i) {
            const auto& t=titles[(titleIndex-1-i)%titles.size()];
            if (t.text==title && GetTickCount64()-t.at<=250) {
                p.item={t.model,t.at};
                break;
            }
        }
    }
    if (showcase.current(screen.shop,screen.panel)) p.item={showcase.model,GetTickCount64()};
    preview={screen.shop,screen.panel,title,screen.selection,p};
    const auto* gun=p.magRow ? shopMagazine(api,screen,p) : shopBars(api,screen,p,write);
    setHeader(screen,Mode::Catalog,gun);
}

// A shop equip can complete asynchronously without a new row event. Reuse
// only the same selection, title, page and rows. Never replay a workbench.
inline void pollShop(const vise_host_api_v1* api,U64 shop,U64 now,WriteBar write) {
    if (!shop || shop!=preview.shop || now<loadout.nextCheck || !allowed(Mode::Catalog)) return;
    const auto panel=preview.panel;
    const Screen screen{panel,shopPanelType.load(),shop,0,0,preview.selection};
    if (!screen.current() || field<U64>(panel,StatPanelOffsets::kMakeLoc)!=preview.title) {
        preview={};
        return;
    }
    auto p=preview.rows;
    if (p.magRow) {
        if (magazineRow(panel)!=p.magRow || field<U64>(p.magRow,0x20)!=(magazine.row ? magazine.text : p.magText)) {
            preview={};
            return;
        }
    } else if (!rebindBars(panel,p) || p.bars!=preview.rows.bars) {
        preview={};
        return;
    }
    querying=true;
    const bool changed=loadout.update(api,now,false);
    if (changed && screen.current() && !dirty.load()) {
        shopEdits.restore(panel);
        if (magazine.row) clearMag(panel);
        if (p.magRow) p.magText=field<U64>(p.magRow,0x20);
        drawShop(api,screen,p,write);
    }
    querying=false;
}

inline void reportBars(const Pending& p) {
    if (!g_state.diagnostics()) return;
    Stats target{};
    unsigned mask = 0;
    bool vanilla = false;
    char line[384]{};
    for (unsigned i = 0; i < p.bars.size(); ++i) {
        StatBarData b{};
        if (!p.bars[i] || !readVal(p.bars[i], b) || b.labelHash != labels[i]) continue;
        if (validStatBar(b) && b.targetVal >= 0 && b.targetVal <= 10) {
            target[i] = static_cast<int>(std::lround(b.targetVal * 10));
            mask |= 1u << i;
        }
        vanilla |= b.compState != -1 || !(std::fabs(b.delta) < 1e-4f);
        const auto len = std::strlen(line);
        std::snprintf(line + len, sizeof(line) - len, " %u=%.1f/%.1f/%u/%.3f/%d/%+.1f",
                      i, b.targetVal, b.baseVal, b.showPot, b.potential, b.compState, b.delta);
    }
    if (!line[0]) return;
    unsigned matches{};
    if (mask == 15)
        for (unsigned i = 0; i < initial.count; ++i)
            if (initial.guns[i].valid && initial.guns[i].stats == target) matches |= 1u << i;
    log("bars mask=%X vanilla=%d matches=%X%s", mask, vanilla, matches, line);
}

inline void reportWheel(U64 root, unsigned changes) {
    if (!g_state.diagnostics()) return;
    const int slot = field<int>(root, 0xFC, -1);
    const auto item = slot >= 0 && slot < 8 ? listItem(field<U64>(root, 0x20), static_cast<unsigned>(slot)) : 0;
    log("wheel=%llX ev=%X LB=%d tab=%u vis=%u slot=%d show=%u slotIdx=%d/%d empty=%u eq=%u tex=%016llX",
        root, changes, pressed, field<unsigned char>(root, 0x108), field<unsigned char>(root, 0x162),
        slot, field<unsigned char>(root, 0x118), field<int>(item, 0x70, -1), field<int>(item, 0x74, -1),
        field<unsigned char>(item, 0x1F, 255), field<unsigned char>(item, 0x1D, 255), field<U64>(item, 0x10));
}

// shared::func_61216F recycles the direct object references in ItemSource.
// func_2A24BA only notifies changed values, even when the image widget was
// recreated. Re-send existing bindings after the list settles. Never retain
// tile pointers, write texture IDs, or rebuild the list (which resets focus).
inline unsigned refreshWeaponTiles(U64 shop) {
    const auto panel = field<U64>(shop, 0x108);
    if (!ui.notify || !weaponList(shop,panel) || !hasValidShopPanel() || panel != liveShopPanel.load()) return 0;
    const auto source = field<U64>(shop, 0x110);
    const auto list = field<U64>(source, 0x10);
    const auto array = field<U64>(list, 8);
    const auto count = field<U32>(list, 0x10);
    if (!count || count > 32 || field<U32>(array, 0x10) != 8 || field<U32>(array, 8) < count) return 0;
    unsigned refreshed = 0;
    for (U32 i = 0; i < count; ++i) {
        const auto tile = field<U64>(array, 0x28 + i * 8);
        if (field<U32>(tile, 8) != joaat32_ci("shop_item_tile_landscape")) continue;
        const auto texture = field<U64>(tile, 0xB0);
        const bool pair = field<U64>(tile, 0xA0) && field<U32>(tile, 0xA8);
        // An ownership badge can be ready before the image.
        if (!texture && !pair && !field<unsigned char>(tile,0x7C) &&
            !field<unsigned char>(tile,0xE4) && !field<unsigned char>(tile,0xF5)) continue;
        if (list!=field<U64>(source,0x10) || array!=field<U64>(list,8) ||
            tile!=field<U64>(array,0x28+i*8)) return 0;
        // Match 2A24BA ordering. 087083/0872E4 also bind the right
        // status icon and its alternate layer (Owned / Equipped).
        if (pair) {
            ui.notify(tile + 0xA8);
            ui.notify(tile + 0xA0);
        }
        if (texture) ui.notify(tile + 0xB0);
        for (auto off:{0x80u,0x88u,0x7Cu,0xE8u,0xF0u,0xF4u,0xE4u,0xF8u,0xF5u})
            ui.notify(tile+off);
        if (pair || texture) ++refreshed;
    }
    log("shop thumbnails refreshed=%u slots=%u", refreshed, count);
    return refreshed;
}

struct TileRefresh {
    U64 shop{}, due{};
    U32 selection{};
    unsigned attempts{};
    U64 source{},list{},array{}, nextCheck{};
    U32 version{}, mappingVersion{};
    void arm(U64 menu, U64 now) {
        shop=menu;
        selection=shopSelection.load();
        due=now+80;
        attempts=0;
    }
    void tick(U64 menu, U64 now) {
        if (!menu || g_state.inStorageTab.load() || !compareCatalog.load()) { *this={}; return; }
        if (menu==shop && selection==shopSelection.load() && now<nextCheck && (!due || now<due)) return;
        nextCheck=now+120;
        const auto panel=liveShopPanel.load();
        if (!weaponList(menu,panel) || !hasValidShopPanel()) {
            shop=menu; source=list=array=due=0;
            selection=shopSelection.load();
            return;
        }
        const auto src=field<U64>(menu,0x110);
        const auto rows=field<U64>(src,0x10);
        const auto refs=field<U64>(rows,8);
        const auto ver=field<U32>(rows,0x14);
        const auto mapping=field<U32>(field<U64>(src,0x18),0x14);
        if (shop!=menu || selection!=shopSelection.load() ||
            (source && (source!=src || list!=rows || array!=refs || version!=ver || mapping!=mappingVersion)) ||
            (!source && !due)) arm(menu,now);
        source=src; list=rows; array=refs; version=ver; mappingVersion=mapping;
        if (!due || now<due) return;
        const auto updated=refreshWeaponTiles(menu);
        ++attempts;
        // One ready card says nothing about the other recycled widgets.
        // Repeat after animation, then retry incomplete lists for a bounded time.
        due=attempts<2 || (updated<field<U32>(rows,0x10) && attempts<5)
            ? now+(attempts==1 ? 180 : 350) : 0;
    }
};
inline TileRefresh tiles{};
inline U64 nextShopCheck{};

#include "ws_weapon_parts.hpp"

// Exclusive frames use the numeric workbench-style row on their details
// page. Only the verified single-item controller can own this comparison.
struct ExclusiveMagazine {
    U64 panel{},row{};
    parts::Numbers original{},applied{};
    void clear(U64 live) {
        parts::Numbers data{};
        if (row && live==panel && ui.notify && field<U64>(panel,0)==shopPanelType.load() &&
            parts::numeric(panel,row,data) && !std::memcmp(&data,&applied,sizeof(data)))
            parts::setNumbers(row,original);
        *this={};
    }
    void update(const vise_host_api_v1* api,U64 shop,U64 live) {
        if (!showcase.frame || !showcase.current(shop,live) || field<int>(live,0xC)!=1 ||
            !allowed(Mode::Catalog) || !ui.notify) {
            clear(live);
            return;
        }
        const auto target=listItem(field<U64>(live,0x98),0);
        parts::Numbers data{};
        if (!target || !parts::numeric(live,target,data)) { clear(live); return; }
        if (row && row==target && compareMag.load() && !std::memcmp(&data,&applied,sizeof(data))) return;
        clear(live);
        if (!parts::numeric(live,target,data) || data.visible || data.delta || !capacity(data.value)) return;
        Natives n{api};
        const auto* gun=loadout.reference(weaponClass(n,showcase.model));
        if (!gun || !gun->equipped || !showcase.current(shop,live)) return;
        const Screen screen{live,shopPanelType.load(),shop};
        if (compareMag.load() && capacity(gun->mag) && gun->mag!=data.value) {
            panel=live; row=target;
            original=applied=data;
            applied.visible=1;
            applied.up=data.value>gun->mag;
            applied.down=data.value<gun->mag;
            applied.color=applied.down;
            applied.delta=std::abs(data.value-gun->mag);
            parts::setNumbers(row,applied);
        }
        if (!header.ownedOn(live)) setHeader(screen,Mode::Catalog,gun);
    }
};
inline ExclusiveMagazine exclusiveMag{};

inline void leaveShopComparison(U64 panel) {
    exclusiveMag.clear(panel);
    showcase={};
    if (header.active && header.inShop) clearHeader(panel);
    if (magazine.screen.shop) clearMag(panel);
    shopEdits.restore(panel);
    if (lastShop) shopSnapshotDirty=true;
    lastShop=0;
    preview={};
    trace={};
    lastEquipped={};
}

inline void tick(const vise_host_api_v1* api, WriteBar write = nullptr) {
    if (header.active && (!showHeader.load(std::memory_order_relaxed) || !allowed(header.mode)) && header.screen.current())
        clearHeader(header.screen.panel);
    if (magazine.row && (!enabled || !compareMag.load() || !allowed(magazine.mode) ||
        (magazine.screen.shop && magazine.screen.selection!=shopSelection.load())))
        clearMag(magazine.screen.shop ? liveShopPanel.load() : field<U64>(wheel.load(),0x168));
    if (!enabled || !configured.load(std::memory_order_relaxed)) {
        deferredDisplay={};
        parts::reset(liveShopPanel.load());
        if (lastShop) leaveShopComparison(liveShopPanel.load());
        tiles = {};
        header = {};
        magazine = {};
        preview = {};
        pressed = false;
        session = {};
        initial = {};
        wheelOpen.store(false, std::memory_order_relaxed);
        shopFocusChangedAt.store(0, std::memory_order_relaxed);
        shopTabChanged.store(false, std::memory_order_relaxed);
        shopSnapshotDirty.store(false, std::memory_order_relaxed);
        lastShop = 0;
        lastShopFirearmRowAt = 0;
        if (dirty.load(std::memory_order_relaxed)) {
            AcquireSRWLockExclusive(&lock);
            pending = {};
            dirty.store(false, std::memory_order_release);
            ReleaseSRWLockExclusive(&lock);
        }
        return;
    }
    const auto now = GetTickCount64();
    const auto root = wheel.load(std::memory_order_acquire);
    auto shop = g_state.shopMenuOpen.load(std::memory_order_relaxed)
        ? g_state.shopMenuPtr.load(std::memory_order_relaxed) : 0;
    if (shop && compareCatalog.load() && !g_state.inStorageTab.load() &&
        (dirty.load() || (now>=tiles.nextCheck && hasValidShopPanel() &&
            field<U64>(shop,0x108)!=liveShopPanel.load())) &&
        !showcase.directCurrent(shop,liveShopPanel.load())) {
        const auto live=currentMenu(shop,liveShopPanel.load());
        if (live) shop=live;
    }
    // A workbench can open before it rebuilds either page.
    if (lastShop && !compareCatalog.load()) leaveShopComparison(liveShopPanel.load());
    if (shop && lastShop && (now>=nextShopCheck || shopTabChanged.load())) {
        nextShopCheck=now+80;
        const auto live=liveShopPanel.load();
        if (!catalogView(shop,live) && !(dirty.load() && showcase.ctrl && showcase.panel==live))
            leaveShopComparison(live);
    }
    tiles.tick(shop, now);
    parts::tick(api,shop,now,write);
    if (exclusiveMag.row || (showcase.frame && now>=loadout.nextCheck)) {
        const auto live=liveShopPanel.load();
        if (showcase.current(shop,live) && field<int>(live,0xC)==1) {
            if (now>=loadout.nextCheck) {
                querying=true;
                const bool changed=loadout.update(api,now,false);
                querying=false;
                if (changed) exclusiveMag.clear(live);
            }
            exclusiveMag.update(api,shop,live);
        } else exclusiveMag.clear(live);
    }
    if (!shop) {
        deferredDisplay={};
        exclusiveMag={};
        showcase={};
        if (lastShop) titles={};
        shopEdits={};
        if (magazine.screen.shop) magazine={};
        lastShop = 0;
        preview = {};
        shopFocusChangedAt.store(0, std::memory_order_relaxed);
        shopTabChanged.store(false, std::memory_order_relaxed);
        shopSnapshotDirty.store(false, std::memory_order_relaxed);
    }
    if (header.active && ((!shop && header.inShop) || (!root && !header.inShop))) header = {};

    if ((!root || !compareWheel.load(std::memory_order_relaxed) || shop) && (pressed || session.active)) {
        if (magazine.row && !magazine.screen.shop) clearMag(field<U64>(root,0x168));
        pressed = false;
        session = {};
        wheelOpen.store(false, std::memory_order_relaxed);
    }

    // Handle shop tab switch & non-firearm focus header cleanup even when no firearm rows arrive.
    if (shop) {
        const auto curShopPanel = g_state.shopStatPanelPtr.load(std::memory_order_relaxed);
        if (shopTabChanged.exchange(false, std::memory_order_relaxed)) {
            leaveShopComparison(curShopPanel);
        } else if (header.active && header.inShop) {
            const auto fcAt = shopFocusChangedAt.load(std::memory_order_relaxed);
            if (fcAt != 0 && now >= fcAt + 75ULL && lastShopFirearmRowAt < fcAt) {
                clearHeader(curShopPanel ? curShopPanel : header.screen.panel);
                shopFocusChangedAt.store(0, std::memory_order_relaxed);
            }
        }
    }

    if (root && !shop && pollInput && compareWheel.load(std::memory_order_relaxed)) {
        Natives input{api};
        const bool down = input.invoke(0x6A8DA5B50C5DE432ULL, {0, joaat32_ci("INPUT_OPEN_WHEEL_MENU")}) != 0;
        if (!input.ok) pollInput = false;
        if (down != pressed) {
            pressed = down;
            log("LB=%d", down);
            if (down && !session.active) {
                wheelOpen.store(true, std::memory_order_relaxed);
                magazine = {};
                snapshot(api, "LB");
                session.begin(initial);
            }
        }
    }

    const auto wheelPanel = field<U64>(root, 0x168);

    // Always inspect live wheel state for close / non-firearm slot transitions (even when !dirty).
    if (root && !shop && field<U64>(root, 0) == wheelType.load(std::memory_order_relaxed)) {
        const int curSlot = field<int>(root, 0xFC, -1);
        const auto curShow = field<unsigned char>(root, 0x118, 0);
        const auto curTab = field<unsigned char>(root, 0x108, 0);
        const auto curVis = field<unsigned char>(root, 0x162, 0);
        const bool browsing=curVis==1 && curTab==1 && curSlot>=0 && curSlot<8;
        const bool open=curShow!=0 || browsing;
        if (magazine.row && !magazine.screen.shop &&
            (!magazine.screen.current() || slotClass(curSlot)==Class::Other || !open))
            clearMag(wheelPanel);
        if (open) wheelOpen.store(true, std::memory_order_relaxed);
        if (session.active && open) session.sawShow=true;
        // A tap of LB precedes the trunk panel by up to a second. Preserve
        // the opening inventory until it is visible or the open times out.
        const bool closed=!open && !pressed &&
            (!session.active || session.sawShow || now>session.openedAt+1500);
        if (closed) {
            if (header.active && !header.inShop) clearHeader(wheelPanel ? wheelPanel : header.screen.panel);
            if (session.active) log("wheel closed (slot=%d vis=%u) -> reset session", curSlot, curVis);
            session = {};
            if (magazine.row && !magazine.screen.shop) clearMag(wheelPanel);
            wheelOpen.store(false, std::memory_order_relaxed);
        } else {
            if (header.active && !header.inShop && (curVis == 0 || curTab != 1 || slotClass(curSlot) == Class::Other)) {
                clearHeader(wheelPanel ? wheelPanel : header.screen.panel);
            }
            if (!session.active && curTab == 1 && open && compareWheel.load(std::memory_order_relaxed)) {
                wheelOpen.store(true, std::memory_order_relaxed);
                snapshot(api, "wheel_open");
                session.begin(initial);
                session.sawShow = true;
            }
        }
    }

    Pending p{};
    bool retry=false;
    if (!dirty.load(std::memory_order_acquire)) {
        if (!deferredDisplay.shop || now<displayDue) {
            pollShop(api,shop,now,write);
            return;
        }
        // Some stands populate the controller a frame after the bars.
        // One retry only, without replaying a previous selection or title.
        const auto saved=deferredDisplay;
        deferredDisplay={};
        const auto live=liveShopPanel.load();
        if (shop!=saved.shop || live!=saved.panel || saved.selection!=shopSelection.load() ||
            saved.title!=field<U64>(live,StatPanelOffsets::kMakeLoc) || parts::focus.panel ||
            !allowed(Mode::Catalog) || !hasValidShopPanel() || now>displayDue+500) return;
        p=saved.rows;
        BarSet bars{};
        if (!readNeutralBars(live,p,bars) || !rebindBars(live,p) || dirty.load()) return;
        retry=true;
    } else {
        AcquireSRWLockExclusive(&lock);
        p = pending;
        pending = {};
        dirty.store(false, std::memory_order_release);
        ReleaseSRWLockExclusive(&lock);
        if (p.rows || p.magText || p.clip.panel) deferredDisplay={};
    }

    if (magazine.row && (p.rows || p.magText || p.clip.panel)) {
        // The script has already supplied the new primary value.
        magazine.original=0;
        clearMag(magazine.screen.shop ? liveShopPanel.load() : wheelPanel);
    }
    if (!shop && (p.wheelChanges || p.rows)) freezeSlots(root);

    auto shopPanel = g_state.shopStatPanelPtr.load(std::memory_order_relaxed);
    if (shop && !shopPanel) {
        const auto fresh = field<U64>(shop, 0x108);
        if (isCanonicalAddr(fresh, 0xF8)) {
            shopPanel = fresh;
            g_state.shopStatPanelPtr.store(fresh, std::memory_order_relaxed);
            bindShopPanel(fresh);
        }
    }

    const bool inWheel = !shop && wheelPanel &&
        (rebindBars(wheelPanel, p) || ownsRows(wheelPanel, p));
    if (root && (p.wheelChanges || inWheel)) reportWheel(root, p.wheelChanges);
    if (!p.rows && !p.clip.panel && !p.magText) return;

    if (!inWheel && shop) {
        const auto fromMenu = field<U64>(shop, 0x108);
        const auto spTi = shopPanelType.load(std::memory_order_relaxed);
        for (auto candidate : {fromMenu, shopPanel, p.headerPanel, liveShopPanel.load(std::memory_order_relaxed),
                               p.clip.panel, preview.panel}) {
            if (candidate && (!spTi || field<U64>(candidate, 0) == spTi) &&
                (rebindBars(candidate, p) || ownsRows(candidate, p))) {
                shopPanel = p.headerPanel = candidate;
                g_state.shopStatPanelPtr.store(candidate, std::memory_order_relaxed);
                bindShopPanel(candidate);
                break;
            }
        }
    }

    const bool inShop = shop && shopPanel &&
        (!shopPanelType.load(std::memory_order_relaxed) || field<U64>(shopPanel, 0) == shopPanelType.load(std::memory_order_relaxed)) &&
        ownsRows(shopPanel, p);
    const auto panel = inWheel ? wheelPanel : inShop ? shopPanel : 0;

    if (panel && field<int>(panel, 0xC) == 1) {
        const auto row = listItem(field<U64>(panel, 0x98), 0);
        const auto text = field<U64>(row, 0x20);
        const bool sameText = text && p.magText == text;

        if (field<U32>(row, 8) == GameHash::kMagSize && field<unsigned char>(row, 0x30) == 1 &&
            sameText && capacity(p.magValue)) {
            p.magRow = row;
            p.magText = text;
            p.rows = true;
        }
    }

    reportBars(p);

    if (inShop && !inWheel && shop) {
        const auto registered=shop;
        const bool detached=showcase.directCurrent(shop,panel);
        if (!detached) shop=currentMenu(shop,panel);
        const bool carousel=!detached && weaponList(shop,panel);
        if (carousel) {
            exclusiveMag.clear(panel);
            showcase={};
        }
        bool display=detached;
        if (!carousel && !display && allowed(Mode::Catalog)) {
            display=shop && showcase.bind(shop,panel);
            if (!display && !parts::focus.panel && (p.bars[0] || p.magRow || p.clip.panel)) {
                // In detached mode the registration is a session token only.
                // All reads and writes go through the validated live panel.
                const auto token=shop ? shop : registered;
                display=showcase.bindPanel(token,panel);
                if (display) shop=token;
            }
        }
        if (display && showcase.frame && field<int>(panel,0xC)==1) {
            querying=true;
            loadout.update(api,now,lastShop!=shop);
            querying=false;
            lastShop=shop;
            exclusiveMag.update(api,shop,panel);
            return;
        }
        if ((!carousel && !display) || ((p.clip.flags & 64) && !display)) {
            leaveShopComparison(panel);
            BarSet neutral{};
            if (!retry && !carousel && !parts::focus.panel && allowed(Mode::Catalog) &&
                readNeutralBars(panel,p,neutral)) {
                deferredDisplay={registered,panel,field<U64>(panel,StatPanelOffsets::kMakeLoc),
                    shopSelection.load(),p};
                displayDue=now+380;
            }
            if (g_state.diagnostics()) {
                log("skip non-carousel page=%d flags=%X menu=%llX source=%llX panel=%llX",
                    field<int>(panel,0xC),p.clip.flags,shop,field<U64>(shop,0x110),panel);
            }
            return;
        }
        const bool reset=shopSnapshotDirty.exchange(false) || lastShop!=shop;
        lastShop=shop;
        querying=true;
        if (allowed(Mode::Catalog)) loadout.update(api,now,reset);
        querying=false;
    }

    const int ground = inWheel ? pickup(api) : -1;
    if (inShop && p.magRow && !magazineRow(panel)) {
        leaveShopComparison(panel);
        return;
    }
    if (panel && p.rows) {
        const int slot = inWheel ? field<int>(root, 0xFC, -1) : -1;
        const Screen screen{panel, field<U64>(panel, 0), inWheel ? 0 : shop, slot, wheelIndex(root, slot)};
        querying = true;
        const bool currentMag = !p.magRow || (magazineRow(panel)==p.magRow &&
            p.magText && field<U64>(p.magRow,0x20)==p.magText && !(p.clip.flags & 64));
        if (screen.current() && ownsRows(panel, p) && currentMag) {
            const Gun* gun = nullptr;
            if (inWheel && !(p.clip.flags & 64)) {
                if (ground != 0) {
                    clearHeader(panel);
                } else {
                    gun = wheelComparison(root, panel, p, ground, write);
                    if (gun && p.magRow && compareMag.load()) {
                        Natives n{api};
                        const auto shown=p.clip.panel==panel ? selectedMagazine(n,p) : p.magValue;
                        requestMag(screen,Mode::Wheel,p,shown,gun->mag);
                    }
                    setHeader(screen, Mode::Wheel, gun);
                }
            } else if (!inWheel && inShop && shop) {
                lastShopFirearmRowAt = now;
                tiles.arm(shop, now);
                shopFocusChangedAt.store(0, std::memory_order_relaxed);
                drawShop(api,screen,p,write);
            }
        }
        querying = false;
    }

    if (g_state.diagnostics()) {
        log("panel=%llX src=%s page=%d/%d ground=%d sec=%u loc58=%llX",
            panel, inWheel ? "wheel" : inShop ? "shop" : "unknown",
            field<int>(panel, 0xC, -1), field<int>(panel, 0x10, -1), ground,
            field<unsigned char>(panel, 0x50), field<U64>(panel, 0x58));
    }
}

inline void start(bool natives, bool clipHook, bool focusHook = false) {
    enabled = pollInput = natives;
    clearCaches();
    logInit(WS_VERSION " natives=%d clipHook=%d focusHook=%d", natives, clipHook, focusHook);
}

inline void stop() {
    deferredDisplay={};
    parts::reset(liveShopPanel.load());
    exclusiveMag.clear(liveShopPanel.load());
    tiles = {}; showcase={};
    shopEdits={}; nextShopCheck=0; loadout={}; titles={};
    enabled = pressed = pollInput = false;
    configured.store(true, std::memory_order_relaxed);
    compareWheel.store(false, std::memory_order_relaxed);
    compareCatalog.store(false, std::memory_order_relaxed);
    compareMag.store(false, std::memory_order_relaxed);
    showHeader.store(false, std::memory_order_relaxed);
    wheelOpen.store(false, std::memory_order_relaxed);
    shopFocusChangedAt.store(0, std::memory_order_relaxed);
    shopTabChanged.store(false, std::memory_order_relaxed);
    shopSnapshotDirty.store(false, std::memory_order_relaxed);
    magazine = {};
    header = {};
    preview = {};
    ui = {};
    trace = {};
    session = {};
    clearCaches();
    bindShopPanel(0);
    menuType=0; panelDistance=0;
    wheelType.store(0, std::memory_order_relaxed);
    lastEquipped = {};
    lastUi = lastShop = lastShopFirearmRowAt = 0;
    initial = {};
    wheel.store(0, std::memory_order_relaxed);
    dirty.store(false, std::memory_order_relaxed);
    pending = {};
}

} // namespace ws::weapons
