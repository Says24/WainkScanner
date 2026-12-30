// Exercise the real camera, UI and vehicle hooks against local test objects.
#include "../native/ws_hooks_lists.hpp"
#include "../native/ws_hooks_waink.hpp"
#include <cstdlib>

using namespace ws;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
struct Camera {
    std::uint64_t type = 0x12340000;
    std::uint8_t padding[0x28]{};
    std::uint8_t visible{};
    std::uint8_t reserved[0x7B]{};
    float progress{};
    std::uint32_t state{};
};
static_assert(offsetof(Camera, visible) == 0x30);
static_assert(offsetof(Camera, progress) == 0xAC && offsetof(Camera, state) == 0xB0);
int completions{};
void VISE_CALL capture(void*, vise_log_level_t, vise_str_view_t msg) {
    if (std::string_view(msg.data, msg.len).find("scan progress=100%") != std::string_view::npos)
        ++completions;
}
void registered(std::uint32_t, const std::uint64_t*) {}
void unregistered(const std::uint64_t*) {}
void notified(std::uint64_t, std::uint64_t, const std::uint32_t*, std::uint32_t) {}
void seated(Call* c) { *c->result = 1; }
void byHash(Call*) {}

void collapsed(Call* c) { *c->result = 0; }

void shopPages() {
    g_state.reset();
    g_state.shopMenuOpen = true;
    hooks_scooter::slots[3].original = reinterpret_cast<void*>(collapsed);
    hooks_scooter::slots[4].original = reinterpret_cast<void*>(byHash);
    for (bool enabled : {false, true}) {
        g_state.cfg.enabled = enabled;
        hooks_scooter::g_shopSkipState = 0;
        std::uint64_t args[]{0}, result{};
        Call context{args, &result, 0};
        hooks_scooter::onGetStatPanelExpanded(&context);
        CHECK(result == std::uint64_t(enabled));
        hooks_scooter::onSetStatPanelExpanded(&context);
        CHECK(args[0] == std::uint64_t(enabled));
        CHECK(hooks_scooter::g_shopSkipState == int(enabled));
    }
    hooks_scooter::g_shopSkipState = 0;
}

void shopSelection() {
    g_state.reset();
    std::uint64_t shop[40]{0x12340000}, panel[32]{0x34560000,0,2}, list[32]{};
    shop[0x108/8] = reinterpret_cast<std::uint64_t>(panel);
    shop[0xF8/8] = reinterpret_cast<std::uint64_t>(list);
    const auto ptr = reinterpret_cast<std::uint64_t>(shop);
    hooks_lists::onDbRegister(GameHash::kShopControllerMenu, &ptr);
    const auto generation = weapons::shopSelection.load();
    std::uint64_t args[]{GameHash::kShopControllerMenu, ptr + 0x100};
    Call event{args, nullptr, 0};
    hooks_lists::onNotifyByHash(&event);
    CHECK(weapons::shopSelection.load() == generation && !hooks_lists::g_lists.shopFocusArmed);
    CHECK(g_state.shopListPanelPtr.load() == shop[0xF8/8]);
    // Before focus moves, the game can relocate the menu and panel together.
    std::uint64_t moved[80]{shop[0]};
    const auto next=reinterpret_cast<std::uint64_t>(moved);
    moved[40]=panel[0];
    moved[0x108/8]=next+320;
    weapons::panelDistance=320;
    CHECK(weapons::currentMenu(ptr,next+320)==next && g_state.shopMenuPtr==next);
    CHECK(!weapons::currentMenu(next,next+328));
    hooks_lists::onNotifyByHash(&event);
    CHECK(g_state.shopMenuPtr==ptr && weapons::shopSelection.load()==generation);
    moved[0xF8/8]=shop[0xF8/8];
    weapons::panelDistance=0;
    const std::uint32_t script=GameHash::kUiNotifyScriptChangeType;
    for (unsigned off : {0xE4u,0xE5u})
        hooks_panel::onNotifyFieldChangedCore(0,next+off,&script,2);
    CHECK(g_state.shopMenuPtr==next && weapons::liveShopPanel==next+320);
    shop[0xE0/8] = 6;
    args[1] = ptr + 0xE0;
    hooks_lists::onNotifyByHash(&event);
    CHECK(weapons::shopSelection.load() == generation + 1 && hooks_lists::g_lists.shopFocusIdx == 6);
    hooks_lists::onDbUnregister(&ptr);
    CHECK(!g_state.shopMenuOpen.load());
}

void notify(Camera& camera, std::uint8_t visible) {
    camera.visible = visible;
    const std::uint32_t script = GameHash::kUiNotifyScriptChangeType;
    hooks_panel::onNotifyFieldChangedCore(0, reinterpret_cast<std::uint64_t>(&camera.visible), &script, 2);
}

bool vehicleCheck() {
    std::uint64_t args[]{1, 0, 0, 0, 1};
    std::uint64_t result{};
    Call call{args, &result, 0};
    hooks_waink::onIsInVehicle(&call);
    return result != 0;
}

void scan(bool closeOnResult) {
    g_state.reset();
    g_state.debugLogEnabled = true;
    completions = 0;
    g_state.base.playerPed[0] = 1;
    g_state.base.currentVeh[0] = 2;
    Camera camera;
    const auto ptr = reinterpret_cast<std::uint64_t>(&camera);
    hooks_lists::onDbRegister(GameHash::kUiCameraApp, &ptr);
    CHECK(vehicleCheck());
    notify(camera, 1);
    CHECK(g_state.cameraAppOpen && !vehicleCheck());
    CHECK(g_state.qCount == 1);
    g_state.incarScanIntent = true;

    // At 100% the VM hides the viewfinder before processing the result.
    // Simulate compaction between notifications, then the script's next vehicle check.
    Camera moved = camera;
    notify(moved, 0);
    const auto movedPtr = reinterpret_cast<std::uint64_t>(&moved);
    CHECK(g_state.cameraAppPtr == movedPtr);
    CHECK(g_state.cameraAppOpen && g_state.incarScanIntent && !vehicleCheck());
    CHECK(g_state.qCount == 1);
    CHECK(completions == 0);
    moved.progress = 1.0f;
    moved.state = 2;
    const std::uint32_t script = GameHash::kUiNotifyScriptChangeType;
    hooks_panel::onNotifyFieldChangedCore(0, reinterpret_cast<std::uint64_t>(&moved.state), &script, 2);
    CHECK(completions == int(kDeveloperBuild) && g_state.qCount == 1 && !vehicleCheck());
    if (!closeOnResult) {
        notify(moved, 1);
        CHECK(g_state.qCount == 1 && !vehicleCheck());
        notify(moved, 0);
        CHECK(g_state.qCount == 1 && !vehicleCheck());
        notify(moved, 1);
    }

    // Either the wrapper or the camera object can unregister first.
    struct Wrapper { std::uint64_t type; std::uint32_t pad, hash; };
    Wrapper wrapper{0x56780000, 0, GameHash::kCellphoneCamera};
    const auto wrapPtr = reinterpret_cast<std::uint64_t>(&wrapper);
    hooks_lists::onDbUnregister(closeOnResult ? &wrapPtr : &movedPtr);
    CHECK(!g_state.cameraAppOpen && !g_state.incarScanIntent && vehicleCheck());
    hooks_lists::onDbUnregister(closeOnResult ? &movedPtr : &wrapPtr);
    CHECK(g_state.qCount == 2);
    CHECK(std::strstr(g_state.queue[0].payload, "\"open\":true"));
    CHECK(std::strstr(g_state.queue[1].payload, "\"open\":false"));
}
}

int main() {
    vise_host_api_v1 api{};
    api.log = capture;
    g_state.hostApi.store(&api);
    hooks_lists::slots[0].original = reinterpret_cast<void*>(registered);
    hooks_lists::slots[1].original = reinterpret_cast<void*>(unregistered);
    hooks_lists::slots[2].original = reinterpret_cast<void*>(byHash);
    hooks_panel::slots[1].original = reinterpret_cast<void*>(notified);
    hooks_waink::slots[3].original = reinterpret_cast<void*>(seated);
    scan(true);
    scan(false);
    shopPages();
    shopSelection();
    g_state.hostApi.store(nullptr);
    std::puts("PASS: completion, second scan, camera relocation, both close orders");
}
