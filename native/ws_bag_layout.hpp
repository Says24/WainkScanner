#pragma once
#include "ws_state.hpp"
#include "ws_weapon_layout.hpp"

// Extend the game's own GRD_InfoPanelContents. The RBF root reader is upstream
// of the virtual parser used by RydeMe+. Never edit the game's files or memory buffer.
namespace ws::bag_layout {
using U64 = std::uint64_t;
using U32 = std::uint32_t;
using Byte = std::uint8_t;
struct Layout {
    U64 prefix, body;
    U32 length; // includes RBF0
    U32 insert[2]; // before </Children> in the named grid
    Byte ids[19]; // existing RBF dictionary, in Tag order
};
enum Tag { Item, Type, Params, Left, Top, Width, Height, Horizontal, Vertical, Bind,
           Links, Member, PathType, Path, Setup, Grid, Style, Name, Rich };
constexpr Layout layouts[]{
    {0x1143CC82E4BD60F6ULL,0xCC1E7C22AE35DCF5ULL,653738,{176554,348523},
        {9,10,1,52,20,2,3,4,5,23,24,25,26,27,28,32,6,7,30}},
    {0x0191A1D5D532F860ULL,0xBBDB551212FC55D4ULL,123319,{118263},
        {8,9,1,52,53,2,3,4,5,24,25,26,27,28,29,41,54,6,97}},
    {0xD41135873B620CAFULL,0xAEACBE0E85C2A2B5ULL,149211,{148973},
        {8,9,1,47,48,2,3,4,5,20,21,22,23,24,25,35,50,6,84}},
    {weapon_layout::prefix,weapon_layout::body,weapon_layout::length,{},{}}
};
inline U64 fingerprint(const Byte* src, U32 count) {
    U64 hash = 14695981039346656037ULL;
    for (U32 i=0; i<count; ++i) hash = (hash ^ src[i]) * 1099511628211ULL;
    return hash;
}

struct Icon {
    std::array<Byte,1024> bytes{};
    U32 used{};
    void put(const void* data, U32 n) {
        if (used > bytes.size() || n > bytes.size()-used) { used = UINT32_MAX; return; }
        std::memcpy(bytes.data()+used, data, n);
        used += n;
    }
    void word(std::uint16_t w) { put(&w,2); }
    void start(Byte tag, bool typed = false) {
        word(tag);
        const Byte flags[6]{0,0,0,0,Byte(typed),0};
        put(flags,6);
    }
    void end() { word(0xFFFF); }
    void type(Byte key, const char* text) {
        word(0x6000 | key);
        const auto n = static_cast<std::uint16_t>(std::strlen(text));
        word(n);
        put(text,n);
    }
    void text(Byte tag, const char* value) {
        start(tag);
        word(0xFFFD);
        const auto len = U32(std::strlen(value)+1);
        put(&len,4);
        put(value,len);
        end();
    }
    void margin(Byte key, double v) { word(0x4000 | key); put(&v,8); }
    explicit Icon(const Layout& l) {
        const auto& id = l.ids;
        start(id[Item],true); type(id[Type],"UIText");
        start(id[Params]);
        margin(id[Left],12.0); margin(id[Top],8.0);
        text(id[Width],"CONTENT_MODE_AUTO"); text(id[Height],"CONTENT_MODE_AUTO");
        text(id[Horizontal],"HALIGN_LEFT"); text(id[Vertical],"VALIGN_TOP");
        end();
        start(id[Bind]); start(id[Links]); start(id[Item]);
        start(id[Member]); text(id[PathType],"PATH_LOCAL"); text(id[Path],"RawText"); end();
        start(id[Setup]); text(id[Path],"_secondaryLabelSubheaderRawText"); end();
        end(); end(); end();
        start(id[Grid],true); type(id[Type],"rage__GridChildParams"); end();
        text(id[Style],"STAT_INFO_PANEL_HEADER"); text(id[Name],"TXT_WS_Bag");
        word(0x2000 | id[Rich]); end();
    }
};

struct Stream {
    void* device;
    U64 handle;
    const Byte* buffer;
    U64 base;
    U32 cursor, size, capacity;
};
struct Reader { void* methods; Stream* input; };
static_assert(offsetof(Stream, cursor)==0x20 && offsetof(Stream, capacity)==0x28);
using Load = void* (*)(Reader*);
using Read = int (*)(Stream*,Byte*,int);
inline void* original{};
inline U64 binaryReader{};
inline Read readBytes{};
inline vise_handle_t handle{};
inline std::atomic<unsigned> loaded{}, rejected{};
inline std::atomic_flag busy{};
constexpr U32 maxBuffer = 256*1024;
inline std::array<Byte,653738+maxBuffer> source{};
inline std::array<Byte,653738+2048> expanded{};

inline U32 expand(const Layout& l, const Byte* data, U32 count) {
    if (count != l.length-4 || fingerprint(data,count)!=l.body) return 0;
    if (l.prefix==weapon_layout::prefix)
        return weapon_layout::Banner{expanded.data(),0,U32(expanded.size())}.expand(data);
    Icon icon(l);
    if (!icon.used || icon.used>icon.bytes.size()) return 0;
    U32 prev=0, size=0;
    for (U32 offset : l.insert) {
        if (!offset) continue;
        const U32 pos=offset-4;
        if (pos<prev || pos>=count-1 || data[pos]!=255 || data[pos+1]!=255) return 0;
        std::memcpy(expanded.data()+size,data+prev,pos-prev);
        size += pos-prev;
        std::memcpy(expanded.data()+size,icon.bytes.data(),icon.used);
        size += icon.used;
        prev=pos;
    }
    std::memcpy(expanded.data()+size,data+prev,count-prev);
    return size+count-prev;
}

inline void* load(Reader* reader) {
    const auto next = reinterpret_cast<Load>(original);
    if (!reader || reinterpret_cast<U64>(reader->methods)!=binaryReader) return next(reader);
    Stream* stream = reader->input;
    if (!stream || !stream->buffer || stream->cursor>stream->size || stream->size-stream->cursor<1020)
        return next(reader);
    const auto start = stream->cursor;
    const auto* data = stream->buffer+start;
    if (std::memcmp(data,"\xFB\xFF\x01\x00\x00\x00\x0B\x00UIMovieView",19) &&
        std::memcmp(data,"\xFB\xFF\x01\x00\x00\x00\x10\x00rage__fwuiPrefab",24)) return next(reader);
    const auto prefix = fingerprint(data,1020);
    unsigned i=0;
    while (i<std::size(layouts) && layouts[i].prefix!=prefix) ++i;
    if (i==std::size(layouts) || busy.test_and_set()) return next(reader);
    struct Release { ~Release() { busy.clear(); } } release;
    const auto& l=layouts[i];
    const U64 position=stream->base+start;
    const U32 body=l.length-4;
    const bool buffered=stream->size-start>=body;
    U32 count=body;
    if (!buffered) {
        if (!readBytes || !stream->device || !stream->capacity || stream->capacity>maxBuffer ||
            stream->size>stream->capacity) return next(reader);
        count=0;
        while (count<body) {
            const auto n=readBytes(stream,source.data()+count,int(body-count));
            if (n<=0) break;
            count+=U32(n);
        }
        data=source.data();
    }
    U32 size=expand(l,data,count);
    Stream view=*stream;
    view.buffer=expanded.data();
    view.base=position;
    view.cursor=0;
    view.size=size;
    view.capacity=0;
    if (!size) {
        ++rejected;
        if (buffered || !count) return next(reader);
        // Replay consumed input and read-ahead on a changed/truncated resource.
        const U32 tail=stream->size>stream->cursor ? stream->size-stream->cursor : 0;
        if (tail) std::memcpy(source.data()+count,stream->buffer+stream->cursor,tail);
        view.buffer=source.data();
        view.size=count+tail;
    }
    reader->input=&view;
    struct Restore { Reader* r; Stream* s; ~Restore(){r->input=s;} } restore{reader,stream};
    auto* result=next(reader);
    if (buffered) stream->cursor=start+body;
    if (!size && view.base!=position) {
        stream->base=view.base+view.cursor;
        stream->cursor=stream->size=0;
    } else if (!size && view.cursor>=count && view.cursor<=view.size) stream->cursor+=view.cursor-count;
    if (size && result) loaded.fetch_or(1u<<i);
    if (size && result && prefix==weapon_layout::prefix) weapon_layout::ready=true;
    if (size && !result) ++rejected;
    return result;
}

inline void start(const vise_host_api_v1* api) {
    if (vise_handle_valid(handle) || !api->target_image) return;
    vise_target_image_info_v1 img{};
    img.size=sizeof(img);
    if (api->target_image(api->ctx,&img)!=VISE_OK || !img.base_address || !img.build.data ||
        std::string_view(img.build.data,img.build.len)!="1.0.2.1") return;
    using R=Rvas1021;
    // The common document loader also accepts text readers. Only the RBF
    // reader's vtable at 065A0740 has the binary parser in its third slot.
    const auto table=img.base_address+0x065A0740ULL;
    U64 parser{};
    if (!readVal(table+16,parser) || parser!=img.base_address+0x0128BE20ULL) return;
    binaryReader=table;
    auto bytes=R::kPrologueLayoutStream;
    if (!readable(img.base_address+R::kLayoutStream,bytes.data(),bytes.size()) || bytes!=R::kPrologueLayoutStream) return;
    readBytes=reinterpret_cast<Read>(img.base_address+R::kLayoutStream);
    vise_hook_desc_v1 hook{};
    hook.size=sizeof(hook);
    hook.target_rva=R::kReadLayout;
    hook.expected=R::kPrologueReadLayout.data();
    hook.expected_len=U32(R::kPrologueReadLayout.size());
    hook.detour=reinterpret_cast<void*>(load);
    hook.original=&original;
    if (api->register_hook(api->ctx,&hook,&handle)!=VISE_OK) {
        handle={};
        char msg[160]{};
        std::snprintf(msg, sizeof(msg), "[WAiNK Scanner] WARN hook failed: ReadLayout @ +0x%08llX",
                      static_cast<unsigned long long>(R::kReadLayout));
        vise::Host(api).log(VISE_LOG_WARN, msg);
    }
}
inline void stop(const vise_host_api_v1* api) {
    if (vise_handle_valid(handle) && api->unregister_hook(api->ctx,handle)==VISE_OK) handle={};
    loaded=0; rejected=0;
    weapon_layout::ready=false;
}
} // namespace ws::bag_layout
