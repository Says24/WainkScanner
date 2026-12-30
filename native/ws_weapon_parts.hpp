#pragma once
// Included inside ws::weapons, after the shared panel readers and ShopBars.
namespace parts {
// shared::5359DB, 535ADD. The visual strip omits incompatible slots.
struct Category { U64 icon; U32 tag; };
constexpr Category categories[]{
    {0x09DA1028FABCC6ACULL,0xA2F2410Cu}, {0x020E9FDB6FCCFFC0ULL,0x7B71EFEAu},
    {0xFBDC707049D4F07CULL,0x29C82683u}, {0x6047D9A37249BF8EULL,kMagazineTag},
    {0x454CBC52CE49161DULL,0x862FEA23u}, {0x71D91237CCC42535ULL,0xD8FB41ABu},
    {0xCBBF4951B739DEFEULL,0x4461AA29u}
};
// The menu's E0 is a scroll offset. shared::78577E stores the unfiltered
// row in the shop context at +24. 784184/10029D map it to a category node.
inline U64 child(U64 node,U32 index) {
    const auto array=field<U64>(node,0x18);
    const auto count=field<U32>(array,8);
    if (index>=count || count>512 || field<U32>(array,0x10)!=8) return 0;
    return field<U64>(array,0x28+8*index);
}
inline bool group(U64 node) {
    const auto info=field<U64>(node,0x10);
    const auto kind=field<U32>(info,0xC);
    return kind==0xBAEE5C24u || kind==0x70734FA0u || (field<U32>(info,0x10)&16);
}
inline U64 categoryNode(U64 context,U32 index) {
    const auto first=field<U32>(context,0x48,~0u);
    if (index<first || index-first>=512) return 0;
    index-=first;
    const auto root=field<U64>(context,0x18);
    const auto candidate=child(root,index);
    if (candidate && !group(candidate) && !field<unsigned char>(field<U64>(candidate,0x10),0x18))
        return candidate;
    const auto tab=field<U32>(context,0x20,~0u);
    const auto parent=child(root,tab==~0u ? 0 : tab);
    if (!group(parent)) return 0;
    if (tab!=~0u && !(field<U32>(field<U64>(parent,0x10),0x10)&1))
        return child(parent,index);
    // 0FF689 flattens child lists for a combined tab.
    for (U32 i=0;i<64;++i) {
        const auto branch=child(root,i);
        if (!branch) break;
        const auto count=field<U32>(field<U64>(branch,0x18),8);
        if (index<count) return child(branch,index);
        index-=count;
    }
    return 0;
}
inline U32 nodeKey(U64 node) { return field<U32>(field<U64>(node,0x10),8); }

struct Selection {
    U64 panel{}, row{};
    HandleBytes guid{};
    U32 model{}, tag{}, index{}, page{};
    U64 node{};
    U32 key{}, tab{}, generation{};
    bool operator==(const Selection&) const = default;
};

// shared::82EB61 sets D8 for category mode (1). Detail modes 3/5
// move the count to the store and zero F0, even for an unchanged part.
inline Selection selected(U64 menu, U64 panel) {
    if (!menu || !hasValidShopPanel() || panel!=liveShopPanel.load() ||
        menu!=g_state.shopMenuPtr.load() || !menuType.load() || field<U64>(menu,0)!=menuType.load() ||
        field<U64>(menu,0x108)!=panel || field<unsigned char>(menu,0x100)!=1 ||
        field<unsigned char>(menu,0xD8)!=1) return {};
    const auto count=field<U32>(menu,0xF0);
    const auto page=field<U32>(panel,0xC,~0u);
    if (!count || count>32 || page>1) return {};
    U64 icon{};
    const bool strip=field<unsigned char>(panel,0xD8)==1;
    for (unsigned off=0xA0; strip && off<=0xD0; off+=8) {
        const auto slot=field<U64>(panel,off);
        if (!field<unsigned char>(slot,0x18)) continue;
        if (icon || field<U32>(slot,8)!=2) return {};
        icon=field<U64>(slot,0x10);
        if (!icon) return {};
    }
    // Resolve the current shop owner via the source's 822D4F delegate.
    // VM references can point to the header. Require both backlinks.
    const auto source=field<U64>(menu,0x110);
    std::array<U64,7> refs{};
    if (field<U64>(source,0x30)!=menu || !readVal(field<U64>(source,0x38),refs)) return {};
    for (auto ref:refs) {
        if (ref%8 || !isCanonicalAddr(ref,0x110)) continue;
        for (unsigned headerSize:{0u,8u,16u}) {
            const auto owner=ref+headerSize;
            if (field<U64>(owner,0x48)!=menu) continue;
            const auto ctrl=field<U64>(owner,0xF8);
            if (field<U64>(ctrl,8)!=panel || field<U64>(ctrl,0x80)!=field<U64>(owner,0x88) ||
                !(field<U32>(ctrl,0x28)&64) || field<unsigned short>(ctrl,0x30,65535)!=page ||
                field<int>(field<U64>(ctrl,0x70),0x10,-1)!=0 ||
                field<int>(field<U64>(ctrl,0x78),0x10,-1)!=0) continue;
            const auto id=field<HandleBytes>(ctrl,0x8C);
            const auto model=field<U32>(ctrl,0x88);
            const auto cat=field<U32>(ctrl,0x2C,~0u);
            if (!model || handleZero(id) || id!=field<HandleBytes>(owner,0xE0)) continue;
            const auto context=field<U64>(owner,0x18);
            const auto index=field<U32>(context,0x24,~0u);
            const auto tab=field<U32>(context,0x20,~0u);
            const auto tabs=field<U64>(context,0x30);
            if (field<U32>(tabs,0x10)>1 && field<U32>(field<U64>(tabs,8),0x28,~0u)!=tab)
                return {}; // Cosmetics
            const auto node=categoryNode(context,index);
            const auto key=nodeKey(node);
            U32 tag{};
            if (icon) {
                if (cat>=std::size(categories) || categories[cat].icon!=icon) return {};
                tag=categories[cat].tag;
            } else if (!key) {
                if (g_state.diagnostics() && index!=~0u) {
                    static U64 last{};
                    const auto now=GetTickCount64();
                    if (now>=last+1000) {
                        last=now;
                        log("attachment missing category index=%u first=%u tab=%u count=%u",
                            index,field<U32>(context,0x48),tab,count);
                    }
                }
                return {};
            }
            const auto row=listItem(field<U64>(panel,0x98),0);
            if (!row || (page && (tag!=kMagazineTag || !compareMag.load()))) return {};
            return {panel,row,id,model,tag,index,page,node,key,tab,shopSelection.load()};
        }
    }
    if (g_state.diagnostics()) {
        static U64 nextLog{};
        const auto now=GetTickCount64();
        if (now>=nextLog) {
            nextLog=now+3000;
            log("attachment unresolved menu=%llX source=%llX slot=%llX page=%u",
                menu,source,icon,page);
        }
    }
    return {};
}

// shared::24690A / 02A325. The native returns a span of 24-byte
// records. Copy item keys only, never retain a borrowed native pointer.
struct Members {
    std::array<U32,512> keys{};
    unsigned count{}, nodes{};
    bool contains(U32 key) const {
        return key && std::find(keys.begin(),keys.begin()+count,key)!=keys.begin()+count;
    }
    bool collect(Natives& n,U64 node,unsigned depth=0) {
        const auto key=nodeKey(node);
        const auto shop=field<U32>(node,8);
        if (!key || !shop || depth>4 || ++nodes>32) return false;
        U64 data{}, size{};
        const auto cached=field<U64>(node,0x20);
        if (cached && field<U32>(cached,0x10)==24) {
            // The game's own copy is populated during its icon lookup.
            size=field<U32>(cached,8);
            data=cached+0x28;
        } else if (!n.tryInvoke(0x5A40EA054C33F259ULL,{shop,key,0},data,&size)) return false;
        const auto length=U32(size);
        if (length>keys.size()-count || (length && !isCanonicalAddr(data,24*length))) return false;
        for (U32 i=0;i<length;++i) {
            U32 item{};
            if (!readVal(data+i*24,item)) return false;
            if (item) keys[count++]=item;
        }
        const auto branches=field<U32>(field<U64>(node,0x18),8);
        if (branches>32) return false;
        for (U32 i=0;i<branches;++i) {
            const auto next=child(node,i);
            if (!next || !collect(n,next,depth+1)) return false;
        }
        return true;
    }
};

struct Effect { Stats installed{}, stock{}, raw{}; int rounds{}, standard{}; };
inline bool resolve(Natives& n, const Selection& sel, Effect& e) {
    Members members{};
    const bool mapped=sel.key && members.collect(n,sel.node) && members.count;
    log("attachment row=%u key=%08X tab=%u entries=%u mapped=%d",sel.index,sel.key,sel.tab,members.count,mapped);
    if (!mapped && !sel.tag) return false;
    U64 hi{};
    const auto lo=n.invoke(0x6471F11FF69D8A77ULL,{},&hi);
    if (!(lo|hi)) return false;
    const auto inv=U32(n.invoke(0x5C09919CEC2DCB5DULL,{lo,hi}));
    SlotMap active{}, stock{};
    const auto gun=inspectGun(n,inv,sel.guid,-3,0,&active,&e.raw);
    if (!active.count || !gun.valid || gun.model!=sel.model || !n.ok) return false;
    const auto* meta=resolveModelMeta(n,gun.model);
    if (!meta || !stockParts(n,*meta,stock)) return false;
    SlotMap::Entry part{};
    for (U32 i=0;i<active.count;++i) {
        const auto entry=active.entries[i];
        if (mapped ? !members.contains(entry.item) : !itemHasTag(n,entry.item,sel.tag)) continue;
        if (mapped && sel.tag && !itemHasTag(n,entry.item,sel.tag)) continue;
        if (part.item) return false;
        part=entry;
    }
    if (!part.item || stock.containsItem(part.item)) return false;
    U32 factory{};
    for (U32 i=0;i<stock.count;++i) {
        const auto entry=stock.entries[i];
        if (entry.slotKey!=part.slotKey && !(mapped && members.contains(entry.item)) &&
            !itemHasTag(n,entry.item,sel.tag)) continue;
        if (factory) return false;
        factory=entry.item;
    }
    log("attachment model=%08X tag=%08X installed=%08X stock=%08X",sel.model,sel.tag,part.item,factory);
    if (sel.page) {
        e.rounds=partCapacity(n,part.item);
        if (factory) e.standard=partCapacity(n,factory);
        U64 value{};
        if (!capacity(e.standard) && n.tryInvoke(0xA5B2BE144B19336CULL,{lo,hi,meta->stockPreset},value))
            e.standard=int(value);
        return capacity(e.rounds) && capacity(e.standard) && e.rounds!=e.standard;
    }
    return queryItemEffectDelta(n,part.item,e.installed) && queryItemEffectDelta(n,factory,e.stock);
}

inline Stats baseline(const Stats& live, const Effect& e) {
    Stats base{};
    for (unsigned i=0;i<base.size();++i) {
        // Keep overflow above the cap when reconstruction agrees with the UI.
        const int raw=std::clamp(e.raw[i],0,100)==live[i] ? e.raw[i] : live[i];
        base[i]=std::clamp(raw-e.installed[i]+e.stock[i],0,100);
    }
    return base;
}

// Numeric DD4F05F272E09F28 banner, shared::53FBAB. Never edit a text banner.
struct Numbers {
    int value, delta;
    unsigned char visible, up, down, pad[5];
    int color;
};
static_assert(offsetof(Numbers,color)==0x10 && sizeof(Numbers)==20);
inline bool numeric(U64 panel,U64 row,Numbers& data) {
    const auto list=field<U64>(panel,0x98);
    return field<int>(panel,0xC)==1 && listItem(list,0)==row &&
        field<U32>(listWrapper(list,0),0x10)==0x5BB7D812u &&
        field<U32>(row,8)==GameHash::kMagSize && readVal(row+0x18,data) &&
        writable(row+0x18,sizeof(data));
}
inline void setNumbers(U64 row,const Numbers& data) {
    if (writeVal(row+0x18,data))
        for (unsigned off:{0x18u,0x1Cu,0x21u,0x22u,0x28u,0x20u}) ui.notify(row+off);
}
inline Selection focus{};
inline ShopBars edits{};
inline Numbers original{}, applied{};
inline U64 after{};
inline bool done{};
inline unsigned attempts{};
inline void reset(U64 panel,bool followRows=false) {
    if (!focus.panel) return;
    if (followRows) edits.panel=panel;
    edits.restore(panel,followRows);
    Numbers current{};
    const auto row=followRows ? listItem(field<U64>(panel,0x98),0) : focus.row;
    if (applied.visible && ui.notify && (panel==focus.panel || followRows) &&
        field<U64>(panel,0)==shopPanelType.load() && numeric(panel,row,current) &&
        !std::memcmp(&current,&applied,sizeof(current))) setNumbers(row,original);
    focus={}; applied={}; done=false; after=0; attempts=0;
}

inline void tick(const vise_host_api_v1* api,U64 menu,U64 now,WriteBar write) {
    const auto panel=liveShopPanel.load();
    if (!menu || !g_state.shopMenuOpen.load() || !compareCatalog.load() || !ui.notify || !write || g_state.inStorageTab.load()) {
        reset(panel);
        return;
    }
    const auto sel=selected(menu,panel);
    Numbers shown{};
    const bool lost=done && sel.panel && (applied.visible ?
        (!numeric(panel,sel.row,shown) || std::memcmp(&shown,&applied,sizeof(shown))!=0) :
        !edits.intact(panel));
    if (sel!=focus || lost) {
        // Follow moved rows only on the confirmed category screen of the
        // same weapon. Never adopt another row inside the native preview.
        reset(panel,sel.panel && sel.guid==focus.guid && sel.page==focus.page);
        focus=sel;
        after=now+50; // let asynchronous highlights and row notifications settle
        if (sel.panel) log("attachment focus model=%08X tag=%08X page=%u key=%08X index=%u",sel.model,sel.tag,sel.page,sel.key,sel.index);
        return;
    }
    if (!sel.panel || done || now<after) return;
    after=now+250;
    Pending p{};
    BarSet bars{};
    if (sel.page) {
        if (!numeric(panel,sel.row,original) || original.visible || original.delta) return;
    } else {
        const auto list=field<U64>(panel,0x98);
        for (unsigned i=0;i<4;++i) p.bars[i]=listItem(list,i);
        if (!readNeutralBars(panel,p,bars)) return;
    }
    Effect e{};
    Natives n{api};
    querying=true;
    const bool ok=resolve(n,sel,e);
    querying=false;
    if (sel!=selected(menu,panel)) { reset(panel); return; }
    if (!ok) {
        // The inventory and category tree may finish updating after focus.
        // Retry once, including when returning from a purchase.
        if (++attempts<2) return;
        done=true;
        log("attachment skipped model=%08X tag=%08X page=%u",sel.model,sel.tag,sel.page);
        return;
    }
    if (sel.page) {
        Numbers check{};
        if (!numeric(panel,sel.row,check) || std::memcmp(&check,&original,sizeof(check))) return;
        applied=original;
        applied.value=e.rounds;
        applied.delta=std::abs(e.rounds-e.standard);
        applied.visible=1;
        applied.up=e.rounds>e.standard;
        applied.down=e.rounds<e.standard;
        applied.color=applied.down;
        setNumbers(sel.row,applied);
        done=true;
    } else if (readNeutralBars(panel,p,bars)) {
        const auto base=baseline(bars.live,e);
        edits.apply(panel,p,bars.live,base,write);
        done=true;
        log("attachment key=%08X delta10=%d,%d,%d,%d",sel.key,bars.live[0]-base[0],
            bars.live[1]-base[1],bars.live[2]-base[2],bars.live[3]-base[3]);
    }
}
} // namespace parts
