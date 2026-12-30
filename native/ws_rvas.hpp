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

// Binary-verified build 1.0.2.1 RVAs and corresponding prologues.
struct Rvas1021 {
    static constexpr std::uint64_t kGetMakeTextFromModel   = 0x04A86960ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGetMakeTextFromModel{0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::uint64_t kEventsUiPeekMsgCore    = 0x04035E90ULL; // core tail-callee of 0x044D1130 (avoids ViceGarage 0x044D1130 collision)
    static constexpr std::array<std::uint8_t, 8> kPrologueEventsUiPeekMsgCore{0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC};
    static constexpr std::uint64_t kUpdateVisTree          = 0x04F4E2C0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueUpdateVisTree{0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57};
    static constexpr std::uint64_t kStatPanelGetExpanded   = 0x0445F400ULL; // 0x2AF962D0FF6A627F: profile setting 0x457 getter (only caller: shared func_81F1EA)
    static constexpr std::array<std::uint8_t, 8> kPrologueStatPanelGetExpanded{0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::uint64_t kStatPanelSetExpanded   = 0x044629E0ULL; // 0xC3DA0D0CF636657D: profile setting 0x457 setter (only callers: shared func_80B6D9/80B783)
    static constexpr std::array<std::uint8_t, 8> kPrologueStatPanelSetExpanded{0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};

    static constexpr std::uint64_t kReadLayout = 0x0128BC40ULL;
    static constexpr std::array<std::uint8_t, 12> kPrologueReadLayout{
        0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x78,0x48,0x85,0xC9};
    static constexpr std::uint64_t kLayoutStream = 0x051D2260ULL;
    static constexpr std::array<std::uint8_t, 16> kPrologueLayoutStream{
        0x56,0x57,0x55,0x53,0x48,0x83,0xEC,0x28,0x44,0x8B,0x49,0x20,0x8B,0x79,0x24,0x41};
    // Read-only sell tables. Verify the instructions referencing them, never call the setter.
    static constexpr std::uint64_t kSellShopsWriter = 0x0332F550ULL;
    static constexpr std::array<std::uint8_t, 20> kPrologueSellShopsWriter{
        0x89,0x0D,0x42,0xC8,0x23,0x05,0x89,0x15,0x40,0xC8,0x23,0x05,0x44,0x89,0x05,0x3D,0xC8,0x23,0x05,0xC3};
    static constexpr std::uint64_t kSellShops = 0x0856BD98ULL;
    static constexpr std::uint64_t kSellTableLoad = 0x01D1E34AULL;
    static constexpr std::array<std::uint8_t, 16> kPrologueSellTableLoad{
        0x48,0x8B,0x0D,0x57,0xB7,0xE9,0x08,0x48,0x85,0xC9,0x74,0x55,0x0F,0xB7,0x41,0x68};
    static constexpr std::uint64_t kSellTable = 0x0ABB9AA8ULL;
    static constexpr std::uint64_t kModelLookup = 0x000BF810ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueModelLookup{
        0x56, 0x57, 0x55, 0x53, 0x48, 0x85, 0xC9, 0x74};
    static constexpr std::uint64_t kSeatMeta = 0x053051B0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueSeatMeta{
        0x56, 0x57, 0x85, 0xC9, 0x0F, 0x84, 0xB9, 0x00};
    static constexpr std::uint64_t kWeaponAmmoItem = 0x04A82A90ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueWeaponAmmoItem{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    // WAiNK stat unlock & in-vehicle camera/scanner
    static constexpr std::uint64_t kGetHasPlayerTaggedVehicle       = 0x044FF800ULL;
    static constexpr std::uint64_t kScannerSeats                   = 0x04A84CF0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueScannerSeats{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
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
    static constexpr std::array<std::uint8_t, 8> kPrologueUiEventsNotifyFieldChanged{
        0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48};
    static constexpr std::uint64_t kNotifyArrayAllInner             = 0x044D1430ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueNotifyArrayAllInner{
        0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x60, 0x48};
    static constexpr std::uint64_t kNotifyArrayAddedInner           = 0x05915100ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueNotifyArrayAddedInner{
        0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC};
    static constexpr std::uint64_t kGcPinObject                     = 0x05171EC0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGcPinObject{
        0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00};
    static constexpr std::uint64_t kGcUnpinObject                   = 0x05171EF0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGcUnpinObject{
        0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00};
    static constexpr std::uint64_t kResolveEntity                   = 0x00D35050ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueResolveEntity{
        0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22};
    static constexpr std::uint64_t kGetVehExt                       = 0x04DB6340ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGetVehExt{
        0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D};
    static constexpr std::uint64_t kExtractVehTags                  = 0x032EBDC0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueExtractVehTags{
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    static constexpr std::uint64_t kFreeVehTags                     = 0x04D9C130ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueFreeVehTags{
        0xE9, 0x1B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC};
    static constexpr std::uint64_t kGetModelTags                    = 0x001EC9A0ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGetModelTags{
        0x48, 0x8D, 0x41, 0x50, 0xC3, 0xCC, 0xCC, 0xCC};
    static constexpr std::uint64_t kGetModelFromItemDirect          = 0x04AAAD00ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGetModelFromItemDirect{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B};
    static constexpr std::uint64_t kGetShopBits                     = 0x02A60F90ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueGetShopBits{
        0x48, 0x8D, 0x81, 0xB8, 0x00, 0x00, 0x00, 0xC3};
    static constexpr std::uint64_t kUiEventsNotifyFieldChangedCore  = 0x01517F60ULL; // core callee of 0x01517F10 (avoids ViceGarage 0x01517F10 collision)
    static constexpr std::uint64_t kUiEventsNotifyFieldChangedHash  = 0x044CC950ULL;
    static constexpr std::uint64_t kHudCreateLocalizedText          = 0x03758AE0ULL; // inner of 0x037589B0

    // Vehicle item observers (Pay 'n' Spray Stored Vehicles tab 0x79EE712B)
    static constexpr std::uint64_t kVehGetModelFromItem             = 0x04A86CA0ULL;
    static constexpr std::uint64_t kVehGetItemVariant               = 0x04A83D10ULL;
    static constexpr std::uint64_t kClipByGuid                     = 0x04A84100ULL;
    static constexpr std::uint64_t kWeaponEquipped                 = 0x03E8AD50ULL;
    static constexpr std::array<std::uint8_t, 8> kPrologueWeaponEquipped{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueClipByGuid{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};

    // Vehicle HUD meters (SP_Vehicle_Icons_Idle & engine-off readings)
    static constexpr std::uint64_t kUiAnimIntDictGetAnim            = 0x0234E6E0ULL;
    static constexpr std::uint64_t kVehHudUpdateEngine              = 0x003896E0ULL;
    static constexpr std::uint64_t kVehHudUpdateBoost               = 0x00389C20ULL;
    static constexpr std::uint64_t kVehHudUpdateFuel                = 0x00389DD0ULL;

    // Hotel personal-vehicle prompt observer & garage delivery (build 1.0.2.1)
    static constexpr std::uint64_t kStoryEventSubmit                = 0x012CB120ULL;
    static constexpr std::uint64_t kDecorGetInt                     = 0x03CDA430ULL;
    static constexpr std::uint64_t kDecorSetInt                     = 0x03CDA220ULL;
    static constexpr std::uint64_t kHotelOpen                    = 0x044C1310ULL;
    static constexpr std::uint64_t kHotelClose                   = 0x044BD8F0ULL;
    static constexpr std::uint64_t kHotelRow                     = 0x044BFD00ULL;
    static constexpr std::uint64_t kHotelBlipRow                 = 0x044BFBC0ULL;
    static constexpr std::uint64_t kHotelLots                    = 0x0445EBF0ULL;
    static constexpr std::uint64_t kHotelItem                    = 0x03E8A4B0ULL;
    static constexpr std::uint64_t kHotelUiEvent                 = 0x01B96760ULL;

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

    static constexpr std::array<std::uint8_t, 8> kPrologueStoryEventSubmit{
        0x56, 0x48, 0x81, 0xEC, 0x00, 0x02, 0x00, 0x00};
    static constexpr std::array<std::uint8_t, 8> kPrologueDecorGetInt{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueDecorSetInt{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelOpen{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelClose{
        0x56, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x10};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelRow{
        0x56, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelBlipRow{
        0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelLots{
        0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelItem{
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79};
    static constexpr std::array<std::uint8_t, 8> kPrologueHotelUiEvent{
        0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
};

// Verified 64-bit native hashes for invoke_native on script tick
struct NativeHash {
    static constexpr std::uint64_t kUiEventsNotifyFieldChanged     = 0x635B9DBEC306DF1DULL;
    static constexpr std::uint64_t kVehQueryBaseRatings            = 0xC2CD1FDE5F355294ULL;
    static constexpr std::uint64_t kVehGetManufacturerTexFromModel = 0x925CCED065F1D275ULL;
    static constexpr std::uint64_t kAvailableSeats                 = 0xD592797508A108A0ULL;
    static constexpr std::uint64_t kVehGetYearFromModel            = 0xE88BDD93351703EBULL;
    static constexpr std::uint64_t kVehGetMarketSegmentFromModel   = 0x8EA42ED715E314E3ULL;
    static constexpr std::uint64_t kVehGetAllModelTags             = 0x9069370E191C5863ULL;
    static constexpr std::uint64_t kVehGetShopTypesForItem         = 0xE9DBC6AEE3CA9477ULL;
};

// Verified DataModel, label, and stat hashes
struct GameHash {
    static constexpr std::uint32_t kQuickSelect = 0xAAE9639Cu;
    static constexpr std::uint32_t kMagSize = 0xD69B1071u;
    static constexpr std::uint32_t kMagFormat = 0xD4E1D584u;
    // Case-sensitive JOAAT32 DataModel hashes (verified in scripts)
    static constexpr std::uint32_t kUiCameraApp              = 0x944287B7u;
    static constexpr std::uint32_t kCellphoneCamera          = 0x85F484DEu; // Hash("cellphone_camera") -> Global_908->f_C
    static constexpr std::uint32_t kShopControllerMenu       = 0x37A25411u; // Hash("shop_controller_menu")
    static constexpr std::uint32_t kUiNotifyScriptChangeType = 0x3E97B7D7u; // script UIEVENTS::_EVENTS_UI_NOTIFY_FIELD_CHANGED changeType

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

static_assert(GameHash::kCellphoneCamera == joaat32_ci("cellphone_camera"));
static_assert(GameHash::kShopControllerMenu == joaat32_ci("shop_controller_menu"));
static_assert(GameHash::kAnimVehLimitIdleInactive == joaat32_ci("hud/animations/vehicle_limit_indicator_idle_inactive"));
static_assert(GameHash::kAnimVehLimitIdleActive   == joaat32_ci("hud/animations/vehicle_limit_indicator_idle_active"));
static_assert(GameHash::statIndex(GameHash::kStatSpeed) == 0);
static_assert(GameHash::statIndex(GameHash::kStatStrength) == 4);
static_assert(GameHash::statIndex(0u) == -1);

} // namespace ws
