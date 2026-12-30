#pragma once
#include "ws_state.hpp"
#include <cstdio>

// The shop and wheel instantiate LabelBanner for a textual magazine row.
// Keep its managed class and bindings. Add the SP_Delta_Value group from
// info_label_banner_stat to the existing horizontal values stack. A stock
// LabelBanner uses ranks 0..3, and a magazine has no trophy or secondary text.
namespace ws::weapon_layout {
using Byte = std::uint8_t;
using U32 = std::uint32_t;
using U64 = std::uint64_t;
constexpr U32 up = 0x5753, down = up + 1;
constexpr U32 length = 6736;
constexpr U64 prefix = 0xC795F44408CF071DULL, body = 0x7D21BFA00468B493ULL;
inline std::atomic<bool> ready{};

// RBF0 numbers names by first use. Preserve the prefix dictionary (0..37)
// and renumber subsequent names as the additional bindings introduce them.
struct Banner {
    Byte* out;
    U32 used{}, limit;
    Byte next{38};
    Byte ids[64]{};
    void put(const void* p, U32 n) {
        if (used > limit || n > limit-used) { used=UINT32_MAX; return; }
        std::memcpy(out+used,p,n);
        used+=n;
    }
    void word(unsigned n) { const auto v=std::uint16_t(n); put(&v,2); }
    void attr(const char* v) { const auto n=U32(std::strlen(v)); word(n); put(v,n); }
    void key(unsigned id, unsigned wire=0, const char* name=nullptr) {
        if (id<38) { word(wire|id); return; }
        if (!ids[id]) {
            if (!name) { used=UINT32_MAX; return; }
            ids[id]=next++;
            word(wire|ids[id]); attr(name);
        } else word(wire|ids[id]);
    }
    void node(unsigned id, const char* type=nullptr, const char* name=nullptr) {
        key(id,0,name); word(0); word(0); word(type ? 1 : 0);
        if (type) { word(0x6003); attr(type); }
    }
    void end() { word(0xFFFF); }
    void raw(const char* v) {
        const auto n=U32(std::strlen(v)+1);
        word(0xFFFD); put(&n,4); put(v,n);
    }
    void text(unsigned id, const char* v, const char* name=nullptr) {
        node(id,nullptr,name); raw(v); end();
    }
    void bind(const char* target, const char* source) {
        node(11); node(30); text(14,"PATH_LOCAL"); text(15,target); end();
        node(31); text(15,source); end();
    }
    void visible(U64 rank, const char* op=nullptr) {
        bind("Visible","_trophyRankColor");
        node(39,"rage__fwuiBoolValueConversion","Converter");
        node(53,"rage__fwuiValueInt","TargetValue");
        key(54,0x1000,"value"); put(&rank,8); end();
        if (op) text(55,op,"Operator");
        end(); end();
    }
    void arrow(bool positive) {
        node(11,"UIImage");
        node(28); node(29); visible(positive ? up : down); end(); end();
        node(22,"rage__fwuiStretchParams"); end();
        text(34,"INFO_LABELED_STAT_ARROW_LAYOUTPARAMS");
        text(12,positive ? "IMG_Delta_Arrow_Up" : "IMG_Delta_Arrow_Down");
        text(56,positive ? "COLOR_VALUE_POSITIVE" : "COLOR_VALUE_NEGATIVE","Color");
        text(57,positive ? "stat_arrow_up" : "stat_arrow_down","TiledTextureId");
        end();
    }
    void color(U32 rank, const char* value) {
        word(11); word(0); word(0); word(1); // Item with one key attribute
        char number[16]{};
        std::snprintf(number,sizeof(number),"%u",rank);
        key(48,0x6000,"key"); attr(number); raw(value); end();
    }
    void delta() {
        node(11,"rage__fwuiStackPanel");
        node(4); text(5,"CONTENT_MODE_AUTO"); text(6,"CONTENT_MODE_AUTO");
        text(7,"HALIGN_RIGHT"); text(8,"VALIGN_BOTTOM"); end();
        node(28); node(29); visible(up,"GREATER_EQUAL"); end(); end();
        node(22,"rage__StackPanelParams"); text(36,"PANEL_ORIENT_HORIZONTAL"); end();
        text(12,"SP_Delta_Value"); key(42,0x3000,"Visible");
        node(20);
        arrow(true); arrow(false);
        node(11,"UIText");
        node(4); text(5,"CONTENT_MODE_AUTO"); text(6,"CONTENT_MODE_AUTO");
        text(7,"HALIGN_RIGHT"); text(8,"VALIGN_CENTER"); end();
        node(28); node(29);
        bind("RawText","_valueSecondaryRawText"); end();
        bind("Color","_trophyRankColor");
        node(39,"rage__fwuiIntHashStringDictionaryConversion");
        node(47,nullptr,"Dictionary"); color(up,"COLOR_VALUE_POSITIVE"); color(down,"COLOR_VALUE_NEGATIVE");
        end(); end(); end(); end(); end();
        text(34,"OVERLAY_INFO_ITEM_TEXT_NEUTRAL_ENABLED"); text(12,"TXT_Delta_Value");
        end(); end(); end();
    }

    // Called only for the exact fingerprinted 1.0.2.1 prefab. Offsets in
    // the source include the four-byte magic skipped by the game's reader.
    U32 expand(const Byte* src) {
        U32 pos=2318-4;
        put(src,pos);
        delta();
        unsigned oldNext=38;
        while (pos<length-4) {
            if (pos==2875-4) visible(up,"LESS"); // original secondary raw text
            std::uint16_t tag{};
            std::memcpy(&tag,src+pos,2); pos+=2;
            if (tag==0xFFFF) { end(); continue; }
            U32 bytes=0;
            if (tag==0xFFFD) {
                word(tag); std::memcpy(&bytes,src+pos,4); bytes+=4;
            } else {
                const unsigned id=tag&0xFFF, wire=tag&0xF000;
                if (id>oldNext || id>=53) return 0;
                if (id==oldNext) {
                    ++oldNext;
                    const U32 n=src[pos]+2u;
                    if (!ids[id]) {
                        ids[id]=next++;
                        word(wire|ids[id]); put(src+pos,n);
                    } else word(wire|ids[id]);
                    pos+=n;
                } else key(id,wire);
                switch(wire) {
                case 0: bytes=6; break;
                case 0x1000: case 0x4000: bytes=8; break;
                case 0x2000: case 0x3000: break;
                case 0x6000: bytes=src[pos]+2u; break;
                default: return 0;
                }
            }
            if (pos+bytes>length-4) return 0;
            put(src+pos,bytes); pos+=bytes;
        }
        return used<=limit && oldNext==53 ? used : 0;
    }
};
} // namespace ws::weapon_layout
