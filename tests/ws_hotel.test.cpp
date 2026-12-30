// Standalone x64 test for hotel inventory scan and garage delivery, no game needed.
// Build target: ws_hotel_test
#include "../native/ws_hotel_delivery.hpp"
#include "../native/ws_bag_panel.hpp"
#include "../native/ws_hooks_waink.hpp"
#include "../native/ws_vehicle_seats.hpp"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using namespace ws;
using namespace ws::hotel;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {

constexpr U32 kLucia = 0xD058819Fu;
constexpr U32 kJason = 0x072B3FF4u;
constexpr U64 kModelA = 0x1111222233334444ULL;
constexpr U64 kModelB = 0x5555666677778888ULL;

struct SimCar {
    U32 inv{};
    HandleBytes guid{};
    U32 itemModel{};
    U32 vehItem{};
    U64 modelHash{};
    U32 labelHash{};
    U32 record[10]{};
};

SimCar g_simCars[4]{};
int g_simCarCount = 0;

std::vector<std::pair<std::string, std::string>> g_events;
int g_submitCalls = 0;
delivery::Payload g_lastSubmitted{};
U32 g_lastSubmittedType = 0;
U32 g_lastSubmittedSize = 0;

bool g_playerAlive = true;
bool g_onFoot = true, g_mission = false, g_cutscene = false;
bool g_playerInVeh = false;
bool g_missingProperty = false;
U32 g_activeChar = kLucia;
delivery::Entity g_playerPed{0xAA01ULL, 0xBB01ULL};
delivery::Entity g_spawnedVeh{0xCC01ULL, 0xDD01ULL};
U64 g_spawnedModel = kModelB;
U32 g_spawnedDecorId = 0;
bool g_seatFree = true;
float g_vehSpeed = 0.0f;
int g_valetCalls = 0;
U32 g_interior = 6;
delivery::Entity g_driver{};

void fakeSubmitOriginal(U32 type, const void* data, U32 size) {
    if (type == delivery::kHotelRequest) {
        CHECK(size == 4 && *static_cast<const U32*>(data) == g_spawnedDecorId);
        ++g_valetCalls;
        return;
    }
    ++g_submitCalls;
    g_lastSubmittedType = type;
    g_lastSubmittedSize = size;
    g_lastSubmitted = {};
    if (data && size <= sizeof(g_lastSubmitted)) {
        std::memcpy(&g_lastSubmitted, data, size);
    }
}

void fakeDecorGetOriginal(Call* c) {
    if (c && c->args && c->result && static_cast<U32>(c->args[2]) == 0x45EEBD7Du) {
        c->result[0] = g_spawnedDecorId;
    }
}

void fakeDecorSetOriginal(Call*) {}
void fakeNoopHandler(Call*) {}
int appends{};
std::vector<U32> highlights;
U64 makeLabel(U32 hash) { return hash; }
picker::Message lastMessage{};
U64 dispatch(U64, U32, picker::Message* msg) { lastMessage = *msg; return 123; }

vise_status_t VISE_CALL fakeEmit(void*, vise_str_view_t topic, vise_str_view_t payload, uint32_t) {
    g_events.emplace_back(
        std::string(topic.data ? topic.data : "", topic.len),
        std::string(payload.data ? payload.data : "", payload.len));
    return VISE_OK;
}

void drainEvents(const vise_host_api_v1* api) {
    g_state.flushEvents(api);
}

bool hasEvent(const char* topic, const char* substr = nullptr) {
    for (const auto& [t, p] : g_events) {
        if (t == topic && (!substr || p.find(substr) != std::string::npos)) return true;
    }
    return false;
}

const SimCar* findCarByGuid(U32 inv, const HandleBytes& guid) {
    for (int i = 0; i < g_simCarCount; ++i) {
        if (g_simCars[i].inv == inv && g_simCars[i].guid == guid) return &g_simCars[i];
    }
    return nullptr;
}

vise_status_t VISE_CALL fakeNative(void*, U64 hash, vise_native_ctx_v1* c) {
    c->return_count = 1;
    auto& res = c->returns[0];
    const auto a = c->args;
    switch (hash) {
    case 0x2C6E0E183E98C78FULL:
        CHECK(c->arg_count == 1 && a[0] < 13);
        highlights.push_back(U32(a[0]));
        break;
    case 0x3D12B03B73A11760ULL:
        CHECK(a[0] && a[1] == 1 && a[3] == 1 && a[4] == UINT32_MAX);
        ++appends;
        break;
    case 0x26A8372BB81C7A4FULL: res = 0; break;
    case 0x6BB683FC651CCE47ULL: res = g_activeChar; break;
    case 0xE31904351FEC1B2AULL: res = (static_cast<U32>(a[0]) == kLucia) ? 100u : 200u; break;
    case 0xD3DDBD29249CD056ULL: {
        auto* root = reinterpret_cast<HandleBytes*>(a[1]);
        (*root)[0] = a[0] == 100 ? 40 : 41;
        res = 0; // output buffer only
        break;
    }
    case 0x60C53ABAFCC11B47ULL:
        CHECK(a[2] == 0x7802A00Fu);
        res = a[0] == 100 ? 2 : 0;
        break;
    case 0x4DA0A53541FEDA8EULL: {
        CHECK(a[0] == 100 && (*reinterpret_cast<HandleBytes*>(a[1]))[0] == 40);
        CHECK(a[2] == 0x7802A00Fu && a[3] < 2);
        if (g_missingProperty && a[3] == 0) { res = 0; break; }
        auto* out = reinterpret_cast<Item*>(a[4]);
        out->guid[0] = a[3] == 0 ? 1 : 42; // alias + additional property
        out->childCount = 1;
        res = 1;
        break;
    }
    case 0x1CBF7518D855D957ULL: {
        auto* out = reinterpret_cast<HandleBytes*>(a[2]);
        *out = {};
        if ((a[0] == 100 || a[0] == 200) && a[1] == 7) {
            (*out)[0] = static_cast<std::uint8_t>(a[0] == 100 ? 1 : 2);
            res = 1;
        } else {
            res = 0;
        }
        break;
    }
    case 0x3B546F7668FF1710ULL: {
        const auto inv = static_cast<U32>(a[0]);
        const auto guid = *reinterpret_cast<const HandleBytes*>(a[1]);
        auto* out = reinterpret_cast<Item*>(a[2]);
        *out = {};
        if ((inv == 100 && guid[0] == 1) || (inv == 200 && guid[0] == 2)) {
            out->guid = guid;
            int cnt = 0;
            for (int i = 0; i < g_simCarCount; ++i) if (g_simCars[i].inv == inv && i != 1) ++cnt;
            out->childCount = cnt;
            res = 1;
            break;
        }
        if (const auto* sc = findCarByGuid(inv, guid)) {
            out->guid = sc->guid;
            out->model = sc->itemModel;
            out->childCount = 0;
            res = 1;
        } else {
            res = 0;
        }
        break;
    }
    case 0xD4C7C4BB3265B7A0ULL: {
        const auto inv = static_cast<U32>(a[0]);
        const auto parent = (*reinterpret_cast<HandleBytes*>(a[1]))[0];
        const auto idx = static_cast<int>(a[2]);
        auto* out = reinterpret_cast<Item*>(a[3]);
        *out = {};
        int seen = 0;
        res = 0;
        for (int i = 0; i < g_simCarCount; ++i) {
            if (g_simCars[i].inv == inv && (parent == 42) == (i == 1)) {
                if (seen == idx) {
                    out->guid = g_simCars[i].guid;
                    out->model = g_simCars[i].itemModel;
                    out->childCount = 0;
                    res = 1;
                    break;
                }
                ++seen;
            }
        }
        break;
    }
    case 0x4023EC4D016F5443ULL: {
        auto* info = reinterpret_cast<U32*>(a[1]);
        std::memset(info, 0, 16 * sizeof(U32));
        res = 0;
        for (int i = 0; i < g_simCarCount; ++i) {
            if (g_simCars[i].itemModel == static_cast<U32>(a[0])) {
                info[6] = g_simCars[i].vehItem;
                res = 1;
                break;
            }
        }
        break;
    }
    case 0x745232A5EAF4CDBFULL: {
        res = 0;
        for (int i = 0; i < g_simCarCount; ++i) {
            if (g_simCars[i].vehItem == static_cast<U32>(a[0])) {
                res = g_simCars[i].modelHash;
                break;
            }
        }
        break;
    }
    case 0xD21824F5CAB09D98ULL: res = (a[0] == kModelA || a[0] == kModelB) ? 1 : 0; break;
    case 0x4FC0409EFDA5E4E0ULL: {
        const auto inv = static_cast<U32>(a[0]);
        const auto guid = *reinterpret_cast<const HandleBytes*>(a[1]);
        const auto* sc = findCarByGuid(inv, guid);
        res = sc ? reinterpret_cast<U64>(sc->record) : 0ULL;
        break;
    }
    case 0x18E48FD30685E9FAULL: res = (a[0] == kModelA) ? 0x11110001u : 0x22220002u; break;
    case 0x6471F11FF69D8A77ULL:
        res = g_playerPed.lo;
        c->returns[1] = g_playerPed.hi;
        c->return_count = 2;
        break;
    case 0xD1F0E9882BD42914ULL:
        res = ((a[0] == g_playerPed.lo && a[1] == g_playerPed.hi) ||
               (a[0] == g_spawnedVeh.lo && a[1] == g_spawnedVeh.hi)) ? 1 : 0;
        break;
    case 0xBF3072E0CFFAE89EULL: CHECK(false); break; // interaction ID, never use as a control test
    case 0x5649534553544F02ULL: res = g_mission; break;
    case 0x5729033625EDA6F2ULL: res = g_cutscene; break;
    case 0x4C80A64DFE011982ULL: res = g_onFoot; break;
    case 0x7736AFC7CCE82124ULL: res = g_playerAlive ? 0 : 1; break;
    case 0xE2DA35F466854298ULL: res = g_playerInVeh ? 1 : 0; break;
    case 0x6DEF2C9A2589560CULL:
        res = (a[0] == g_spawnedVeh.lo && a[1] == g_spawnedVeh.hi) ? g_spawnedModel : 0ULL;
        break;
    case NativeHash::kAvailableSeats:
        CHECK(c->arg_count == 3 && a[0] == g_spawnedVeh.lo && a[1] == g_spawnedVeh.hi && a[2] == 1);
        res = 2;
        break;
    case 0x889D0264BB249D8DULL:
        res = (a[0] == g_spawnedVeh.lo && a[1] == g_spawnedVeh.hi && static_cast<U32>(a[2]) == 0x45EEBD7Du)
                  ? g_spawnedDecorId
                  : 0u;
        break;
    case 0x355B131B1FAD3E4EULL:
        CHECK(static_cast<U32>(a[2]) == UINT32_MAX);
        res = g_seatFree ? 1 : 0;
        break;
    case 0x5ACC207E04945AEFULL: res = std::bit_cast<U32>(g_vehSpeed); break;
    case 0xA89B909E4BE89767ULL: res = g_interior; break;
    case 0x9C8175D8D69C4A3EULL:
        res = g_driver.lo;
        c->returns[1] = g_driver.hi;
        c->return_count = 2;
        break;
    default:
        return VISE_ERR_NOT_SUPPORTED;
    }
    return VISE_OK;
}

int trunkSlots = 1, trunkChildren = 3, failAt = -1;
namespace sale = bags::prices;
int stacks = 1, firstStack = 2;
bool failContents = false;
sale::Priorities priority{0x6F688CC0u,0xABD38887u,0x30AA1CF3u};
sale::Shops activeShops{sale::kDefault,0x6F688CC0u,0xABD38887u};
bool upperTier = false;
sale::Component basic[]{{sale::kCash, 300}};
sale::Component high[]{{sale::kCash, 10000},{42, 900000},{sale::kCash, 980}};
sale::Component low[]{{sale::kCash, 840}};
sale::Offer offersA[2]{}, offersB[2]{};
sale::Record loot[2]{};
struct FakeDatabase {
    U64 pad[12]{};
    sale::Table items{};
} fakeDb;
U64 dbAddress{};
void setupSales() {
    offersA[0].shop = offersB[0].shop = sale::kDefault;
    offersA[0].components = offersB[0].components = {ptr(basic),1};
    offersA[1].shop = activeShops[1];
    offersB[1].shop = activeShops[2];
    offersA[1].components = {ptr(high),3};
    offersB[1].components = {ptr(low),1};
    loot[0].key = 701;
    loot[1].key = 702;
    loot[0].offers = {ptr(offersA),2};
    loot[1].offers = {ptr(offersB),2};
    fakeDb.items = {ptr(loot),2};
    dbAddress = ptr(&fakeDb);
    sale::source = {ptr(&priority),ptr(&dbAddress)};
}

void testPrices() {
    CHECK(!sale::init(0,0));
    setupSales();
    sale::Costs prices{};
    CHECK(sale::unitPrices(701,activeShops,prices) && prices[0]==300 && prices[1]==10980);
    CHECK(!sale::unitPrices(703,activeShops,prices));
    sale::Bag bag{};
    CHECK(bag.add(0, {10,100,80,0}, 1));
    CHECK(bag.add(0, {10,20,50,0}, 1));
    CHECK(bag.value() == 130); // one shop for both stacks of this category
    CHECK(bag.add(1, {0,15,2,0}, 2));
    CHECK(bag.value() == 160);
    CHECK(!bag.add(2, {INT32_MAX,0,0,0}, 2));
    CHECK(!bag.add(0, {}, -1));
    offersA[1].components.rows = 0;
    CHECK(!sale::unitPrices(701,activeShops,prices));
    setupSales();
}
int iconAdds{}, iconRemoves{};
vise_status_t VISE_CALL bagNative(void* ctx, U64 hash, vise_native_ctx_v1* c) {
    const auto a = c->args;
    c->return_count = 1;
    auto& result = c->returns[0];
    if (hash == 0x4EF42D5028285F5FULL) {
        CHECK(c->arg_count == 2 && a[0] && a[1]);
        result = 1;
    } else if (hash == 0xD0D3FDB70A5FEE95ULL) {
        CHECK(c->arg_count == 1);
        result = a[0] == 0xAA156CBBu;
    } else if (hash == 0x49FBF18A3B499F38ULL) {
        CHECK(c->arg_count == 2 && !a[1]);
        result = upperTier;
    } else if (hash == 0x3D69D139C1A6C206ULL) {
        CHECK(a[0] == 0xF2EDB419u);
        ++iconAdds;
        result = 1234;
    } else if (hash == 0xBF7F4C4E327D05E8ULL) {
        result = a[0] == 1234;
    } else if (hash == 0xB8555AB50D3C3625ULL) {
        CHECK(*reinterpret_cast<U32*>(a[0]) == 1234);
        ++iconRemoves;
    } else if (hash == 0xA03313B33C26950BULL) {
        result = a[0] == g_spawnedVeh.lo && a[1] == g_spawnedVeh.hi;
    } else if (hash == 0xE4281958371DFEECULL) {
        result = 300;
    } else if (hash == 0x60C53ABAFCC11B47ULL && a[2] == bags::kTrunk) {
        const auto& guid = *reinterpret_cast<HandleBytes*>(a[1]);
        CHECK((a[0] == 300 && guid[0] == 41) || findCarByGuid(U32(a[0]), guid));
        result = trunkSlots;
    } else if (hash == 0x4DA0A53541FEDA8EULL && a[2] == bags::kTrunk) {
        CHECK(a[3] == 0);
        reinterpret_cast<Item*>(a[4])->guid[0] = 90;
        result = 1;
    } else if (hash == 0x3B546F7668FF1710ULL && (*reinterpret_cast<HandleBytes*>(a[1]))[0] == 90) {
        auto* item = reinterpret_cast<Item*>(a[2]);
        item->guid[0] = 90;
        item->childCount = trunkChildren;
        result = 1;
    } else if (hash == 0xD4C7C4BB3265B7A0ULL && (*reinterpret_cast<HandleBytes*>(a[1]))[0] == 90) {
        const int index = int(a[2]);
        auto* child = reinterpret_cast<Item*>(a[3]);
        child->guid[0] = std::uint8_t(index == 3 ? 91 : 91 + index);
        child->model = index == 1 ? 601u : 600u;
        result = index != failAt;
    } else if (hash == 0x3B546F7668FF1710ULL && (*reinterpret_cast<HandleBytes*>(a[1]))[0] >= 91) {
        auto* item = reinterpret_cast<Item*>(a[2]);
        item->guid = *reinterpret_cast<HandleBytes*>(a[1]);
        item->childCount = item->guid[0] == 91 ? stacks : 1;
        result = 1;
    } else if (hash == 0xD4C7C4BB3265B7A0ULL && (*reinterpret_cast<HandleBytes*>(a[1]))[0] >= 91) {
        const auto parent = (*reinterpret_cast<HandleBytes*>(a[1]))[0];
        auto* out = reinterpret_cast<Item*>(a[3]);
        out->guid[0] = std::uint8_t(130 + a[2]);
        out->model = parent == 91 ? 701 : 702;
        out->quantity = parent == 91 ? firstStack : 3;
        result = !failContents;
    } else if (hash == 0x4023EC4D016F5443ULL && (a[0] == 701 || a[0] == 702)) {
        auto* info = reinterpret_cast<U32*>(a[1]);
        info[0] = U32(a[0]);
        info[1] = sale::kCategories[0];
        result = 1;
    } else if (hash == 0x4023EC4D016F5443ULL && (a[0] == 600 || a[0] == 601)) {
        reinterpret_cast<U32*>(a[1])[1] = a[0] == 600 ? bags::kBag : 123u;
        result = 1;
    } else return fakeNative(ctx, hash, c);
    return VISE_OK;
}

U64 fakeLoc(U64* out, int, U32 label, U64 args) {
    const auto arg = weapons::field<U64>(args, 0x28);
    if (label == 0xFE379282u) {
        CHECK(weapons::field<U32>(arg, 8) == 1234);
        CHECK(weapons::field<U64>(args, 0x30) == 0x381448CEu);
    } else if (label == 0x181F2823u) {
        CHECK(weapons::field<U32>(arg, 8) == 1234);
    } else if (label == 0x381448CEu) {
        CHECK(weapons::field<U32>(arg, 8) == 24480);
    } else if (label == 0xC777F9C9u) {
        CHECK(weapons::field<U32>(arg, 8) == 2);
    }
    return *out = label;
}

void fakeSeatQuery(Call* c) {
    *c->result = 2;
}
void fakeNotify(U64, U64, const U32*, U32) {}

void testScannerSelection(vise_host_api_v1& api) {
    namespace ui = hooks_scooter;
    namespace hp = hooks_panel;
    namespace hw = hooks_waink;
    const auto oldPanel = ui::g_statPanelTi.exchange(505);
    const auto oldRow = ui::g_detailRowTi.exchange(506);
    ui::FakeDetailRow seats{}, capacity{};
    ui::FakeBarWrapper wrappers[2]{};
    ui::FakeObjArray6 arr{};
    ui::FakeListObj list{};
    U64 panel[32]{};
    panel[0] = 505;
    panel[0x40/8] = 0x123456;
    panel[0x98/8] = ptr(&list);
    list.arrPtr = ptr(&arr);
    list.count = 2;
    arr.len = 2;
    arr.stride = 8;
    seats.typeInfo = capacity.typeInfo = 506;
    seats.labelHash = bag_panel::kSeats;
    capacity.labelHash = bag_panel::kStorage;
    seats.valueLoc = 71;
    capacity.valueLoc = 72;
    seats.hasValue = capacity.hasValue = 1;
    wrappers[0].itemPtr = ptr(&seats);
    wrappers[1].itemPtr = ptr(&capacity);
    arr.elems[0] = ptr(&wrappers[0]);
    arr.elems[1] = ptr(&wrappers[1]);
    hp::slots[1].original = reinterpret_cast<void*>(fakeNotify);
    hw::slots[5].original = reinterpret_cast<void*>(fakeSeatQuery);
    const U32 change = GameHash::kUiNotifyScriptChangeType;
    auto notify = [&](U64 address) { hp::onNotifyFieldChangedCore(0, address, &change, 2); };
    U64 selected{};
    // The viewfinder has closed and aim points elsewhere. The live page is authoritative.
    g_state.lastFocusTick = 0;
    g_state.lastFocusVeh = {99};
    g_state.cameraAppOpen = false;
    hp::clearScanner();
    notify(ptr(panel) + 0x48);
    U64 tagged[]{0, g_spawnedVeh.lo, g_spawnedVeh.hi};
    hp::scannerHeader(tagged);
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && selected == ptr(&capacity));
    hp::clearScanner(); // enter details without a header callback
    notify(ptr(panel) + 9);
    notify(ptr(panel) + 0xE8);
    U64 args[]{g_spawnedVeh.lo,g_spawnedVeh.hi,1}, result{};
    Call call{args,&result,0};
    hw::onSeatQuery(&call);
    CHECK(result == 2);
    hp::t_lastC7Loc = seats.valueLoc;
    hp::t_lastC7Val = 2;
    notify(ptr(&seats) + 0x20);
    const auto target = bag_panel::current({}, selected);
    CHECK(target.screen == bags::Screen::Scanner && selected == ptr(&capacity));
    CHECK(!std::memcmp(target.entity.data(), &g_spawnedVeh, sizeof(g_spawnedVeh)));
    g_spawnedDecorId = 202;
    for (int i=0; i<10; ++i) bags::external(&api, target);
    CHECK(bags::forTarget(target).count == 2 && bags::forTarget(target).maximum == 24480);
    CHECK(!bags::external(&api, target)); // stable target needs no repeat read
    list.count = 1;
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && selected == ptr(&seats));
    panel[0xE8/8] = 1;
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && !selected);
    panel[0xE8/8] = 0;
    arr.elems[0] = ptr(&wrappers[1]);
    seats.valueLoc++;
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && selected==ptr(&capacity));
    hp::t_lastC7Loc=capacity.valueLoc;
    notify(ptr(&capacity)+0x20);
    list.count=0; // the wrapper list can be in flight during a details rebuild
    ui::g_detailRowTi = 507; // actual scanner row type wins over inferred picker type
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && selected==ptr(&capacity));
    CHECK(bag_panel::boundLabel(selected,target.screen)==bag_panel::kStorage);
    bag_panel::Badge badge{};
    badge.roots.type = panel[0];
    badge.panel = ptr(panel);
    badge.target = target;
    badge.text = panel[ui::kBadgeField/8] = 900;
    bag_layout::loaded = 1;
    badge.update(&api,ptr(panel),target,2);
    CHECK(panel[ui::kBadgeField/8]==900);
    badge.update(&api,ptr(panel),target,0);
    CHECK(!badge.panel && !panel[ui::kBadgeField/8]);
    panel[ui::kBadgeField/8]=777;
    badge.update(&api,ptr(panel),target,2);
    CHECK(!badge.panel && panel[ui::kBadgeField/8]==777);
    bag_layout::loaded = 0;
    list.count=1;
    panel[0x40/8]++;
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::Scanner && selected==ptr(&capacity));
    arr.elems[0] = ptr(&wrappers[0]);
    panel[0x40/8]++;
    CHECK(bag_panel::current({}, selected).screen == bags::Screen::None && !selected);
    hp::clearScanner();
    hp::slots[1].original = hw::slots[5].original = nullptr;
    hp::t_lastC7Loc = hp::t_lastNotifyAddr = 0;
    hp::t_lastC7Val = 0;
    g_state.lastFocusVeh = {};
    g_spawnedDecorId = 0;
    ui::g_statPanelTi = oldPanel;
    ui::g_detailRowTi = oldRow;
    bags::external(&api, {});
    std::puts("ws_scanner: closed camera, stale aim, live inventory, page change and stale row passed");
}

void testBagPanels(vise_host_api_v1 api) {
    namespace ui = hooks_scooter;
    hooks_panel::slots[0].original = reinterpret_cast<void*>(fakeLoc);
    hooks_panel::g_boxedIntTypeInfo = 100;
    auto pin = [](U64 v) { return v; };
    auto line = ui::bagLine(&api, {2,24480}, pin);
    CHECK(ui::badgeText(&api) == 0x181F2823u);
    CHECK(line.count == 0xC777F9C9u && line.amount == 0xFE379282u && line.icon);
    CHECK(ui::bagLine(&api, {2,24480}, pin).icon && iconAdds == 1);
    CHECK(!ui::bagLine(&api, {}, pin).icon);
    ui::releaseBagBlip(&api);
    CHECK(iconRemoves == 1 && !ui::g_bagBlip);
    hooks_panel::slots[0].original = nullptr;
    hooks_panel::g_boxedIntTypeInfo = 0;

    ui::FakeDetailRow row{};
    row.typeInfo = 123;
    row.labelHash = bag_panel::kStorage;
    row.valueLoc = 71;
    row.hasValue = 1;
    ui::FakeBarWrapper wrapper{};
    wrapper.itemPtr = ptr(&row);
    ui::FakeObjArray6 arr{};
    arr.len = 1;
    arr.stride = 8;
    arr.elems[0] = ptr(&wrapper);
    ui::FakeListObj list{};
    list.arrPtr = ptr(&arr);
    list.count = 1;
    U64 panel[32]{};
    panel[0x98/8] = ptr(&list);
    const auto oldTi = ui::g_detailRowTi.exchange(row.typeInfo);
    CHECK(bag_panel::detailRow(ptr(panel)) == ptr(&row));
    row.labelHash = 0x74B4D565u;
    CHECK(!bag_panel::detailRow(ptr(panel)));
    row.labelHash = bag_panel::kSeats;
    CHECK(bag_panel::detailRow(ptr(panel)) == ptr(&row));
    bag_panel::Binding binding{};
    binding.type = 123;
    binding.label = row.labelHash;
    binding.row = ptr(&row);
    binding.original = 55;
    binding.title = row.pad10 = 72;
    binding.value = 71;
    CHECK(binding.intact());
    bag_panel::active = binding;
    g_state.cfg.enabled = false;
    bag_panel::tick(&api, {});
    CHECK(!bag_panel::active.row && row.pad10 == 0 && row.valueLoc == 55);
    g_state.cfg.enabled = true;
    row.pad10 = 72;
    row.valueLoc = 73; // game updated value while the storage selection changed
    binding.clear();
    CHECK(row.valueLoc == 73 && row.pad10 == 0);
    ui::g_detailRowTi = oldTi;

    const auto serial = snapshot.serial;
    // Cold start: no events, no open map, two per-bag maxima 2*10980 and 3*840.
    bags::Payload p{101,1,{},98765,0};
    auto visit = [&](bags::Target target, int count, int amount) {
        for (int i=0; i<10; ++i) bags::external(&api, target);
        const auto data = bags::forTarget(target);
        CHECK(data.count == count && data.maximum == amount);
        CHECK(snapshot.serial == serial && snapshot.cars.size() == 3 && !scan.serial && !request.load());
    };
    visit({bags::Screen::Scooter, kModelA, 0, 0}, 2, 24480);
    visit({bags::Screen::Scooter, kModelB, 0, 1}, -1, -1);
    visit({bags::Screen::Storage, kModelA, 2001}, 2, 24480);
    visit({bags::Screen::Storage, kModelA, 2002}, -1, -1);
    HandleBytes entity{};
    std::memcpy(&entity, &g_spawnedVeh, sizeof(entity));
    g_spawnedDecorId = 202;
    p.id = 202;
    bags::observeEvent(bags::kOther, &p, sizeof(p));
    visit({bags::Screen::Bay, 0, 0, 0, entity}, 2, 24480);
    visit({bags::Screen::Scanner, 0, 0, 0, entity}, 2, 24480);
    stacks = 0;
    p.maximum = 777; // a stale event must never become the displayed price
    bags::observeEvent(bags::kOther, &p, sizeof(p));
    visit({bags::Screen::Scanner, 0, 0, 0, entity}, 2, 2520);
    stacks = 1;
    g_spawnedDecorId = 0;
    visit({}, -1, -1);
    visit({bags::Screen::Scanner, 0, 0, 0, entity}, 2, 24480);
    CHECK(bags::context.direct);
    bags::reset();
    std::puts("ws_bags: native icon, shop rows, scanner, bay, storage and phone passed");
}

void testBags(vise_host_api_v1 api) {
    namespace ui = hooks_scooter;
    ui::SpecRowDef rows[6]{{}, {}, {}, {}, {50,51}, {0x9278A4D0u,61,62}};
    ui::g_fakeArr.len = 6;
    ui::bindDetails(rows, 1, 2, 3);
    const auto& row6 = ui::g_details[5];
    CHECK(ui::g_fakeArr.elems[5] == ptr(&ui::g_detailWrappers[5]));
    CHECK(ui::g_detailWrappers[5].itemPtr == ptr(&row6) && ui::g_detailWrappers[5].templateId == 3);
    CHECK(row6.valueLoc == 61 && row6.hasValue && row6.secondaryLoc == 62 && row6.hasSecondary);
    rows[5].secondary = 0;
    ui::bindDetails(rows, 1, 2, 3);
    CHECK(!row6.hasSecondary && !row6.secondaryLoc && row6.hasValue);
    ui::g_fakeArr.len = 5;
    ui::bindDetails(rows, 1, 2, 3);
    CHECK(ui::g_details[4].valueLoc == 51 && !ui::g_fakeArr.elems[5] && !row6.valueLoc);
    ui::g_fakeArr = {};
    api.invoke_native = bagNative;
    testPrices();
    testScannerSelection(api);
    testBagPanels(api);
    setupSales();
    bags::Payload p{202, 1, {}, 24480, 15650};
    delivery::onEvent(bags::kOther, &p, sizeof(p));
    CHECK(g_submitCalls == 1 && g_lastSubmittedType == bags::kOther &&
        g_lastSubmittedSize == sizeof(p) && !std::memcmp(&g_lastSubmitted, &p, sizeof(p)));
    g_submitCalls = 0;
    U32 ti[8]{};
    ti[7] = 0x8000000Bu;
    U64 boxed[]{ptr(ti), 24480};
    U64 args[]{0, 1, 8, 0, 0, ptr(boxed)};
    bags::observeMap(ptr(args));
    bags::tick(&api, 0, 0, 0);
    CHECK(bags::lastMap == (kDeveloperBuild ? 24480 : -2));
    args[2] = 4;
    bags::observeMap(ptr(args));
    CHECK(bags::tooltip == (kDeveloperBuild ? -1 : -2));
    auto show = [&](U32 id, U32 rev, int count, int maxValue) {
        bags::tick(&api, id, kModelB, rev);
        const auto row = bags::forPanel(id, kModelB, rev);
        CHECK(row.count == count && row.maximum == maxValue);
    };
    show(202, 1, 2, 24480);
    CHECK(bags::forPanel(202, kModelA, 1).count < 0 && bags::forPanel(202, kModelB, 2).count < 0);
    show(404, 2, 2, 24480); // same model, no event for this ID
    trunkChildren = 4;
    show(202, 3, 2, 24480); // repeated GUID
    p.maximum = 17000;
    bags::observeEvent(bags::kPersonal, &p, sizeof(p));
    show(202, 3, 2, 24480);
    upperTier = true;
    priority[0] = sale::kDefault;
    show(202, 3, 2, 3120);
    CHECK((bags::probe.valuation.shops == sale::Shops{sale::kDefault, sale::kDefault,
        0xABD38887u, 0x5715EA7Cu, 0x146822EFu, 0x89DC80BDu}));
    upperTier = false;
    priority[0] = activeShops[1];
    show(202, 3, 2, 24480);
    trunkChildren = 0;
    show(202, 4, 0, 0); // stale positive event, empty trunk
    p.positive = 0;
    p.maximum = 0;
    bags::observeEvent(bags::kOther, &p, sizeof(p));
    show(202, 4, 0, 0);
    trunkSlots = 0;
    show(202, 5, -1, -1);
    trunkSlots = 1;
    trunkChildren = 2;
    show(202, 6, 1, 21960);
    failAt = 1;
    show(202, 7, -1, -1);
    failAt = -1;
    trunkChildren = 5;
    show(202, 8, -1, -1);
    CHECK(bags::probe.cursor == 4 && !bags::probe.done);
    show(202, 8, 3, 27000);
    show(202, 9, -1, -1);
    trunkChildren = 0;
    show(404, 10, 0, 0);
    trunkChildren = 33;
    show(202, 11, -1, -1);
    trunkChildren = 5;
    show(202, 12, -1, -1);
    bags::tick(&api, 202, kModelB, 12, GetTickCount64() + 2100);
    CHECK(bags::probe.done && bags::probe.result.count == -1);
    bags::observeEvent(bags::kOther, &p, 4);
    bags::tick(&api, 0, 0, 0);
    CHECK(!bags::probe.id);
    trunkChildren = 3;
    failContents = true;
    show(202, 13, 2, -1);
    failContents = false;
    dbAddress = 0;
    show(202, 14, 2, -1);
    setupSales();
    firstStack = 1;
    show(202, 15, 2, 13500);
    firstStack = 2;
    stacks = 8;
    show(202, 16, -1, -1);
    CHECK(!bags::probe.done);
    show(202, 16, 2, 178200);
    stacks = 0;
    trunkChildren = 1;
    show(202, 17, 1, 0);
    stacks = 1;
    trunkChildren = 3;
    show(202, 18, 2, 24480);
    ui::g_hotelFocus = {kModelB,202,18};
    ui::g_scooterPage = 0;
    bag_panel::tick(&api, {});
    CHECK(bags::forPanel(202,kModelB,18).count == 2);
    firstStack = 1;
    bags::observeEvent(bags::kOther, &p, sizeof(p));
    ui::g_scooterPage = 1;
    bag_panel::tick(&api, {});
    CHECK(bags::forPanel(202,kModelB,18).maximum == 13500);
    ui::g_scooterPage = 0;
    ui::g_hotelFocus = {};
    ui::g_panelDirty = false;
    firstStack = 2;
    bag_panel::stop(&api);
    bags::reset();
    std::puts("ws_bags: direct valuation, cold start, changed shops, missing prices and stale events passed");
}

void setupSimInventory() {
    g_simCarCount = 0;
    auto& c0 = g_simCars[g_simCarCount++];
    c0 = {100u, {10}, 1001u, 2001u, kModelA, 0x11110001u, {}};
    c0.record[4] = kLucia;
    c0.record[5] = 101u;
    c0.record[8] = 77u;
    c0.record[9] = 2048u;

    auto& c1 = g_simCars[g_simCarCount++];
    c1 = {100u, {11}, 1002u, 2002u, kModelB, 0x22220002u, {}};
    c1.record[4] = 0u;
    c1.record[5] = 202u;
    c1.record[8] = 88u;
    c1.record[9] = 0u;

    auto& c2 = g_simCars[g_simCarCount++];
    c2 = {200u, {12}, 1002u, 2002u, kModelB, 0x22220002u, {}};
    c2.record[4] = kJason;
    c2.record[5] = 303u;
    c2.record[8] = 99u;
    c2.record[9] = 65536u;

    auto& c3 = g_simCars[g_simCarCount++];
    c3 = {200u, {13}, 1002u, 2002u, kModelB, 0x22220002u, {}};
    c3.record[4] = kJason;
    c3.record[5] = 404u;
    c3.record[9] = 2048u;
}

} // namespace

void testSeats() {
    struct Slot { U64 unused, ref, anim, padding[3]; };
    static_assert(sizeof(Slot)==0x30);
    Slot slots[6]{};
    U64 refs[6][3]{}, meta[7]{};
    std::uint8_t flags[6][64]{}, anim[6][32]{}, layout[0x850]{};
    meta[5] = 6ULL<<32;
    meta[6] = ptr(slots);
    for (int i=0;i<6;++i) {
        slots[i].ref = ptr(refs[i]);
        refs[i][2] = ptr(flags[i]);
        slots[i].anim = ptr(anim[i]);
        layout[0x82C+i] = static_cast<std::uint8_t>(i);
    }
    // Six layout entries including two auxiliary positions and two excluded by animation.
    flags[2][0x31] = flags[3][0x31] = 8;
    anim[4][0x1F] = anim[5][0x1F] = 2;
    CHECK(vehicle_seats::count(ptr(meta),0)==2);
    layout[0x83D] = 6;
    CHECK(vehicle_seats::count(ptr(meta),ptr(layout))==2);
    flags[2][0x31] = flags[3][0x31] = 0;
    CHECK(vehicle_seats::count(ptr(meta),ptr(layout))==4);
    layout[0x83D] = 2;
    layout[0x82C] = 4;
    CHECK(vehicle_seats::count(ptr(meta),ptr(layout))==1);
    layout[0x83D] = 100;
    CHECK(vehicle_seats::count(ptr(meta),ptr(layout))==0);
}
void* layoutReader(bag_layout::Reader* reader) {
    auto& view=*reader->input;
    CHECK(!view.cursor && !view.capacity);
    const std::string_view doc(reinterpret_cast<const char*>(view.buffer),view.size);
    CHECK(doc.find("TXT_WS_Bag")!=doc.npos || (doc.find("SP_Delta_Value")!=doc.npos &&
        doc.find("stat_arrow_up")!=doc.npos && doc.find("stat_arrow_down")!=doc.npos));
    view.cursor=view.size;
    return reader;
}
int readChunk(bag_layout::Stream* stream, std::uint8_t* dest, int n) {
    const auto count=std::min<int>(n,4096);
    std::memcpy(dest,static_cast<const std::uint8_t*>(stream->device)+stream->base+stream->cursor,count);
    stream->base+=stream->cursor+count;
    stream->cursor=stream->size=0;
    return count;
}
void* unchangedReader(bag_layout::Reader* reader) {
    auto& view=*reader->input;
    CHECK(view.size && !std::memcmp(view.buffer,static_cast<const std::uint8_t*>(view.device)+4,view.size));
    view.cursor=view.size;
    return reader;
}
void checkLayout(const char* file,const char* output) {
    namespace layout=ws::bag_layout;
    std::ifstream in(file,std::ios::binary);
    CHECK(in.good());
    std::vector<std::uint8_t> data(std::istreambuf_iterator<char>(in),{});
    layout::Stream stream{nullptr,0,data.data(),0,4,U32(data.size()),U32(data.size())};
    layout::Reader reader{nullptr,&stream};
    layout::original=reinterpret_cast<void*>(layoutReader);
    CHECK(layout::load(&reader)==&reader && reader.input==&stream && stream.cursor==stream.size);
    layout::readBytes=readChunk;
    stream={data.data(),0,data.data(),0,4,1024,1024};
    CHECK(layout::load(&reader)==&reader && reader.input==&stream && stream.base==data.size());
    for (const auto& spec:layout::layouts) if (spec.length==data.size()) {
        const auto size=layout::expand(spec,data.data()+4,spec.length-4);
        CHECK(size>data.size());
        std::ofstream out(output,std::ios::binary);
        out.write("RBF0",4);
        out.write(reinterpret_cast<const char*>(layout::expanded.data()),size);
        CHECK(out.good());
        data.back()^=1;
        CHECK(!layout::expand(spec,data.data()+4,spec.length-4));
        layout::original=reinterpret_cast<void*>(unchangedReader);
        stream={data.data(),0,data.data(),0,4,1024,1024};
        CHECK(layout::load(&reader)==&reader && reader.input==&stream && stream.base==data.size());
        return;
    }
    CHECK(false);
}
int main(int argc,char** argv) {
    if (argc==3) { checkLayout(argv[1],argv[2]); return 0; }
    testSeats();
    vise_host_api_v1 api{};
    api.emit_event = fakeEmit;
    api.invoke_native = fakeNative;
    g_state.reset();
    static int logCount = 0;
    api.log = [](void*, vise_log_level_t, vise_str_view_t) { ++logCount; };
    g_state.hostApi.store(&api);
    hotel::log("quiet");
    CHECK(!logCount);
    g_state.debugLogEnabled = true;
    hotel::log("verbose");
    CHECK(logCount == int(kDeveloperBuild));
    const std::array<U64,2> handle{g_spawnedVeh.lo,g_spawnedVeh.hi};
    g_spawnedDecorId = 0xCC720A93;
    CHECK(hooks_scooter::hotelSeatCount(&api,{kModelB,g_spawnedDecorId,1},handle,6)==2);
    CHECK(hooks_scooter::hotelSeatCount(&api,{kModelB,404,2},handle,4)==4);
    CHECK(hooks_scooter::hotelSeatCount(&api,{kModelA,g_spawnedDecorId,3},handle,4)==4);
    g_spawnedDecorId = 0;

    delivery::slots[0].original = reinterpret_cast<void*>(fakeSubmitOriginal);
    delivery::slots[1].original = reinterpret_cast<void*>(fakeDecorGetOriginal);
    delivery::slots[2].original = reinterpret_cast<void*>(fakeDecorSetOriginal);
    for (int i=3;i<9;++i) delivery::slots[i].original = reinterpret_cast<void*>(fakeNoopHandler);
    delivery::slots[9].original = reinterpret_cast<void*>(dispatch);
    delivery::enabled = true;
    picker::available = supported = true;
    setupSimInventory();

    // A generic UI picker or a standalone label lookup must leave the mod idle.
    U64 args[6]{11,22,1,1,1,UINT32_MAX};
    Call call{args,nullptr,0};
    picker::localized(picker::kPersonal,11);
    delivery::openMenu(&call);
    delivery::blipRow(&call);
    CHECK(!request && !picker::tick(&api,makeLabel) && !appends);
    delivery::closeMenu(&call);

    // 2. Inventory scan gathers Lucia personal + remote garage car and excludes impounded car, ready=true on cold boot!
    delivery::tick(&api);
    request.store(1u);
    for (int i = 0; i < 4 && (scan.serial != 0 || request.load() != 0); ++i) {
        hotel::tick(&api);
    }
    drainEvents(&api);
    CHECK(snapshot.serial == 1u && !snapshot.incomplete);
    CHECK(snapshot.cars.size() == 3 && snapshot.properties == 2);
    testBags(api);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:car", "\"id\":101"));
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:car", "\"id\":202"));
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:car", "\"id\":404"));
    CHECK(!hasEvent("ws:hotel:car", "\"id\":303"));
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:done", "\"ready\":true"));
    g_events.clear();

    // Two vanilla rows + eleven more cars from the inventory. Different ID,
    // same model as the second native row, must resolve to the right instance.
    delivery::openMenu(&call);
    const U32 seq = picker::menu.serial;
    auto stock = [&](U32 id) {
        g_spawnedDecorId = id;
        U64 d[3]{0,0,0x45EEBD7Du}, out{};
        Call get{d,&out,0};
        delivery::getDecor(&get);
        picker::localized(picker::kPersonal,11);
        picker::localized(picker::kPersonal,22);
        delivery::blipRow(&call);
    };
    stock(101);
    stock(404);
    CHECK(request == seq);
    hotel::tick(&api);
    for (U32 i=0;i<10;++i) {
        auto extra = snapshot.cars[1];
        extra.id = 501+i;
        snapshot.cars.push_back(extra);
    }
    for (int i=0;i<4;++i) CHECK(!picker::tick(&api,makeLabel));
    CHECK(appends == 11 && picker::menu.rows.size() == 13 && picker::menu.stock == 2);
    CHECK(hooks_scooter::g_hotelFocus.id == 101);
    picker::Message focus{hooks_scooter::kMsgFocused,14,0};
    delivery::onDispatch(0,picker::kChannel,&focus);
    picker::tick(&api,makeLabel);
    CHECK(hooks_scooter::g_hotelFocus.id == 510);
    // 1.2.6 log: row 13 -> row 1 (blank viewport) -> row 2. UI indices
    // include two spacers, the HUD highlight command takes a zero-based car index.
    CHECK(highlights.size() == 1 && highlights.back() == 12);
    auto move = [&](U32 raw) {
        picker::Message event{hooks_scooter::kMsgFocused,raw,0};
        CHECK(delivery::onDispatch(0,picker::kChannel,&event)==123);
        CHECK(lastMessage.index == raw);
    };
    auto step = [&](U32 raw, U32 id) {
        move(raw);
        CHECK(!picker::tick(&api,makeLabel));
        drainEvents(&api); // plugin.cpp flushes the event queue on each script tick.
        CHECK(hooks_scooter::g_hotelFocus.id == id);
    };
    step(2,101);
    CHECK(highlights.size() == 2 && highlights.back() == 0);
    step(2,101); // echo of the HUD command
    step(3,404);
    CHECK(highlights.size() == 2);
    step(2,101);
    step(14,510);
    CHECK(highlights.back() == 12);
    const auto beforeFastScroll = highlights.size();
    move(2);
    move(3); // held down, skip a stale recenter before the script tick
    CHECK(!picker::tick(&api,makeLabel));
    CHECK(hooks_scooter::g_hotelFocus.id == 404 && highlights.size() == beforeFastScroll);
    step(14,510);
    move(15); move(16); move(0); move(1);
    CHECK(!picker::tick(&api,makeLabel) && hooks_scooter::g_hotelFocus.id == 510);
    for (int repeat=0; repeat<5; ++repeat) {
        step(2,101);
        CHECK(highlights.back()==0);
        step(14,510);
        CHECK(highlights.back()==12);
    }
    CHECK(!picker::menu.selected && !picker::awaiting && !g_submitCalls && appends == 11);
    const auto oldFocus = hooks_scooter::g_hotelFocus;
    focus.index = 4;
    delivery::onDispatch(0,picker::kChannel,&focus);
    picker::tick(&api,makeLabel);
    drainEvents(&api);
    CHECK(hasEvent("ws:hotel:focus","\"id\":202"));
    CHECK(hooks_scooter::g_hotelFocus.id == 202);
    const auto focused = hooks_scooter::g_hotelFocus;
    auto reply = [](hooks_scooter::HotelFocus f) {
        char json[128]{};
        std::snprintf(json,sizeof(json),R"({"id":%u,"modelHex":"%016llX","revision":%u})",
                      f.id,f.model,f.revision);
        hooks_scooter::onApplyFromLuau(json);
    };
    reply(focused);
    reply(oldFocus);
    CHECK(hooks_scooter::g_hotelReply == focused);
    picker::Message action{hooks_scooter::kMsgAction,2,picker::kSelect};
    CHECK(delivery::onDispatch(0,picker::kChannel,&action)==123 && lastMessage.param == picker::kSelect);
    action.index = 4;
    delivery::onDispatch(0,0x1234,&action);
    CHECK(!picker::menu.selected && lastMessage.param == picker::kSelect);
    delivery::onDispatch(0,picker::kChannel,&action);
    CHECK(lastMessage.param == picker::kBack && action.param == picker::kSelect);
    CHECK(!picker::tick(&api,makeLabel) && !hooks_scooter::g_hotelFocus.model);
    delivery::closeMenu(&call);
    drainEvents(&api);
    CHECK(picker::awaiting == ((U64(seq)<<32)|202u));
    delivery::openMenu(&call); // A parent interaction prompt can reopen before the next tick.
    delivery::order = picker::tick(&api,makeLabel);
    CHECK(delivery::order == ((U64(seq)<<32)|202u));
    CHECK(!picker::tick(&api,makeLabel));
    delivery::closeMenu(&call);
    snapshot.cars.resize(3);
    const auto requested = delivery::order.load();
    for (auto block : {&g_mission, &g_cutscene, &g_playerInVeh}) {
        *block = true;
        delivery::tick(&api);
        CHECK(!g_submitCalls);
        *block = false;
        delivery::order = requested;
    }
    // Closing the native picker during the phone animation must keep a single request.
    g_onFoot = false;
    delivery::tick(&api);
    CHECK(!g_submitCalls && delivery::pending.ticket == requested);
    g_onFoot = true;
    delivery::pending.retryAt = 0;
    delivery::tick(&api);
    CHECK(!delivery::pending.ticket);
    drainEvents(&api);
    CHECK(g_submitCalls == 1);
    CHECK(g_lastSubmittedType == delivery::kGarageRequest && g_lastSubmittedSize == sizeof(delivery::Payload));
    CHECK(g_lastSubmitted.id == 202u && g_lastSubmitted.model == kModelB && g_lastSubmitted.owner == 0u);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:status", "\"sent\""));
    g_events.clear();

    // Simulate DECOR_SET_INT + occupied driver seat blocking + free seat seating
    g_spawnedDecorId = 202u;
    U64 setArgs[4]{g_spawnedVeh.lo, g_spawnedVeh.hi, 0x45EEBD7Du, 202u};
    Call setCall{setArgs, nullptr, 0};
    delivery::setDecor(&setCall);

    g_driver = {123,456};
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(!delivery::stableSince && !g_valetCalls);
    g_driver = {};
    g_seatFree = false;
    g_vehSpeed = 0.0f;
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(delivery::stableSince == 0 && !delivery::seating && g_valetCalls == 0);

    g_seatFree = true;
    g_spawnedDecorId = 404; // same model, another garage instance
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(!delivery::stableSince && !g_valetCalls);
    g_spawnedDecorId = 202;
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(delivery::stableSince != 0 && !delivery::seating && g_valetCalls == 0);

    delivery::stableSince -= 2000;
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(delivery::seating && g_valetCalls == 1);
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(delivery::seating && g_valetCalls == 1);
    g_driver = g_playerPed;

    delivery::pollAt = 0;
    delivery::tick(&api);
    drainEvents(&api);
    CHECK(!delivery::seating && delivery::expected.load() == 0);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:status", "\"seated\""));
    g_events.clear();

    snapshot.serial = 1u;
    // 4. Garage change (car setup altered after scan) rejects order with "stale"
    g_submitCalls = 0;
    delivery::cooldown = 0;
    g_simCars[1].record[8] = 1234u;
    delivery::order.store((1ULL << 32) | 202ULL);
    delivery::tick(&api);
    drainEvents(&api);
    CHECK(g_submitCalls == 0);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:status", "\"stale\""));
    g_events.clear();

    // A non-hotel story event cannot replace the verified request schema.
    delivery::onEvent(0x1234, nullptr, 0);
    CHECK(!delivery::superseded);

    // 6. Cancellation cleanly stops pending delivery
    g_simCars[1].record[8] = 88u;
    delivery::order.store((1ULL << 32) | 101ULL);
    delivery::tick(&api);
    CHECK(delivery::expected.load() == 101u);
    delivery::order.store(UINT64_MAX);
    delivery::tick(&api);
    drainEvents(&api);
    CHECK(delivery::expected.load() == 0);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:status", "\"cancel\""));

    // A missing alias must not block individually verified cars. A restricted
    // garage entry is visible but cannot be dispatched even by a direct event.
    g_events.clear();
    g_missingProperty = true;
    g_simCars[1].record[9] = 1024u;
    request.store(2u);
    for (int i = 0; i < 8 && (scan.serial || request.load()); ++i) hotel::tick(&api);
    drainEvents(&api);
    CHECK(snapshot.serial == 2 && snapshot.skipped == 1 && snapshot.cars.size() == 3);
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:done", "\"ready\":true,\"partial\":true"));
    CHECK(kDeveloperBuild == hasEvent("ws:hotel:car", "\"restricted\":true"));
    delivery::cooldown = 0;
    g_submitCalls = 0;
    delivery::order = (2ULL << 32) | 202u;
    delivery::tick(&api);
    drainEvents(&api);
    CHECK(!g_submitCalls && kDeveloperBuild == hasEvent("ws:hotel:status", "\"blocked\""));
    delivery::order = (2ULL << 32) | 404u;
    delivery::tick(&api);
    CHECK(g_submitCalls == 1 && g_lastSubmitted.id == 404);

    delivery::onEvent(delivery::kGarageRequest, &g_lastSubmitted, sizeof(g_lastSubmitted));
    delivery::tick(&api);
    CHECK(!delivery::expected && g_valetCalls == 1);
    delivery::cooldown = 0;
    delivery::order = (2ULL << 32) | 404u;
    delivery::tick(&api);
    g_interior++;
    delivery::pollAt = 0;
    delivery::tick(&api);
    CHECK(!delivery::expected && g_valetCalls == 1);
    // A native stored row resolves through its inventory GUID. Back never orders a car.
    g_events.clear();
    drainEvents(&api);
    g_events.clear();
    delivery::openMenu(&call);
    stock(101);
    stock(404);
    const auto stored = std::find_if(snapshot.cars.begin(),snapshot.cars.end(),[](auto& car){ return car.id == 202; });
    CHECK(stored != snapshot.cars.end());
    picker::evidence.guid = stored->guid;
    picker::localized(picker::kStored,11);
    delivery::plainRow(&call);
    snapshot.serial = request.exchange(0);
    const int before = appends;
    picker::tick(&api,makeLabel);
    CHECK(picker::menu.stock == 3);
    CHECK(picker::menu.rows[2].id == 202);
    CHECK(appends == before);
    picker::Message back{hooks_scooter::kMsgAction,4,picker::kBack};
    delivery::onDispatch(0,picker::kChannel,&back);
    delivery::closeMenu(&call);
    drainEvents(&api);
    CHECK(!picker::awaiting && !picker::tick(&api,makeLabel));
    CHECK(highlights.size() == beforeFastScroll + 11); // no commands on the stock-only menu
    delivery::stop(nullptr);
    hotel::reset();
    CHECK(delivery::expected.load() == 0);
    CHECK(hotel::snapshot.cars.empty() && !picker::menu.serial);

    if (!kDeveloperBuild) {
        CHECK(!logCount);
        CHECK(!hasEvent("ws:hotel:car") && !hasEvent("ws:hotel:done") && !hasEvent("ws:hotel:status"));
    }
    std::puts("ws_hotel_test: all checks passed");
    return 0;
}
