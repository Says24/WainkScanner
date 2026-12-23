#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <Windows.h>
#endif

namespace ws {

// Scarlett 1.0.2.1 script native wrapper call frame.
struct Call {
    std::uint64_t* args;
    std::uint64_t* result;
    std::int32_t flags;
};
using Handler = void (*)(Call*);

inline bool isValidUserAddr(std::uint64_t addr, std::size_t bytes) {
    return addr >= 0x10000ULL &&
           addr <= 0x00007FFFFFFFFFFFULL - bytes;
}

inline bool isCanonicalAddr(std::uint64_t addr, std::size_t bytes) {
    return isValidUserAddr(addr, bytes) &&
           (addr % 4ULL) == 0;
}

inline bool readable(std::uint64_t address, void* out, std::size_t bytes) {
#if defined(_WIN32)
    if (!out || bytes == 0 || !isValidUserAddr(address, bytes))
        return false;
    SIZE_T count = 0;
    return ReadProcessMemory(GetCurrentProcess(),
                             reinterpret_cast<const void*>(address),
                             out, bytes, &count) != 0 && count == bytes;
#else
    (void)address; (void)out; (void)bytes;
    return false;
#endif
}

inline bool writable(std::uint64_t address, std::size_t bytes) {
#if defined(_WIN32)
    if (bytes == 0 || !isValidUserAddr(address, bytes))
        return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(address), &mbi, sizeof(mbi)) == 0)
        return false;
    if (mbi.State != MEM_COMMIT)
        return false;
    const DWORD prot = mbi.Protect & 0xFFu;
    if (prot != PAGE_READWRITE && prot != PAGE_EXECUTE_READWRITE && prot != PAGE_WRITECOPY)
        return false;
    const auto base = reinterpret_cast<std::uint64_t>(mbi.BaseAddress);
    return address + bytes <= base + mbi.RegionSize;
#else
    (void)address; (void)bytes;
    return false;
#endif
}

template <typename T>
inline bool readVal(std::uint64_t address, T& out) {
    return readable(address, &out, sizeof(T));
}

template <typename T>
inline bool writeVal(std::uint64_t address, const T& val) {
    if (!writable(address, sizeof(T)))
        return false;
    std::memcpy(reinterpret_cast<void*>(address), &val, sizeof(T));
    return true;
}

// Verified layout of type_7476FE65D0323C89 (stat bar DataModel in stat_info_panel).
// Source: shared::func_0433A9 (L12283) & shared L247432-247472.
#pragma pack(push, 1)
struct StatBarData {
    std::uint64_t header;     // +0x00 VM object header
    std::uint32_t labelHash;  // +0x08 (f_8)
    float         delta;      // +0x0C (f_C)  (target - base) in 0..10
    float         value;      // +0x10 (f_10) target in 0..10
    float         minVal;     // +0x14 (f_14) 0.0f
    float         maxVal;     // +0x18 (f_18) 10.0f
    float         baseVal;    // +0x1C (f_1C) baseline in 0..10
    float         targetVal;  // +0x20 (f_20) target in 0..10
    std::uint8_t  showBar;    // +0x24 (f_24) 1
    std::uint8_t  showPot;    // +0x25 (f_25) 0/1
    std::uint8_t  pad26[2];   // +0x26
    float         potential;  // +0x28 (f_28) 0.0f..1.0f
    std::int32_t  compState;  // +0x2C (f_2C) 0=positive(green), 1=negative(red), -1=neutral
    std::uint8_t  f_30;       // +0x30
    std::uint8_t  f_31;       // +0x31
    std::uint8_t  pad32[6];   // +0x32
};
#pragma pack(pop)
static_assert(offsetof(StatBarData, labelHash) == 0x08);
static_assert(offsetof(StatBarData, delta)     == 0x0C);
static_assert(offsetof(StatBarData, value)     == 0x10);
static_assert(offsetof(StatBarData, minVal)    == 0x14);
static_assert(offsetof(StatBarData, maxVal)    == 0x18);
static_assert(offsetof(StatBarData, baseVal)   == 0x1C);
static_assert(offsetof(StatBarData, targetVal) == 0x20);
static_assert(offsetof(StatBarData, potential) == 0x28);
static_assert(offsetof(StatBarData, compState) == 0x2C);

// Verified layout of _labelRacingClass (p0.f_F0 in stat_info_panel).
// Source: shared::func_044960 (L12886-13004).
#pragma pack(push, 1)
struct RacingClassData {
    std::uint64_t header;            // +0x00
    std::uint64_t pad08;             // +0x08
    std::uint64_t labelLoc;          // +0x10 (f_10) 0x00E253A3 "Racing Class"
    std::uint64_t primaryValLoc;     // +0x18 (f_18) Road score LocalizedText
    std::int32_t  primaryIcon;       // +0x20 (f_20) 0
    std::uint8_t  primaryPotState;   // +0x24 (f_24)
    std::uint8_t  pad25[3];          // +0x25
    std::uint32_t primaryCompType;   // +0x28 (f_28) 0=none, 1=green up, 2=red down
    std::uint32_t pad2C;             // +0x2C
    std::uint64_t primaryDeltaLoc;   // +0x30 (f_30) Road delta LocalizedText
    std::uint8_t  secondaryVis;      // +0x38 (f_38) 1
    std::uint8_t  pad39[7];          // +0x39
    std::uint64_t secondaryValLoc;   // +0x40 (f_40) Off-Road score LocalizedText
    std::int32_t  secondaryIcon;     // +0x48 (f_48) 1
    std::uint8_t  secondaryPotState; // +0x4C (f_4C)
    std::uint8_t  pad4D[3];          // +0x4D
    std::uint32_t secondaryCompType; // +0x50 (f_50) 0=none, 1=green up, 2=red down
    std::uint32_t pad54;             // +0x54
    std::uint64_t secondaryDeltaLoc; // +0x58 (f_58) Off-Road delta LocalizedText
};
#pragma pack(pop)
static_assert(offsetof(RacingClassData, labelLoc)          == 0x10);
static_assert(offsetof(RacingClassData, primaryValLoc)     == 0x18);
static_assert(offsetof(RacingClassData, primaryCompType)   == 0x28);
static_assert(offsetof(RacingClassData, primaryDeltaLoc)   == 0x30);
static_assert(offsetof(RacingClassData, secondaryValLoc)   == 0x40);
static_assert(offsetof(RacingClassData, secondaryCompType) == 0x50);
static_assert(offsetof(RacingClassData, secondaryDeltaLoc) == 0x58);

// Verified offsets of controls/user/stat_info_panel DataModel (p0 = shopMenu->f_108).
struct StatPanelOffsets {
    static constexpr std::uint64_t kBoostVisible      = 0x18; // u8
    static constexpr std::uint64_t kHasMake           = 0x29; // u8
    static constexpr std::uint64_t kMakeLoc           = 0x30; // LocalizedText ptr
    static constexpr std::uint64_t kModelLoc          = 0x40; // LocalizedText ptr
    static constexpr std::uint64_t kBrandTex          = 0x48; // u64 hash
    static constexpr std::uint64_t kStatListPtr       = 0x98; // List<StatBarWrapper>* (shared L247402)
    static constexpr std::uint64_t kShowRacingClass   = 0xE8; // u8
    static constexpr std::uint64_t kRacingClassPtr    = 0xF0; // RacingClassData*
};

// Binary-verified boxed int32 extraction from HUD::_CREATE_LOCALIZED_TEXT argsArray (0x03758BB0 + 0x014BFEE0):
//   [argsArray + 0x08] = uint32 length (>= 1)
//   [argsArray + 0x10] = uint32 stride (== 8)
//   [argsArray + 0x28] = uint64 elem0 (boxed type_8000000B)
//   [elem0     + 0x00] = uint64 typeInfo -> [typeInfo + 0x1C] == 0x8000000B
//   [elem0     + 0x08] = int32 value
inline bool findBoxedInt32Addr(std::uint64_t argsArrayPtr, std::uint64_t& outValAddr, std::int32_t& outVal) {
    outValAddr = 0;
    outVal = 0;
    if (!isCanonicalAddr(argsArrayPtr, 0x30))
        return false;
    std::uint32_t len = 0;
    std::uint32_t stride = 0;
    std::uint64_t elem0 = 0;
    if (!readVal(argsArrayPtr + 0x08, len) || len < 1 || len > 9)
        return false;
    if (!readVal(argsArrayPtr + 0x10, stride) || stride != 8)
        return false;
    if (!readVal(argsArrayPtr + 0x28, elem0) || !isCanonicalAddr(elem0, 0x10))
        return false;
    std::uint64_t typeInfo = 0;
    std::uint32_t typeId = 0;
    if (!readVal(elem0, typeInfo) || !readVal(typeInfo + 0x1C, typeId) || typeId != 0x8000000Bu)
        return false;
    std::int32_t v = 0;
    if (!readVal(elem0 + 0x08, v))
        return false;
    outValAddr = elem0 + 0x08;
    outVal = v;
    return true;
}

inline bool validStatBar(const StatBarData& b) {
    return std::isfinite(b.minVal) && std::isfinite(b.maxVal) &&
           std::isfinite(b.value) && std::isfinite(b.baseVal) && std::isfinite(b.targetVal) &&
           b.minVal == 0.0f && b.maxVal == 10.0f &&
           b.value >= 0.0f && b.value <= 10.05f;
}

} // namespace ws
