// Standalone x64 test, no game needed. Build the ws_weapon_probe_test target.
#include "../native/ws_hooks_panel.hpp"
#include <cstdlib>
#include <string>

using namespace ws;
using namespace ws::weapons;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
struct Array {
    U64 type{};
    U32 length{}, capacity{}, stride{4};
    char reserved[20]{};
    U32 data[8]{};
};
static_assert(offsetof(Array, data) == 0x28);
Stats written{};
int writes{};
void captureBar(U64 address, float live, float base, bool compare, bool host, const vise_host_api_v1*) {
    const auto& b = *reinterpret_cast<StatBarData*>(address);
    CHECK(compare && !host && b.targetVal == live);
    const auto index = indexOf(labels, b.labelHash);
    CHECK(index >= 0);
    written[index] = static_cast<int>(std::lround((live - base) * 10));
    ++writes;
}

void testWheel() {
    const auto saved = initial;
    initial = {};
    auto& shortArm = initial.guns[0];
    initial.count = 1;
    shortArm.guid = {7};
    shortArm.equipped = shortArm.valid = shortArm.firearm = true;
    shortArm.model = 0x3B209582;
    shortArm.kind = Class::Short;
    shortArm.stats = {42,38,73,40};
    const Focus original{{7}, true, 1}, candidate{{8}, false, 2}, third{{9}, false, 3};
    const Stats a{42,38,73,40}, b{25,50,90,41}, c{40,48,78,41};
    session.begin(initial);
    CHECK(!selectWheel(0,1,false,original,shortArm.model,&a,0)); // empty hands
    CHECK(!selectWheel(1,1,false,candidate,0xB0942FB7,&b,0));
    CHECK(!selectWheel(1,1,true,{},shortArm.model,&a,0));
    CHECK(selectWheel(1,2,true,{},0xB0942FB7,&b,0) == &session.slots[1]);
    CHECK(selectWheel(1,3,true,third,0x5875B5DC,&c,0) == &session.slots[1]);
    CHECK(session.slots[1].stats == a && session.slots[1].guid == original.guid);
    CHECK(!selectWheel(1,1,true,{},shortArm.model,&a,0));
    CHECK(!selectWheel(1,4,true,original,shortArm.model,&a,0)); // same GUID
    CHECK(!selectWheel(4,1,true,candidate,0xE685E32F,&a,0)); // empty at LB
    CHECK(!selectWheel(4,2,true,third,0x5694B416,&b,0));
    // Empty "+" slot at open NEVER compares even if scrolled to an equipped gun!
    session.slots[4].emptyAtOpen = true;
    session.slots[4].visited = true;
    CHECK(!selectWheel(4,1,true,original,shortArm.model,&a,0));
    initial.hand = original.guid;
    session.begin(initial);
    CHECK(!session.slots[1].visited);
    CHECK(!selectWheel(0,1,false,original,shortArm.model,&a,0));
    CHECK(selectWheel(1,1,false,candidate,0xB0942FB7,&b,0) == &session.hand);
    CHECK(selectWheel(1,1,false,{},0xB0942FB7,&b,0) == &session.hand);
    CHECK(!selectWheel(0,1,false,{},shortArm.model,&a,0));
    CHECK(!selectWheel(0,1,false,{},0,&a,0));
    CHECK(!selectWheel(8,1,false,candidate,0,&b,0));
    CHECK(!selectWheel(2,1,false,candidate,0,&b,0));
    CHECK(!selectWheel(4,1,true,candidate,0,&b,0)); // no fallback to hand
    auto& rifle = initial.guns[initial.count++];
    rifle = shortArm;
    rifle.guid = {10};
    rifle.model = 0x5694B416;
    rifle.kind = Class::Long;
    rifle.stats = {15,84,54,67};
    session.begin(initial);
    CHECK(!selectWheel(4,1,true,{},rifle.model,&rifle.stats,0));
    CHECK(selectWheel(4,2,true,{},0xE685E32F,&b,0) == &session.slots[4]);
    CHECK(selectWheel(4,3,true,{},0xF238661C,&c,0) == &session.slots[4]);
    CHECK(!selectWheel(6,1,true,{},0xE685E32F,&b,0));
    initial = saved;
    session = {};
}

U32 lastLabel{};
int labelAllocs{};
int notices{};
U64 number(U32 format, int value) {
    CHECK(format==GameHash::kMagFormat && capacity(value));
    return U64(value)+0x200000000ULL;
}
void notify(U64) { ++notices; }

// Fake canonical LocalizedText objects for GC compaction tests
struct FakeLocText {
    U64 typeInfo{0xABCD0001ULL};
    U64 payload{};
};
FakeLocText fakeLocA{}, fakeLocB{};
bool useCanonicalLabel = false;
U64 makeCanonicalLabel(U32 hash) {
    lastLabel = hash;
    ++labelAllocs;
    if (!useCanonicalLabel) return U64(hash) + 0x100000000ULL + U64(labelAllocs);
    fakeLocA.payload = hash;
    return reinterpret_cast<U64>(&fakeLocA);
}

std::string output;
bool lb = false;
bool onGround = true;
bool useTreeApi = false;
bool testIconless = false;
bool useLinkedItems = false;
bool extendedMag = false;
constexpr U32 pistol = 0x63701876u; // Duke 1922, service pistol
constexpr U32 fairview = 0x29EB8AE0u;
U32 installedTitle=0x1E275158u;
int effectNativeCalls = 0;
int snapshots = 0;
unsigned equippedId=7;
bool oldStillCarried=false, bothEquipped=false;
Array ids{}, mods{}, linkedItems{};

void VISE_CALL capture(void*, vise_log_level_t, vise_str_view_t msg) {
    output.append(msg.data, msg.len);
    output.push_back('\n');
}

vise_status_t VISE_CALL fake(void*, U64 hash, vise_native_ctx_v1* c) {
    c->return_count = 1;
    auto& result = c->returns[0];
    const auto a = c->args;
    switch (hash) {
    case 0x6A8DA5B50C5DE432ULL:
        CHECK(a[1] == 0xAC4BD4F1u);
        result = lb;
        break;
    case 0x5A40EA054C33F259ULL: {
        static U64 entries[2][3]{{3001,0,0},{}};
        CHECK(a[0]==0x782D43DB && a[2]==0 && c->arg_count==3);
        entries[1][0]=a[1]==101 ? 3003 : a[1]==102 ? 3015 : 3001;
        result=reinterpret_cast<U64>(entries);
        c->returns[1]=2;
        c->return_count=2;
        break;
    }
    case 0x6471F11FF69D8A77ULL:
        ++snapshots;
        result = 123;
        c->returns[1] = 456;
        c->return_count = 2;
        break;
    case 0x5C09919CEC2DCB5DULL: result = 42; break;
    case 0xD809B4AB263B9F59ULL: {
        struct Inventory { U64 type; U32 count, capacity, stride; char pad[20]; Carried items[2]; };
        static Inventory bag{0,1,2,40,{},{}};
        static_assert(offsetof(Inventory, items) == 0x28);
        bag.count=equippedId ? (oldStillCarried ? 2 : 1) : 0;
        bag.items[0]={{static_cast<unsigned char>(equippedId)},{},equippedId==7 ? 1001u : equippedId==10 ? fairview : equippedId==11 ? 2001u : 1003u,0};
        bag.items[1]={{7},{},1001,0};
        result = reinterpret_cast<U64>(&bag);
        break;
    }
    case 0xDF7F8024FCA558F1ULL:
        result=bothEquipped || (*reinterpret_cast<HandleBytes*>(a[1]))[0]==equippedId;
        break;
    case 0xC498B5E24B6DE1D7ULL:
    case 0x4507AB24F1A1BD0EULL:
    case 0xA71ADD9A96D61DDEULL:
        CHECK(a[0] == 123 && a[1] == 456 && (a[2] % 16) == 0);
        if (c->arg_count == 3 || a[3] == 9) *reinterpret_cast<HandleBytes*>(a[2]) = {7};
        result = 1;
        break;
    case 0x3B546F7668FF1710ULL: {
        CHECK(a[0] == 42 && c->arg_count == 4 && a[3] == 0);
        const auto id = *reinterpret_cast<HandleBytes*>(a[1]);
        auto* out = reinterpret_cast<InventoryItem*>(a[2]);
        *out = {};
        out->guid = id;
        out->model = id[0] == 7 ? 1001 : id[0] == 11 ? 2001 : id[0] == 15 ? pistol : id[0]==10 ? fairview : 1003;
        // In 2-level tree mode, weapon {11} has 1 direct child: receiver {50}!
        out->childCount = (useTreeApi && (id[0]==11 || id[0]==15 || id[0]==10)) ? 1 : 0;
        result = 1;
        break;
    }
    case 0xD4C7C4BB3265B7A0ULL: {
        // Real 2-level GTA VI inventory hierarchy:
        //   Level 0: weaponGuid {11} (childCount=1)
        //   Level 1: receiverGuid {50} (model=4001, childCount=3)
        //   Level 2: {51} model=3001 (unequipped, slot 0xB001),
        //            {52} model=3002 (installed, slot 0xB001),
        //            {53} model=3003 (installed, slot 0xB002)
        if (!useTreeApi) return VISE_ERR_NOT_SUPPORTED;
        const auto parent = *reinterpret_cast<HandleBytes*>(a[1]);
        const int idx = static_cast<int>(a[2]);
        auto* out = reinterpret_cast<InventoryItem*>(a[3]);
        *out = {};
        if ((parent[0]==11 || parent[0]==15 || parent[0]==10) && idx == 0) {
            out->guid = {50,parent[0]};
            out->model = 4001;
            out->childCount = 3;
            result = 1;
        } else if (parent[0] == 50 && idx == 0) {
            out->guid = {51};
            out->model = 3001;
            out->childCount = 0;
            result = 1;
        } else if (parent[0] == 50 && idx == 1) {
            out->guid = {52};
            out->model = parent[1]==15 ? 3015 : 3002;
            out->childCount = 0;
            result = 1;
        } else if (parent[0] == 50 && idx == 2) {
            out->guid = {53};
            out->model = 3003;
            out->childCount = 0;
            result = 1;
        } else {
            result = 0;
        }
        break;
    }
    case 0x0AAC99DD4E228B5EULL: {
        // Method_50 / _INVENTORY_GET_ITEM_IS_NEW: returns 1 for installed receiver {50} and installed mods {52}, {53}; 0 for unequipped {51}.
        if (!useTreeApi) return VISE_ERR_NOT_SUPPORTED;
        const auto id = *reinterpret_cast<HandleBytes*>(a[1]);
        result = (id[0] == 50 || id[0] == 52 || id[0] == 53) ? 1 : 0;
        break;
    }
    case 0x77CCC02E92A2AE4EULL:
        result = (a[0] != 0) ? 1 : 0;
        break;
    case 0xA52A97A900A04A9FULL:
        if (a[0]==3003 && a[1]==0x7B71EFEAu) { result=1; break; }
        result = extendedMag && (a[0]==1002 || a[0]==3001 || a[0]==3002 || a[0]==3015) && a[1]==0x79FF1C54u;
        break;
    case 0xA827E8BD9BAD4E2CULL:
        if (a[0] == 4001) result = 0xB000u;
        else if (a[0] == 3001 || a[0] == 3002) result = 0xB001u;
        else if (a[0] == 3003) result = 0xB002u;
        else result = kInvalidSlot;
        break;
    case 0x5908565E92A7BEBFULL:
        if (!useLinkedItems) return VISE_ERR_NOT_SUPPORTED;
        linkedItems.length = 1;
        linkedItems.data[0] = 3002;
        *reinterpret_cast<U64*>(a[1]) = reinterpret_cast<U64>(&linkedItems);
        c->return_count = 0;
        break;
    case 0x2398539F4790833DULL: {
        static Array names{0,2,2,8,{}, {123,0x73186832,456,0x6226C767}};
        names.data[0] = a[0]==3015 ? 0x1E275158u : a[0]==3002 ? installedTitle : a[0]==3001 || a[0]==1002 ? 0x2F343106u : 123;
        reinterpret_cast<U64*>(a[1])[2] = reinterpret_cast<U64>(&names);
        result = 1;
        break;
    }
    case 0x2E5B68EBD9A750A6ULL:
        result = a[0] == 1003 ? 1004 : (a[0] == 2001 ? 4001 : 0);
        break;
    case 0x114246A28FA41D68ULL: result = 1; break;
    case 0x0F57373710CB6546ULL: result = (a[0] != 2001 && a[0] != 0xA4C51AAEu && a[0] != 0x1CDD313Eu); break;
    case 0xDCA728E5A6798C28ULL: result = (a[0] == 2001 || a[0] == 0xA4C51AAEu || a[0] == 0x1CDD313Eu); break;
    case 0x8110F5FB7875F2D7ULL:
        CHECK(a[0] == 42);
        result = (*reinterpret_cast<HandleBytes*>(a[1]))[0]==10 ? 10 : 18;
        break;
    case 0x63D7BB8E3FF9C42EULL:
        mods.type = 0x1234;
        mods.capacity = 8;
        mods.length = 1;
        mods.data[0] = 1002;
        *reinterpret_cast<U64*>(a[2]) = reinterpret_cast<U64>(&mods);
        result = 1;
        break;
    case 0xFE41ADD8B7FECF66ULL:
        CHECK(a[0] == pistol && a[1] == reinterpret_cast<U64>(&mods));
        result = 8; // the original failure also affects WITH_COMPONENTS
        break;
    case 0x23AA44196C86419FULL:
        ++effectNativeCalls;
        ids.length = 4;
        for (U32 i = 0; i < 4; ++i) {
            U32 base = 4;
            if (a[0] == 1001 || a[0] == 2001 || a[0] == 0xA4C51AAEu) base = 0;
            else if (a[0] == 3001) base = 8;  // unequipped mod: -30,-30,-30,-30 (MUST be ignored!)
            else if (a[0] == 3002) base = 4;  // installed mod 1: +6,+5,-7,-4
            else if (a[0] == 3003) base = 12; // installed mod 2: +0,+2,+0,+1
            else if (a[0] == 4001) base = 16; // receiver: +0,+0,+0,+0
            if (testIconless && a[0]==3003) base=20;
            if (testIconless && a[0]==3015) base=24;
            ids.data[i] = i + base;
        }
        *reinterpret_cast<U64*>(a[1]) = reinterpret_cast<U64>(&ids);
        result = 1;
        break;
    case 0xD802E54030D2C9F2ULL: {
        constexpr int values[]{
            98, 50, 60, 2,      // 0..3: base (1001/2001/0xA4C51AAE)
            6, 5, -7, -4,       // 4..7: 3002 / 1002
            -30, -30, -30, -30, // 8..11: unequipped 3001
            0, 2, 0, 1,         // 12..15: 3003
            0, 0, 0, 0,         // 16..19: receiver 4001
            0, 3, 0, 0,         // 20..23: iron sights
            0, 0, 1, 0          // 24..27: trigger
        };
        auto info = reinterpret_cast<int*>(a[1]);
        info[1] = static_cast<int>(effects[a[0] % 4]);
        info[2] = values[a[0]];
        result = 1;
        break;
    }
    case 0x5C2CB31B3FF34ADBULL:
        c->return_count = 2;
        c->returns[1] = onGround;
        break;
    default: return VISE_ERR_NOT_SUPPORTED;
    }
    return VISE_OK;
}

void testTiles(U64* menu) {
    const auto shop = reinterpret_cast<U64>(menu);
    U64 source[8]{}, list[3]{}, first[36]{}, second[36]{}, other[36]{};
    Array refs{0,3,3,8};
    const auto savedSource=menu[0x110/8];
    menu[0x110/8] = reinterpret_cast<U64>(source);
    source[2] = reinterpret_cast<U64>(list);
    source[6] = shop;
    list[1] = reinterpret_cast<U64>(&refs);
    list[2] = 3;
    const U64 addresses[]{reinterpret_cast<U64>(first),reinterpret_cast<U64>(second),reinterpret_cast<U64>(other)};
    std::memcpy(refs.data, addresses, sizeof(addresses));
    first[1] = second[1] = 0xC82F332Cu;
    other[1] = joaat32_ci("shop_item");
    other[0xB0/8] = 987;
    TileRefresh task{};
    task.arm(shop, 100);
    const auto before = notices;
    CHECK(!weaponList(shop,menu[0x108/8])); // mixed list is not eligible
    other[1]=0xC82F332Cu; other[0xB0/8]=0;
    task.tick(shop, 180); // asynchronous list, no weapon images yet
    CHECK(notices == before && task.due);
    first[0xB0/8] = 123;
    second[0xA0/8] = 234;
    second[0xA8/8] = 345;
    task.tick(shop, 360);
    CHECK(notices == before + 21 && task.due); // two images and both status groups
    other[0xB0/8]=456;
    task.tick(shop,710);
    CHECK(notices==before+52 && !task.due);
    CHECK(first[0xB0/8] == 123 && second[0xA8/8] == 345);
    task.tick(shop, 730);
    CHECK(notices == before + 52);
    onShopFocusChange(true);
    task.tick(shop, 740);
    task.tick(shop, 830);
    CHECK(notices == before + 83);
    // Leave for Modify, then restore the same source with no row/focus event.
    menu[0x100/8]=0;
    task.tick(shop,1000);
    menu[0x100/8]=1;
    task.tick(shop,1200);
    task.tick(shop,1300);
    CHECK(notices==before+114);
    // A replacement backing array/list can also arrive without a focus event.
    list[2]=3ULL+(1ULL<<32);
    task.tick(shop,1500);
    task.tick(shop,1600);
    CHECK(notices==before+145);
    refs.stride = 4;
    CHECK(refreshWeaponTiles(shop) == 0);
    refs.stride = 8;
    task.arm(shop, 1700);
    task.tick(0, 1800);
    CHECK(!task.due && notices == before + 145);
    menu[0x110/8] = savedSource;
}

void testShop(const vise_host_api_v1* api) {
    constexpr Stats live{54,61,45,54}, stock{54,52,52,65};
    U64 panel[32]{0x1234,0,2}, list[3]{}, wrappers[4][3]{};
    const U64 ptr = reinterpret_cast<U64>(panel);
    Array items{0,4,4,8};
    panel[0x98/8] = reinterpret_cast<U64>(list);
    list[1] = reinterpret_cast<U64>(&items);
    list[2] = 4;
    Pending p{};
    StatBarData bars[4]{};
    for (unsigned i = 0; i < 4; ++i) {
        const auto wrapper = reinterpret_cast<U64>(&wrappers[i]);
        std::memcpy(&items.data[i * 2], &wrapper, 8);
        wrappers[i][1] = p.bars[i] = reinterpret_cast<U64>(&bars[i]);
        auto& b = bars[i];
        b.labelHash = labels[i];
        b.value = b.targetVal = b.baseVal = live[i] / 10.f;
        b.maxVal = 10;
        b.showBar = b.showPot = 1;
        b.compState = -1;
        b.potential = stock[i] / 100.f;
    }
    bindShopPanel(ptr);
    g_state.shopStatPanelPtr.store(ptr);
    g_state.shopMenuOpen.store(true);
    U64 fakeShopMenu[40]{0x9876}, modSlots[7][4]{};
    menuType=fakeShopMenu[0];
    const U64 shopMenuPtr=reinterpret_cast<U64>(fakeShopMenu);
    fakeShopMenu[0x108/8]=ptr;
    fakeShopMenu[0x100/8]=1;
    g_state.shopMenuPtr.store(shopMenuPtr);
    U64 source[8]{}, cards[3]{}, tile[36]{0,0xC82F332C};
    Array cardRefs{0,1,1,8};
    const U64 tileAddr=reinterpret_cast<U64>(tile);
    std::memcpy(cardRefs.data,&tileAddr,8);
    cards[1]=reinterpret_cast<U64>(&cardRefs);
    cards[2]=1;
    source[2]=reinterpret_cast<U64>(cards);
    source[6]=shopMenuPtr;
    fakeShopMenu[0x110/8]=reinterpret_cast<U64>(source);
    panel[0xD8/8]=1;
    for (unsigned i=0;i<7;++i) panel[0xA0/8+i]=reinterpret_cast<U64>(modSlots[i]);
    CHECK(weaponList(shopMenuPtr,ptr));
    source[6]=shopMenuPtr+8;
    CHECK(!weaponList(shopMenuPtr,ptr));
    source[6]=shopMenuPtr;
    fakeShopMenu[0x100/8]=0;
    CHECK(!weaponList(shopMenuPtr,ptr));
    fakeShopMenu[0x100/8]=1;
    weapon_layout::ready=true;
    loadout.equipped=initial;
    Screen screen{ptr,panel[0],shopMenuPtr};
    ui={makeCanonicalLabel,notify,number};
    useCanonicalLabel=false;
    p.item.model=1003;
    CHECK(!shopBars(api,screen,p,captureBar)); // disabled
    compareCatalog=true;
    CHECK(shopBars(api,screen,p,captureBar));
    CHECK((written==Stats{-46,6,-8,54}) && writes==4);
    {
        // A shop controller relocated independently of its panel, no tab signal.
        U64 oldMenu[36]{fakeShopMenu[0]},store[36]{};
        fakeShopMenu[0xF8/8]=reinterpret_cast<U64>(store);
        const auto stale=reinterpret_cast<U64>(oldMenu);
        g_state.shopMenuPtr=stale;
        panelDistance=0x260;
        CHECK(currentMenu(stale,ptr)==shopMenuPtr && g_state.shopMenuPtr==shopMenuPtr);
        CHECK(g_state.shopListPanelPtr==fakeShopMenu[0xF8/8]);
        // A unique frame without a carousel must have both links to its controller.
        U64 owner[44]{},control[30]{},delegate[7]{};
        const auto ownerPtr=reinterpret_cast<U64>(owner);
        const auto controllerPtr=reinterpret_cast<U64>(control);
        delegate[2]=ownerPtr;
        source[7]=reinterpret_cast<U64>(delegate);
        source[2]=0;
        owner[9]=shopMenuPtr;
        owner[31]=controllerPtr;
        owner[15]=1003ULL<<32;
        owner[16]=0x12345678;
        owner[17]=control[16]=0x76540;
        control[1]=ptr;
        control[5]=0x49;
        control[17]=1003;
        control[23]=owner[16];
        CHECK(!weaponList(shopMenuPtr,ptr) && showcase.bind(shopMenuPtr,ptr));
        CHECK(screen.current() && shopBars(api,screen,p,captureBar));
        U64 numericRow[8]{0,GameHash::kMagSize,0,30,256};
        const auto wrapperBefore=wrappers[0][2];
        wrappers[0][1]=reinterpret_cast<U64>(numericRow);
        wrappers[0][2]=0x5BB7D812;
        panel[1]=1ULL<<32;
        compareMag=true;
        exclusiveMag.update(api,shopMenuPtr,ptr);
        CHECK(numericRow[3]==((12ULL<<32)|30) && numericRow[4]==257);
        control[17]|=1ULL<<32; // personal weapon inside Modify
        exclusiveMag.update(api,shopMenuPtr,ptr);
        CHECK(numericRow[3]==30 && numericRow[4]==256);
        panel[1]=0;
        compareMag=false;
        wrappers[0][1]=p.bars[0];
        wrappers[0][2]=wrapperBefore;
        CHECK(!screen.current() && !showcase.bind(shopMenuPtr,ptr));
        control[17]=1003;
        owner[16]=0;
        CHECK(!showcase.bind(shopMenuPtr,ptr));
        // A display case uses a different owner layout and no workbench flag.
        owner[9]=owner[31]=control[23]=0;
        owner[8]=shopMenuPtr;
        owner[28]=controllerPtr;
        owner[12]=control[16];
        control[5]=9;
        CHECK(showcase.bind(shopMenuPtr,ptr) && screen.current());
        CHECK(shopBars(api,screen,p,captureBar));
        control[5]=0x49;
        CHECK(!screen.current());
        showcase={};
        shopEdits={};
        source[2]=reinterpret_cast<U64>(cards);
        source[7]=fakeShopMenu[0xF8/8]=0;
        g_state.shopListPanelPtr=0;
        panelDistance=0;
    }
    bars[2].compState = 1;
    CHECK(!shopBars(api,screen,p,captureBar));
    bars[2].compState = -1;
    bars[3].delta = .2f;
    CHECK(!shopBars(api,screen,p,captureBar));
    bars[3].delta = 0;
    bars[3].showPot = 0;
    CHECK(!shopBars(api,screen,p,captureBar));
    bars[3].showPot = 1;
    bars[3].potential = NAN;
    CHECK(!shopBars(api,screen,p,captureBar));
    bars[3].potential = .65f;
    g_state.inStorageTab.store(true);
    CHECK(!shopBars(api,screen,p,captureBar));
    g_state.inStorageTab.store(false);
    panel[1] = 1ULL << 32;
    CHECK(!shopBars(api,screen,p,captureBar));
    panel[1] = 0;
    p.bars[1] = p.bars[0];
    CHECK(!shopBars(api,screen,p,captureBar));
    p.bars[1] = wrappers[1][1];
    for (auto& b : bars) b.potential = b.value / 10.f;
    CHECK(writes==12);
    showHeader.store(true);
    compareMag.store(true);
    auto* g = shopBars(api, screen, p, captureBar);
    CHECK(g && g->model == 1001 && g->name.title == 123 && g->name.sub == 456);
    CHECK((written == Stats{-46,6,-8,54}) && writes == 16);
    CHECK(!initial.forClass(Class::Long) && !initial.forClass(Class::Other));
    Natives n{api};
    CHECK(!catalogGun(n, 1003, g->guid));
    CHECK(!catalogGun(n, 0, {}));

    // Stray model sniffer rejection (P1-3): 0xA4C51AAE stockStats = {100,55,53,0}, bars.stock = {54,61,45,54} -> MUST reject!
    useLinkedItems = true;
    clearCaches();
    p.item.model = 0xA4C51AAEu;
    CHECK(!shopBars(api, screen, p, captureBar));
    useLinkedItems = false;
    clearCaches();
    p.item.model = 1003;
    CHECK(shopBars(api, screen, p, captureBar) == g);

    // Header reuse + vanilla reclaim protection + GC compaction resilience (P0-3)!
    panel[2] |= 0xFFFFFFFF00000000ULL;
    const int allocsBefore = labelAllocs;
    const int noticesBefore = notices;
    setHeader(screen, Mode::Catalog, g);
    CHECK(header.owned() && lastLabel == 123 && labelAllocs == allocsBefore + 1 && notices == noticesBefore + 5);
    setHeader(screen, Mode::Catalog, g);
    CHECK(header.owned() && labelAllocs == allocsBefore + 1 && notices == noticesBefore + 5);
    clearHeader(ptr);
    CHECK(!panel[10] && !panel[11] && !panel[12] && field<int>(ptr, 0x14) == -1);
    setHeader(screen, Mode::Catalog, g);
    panel[11] = 123456; // vanilla reclaimed f_58 in-place -> clearHeader must NOT touch vanilla's header
    clearHeader(ptr);
    CHECK(panel[11] == 123456 && panel[10] == 1);
    panel[10] = panel[11] = panel[12] = 0;
    writeVal<int>(ptr + 0x14, -1);
    writeVal<unsigned char>(ptr + 0x18, 0);

    // Real GC compaction: BOTH panel and LocalizedText move to new heap addresses!
    useCanonicalLabel = true;
    setHeader(screen, Mode::Catalog, g);
    CHECK(header.owned() && header.textType == fakeLocA.typeInfo);
    U64 movedPanel[32]{};
    std::memcpy(movedPanel, panel, sizeof(panel));
    fakeLocB = fakeLocA;
    movedPanel[0x58/8] = reinterpret_cast<U64>(&fakeLocB);
    const U64 movedPtr = reinterpret_cast<U64>(movedPanel);
    CHECK(header.ownedOn(movedPtr));
    CHECK(header.screen.panel == movedPtr && header.text == reinterpret_cast<U64>(&fakeLocB));
    clearHeader(movedPtr);
    CHECK(!movedPanel[10] && !movedPanel[11] && !movedPanel[12] && field<int>(movedPtr, 0x14) == -1);
    // Restore original panel cleanly for remaining shop tests
    panel[10] = panel[11] = panel[12] = 0;
    writeVal<int>(ptr + 0x14, -1);
    writeVal<unsigned char>(ptr + 0x18, 0);
    useCanonicalLabel = false;

    U64 row[10]{0x1234,GameHash::kMagSize,0,0,0x123456,0,1};
    panel[1]=1ULL<<32;
    wrappers[0][1]=p.magRow=reinterpret_cast<U64>(row);
    wrappers[0][2]=0x3CDA1865;
    p.magText=row[4];
    p.magValue=30;
    CHECK(shopMagazine(api,screen,p)==g);
    CHECK(magazine.mode==Mode::Catalog && row[8]==weapon_layout::up && row[5]==number(GameHash::kMagFormat,12));
    clearMag(ptr);
    CHECK(!row[5] && !row[8]);
    // The native workbench row is shorter and has an entirely different
    // meaning at +0x20. Reject it by template before reading text fields.
    wrappers[0][2]=0x1234;
    CHECK(!shopMagazine(api,screen,p) && !magazine.row);
    wrappers[0][2]=0x3CDA1865;
    row[5]=555;
    requestMag(screen,Mode::Catalog,p,15,8);
    CHECK(row[5]==555 && !row[8] && row[4]==p.magText);
    row[5]=0;
    weapon_layout::ready=false;
    requestMag(screen,Mode::Catalog,p,15,8);
    CHECK(row[4]==number(GameHash::kMagFormat,15) && !row[5] && !row[8]);
    clearMag(ptr);
    row[4]=p.magText;
    weapon_layout::ready=true;
    row[4]=0x777777;
    CHECK(!shopMagazine(api,screen,p) && !magazine.row);
    row[4]=p.magText;
    p.clip=Clip{ptr,{8},1003,9,30,0};
    CHECK(shopMagazine(api,screen,p)==g && magazine.mode==Mode::Catalog);
    clearMag(ptr);
    p.clip.flags|=64;
    CHECK(!shopMagazine(api,screen,p) && !magazine.row);
    p.clip={};
    p.item.model=1003;
    p.magValue=30;
    CHECK(shopMagazine(api,screen,p)==g && row[5]==number(GameHash::kMagFormat,12));
    clearMag(ptr);
    p.item.model=0x3B209582u;
    p.magValue=18;
    CHECK(shopMagazine(api,screen,p)==g && !magazine.row); // equal to equipped
    p.magValue=45;
    CHECK(shopMagazine(api,screen,p)==g && row[5]==number(GameHash::kMagFormat,27));
    compareMag=false;
    clearMag(ptr);
    CHECK(shopMagazine(api,screen,p)==g && !magazine.row && row[4]==p.magText);
    wrappers[0][2]=0x595E9DB1;

    // Compacted shop panel detected via lightweight observeShopPanelCount on f_10==2
    U64 stalePanel[36]{panel[0]};
    const auto stalePtr = reinterpret_cast<U64>(stalePanel);
    bindShopPanel(stalePtr);
    g_state.shopStatPanelPtr.store(stalePtr);
    CHECK(!hasValidShopPanel());
    panel[1] = 0;
    panel[2] = 0xFFFFFFFF00000002ULL;
    panel[3] = 0;
    wrappers[0][1] = p.bars[0];
    observeShopPanelCount(ptr + 0x10);
    CHECK(liveShopPanel.load() == ptr && g_state.shopStatPanelPtr.load() == ptr && hasValidShopPanel());
    observeShopPanelCount(stalePtr + 0x10); // stalePanel[2] == 0 -> ignored
    CHECK(liveShopPanel.load() == ptr);

    auto refresh = [&](const Stats& shown, const Stats& potential) {
        observeModel(1003);
        for (unsigned i = 0; i < 4; ++i) {
            auto& b = bars[i];
            b.value = b.targetVal = b.baseVal = shown[i] / 10.f;
            b.potential = potential[i] / 100.f;
            b.delta = 0;
            b.compState = -1;
            observeRow(p.bars[i], b);
        }
        tick(api, hooks_panel::writeBarComparison);
    };
    constexpr Stats tuned{40,45,84,38}, standard{40,42,85,38};
    refresh(tuned, standard);
    CHECK(header.owned() && bars[0].delta==-6.f && bars[1].delta==-1.f);
    CHECK(bars[1].potential==.42f && bars[1].targetVal==4.5f && bars[1].baseVal==5.5f);
    CHECK(bars[2].delta==3.1f && bars[3].delta==3.8f);
    Pending moved{};
    moved.rows = true;
    for (unsigned i = 0; i < 4; ++i) {
        moved.bars[i] = p.bars[i] + 0x10000;
        moved.targets[i] = bars[i].targetVal;
    }
    moved.targets[1] += .5f;
    CHECK(!rebindBars(ptr, moved));
    moved.targets[1] = bars[1].targetVal;
    CHECK(rebindBars(ptr, moved) && moved.bars == p.bars);
    refresh(standard, standard);
    CHECK(header.owned() && bars[0].delta == -6.f);
    CHECK(stalePanel[10] == 0);

    // 1.2.18 log: live bars and a stale registration, no menu backlink.
    // Reproduce both a standalone counter and an exclusive inspection.
    {
        leaveShopComparison(ptr);
        fakeShopMenu[0x108/8]=0;
        U64 ctrl[28]{}, emptyList[3]{0x123450};
        ctrl[1]=ptr;
        ctrl[5]=(0xFFFFFFFFULL<<32)|9;
        ctrl[14]=ctrl[15]=ctrl[22]=reinterpret_cast<U64>(emptyList);
        ctrl[16]=0x123400;
        ctrl[17]=pistol;
        Showcase expected{shopMenuPtr,ptr,0,reinterpret_cast<U64>(ctrl),pistol,0,0};
        CHECK(expected.directCurrent(shopMenuPtr,ptr));
        // VM compaction puts different size classes into separate pages.
        // No shop/owner backlink, and a decoy workbench nearer than the preview.
        auto* pool=static_cast<U64*>(VirtualAlloc(nullptr,2*1024*1024,
            MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
        CHECK(pool);
        const auto farPanel=reinterpret_cast<U64>(pool);
        std::memcpy(pool,panel,sizeof(panel));
        const auto farCtrl=pool+0x20000;
        std::memcpy(farCtrl,ctrl,sizeof(ctrl));
        farCtrl[1]=farPanel;
        auto* decoy=pool+128;
        std::memcpy(decoy,farCtrl,sizeof(ctrl));
        decoy[5]|=64;
        decoy[17]|=1ULL<<32;
        bindShopPanel(farPanel);
        g_state.shopStatPanelPtr=farPanel;
        Showcase detached{};
        CHECK(detached.bindPanel(shopMenuPtr,farPanel));
        CHECK(detached.ctrl==reinterpret_cast<U64>(farCtrl));
        farCtrl[1]=0;
        CHECK(!detached.current(shopMenuPtr,farPanel));
        bindShopPanel(ptr);
        g_state.shopStatPanelPtr=ptr;
        CHECK(VirtualFree(pool,0,MEM_RELEASE));
        CHECK(!currentMenu(shopMenuPtr,ptr));
        refresh(standard,standard);
        CHECK(showcase.directCurrent(shopMenuPtr,ptr) && showcase.model==pistol);
        CHECK(header.owned() && bars[0].delta==-6.f);
        ctrl[17]=fairview;
        refresh(tuned,standard);
        CHECK(showcase.model==fairview && bars[1].delta==-1.f);
        ctrl[5]=(0xFFFFFFFFULL<<32)|0x49;
        ctrl[23]=0x12345678;
        ctrl[17]=0x1CDD313E; // Bullpup, choose the long gun despite an equipped pistol
        equippedId=11;
        bothEquipped=oldStillCarried=true;
        refresh({50,74,51,62},{50,62,58,62});
        const auto* rifle=loadout.reference(Class::Long);
        CHECK(rifle && rifle->model==2001 && header.owned() && showcase.frame==0x12345678);
        CHECK(std::fabs(bars[1].delta-(74-rifle->stats[1])/10.f)<0.001f);
        equippedId=7;
        bothEquipped=oldStillCarried=false;
        ctrl[17]|=1ULL<<32; // entering Modify, even with no MODS icon
        refresh(standard,standard);
        CHECK(!header.active && !bars[1].delta);
        ctrl[17]=pistol;
        ctrl[23]=0;
        refresh(standard,standard);
        CHECK(!header.active && !bars[0].delta);
        CHECK(deferredDisplay.shop==shopMenuPtr);
        ctrl[5]=(0xFFFFFFFFULL<<32)|9;
        displayDue=GetTickCount64();
        tick(api,hooks_panel::writeBarComparison);
        CHECK(header.owned() && !deferredDisplay.shop);
        ctrl[1]=0;
        fakeShopMenu[0x108/8]=ptr;
        refresh(standard,standard);
        CHECK(header.owned() && !showcase.ctrl);
    }

    // Equip while browsing with the old hand still present. No 2.5s wait.
    oldStillCarried=bothEquipped=true;
    equippedId=8;
    refresh(tuned,standard);
    CHECK(loadout.equipped.count==2 && loadout.reference(Class::Short)->guid[0]==8);
    CHECK(!header.active);
    bothEquipped=false;
    refresh(tuned,standard);
    CHECK(!header.active && bars[0].delta==0); // viewing the new equipped gun
    CHECK(loadout.equipped.count==1 && loadout.equipped.guns[0].stats==tuned);
    equippedId=0;
    refresh(tuned,standard);
    CHECK(!header.active && bars[1].delta==0); // empty slot has no stock fallback
    // Equip finishes after scrolling. No further panel notifications.
    equippedId=7;
    oldStillCarried=false;
    loadout.nextCheck=0;
    tick(api,hooks_panel::writeBarComparison);
    CHECK(header.owned() && bars[0].delta==-6.f);
    equippedId=8;
    loadout.nextCheck=0;
    tick(api,hooks_panel::writeBarComparison);
    CHECK(!header.active && !bars[0].delta && bars[1].baseVal==4.5f);
    equippedId=7;
    refresh(standard,standard);

    // P1-1 & P1-4: Shop tab switch immediately clears comparison header and marks snapshot dirty!
    const int snapsBeforeTab = snapshots;
    onShopFocusChange(true);
    tick(api, hooks_panel::writeBarComparison);
    CHECK(!header.active && panel[10] == 0);
    refresh(standard, standard);
    CHECK(snapshots > snapsBeforeTab && header.owned());

    // A selected attachment can leave all four bars neutral. This is
    // still the game's workbench, irrespective of the selected weapon.
    for (auto& slot : modSlots) {
        slot[3]=1;
        CHECK(!weaponList(shopMenuPtr,ptr));
        refresh(standard,standard);
        CHECK(!header.active && bars[0].compState==-1 && !bars[0].delta);
        refresh(tuned,standard);
        CHECK(!header.active && bars[1].compState==-1 && !bars[1].delta);
        slot[3]=0;
    }
    {
        // Modify > Attachments, a compressed icon strip and a two-level inventory.
        U64 delegate[7]{}, owner[34]{}, ctrl[22]{}, emptyList[3]{};
        source[7]=reinterpret_cast<U64>(delegate);
        delegate[2]=reinterpret_cast<U64>(owner);
        owner[9]=shopMenuPtr;
        owner[31]=reinterpret_cast<U64>(ctrl);
        owner[28]=15;
        ctrl[1]=ptr;
        ctrl[5]=(1ULL<<32)|0x49;
        ctrl[14]=ctrl[15]=reinterpret_cast<U64>(emptyList);
        ctrl[17]=(15ULL<<32)|pistol;
        fakeShopMenu[27]=1;
        fakeShopMenu[30]=11;
        modSlots[0][1]=2;
        modSlots[0][2]=parts::categories[1].icon;
        modSlots[0][3]=1;
        useTreeApi=useLinkedItems=extendedMag=true;
        installedTitle=0x2F343106u;
        clearCaches();
        auto step=[&](U64 time){ parts::tick(api,shopMenuPtr,time,hooks_panel::writeBarComparison); };
        step(100);
        step(200);
        CHECK(parts::focus.tag==0x7B71EFEAu && !header.active);
        CHECK(bars[1].delta==0.2f && bars[3].delta==0.1f && !bars[2].delta);
        fakeShopMenu[30]=0; // detail, same icon and same rows
        bars[3].delta=-0.5f;
        bars[3].compState=1;
        step(300);
        CHECK(!bars[1].delta && bars[3].delta==-0.5f && !parts::focus.panel);
        bars[3].delta=0;
        bars[3].compState=-1;
        step(400);
        CHECK(!parts::focus.panel && !bars[1].delta);
        fakeShopMenu[30]=11;
        fakeShopMenu[27]=0;
        CHECK(!parts::selected(shopMenuPtr,ptr).panel);
        fakeShopMenu[27]=1;
        ctrl[5]=(3ULL<<32)|0x49;
        ctrl[6]=1;
        modSlots[0][2]=parts::categories[3].icon;
        compareMag=true;
        panel[1]=1ULL<<32;
        U64 numericRow[8]{0,GameHash::kMagSize,0,8,256};
        wrappers[0][1]=reinterpret_cast<U64>(numericRow);
        wrappers[0][2]=0x5BB7D812;
        step(500);
        step(600);
        CHECK(numericRow[3]==((7ULL<<32)|15) && numericRow[4]==257);
        modSlots[0][1]=1;
        step(700);
        CHECK(numericRow[3]==8 && numericRow[4]==256);
        panel[1]=0;
        wrappers[0][1]=p.bars[0];
        wrappers[0][2]=0x595E9DB1;
        modSlots[0][3]=fakeShopMenu[27]=fakeShopMenu[30]=source[7]=0;
        // Hidden shop entries mean the raw selection is not the visible
        // ordinal. E0 stays zero throughout navigation on this screen.
        testIconless=true;
        clearCaches();
        U64 context[11]{}, rootNode[7]{}, tabNode[7]{}, tabs[3]{};
        U64 rootArray[7]{0,2,8}, tabArray[18]{0,13,8}, tabInfo[4]{0,0xBAEE5C2400000000ULL};
        U64 tabOrder[6]{0,2,4,0,0,1ULL<<32};
        U64 nodes[3][7]{}, info[3][4]{};
        owner[3]=reinterpret_cast<U64>(context);
        source[7]=reinterpret_cast<U64>(delegate);
        fakeShopMenu[27]=1;
        fakeShopMenu[30]=11;
        context[3]=reinterpret_cast<U64>(rootNode);
        context[6]=reinterpret_cast<U64>(tabs);
        tabs[1]=reinterpret_cast<U64>(tabOrder);
        tabs[2]=2;
        rootNode[3]=reinterpret_cast<U64>(rootArray);
        rootArray[5]=reinterpret_cast<U64>(tabNode);
        tabNode[2]=reinterpret_cast<U64>(tabInfo);
        tabNode[3]=reinterpret_cast<U64>(tabArray);
        for (int i=0;i<3;++i) {
            nodes[i][1]=0x782D43DB;
            nodes[i][2]=reinterpret_cast<U64>(info[i]);
            info[i][1]=101+i;
        }
        U64 cachedItems[8]{0,1,24,0,0,3003};
        nodes[0][4]=reinterpret_cast<U64>(cachedItems);
        tabArray[5+4]=reinterpret_cast<U64>(nodes[0]);
        tabArray[5+12]=reinterpret_cast<U64>(nodes[1]);
        tabArray[5+9]=reinterpret_cast<U64>(nodes[2]);
        ctrl[5]=0xFFFFFFFF00000049ULL;
        ctrl[6]=0;
        context[4]=4ULL<<32;
        bars[3].baseVal=bars[3].targetVal;
        step(800); step(900);
        CHECK(parts::focus.key==101 && bars[1].delta==0.3f && !bars[2].delta);
        bars[1].delta=bars[3].delta=0;
        bars[1].compState=-1;
        bars[1].baseVal=bars[1].targetVal;
        step(901); step(960); // engine repopulated the same rows
        CHECK(bars[1].delta==0.3f);
        bars[1].showPot=0; // unrelated UI write must not pin the old arrow
        context[4]=12ULL<<32;
        step(970);
        CHECK(!bars[1].delta && !bars[1].showPot);
        step(1030);
        CHECK(parts::focus.key==102 && bars[2].delta==0.1f && !bars[1].delta);
        StatBarData relocated=bars[2];
        wrappers[2][1]=reinterpret_cast<U64>(&relocated);
        step(1040); step(1100);
        CHECK(relocated.delta==0.1f);
        context[4]=4ULL<<32;
        step(1110);
        CHECK(!relocated.delta);
        context[4]=9ULL<<32;
        step(1120); step(1200);
        CHECK(!relocated.delta && !bars[1].delta);
        context[4]=4ULL<<32;
        step(1210); step(1300);
        CHECK(bars[1].delta==0.3f);
        context[4]|=1; // Cosmetics
        step(1310);
        CHECK(!parts::focus.panel && !bars[1].delta);
        bars[1].showPot=1;
        bars[2]=relocated;
        wrappers[2][1]=p.bars[2];
        fakeShopMenu[27]=fakeShopMenu[30]=source[7]=0;
        testIconless=false;
        compareMag=useTreeApi=useLinkedItems=extendedMag=false;
        installedTitle=0x1E275158u;
        clearCaches();
    }
    tile[1]=joaat32_ci("shop_item");
    refresh(standard,standard);
    CHECK(!header.active && !bars[0].delta);
    tile[1]=0xC82F332Cu;
    refresh(standard,standard);
    CHECK(header.owned());
    modSlots[2][3]=1;
    nextShopCheck=0;
    tick(api,hooks_panel::writeBarComparison); // no row event at all
    CHECK(!header.active && !bars[0].delta && bars[0].compState==-1);
    modSlots[2][3]=0;
    refresh(standard,standard);
    wrappers[0][2]=0x3CDA1865;
    compareMag.store(true);
    panel[1] = 1ULL << 32;
    wrappers[0][1] = p.magRow;
    observeModel(1003);
    observeMagText(row[4], 17);
    StatBarData textRow{};
    textRow.labelHash = GameHash::kMagSize;
    observeRow(p.magRow, textRow);
    tick(api, hooks_panel::writeBarComparison);
    CHECK(magazine.mode==Mode::Catalog && row[8]==weapon_layout::down);
    CHECK(row[5]==number(GameHash::kMagFormat,1));
    clearMag(ptr);
    clearHeader(ptr);
    testTiles(fakeShopMenu);
    // Same four bars, but the installed magazine changes capacity 8 -> 15.
    U64 ctrl[28]{};
    const auto controller = reinterpret_cast<U64>(ctrl);
    ctrl[1] = ptr;
    ctrl[0x88/8] = pistol;
    writeVal<HandleBytes>(controller + 0x8C, {15});
    Array ratings{0,4,4,4,{}, {45,32,55,64}};
    ctrl[3] = ctrl[4] = reinterpret_cast<U64>(&ratings);
    row[4] = p.magText;
    extendedMag = useTreeApi = true;
    observeClip(controller + 0x8C, 8, 42);
    observeMagText(row[4], 8);
    observeRow(p.magRow, textRow);
    tick(api, hooks_panel::writeBarComparison);
    CHECK(magazine.mode==Mode::Catalog);
    CHECK(row[4]==number(GameHash::kMagFormat,15) && row[5]==number(GameHash::kMagFormat,3));
    CHECK(row[8]==weapon_layout::down && header.owned()); // 15 vs equipped 18
    equippedId=10;
    installedTitle=0xB66998BCu;
    loadout.nextCheck=0;
    tick(api,hooks_panel::writeBarComparison);
    CHECK(header.owned() && row[4]==number(GameHash::kMagFormat,15));
    CHECK(row[8]==weapon_layout::up && row[5]==number(GameHash::kMagFormat,5)); // 15 vs 10
    equippedId=0;
    loadout.nextCheck=0;
    tick(api,hooks_panel::writeBarComparison);
    CHECK(!header.active && row[4]==number(GameHash::kMagFormat,15) && !row[8] && !row[5]);
    // Same physical row. The second weapon becomes equipped, the workbench
    // owns the 10-round preview, then the cartridge count changes on return.
    ctrl[0x88/8]=fairview;
    writeVal<HandleBytes>(controller+0x8C,{10});
    const auto visit=[&](int count,U32 title) {
        installedTitle=title;
        row[4]=number(GameHash::kMagFormat,count);
        observeClip(controller+0x8C,count,42);
        observeMagText(row[4],count);
        observeRow(p.magRow,textRow);
        tick(api,hooks_panel::writeBarComparison);
    };
    equippedId=10;
    visit(7,0x4576698Du);
    CHECK(!magazine.row && !row[8] && !row[5]);

    ctrl[0x28/8]=64;
    modSlots[2][3]=1;
    visit(7,0xB66998BCu);
    CHECK(!magazine.row && !row[8] && !row[5] && !header.active);
    ctrl[0x28/8]=0;
    modSlots[2][3]=0;
    visit(10,0xB66998BCu);
    CHECK(row[4]==number(GameHash::kMagFormat,10) && !row[5] && !row[8] && !header.active);
    ctrl[0x88/8]=pistol;
    writeVal<HandleBytes>(controller+0x8C,{15});
    visit(8,0x1E275158u);
    CHECK(row[4]==number(GameHash::kMagFormat,15) && row[5]==number(GameHash::kMagFormat,5));
    CHECK(row[8]==weapon_layout::up && header.owned());
    equippedId=7;
    CHECK(!installedMag(n,42,{7},pistol)); // another model
    useTreeApi=false;
    CHECK(installedMag(n,42,{15},pistol)==8); // only stock in modifier list
    extendedMag=false;
    CHECK(!installedMag(n,42,{15},pistol)); // no tagged magazine
    onShopFocusChange(false);
    tick(api,hooks_panel::writeBarComparison);
    CHECK(!magazine.row && !row[5] && !row[8]);
    row[4]=p.magText;
    observeClip(controller + 0x8C, 8, 42);
    observeMagText(row[4], 8);
    observeRow(p.magRow, textRow);
    observeModel(pistol); // unmodified copy of the same model in the catalog
    observeMagText(row[4], 8);
    observeRow(p.magRow, textRow);
    CHECK(!pending.clip.panel && pending.item.model == pistol);
    tick(api, hooks_panel::writeBarComparison);
    CHECK(magazine.mode==Mode::Catalog);
    clearMag(ptr);
    clearHeader(ptr);
    g_state.shopMenuPtr.store(0);

    // Test moved wheel object + wheelField mirrors root+0x118 instead of blindly forcing wheelOpen=true (P1-2)
    U64 oldRoot[64]{0x7890}, newRoot[64]{0x7890}, slotList[3]{0,0,8};
    const auto newPtr = reinterpret_cast<U64>(newRoot);
    newRoot[0x168/8] = ptr;
    newRoot[0x20/8] = reinterpret_cast<U64>(slotList);
    newRoot[0x118/8] = 0; // wheel is CLOSED
    const auto previous = wheel.load();
    bindWheel(reinterpret_cast<U64>(oldRoot));
    wheelField(newPtr + 0x162);
    CHECK(wheel.load() == newPtr && !wheelOpen.load());
    newRoot[0x118/8] = 1; // wheel is OPEN
    wheelField(newPtr + 0x118);
    CHECK(wheelOpen.load());
    bindWheel(previous);
    g_state.shopMenuOpen.store(false);
    g_state.shopStatPanelPtr.store(0);
    bindShopPanel(0);
}

void testWheelPanel(const vise_host_api_v1* api) {
    U64 root[64]{0x7890}, panel[36]{0x1111,0,0xFFFFFFFF00000002ULL};
    U64 slots[8][18]{}, slotWrappers[8][2]{}, rowWrappers[4][3]{};
    struct List {
        U64 type{}, array{}, size{};
        U64 header{};
        U32 len{}, cap{}, stride{8}, reserved[5]{};
        U64 refs[8]{};
    } rows, items;
    static_assert(offsetof(List,refs) - offsetof(List, header) == 0x28);
    rows.array = reinterpret_cast<U64>(&rows.header);
    items.array = reinterpret_cast<U64>(&items.header);
    rows.size = rows.len = 4;
    items.size = items.len = 8;
    const auto ptr = reinterpret_cast<U64>(root);
    root[0x168/8] = reinterpret_cast<U64>(panel);
    panel[0x98/8] = reinterpret_cast<U64>(&rows);
    root[0x20/8] = reinterpret_cast<U64>(&items);
    root[0x108/8] = 1;
    writeVal<unsigned char>(ptr+0x162,1);
    root[0x118/8] = 1;
    for (unsigned i = 0; i < 8; ++i) {
        items.refs[i] = reinterpret_cast<U64>(slotWrappers[i]);
        slotWrappers[i][1] = reinterpret_cast<U64>(slots[i]);
        slots[i][1] = U64(i) << 32;
        slots[i][0x10/8] = 0x11110000ULL + i;
        slots[i][0x70/8] = (10ULL << 32) + 1;
        if (i != 0) writeVal<unsigned char>(slotWrappers[i][1]+0x1F,1);
    }
    // Trunk empty "+" slot 4: empty==0, total==17 (>1), slotIndex==0, texture==kEmptyTrunkIcon!
    writeVal<unsigned char>(slotWrappers[4][1]+0x1F, 0);
    slots[4][0x10/8] = kEmptyTrunkIcon;
    slots[4][0x70/8] = (17ULL << 32) + 0;

    // P1-7: Unfocused non-scrollable slot 6 (total==1, index==0, non-empty texture, empty==0) MUST NOT be emptyAtOpen!
    writeVal<unsigned char>(slotWrappers[6][1]+0x1F, 0);
    slots[6][0x10/8] = 0x55550006ULL;
    slots[6][0x70/8] = (1ULL << 32) + 0;

    StatBarData bars[4]{};
    for (unsigned i = 0; i < 4; ++i) {
        rows.refs[i] = reinterpret_cast<U64>(rowWrappers[i]);
        rowWrappers[i][1] = reinterpret_cast<U64>(&bars[i]);
        bars[i].labelHash = labels[i];
        bars[i].maxVal = 10;
        bars[i].showBar = 1;
        bars[i].compState = -1;
    }
    auto select = [&](int slot, int index, HandleBytes id, float value) {
        writeVal<int>(ptr+0xFC,slot);
        root[0x110/8] = (2ULL << 32) + 1;
        slots[slot][0x70/8] = (10ULL << 32) + index;
        observeModel(index == 1 ? 1001 : 1003);
        observeEquipped(reinterpret_cast<U64>(&id), id[0]==7);
        for (auto& b : bars) {
            b.value = b.targetVal = b.baseVal = value;
            observeRow(reinterpret_cast<U64>(&b), b);
        }
        tick(api, captureBar);
    };
    const auto before = writes;
    bindWheel(ptr);
    showHeader.store(true);
    lb = true;
    tick(api, captureBar);
    lb = false;
    onGround = false;
    select(0,1,{},5.f);
    CHECK(session.sampled && session.slots[0].guid[0] == 7 && writes == before);
    CHECK(session.slots[4].emptyAtOpen && session.slots[4].visited);
    CHECK(!session.slots[6].emptyAtOpen); // P1-7 verified!
    const int allocsBeforeScroll = labelAllocs;
    select(0,2,{},6.f);
    CHECK(header.owned() && (written == Stats{10,10,10,10}) && labelAllocs == allocsBeforeScroll + 1);
    select(0,3,{9},4.f);
    CHECK(header.owned() && (written == Stats{-10,-10,-10,-10}) && labelAllocs == allocsBeforeScroll + 1);
    select(0,1,{},5.f);
    CHECK(!header.owned() && writes == before+8);
    // Trunk empty "+" slot 4 MUST NOT compare even when scrolled to 1/17!
    slots[4][0x10/8] = 0x2222ULL;
    select(4,1,{7},6.f);
    CHECK(!header.owned() && writes == before+8);
    writeVal<unsigned char>(slotWrappers[1][1]+0x1F,0);
    select(1,2,{8},4.f);
    CHECK(!header.owned() && writes == before+8);
    onGround = true;
    select(0,2,{},6.f);
    CHECK(!header.owned() && writes == before+8);

    // P1-1: Moving wheel cursor to non-firearm slot (slot 2) clears active header even without firearm rows!
    onGround = false;
    select(0,2,{},6.f);
    CHECK(header.owned() && session.active);
    writeVal<int>(ptr+0xFC, 2);
    tick(api, captureBar);
    CHECK(!header.active && panel[10] == 0);

    // Closing both visibility signals clears the header even over slot 0.
    select(0,2,{},6.f);
    CHECK(header.owned() && session.active && session.sawShow);
    root[0x118/8] = 0;
    writeVal<unsigned char>(ptr+0x162,0);
    wheelField(ptr+0x118);
    CHECK(!wheelOpen.load());
    tick(api, captureBar);
    CHECK(!session.active && !header.active && !wheelOpen.load());
    root[0x118/8] = 1;
    writeVal<unsigned char>(ptr+0x162, 1);

    // Logged trunk sequence: LB tap, delayed vis=1 while show stays 0,
    // LT/RT and return to the opening weapon. Preserve one inventory snapshot.
    root[0x118/8]=0;
    writeVal<unsigned char>(ptr+0x162,0);
    slots[0][0x70/8]=(10ULL<<32)+1;
    lb=true;
    tick(api,captureBar);
    const int opened=snapshots;
    lb=false;
    tick(api,captureBar);
    CHECK(session.active && !session.sawShow);
    writeVal<unsigned char>(ptr+0x162,1);
    select(0,1,{7},5.f);
    CHECK(session.sampled && session.active && wheelOpen.load());
    const auto atOpen=session.slots[0].guid;
    select(0,2,{8},6.f);
    CHECK(header.owned() && session.slots[0].guid==atOpen);
    select(0,3,{9},7.f);
    CHECK(header.owned() && snapshots==opened);
    select(0,1,{7},5.f);
    CHECK(!header.active);
    writeVal<unsigned char>(ptr+0x162,0);
    tick(api,captureBar);
    CHECK(!session.active && !wheelOpen.load());
    writeVal<unsigned char>(ptr+0x162,1);
    root[0x118/8]=1;

    // Longarm slot 4 bound from attach point 9 in freezeSlots!
    initial = {};
    auto& longGun = initial.guns[0];
    initial.count = 1;
    longGun.guid = {11};
    longGun.model = 2001;
    longGun.kind = Class::Long;
    longGun.firearm = longGun.equipped = longGun.valid = true;
    longGun.stats = {15, 84, 54, 67};
    longGun.name = {123, 456};
    initial.attached[9] = longGun.guid;
    slots[4][0x10/8] = 0x40EA16FC1E663A24ULL;
    slots[4][0x70/8] = (12ULL << 32) + 1;
    writeVal<unsigned char>(slotWrappers[4][1]+0x1F, 0);
    session.begin(initial);
    freezeSlots(ptr);
    CHECK(!session.slots[4].emptyAtOpen && session.slots[4].guid == longGun.guid);

    // Replay W5 1/10 -> 6/10 shortarm sequence
    initial = {};
    auto& smg = initial.guns[0];
    initial.count = 1;
    smg.guid = {7};
    smg.model = 0x3B209582;
    smg.kind = Class::Short;
    smg.mag = 30;
    smg.firearm = smg.equipped = smg.valid = true;
    smg.stats = {42,38,73,40};
    smg.name = {123, 456};
    initial.attached[3] = smg.guid;
    session.begin(initial);
    writeVal<int>(ptr+0xFC,1);
    slots[1][0x10/8] = 0x3B4B26E757C11C38ULL;
    slots[1][0x70/8] = (10ULL << 32) + 1;
    root[0x110/8] = (2ULL << 32) + 1;
    freezeSlots(ptr);
    CHECK(session.slots[1].guid == smg.guid);
    constexpr Stats sequence[]{{42,38,73,40}, {25,50,90,41}, {40,48,78,41},
                               {55,55,70,43}, {42,48,60,39}, {42,45,77,48}};
    constexpr U32 models[]{0x3B209582,0xB0942FB7,0x5875B5DC,0x63701876,0x817F229B,0xB46F4EFE};
    const int allocsBeforeSeq = labelAllocs;
    for (int i : {0,1,2,3,4,5,0}) {
        slots[1][0x70/8] = (10ULL << 32) + i + 1;
        observeModel(models[i]);
        for (unsigned j = 0; j < 4; ++j) {
            auto& b = bars[j];
            b.compState = -1;
            b.delta = 0;
            b.value = b.baseVal = b.targetVal = sequence[i][j]/10.f;
            observeRow(rowWrappers[j][1], b);
        }
        tick(api, hooks_panel::writeBarComparison);
        CHECK(header.owned() == (i != 0));
        for (unsigned j = 0; j < 4; ++j) {
            const auto delta = sequence[i][j]-sequence[0][j];
            CHECK(bars[j].delta == delta/10.f);
            CHECK(bars[j].compState == (delta > 0 ? 0 : delta < 0 ? 1 : -1));
        }
    }
    CHECK(labelAllocs == allocsBeforeSeq + 1);

    // Reusing an R3 row must not leave the previous delta.
    panel[1] = 1ULL << 32;
    rowWrappers[0][2]=0x3CDA1865;
    U64 text[10]{0x1234,GameHash::kMagSize,0,0,0x111111,0,1};
    rowWrappers[0][1] = reinterpret_cast<U64>(text);
    StatBarData mag{};
    mag.labelHash = GameHash::kMagSize;
    auto page2 = [&](int index, int shown) {
        slots[1][0x70/8] = (10ULL << 32) + index;
        observeModel(index == 7 ? 0x29EB8AE0 : 0xA96D4140);
        observeMagText(text[4], shown);
        observeRow(rowWrappers[0][1], mag);
        tick(api, hooks_panel::writeBarComparison);
        CHECK(header.owned() && magazine.mode==Mode::Wheel);
    };
    page2(7,7);
    CHECK(text[8]==weapon_layout::down && text[5]==number(GameHash::kMagFormat,23));
    page2(8,6);
    CHECK(text[8]==weapon_layout::down && text[5]==number(GameHash::kMagFormat,24));
    clearMag(reinterpret_cast<U64>(panel));
    CHECK(!text[8] && !text[5] && text[4]==0x111111);
    clearHeader(reinterpret_cast<U64>(panel));
    unbindWheel(ptr);
}

void testTwoLevelTreeAndPresets(const vise_host_api_v1* api) {
    // Presets only validate the selected model.
    static_assert(stockPresetForModel(0x3B209582u) == joaat32_ci("weaponpreset_smg_tactical_standard"));
    static_assert(stockPresetForModel(0xA4C51AAEu) == 0x43530BB0u);
    static_assert(stockPresetForModel(joaat32_ci("weaponspec_pistol_military_default")) ==
                  joaat32_ci("weaponpreset_pistol_military_standard"));
    // P0-1: Real 2-level GTA VI inventory hierarchy (weaponGuid -> receiver -> attachments) + 0x0AAC99DD4E228B5E
    clearCaches();
    useTreeApi = true;
    effectNativeCalls = 0;
    Natives n{api};
    // Base 2001 = {98,50,60,2} + receiver 4001 {0,0,0,0} + installed 3002 {+6,+5,-7,-4} + installed 3003 {0,+2,0,+1}
    // Unequipped 3001 {-30,-30,-30,-30} MUST be ignored!
    // Expected clamped = {100, 57, 53, 0} (note: 2 - 4 + 1 = -1 -> clamped 0).
    const auto g1 = inspectGun(n, 42, {11}, 9);
    CHECK(g1.valid && g1.kind == Class::Long && (g1.stats == Stats{100, 57, 53, 0}));
    const int callsFirst = effectNativeCalls;
    CHECK(callsFirst == 4); // base 2001 + receiver 4001 + installed 3002 + installed 3003 (NEVER unequipped 3001!)
    // Second inspection hits EffectCache & ModelMetaCache: ZERO extra ITEMDATABASE effect calls!
    const auto g2 = inspectGun(n, 42, {11}, 9);
    CHECK(g2.valid && g2.stats == g1.stats && effectNativeCalls == callsFirst);
    useTreeApi = false;
    clearCaches();
}
}

int main() {
    vise_host_api_v1 api{};
    api.log = capture;
    api.invoke_native = fake;
    g_state.hostApi.store(&api);
    // Verify zero log spam when debugLogEnabled == false
    g_state.debugLogEnabled.store(false);
    start(true, true);
    CHECK(kDeveloperBuild ? output.find("natives=1 clipHook=1 focusHook=0") != std::string::npos : output.empty());
    output.clear();
    compareWheel.store(true);
    U64 root[64]{}, panel[32]{}, list[3]{}, wrapper[2]{};
    Array items{};
    items.stride = 8;
    items.length = 1;
    list[1] = reinterpret_cast<U64>(&items);
    list[2] = 1;
    panel[0x98/8] = reinterpret_cast<U64>(list);
    const U64 panelPtr = reinterpret_cast<U64>(panel);
    root[0x168/8] = panelPtr;
    const auto rootPtr = reinterpret_cast<U64>(root);
    bindWheel(rootPtr);
    lb = true;
    tick(&api);
    CHECK(output.empty()); // Zero log spam when debug_log is off!
    CHECK(initial.count == 1 && initial.guns[0].valid);
    CHECK(initial.guns[0].equipped && initial.hand == initial.guns[0].guid);

    // Enable debug log to verify diagnostic assertions
    g_state.debugLogEnabled.store(true);
    Natives checkModel{&api};
    auto other = inspectGun(checkModel, 42, {8}, 3);
    CHECK(initial.guns[0].model == 1001 && other.model == 1003);
    CHECK(initial.guns[0].kind == Class::Short && other.kind == Class::Short);
    CHECK((initial.guns[0].stats == Stats{100,55,53,0}));

    StatBarData bars[4]{};
    const U64 item = reinterpret_cast<U64>(wrapper);
    std::memcpy(items.data, &item, 8);
    wrapper[1] = reinterpret_cast<U64>(bars);
    CHECK(listItem(reinterpret_cast<U64>(list), 1) == 0);
    CHECK(listItem(reinterpret_cast<U64>(list), 0) == wrapper[1]);
    for (unsigned i = 0; i < 4; ++i) {
        auto& b = bars[i];
        b.labelHash = labels[i];
        b.maxVal = 10;
        b.targetVal = initial.guns[0].stats[i] / 10.f;
        b.compState = -1;
        observeRow(reinterpret_cast<U64>(&b), b);
    }
    bars[2].compState = 1;
    bars[2].delta = -0.7f;
    const auto unchanged = bars[2];
    root[0x118/8] = 1;
    wheelField(rootPtr + 0xFC);
    tick(&api);
    CHECK(snapshots == 1);
    if (kDeveloperBuild) {
        CHECK(output.find("src=wheel") != std::string::npos);
        CHECK(output.find("ground=1") != std::string::npos);
        CHECK(output.find("mask=F vanilla=1 matches=1") != std::string::npos);
    }
    CHECK(std::memcmp(&bars[2], &unchanged, sizeof(unchanged)) == 0);

    lb = false;
    tick(&api);
    CHECK(initial.count == 1);
    CHECK(kDeveloperBuild || output.empty());
    testTwoLevelTreeAndPresets(&api);
    // Restore initial gun for shop test
    lb = true;
    tick(&api);
    lb = false;
    testShop(&api);
    testWheel();
    testWheelPanel(&api);
    ids.length = 65;
    Keys keys{};
    CHECK(!keys.copy(reinterpret_cast<U64>(&ids)));
    CHECK(indexOf(labels, GameHash::kStatSpeed) < 0);
    configured.store(false);
    lb = true;
    tick(&api);
    unbindWheel(rootPtr);
    CHECK(!wheel.load());
    CHECK(kDeveloperBuild || output.empty());
    stop();
    std::puts("Inventory, wheel, shop, thumbnails, magazine components and R3 comparisons passed");
}
