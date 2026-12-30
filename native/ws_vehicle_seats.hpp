#pragma once
#include "ws_mem.hpp"
#include "ws_rvas.hpp"

namespace ws::vehicle_seats {
using Address = std::uint64_t;

// shared::0439F7 asks for _GET_NUM_AVAILABLE_VEHICLE_SEATS(vehicle, true).
// Its model-only equivalent uses the same exclusions as 0x1B9A050, not
// GET_VEHICLE_MODEL_NUMBER_OF_SEATS, which includes non-occupant slots.
inline int count(Address meta, Address layout) {
    std::uint32_t countAll{};
    Address entries{};
    if (!isCanonicalAddr(meta,0x38) || !readVal(meta+0x2C,countAll) ||
        !countAll || countAll > 64 || !readVal(meta+0x30,entries) ||
        !isCanonicalAddr(entries,countAll*0x30)) return 0;
    // The streamed layout maps usable indices to the model's seat table.
    std::array<std::uint8_t,17> indices{};
    std::uint8_t size{};
    if (layout && (!isCanonicalAddr(layout,0x846) || !readVal(layout+0x83D,size) ||
                   size > indices.size() || !readVal(layout+0x82C,indices))) return 0;
    int total = 0;
    for (unsigned i=0; i<(size ? size : countAll); ++i) {
        const unsigned index = size ? indices[i] : i;
        if (index >= countAll) continue;
        const auto row = entries + index*0x30;
        Address ref{}, info{}, anim{};
        if (!readVal(row+8,ref) || !readVal(row+0x10,anim)) return 0;
        if (!ref || !anim) continue;
        if (!isCanonicalAddr(ref,0x18) || !readVal(ref+0x10,info)) return 0;
        if (!info) continue;
        std::uint8_t flags{}, restrictions{};
        if (!readVal(info+0x31,flags) || !readVal(anim+0x1F,restrictions)) return 0;
        if (!(flags & 8) && !(restrictions & 2)) ++total;
    }
    return total <= 20 ? total : 0;
}

inline int fromModel(Address base, Address model) {
    using R = Rvas1021;
    std::array<std::uint8_t,8> prologue{};
    if (!base || !model || !readVal(base+R::kModelLookup,prologue) || prologue != R::kPrologueModelLookup ||
        !readVal(base+R::kSeatMeta,prologue) || prologue != R::kPrologueSeatMeta) return 0;
    using Model = Address (*)(Address, std::uint32_t, std::uint32_t);
    using Meta = Address (*)(std::uint32_t);
    const auto mi = reinterpret_cast<Model>(base+R::kModelLookup)(model,0,0);
    Address layout{}, meta{};
    std::uint8_t type{};
    if (!isCanonicalAddr(mi,0x284) || !readVal(mi+0x99,type) || (type & 7) != 5 ||
        !readVal(mi+0xF8,layout)) return 0;
    if (layout && readVal(layout,meta) && meta) {
        if (const auto result = count(meta,layout)) return result;
    }
    std::uint32_t key{};
    if (!readVal(mi+0x280,key) || !key) return 0;
    return count(reinterpret_cast<Meta>(base+R::kSeatMeta)(key),0);
}
} // namespace ws::vehicle_seats
