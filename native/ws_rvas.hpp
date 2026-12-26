#pragma once
#include <array>
#include <cstdint>

namespace ws {

constexpr std::uint32_t joaat32_ci(const char* s) {
    std::uint32_t h = 0;
    while (*s) {
        char c = *s++;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        h += static_cast<std::uint8_t>(c);
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

// Binary-verified build 1.0.2.1 RVAs and 8-byte prologues.
struct Rvas1021 {
    // WAiNK stat unlock & in-vehicle camera/scanner
    static constexpr std::uint64_t kGetHasPlayerTaggedVehicle       = 0x044FF800ULL;
    static constexpr std::uint64_t kPedIsInAnyVehicle               = 0x04BF5E90ULL;
    static constexpr std::uint64_t kMobileCanUsePhone               = 0x04C12660ULL;
    static constexpr std::uint64_t kMobileCanUsePhoneCamera         = 0x04C126C0ULL;
    static constexpr std::uint64_t kPlayerGetFocusEntity            = 0x04500AF0ULL;

    // UI DataBinding, events & stat_info_panel
    // Note: Script-wrapper entries (0x037589B0, 0x044CC9A0, 0x044CCEE0, 0x044CE460) are detoured by
    // VISE's own game-ui subsystem, so we hook their clean inner C++ engine functions directly.
    static constexpr std::uint64_t kDatabindingRegisterObj          = 0x059D4340ULL; // inner of 0x044CCEE0
    static constexpr std::uint64_t kDatabindingUnregisterObj        = 0x01A1B1C0ULL; // inner of 0x044CE460
    static constexpr std::uint64_t kUiEventsNotifyFieldChanged      = 0x01517F10ULL; // inner of 0x044CC9A0 (callable directly)
    static constexpr std::uint64_t kUiEventsNotifyFieldChangedCore  = 0x01517F60ULL; // core callee of 0x01517F10 (avoids ViceGarage 0x01517F10 collision)
    static constexpr std::uint64_t kUiEventsNotifyFieldChangedHash  = 0x044CC950ULL;
    static constexpr std::uint64_t kHudCreateLocalizedText          = 0x03758AE0ULL; // inner of 0x037589B0

    // Vehicle item observers (Pay 'n' Spray Stored Vehicles tab 0x79EE712B)
    static constexpr std::uint64_t kVehGetModelFromItem             = 0x04A86CA0ULL;
    static constexpr std::uint64_t kVehGetItemVariant               = 0x04A83D10ULL;

    // Vehicle HUD meters (SP_Vehicle_Icons_Idle & engine-off readings)
    static constexpr std::uint64_t kUiAnimIntDictGetAnim            = 0x0234E6E0ULL;
    static constexpr std::uint64_t kVehHudUpdateEngine              = 0x003896E0ULL;
    static constexpr std::uint64_t kVehHudUpdateBoost               = 0x00389C20ULL;
    static constexpr std::uint64_t kVehHudUpdateFuel                = 0x00389DD0ULL;

    // Verified 8-byte prologues (build 1.0.2.1)
    static constexpr std::array<std::uint8_t, 8> kPrologueGetHasPlayerTaggedVehicle{
        0x56, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x79, 0x10};
    static constexpr std::array<std::uint8_t, 8> kProloguePedIsInAnyVehicle{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueMobileCanUsePhone{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueMobileCanUsePhoneCamera{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kProloguePlayerGetFocusEntity{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};

    static constexpr std::array<std::uint8_t, 8> kPrologueDatabindingRegisterObj{
        0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48};
    static constexpr std::array<std::uint8_t, 8> kPrologueDatabindingUnregisterObj{
        0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57};
    static constexpr std::array<std::uint8_t, 8> kPrologueUiEventsNotifyFieldChangedCore{
        0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53};
    static constexpr std::array<std::uint8_t, 8> kPrologueUiEventsNotifyFieldChangedHash{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueHudCreateLocalizedText{
        0x48, 0x83, 0xEC, 0x28, 0x4C, 0x89, 0x4C, 0x24};

    static constexpr std::array<std::uint8_t, 8> kPrologueVehGetModelFromItem{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueVehGetItemVariant{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};

    static constexpr std::array<std::uint8_t, 8> kPrologueUiAnimIntDictGetAnim{
        0x56, 0xC7, 0x02, 0x00, 0x00, 0x00, 0x00, 0x48};
    static constexpr std::array<std::uint8_t, 8> kPrologueVehHudUpdateEngine{
        0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57};
    static constexpr std::array<std::uint8_t, 8> kPrologueVehHudUpdateBoost{
        0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48};
    static constexpr std::array<std::uint8_t, 8> kPrologueVehHudUpdateFuel{
        0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53};
};

// Verified 64-bit native hashes for invoke_native on script tick
struct NativeHash {
    static constexpr std::uint64_t kUiEventsNotifyFieldChanged     = 0x635B9DBEC306DF1DULL;
    static constexpr std::uint64_t kVehQueryBaseRatings            = 0xC2CD1FDE5F355294ULL;
    static constexpr std::uint64_t kVehGetManufacturerTexFromModel = 0x925CCED065F1D275ULL;
    static constexpr std::uint64_t kVehGetModelSeats               = 0x00C5E83C65A878C9ULL;
    static constexpr std::uint64_t kVehGetYearFromModel            = 0xE88BDD93351703EBULL;
    static constexpr std::uint64_t kVehGetMarketSegmentFromModel   = 0x8EA42ED715E314E3ULL;
    static constexpr std::uint64_t kVehGetAllModelTags             = 0x9069370E191C5863ULL;
    static constexpr std::uint64_t kVehGetShopTypesForItem         = 0xE9DBC6AEE3CA9477ULL;
};

// Verified DataModel, label, and stat hashes
struct GameHash {
    // Case-sensitive JOAAT32 DataModel hashes (verified in scripts)
    static constexpr std::uint32_t kUiCameraApp         = 0x944287B7u;
    static constexpr std::uint32_t kShopControllerMenu  = 0x37A25411u; // Hash("shop_controller_menu")

    // Text label hashes (verified in shared_full.txt)
    static constexpr std::uint32_t kLabelRacingClass    = 0x00E253A3u;
    static constexpr std::uint32_t kLabelNumFormat      = 0xD22A124Du; // "~1~"
    static constexpr std::uint32_t kLabelStoredVehicles = 0x79EE712Bu; // "На хранении" / "Stored Vehicles"

    // Exact 5 stat bar label hashes in controls/user/stat_info_panel
    static constexpr std::uint32_t kStatSpeed           = 0x0968799Fu;
    static constexpr std::uint32_t kStatAccel           = 0x87FA1F00u;
    static constexpr std::uint32_t kStatAsphalt         = 0x2094CFECu;
    static constexpr std::uint32_t kStatOffroad         = 0x9701E5DCu;
    static constexpr std::uint32_t kStatStrength        = 0x11122C71u;

    // Vehicle HUD idle indicator animation hashes (hud/controls/vehicle_name/vehicle_name)
    static constexpr std::uint32_t kAnimVehLimitIdleInactive = 0x501212AAu;
    static constexpr std::uint32_t kAnimVehLimitIdleActive   = 0xE162F7D9u;

    static constexpr int statIndex(std::uint32_t labelHash) {
        switch (labelHash) {
        case kStatSpeed:    return 0;
        case kStatAccel:    return 1;
        case kStatAsphalt:  return 2;
        case kStatOffroad:  return 3;
        case kStatStrength: return 4;
        default:            return -1;
        }
    }
};

static_assert(GameHash::kShopControllerMenu == joaat32_ci("shop_controller_menu"));
static_assert(GameHash::kAnimVehLimitIdleInactive == joaat32_ci("hud/animations/vehicle_limit_indicator_idle_inactive"));
static_assert(GameHash::kAnimVehLimitIdleActive   == joaat32_ci("hud/animations/vehicle_limit_indicator_idle_active"));
static_assert(GameHash::statIndex(GameHash::kStatSpeed) == 0);
static_assert(GameHash::statIndex(GameHash::kStatStrength) == 4);
static_assert(GameHash::statIndex(0u) == -1);

} // namespace ws
