/* toolbox.c - Toolbox trap dispatch (m68k_trap) -> QuickDraw/Event/Memory HAL.
 *
 * Toolbox (Pascal) traps read arguments the lifted code pushed onto the 68k
 * stack (pointers reference M.mem); results are pushed back. OS traps (Memory
 * Manager) use registers (D0/A0). Only the traps Shufflepuck exercises are
 * implemented; the rest log once so the boot trace is legible. */
#include "macrecomp/language.h"
#include "macrecomp/m68k.h"
#include "macrecomp/toolbox.h"
#include "macrecomp/train_motion.h"
#include "macrecomp/residential.h"
#include "macrecomp/music.h"
#include "font5x7.h"
#include "rail_topology.h"
#include "macrecomp/color_pict.h"
#include <time.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ---- Pascal stack helpers ---- */
static uint16_t pop16(void){ uint16_t v=(uint16_t)m68k_r16(SP); SP+=2; return v; }
static uint32_t pop32(void){ uint32_t v=m68k_r32(SP); SP+=4; return v; }
/* Pascal function results. The caller reserved the result slot *below* the
 * arguments, so once every argument is popped SP points straight at it.
 * Write there -- pushing would leave SP two bytes short and put the result
 * where nothing reads it. */
static void ret16(uint16_t v){ m68k_w16(SP,v); }
/* A Pascal Boolean result occupies the 2-byte result slot but is read as a
 * BYTE at the slot's address -- compiled code does `move.b (a7)+,d0`, which on
 * a big-endian machine takes the HIGH byte. Returning it with ret16 puts the
 * value in the low byte, so every Boolean trap reads as false however correct
 * the answer was. */
static void retbool(int v){ m68k_w16(SP, v ? 0x0100u : 0x0000u); }
static void ret32(uint32_t v){ m68k_w32(SP,v); }
/* A Point argument is passed by value in a long: v in the high word, h in the low. */
static void pt_unpack(uint32_t v, int *h, int *vv){ *vv=(int16_t)(v>>16); *h=(int16_t)(v&0xFFFF); }

static Rect rd_rect(uint32_t p){ Rect r; r.top=(int16_t)m68k_r16(p); r.left=(int16_t)m68k_r16(p+2);
    r.bottom=(int16_t)m68k_r16(p+4); r.right=(int16_t)m68k_r16(p+6); return r; }
static void wr_rect(uint32_t p,const Rect*r){ m68k_w16(p,r->top); m68k_w16(p+2,r->left);
    m68k_w16(p+4,r->bottom); m68k_w16(p+6,r->right); }

/* The baseAddr that marks "the screen" (qd_fb) rather than an offscreen buffer
 * in M.mem. This used to be the constant 1, which worked only as long as nobody
 * looked at it: a title that keeps its own copy of the screen base and asserts
 * its port still points there compares a real pointer against 1 and concludes
 * the port has been redirected. HyperCard does exactly that and stops with
 * "Unexpected error 123452". So the screen gets a genuine block of guest memory,
 * sized like a real 1-bit screen, and QuickDraw draws straight into it -- it is
 * the framebuffer, not just an address for comparisons to hold against. */
static uint32_t heap_alloc(uint32_t sz);
static uint32_t g_screen_base,g_qd_globals;
uint32_t mr_screen_base(void);
static uint32_t screen_base(void){
    if(!g_screen_base){ g_screen_base = heap_alloc((uint32_t)QD_MAX_H * (QD_MAX_W/8));
        if(getenv("MRTRACE")) fprintf(stderr, "  screen base %06x, %d x %d, rowBytes %d\n",
                                      g_screen_base, QD_W, QD_H, QD_W/8); }
    return g_screen_base;
}
/* The platform layer needs it too: a title that blits with its own code
 * writes into this block, and so does QuickDraw. */
uint32_t mr_screen_base(void){ return screen_base(); }
static uint32_t g_front_win;   /* the one card window, for FindWindow */
static int g_update_pending;   /* an updateEvt the app has not been given yet */
static int g_peek_valid, g_peek_what, g_peek_msg, g_peek_h, g_peek_v;

/* WindowRecord past the 108-byte GrafPort: windowKind(108,2), visible(110,1),
 * hilited(111,1), goAwayFlag(112,1), spareFlag(113,1), strucRgn(114,4),
 * contRgn(118,4), updateRgn(122,4). */
#define WR_UPDATERGN 122
static uint32_t rgn_alloc(void);
static Rect rd_rect(uint32_t p);
static void rgn_put(uint32_t h, const Rect *r);
static Rect rgn_get(uint32_t h);
static int rect_empty(const Rect *r);
static uint32_t g_cur_port;
/* An update event is only half the story: having been told to repaint, a Mac
 * application asks EmptyRgn(theWindow->updateRgn) whether there is anything to
 * repaint, and a window with no update region at all answers "no" and draws
 * nothing. So the region has to exist and has to say what is dirty. */
/* GrafPort: device(0,2), portBits(2,14), portRect(16,8), visRgn(24,4),
 * clipRgn(28,4). A port whose visRgn is null reads back as an empty rect, and a
 * title that intersects against it to decide what to draw concludes nothing is
 * visible and draws nothing. Both regions have to exist and cover the port. */
static void port_regions(uint32_t p, const Rect *r){
    if(!p) return;
    for(int off = 24; off <= 28; off += 4){
        uint32_t rgn = m68k_r32(p + off);
        if(!rgn){ rgn = rgn_alloc(); if(!rgn) continue; m68k_w32(p + off, rgn); }
        rgn_put(rgn, r);
    }
}
/* Every window, not just the front one. A title can have several open and
 * paints each from its own update event; tracking one meant only one of
 * HyperCard's four was ever told to repaint -- and it was not the card. */
#define MAX_WINS 32
static uint32_t g_wins[MAX_WINS]; static int g_nwins;
static int g_win_pending[MAX_WINS];
static int g_win_activate[MAX_WINS];
static int g_win_tool[MAX_WINS];
static uint32_t toolbar_handler_entry,toolbar_button_table;
void mr_set_toolbar_entry(uint32_t entry,uint32_t table){toolbar_handler_entry=entry;toolbar_button_table=table;}
static int toolbar_context(void){
    if(!toolbar_handler_entry)return 0;
    for(int i=0;i<g_shadow_sp&&i<512;i++)if(g_shadow[i]==toolbar_handler_entry)return 1;
    return 0;
}
static int g_win_proc[MAX_WINS];   /* owes an activateEvt */
/* Where each window actually sits on screen. NewWindow is handed global
 * bounds and this HAL used to keep only the local portRect, so nothing knew
 * one window from another by position -- and FindWindow, having nothing to go
 * on, named the most recently created window for every click. HyperCard makes
 * five (the card plus its palettes), so every click was attributed to a
 * palette and the card never saw one. */
static Rect g_win_bounds[MAX_WINS];
static int win_index(uint32_t w){
    for(int i=0;i<g_nwins;i++) if(g_wins[i]==w) return i;
    if(g_nwins < MAX_WINS){ g_wins[g_nwins]=w;g_win_proc[g_nwins]=-1;g_win_pending[g_nwins]=0;g_win_tool[g_nwins]=0;
        rect_set(&g_win_bounds[g_nwins],0,0,QD_W,QD_H); return g_nwins++; }
    return -1;
}
/* Record the clip in the current port so SetPort can restore it. */
static void port_set_clip(const Rect *r){
    if(!g_cur_port) return;
    uint32_t rgn = m68k_r32(g_cur_port + 28);
    if(!rgn){ rgn = rgn_alloc(); if(!rgn) return; m68k_w32(g_cur_port + 28, rgn); }
    rgn_put(rgn, r);
}
/* Every visible window owes a repaint, and the app owes itself an updateEvt
 * to do it -- called when something drawn over them goes away. */
static void win_dirty(uint32_t w, int dirty);
static void dlg_expose_behind(void){
    for(int i = 0; i < g_nwins; i++)
        if(g_wins[i] && m68k_r8(g_wins[i] + 110)) win_dirty(g_wins[i], 1);
    g_update_pending = 1;
}
static void win_dirty(uint32_t w, int dirty){
    if(!w) return;
    uint32_t rgn = m68k_r32(w + WR_UPDATERGN);
    if(!rgn){ rgn = rgn_alloc(); if(!rgn) return; m68k_w32(w + WR_UPDATERGN, rgn); }
    int i = win_index(w);
    if(dirty){ Rect r = rd_rect(w + 16); rgn_put(rgn, &r); if(i>=0) g_win_pending[i]=1; }
    else { Rect z = {0,0,0,0}; rgn_put(rgn, &z); if(i>=0) g_win_pending[i]=0; }
}
/* declared above, next to the port helpers */
/* BitMap layout: baseAddr(4), rowBytes(2), bounds Rect(8: top,left,bottom,right) */
static void bitmap_screen(uint32_t bm){ m68k_w32(bm,screen_base()); m68k_w16(bm+4,QD_W/8);
    Rect s={0,0,QD_H,QD_W}; wr_rect(bm+6,&s); }
static void set_target_from_bitmap(uint32_t bm){
    uint32_t base=m68k_r32(bm); int rb=(int)(m68k_r16(bm+4)&0x3FFF);
    int bt=(int16_t)m68k_r16(bm+6),  bl=(int16_t)m68k_r16(bm+8);
    int bb=(int16_t)m68k_r16(bm+10), br=(int16_t)m68k_r16(bm+12);
    qd_set_port(base==screen_base() || base==0, base, rb, bl, bt, br, bb);
}

/* ---- bump heap inside M.mem (NewPtr/NewHandle) ---- */
static uint32_t heap_ptr = 0, heap_end = 0;
typedef struct { uint32_t base,length; } HeapAllocation;
static HeapAllocation *allocations;
static size_t allocation_count,allocation_capacity;

static void record_allocation(uint32_t base,uint32_t length) {
    if(allocation_count==allocation_capacity) {
        size_t next=allocation_capacity?allocation_capacity*2:1024;
        void *storage=realloc(allocations,next*sizeof(*allocations));
        if(!storage)return;
        allocations=storage;allocation_capacity=next;
    }
    allocations[allocation_count++]=(HeapAllocation){base,length};
}

static void heap_init(void){
    heap_ptr = 0x00800000; heap_end = 0x01E00000;        /* 8..30 MB */
    if(M.memsize < heap_end){                            /* smaller guest: top half */
        heap_ptr = M.memsize/2; heap_end = M.memsize;
    }
}
/* Bounds-checked against M.memsize as well as the heap end: the zero-fill below
 * touches M.mem directly, so an out-of-range block would run off the buffer
 * rather than being dropped the way m68k_w8 would drop it. */
/* What is left, which is what FreeMem and friends should be reporting. */
static uint32_t heap_free(void){
    uint32_t top = heap_end < M.memsize ? heap_end : M.memsize;
    return heap_ptr < top ? top - heap_ptr : 0;
}
static uint32_t heap_alloc(uint32_t sz){
    uint32_t requested=sz;
    if(sz>UINT32_MAX-3)return 0;
    sz = (sz+3)&~3u;
    if(!sz || sz > heap_end || heap_ptr > heap_end - sz || heap_ptr + sz > M.memsize){
        /* Say so once. A title that cannot allocate puts up "out of memory"
         * and stops, and without this there is nothing to connect that dialog
         * to the heap actually running dry. */
        static int said = 0;
        if(!said++) fprintf(stderr, "m68k: heap exhausted asking for %u bytes "
                                    "(%u of %u used)\n",
                            sz, heap_ptr - 0x00800000u, heap_end - 0x00800000u);
        return 0;
    }
    uint32_t p = heap_ptr; heap_ptr += sz;
    memset(M.mem + p, 0, sz);
    record_allocation(p,requested);
    return p;
}

/* Handle sizes are recorded next to the handle (see hsz_set below); resources
 * need it too, so declare it here. */
static void hsz_set(uint32_t h, uint32_t sz);

/* ---- Resource Manager: serve the app's own extracted resources ---- */
typedef struct { int file; char type[6]; int id; const uint8_t *data; int len; uint32_t handle;
                 const uint8_t *name; int namelen; } Res;
static Res g_res[6000]; static int g_nres;
static int g_curres = 1;                  /* 1 = the application's own fork */

void res_clear_file(int refnum){
    int keep=0;
    for(int i=0;i<g_nres;i++)if(g_res[i].file!=refnum)g_res[keep++]=g_res[i];
    g_nres=keep;
}
void res_add_file_named(int refnum, const char *type, int id,
                        const uint8_t *data, int len,
                        const uint8_t *name, int namelen){
    if(g_nres>=(int)(sizeof g_res/sizeof*g_res)) return;
    Res *r=&g_res[g_nres++]; int i=0;
    for(;i<5&&type[i];i++) r->type[i]=type[i];
    while(i>0&&r->type[i-1]==' ') i--;           /* strip trailing spaces */
    r->type[i]=0; r->file=refnum; r->id=id; r->data=data; r->len=len; r->handle=0;
    r->name=name; r->namelen=namelen;
}
void res_add_file(int refnum, const char *type, int id, const uint8_t *data, int len){
    res_add_file_named(refnum, type, id, data, len, 0, 0);
}
void res_add(const char *type, int id, const uint8_t *data, int len){
    res_add_file(1, type, id, data, len);
}
void res_use_file(int refnum){ if(refnum) g_curres = refnum; }
int  res_cur_file(void){ return g_curres; }
static void type4(uint32_t t, char *out){ /* 'PICT' long -> stripped string */
    out[0]=t>>24; out[1]=t>>16; out[2]=t>>8; out[3]=t; out[4]=0;
    int n=4; while(n>0&&out[n-1]==' ') out[--n]=0;
}
/* Search the current resource file first, then the application's own fork --
 * the Resource Manager's chain, shortened to the two links that exist here. A
 * stack's own icons and scripts must win over HyperCard's. */
static void mr_text_probe(const char *tag);
/* The half of res_get that turns a found resource into a handle. Named lookup
 * needs exactly this and none of the id search around it. */
static void hsz_set(uint32_t h, uint32_t sz);
static uint32_t res_get_named(Res *r){
    if(!r->handle){
        uint32_t p = heap_alloc(r->len);
        for(int k = 0; k < r->len; k++) M.mem[p+k] = r->data[k];
        uint32_t h = heap_alloc(4); m68k_w32(h, p); r->handle = h;
        hsz_set(h, (uint32_t)r->len);
    }
    return r->handle;
}

/* Enumeration walks the Resource Manager's chain, and the chain hides
 * duplicates: a resource in the current file shadows one with the same type
 * and id in the application's. Counting and indexing every registered
 * resource instead -- across every open fork, shadowed or not -- gives a count
 * that disagrees with what indexing returns, and an index that resolves the
 * wrong file's copy or none at all. HyperCard enumerates XFCN and XCMD this
 * way to learn the external names it will accept, so the ones it misses stay
 * unknown words: `accUpdate( 4, ... )` then parses as a bare variable and the
 * statement dies on the paren. `one` restricts to the current file, which is
 * what the Get1/Count1 forms mean. */
static int res_shadowed(Res *r, int curfile){
    if(r->file == curfile) return 0;
    for(int i = 0; i < g_nres; i++)
        if(g_res[i].file == curfile && g_res[i].id == r->id
           && strcmp(g_res[i].type, r->type) == 0) return 1;
    return 0;
}
static Res *res_chain_nth(const char *want, int ix, int one){
    int n = 0;
    for(int pass = 0; pass < 2; pass++){
        int f = pass == 0 ? g_curres : 1;
        if(pass == 1 && (one || g_curres == 1)) break;
        for(int i = 0; i < g_nres; i++){
            Res *r = &g_res[i];
            if(r->file != f || strcmp(r->type, want) != 0) continue;
            if(pass == 1 && res_shadowed(r, g_curres)) continue;
            if(ix > 0 && ++n == ix) return r;
            if(ix <= 0) n++;
        }
    }
    return ix > 0 ? 0 : (Res *)(intptr_t)n;   /* ix<=0: n is the count */
}
static int res_chain_count(const char *want, int one){
    int n = 0;
    for(int pass = 0; pass < 2; pass++){
        int f = pass == 0 ? g_curres : 1;
        if(pass == 1 && (one || g_curres == 1)) break;
        for(int i = 0; i < g_nres; i++){
            Res *r = &g_res[i];
            if(r->file != f || strcmp(r->type, want) != 0) continue;
            if(pass == 1 && res_shadowed(r, g_curres)) continue;
            n++;
        }
    }
    return n;
}

static int16_t resource_error;
static uint32_t res_get(uint32_t typelong, int id){
    char want[5]; type4(typelong,want);
    /* HyperTalk syntax errors are STR# 1002. Probe here rather than at the
     * ParamText that finally shows the text: this is ~8 frames closer to the
     * parser, where its cursor is still on the stack. */
    if(getenv("MRPARSE") && typelong==0x53545223u && id==1002) mr_text_probe("STR#1002");
    for(int pass=0; pass<2; pass++){
      int wantfile = pass==0 ? g_curres : 1;
      if(pass==1 && g_curres==1) break;
      for(int i=0;i<g_nres;i++){
        if(g_res[i].file==wantfile && g_res[i].id==id && strcmp(g_res[i].type,want)==0){
            Res *r=&g_res[i];
            if(!r->handle){                       /* lazy: copy into M.mem, make a handle */
                uint32_t p=heap_alloc(r->len); for(int k=0;k<r->len;k++) M.mem[p+k]=r->data[k];
                uint32_t h=heap_alloc(4); m68k_w32(h,p); r->handle=h;
                /* A resource handle is a handle like any other: GetHandleSize
                 * must answer for it. Without this it reports 0, and a caller
                 * that asks how big a resource is concludes it is empty. */
                hsz_set(h, (uint32_t)r->len);
            }
            if(getenv("MRTRACE")) fprintf(stderr, "  res '%s' %d (file %d) -> %06x\n",
                                          want, id, wantfile, r->handle);
            if(r->handle&&r->len==64*112*2&&!strcmp(want,"MPms"))
                mr_storage_open(fs_document_path(wantfile));
            resource_error = r->handle ? 0 : -108;
            return r->handle;
        }
      }
    }
    /* A miss is the interesting case: a title that cannot find a resource it
     * requires usually quits rather than complains, so this is often the last
     * useful thing in a log. */
    if(getenv("MRTRACE")) fprintf(stderr, "  res '%s' %d -> MISSING\n", want, id);
    resource_error=-192;
    return 0;
}

/* ---- trap normalization: strip auto-pop / flag bits ---- */
/* Toolbox traps ($A800-$ABFF) carry a 10-bit trap number. OS traps carry a
 * 9-bit number with the flag bits above it -- bit 9 is "clear", bit 10 "sys" --
 * so NewHandle is $A122 and NewHandleClear $A322. Masking OS traps with $FF
 * folds $A122 onto $A022, which is not a trap at all. */
static uint16_t norm(uint16_t w){ return (w&0x0800)?(0xA800|(w&0x03FF)):(0xA000|(w&0x01FF)); }

/* ---- regions ----
 * A Region is rgnSize(2) + rgnBBox(8). We store rectangular regions only:
 * rgnSize stays 10 and there is never any scanline data.
 * ponytail: a non-rectangular region degrades to its bounding box. Real region
 * algebra (inversion-point encoding) only matters for a title that clips to a
 * non-rectangular shape; write it when one turns up. */
static int rect_empty(const Rect *r){ return r->right<=r->left || r->bottom<=r->top; }
static int rect_covers(const Rect *a, const Rect *b){   /* a fully contains b */
    return !rect_empty(b) && a->left<=b->left && a->top<=b->top
        && a->right>=b->right && a->bottom>=b->bottom;
}
static uint32_t rgn_alloc(void){
    uint32_t rp=heap_alloc(10), h=heap_alloc(4);
    if(rp){ Rect z={0,0,0,0}; m68k_w16(rp,10); wr_rect(rp+2,&z); }
    if(h) m68k_w32(h,rp);
    return h;
}
static Rect rgn_get(uint32_t h){
    Rect z={0,0,0,0}; if(!h) return z;
    uint32_t rp=m68k_r32(h); if(!rp) return z;
    return rd_rect(rp+2);
}
static void rgn_put(uint32_t h, const Rect *r){
    if(!h) return; uint32_t rp=m68k_r32(h); if(!rp) return;
    m68k_w16(rp,10); wr_rect(rp+2,r);
}

/* ---- handle sizes ----
 * The bump heap never frees, so a handle's size is simply recorded next to it.
 * ponytail: linear scan. Swap for a hash if a title allocates thousands. */
/* Open-addressed, grows on demand. This was a fixed 4096 entries searched
 * linearly, which fails twice over on a real title: HyperCard allocates far
 * more handles than that, so the table filled and every handle after it
 * reported size 0 -- SetHandleSize took its "unknown" path, HandToHand copied
 * nothing and GetHandleSize lied, all silently and all only once a run had been
 * going a while. The linear scan was also O(n) on a trap called constantly.
 * Entries are never removed: the heap below never frees, so an address is never
 * reused. */
typedef struct { uint32_t h, size; } HSz;
static HSz *g_hsz;
static uint32_t g_hsz_cap, g_hsz_n;
static uint32_t hsz_slot(uint32_t h){          /* index of h, or of a free slot */
    uint32_t m = g_hsz_cap - 1, i = (h * 2654435761u) & m;
    while(g_hsz[i].h && g_hsz[i].h != h) i = (i + 1) & m;
    return i;
}
static void hsz_grow(void){
    uint32_t ncap = g_hsz_cap ? g_hsz_cap * 2 : 8192;
    void *nt = calloc(ncap, sizeof *g_hsz);
    if(!nt) return;                            /* keep the old table rather than lose it */
    HSz *old = g_hsz; uint32_t ocap = g_hsz_cap;
    g_hsz = nt; g_hsz_cap = ncap;
    for(uint32_t i=0;i<ocap;i++) if(old[i].h) g_hsz[hsz_slot(old[i].h)] = old[i];
    free(old);
}
static void hsz_set(uint32_t h, uint32_t sz){
    if(!h) return;
    if(g_hsz_n * 10 >= g_hsz_cap * 7) hsz_grow();
    if(!g_hsz_cap) return;
    uint32_t i = hsz_slot(h);
    if(!g_hsz[i].h){ g_hsz[i].h = h; g_hsz_n++; }
    g_hsz[i].size = sz;
}
static uint32_t hsz_get(uint32_t h){
    if(!h || !g_hsz_cap) return 0;
    uint32_t i = hsz_slot(h);
    return g_hsz[i].h == h ? g_hsz[i].size : 0;
}
/* Zero is a real size, so "not in the table" has to be asked separately --
 * otherwise an unrecorded handle looks empty and gets treated as one. */
static int hsz_known(uint32_t h){
    if(!h || !g_hsz_cap) return 0;
    return g_hsz[hsz_slot(h)].h == h;
}

int mr_handle_allocation(uint32_t address, uint32_t *base, uint32_t *length) {
    for (uint32_t i=0;i<g_hsz_cap;i++) {
        if (!g_hsz[i].h || !g_hsz[i].size) continue;
        uint32_t p=m68k_r32(g_hsz[i].h), n=g_hsz[i].size;
        if (p && p<M.memsize && n<=M.memsize-p && address>=p && address-p<n) {
            *base=p; *length=n; return 1;
        }
    }
    size_t lo=0,hi=allocation_count;
    while(lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        HeapAllocation a=allocations[mid];
        if(address<a.base) hi=mid;
        else if(address-a.base>=a.length) lo=mid+1;
        else { *base=a.base;*length=a.length;return 1; }
    }
    return 0;
}

/* ---- dialogs ---- */
#define DLG_ARENA (64u * 304u)          /* MAX_ITEMS * ITEM_SLOT in dialog.c */
static void repair_window_list(void);
static uint32_t g_front_dlg = 0;
static uint32_t make_dialog(uint32_t dstor, uint32_t ditl, const Rect *bounds){
    uint32_t d = dstor ? dstor : heap_alloc(256);
    if(!d) return 0;
    m68k_w32(d+140,0);                                   /* fresh WindowRecord control list */
    bitmap_screen(d+2);                                  /* GrafPort.portBits */
    Rect pr; rect_set(&pr, 0, 0, bounds->right-bounds->left, bounds->bottom-bounds->top);
    wr_rect(d+16, &pr);                                  /* GrafPort.portRect */
    uint32_t arena = heap_alloc(DLG_ARENA);
    dlg_new(d, ditl, arena, arena + DLG_ARENA);
    dlg_set_bounds(d, bounds);        /* DITL boxes are window-local */
    g_front_dlg=d;g_cur_port=d;
    int idx=win_index(d);if(idx>=0){g_win_bounds[idx]=*bounds;g_win_tool[idx]=toolbar_context();}
    m68k_w16(d+108,2);m68k_w8(d+110,1);m68k_w8(d+111,1);g_front_win=d;repair_window_list();
    return d;
}

static uint32_t g_rand = 0x12345678u;    /* Random(): deterministic by design */

/* ---- low-memory globals ----
 * Classic Mac code reads these addresses directly rather than through a trap,
 * so the HAL has to populate them or the app sees a machine made of zeroes.
 * HyperCard's "requires more recent ROMs" check is exactly this: it reads
 * ROM85 and the ROM version word at ROMBase+8. */
#define LM_MEMTOP    0x0108
#define LM_TICKS     0x016A
#define LM_TIME      0x020C   /* seconds since 1904-01-01, local */
#define LM_ROM85     0x028E
#define LM_ROMBASE   0x02AE
#define LM_SCRNBASE  0x0824
#define LM_SCREENROW 0x0106   /* bytes per screen row */
#define LM_JSWAPFONT 0x08E0   /* Font Manager's FMSwapFont vector */
#define LM_WIDTHPTR  0x0B10   /* -> the current font's width table */
#define LM_SCRVRES   0x0102
#define LM_SCRHRES   0x0104
#define LM_MBARHEIGHT 0x0BAA
#define LM_CURRENTA5 0x0904

/* FMSwapFont, which the Font Manager publishes through the low-memory vector
 * at $08E0 rather than a trap. Left null, `jsr (a0)` on it calls address zero:
 * the call does nothing *and* pops none of its arguments, so four bytes stay on
 * the stack. HyperCard's fn_17_1818 then restores its saved registers from the
 * wrong slots and the HyperTalk it is compiling falls apart several frames
 * later -- "Can't understand arguments to command put".
 *
 * ponytail: one fixed bitmap font, so the answer never varies; a real
 * implementation would consult the FOND. Scaling is reported as 1:1, which is
 * what the caller checks numer against denom to find out. */
#define HAL_FMSWAPFONT 0x00F00000u
static uint32_t g_fmout, g_widths;
static void hal_fmswapfont(uint32_t entry){
    (void)entry;
    /* m68k_call has already pushed its return sentinel, so the argument is
     * under it -- lift it out of the way rather than popping the sentinel. */
    uint32_t ret = pop32();
    uint32_t in = pop32();                 /* FMInput* */
    if(!g_fmout) g_fmout = heap_alloc(26); /* FMOutput */
    uint32_t o = g_fmout;
    for(int i = 0; i < 26; i++) m68k_w8(o+i, 0);
    m68k_w16(o + 0, 0);                    /* errNum  */
    m68k_w32(o + 2, 0);                    /* fontHandle: we draw our own font */
    m68k_w8 (o + 13, 9);                   /* ascent  */
    m68k_w8 (o + 14, 3);                   /* descent */
    m68k_w8 (o + 15, (uint8_t)qd_text_width(1));  /* widMax */
    m68k_w8 (o + 16, 1);                   /* leading */
    m68k_w8 (o + 17, in ? (uint8_t)m68k_r8(in + 4) : 0);  /* curStyle <- face */
    m68k_w32(o + 18, 0x00010001u);         /* numer 1:1 */
    m68k_w32(o + 22, 0x00010001u);         /* denom 1:1 -- unscaled */
    /* And the part that is not in the record: FMSwapFont leaves a pointer to
     * the current font's width table in low memory at $0B10, as 256 Fixed
     * entries indexed by character code. HyperCard word-wraps straight out of
     * it --  `lsl.w #2,d0; add.l (a3,d0.w),d3` against the field width -- so
     * with no table the widths are whatever the heap held and a line breaks
     * after one character. Every glyph this HAL draws advances the same
     * GLYPH_W, so the table is flat and agrees with qd_text_width by
     * construction. */
    if(!g_widths){
        g_widths = heap_alloc(256 * 4);
        uint32_t fixed = (uint32_t)qd_text_width(1) << 16;
        for(int i = 0; i < 256; i++) m68k_w32(g_widths + 4u*i, fixed);
    }
    m68k_w32(LM_WIDTHPTR, g_widths);
    ret32(o);                              /* into the caller's result slot */
    SP -= 4; m68k_w32(SP, ret);
    m68k_rts();
}

/* The clock. Classic Mac code reads this straight out of low memory rather
 * than through a trap -- HyperCard's Home stack does `put the time into card
 * field "Time"` on every idle and never calls ReadDateTime -- so leaving it at
 * zero shows 1904 and, worse, shows the *same* wrong time for ever. Seconds
 * since 1904-01-01 local; the Unix epoch is 2082844800 seconds later. */
#define MAC_EPOCH_DELTA 2082844800u
static void time_refresh(void){
    time_t now = time(0);
    struct tm lt, ut;
    { struct tm *p = localtime(&now); if(!p) return; lt = *p; }
    { struct tm *p = gmtime(&now);    if(!p) return; ut = *p; }
    /* mktime reads its argument as local time, so feeding it the UTC breakdown
     * yields a value short by exactly the UTC offset. That difference is the
     * offset, DST included, without needing a platform-specific timezone call. */
    lt.tm_isdst = -1; ut.tm_isdst = -1;
    long off = (long)difftime(mktime(&lt), mktime(&ut));
    m68k_w32(LM_TIME, (uint32_t)(now + off) + MAC_EPOCH_DELTA);
}

static void lowmem_init(void){
    /* Reserve the application zone record and expose actual heap bounds. */
    uint32_t application_zone = heap_alloc(64);
    m68k_w32(0x2AA, application_zone);
    m68k_w32(0x130, heap_end);
    uint32_t rom = heap_alloc(256);          /* a stand-in ROM header */
    m68k_w16(LM_ROM85, 0x007F);              /* 128K ROM or later: high bit clear */
    m68k_w32(LM_ROMBASE, rom);
    m68k_w16(rom + 8, 0x0276);               /* ROM version word: Mac SE */
    m68k_w32(LM_MEMTOP, M.memsize);
    m68k_w32(LM_SCRNBASE, screen_base());
    /* ScreenRow is how a title steps from one screen row to the next when it
     * blits with its own code rather than through CopyBits. Left at zero it
     * multiplies every row offset by nothing, so every row lands on the first
     * one and the picture never appears -- which is exactly what HyperCard's
     * card blitter was doing. */
    m68k_w16(LM_SCREENROW, QD_W/8);
    m68k_w16(LM_SCRVRES, 72); m68k_w16(LM_SCRHRES, 72);
    m68k_w16(LM_MBARHEIGHT, 20);
    m68k_w32(LM_TICKS, 0);
    /* Sound Manager low-memory globals and the system VBL queue. */
    m68k_w32(0x266,0x700000);
    m68k_w32(0x1d4,0x700400);m68k_w8(0x700400,0x80);
    memset(M.mem+0x700000,0x80,740);
    m68k_w32(0x162,0x700410);m68k_w32(0x166,0x700410);
    m68k_w16(0x700414,1);
    time_refresh();
    m68k_w32(LM_CURRENTA5, M.a[5]);
    m68k_register(HAL_FMSWAPFONT, HAL_FMSWAPFONT + 2, hal_fmswapfont);
    m68k_w32(LM_JSWAPFONT, HAL_FMSWAPFONT);
}

/* A 4-bit indexed main device. The guest sees standard GDevice, PixMap,
 * and ColorTable records. The backing buffer is also the renderer input. */
static uint32_t color_device, current_device, color_pixels, color_table;
static uint32_t color_row_bytes;

static uint32_t main_color_device(void) {
    if (color_device) return color_device;
    color_row_bytes=(QD_W+1u)/2u;
    if (!getenv("MR_COLOR_PROBE")) return 0;
    uint32_t pixels=heap_alloc((uint32_t)QD_MAX_W/2*QD_MAX_H);
    uint32_t table = heap_alloc(8 + 16 * 8), table_handle = heap_alloc(4);
    uint32_t pixmap = heap_alloc(50), pixmap_handle = heap_alloc(4);
    uint32_t device = heap_alloc(62), device_handle = heap_alloc(4);
    if (!pixels || !table || !table_handle || !pixmap || !pixmap_handle || !device || !device_handle) return 0;
    static const uint32_t standard_colors[16] = {
        0xffffff,0xffff00,0xff8000,0xff0000,0xff00ff,0x800080,0x0000ff,0x00ffff,
        0x00ff00,0x008000,0x804000,0xc08040,0xcccccc,0x999999,0x555555,0x000000
    };
    m68k_w32(table_handle, table);
    hsz_set(table_handle,8+16*8);
    m68k_w16(table+4, 0x8000);       /* device color table */
    m68k_w16(table+6, 15);
    for (unsigned i=0; i<16; i++) {
        uint32_t entry=table+8+8*i, rgb=standard_colors[i];
        m68k_w16(entry, i);
        m68k_w16(entry+2, ((rgb>>16)&255)*257);
        m68k_w16(entry+4, ((rgb>>8)&255)*257);
        m68k_w16(entry+6, (rgb&255)*257);
    }
    Rect bounds={0,0,QD_H,QD_W};
    m68k_w32(pixmap_handle, pixmap);
    hsz_set(pixmap_handle,50);
    m68k_w32(pixmap, pixels);
    m68k_w16(pixmap+4, 0x8000|color_row_bytes);
    wr_rect(pixmap+6,&bounds);
    m68k_w32(pixmap+22, 72u<<16);
    m68k_w32(pixmap+26, 72u<<16);
    m68k_w16(pixmap+32, 4);
    m68k_w16(pixmap+34, 1);
    m68k_w16(pixmap+36, 4);
    m68k_w32(pixmap+42, table_handle);
    m68k_w32(device_handle, device);
    hsz_set(device_handle,62);
    m68k_w16(device+20, 0xE801);   /* color, main screen, screen, no driver, active */
    m68k_w32(device+22, pixmap_handle);
    wr_rect(device+34,&bounds);
    color_pixels=pixels;
    color_table=table;
    current_device=color_device=device_handle;
    m68k_w32(0x8A4, device_handle);  /* MainDevice */
    m68k_w32(0x8A8, device_handle);  /* DeviceList */
    if(getenv("MRTRACE")) fprintf(stderr, "  native indexed device %ux%u, depth 4\n", QD_W, QD_H);
    return color_device;
}

int mr_color_screen_active(void) { return color_device != 0; }
int mr_color_screen_index(int x,int y) {
    if(!color_device||x<0||y<0||x>=QD_W||y>=QD_H) return 0;
    uint32_t value=m68k_r8(color_pixels+(uint32_t)y*color_row_bytes+(unsigned)x/2);
    return (int)((x&1)?value&15:value>>4);
}
void mr_color_screen_set_index(int x,int y,unsigned value) {
    if(!color_device||x<0||y<0||x>=QD_W||y>=QD_H) return;
    uint32_t a=color_pixels+(uint32_t)y*color_row_bytes+(unsigned)x/2, b=m68k_r8(a);
    m68k_w8(a,(x&1)?((b&0xf0)|(value&15)):((b&15)|((value&15)<<4)));
}

uint32_t mr_color_screen_argb(int x, int y) {
    if (!color_device || x<0 || y<0 || x>=QD_W || y>=QD_H) return 0xff000000;
    uint32_t value=m68k_r8(color_pixels+(uint32_t)y*color_row_bytes+(unsigned)x/2);
    unsigned index=(x&1)?value&15:value>>4;
    uint32_t rgb=color_table+8+index*8;
    return 0xff000000u|(m68k_r8(rgb+2)<<16)|(m68k_r8(rgb+4)<<8)|m68k_r8(rgb+6);
}

/* Expand two packed device pixels per byte using the current palette.
 * Palette animations are reflected on every frame. */
void mr_color_frame(uint32_t *frame){
    uint32_t palette[16];
    for(unsigned i=0;i<16;i++){
        const uint8_t *rgb=M.mem+color_table+8+i*8;
        palette[i]=0xff000000u|((uint32_t)rgb[2]<<16)|((uint32_t)rgb[4]<<8)|rgb[6];
    }
    // Expand a pair of indexed pixels with one lookup. Rebuild the table
    // from the live palette so day/night changes take effect immediately.
    uint64_t pairs[256];
    for (unsigned i=0;i<256;i++)
        pairs[i]=(uint64_t)palette[i>>4] | ((uint64_t)palette[i&15]<<32);
    for(int y=0;y<QD_H;y++){
        const uint8_t *src=M.mem+color_pixels+(size_t)y*color_row_bytes;
        uint32_t *dst=frame+(size_t)y*QD_W;
        for(int x=0;x<QD_W;x+=2) memcpy(dst+x,&pairs[src[x/2]],sizeof pairs[0]);
    }
}
/* BitMap, PixMap, and a color port's BitMap-compatible prefix. */
typedef struct { uint32_t base,table; Rect bounds; unsigned row,depth; } PixelBuffer;
static int get_pixel_buffer(uint32_t p, PixelBuffer *b) {
    if(!p||p+14>M.memsize) return 0;
    uint16_t flags=(uint16_t)m68k_r16(p+4);
    if((flags&0xc000)==0xc000) {
        p=m68k_r32(m68k_r32(p));
        if(!p||p+50>M.memsize) return 0;
        flags=(uint16_t)m68k_r16(p+4);
    }
    *b=(PixelBuffer){.base=m68k_r32(p),.bounds=rd_rect(p+6),.row=flags&0x3fff,.depth=1};
    if(flags&0x8000) {
        if(p+50>M.memsize) return 0;
        b->depth=m68k_r16(p+32);
        b->table=m68k_r32(m68k_r32(p+42));
    }
    return b->base&&b->row&&(b->depth==1||b->depth==2||b->depth==4||b->depth==8);
}
static int pixel_address(const PixelBuffer *b,int x,int y,uint32_t *address,unsigned *shift) {
    if(!pt_in_rect(x,y,&b->bounds)) return 0;
    unsigned bit=(unsigned)(x-b->bounds.left)*b->depth;
    if(bit/8>=b->row) return 0;
    uint64_t a=(uint64_t)b->base+(uint64_t)(y-b->bounds.top)*b->row+bit/8;
    if(a>=M.memsize) return 0;
    *address=(uint32_t)a; *shift=8-b->depth-(bit&7); return 1;
}
static unsigned read_index(const PixelBuffer *b,int x,int y) {
    uint32_t address; unsigned shift;
    if(!pixel_address(b,x,y,&address,&shift)) return 0;
    return (m68k_r8(address)>>shift)&((1u<<b->depth)-1);
}
static void write_index(const PixelBuffer *b,int x,int y,unsigned index) {
    uint32_t address; unsigned shift;
    if(!pixel_address(b,x,y,&address,&shift)) return;
    unsigned mask=((1u<<b->depth)-1)<<shift;
    m68k_w8(address,(m68k_r8(address)&~mask)|((index<<shift)&mask));
}
static uint32_t index_rgb(const PixelBuffer *b,unsigned index) {
    if(!b->table) return (b->depth==1?(index?0:0xffffff):0);
    uint32_t t=b->table;
    unsigned count=m68k_r16(t+6)+1;
    if(count>256) count=256;
    for(unsigned i=0;i<count;i++) {
        uint32_t entry=t+8+i*8;
        unsigned n=(m68k_r16(t+4)&0x8000)?i:m68k_r16(entry);
        if(n==index) return (m68k_r8(entry+2)<<16)|(m68k_r8(entry+4)<<8)|m68k_r8(entry+6);
    }
    return 0;
}
static unsigned remap_index(const PixelBuffer *s,const PixelBuffer *d,unsigned index) {
    if(s->depth==d->depth&&(s->table==d->table||(!s->table&&!d->table))) return index;
    uint32_t rgb=index_rgb(s,index);
    if(d->depth==1&&!d->table) return (((rgb>>16)&255)+((rgb>>8)&255)+(rgb&255))<384;
    return qd_match_color(d->table,(uint16_t)(((rgb>>16)&255)*257),
                          (uint16_t)(((rgb>>8)&255)*257),(uint16_t)((rgb&255)*257));
}
int mr_pixel_visible(uint32_t base,int x,int y){
    if(base!=color_pixels)return 1;
    int index=-1;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==g_cur_port){index=i;break;}
    if(index<0||!m68k_r8(g_cur_port+110))return 1;
    for(int i=index+1;i<g_nwins;i++)if(g_wins[i]&&m68k_r8(g_wins[i]+110)&&
        pt_in_rect(x,y,&g_win_bounds[i]))return 0;
    return 1;
}
static int map_window_index(void);
static uint32_t indexed_map_source,map_redraw_flag;
void mr_set_indexed_map_source(uint32_t source,uint32_t redraw){
    indexed_map_source=source;map_redraw_flag=redraw;
}
static uint8_t map_pixels[QD_MAX_W*QD_MAX_H],map_valid[QD_MAX_W*QD_MAX_H];
static void reset_map_backing(void){memset(map_valid,0,sizeof map_valid);mr_houses_reset();if(mr_train_motion_enabled||mr_houses_enabled)mr_train_motion_reset();}
// The map and its backing bitmap use the same packed 4-bit palette.
// Validate the whole rectangle once before using contiguous rows.
static uint8_t *map_row_start(const PixelBuffer *b,Rect r){
    uint32_t first,last;
    unsigned shift;
    if(!pixel_address(b,r.left,r.top,&first,&shift)||
       !pixel_address(b,r.right-1,r.bottom-1,&last,&shift))return NULL;
    return M.mem+first;
}

static int copy_map_rows(const PixelBuffer *s,const PixelBuffer *d,Rect sr,Rect dr,
                         Rect mask,Rect map,int map_target){
    if(g_watch_addr!=MR_WATCH_OFF||mask.left>dr.left||mask.top>dr.top||
       mask.right<dr.right||mask.bottom<dr.bottom)return 0;
    int offset=(sr.left-s->bounds.left)&1;
    if(offset!=((dr.left-d->bounds.left)&1))return 0;
    uint8_t *src=map_row_start(s,sr),*dst=map_row_start(d,dr);
    if(!src||!dst)return 0;
    int width=dr.right-dr.left,height=dr.bottom-dr.top;
    if(s->row!=d->row&&src<dst+(height-1)*d->row+(width+offset+1)/2&&
       dst<src+(height-1)*s->row+(width+offset+1)/2)return 0;
    int x=dr.left-d->bounds.left,y=dr.top-d->bounds.top;
    if(map_target){
        if(x<map.left||y<map.top||x+width>map.right||y+height>map.bottom||
           x+width>QD_MAX_W||y+height>QD_MAX_H)return 0;
        // A floating window must keep its pixels. The general copy clips
        // the screen while still updating the backing under that window.
        Rect screen={y,x,y+height,x+width},overlap;
        for(int i=map_window_index()+1;i<g_nwins;i++)
            if(g_wins[i]&&m68k_r8(g_wins[i]+110)&&rect_sect(&screen,&g_win_bounds[i],&overlap))return 0;
    }else if(d->base==color_pixels||s->row!=d->row)return 0;
    int pairs=(width-offset)/2;
    for(int row=0;row<height;row++){
        int j=dst>src?height-1-row:row;
        uint8_t *from=src+j*s->row,*to=dst+j*d->row;
        uint8_t first=from[0],last=from[(width+offset-1)/2];
        memmove(to+offset,from+offset,pairs);
        if(offset)to[0]=(to[0]&0xf0)|(first&15);
        if((width+offset)&1)to[pairs+offset]=(to[pairs+offset]&15)|(last&0xf0);
        if(map_target){
            size_t pos=(size_t)(y+j)*QD_MAX_W+x;
            uint8_t *pixels=map_pixels+pos;
            if(offset)pixels[0]=first&15;
            for(int i=0;i<pairs;i++){
                unsigned pair=to[i+offset];
                pixels[2*i+offset]=pair>>4;
                pixels[2*i+offset+1]=pair&15;
            }
            if((width+offset)&1)pixels[width-1]=last>>4;
            memset(map_valid+pos,1,width);
        }
    }
    return 1;
}

static void copy_pixel_buffers(uint32_t src,uint32_t dst,Rect sr,Rect dr,unsigned mode,uint32_t mask) {
    PixelBuffer s,d;
    if(!get_pixel_buffer(src,&s)||!get_pixel_buffer(dst,&d)) return;
    int sw=sr.right-sr.left,sh=sr.bottom-sr.top,dw=dr.right-dr.left,dh=dr.bottom-dr.top;
    if(sw<=0||sh<=0||dw<=0||dh<=0||(uint64_t)dw*dh>16777216) return;
    unsigned limit=(1u<<d.depth)-1;
    int map_index=map_window_index();
    int map_target=map_index>=0&&g_cur_port==g_wins[map_index]&&d.base==color_pixels;
    Rect map=map_target?g_win_bounds[map_index]:(Rect){0,0,0,0};

    /* The original colour map buffer stores device palette indices. Palette
     * cycling changes their RGB representation on screen during dusk/night.
     * Remapping these indices by RGB would select the remaining bright
     * entries every time an animated train redraws its surrounding tiles. */
    PixelBuffer original_map;
    int preserve_map_indices=map_target&&indexed_map_source&&s.depth==4&&d.depth==4&&
        (src==indexed_map_source||
         (get_pixel_buffer(indexed_map_source,&original_map)&&s.base==original_map.base));
    Rect mask_bounds=mask?rgn_get(mask):dr;
    unsigned operation=mode&0x3f;
    int copied=operation==0&&sw==dw&&sh==dh&&s.depth==4&&d.depth==4&&
        (preserve_map_indices||(s.base==d.base&&s.table==d.table))&&
        copy_map_rows(&s,&d,sr,dr,mask_bounds,map,map_target);
    if(!copied){
        uint8_t *copy=malloc((size_t)dw*dh);
        if(!copy)return;
        uint8_t mapping[256],mapped[256]={0};
        for(int y=0;y<dh;y++) for(int x=0;x<dw;x++) {
            int sx=sr.left+(int)((int64_t)x*sw/dw),sy=sr.top+(int)((int64_t)y*sh/dh);
            unsigned index=read_index(&s,sx,sy);
            if(!mapped[index]){mapping[index]=(uint8_t)(preserve_map_indices?index:remap_index(&s,&d,index));mapped[index]=1;}
            copy[(size_t)y*dw+x]=mapping[index];
        }
        if(map_target&&s.depth==4&&d.depth==4&&mr_game_hour()>=22&&getenv("MR_NIGHT_PALETTE_TRACE")){
            static int logged;
            if(!logged++){
                fprintf(stderr,"[night-palette] src=%06x source table=%06x dest table=%06x preserve=%d\n",src,s.table,d.table,preserve_map_indices);
                for(unsigned i=0;i<16;i++)fprintf(stderr,"[night-palette] index %u source=%06x screen=%06x mapped=%u\n",
                      i,index_rgb(&s,i),index_rgb(&d,i),preserve_map_indices?i:remap_index(&s,&d,i));
            }
        }
        for(int y=0;y<dh;y++) for(int x=0;x<dw;x++) {
            int dx=dr.left+x,dy=dr.top+y;
            if(!pt_in_rect(dx,dy,&mask_bounds))continue;
            int gx=dx-d.bounds.left,gy=dy-d.bounds.top;
            int visible=mr_pixel_visible(d.base,gx,gy);
            int backing=map_target&&pt_in_rect(gx,gy,&map)&&gx>=0&&gy>=0&&gx<QD_MAX_W&&gy<QD_MAX_H;
            if(!visible&&!backing)continue;
            size_t bi=backing?(size_t)gy*QD_MAX_W+gx:0;
            unsigned value=copy[(size_t)y*dw+x];
            if(operation==36&&value==0) continue; /* transparent background */
            if(operation<=7) {
                unsigned original=backing&&map_valid[bi]?map_pixels[bi]:read_index(&d,dx,dy);
                if(operation&4) value^=limit;
                switch(operation&3) {
                    case 1:value|=original;break;
                    case 2:value^=original;break;
                    case 3:value=original&~value;break;
                }
            }
            if(backing){map_pixels[bi]=value&limit;map_valid[bi]=1;}
            if(visible)write_index(&d,dx,dy,value&limit);
        }
        free(copy);
    }
    /* Scrolling at the edge of the large map shifts the original indexed
     * buffer in place. The update immediately following this copy needs
     * fresh tile addresses and occlusion data as well as color indices. */
    if(mr_houses_enabled&&indexed_map_source&&s.base==d.base&&s.depth==4&&d.depth==4&&
       (sr.left!=dr.left||sr.top!=dr.top)&&(src==indexed_map_source||
        (get_pixel_buffer(indexed_map_source,&original_map)&&s.base==original_map.base))){
        Rect moved,clip,from=s.bounds;
        int dx=dr.left-sr.left,dy=dr.top-sr.top;
        rect_offset(&from,dx,dy);
        if(operation==0&&sw==dw&&sh==dh&&rect_sect(&dr,&mask_bounds,&clip)&&
           rect_sect(&d.bounds,&clip,&moved)&&rect_sect(&moved,&from,&clip))
            mr_map_scroll(s.base,clip,dx,dy);
        if(map_redraw_flag)m68k_w8(map_redraw_flag,1);
        if(getenv("MR_HOUSE_TRACE"))fprintf(stderr,"[housing] scroll %d,%d\n",dr.left-sr.left,dr.top-sr.top);
    }
    if(map_target&&(mr_train_motion_enabled||mr_houses_enabled)){
        Rect global=dr;rect_offset(&global,-d.bounds.left,-d.bounds.top);
        Rect clip=mask_bounds;rect_offset(&clip,-d.bounds.left,-d.bounds.top);
        Rect bounded;
        if(rect_sect(&clip,&map,&bounded))
            mr_train_motion_copy(s.base,sr,global,bounded,map_pixels,map_valid,operation==0&&sw==dw&&sh==dh);
    }
}

/* Native guest-layout palette and color-port records. */
static uint32_t default_palette;
static uint32_t window_palettes[MAX_WINS];

static uint32_t new_handle_data(uint32_t size) {
    uint32_t data=heap_alloc(size?size:16), handle=heap_alloc(4);
    if(!data||!handle) return 0;
    m68k_w32(handle,data); hsz_set(handle,size); return handle;
}
// IUGetIntl(1) supplies seven Str15 weekday slots followed by twelve
// Str15 months. The game passes each month’s payload to sprintf as a
// C string, so keep the unused bytes zero. Reuse the handle every tick.
static uint32_t calendar_handle(void){
    static uint32_t handle;
    if(!handle){
        handle=new_handle_data(7*16+12*16);
        if(!handle)return 0;
        uint32_t base=m68k_r32(handle)+7*16;
        for(int month=1;month<=12;month++,base+=16){
            m68k_w8(base,2);
            m68k_w8(base+1,'0'+month/10);
            m68k_w8(base+2,'0'+month%10);
        }
    }
    return handle;
}
static uint32_t sized_handle_data(uint32_t handle,uint32_t size) {
    if(!handle) return 0;
    uint32_t old=m68k_r32(handle);
    if(old&&hsz_get(handle)>=size) return old;
    uint32_t data=heap_alloc(size?size:16);
    if(!data) return 0;
    m68k_w32(handle,data); hsz_set(handle,size); return data;
}
static uint32_t clone_handle(uint32_t src) {
    if(!src) return 0;
    uint32_t n=hsz_get(src), p=m68k_r32(src), h=new_handle_data(n);
    if(!h||!p||n>M.memsize-p) return 0;
    memcpy(M.mem+m68k_r32(h),M.mem+p,n);
    return h;
}
static int palette_count(uint32_t palette) {
    uint32_t p=m68k_r32(palette);
    unsigned n=p?m68k_r16(p):0;
    return n<=256&&hsz_get(palette)>=16+n*16?(int)n:0;
}
static void table_to_palette(uint32_t table_handle,uint32_t palette,unsigned usage,unsigned tolerance) {
    uint32_t table=m68k_r32(table_handle);
    if(!table||table+8>M.memsize) return;
    unsigned n=m68k_r16(table+6)+1;
    if(n>256||table+8+n*8>M.memsize) return;
    uint32_t p=sized_handle_data(palette,16+n*16);
    if(!p) return;
    memset(M.mem+p,0,16+n*16);
    m68k_w16(p,n);
    for(unsigned i=0;i<n;i++) {
        uint32_t entry=p+16+16*i, src=table+8+8*i;
        for(int k=0;k<6;k++) m68k_w8(entry+k,m68k_r8(src+2+k));
        m68k_w16(entry+6,usage); m68k_w16(entry+8,tolerance);
    }
}
static void palette_to_table(uint32_t palette,uint32_t table_handle) {
    unsigned n=(unsigned)palette_count(palette);
    if(!n) return;
    uint32_t src=m68k_r32(palette), p=sized_handle_data(table_handle,8+n*8);
    if(!p) return;
    m68k_w32(p,1); m68k_w16(p+4,0); m68k_w16(p+6,n-1);
    for(unsigned i=0;i<n;i++) {
        uint32_t dst=p+8+8*i, entry=src+16+16*i;
        m68k_w16(dst,i);
        for(int k=0;k<6;k++) m68k_w8(dst+2+k,m68k_r8(entry+k));
    }
}
static uint32_t app_palette(void) {
    if(default_palette) return default_palette;
    uint32_t source=res_get(0x706c7474u,0); /* pltt */
    if(source&&palette_count(source)) default_palette=clone_handle(source);
    if(!default_palette&&main_color_device()) {
        default_palette=new_handle_data(16+16*16);
        uint32_t pm=m68k_r32(m68k_r32(m68k_r32(color_device)+22));
        table_to_palette(m68k_r32(pm+42),default_palette,0,0);
    }
    return default_palette;
}
static uint32_t palette_for_window(uint32_t window) {
    if (window==0xffffffffu) return app_palette();
    for(int i=0;i<g_nwins;i++) if(g_wins[i]==window&&window_palettes[i]) return window_palettes[i];
    return app_palette();
}
static void attach_palette(uint32_t window,uint32_t palette) {
    if(window==0xffffffffu) default_palette=palette;
    else {
        for(int i=0;i<g_nwins;i++) if(g_wins[i]==window) { window_palettes[i]=palette; break; }
    }
}
static void apply_palette_to_screen(uint32_t palette) {
    if(!main_color_device()||!palette) return;
    unsigned n=(unsigned)palette_count(palette); if(n>16) n=16;
    uint32_t p=m68k_r32(palette);
    for(unsigned i=0;i<n;i++)
        for(int k=0;k<6;k++) m68k_w8(color_table+8+8*i+2+k,m68k_r8(p+16+16*i+k));
}
static uint32_t new_palette(unsigned entries,uint32_t source,unsigned usage,unsigned tolerance) {
    if(!entries||entries>256) return 0;
    uint32_t h=new_handle_data(16+entries*16), p=m68k_r32(h);
    if(!h) return 0;
    m68k_w16(p,entries);
    uint32_t table=m68k_r32(source);
    unsigned available=table?m68k_r16(table+6)+1:0;
    for(unsigned i=0;i<entries;i++) {
        uint32_t entry=p+16+16*i;
        if(i<available) for(int k=0;k<6;k++) m68k_w8(entry+k,m68k_r8(table+8+8*i+2+k));
        m68k_w16(entry+6,usage); m68k_w16(entry+8,tolerance);
    }
    return h;
}
/* Color Manager search procedures are original Pascal callbacks. */
typedef struct { uint32_t device, procedure; } ColorSearch;
static ColorSearch searches[32];
static unsigned search_count;
static int search_busy;
static void add_color_search(uint32_t procedure) {
    if(!procedure||search_count>=32)return;
    searches[search_count++]=(ColorSearch){current_device?current_device:main_color_device(),procedure};
}
static void remove_color_search(uint32_t procedure) {
    uint32_t device=current_device?current_device:main_color_device();
    for(unsigned i=search_count;i>0;i--) if(searches[i-1].device==device&&searches[i-1].procedure==procedure){
        memmove(searches+i-1,searches+i,(search_count-i)*sizeof(*searches));search_count--;return;
    }
}
int mr_lookup_custom_color(uint16_t red,uint16_t green,uint16_t blue,unsigned *index) {
    if(!search_count||search_busy)return 0;
    uint32_t device=current_device?current_device:main_color_device();
    search_busy=1;
    for(unsigned i=search_count;i>0;i--){
        ColorSearch search=searches[i-1];
        if(search.device!=device)continue;
        M68K saved=M;
        SP-=6;uint32_t rgb=SP;m68k_w16(rgb,red);m68k_w16(rgb+2,green);m68k_w16(rgb+4,blue);
        SP-=4;uint32_t out=SP;m68k_w32(out,0);
        SP-=2;uint32_t result=SP;m68k_w16(result,0);
        SP-=4;m68k_w32(SP,rgb);SP-=4;m68k_w32(SP,out);
        m68k_call(search.procedure);
        int handled=m68k_r8(result)!=0;unsigned value=m68k_r32(out);
        M=saved;
        if(handled){*index=value;search_busy=0;return 1;}
    }
    search_busy=0;return 0;
}
static uint32_t color_port_pixmap(uint32_t port) {
    if(!port||!(m68k_r16(port+6)&0x8000)) return 0;
    return m68k_r32(m68k_r32(port+2));
}
static void restore_color_port(uint32_t port) {
    uint32_t pm=color_port_pixmap(port);
    if(!pm) { set_target_from_bitmap(port+2); return; }
    Rect b=rd_rect(pm+6);
    qd_set_color_port(m68k_r32(pm),m68k_r16(pm+4)&0x3fff,
        b.left,b.top,b.right,b.bottom,m68k_r16(pm+32),
        m68k_r32(m68k_r32(pm+42)),m68k_r32(port+80),m68k_r32(port+84));
}
static uint32_t default_pixmap(void) {
    if(!main_color_device()) return 0;
    return m68k_r32(m68k_r32(color_device)+22);
}
static uint32_t screen_pixmaps[4096];static unsigned screen_pixmap_count;
static uint32_t new_pixmap(void) {
    uint32_t h=clone_handle(default_pixmap());
    if(h&&screen_pixmap_count<4096)screen_pixmaps[screen_pixmap_count++]=h;
    return h;
}
static int16_t qd_error;
static uint32_t new_gdevice(int16_t refnum,int32_t mode) {
    uint32_t handle=new_handle_data(62), pm=new_pixmap();
    if(!handle||!pm){qd_error=-108;return 0;}
    uint32_t gd=m68k_r32(handle);
    m68k_w16(gd,(uint16_t)refnum); m68k_w16(gd+10,4);
    m68k_w32(gd+22,pm); m68k_w32(gd+42,(uint32_t)mode);
    m68k_w32(gd+6,new_handle_data(6));
    Rect screen={0,0,QD_H,QD_W}; wr_rect(gd+34,&screen);
    qd_error=0;
    return handle;
}
static void make_inverse_table(uint32_t ctab,uint32_t itab,unsigned bits) {
    uint32_t gd=m68k_r32(current_device?current_device:main_color_device());
    if(!bits) bits=gd?m68k_r16(gd+10):4;
    if(bits<3||bits>5){qd_error=-155;return;}
    if(!ctab&&gd) ctab=m68k_r32(m68k_r32(m68k_r32(gd+22))+42);
    if(!itab&&gd) {
        itab=m68k_r32(gd+6);
        if(!itab){itab=new_handle_data(6);m68k_w32(gd+6,itab);}
    }
    uint32_t table=m68k_r32(ctab), count=1u<<(3*bits);
    uint32_t output=sized_handle_data(itab,6+count);
    if(!table||!output){qd_error=-108;return;}
    m68k_w32(output,m68k_r32(table)); m68k_w16(output+4,bits);
    unsigned mask=(1u<<bits)-1;
    for(unsigned i=0;i<count;i++) {
        unsigned r=(i>>(2*bits))&mask,g=(i>>bits)&mask,b=i&mask;
        unsigned index=qd_match_color(table,(uint16_t)(r*65535u/mask),
                    (uint16_t)(g*65535u/mask),(uint16_t)(b*65535u/mask));
        m68k_w8(output+6+i,index);
    }
    qd_error=0;
}

static void open_color_port(uint32_t port) {
    if(!port) return;
    uint32_t h=new_pixmap();
    if(!h) return;
    memset(M.mem+port,0,108);
    m68k_w32(port+2,h); m68k_w16(port+6,0xc000);
    m68k_w32(port+8,new_handle_data(20));
    Rect b={0,0,QD_H,QD_W};
    wr_rect(port+16,&b); port_regions(port,&b);
    m68k_w32(port+32,new_handle_data(28));
    m68k_w32(port+58,new_handle_data(28));
    m68k_w32(port+62,new_handle_data(28));
    m68k_w16(port+42,0xffff); m68k_w16(port+44,0xffff); m68k_w16(port+46,0xffff);
    m68k_w16(port+52,1); m68k_w16(port+54,1);
    m68k_w32(port+80,15); m68k_w32(port+84,0);
    g_cur_port=port; restore_color_port(port); qd_set_clip(&b);
}
static void set_window_title(uint32_t w,uint32_t title) {
    if(!w) return;
    unsigned n=title?m68k_r8(title):0;
    uint32_t h=m68k_r32(w+134);
    if(!h){h=new_handle_data(n+1);m68k_w32(w+134,h);}
    uint32_t p=sized_handle_data(h,n+1);
    if(p){m68k_w8(p,n);for(unsigned i=0;i<n;i++)m68k_w8(p+1+i,m68k_r8(title+1+i));}
    m68k_w16(w+138,qd_text_width((int)n));
}
static void repair_window_list(void) {
    uint32_t next=0;
    for(int i=0;i<g_nwins;i++) if(g_wins[i]) {
        m68k_w32(g_wins[i]+144,next); next=g_wins[i];
    }
    m68k_w32(0x9d6,next);
}
static void move_window_index(int index,int target){
    if(index<0||target<0||index>=g_nwins||target>=g_nwins||index==target)return;
    uint32_t win=g_wins[index],palette=window_palettes[index];
    Rect bounds=g_win_bounds[index];int pending=g_win_pending[index],activate=g_win_activate[index],proc=g_win_proc[index],tool=g_win_tool[index];
    int step=index<target?1:-1;
    for(int i=index;i!=target;i+=step){
        int next=i+step;
        g_wins[i]=g_wins[next];g_win_bounds[i]=g_win_bounds[next];g_win_pending[i]=g_win_pending[next];g_win_activate[i]=g_win_activate[next];g_win_proc[i]=g_win_proc[next];g_win_tool[i]=g_win_tool[next];window_palettes[i]=window_palettes[next];
    }
    g_wins[target]=win;g_win_bounds[target]=bounds;g_win_pending[target]=pending;g_win_activate[target]=activate;g_win_proc[target]=proc;g_win_tool[target]=tool;window_palettes[target]=palette;
}
static void sync_window_order(void){
    uint32_t order[MAX_WINS],entry=m68k_r32(0x9d6);int n=0;
    while(entry&&n<g_nwins){
        int found=0;
        for(int i=0;i<g_nwins;i++)if(g_wins[i]==entry){found=1;break;}
        if(!found)return;
        for(int i=0;i<n;i++)if(order[i]==entry)return;
        order[n++]=entry;entry=m68k_r32(entry+144);
    }
    if(entry||n!=g_nwins)return;
    for(int i=0;i<n;i++){
        int target=n-1-i;
        for(int j=0;j<=target;j++)if(g_wins[j]==order[i]){move_window_index(j,target);break;}
    }
    g_front_win=0;
    for(int i=n-1;i>=0;i--)if(m68k_r8(g_wins[i]+110)){g_front_win=g_wins[i];break;}
}
static void place_window(uint32_t w,uint32_t behind){
    int index=win_index(w),target=g_nwins-1;
    if(index<0)return;
    if(behind==0)target=0;
    else if(behind!=0xffffffffu){
        for(int i=0;i<g_nwins;i++)if(g_wins[i]==behind){target=i-(index<i);break;}
    }
    move_window_index(index,target);repair_window_list();
    sync_window_order();
}
static void raise_window(uint32_t w) {
    sync_window_order();
    if(toolbar_context())for(int i=0;i<g_nwins;i++)if(g_wins[i]==w){g_win_tool[i]=1;break;}
    place_window(w,0xffffffffu);
}
static void forget_info_window(uint32_t w);
static void forget_window_controls(uint32_t w);
static void trace_window_close(uint32_t w,const char *op){
    if(!getenv("MR_TOOL_CLOSE_TRACE"))return;
    fprintf(stderr,"[tool-window] %s %06x caller=%06x stack",op,w,g_last_call);
    for(int i=g_shadow_sp>12?g_shadow_sp-12:0;i<g_shadow_sp&&i<512;i++)fprintf(stderr," %06x",g_shadow[i]);
    fprintf(stderr,"\n");
}
/* Remember the clipped slices of each PICT, not a resampled copy of its
 * low-resolution pixels. The game selects train and building variants by
 * drawing the entire resource at a negative offset through a small clip. */
static MRPicture pictures[256];
static int npictures,intro_art;
const MRPicture *mr_pictures(int *count){*count=npictures;return pictures;}
int mr_intro_art(void){return intro_art;}
static void drop_pictures(uint32_t w){
    int n=0;
    for(int i=0;i<npictures;i++)if(pictures[i].owner!=w)pictures[n++]=pictures[i];
    npictures=n;
}
static void close_window(uint32_t w) {
    drop_pictures(w);
    if(!w)return;
    trace_window_close(w,"close");
    forget_info_window(w);forget_window_controls(w);
    m68k_w8(w+110,0);m68k_w8(w+111,0);
    for(int i=0;i<g_nwins;i++) if(g_wins[i]==w){
        for(int j=i;j<g_nwins-1;j++){
            g_wins[j]=g_wins[j+1];g_win_bounds[j]=g_win_bounds[j+1];
            g_win_pending[j]=g_win_pending[j+1];g_win_activate[j]=g_win_activate[j+1];g_win_proc[j]=g_win_proc[j+1];g_win_tool[j]=g_win_tool[j+1];
            window_palettes[j]=window_palettes[j+1];
        }
        g_nwins--;g_wins[g_nwins]=0;window_palettes[g_nwins]=0;
        break;
    }
    m68k_w32(w+144,0);repair_window_list();
    if(g_front_win==w){
        g_front_win=0;
        for(int i=g_nwins-1;i>=0;i--) if(g_wins[i]&&m68k_r8(g_wins[i]+110)){g_front_win=g_wins[i];break;}
    }
    if(g_cur_port==w)g_cur_port=0;
    // A modal order window can sit above another modal dialog. Resume
    // input in the foremost remaining dialog after closing the child.
    if(g_front_dlg==w){
        g_front_dlg=0;
        for(int i=g_nwins-1;i>=0;i--){
            uint32_t candidate=g_wins[i];
            if(candidate&&m68k_r8(candidate+110)&&m68k_r16(candidate+108)==2){
                g_front_dlg=candidate;break;
            }
        }
    }
    dlg_expose_behind();
}
static void showhide_window(uint32_t w,int visible) {
    if(!w) return;
    if(!visible)trace_window_close(w,"hide");
    int was_visible=m68k_r8(w+110)!=0;
    m68k_w8(w+110,visible!=0);
    if(visible){int i=win_index(w);if(i>=0&&!was_visible)g_win_tool[i]=toolbar_context();win_dirty(w,1);g_update_pending=1;}
    else {
        win_dirty(w,0);
        if(g_front_win==w){
            g_front_win=0;
            for(int i=g_nwins-1;i>=0;i--) if(g_wins[i]&&m68k_r8(g_wins[i]+110)){g_front_win=g_wins[i];break;}
        }
        dlg_expose_behind();
    }
}

static void position_color_window(uint32_t w,const Rect *bounds) {
    if(!w) return;
    int index=win_index(w); if(index>=0) g_win_bounds[index]=*bounds;
    Rect local={0,0,(int16_t)(bounds->bottom-bounds->top),(int16_t)(bounds->right-bounds->left)};
    wr_rect(w+16,&local);port_regions(w,&local);
    uint32_t pm=color_port_pixmap(w);
    if(pm) {
        Rect source={(int16_t)-bounds->top,(int16_t)-bounds->left,
                     (int16_t)(QD_H-bounds->top),(int16_t)(QD_W-bounds->left)};
        wr_rect(pm+6,&source);
    }
    for(int offset=114;offset<=118;offset+=4) {
        uint32_t h=m68k_r32(w+offset);
        if(!h){h=rgn_alloc();m68k_w32(w+offset,h);}
        rgn_put(h,bounds);
    }
    win_dirty(w,1);
    if(w==g_cur_port){restore_color_port(w);qd_set_clip(&local);}
}
static uint32_t create_color_window(uint32_t storage,const Rect *bounds,uint32_t title,
                                    int visible,int proc,int goaway,uint32_t refcon,uint32_t behind) {
    uint32_t w=storage?storage:heap_alloc(256);
    if(!w||M.memsize<156||w>M.memsize-156)return 0;
    int index=win_index(w);
    if(index<0)return 0;
    uint32_t saved=g_cur_port;
    memset(M.mem+w,0,156);
    open_color_port(w);
    m68k_w16(w+108,8);m68k_w8(w+110,visible!=0);m68k_w8(w+111,visible!=0);
    m68k_w8(w+112,goaway!=0);m68k_w32(w+152,refcon);
    if(proc>=16) m68k_w32(w+126,res_get(0x57444546u,proc>>4)); /* WDEF */
    set_window_title(w,title);
    position_color_window(w,bounds);g_win_proc[index]=proc;g_win_tool[index]=toolbar_context();place_window(w,behind);
    if(visible)g_update_pending=1;
    if(saved){g_cur_port=saved;restore_color_port(saved);Rect clip=rgn_get(m68k_r32(saved+28));qd_set_clip(&clip);}
    if(getenv("MRTRACE")) fprintf(stderr,"  [win] color window %06x bounds %d,%d,%d,%d proc=%d visible=%d\n",
        w,bounds->top,bounds->left,bounds->bottom,bounds->right,proc,visible);
    return w;
}

static void port_global_origin(int *h,int *v) {
    *h=0;*v=0;
    for(int i=0;i<g_nwins;i++) if(g_wins[i]==g_cur_port) {
        uint32_t pm=color_port_pixmap(g_cur_port);
        if(pm) {
            *h=-(int16_t)m68k_r16(pm+8);
            *v=-(int16_t)m68k_r16(pm+6);
        } else {
            *h=g_win_bounds[i].left;
            *v=g_win_bounds[i].top;
        }
        break;
    }
}

static void set_port_rgb(int background,uint16_t r,uint16_t g,uint16_t b) {
    uint32_t pm=color_port_pixmap(g_cur_port);
    if(!pm) { qd_pen_pat_black((r|g|b)!=0xffff); return; }
    uint32_t rgb=g_cur_port+(background?42:36);
    m68k_w16(rgb,r); m68k_w16(rgb+2,g); m68k_w16(rgb+4,b);
    unsigned index=qd_match_color(m68k_r32(m68k_r32(pm+42)),r,g,b);
    m68k_w32(g_cur_port+(background?84:80),index);
    qd_set_color_indices(m68k_r32(g_cur_port+80),m68k_r32(g_cur_port+84));
}
static void palette_color(int background,unsigned index) {
    uint32_t palette=palette_for_window(g_cur_port);
    if(!palette||index>=(unsigned)palette_count(palette)) return;
    uint32_t entry=m68k_r32(palette)+16+16*index;
    set_port_rgb(background,m68k_r16(entry),m68k_r16(entry+2),m68k_r16(entry+4));
}

static int g_inited = 0;
uint32_t mr_alloc(uint32_t n){ return heap_alloc(n); }

/* GetAppParms reports the application's own name. MRAPP names it; a title that
 * looks at it mostly wants something non-empty.
 *
 * Not built: the Finder startup handshake (an AppParmHandle block that
 * CountAppFiles/GetAppFiles walk to learn which document to open). It was
 * written and then removed unused -- HyperCard 1.2.2 never calls GetAppParms,
 * so it was 40 lines answering a question nothing asked. Add it when a title
 * actually calls CountAppFiles; the block is message(2), count(2), then per
 * file vRefNum(2), type(4), versNum(2), Str255 padded even (IM II-57). */
static const char *app_name(void){
    const char *e = getenv("MRAPP");
    return (e && *e) ? e : "Application";
}

static void poll_system_tasks(void);
static void poll_guest_loop(void);
void toolbox_init(void){ qd_init(); heap_init(); lowmem_init(); g_inited=1;
    m68k_poll_hook=poll_guest_loop;
    { const char *e = getenv("MRWATCHADDR");
      g_watch_addr = e ? (uint32_t)strtoul(e,0,16) : MR_WATCH_OFF; } }

/* ---- PICT v1 decode + blit (DrawPicture) ---- */
static uint32_t unpackbits_row(uint32_t p, uint8_t *out, int rowbytes){
    int n=0; while(n<rowbytes){ int8_t c=(int8_t)m68k_r8(p++);
        if(c>=0){ int cnt=c+1; for(int i=0;i<cnt&&n<rowbytes;i++) out[n++]=(uint8_t)m68k_r8(p++); }
        else { int cnt=257-(uint8_t)(c&0xff); uint8_t v=(uint8_t)m68k_r8(p++); for(int i=0;i<cnt&&n<rowbytes;i++) out[n++]=v; } }
    return p;
}
static void draw_pict(uint32_t pic, Rect dst){
    uint32_t o=pic+2+8;                 /* skip picSize + frame rect */
    for(int guard=0; guard<4096; guard++){
        uint8_t op=(uint8_t)m68k_r8(o++);
        if(op==0xFF) break;
        if(op==0x90||op==0x98){          /* BitsRect / PackBitsRect */
            int rowbytes=(int)m68k_r16(o); o+=2;
            int t=(int16_t)m68k_r16(o), l=(int16_t)m68k_r16(o+2),
                b=(int16_t)m68k_r16(o+4), r=(int16_t)m68k_r16(o+6); o+=8;
            o+=8+8+2;                    /* srcRect, dstRect, mode */
            int w=r-l, h=b-t; if(rowbytes&0x8000||w<=0||h<=0||rowbytes>512) return;
            static uint8_t row[512];
            int dw=dst.right-dst.left, dh=dst.bottom-dst.top;
            if(dw<=0)dw=w; if(dh<=0)dh=h;
            for(int y=0;y<h;y++){
                /* The row header holds the packed byte count. unpackbits_row
                 * stops on output length instead and returns the new offset,
                 * so the count is skipped, not read.
                 * ponytail: trusting the output length; bound the row by the
                 * header count if a malformed PICT ever over-reads. */
                if(op==0x98){ o += rowbytes>250?2:1;
                              uint32_t np=unpackbits_row(o,row,rowbytes); o=np; }
                else { for(int i=0;i<rowbytes;i++) row[i]=(uint8_t)m68k_r8(o+i); o+=rowbytes; }
                int py=dst.top + y*dh/h;
                for(int x=0;x<w;x++){ int bit=(row[x>>3]>>(7-(x&7)))&1;
                    int px=dst.left + x*dw/w; qd_screen_put(px, py, bit); }
            }
            return;                      /* one bitmap is the picture */
        }
        else if(op==0x01){ int rs=(int)m68k_r16(o); o+=rs; }       /* clipRgn */
        else if(op==0xA1){ o+=2; int sz=(int)m68k_r16(o); o+=2+sz; }/* long comment */
        else if(op==0xA0){ o+=2; }                                  /* short comment */
        else if(op==0x11){ o+=1; }                                  /* version */
        else if(op==0x00){ }                                        /* nop */
        else if(op<0x30){ o+=8; }        /* rough skip for state/line ops */
        else if(op<0x60){ o+= (op&0x08)?0:8; }  /* rect/oval ops: 8 or 0 (reuse) */
        else return;                     /* unknown: stop */
    }
}

static void logtrap(uint16_t w){
    static uint16_t seen[512]; static int ns=0;
    for(int i=0;i<ns;i++) if(seen[i]==w) return;
    if(ns<512) seen[ns++]=w;
    fprintf(stderr,"trap $%04X unimplemented\n", w); exit(71);
}

/* Report every register and stack slot that points at a run of script text.
 * A HyperTalk parse error names a token but not a place; the parser cursor is
 * somewhere in the frame, and printing the line it sits on turns the message
 * into a source location. Set MRPARSE to switch it on. */
static void mr_text_probe(const char *tag){
    fprintf(stderr,"[parse:%s] scan sp=%06x a6=%06x d0=%08x a0=%06x\n",
            tag, SP, M.a[6], M.d[0], M.a[0]);
    fprintf(stderr,"[parse:%s] call chain:", tag);
    for(int f=g_shadow_sp-1; f>=0 && f>g_shadow_sp-24; f--)
        fprintf(stderr," %06x", (unsigned)g_shadow[f]);
    fprintf(stderr,"\n");
    for(int i=0;i<16+4096 && (i<16 || SP+4u*(i-16)<0x3F0000u);i++){
        uint32_t v = i<8 ? M.d[i] : i<16 ? M.a[i-8] : m68k_r32(SP+4u*(i-16));
        if(v<64 || v+64>=M.memsize) continue;
        int printable=0;
        for(int k=-32;k<32;k++){ uint8_t c=M.mem[v+k];
            if((c>=0x20&&c<0x7f)||c==0x0D||c==0x09) printable++; }
        if(printable<62) continue;
        uint32_t ls=v, le=v;
        while(ls>0 && M.mem[ls-1]!=0x0D && v-ls<100) ls--;
        while(le+1<M.memsize && M.mem[le]!=0x0D && M.mem[le] && le-v<100) le++;
        fprintf(stderr,"[parse:%s] ",tag);
        if(i<16) fprintf(stderr,"%s%d",i<8?"d":"a",i<8?i:i-8);
        else     fprintf(stderr,"%d(sp)",4*(i-16));
        fprintf(stderr," = %06x col %u: \"", v, (unsigned)(v-ls));
        for(uint32_t q=ls;q<le;q++) fputc(M.mem[q],stderr);
        fprintf(stderr,"\"\n"); }
    /* A script cursor is usually a handle plus an offset, not a bare pointer,
     * so also follow one level of indirection: slot -> master pointer -> text. */
    for(int i=0;i<16+4096 && (i<16 || SP+4u*(i-16)<0x3F0000u);i++){
        uint32_t hv = i<8 ? M.d[i] : i<16 ? M.a[i-8] : m68k_r32(SP+4u*(i-16));
        if(hv<64 || hv+4>=M.memsize) continue;
        uint32_t v = m68k_r32(hv);
        if(v<64 || v+64>=M.memsize) continue;
        int printable=0;
        for(int k=0;k<64;k++){ uint8_t c=M.mem[v+k];
            if((c>=0x20&&c<0x7f)||c==0x0D||c==0x09) printable++; }
        if(printable<60) continue;
        fprintf(stderr,"[parse:%s] *",tag);
        if(i<16) fprintf(stderr,"%s%d",i<8?"d":"a",i<8?i:i-8);
        else     fprintf(stderr,"%d(sp)",4*(i-16));
        fprintf(stderr," -> %06x: \"", v);
        for(int q=0;q<64;q++){ uint8_t c=M.mem[v+q]; fputc(c==0x0D?'|':c, stderr); }
        fprintf(stderr,"\"\n"); }
}

/* Cooperative VBL task dispatch. Each interrupt callback must preserve the
 * interrupted register context. A task may rearm its own vblCount. */
static uint32_t vbl_tasks[32], vbl_last_tick;
static int vbl_count, vbl_busy;
static int vbl_install(uint32_t task) {
    if(!m68k_ok(task+13)||m68k_r16(task+4)!=1)return -2;
    for(int i=0;i<vbl_count;i++)if(vbl_tasks[i]==task)return 0;
    if(vbl_count==32)return -1;
    if(!vbl_count)vbl_last_tick=plat_ticks();
    uint32_t tail=m68k_r32(0x166);
    if(tail)m68k_w32(tail,task);else m68k_w32(0x162,task);
    m68k_w32(0x166,task);m68k_w32(task,0);
    vbl_tasks[vbl_count++]=task;
    return 0;
}
static int vbl_remove(uint32_t task) {
    for(int i=0;i<vbl_count;i++)if(vbl_tasks[i]==task){
        uint32_t previous=0,entry=m68k_r32(0x162);
        for(unsigned n=0;entry&&n<34;previous=entry,entry=m68k_r32(entry),n++){
            if(entry!=task)continue;
            uint32_t next=m68k_r32(task);
            if(previous)m68k_w32(previous,next);else m68k_w32(0x162,next);
            if(m68k_r32(0x166)==task)m68k_w32(0x166,previous);
            break;
        }
        m68k_w32(task,0);
        memmove(vbl_tasks+i,vbl_tasks+i+1,(size_t)(vbl_count-i-1)*sizeof(*vbl_tasks));
        vbl_count--;
        return 0;
    }
    return -1;
}
static void vbl_poll(void) {
    if(vbl_busy||!vbl_count||(M.sr_high&0x0700u))return;
    uint32_t now=plat_ticks(),elapsed=now-vbl_last_tick;
    if(!elapsed)return;
    if(elapsed>20)elapsed=20;
    vbl_last_tick=now;
    vbl_busy=1;
    for(uint32_t tick=0;tick<elapsed;tick++){
        uint32_t task=m68k_r32(0x162);
        for(unsigned count=0;task&&count<34;count++){
            uint32_t next=m68k_r32(task);
            int16_t remaining=(int16_t)m68k_r16(task+10);
            if(remaining>0){
                m68k_w16(task+10,remaining-1);
                if(remaining==1){
                    uint32_t callback=m68k_r32(task+6);
                    if(callback){M68K saved=M;M.a[0]=task;m68k_call(callback);M=saved;}
                }
            }
            task=next;
        }
        if(m68k_r8(0x27e)==0x4a){
            /* The original VBL mixer writes samples 32..369, then 0..31
             * (the classic speaker buffer is circular). Read in play order
             * to avoid two audible discontinuities on every 60 Hz block. */
            uint8_t samples[370];uint32_t sound=m68k_r32(0x266);
            unsigned any=0;
            int muted=m68k_r8(m68k_r32(0x1d4))&0x80;
            for(unsigned i=0;i<sizeof samples;i++){
                samples[i]=muted?128:m68k_r8(sound+2*((i+32)%370));
                any|=samples[i];
            }
            if(!any)memset(samples,128,sizeof samples);
            plat_audio_pcm(samples,sizeof samples);
        }
    }
    vbl_busy=0;
}

/* Time Manager queue, serviced cooperatively at native block/trap boundaries. */
typedef struct { uint32_t task; uint64_t deadline; int active; } TimeTask;
static TimeTask timer_tasks[32];
static int timer_busy;
static uint64_t monotonic_us(void) {
    struct timespec now; clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000000u+(uint64_t)now.tv_nsec/1000u;
}
static TimeTask *find_timer(uint32_t addr) {
    for(unsigned i=0;i<32;i++) if(timer_tasks[i].task==addr) return &timer_tasks[i];
    return 0;
}
static int insert_timer(uint32_t task) {
    if(!task||!m68k_ok(task+13)) return -50;
    if(find_timer(task)) return 0;
    for(unsigned i=0;i<32;i++) if(!timer_tasks[i].task) {
        timer_tasks[i]=(TimeTask){.task=task};
        m68k_w32(task,0); m68k_w16(task+4,0); return 0;
    }
    return -108;
}
static int prime_timer(uint32_t task,int32_t delay) {
    TimeTask *t=find_timer(task); if(!t) return -50;
    uint64_t us=delay>=0?(uint64_t)delay*1000u:(uint64_t)(-(int64_t)delay);
    t->deadline=monotonic_us()+us; t->active=1;
    m68k_w16(task+4,m68k_r16(task+4)|0x8000); m68k_w32(task+10,(uint32_t)delay);
    return 0;
}
static int remove_timer(uint32_t task) {
    TimeTask *t=find_timer(task); if(!t) return -50;
    uint64_t now=monotonic_us();
    uint64_t remaining=t->active&&t->deadline>now?t->deadline-now:0;
    m68k_w32(task+10,(uint32_t)((remaining+999)/1000));
    m68k_w16(task+4,m68k_r16(task+4)&0x7fff);
    *t=(TimeTask){0}; return 0;
}
static void poll_timer(void) {
    if(timer_busy||(M.sr_high&0x0700u)) return;
    timer_busy=1;
    uint64_t now=monotonic_us();
    for(unsigned i=0;i<32;i++) {
        TimeTask *t=&timer_tasks[i];
        if(!t->active||now<t->deadline) continue;
        t->active=0;
        uint32_t task=t->task, callback=m68k_r32(task+6);
        m68k_w32(task+10,0); m68k_w16(task+4,m68k_r16(task+4)&0x7fff);
        if(callback) { M68K saved=M; M.a[1]=task; m68k_call(callback); M=saved; }
    }
    timer_busy=0;
}
static void poll_system_tasks(void) { vbl_poll(); poll_timer(); }
static void poll_guest_loop(void) {
    poll_system_tasks();
#ifdef MACRECOMP_SDL
    if (!timer_busy && !vbl_busy && !g_front_dlg) plat_simulation_yield();
#endif
}

/* Pascal ModalFilterProcPtr: Boolean result, dialog, event, and itemHit.
 * Call the original statically lifted filter, including for null events. */
static int modal_filter_event(uint32_t filter,uint32_t dialog,uint32_t item_hit,
                              int what,uint32_t message,int h,int v,unsigned modifiers) {
    uint32_t original_sp=SP;
    SP-=16; uint32_t event=SP;
    m68k_w16(event,(uint16_t)what);m68k_w32(event+2,message);
    m68k_w32(event+6,plat_ticks());m68k_w16(event+10,(uint16_t)v);
    m68k_w16(event+12,(uint16_t)h);m68k_w16(event+14,modifiers);
    SP-=2; uint32_t result=SP;m68k_w16(result,0);
    SP-=4;m68k_w32(SP,dialog);
    SP-=4;m68k_w32(SP,event);
    SP-=4;m68k_w32(SP,item_hit);
    m68k_call(filter);
    int handled=m68k_r8(result)!=0;
    SP=original_sp;
    return handled;
}
/* A-Train draws the scenario chooser itself. Use its live button table in
 * dialog coordinates, so the targets follow the intro scale and location. */
enum { SCENARIO_CANCEL=8, SCENARIO_LOAD=9, SCENARIO_CHOICE=0xfc0fc };
static int startup_chooser(uint32_t filter,uint32_t dialog,Rect *bounds){
    return !mr_editor_mode && filter==0x241404 && dialog && dialog==m68k_r32(0xfadaa)
        && m68k_r32(0xfb0fc)==35 && !mr_game_window_visible() && mr_modal_bounds(bounds);
}
static Rect scenario_button(Rect bounds,int item){
    uint32_t p=0xfc2ac+24*item; /* state, left, top, width, height, label */
    int x=bounds.left+m68k_r16(p+6),y=bounds.top+m68k_r16(p+10);
    return (Rect){y,x,y+m68k_r16(p+18),x+m68k_r16(p+14)};
}
static void apply_stock_page(uint32_t dialog);
static void run_modal_filter(uint32_t filter,uint32_t item_hit) {
    uint32_t dialog=g_front_dlg;
    static uint64_t polls;
    static const char *test;
    static int initialized;
    if(!initialized){test=getenv("MR_MODALCLICK");initialized=1;}
    for(;;) {
        poll_system_tasks();plat_present();plat_pump();
        if(plat_quit_requested())exit(0);
        apply_stock_page(dialog);
        if(test&&*test) {
            unsigned after=120;int x,y;
            if(sscanf(test,"%d,%d,%u",&x,&y,&after)>=2&&++polls>=after){
                plat_inject_click(x,y);
                test=strchr(test,';');if(test)test++;
            }
        }
        int what=0,msg=0,h=0,v=0;
        int got=plat_next_event(&what,&msg,&h,&v);
        unsigned modifiers=0;
        if(!got) {
            plat_get_mouse(&h,&v);
            for(int i=g_nwins-1;i>=0;i--) if(g_win_pending[i]&&g_wins[i]&&m68k_r8(g_wins[i]+110)){
                what=6;msg=(int)g_wins[i];g_win_pending[i]=0;break;
            }
        }
        Rect bounds;
        if((what==1||what==3)&&startup_chooser(filter,dialog,&bounds)){
            Rect load=scenario_button(bounds,SCENARIO_LOAD);
            Rect cancel=scenario_button(bounds,SCENARIO_CANCEL);
            if(what==1&&pt_in_rect(h,v,&load)){
                /* Select Load, then send Return through the same filter as
                 * OK. The original loader owns the reply and validation. */
                modal_filter_event(filter,dialog,item_hit,what,msg,h,v,modifiers);
                if(g_front_dlg!=dialog||m68k_r32(SCENARIO_CHOICE)!=SCENARIO_LOAD)return;
                what=3;msg=13;
            }else if(m68k_r32(SCENARIO_CHOICE)==SCENARIO_LOAD &&
                     (what==1?pt_in_rect(h,v,&cancel):(msg&255)==27)){
                /* After dismissing the file picker, back out of Load
                 * without invoking the original startup Quit command. */
                Rect first=scenario_button(bounds,1);
                what=1;msg=0;h=(first.left+first.right)/2;v=(first.top+first.bottom)/2;
            }
        }
        if(what==3&&(msg&255)==27){
            int cancel=dlg_cancel_item(dialog);
            if(cancel){m68k_w16(item_hit,cancel);return;}
        }
        if(modal_filter_event(filter,dialog,item_hit,what,(uint32_t)msg,h,v,modifiers))return;
        if(what==1) {
            int item=dlg_find_item(dialog,h,v);
            if(item>=0){m68k_w16(item_hit,item+1);return;}
        } else if(what==3&&(msg&255)==13) {
            m68k_w16(item_hit,1);return;
        }
        if(!what){struct timespec delay={0,1000000};nanosleep(&delay,0);}
    }
}

static unsigned long g_trapn[4096];
static void trap_hist(void){
    fprintf(stderr, "[traps] busiest:\n");
    for(int k = 0; k < 4096; k++){
        int best = -1;
        for(int i = 0; i < 4096; i++) if(g_trapn[i] && (best < 0 || g_trapn[i] > g_trapn[best])) best = i;
        if(best < 0) return;
        fprintf(stderr, "  $A%03X  %lu\n", best, g_trapn[best]); g_trapn[best] = 0; } }
/* Serialize classic resource data and map, keeping the game's original
 * resource IDs, types, names and contents. Commit the selected file atomically. */
static void put16(uint8_t *b,uint32_t v){b[0]=v>>8;b[1]=v;}
static void put32(uint8_t *b,uint32_t v){b[0]=v>>24;b[1]=v>>16;b[2]=v>>8;b[3]=v;}
static unsigned char res_dirty[1024];
static int write_resource_file(int refnum) {
    if(refnum<0||refnum>=1024||!res_dirty[refnum]||!fs_document_path(refnum))return 0;
    Res *entries[512],*types[512];unsigned n=0,nt=0;
    uint32_t sizes[512],offsets[512],name_offsets[512],data_len=0,names_len=0;
    for(int i=0;i<g_nres;i++){
        Res *r=&g_res[i];if(r->file!=refnum)continue;
        if(n>=512)return -108;
        entries[n]=r;uint32_t size=r->handle?hsz_get(r->handle):r->len;
        if(size>0xffffff-data_len-4)return -108;
        sizes[n]=size;offsets[n]=data_len;data_len+=4+size;
        name_offsets[n]=0xffff;
        if(r->namelen>0){if(names_len+r->namelen+1>=65535)return -108;name_offsets[n]=names_len;names_len+=r->namelen+1;}
        unsigned t;for(t=0;t<nt;t++)if(!strcmp(types[t]->type,r->type))break;
        if(t==nt)types[nt++]=r;
        n++;
    }
    uint32_t list_len=2+8*nt+12*n,map_len=28+list_len+names_len,map_start=256+data_len,total=map_start+map_len;
    uint8_t *bytes=calloc(1,total);if(!bytes)return -108;
    put32(bytes,256);put32(bytes+4,map_start);put32(bytes+8,data_len);put32(bytes+12,map_len);
    uint8_t *map=bytes+map_start,*list=map+28,*refs=list+2+8*nt,*names=list+list_len;
    memcpy(map,bytes,16);put16(map+24,28);put16(map+26,28+list_len);put16(list,nt?nt-1:0xffff);
    for(unsigned i=0;i<n;i++){
        Res *r=entries[i];uint8_t *dst=bytes+256+offsets[i];put32(dst,sizes[i]);
        const uint8_t *src=r->handle?M.mem+m68k_r32(r->handle):r->data;
        if(sizes[i])memcpy(dst+4,src,sizes[i]);
        if(name_offsets[i]!=0xffff){names[name_offsets[i]]=r->namelen;memcpy(names+name_offsets[i]+1,r->name,r->namelen);}
    }
    for(unsigned t=0;t<nt;t++){
        uint8_t *type=list+2+8*t;memset(type,' ',4);memcpy(type,types[t]->type,strlen(types[t]->type));put16(type+6,refs-list);
        unsigned count=0;
        for(unsigned i=0;i<n;i++)if(!strcmp(entries[i]->type,types[t]->type)){
            put16(refs,entries[i]->id);put16(refs+2,name_offsets[i]);put32(refs+4,offsets[i]);refs+=12;count++;
        }
        put16(type+4,count-1);
    }
    int result=fs_write_resfork(refnum,bytes,total);
    free(bytes);
    if(!result){
        res_dirty[refnum]=0;
        for(unsigned i=0;i<n;i++)if(!strcmp(entries[i]->type,"MPms")&&sizes[i]==64*112*2){
            mr_storage_update(mr_track_map());
            mr_storage_save(fs_document_path(refnum));
            break;
        }
    }
    return result;
}
static void add_guest_resource(uint32_t handle,uint32_t type,int id,uint32_t name) {
    if(!fs_document_path(g_curres)||!handle){resource_error=-61;return;}
    uint32_t p=m68k_r32(handle),size=hsz_get(handle);
    if(!p||size>M.memsize-p){resource_error=-108;return;}
    if(g_curres<1024)res_dirty[g_curres]=1;
    char tag[5];type4(type,tag);
    unsigned length=m68k_r8(name);uint8_t *copy=length?malloc(length):NULL;
    if(copy)memcpy(copy,M.mem+name+1,length);
    for(int i=0;i<g_nres;i++)if(g_res[i].file==g_curres&&g_res[i].id==id&&!strcmp(g_res[i].type,tag)){
        g_res[i].handle=handle;g_res[i].len=size;g_res[i].data=M.mem+p;resource_error=0;free(copy);return;
    }
    res_add_file_named(g_curres,tag,id,M.mem+p,size,copy,copy?length:0);
    g_res[g_nres-1].handle=handle;resource_error=0;
}

/* List Manager. The application supplies its own statically lifted LDEF,
 * which draws the original text columns and selection highlighting. */
typedef struct {uint8_t *data;uint16_t size;int selected;} ListCell;
typedef struct {uint32_t handle,record,owner,definition;Rect view,bounds;int cw,ch,top,left,draw;ListCell *cells;uint32_t last_click;int last_row,last_col,requested_page;} ListState;
static ListState lists[16];
static ListState *get_list(uint32_t h){for(unsigned i=0;i<16;i++)if(lists[i].handle==h&&h)return &lists[i];return NULL;}
static int list_rows(ListState *l){return l->bounds.bottom-l->bounds.top;}
static int list_cols(ListState *l){return l->bounds.right-l->bounds.left;}
static ListCell *list_cell(ListState *l,int col,int row){
    if(!l||col<l->bounds.left||col>=l->bounds.right||row<l->bounds.top||row>=l->bounds.bottom)return NULL;
    return l->cells+(row-l->bounds.top)*list_cols(l)+col-l->bounds.left;
}
static void list_sync(ListState *l){
    Rect b=l->bounds,visible={l->top,l->left,l->top+(l->view.bottom-l->view.top+l->ch-1)/l->ch,l->left+(l->view.right-l->view.left+l->cw-1)/l->cw};
    if(visible.bottom>b.bottom)visible.bottom=b.bottom;if(visible.right>b.right)visible.right=b.right;
    wr_rect(l->record+20,&visible);wr_rect(l->record+72,&b);
}
static void list_call(ListState *l,int message,int col,int row,Rect rect){
    if(!l||!l->definition)return;
    ListCell *cell=list_cell(l,col,row);
    uint32_t sp=SP;Rect saved_clip;qd_get_clip(&saved_clip);
    uint32_t saved_port=g_cur_port;
    SP-=8;uint32_t rp=SP;wr_rect(rp,&rect);
    SP-=2;m68k_w16(SP,message);
    SP-=2;m68k_w16(SP,cell&&cell->selected&&m68k_r8(l->record+37)?0x0100:0);
    SP-=4;m68k_w32(SP,rp);
    SP-=4;m68k_w32(SP,((uint32_t)(uint16_t)row<<16)|(uint16_t)col);
    SP-=2;m68k_w16(SP,0);SP-=2;m68k_w16(SP,cell?cell->size:0);
    SP-=4;m68k_w32(SP,l->handle);
    m68k_call(l->definition);SP=sp;
    if(saved_port){g_cur_port=saved_port;restore_color_port(saved_port);qd_set_clip(&saved_clip);port_set_clip(&saved_clip);}
}
static void list_redraw(ListState *l){
    if(!l||!l->draw)return;
    list_sync(l);
    Rect visible=rd_rect(l->record+20);
    for(int row=visible.top;row<visible.bottom;row++)for(int col=visible.left;col<visible.right;col++){
        Rect r={l->view.top+(row-l->top)*l->ch,l->view.left+(col-l->left)*l->cw,0,0};
        r.bottom=r.top+l->ch;r.right=r.left+l->cw;if(r.bottom>l->view.bottom)r.bottom=l->view.bottom;if(r.right>l->view.right)r.right=l->view.right;
        list_call(l,1,col,row,r);
    }
}
static void list_change_rows(ListState *l,int n,int row,int add){
    if(!l)return;
    int rows=list_rows(l),cols=list_cols(l);row-=l->bounds.top;
    if(row<0)row=0;if(row>rows)row=rows;
    if(!add){if(n==0){n=rows;row=0;}if(n>rows-row)n=rows-row;}
    if(n<0||rows+n>4096)return;
    int new_rows=add?rows+n:rows-n;
    ListCell *cells=calloc((size_t)(new_rows?new_rows:1)*cols,sizeof *cells);
    if(!cells)return;
    for(int y=0;y<rows;y++)for(int x=0;x<cols;x++){
        ListCell *old=&l->cells[y*cols+x];
        if(!add&&y>=row&&y<row+n){free(old->data);continue;}
        int dst=add?(y>=row?y+n:y):(y>=row+n?y-n:y);
        cells[dst*cols+x]=*old;
    }
    free(l->cells);l->cells=cells;l->bounds.bottom=l->bounds.top+new_rows;
    list_sync(l);list_redraw(l);
}
static void list_scroll(ListState *l,int dc,int dr){
    if(!l)return;
    int max=l->bounds.bottom-(l->view.bottom-l->view.top)/l->ch;
    if(max<l->bounds.top)max=l->bounds.top;
    l->top+=dr;if(l->top>max)l->top=max;if(l->top<l->bounds.top)l->top=l->bounds.top;
    max=l->bounds.right-(l->view.right-l->view.left)/l->cw;
    if(max<l->bounds.left)max=l->bounds.left;
    l->left+=dc;if(l->left>max)l->left=max;if(l->left<l->bounds.left)l->left=l->bounds.left;
    list_sync(l);list_redraw(l);
}
// The stock LDEF presents 24 rows in an eight-row list. Only page the
// front market dialog. The portfolio and every other list keep their own state.
static ListState *stock_list(uint32_t owner){
    if(!owner||owner!=g_front_dlg)return NULL;
    for(unsigned i=0;i<16;i++){
        ListState *l=lists+i;
        if(l->handle&&l->owner==owner&&list_cols(l)==1&&list_rows(l)==24&&
           l->ch>0&&l->view.bottom-l->view.top==8*l->ch)return l;
    }
    return NULL;
}
int mr_selected_stock(uint32_t owner){
    ListState *l=stock_list(owner);
    if(!l&&owner&&owner==g_front_dlg)for(int i=0;i<16;i++){
        ListState *candidate=lists+i;
        if(candidate->handle&&candidate->owner==owner&&list_cols(candidate)==1&&list_rows(candidate)<=8){
            l=candidate;break;
        }
    }
    if(l&&l->cells)for(int i=0;i<list_rows(l);i++)if(l->cells[i].selected)return i;
    return -1;
}
int mr_stock_page(uint32_t owner){
    ListState *l=stock_list(owner);
    return l?(l->top-l->bounds.top)/8:-1;
}
void mr_request_stock_page(uint32_t owner,int page){
    ListState *l=stock_list(owner);
    if(l&&page>=0&&page<3)l->requested_page=page+1;
}
// Re-enter the lifted list drawing code only from its modal loop, never
// from the SDL event handler. Scrolling preserves the selected stock ID.
static void apply_stock_page(uint32_t dialog){
    ListState *l=stock_list(dialog);
    if(!l||!l->requested_page)return;
    int delta=l->bounds.top+8*(l->requested_page-1)-l->top;
    l->requested_page=0;
    if(!delta)return;
    M68K saved=M;
    list_scroll(l,0,delta);
    M=saved;
    if(getenv("MR_LIST_TRACE"))fprintf(stderr,"[stock] top=%d owner=%x port=%x\n",l->top,l->owner,g_cur_port);
}
static int list_trap(void){
    unsigned selector=pop16();
    switch(selector){
    case 0x00: { /* LActivate: a purchase or portfolio dialog changes focus. */
        ListState *l=get_list(pop32());int active=pop16()!=0;
        if(l)m68k_w8(l->record+37,active);
    } break;
    case 0x44: { /* LNew */
        int vert=pop16()!=0,horiz=pop16()!=0,grow=pop16()!=0,draw=pop16()!=0;
        (void)grow;
        uint32_t owner=pop32();int proc=(int16_t)pop16(),cw,ch;pt_unpack(pop32(),&cw,&ch);
        Rect b=rd_rect(pop32()),view=rd_rect(pop32());
        if(getenv("MR_LIST_TRACE"))fprintf(stderr,"[list] window=%x proc=%d scroll=%d,%d view=%d,%d,%d,%d data=%d,%d,%d,%d cell=%d,%d\n",owner,proc,horiz,vert,view.left,view.top,view.right,view.bottom,b.left,b.top,b.right,b.bottom,cw,ch);
        ListState *l=NULL;for(unsigned i=0;i<16;i++)if(!lists[i].handle){l=&lists[i];break;}
        if(!l||b.right<=b.left||b.bottom<b.top){ret32(0);break;}
        uint32_t h=new_handle_data(86),record=m68k_r32(h),def=res_get(0x4c444546u,proc);
        if(!h||!def){ret32(0);break;}
        if(cw<1)cw=view.right-view.left;if(ch<1)ch=12;if(cw<1)cw=1;
        *l=(ListState){.handle=h,.record=record,.owner=owner,.definition=m68k_r32(def),.view=view,.bounds=b,.cw=cw,.ch=ch,.top=b.top,.left=b.left,.draw=draw};
        l->cells=calloc((size_t)(list_rows(l)?list_rows(l):1)*list_cols(l),sizeof *l->cells);
        wr_rect(record,&view);m68k_w32(record+8,owner);m68k_w16(record+16,ch);m68k_w16(record+18,cw);
        m68k_w8(record+37,1);m68k_w32(record+64,def);list_sync(l);
        list_call(l,0,0,0,view);ret32(h);list_redraw(l);
    } break;
    case 0x28: { /* LDispose */
        ListState *l=get_list(pop32());if(l){list_call(l,3,0,0,l->view);for(int i=0;i<list_rows(l)*list_cols(l);i++)free(l->cells[i].data);free(l->cells);*l=(ListState){0};}
    } break;
    case 0x08: case 0x24: { /* LAddRow, LDelRow */
        ListState *l=get_list(pop32());int row=(int16_t)pop16(),n=(int16_t)pop16();
        list_change_rows(l,n,row,selector==8);if(selector==8)ret16(row);
    } break;
    case 0x58: { /* LSetCell */
        ListState *l=get_list(pop32());int col,row;pt_unpack(pop32(),&col,&row);unsigned len=pop16();uint32_t src=pop32();
        ListCell *c=list_cell(l,col,row);if(c&&src<=M.memsize&&len<=M.memsize-src){
            uint8_t *data=len?malloc(len):NULL;if(data)memcpy(data,M.mem+src,len);
            free(c->data);c->data=data;c->size=data?len:0;list_redraw(l);
        }
    } break;
    case 0x38: { /* LGetCell */
        ListState *l=get_list(pop32());int col,row;pt_unpack(pop32(),&col,&row);uint32_t size=pop32(),dst=pop32();
        ListCell *c=list_cell(l,col,row);unsigned n=m68k_r16(size);if(!c)n=0;else if(n>c->size)n=c->size;
        if(n&&dst<=M.memsize&&n<=M.memsize-dst)memcpy(M.mem+dst,c->data,n);m68k_w16(size,n);
    } break;
    case 0x3c: { /* LGetSelect */
        ListState *l=get_list(pop32());uint32_t cell=pop32();int next=pop16()!=0,found=0;
        int col=(int16_t)m68k_r16(cell+2),row=(int16_t)m68k_r16(cell);
        if(l){
            if(next){
                if(row<l->bounds.top)row=l->bounds.top;if(col<l->bounds.left)col=l->bounds.left;
                for(;row<l->bounds.bottom&&!found;row++,col=l->bounds.left)for(;col<l->bounds.right;col++){
                    ListCell *c=list_cell(l,col,row);if(c&&c->selected){m68k_w16(cell,row);m68k_w16(cell+2,col);found=1;break;}
                }
            }else{ListCell *c=list_cell(l,col,row);found=c&&c->selected;}
        }
        retbool(found);
    } break;
    case 0x5c: { /* LSetSelect */
        ListState *l=get_list(pop32());int col,row;pt_unpack(pop32(),&col,&row);int selected=pop16()!=0;
        ListCell *c=list_cell(l,col,row);if(c){c->selected=selected;list_redraw(l);}
    } break;
    case 0x2c: { /* LDoDraw */ListState *l=get_list(pop32());int draw=pop16()!=0;if(l){l->draw=draw;list_redraw(l);}} break;
    case 0x64: { /* LUpdate */ListState *l=get_list(pop32());(void)pop32();list_redraw(l);} break;
    case 0x50: { /* LScroll */ListState *l=get_list(pop32());int dr=(int16_t)pop16(),dc=(int16_t)pop16();list_scroll(l,dc,dr);} break;
    case 0x18: { /* LClick */
        ListState *l=get_list(pop32());(void)pop16();int x,y;pt_unpack(pop32(),&x,&y);int double_click=0;
        if(l&&m68k_r8(l->record+37)&&pt_in_rect(x,y,&l->view)){
            int col=l->left+(x-l->view.left)/l->cw,row=l->top+(y-l->view.top)/l->ch;
            ListCell *c=list_cell(l,col,row);if(c){
                uint32_t now=plat_ticks();double_click=l->last_click&&now-l->last_click<25&&l->last_col==col&&l->last_row==row;
                for(int i=0;i<list_rows(l)*list_cols(l);i++)l->cells[i].selected=0;c->selected=1;
                if(getenv("MR_LIST_TRACE"))fprintf(stderr,"[list-select] row=%d col=%d\n",row,col);
                l->last_click=now;l->last_row=row;l->last_col=col;
                m68k_w16(l->record+56,row);m68k_w16(l->record+58,col);list_redraw(l);
            }
        }
        retbool(double_click);
    } break;
    default:fprintf(stderr,"List Manager selector %x unimplemented\n",selector);return 0;
    }
    return 1;
}

/* Live display changes resize the QuickDraw device and use A-Train's
 * original GrowWindow handler to recalculate the game viewport and controls.
 * Screen buffers reserve maximum space at initialization, keeping pointers
 * valid while their row strides and rectangles change. */
int mr_editor_mode;
const char *mr_initial_document;

// Construction Set uses one sampled-sound channel for its editing tools.
// The callback runs on the guest event thread, never the audio thread.
static struct { uint32_t channel,callback,command,finish; } editor_sound;
static void editor_sound_pump(void){
    if(!editor_sound.callback||!editor_sound.command||(int32_t)(plat_ticks()-editor_sound.finish)<0)return;
    M68K saved=M;
    SP-=4;m68k_w32(SP,editor_sound.channel);
    SP-=4;m68k_w32(SP,editor_sound.command);
    editor_sound.command=0;
    m68k_call(editor_sound.callback);
    M=saved;
}
static int editor_sample(uint32_t header){
    // Standard SoundHeader, inline unsigned mono samples, 16.16 Hz.
    if(!header||header>M.memsize-22||m68k_r8(header+20)||m68k_r32(header))return -50;
    uint32_t count=m68k_r32(header+4),rate=m68k_r32(header+8)>>16;
    if(!count||count>M.memsize-header-22||rate<4000||count>65535)return -50;
    unsigned frames=(count*22200u+rate-1)/rate;
    uint8_t *pcm=malloc(frames);
    if(!pcm)return -108;
    for(unsigned i=0;i<frames;i++)pcm[i]=M.mem[header+22+i*rate/22200u];
    plat_audio_pcm(pcm,frames);
    free(pcm);
    editor_sound.finish=plat_ticks()+(frames+369)/370;
    return 0;
}
static uint32_t resize_entry;
static uint32_t close_tool_entry,close_tool_window_slot,pending_close_tool;
void mr_set_close_tool_entry(uint32_t entry,uint32_t slot){close_tool_entry=entry;close_tool_window_slot=slot;}
static int requested_grow_width,requested_grow_height;
static int applying_view;
void mr_set_resize_entry(uint32_t entry){resize_entry=entry;}
static void resize_pixmap(uint32_t p,int width,int height){
    if(!p||m68k_r32(p)!=color_pixels)return;
    Rect b=rd_rect(p+6);b.right=b.left+width;b.bottom=b.top+height;
    m68k_w16(p+4,0x8000|color_row_bytes);wr_rect(p+6,&b);
}
static void resize_screen_storage(int width,int height){
    int old_w=QD_W,old_h=QD_H;
    unsigned old_color=color_row_bytes,new_color=(width+1)/2;
    uint8_t *copy=malloc((size_t)old_color*old_h);
    if(!copy)return;
    if(color_pixels){
        memcpy(copy,M.mem+color_pixels,(size_t)old_color*old_h);
        memset(M.mem+color_pixels,0,(size_t)QD_MAX_W/2*QD_MAX_H);
        unsigned bytes=old_color<new_color?old_color:new_color;
        for(int y=0;y<old_h&&y<height;y++)memcpy(M.mem+color_pixels+(size_t)y*new_color,copy+(size_t)y*old_color,bytes);
    }
    unsigned old_mono=old_w/8,new_mono=width/8;
    if(g_screen_base){
        memcpy(copy,M.mem+g_screen_base,(size_t)old_mono*old_h);
        memset(M.mem+g_screen_base,0,(size_t)QD_MAX_W/8*QD_MAX_H);
        unsigned bytes=old_mono<new_mono?old_mono:new_mono;
        for(int y=0;y<old_h&&y<height;y++)memcpy(M.mem+g_screen_base+(size_t)y*new_mono,copy+(size_t)y*old_mono,bytes);
    }
    free(copy);qd_width=width;qd_height=height;color_row_bytes=new_color;
    Rect screen={0,0,height,width},desktop={20,0,height,width};
    if(g_qd_globals)bitmap_screen(g_qd_globals-122);
    m68k_w16(LM_SCREENROW,new_mono);
    uint32_t gray=m68k_r32(0x9ee);if(gray)rgn_put(gray,&desktop);
    uint32_t wm=m68k_r32(0x9de);if(wm){bitmap_screen(wm+2);wr_rect(wm+16,&screen);port_regions(wm,&screen);}
    if(color_device){
        uint32_t device=m68k_r32(color_device),pm=m68k_r32(m68k_r32(device+22));
        resize_pixmap(pm,width,height);wr_rect(device+34,&screen);
    }
    for(unsigned i=0;i<screen_pixmap_count;i++)resize_pixmap(m68k_r32(screen_pixmaps[i]),width,height);
    for(int i=0;i<g_nwins;i++){
        uint32_t w=g_wins[i],pm=color_port_pixmap(w);
        if(pm)resize_pixmap(pm,width,height);
        else if(m68k_r32(w+2)==g_screen_base)bitmap_screen(w+2);
    }
    plat_recreate_texture();
    if(g_cur_port){restore_color_port(g_cur_port);Rect clip=rgn_get(m68k_r32(g_cur_port+28));qd_set_clip(&clip);}
}
static void change_game_area(int width,int height){
    if(width==QD_W&&height==QD_H)return;
    reset_map_backing();
    if(!color_device||!g_screen_base){qd_width=width;qd_height=height;plat_recreate_texture();return;}
    uint32_t map=0;int index=-1;
    for(int i=0;i<g_nwins;i++)if(g_win_proc[i]==8&&m68k_r8(g_wins[i]+110)){map=g_wins[i];index=i;break;}
    resize_screen_storage(width,height);
    uint32_t screen_size=mr_editor_mode?0xf85fa:0xf8f4a;
    if(resize_entry&&m68k_r16(screen_size+2)){
        /* The original caches the display rectangle separately from the
         * offscreen capacity. Keep its positioning calculations current. */
        const Rect screen={0,0,height,width};
        wr_rect(mr_editor_mode?0xf7d32u:0xf8772u,&screen);
        m68k_w16(screen_size,height);m68k_w16(screen_size+2,width);
    }
    if(map&&resize_entry){
        Rect b=g_win_bounds[index];
        requested_grow_width=width-b.left-4;requested_grow_height=height-b.top-3;
        M68K saved=M;
        SP-=4;m68k_w32(SP,0);SP-=4;m68k_w32(SP,map);
        m68k_call(resize_entry);M=saved;
        requested_grow_width=requested_grow_height=0;
    }
    for(int i=0;i<g_nwins;i++){
        if(g_wins[i]==map||!m68k_r8(g_wins[i]+110))continue;
        Rect b=g_win_bounds[i],original=b;
        if(b.right>width)rect_offset(&b,width-b.right,0);
        if(b.bottom>height)rect_offset(&b,0,height-b.bottom);
        if(b.left<0)rect_offset(&b,-b.left,0);
        if(b.top<20)rect_offset(&b,0,20-b.top);
        if(b.left!=original.left||b.top!=original.top)position_color_window(g_wins[i],&b);
    }
    dlg_expose_behind();
    fprintf(stderr,"[display] game area %dx%d\n",QD_W,QD_H);
}
// Only host labels are UTF-8. Keys, guest strings and saves remain MacRoman.
const char *mr_extra_string(const char *key,int length){
    int lang=plat_get_language();
    if(lang<MR_JA||lang>=MR_LANGUAGES)return key;
    static const struct {const char *key,*value[MR_LANGUAGES-MR_JA];} catalog[]={
#include "atrain_languages.inc"
    };
    while(length>0&&key[length-1]==' ')length--;
    // Keys sorted by unsigned byte value at generation time.
    int lo=0,hi=sizeof catalog/sizeof catalog[0];
    while(lo<hi){
        int mid=(lo+hi)/2;
        const char *name=catalog[mid].key;
        int cmp=strncmp(key,name,length);
        if(!cmp){
            if(!name[length])return catalog[mid].value[lang-MR_JA];
            cmp=-1;
        }
        if(cmp>0)lo=mid+1;else hi=mid;
    }
    return key;
}
int mr_text_columns(const char *s){
    if(plat_get_language()<MR_JA)return (int)strlen(s);
    int columns=0;
    for(const unsigned char *p=(const unsigned char *)s;*p;p++){
        if((*p&0xc0)==0x80)continue;
        columns+=(*p>=0xe3)?2:1;
    }
    return columns;
}
const char *mr_localized_message(const char *text,int length){
    if(!plat_get_language()||length<1)return text;
    // Key the ski advisor by its heading. TextEdit can supply the body
    // with different line breaks and padding. Keep the English text intact.
    static const char ski_help[]="Ski Resort Construction:";
    if(length>(int)sizeof ski_help-1&&!memcmp(text,ski_help,sizeof ski_help-1))
        length=sizeof ski_help-1;
    if(plat_get_language()>=MR_JA){
        if(mr_editor_mode&&length==4&&!memcmp(text,"Cash",4))
            return mr_extra_string("Starting capital",16);
        return mr_extra_string(text,length);
    }
    int trimmed=length;while(trimmed>0&&text[trimmed-1]==' ')trimmed--;
    if(mr_editor_mode){
        static const char *const terms[][4]={
#include "editor_localization.inc"
        };
        for(unsigned i=0;i<sizeof terms/sizeof terms[0];i++){
            size_t n=strlen(terms[i][0]);
            if((n==(size_t)length||n==(size_t)trimmed)&&!memcmp(text,terms[i][0],n))
                return terms[i][plat_get_language()];
        }
    }
    if(plat_get_language()>=2){
        static const struct {const char *english,*french,*spanish;} translations[]={
#include "atrain_fr_es.inc"
        };
        for(unsigned i=0;i<sizeof translations/sizeof translations[0];i++){
            size_t n=strlen(translations[i].english);
            if((n==(size_t)length||n==(size_t)trimmed)&&!memcmp(text,translations[i].english,n))
                return plat_get_language()==2?translations[i].french:translations[i].spanish;
        }
        return text;
    }
    static const struct {const char *english,*german;} terms[]={
#include "atrain_localization.inc"
#include "atrain_localization_catalog.inc"
    };
    for(unsigned i=0;i<sizeof terms/sizeof terms[0];i++){
        size_t n=strlen(terms[i].english);
        if((n==(size_t)length||n==(size_t)trimmed)&&!memcmp(text,terms[i].english,n))return terms[i].german;
    }
    return text;
}
// Read STR# 129 directly. A presentation pass must never allocate guest
// handles or change the current resource file.
int mr_game_string(unsigned index,char text[256]){
    for(int i=0;i<g_nres;i++){
        const Res *r=g_res+i;
        if(r->file!=1||r->id!=129||strcmp(r->type,"STR#")||r->len<2)continue;
        const uint8_t *p=r->data,*end=p+r->len;
        if(!index||index>((unsigned)p[0]<<8|p[1]))break;
        p+=2;
        while(p<end){
            unsigned len=*p++;
            if(len>(size_t)(end-p))break;
            if(!--index){memcpy(text,p,len);text[len]=0;return len;}
            p+=len;
        }
        break;
    }
    text[0]=0;return 0;
}
// Use the game's own year counter for the clock and the bank's loan dates.
static void format_date(char date[16],int year,int month,int day){
    int lang=plat_get_language();
    if(lang==MR_JA||lang==MR_ZH)snprintf(date,16,"%02d/%02d/%02d",year,month,day);
    else if(lang==MR_EN)snprintf(date,16,"%02d/%02d/%02d",month,day,year);
    else{
        char sep=lang==MR_DE?'.':lang==MR_NL?'-':'/';
        snprintf(date,16,"%02d%c%02d%c%02d",day,sep,month,sep,year);
    }
}
int mr_localize_text(char text[256],int length){
    if(length>=8&&length<=10&&text[2]=='/'&&text[5]=='/'){
        char raw[11];
        memcpy(raw,text,length);raw[length]=0;
        int m,d,y,n=0;
        if(sscanf(raw,"%2d/%2d/%4d%n",&m,&d,&y,&n)==3&&n==length&&
           m>=1&&m<=12&&d>=1&&d<=31&&y>=0){
            format_date(text,y,m,d);
            return (int)strlen(text);
        }
    }
    const char *translation=mr_localized_message(text,length);
    if(translation==text)return length;
    size_t n=strlen(translation);
    if(n>=256)return length;
    memcpy(text,translation,n+1);return (int)n;
}
/* The native window presents the resource-defined menu bar over QuickDraw. */
static uint32_t speed_dialog_owner,speed_control_record;
static void sync_speed_control(uint32_t c){
    if(!c||c!=speed_control_record)return;
    int min=(int16_t)m68k_r16(c+20),max=(int16_t)m68k_r16(c+22);
    if(max>min)plat_set_simulation_speed((ctl_value(c)-min)*10/(max-min));
}
int mr_speed_slider_arrow(int maximum,int *x,int *y,int *value,int *target){
    uint32_t c=speed_control_record;
    if(!c||!speed_dialog_owner||!m68k_r8(speed_dialog_owner+110))return 0;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==speed_dialog_owner){
        Rect b=rd_rect(c+8);rect_offset(&b,g_win_bounds[i].left,g_win_bounds[i].top);
        int height=b.bottom-b.top;
        *x=maximum?b.right-height/2:b.left+height/2;*y=(b.top+b.bottom)/2;
        *value=ctl_value(c);*target=(int16_t)m68k_r16(c+(maximum?22:20));
        return 1;
    }
    return 0;
}
static uint32_t scrollbar_records[128];
static unsigned scrollbar_count;
static int is_scrollbar(uint32_t c){
    for(unsigned i=0;i<scrollbar_count;i++)if(scrollbar_records[i]==c)return 1;
    return 0;
}
static void forget_scrollbar(uint32_t c){
    for(unsigned i=0;i<scrollbar_count;i++)if(scrollbar_records[i]==c){
        scrollbar_records[i]=scrollbar_records[--scrollbar_count];return;
    }
}
static void forget_window_controls(uint32_t w){
    /* CloseWindow disposes all ControlHandles in its WindowRecord. A-Train
     * reuses one static DialogRecord for the speed slider and other reports. */
    uint32_t handle=m68k_r32(w+140);
    m68k_w32(w+140,0);
    for(unsigned guard=0;handle&&guard<128;guard++){
        if(handle>M.memsize-4)break;
        uint32_t c=m68k_r32(handle);
        if(!c||c>M.memsize-40||m68k_r32(c+4)!=w)break;
        uint32_t next=m68k_r32(c);
        forget_scrollbar(c);m68k_w32(c+16,0);
        m68k_w32(handle,0);hsz_set(handle,0);
        if(getenv("MR_SCROLL_TRACE"))fprintf(stderr,"[scroll-disposed] owner=%06x control=%06x\n",w,c);
        handle=next;
    }
    for(unsigned i=0;i<scrollbar_count;){
        if(m68k_r32(scrollbar_records[i]+4)==w)scrollbar_records[i]=scrollbar_records[--scrollbar_count];
        else i++;
    }
    if(speed_dialog_owner==w)speed_control_record=0;
}
static void add_scrollbar(uint32_t c,int proc){
    forget_scrollbar(c);
    if(c&&(proc>>4)==1&&scrollbar_count<128)scrollbar_records[scrollbar_count++]=c;
    if(c&&(proc>>4)==1&&speed_dialog_owner&&m68k_r32(c+4)==speed_dialog_owner){
        speed_control_record=c;
        int saved=plat_get_simulation_speed();
        int min=(int16_t)m68k_r16(c+20),max=(int16_t)m68k_r16(c+22);
        if(saved>=0&&max>min)ctl_set_value(c,min+saved*(max-min)/10);
        sync_speed_control(c);
    }
    if(c&&getenv("MR_SPEED_TRACE")){
        Rect b=rd_rect(c+8);
        fprintf(stderr,"[control] owner=%06x record=%06x proc=%d value=%d range=%d..%d box=%d,%d,%d,%d\n",m68k_r32(c+4),c,proc,ctl_value(c),(int16_t)m68k_r16(c+20),(int16_t)m68k_r16(c+22),b.left,b.top,b.right,b.bottom);
    }
}
typedef struct {int vertical,start,end,arrow,thumb,thumb_size,min,max;} ScrollGeometry;
static ScrollGeometry scroll_geometry(uint32_t c){
    Rect b=rd_rect(c+8);
    int vertical=b.bottom-b.top>b.right-b.left;
    int start=vertical?b.top:b.left,end=vertical?b.bottom:b.right;
    int arrow=vertical?b.right-b.left:b.bottom-b.top;
    if(arrow<1)arrow=1;
    int min=(int16_t)m68k_r16(c+20),max=(int16_t)m68k_r16(c+22);
    int thumb_size=arrow,travel=end-start-3*arrow;
    if(travel<0)travel=0;
    int val=(int16_t)m68k_r16(c+18);
    int rounding=c==speed_control_record?(max-min)/2:0;
    int thumb=start+arrow+(max>min?((val-min)*travel+rounding)/(max-min):0);
    return (ScrollGeometry){vertical,start,end,arrow,thumb,thumb_size,min,max};
}
int mr_speed_slider_drag_points(int step,int *start_x,int *start_y,int *end_x,int *end_y){
    uint32_t c=speed_control_record;
    if(!c||!speed_dialog_owner||!m68k_r8(speed_dialog_owner+110))return 0;
    if(step<0)step=0;if(step>10)step=10;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==speed_dialog_owner){
        ScrollGeometry g=scroll_geometry(c);if(g.vertical||g.max<=g.min)return 0;
        Rect b=rd_rect(c+8);
        int origin_x=g_win_bounds[i].left,origin_y=g_win_bounds[i].top,travel=g.end-g.start-3*g.arrow;
        if(travel<=0)return 0;
        *start_x=origin_x+g.thumb+g.thumb_size/2;
        *start_y=origin_y+(b.top+b.bottom)/2;
        *end_x=origin_x+g.start+g.arrow+g.thumb_size/2+(step*travel+5)/10;
        *end_y=*start_y;return 1;
    }
    return 0;
}
static int control_part(uint32_t c,int x,int y){
    Rect b=rd_rect(c+8);
    if(!m68k_r8(c+16)||m68k_r8(c+17)==255||x<b.left||x>=b.right||y<b.top||y>=b.bottom)return 0;
    if(!is_scrollbar(c))return 10;
    ScrollGeometry g=scroll_geometry(c);
    int pos=g.vertical?y:x;
    if(pos<g.start+g.arrow)return 20;
    if(pos>=g.end-g.arrow)return 21;
    if(pos<g.thumb)return 22;
    if(pos>=g.thumb+g.thumb_size)return 23;
    return 129;
}
static uint32_t menus[32];
static int menu_count,menu_visible,menu_active=-1,menu_hover=-1;

static uint32_t menu_data(int index) {
    return index>=0&&index<menu_count?m68k_r32(menus[index]):0;
}
static uint32_t menu_item(uint32_t p,int item) {
    if(!p||item<1)return 0;
    if(mr_editor_mode&&item>=7&&m68k_r16(p)==133&&!plat_get_modern_houses())return 0;
    uint32_t o=p+15+m68k_r8(p+14);
    for(int i=1;i<=255&&m68k_r8(o);i++){
        if(i==item)return o;
        o+=5+m68k_r8(o);
    }
    return 0;
}
static int menu_enabled(uint32_t p,int item) {
    return p&&item>=0&&(item>=32||(m68k_r32(p+10)&(1u<<item)));
}
static int localized_label(char label[256],uint32_t address,int length){
    if(length>255)length=255;
    for(int i=0;i<length;i++){
        unsigned ch=m68k_r8(address+i);
        label[i]=ch==0x14?(char)0xf0:(char)ch;
    }
    label[length]=0;return mr_localize_text(label,length);
}
static int localized_menu_length(uint32_t address,int length){
    char label[256];localized_label(label,address,length);
    return mr_text_columns(label);
}
static int menu_hidden(uint32_t p){
    return p&&m68k_r16(p)==131&&plat_preferences_gear();
}
static int menu_left(int index) {
    int x=5;
    for(int i=0;i<index;i++){
        uint32_t p=menu_data(i);
        if(menu_hidden(p))continue;
        int n=localized_menu_length(p+15,m68k_r8(p+14));
        x+=16+8*n;
    }
    return x;
}
static int menu_at(int h) {
    for(int i=0;i<menu_count;i++)if(h>=menu_left(i)&&h<menu_left(i+1))return i;
    return -1;
}
static int menu_width(uint32_t p) {
    int width=110;
    for(int i=1;i<=255;i++){
        uint32_t o=menu_item(p,i);if(!o)break;
        int n=localized_menu_length(o+1,m68k_r8(o))*8+45;if(n>width)width=n;
    }
    return width;
}
static void overlay_rect(uint32_t *frame,int x,int y,int width,int height,uint32_t color){
    for(int v=y;v<y+height;v++)if(v>=0&&v<QD_H)
        for(int h=x;h<x+width;h++)if(h>=0&&h<QD_W)frame[v*QD_W+h]=color;
}
/* Each control belongs to its original window, even while another dialog
 * covers that window in guest coordinates. Clip the desktop overlay both to
 * the owner and to the visible portion of its stacking level. */
static void overlay_scroll_rect(uint32_t *frame,int owner,int x,int y,int width,int height,uint32_t color){
    Rect r={y,x,y+height,x+width},clip,canvas={0,0,QD_H,QD_W};
    if(width<=0||height<=0||!rect_sect(&r,&g_win_bounds[owner],&clip)||!rect_sect(&clip,&canvas,&clip))return;
    for(int py=clip.top;py<clip.bottom;py++)for(int px=clip.left;px<clip.right;px++){
        int covered=0;
        for(int i=owner+1;i<g_nwins;i++)if(g_wins[i]&&m68k_r8(g_wins[i]+110)&&pt_in_rect(px,py,&g_win_bounds[i])){covered=1;break;}
        if(!covered)frame[(size_t)py*QD_W+px]=color;
    }
}
static void overlay_scrollbars(uint32_t *frame){
    for(int w=0;w<g_nwins;w++){
        uint32_t owner=g_wins[w];
        if(!owner||!m68k_r8(owner+110)||g_win_proc[w]==8||(g_front_dlg&&owner!=g_front_dlg))continue;
        uint32_t h=m68k_r32(owner+140);
        for(unsigned guard=0;h&&guard<128;guard++){
            uint32_t c=m68k_r32(h);if(!c)break;h=m68k_r32(c);
            if(!is_scrollbar(c)||!m68k_r8(c+16)||m68k_r32(c+4)!=owner)continue;
            Rect b=rd_rect(c+8);rect_offset(&b,g_win_bounds[w].left,g_win_bounds[w].top);
            int width=b.right-b.left,height=b.bottom-b.top;
            if(getenv("MR_SCROLL_TRACE")){static unsigned traces;if(traces++<35)fprintf(stderr,"[scroll] owner=%06x box=%d,%d,%d,%d\n",owner,b.left,b.top,b.right,b.bottom);}
            if(width<=0||height<=0)continue;
            ScrollGeometry g=scroll_geometry(c);
            overlay_scroll_rect(frame,w,b.left,b.top,width,height,0xffa5a9adu);
            if(g.vertical){
                int y=b.top+g.thumb-g.start;
                overlay_scroll_rect(frame,w,b.left+1,b.top+1,width-2,g.arrow-2,0xffd5d8dau);
                overlay_scroll_rect(frame,w,b.left+1,b.bottom-g.arrow+1,width-2,g.arrow-2,0xffd5d8dau);
                overlay_scroll_rect(frame,w,b.left+1,y,width-2,g.thumb_size,0xffe0e2e4u);
                for(int k=0;k<4;k++){overlay_scroll_rect(frame,w,b.left+width/2-k,b.top+5+k,2*k+1,1,0xff414449u);overlay_scroll_rect(frame,w,b.left+width/2-k,b.bottom-6-k,2*k+1,1,0xff414449u);}
            }else{
                int x=b.left+g.thumb-g.start;
                overlay_scroll_rect(frame,w,b.left+1,b.top+1,g.arrow-2,height-2,0xffd5d8dau);
                overlay_scroll_rect(frame,w,b.right-g.arrow+1,b.top+1,g.arrow-2,height-2,0xffd5d8dau);
                overlay_scroll_rect(frame,w,x,b.top+1,g.thumb_size,height-2,0xffe0e2e4u);
                for(int k=0;k<4;k++){overlay_scroll_rect(frame,w,b.left+5+k,b.top+height/2-k,1,2*k+1,0xff414449u);overlay_scroll_rect(frame,w,b.right-6-k,b.top+height/2-k,1,2*k+1,0xff414449u);}
            }
        }
    }
}
static int map_window_index(void){
    for(int i=0;i<g_nwins;i++)if(g_win_proc[i]==8&&g_wins[i]&&m68k_r8(g_wins[i]+110))return i;
    return -1;
}
uint32_t mr_game_map_owner(void){int i=map_window_index();return i<0?0:g_wins[i];}
int mr_game_map_bounds(Rect *box){
    int i=map_window_index();if(i<0)return 0;
    *box=g_win_bounds[i];return 1;
}
int mr_game_content_bounds(Rect *box,Rect *status){
    int i=map_window_index();
    if(i<0)return 0;
    Rect map=g_win_bounds[i];
    *box=(Rect){0,0,map.bottom,map.right};
    if(status)*status=(Rect){0,0,0,0};
    for(uint32_t h=m68k_r32(g_wins[i]+140);h;){
        uint32_t c=m68k_r32(h);if(!c)break;h=m68k_r32(c);
        if(!is_scrollbar(c)||!m68k_r8(c+16))continue;
        Rect b=rd_rect(c+8);rect_offset(&b,map.left,map.top);
        if(scroll_geometry(c).vertical){
            if(b.left<box->right)box->right=b.left;
        }else{
            if(b.top<box->bottom)box->bottom=b.top;
            if(status&&b.left>map.left)*status=(Rect){b.top,map.left,b.bottom,b.left};
        }
    }
    if(box->right>QD_W)box->right=QD_W;
    if(box->bottom>QD_H)box->bottom=QD_H;
    return box->right>0&&box->bottom>0;
}
int mr_can_pan(void){
    int index=map_window_index();
    return index>=0&&!g_front_dlg&&menu_active==-1;
}
int mr_scroll_point(int horizontal,int direction,int *x,int *y){
    int i=map_window_index();if(i<0||!mr_can_pan())return 0;
    uint32_t owner=g_wins[i];
    for(uint32_t h=m68k_r32(owner+140);h;){
        uint32_t c=m68k_r32(h);if(!c)break;h=m68k_r32(c);
        if(!is_scrollbar(c)||!m68k_r8(c+16)||m68k_r8(c+17)==255)continue;
        ScrollGeometry g=scroll_geometry(c);
        if(g.vertical==horizontal)continue;
        int value=ctl_value(c);
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[pan] control %s value=%d range=%d..%d direction=%d\n",horizontal?"horizontal":"vertical",value,g.min,g.max,direction);
        if((direction<0&&value<=g.min)||(direction>0&&value>=g.max))return 0;
        Rect b=rd_rect(c+8);
        int target=direction<0?g.start+g.arrow/2:g.end-1-g.arrow/2;
        *x=g_win_bounds[i].left+(horizontal?target:(b.left+b.right)/2);
        *y=g_win_bounds[i].top+(horizontal?(b.top+b.bottom)/2:target);
        return 1;
    }
    return 0;
}
static void overlay_text(uint32_t *frame,int x,int y,uint32_t str,int length,uint32_t color){
    char text[256];
    length=localized_label(text,str,length);
    plat_ttf_text(frame,QD_W,QD_H,x,y,text,length,color);
}
static int has_titlebar(int i){
    int p=g_win_proc[i];return p==0||p==4||p==8||p==12;
}
static void overlay_titlebars(uint32_t *frame){
    for(int i=0;i<g_nwins;i++){
        uint32_t w=g_wins[i];if(!w||!m68k_r8(w+110)||!has_titlebar(i))continue;
        Rect b=g_win_bounds[i];int width=b.right-b.left,y=b.top-18;
        if(y<20)y=20;
        if(y>=b.top||width<=0)continue;
        uint32_t title=m68k_r32(m68k_r32(w+134));int n=title?m68k_r8(title):0;
        overlay_rect(frame,b.left,y,width,b.top-y,m68k_r8(w+111)?0xffc7cbd0u:0xffa4a8adu);
        overlay_rect(frame,b.left,y,width,1,0xff555a60u);
        if(n)overlay_text(frame,b.left+(width-n*8)/2,y+3,title+1,n,0xff202020u);
        if(m68k_r8(w+112)){overlay_rect(frame,b.left+4,y+3,11,11,0xff575b61u);overlay_rect(frame,b.left+5,y+4,9,9,0xffe6e8eau);}
    }
}
static uint32_t updating_map;
int mr_game_window_visible(void){
    return map_window_index()>=0;
}
void mr_refresh_map(void){
    int i=map_window_index();
    if(i>=0){
        /* The original update handler at 0x242944 otherwise just copies
         * its cached bitmap. Request a full tile pass before that copy. */
        if(map_redraw_flag)m68k_w8(map_redraw_flag,1);
        win_dirty(g_wins[i],1);g_update_pending=1;
    }
}
int mr_map_frame_ready(void){
    int i=map_window_index();
    return i<0||(!g_win_pending[i]&&updating_map!=g_wins[i]);
}
/* The original title picture remains on the screen beneath the scenario
 * dialog even when the guest marks its window hidden. Retain its drawn bounds
 * as well as the visible modal window when fitting the startup screen. */
static Rect intro_picture;
static int intro_picture_valid;
int mr_intro_content_bounds(Rect *box){
    int found=0;
    Rect canvas={0,0,QD_H,QD_W};
    if(intro_picture_valid&&rect_sect(&intro_picture,&canvas,box))found=1;
    for(int i=0;i<g_nwins;i++){
        uint32_t w=g_wins[i];
        if(!w||!m68k_r8(w+110))continue;
        Rect b=g_win_bounds[i],visible;
        if(has_titlebar(i))b.top-=18;
        if(!rect_sect(&b,&canvas,&visible))continue;
        if(!found){*box=visible;found=1;}
        else{
            if(visible.left<box->left)box->left=visible.left;
            if(visible.top<box->top)box->top=visible.top;
            if(visible.right>box->right)box->right=visible.right;
            if(visible.bottom>box->bottom)box->bottom=visible.bottom;
        }
    }
    return found;
}
int mr_modal_bounds(Rect *box){
    if(!g_front_dlg)return 0;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==g_front_dlg&&m68k_r8(g_wins[i]+110)){*box=g_win_bounds[i];return 1;}
    return 0;
}
static int primary_toolbar(int i){
    if(i<0||i>=g_nwins||g_win_proc[i]!=3200||!g_wins[i]||!m68k_r8(g_wins[i]+110))return 0;
    Rect b=g_win_bounds[i];
    return b.left<=4&&b.right-b.left<=80&&b.bottom-b.top>=180;
}
int mr_toolbar_bounds(Rect *box){
    for(int i=0;i<g_nwins;i++)if(primary_toolbar(i)){*box=g_win_bounds[i];return 1;}
    return 0;
}
/* Resolve the visual grid against the actual Mac button rectangles.
 * The resource table is ordered by command, not by screen position. */
int mr_toolbar_cell(int row,int column,Rect *box){
    Rect b;
    if(!toolbar_button_table||!mr_toolbar_bounds(&b)||row<0||row>=15)return 0;
    int n=(int)m68k_r32(toolbar_button_table);
    if(n!=23)return 0;
    static Rect cells[23],cached_bounds;
    static uint32_t cached_table;
    if(cached_table==toolbar_button_table&&!memcmp(&cached_bounds,&b,sizeof b)){
        *box=cells[row<8?row*2+(column!=0):row+8];return 1;
    }
    cached_bounds=b;cached_table=toolbar_button_table;
    for(int i=0;i<n;i++){
        uint32_t p=toolbar_button_table+(uint32_t)(i+1)*24;
        int x=b.left+(int16_t)m68k_r16(p+6),y=b.top+(int16_t)m68k_r16(p+10);
        Rect v={y,x,y+(int16_t)m68k_r16(p+18),x+(int16_t)m68k_r16(p+14)};
        int j=i;
        while(j&&(cells[j-1].top>v.top||(cells[j-1].top==v.top&&cells[j-1].left>v.left))){
            cells[j]=cells[j-1];j--;
        }
        cells[j]=v;
    }
    *box=cells[row<8?row*2+(column!=0):row+8];return 1;
}
int mr_toolbar_button_at(int x,int y){
    Rect b;if(!toolbar_button_table||!mr_toolbar_bounds(&b)||!pt_in_rect(x,y,&b))return 0;
    int count=(int)m68k_r32(toolbar_button_table);
    if(count<1||count>64)return 0;
    x-=b.left;y-=b.top;
    for(int i=1;i<=count;i++){
        uint32_t p=toolbar_button_table+(uint32_t)i*24;
        int left=(int16_t)m68k_r16(p+6),top=(int16_t)m68k_r16(p+10);
        int width=(int16_t)m68k_r16(p+14),height=(int16_t)m68k_r16(p+18);
        if(x>=left&&x<left+width&&y>=top&&y<top+height){
            if(!mr_editor_mode&&(i==21||i==22)){
                MRToolbarLabel labels[32];int n=mr_toolbar_labels(labels,32);
                for(int j=0;j<n;j++)if(!strcmp(labels[j].text,i==21?"Stocks":"Bank")&&
                   (labels[j].argb&0xffffffu)>0x404040u)return 0;
            }
            return i;
        }
    }
    return 0;
}
int mr_window_is_visible(uint32_t owner){
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner)return m68k_r8(owner+110)!=0;
    return 0;
}
uint32_t mr_toolbar_panel_owner(void){
    for(int i=g_nwins-1;i>=0;i--){
        uint32_t w=g_wins[i];
        if(!w||!m68k_r8(w+110)||g_win_proc[i]==8||primary_toolbar(i))continue;
        if(g_front_dlg&&w!=g_front_dlg)continue;
        return g_win_tool[i]?w:0;
    }
    return 0;
}
static int floating_palette(int i){
    return i>=0&&i<g_nwins&&g_win_proc[i]==3200&&g_wins[i]&&m68k_r8(g_wins[i]+110)&&!primary_toolbar(i);
}
static int floating_suppressed;
int mr_queue_close_tool_for(uint32_t requested_owner){
    if(!close_tool_entry||!close_tool_window_slot||g_front_dlg)return 0;
    uint32_t owner=m68k_r32(close_tool_window_slot);
    if(requested_owner&&requested_owner!=owner)return 0;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner&&floating_palette(i)){
        pending_close_tool=owner;return 1;
    }
    return 0;
}
#include "bulldozer.inc"
int mr_queue_close_tool(void){return mr_queue_close_tool_for(0);}
static void apply_close_tool(void){
    uint32_t owner=pending_close_tool;pending_close_tool=0;
    if(!owner||!close_tool_entry||g_front_dlg||m68k_r32(close_tool_window_slot)!=owner)return;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner&&floating_palette(i)){
        M68K saved=M;
        m68k_call(close_tool_entry);
        M=saved;
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[dismiss] original tool close completed window=%06x\n",owner);
        return;
    }
}
int mr_train_tool_open(void){
    if(floating_suppressed||g_front_dlg)return 0;
    for(int i=0;i<g_nwins;i++)if(floating_palette(i)){
        Rect b=g_win_bounds[i];
        if(mr_editor_mode?(b.right-b.left==146&&b.bottom-b.top>=210):(b.right-b.left==140&&b.bottom-b.top==196))return 1;
    }
    return 0;
}
int mr_has_floating_palette(void){
    for(int i=0;i<g_nwins;i++)if(floating_palette(i))return !floating_suppressed;
    return 0;
}
void mr_suppress_floating_palette(int suppressed){floating_suppressed=suppressed!=0;}
int mr_floating_palette_suppressed(void){
    if(!floating_suppressed)return 0;
    for(int i=0;i<g_nwins;i++)if(floating_palette(i))return 1;
    floating_suppressed=0;return 0;
}
int mr_window_overlays(MRWindowOverlay *out,int capacity){
    int n=0,map=map_window_index();
    for(int i=0;i<g_nwins&&n<capacity;i++){
        uint32_t w=g_wins[i];
        if(!w||!m68k_r8(w+110)||i==map||primary_toolbar(i))continue;
        if(floating_suppressed&&floating_palette(i))continue;
        /* Modal input blocks the other floating windows. */
        if(g_front_dlg&&w!=g_front_dlg)continue;
        Rect b=g_win_bounds[i];
        if(has_titlebar(i)){b.top-=18;if(b.top<20)b.top=20;}
        if(b.left<0)b.left=0;if(b.top<0)b.top=0;
        if(b.right>QD_W)b.right=QD_W;if(b.bottom>QD_H)b.bottom=QD_H;
        int satellite=0;
        if(g_win_proc[i]==4&&b.right-b.left==142&&b.bottom-b.top==(mr_editor_mode?317:302)){
            uint32_t h=m68k_r32(w+134),p=h&&h<=M.memsize-4?m68k_r32(h):0;
            satellite=p&&p<=M.memsize-10&&m68k_r8(p)==9&&!memcmp(M.mem+p+1,"Satellite",9);
        }
        if(b.right>b.left&&b.bottom>b.top)out[n++]=(MRWindowOverlay){b,w,floating_palette(i),w==g_front_dlg,satellite};
    }
    return n;
}
// Read the original track tool's anchor, optional elbow and moving end.
// Draw over the clean map copy, leaving QuickDraw and the tool's XOR
// erase/redraw cycle intact for simulation and classic appearance.
MRTrackGuide mr_track_guide;
MRMapOutline mr_map_outline;
// CODE 1, 0x20120 draws every construction/removal footprint, including
// the larger and asymmetric ones. Keep its actual corners in port space.
static MRMapOutline tool_path;
static int path_count,tool_x,tool_y,station_build;
static void tool_vertex(int move,int x,int y){
    if(move){
        path_count=0;tool_path.valid=0;station_build=0;
        if(M.a[6]>M.memsize-16)return;
        // The build call passes the tool kind after its two dimensions.
        // Removal uses a single diamond, even for a three-lot platform.
        if(M.a[6]<=M.memsize-28&&m68k_r32(M.a[6]+24)==11)
            station_build=m68k_r32(M.a[6]+16)==3||m68k_r32(M.a[6]+20)==3;
        tool_x=(int32_t)m68k_r32(M.a[6]+8);
        tool_y=(int32_t)m68k_r32(M.a[6]+12);
    }
    if(path_count<4){
        tool_path.x[path_count]=x;tool_path.y[path_count++]=y;
    }else if(path_count==4){
        tool_path.valid=x==tool_path.x[0]&&y==tool_path.y[0];
        path_count++;
    }
}
static void restore_guide(uint32_t *frame,Rect map,const uint32_t colors[16],
                          int left,int top,int right,int bottom){
    if(left<map.left)left=map.left;if(top<map.top)top=map.top;
    if(right>map.right)right=map.right;if(bottom>map.bottom)bottom=map.bottom;
    if(left<0)left=0;if(top<0)top=0;
    if(right>QD_W)right=QD_W;if(bottom>QD_H)bottom=QD_H;
    for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
        size_t pos=(size_t)y*QD_MAX_W+x;
        if(map_valid[pos])frame[(size_t)y*QD_W+x]=colors[map_pixels[pos]&15];
    }
}
// QuickDraw has projected the first lot, but its rectangle still extends
// downwards in screen space. Project the length from that same end, not
// from the centre. The track lies one full lot on the platform side.
static void station_guide(Rect map){
    unsigned choice=m68k_r32(mr_editor_mode?0xfbb50:0xfc7f8);
    if(choice>=8)return;
    unsigned slot=mr_station_slot(choice);
    int axis=slot&1?5:3;
    // The guest keeps the cursor at the first lot after a successful
    // click. Do not draw the guide across the newly built station.
    unsigned col=m68k_r32(mr_editor_mode?0xff0be:0xfef8e);
    unsigned row=m68k_r32(mr_editor_mode?0xff0ba:0xfef8a);
    int centre=col<64&&row<112?mr_next_cell(row*64+col,axis):-1;
    const uint8_t *land=mr_track_map();
    if(land&&centre>=0&&mr_track_raw(land,centre)==slot+4){
        mr_map_outline.valid=0;
        return;
    }
    MRTrackEnd along=mr_track_end(axis+2*mr_map_turn);
    MRTrackEnd side=mr_station_side(mr_oriented_slot(slot));
    int x=map.left+tool_x+16,y=map.top+tool_y+8;
    for(int i=0;i<2;i++){
        int a=x+(6*i-1)*along.x,b=y+(6*i-1)*along.y;
        mr_map_outline.x[3*i]=a-side.x;
        mr_map_outline.y[3*i]=b-side.y;
        mr_map_outline.x[1+i]=a+side.x;
        mr_map_outline.y[1+i]=b+side.y;
        mr_track_guide.x[i]=a+2*side.x;
        mr_track_guide.y[i]=b+2*side.y;
    }
    mr_track_guide.count=2;
}
static void track_guide_frame(uint32_t *frame,Rect map,const uint32_t colors[16]){
    if(!mr_houses_enabled||M.memsize<0xff35a||!mr_has_floating_palette())return;
    int left=QD_W,right=0,top=QD_H,bottom=0;
    int placing=mr_train_tool_open();
    if(placing||m68k_r32((mr_editor_mode?0xff43e:0xff356))!=1){
        if(!tool_path.valid)return;
        // Train placement has its own cursor. CODE 1 clears X to -1
        // when erasing it, independently of the construction palette.
        if(placing){
            if(tool_x==-1||tool_x!=(int32_t)m68k_r32((mr_editor_mode?0xff37e:0xff296))||tool_y!=(int32_t)m68k_r32((mr_editor_mode?0xff37a:0xff292)))return;
        }else if(!m68k_r32((mr_editor_mode?0xff0ae:0xfef7e))||!m68k_r32((mr_editor_mode?0xff0aa:0xfef7a))||
           tool_x!=(int32_t)m68k_r32((mr_editor_mode?0xff0b6:0xfef86))||tool_y!=(int32_t)m68k_r32((mr_editor_mode?0xff0b2:0xfef82)))return;
        mr_map_outline=tool_path;
        for(int i=0;i<4;i++){
            int x=mr_map_outline.x[i]+=map.left,y=mr_map_outline.y[i]+=map.top;
            if(x<left)left=x;if(x>right)right=x;if(y<top)top=y;if(y>bottom)bottom=y;
        }
        restore_guide(frame,map,colors,left-1,top-1,right+2,bottom+2);
        if(!placing&&station_build)station_guide(map);
        return;
    }
    MRTrackGuide guide={0};
    for(int i=0;i<3;i++){
        if(i&&!m68k_r32((mr_editor_mode?0xff3fa:0xff312)))break;
        int x=(int32_t)m68k_r32((mr_editor_mode?0xff422:0xff33a)-i*8),y=(int32_t)m68k_r32((mr_editor_mode?0xff41e:0xff336)-i*8);
        if(i==1&&x==-1)continue;
        if((!x&&!y)||x<0||x>QD_MAX_W||y<0||y>QD_MAX_H)return;
        x+=map.left;y+=map.top;
        guide.x[guide.count]=x;guide.y[guide.count++]=y;
        if(left>x-19)left=x-19;if(right<x+19)right=x+19;
        if(top>y-11)top=y-11;if(bottom<y+11)bottom=y+11;
    }
    mr_track_guide=guide;
    restore_guide(frame,map,colors,left,top,right,bottom);
}
// Read the indexed backing directly where a map pixel exists. The
// desktop remains the source for borders and gaps in a partial repaint.
static void compose_map_region(const uint32_t *desktop,uint32_t *frame,Rect region,Rect content,
                               const uint32_t colors[16]){
    size_t bytes=(size_t)(region.right-region.left)*sizeof *frame;
    for(int y=region.top;y<region.bottom;y++){
        size_t pos=(size_t)y*QD_W;
        if(y<content.top||y>=content.bottom){
            memcpy(frame+pos+region.left,desktop+pos+region.left,bytes);
            continue;
        }
        memcpy(frame+pos+region.left,desktop+pos+region.left,(size_t)(content.left-region.left)*sizeof *frame);
        size_t backing=(size_t)y*QD_MAX_W;
        for(int x=content.left;x<content.right;x++){
            size_t i=backing+x;
            frame[pos+x]=map_valid[i]?colors[map_pixels[i]&15]:desktop[pos+x];
        }
        memcpy(frame+pos+content.right,desktop+pos+content.right,(size_t)(region.right-content.right)*sizeof *frame);
    }
}
void mr_map_frame(const uint32_t *composed,uint32_t *frame,const Rect *region){
    mr_track_guide.count=0;mr_map_outline.valid=0;
    int map=map_window_index();
    Rect bounds;
    int direct=region&&map>=0&&color_device&&mr_houses_enabled&&mr_game_content_bounds(&bounds,NULL)&&
               rect_sect(&bounds,&g_win_bounds[map],&bounds)&&rect_sect(&bounds,region,&bounds);
    if(region&&!direct){
        // Only the visible map is sampled by the renderer. Preserve the
        // desktop pixels at unpainted locations in this rectangle.
        size_t bytes=(size_t)(region->right-region->left)*sizeof *frame;
        for(int y=region->top;y<region->bottom;y++){
            size_t pos=(size_t)y*QD_W+region->left;
            memcpy(frame+pos,composed+pos,bytes);
        }
    }else if(!region)memcpy(frame,composed,(size_t)QD_W*QD_H*sizeof *frame);
    if(map<0||!color_device)return;
    Rect content=g_win_bounds[map];
    uint32_t colors[16];
    for(unsigned i=0;i<16;i++){
        uint32_t rgb=color_table+8+i*8;
        colors[i]=0xff000000u|(m68k_r8(rgb+2)<<16)|(m68k_r8(rgb+4)<<8)|m68k_r8(rgb+6);
    }
    if(mr_houses_enabled)mr_houses_palette(colors);
    if(direct)compose_map_region(composed,frame,*region,bounds,colors);
    track_guide_frame(frame,content,colors);
    if(direct)return;
    if(mr_houses_enabled){
        // A partial desktop repaint can leave stale colours behind after
        // scrolling. Compare the artwork with the same indexed backing
        // that supplied its addresses, including rows outside windows.
        // Modern tool outlines and panels are composited separately.
        if(mr_game_content_bounds(&bounds,NULL)&&(!region||rect_sect(&bounds,region,&bounds)))
            restore_guide(frame,content,colors,bounds.left,bounds.top,bounds.right,bounds.bottom);
        return;
    }
    for(int i=0;i<g_nwins;i++){
        if(i==map||!g_wins[i]||!m68k_r8(g_wins[i]+110))continue;
        Rect b=g_win_bounds[i],r;
        if(has_titlebar(i))b.top-=18;
        // The modal double rule extends beyond the QuickDraw content
        // rectangle. It moves with the host panel, not the zoomed map.
        if(g_wins[i]==g_front_dlg){
            b.left-=4;b.right+=4;b.top-=4;b.bottom+=4;
        }
        if(!rect_sect(&b,&content,&r))continue;
        if(r.left<0)r.left=0;if(r.top<0)r.top=0;
        if(r.right>QD_W)r.right=QD_W;if(r.bottom>QD_H)r.bottom=QD_H;
        for(int y=r.top;y<r.bottom;y++)for(int x=r.left;x<r.right;x++){
            size_t pos=(size_t)y*QD_MAX_W+x;
            if(map_valid[pos])frame[(size_t)y*QD_W+x]=colors[map_pixels[pos]&15];
        }
    }
}
void mr_interpolate_train_frame(uint32_t *frame,double sample,const Rect *region){
    if(!color_device||(!mr_train_motion_enabled&&!mr_houses_enabled))return;
    Rect area;if(!mr_game_map_bounds(&area))return;
    Rect content,status;
    if(mr_game_content_bounds(&content,&status)){area.right=content.right;area.bottom=content.bottom;}
    Rect screen={0,0,QD_H,QD_W};
    if(!rect_sect(&area,region?region:&screen,&area))return;
    uint32_t palette[16];
    for(unsigned i=0;i<16;i++){
        uint32_t rgb=color_table+8+i*8;
        palette[i]=0xff000000u|(m68k_r8(rgb+2)<<16)|(m68k_r8(rgb+4)<<8)|m68k_r8(rgb+6);
    }
    mr_train_motion_apply(frame,palette,area,sample);
}
typedef struct { uint32_t owner; int baseline,foreground,length; char text[256]; } ToolbarText;
static ToolbarText toolbar_text[32];
static void remember_toolbar_text(uint32_t owner,int baseline,const uint8_t *text,int length){
    if(length<1||length>255)return;
    ToolbarText *label=NULL;
    for(unsigned i=0;i<32;i++){
        if(toolbar_text[i].owner==owner&&toolbar_text[i].baseline==baseline){label=&toolbar_text[i];break;}
        if(!label&&!toolbar_text[i].owner)label=&toolbar_text[i];
    }
    if(!label)return;
    label->owner=owner;label->baseline=baseline;label->length=length;
    label->foreground=(int)m68k_r32(owner+80)&15;
    memcpy(label->text,text,length);label->text[length]=0;
}
int mr_toolbar_labels(MRToolbarLabel *labels,int capacity){
    int n=0;
    for(int i=0;i<g_nwins;i++){
        if(!primary_toolbar(i))continue;
        Rect b=g_win_bounds[i];
        for(unsigned j=0;j<32&&n<capacity;j++){
            ToolbarText *text=&toolbar_text[j];
            if(text->owner!=g_wins[i]||text->length<=0)continue;
            uint32_t entry=color_table+8+(unsigned)text->foreground*8;
            uint32_t argb=0xff000000u|(m68k_r8(entry+2)<<16)|(m68k_r8(entry+4)<<8)|m68k_r8(entry+6);
            MRToolbarLabel *out=&labels[n++];
            *out=(MRToolbarLabel){.box={b.top+text->baseline-6,b.left+5,b.top+text->baseline+3,b.right-5},
                                  .length=text->length,.argb=argb};
            memcpy(out->text,text->text,text->length+1);
        }
        break;
    }
    return n;
}
/* Information-window text is recorded in its original window's coordinates.
 * It remains available for vector-quality presentation over the original
 * window pixels, independent of the map zoom. */
enum { INFO_TEXT_CAP=4096 };
typedef struct {
    uint32_t owner;MRInfoLabel label;
    unsigned foreground_index,background_index,indexed;
} InfoText;
static uint32_t centered_text_entry,right_text_entry;
void mr_set_text_alignment_entries(uint32_t centered,uint32_t right){centered_text_entry=centered;right_text_entry=right;}
static InfoText info_text[INFO_TEXT_CAP];
static unsigned info_text_count;
static int current_game_hour=-1,night_clock,game_minute,game_year,game_month,game_day;
int mr_night_clock(void){
    // In this release the hour display is refreshed on the hour only.
    // The scenario clock advances 162 simulation steps per game hour.
    if(indexed_map_source&&M.memsize>0xfab39){
        int hour=m68k_r16(mr_editor_mode?0xfa0aa:0xfab38),step=m68k_r16(mr_editor_mode?0xfa0a8:0xfab36);
        if(hour<24&&step<162)return ((hour+12)%24)*60+step*60/162;
    }
    return night_clock;
}
int mr_game_hour(void){return current_game_hour;}
int mr_game_clock(char date[16],char time[8],int show_year){
    if(current_game_hour<0)return 0;
    int lang=plat_get_language();
    if(show_year)format_date(date,game_year,game_month,game_day);
    else if(lang==MR_EN||lang==MR_JA||lang==MR_ZH)
        snprintf(date,16,"%02d/%02d",game_month,game_day);
    else snprintf(date,16,"%02d.%02d.",game_day,game_month);
    snprintf(time,8,"%02d:%02d",current_game_hour,game_minute);
    return 1;
}
static void forget_info_window(uint32_t w){
    if(w==speed_dialog_owner){speed_dialog_owner=speed_control_record=0;}
    for(unsigned i=0;i<info_text_count;i++)if(info_text[i].owner==w)info_text[i].owner=0;
}
static int info_text_owner(uint32_t base,int screen,Rect box){
    if(!screen&&base!=color_pixels)return -1;
    int x=box.left+1,y=(box.top+box.bottom)/2;
    for(int i=g_nwins-1;i>=0;i--){
        uint32_t w=g_wins[i];
        if(!w||!m68k_r8(w+110)||!pt_in_rect(x,y,&g_win_bounds[i]))continue;
        if(primary_toolbar(i))return -1;
        if(g_win_proc[i]==8){
            Rect content,status;
            if(!mr_game_content_bounds(&content,&status)||!pt_in_rect(x,y,&status))return -1;
        }
        if(!screen&&g_cur_port!=w)return -1;
        return i;
    }
    return -1;
}
static uint32_t display_index_color(unsigned index){
    if(!color_device)return index?0xff000000u:0xffffffffu;
    uint32_t p=color_table+8+(index&15)*8;
    return 0xff000000u|(m68k_r8(p+2)<<16)|(m68k_r8(p+4)<<8)|m68k_r8(p+6);
}
void mr_update_info_text(uint32_t base,int screen,Rect box,unsigned invert_mask){
    int i=info_text_owner(base,screen,box);
    if(i<0){
        if(!screen&&base==color_pixels){
            for(int j=0;j<g_nwins;j++)if(g_wins[j]==g_cur_port&&g_win_proc[j]!=8&&!primary_toolbar(j)){i=j;break;}
        }
        if(i<0)return;
    }
    Rect b=g_win_bounds[i];rect_offset(&box,-b.left,-b.top);
    for(unsigned j=0;j<info_text_count;j++){
        Rect overlap;
        if(info_text[j].owner==g_wins[i]&&rect_sect(&box,&info_text[j].label.box,&overlap)){
            // A selected LDEF row is inverted after drawing. Its retained
            // text must change palette indices along with the pixels.
            InfoText *record=&info_text[j];
            if(invert_mask&&invert_mask<=15&&record->indexed&&g_wins[i]==g_front_dlg&&
               !memcmp(&overlap,&record->label.box,sizeof overlap)){
                record->foreground_index^=invert_mask;
                record->background_index^=invert_mask;
                continue;
            }
            if(getenv("MR_INFO_INVALIDATE_TRACE"))fprintf(stderr,"[info-invalidate] caller=%06x prev=%06x rect=%d,%d,%d,%d text=%.*s label=%d,%d,%d,%d\n",
                  g_last_call,g_prev_call,box.left,box.top,box.right,box.bottom,
                  info_text[j].label.length,info_text[j].label.text,
                  info_text[j].label.box.left,info_text[j].label.box.top,info_text[j].label.box.right,info_text[j].label.box.bottom);
            if(info_text[j].label.paragraph&&getenv("MR_INFO_CAPTURE_TRACE"))fprintf(stderr,"[paragraph-invalidate] %d,%d,%d,%d caller=%06x\n",box.left,box.top,box.right,box.bottom,g_last_call);
            info_text[j].owner=0;
        }
    }
}
static int capture_info_text(uint32_t base,int screen,Rect box,const uint8_t *text,int length,unsigned foreground,int paragraph,MRTextAlignment alignment){
    if(length<1||length>255||box.right<=box.left||box.bottom<=box.top)return 0;
    int i=info_text_owner(base,screen,box);if(i<0)return 0;
    Rect b=g_win_bounds[i],visible=b;
    if(g_win_proc[i]==8){Rect content;if(!mr_game_content_bounds(&content,&visible))return 0;}
    Rect clipped;if(!rect_sect(&box,&visible,&clipped))return 0;
    box=clipped;
    int sx=box.left,sy=box.bottom-1;
    if(sx<0)sx=0;if(sy<0)sy=0;
    if(sx>=QD_W)sx=QD_W-1;if(sy>=QD_H)sy=QD_H-1;
    unsigned background_index=color_device?mr_color_screen_index(sx,sy):qd_screen_get(sx,sy);
    uint32_t background=display_index_color(background_index);
    Rect layout=box;
    if(!paragraph&&right_text_entry&&g_last_call==right_text_entry)alignment=MR_TEXT_RIGHT;
    /* The original DrawTextCentered routine supplies its complete text
     * rectangle. Keep the original label footprint for erasing its glyphs
     * and input tracking, and use the actual control width for TrueType. */
    if(!paragraph&&centered_text_entry&&g_last_call==centered_text_entry){
        uint32_t address=m68k_r32(M.a[6]+12);
        if(address&&address<=M.memsize-8){
            Rect hint=rd_rect(address);int oh,ov;port_global_origin(&oh,&ov);rect_offset(&hint,oh,ov);
            int width=hint.right-hint.left,height=hint.bottom-hint.top;
            int center=box.left+box.right;
            if(width>=8&&height>=8&&width<=b.right-b.left+8&&
               abs(hint.left+hint.right-center)<=4&&
               hint.top<=box.top+2&&hint.bottom>=box.bottom-2){
                int left=hint.left+3,right=hint.right-3;
                if(left<visible.left)left=visible.left;if(right>visible.right)right=visible.right;
                if(right>left){
                    layout.left=left;layout.right=right;alignment=MR_TEXT_CENTER;
                    /* Startup choices have tall original buttons. Use a
                     * slightly larger common line height for legibility. */
                    if(!mr_game_window_visible()&&height>=14){
                        int line_height=height>=16?12:10;
                        int top=(hint.top+hint.bottom-line_height)/2;
                        if(top>=visible.top&&top+line_height<=visible.bottom){
                            layout.top=top;layout.bottom=top+line_height;
                        }
                    }
                }
            }
        }
    }
    if(getenv("MR_INFO_CAPTURE_TRACE")&&g_win_proc[i]!=8)fprintf(stderr,"[capture] caller=%06x prev=%06x box=%d,%d,%d,%d text=%.*s\n",g_last_call,g_prev_call,box.left-b.left,box.top-b.top,box.right-b.left,box.bottom-b.top,length,text);
    /* The help window draws its manual reference as a separate label at
     * the bottom of the TextEdit rectangle. Reserve that line for the
     * footer so the paragraph and the reference can both be retained. */
    if(!paragraph&&length>=9&&(!memcmp(text,"(See page",9)||
        (mr_editor_mode&&(!memcmp(text,"(See AT ",8)||!memcmp(text,"(See CS ",8)||!memcmp(text,"(See  AT ",9))))){
        int footer_top=box.top-b.top;
        for(unsigned j=0;j<info_text_count;j++){
            InfoText *record=&info_text[j];Rect overlap,local=box;
            if(record->owner!=g_wins[i]||!record->label.paragraph)continue;
            rect_offset(&local,-b.left,-b.top);
            if(rect_sect(&local,&record->label.box,&overlap)&&footer_top>record->label.box.top+12){
                record->label.box.bottom=footer_top-1;
                record->label.layout.bottom=footer_top-1;
            }
        }
    }
    mr_update_info_text(base,screen,box,0);
    rect_offset(&layout,-b.left,-b.top);
    rect_offset(&box,-b.left,-b.top);
    unsigned slot=info_text_count;
    for(unsigned j=0;j<info_text_count;j++)if(!info_text[j].owner){slot=j;break;}
    if(slot==info_text_count){
        if(info_text_count>=INFO_TEXT_CAP)return 0;
        info_text_count++;
    }
    InfoText *record=&info_text[slot];
    record->owner=g_wins[i];record->foreground_index=foreground;record->background_index=background_index;record->indexed=color_device!=0;
    record->label=(MRInfoLabel){.box=box,.layout=layout,.alignment=alignment,.paragraph=paragraph,.length=length,.argb=display_index_color(foreground),.background=background};
    memcpy(record->label.text,text,length);record->label.text[length]=0;
    if(g_win_proc[i]==8){
        int year,month,day,hour,minute;
        if(sscanf(record->label.text,"%d %d %d %d:%d",&year,&month,&day,&hour,&minute)==5&&
           month>=1&&month<=12&&day>=1&&day<=31&&hour>=0&&hour<24&&minute>=0&&minute<60){
            game_year=year;game_month=month;game_day=day;game_minute=minute;
            current_game_hour=hour;night_clock=((hour+12)%24)*60+minute;
        }
    }
    if(length==10&&!memcmp(text,"Game Speed",10)){
        speed_dialog_owner=g_wins[i];
        for(uint32_t h=m68k_r32(speed_dialog_owner+140);h;){
            uint32_t c=m68k_r32(h);if(!c)break;
            if(is_scrollbar(c)){speed_control_record=c;sync_speed_control(c);break;}
            h=m68k_r32(c);
        }
    }
    if(getenv("MR_SPEED_TRACE")){
        if(g_win_proc[i]==8)fprintf(stderr,"[game-time] tick=%u %.*s\n",plat_ticks(),length,text);
        else if(length==10&&!memcmp(text,"Game Speed",10))fprintf(stderr,"[speed-dialog] owner=%06x box=%d,%d,%d,%d\n",g_wins[i],b.left,b.top,b.right,b.bottom);
    }
    return 1;
}
int mr_capture_info_text(uint32_t base,int screen,Rect box,const uint8_t *text,int length,unsigned foreground){
    return capture_info_text(base,screen,box,text,length,foreground,0,MR_TEXT_LEFT);
}
int mr_capture_info_paragraph(uint32_t base,int screen,Rect box,const uint8_t *text,int length,unsigned foreground,MRTextAlignment alignment){
    return capture_info_text(base,screen,box,text,length,foreground,1,alignment);
}
int mr_info_labels(uint32_t owner,MRInfoLabel *labels,int capacity){
    int index=-1,n=0;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner){index=i;break;}
    if(index<0)return 0;
    for(unsigned i=0;i<info_text_count&&n<capacity;i++)if(info_text[i].owner==owner){
        InfoText *record=&info_text[i];
        labels[n]=record->label;
        if(record->indexed&&color_device){
            labels[n].argb=display_index_color(record->foreground_index);
            labels[n].background=display_index_color(record->background_index);
        }
        rect_offset(&labels[n].box,g_win_bounds[index].left,g_win_bounds[index].top);
        rect_offset(&labels[n].layout,g_win_bounds[index].left,g_win_bounds[index].top);
        n++;
    }
    return n;
}
int mr_dismiss_point(int *x,int *y){
    if(menu_active!=-1)return 0;
    uint32_t owner=g_front_dlg;
    int index=-1;
    if(owner){for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner){index=i;break;}}
    else for(int i=g_nwins-1;i>=0;i--){
        if(!g_wins[i]||!m68k_r8(g_wins[i]+110)||g_win_proc[i]==8||primary_toolbar(i))continue;
        if(floating_palette(i)&&floating_suppressed)continue;
        index=i;owner=g_wins[i];break;
    }
    if(index<0)return 0;
    return mr_dismiss_window_point(owner,x,y);
}
int mr_dismiss_window_point(uint32_t owner,int *x,int *y){
    int index=-1;
    for(int i=0;i<g_nwins;i++)if(g_wins[i]==owner&&m68k_r8(owner+110)){index=i;break;}
    if(index<0)return 0;
    Rect bounds=g_win_bounds[index];
    int item=dlg_cancel_item(owner);
    if(item){
        Rect b;int type;uint32_t handle;
        if(dlg_get_item(owner,item,&type,&handle,&b)){
            *x=bounds.left+(b.left+b.right)/2;*y=bounds.top+(b.top+b.bottom)/2;return 1;
        }
    }
    const char *names[]={"Cancel","Exit","Close","No","OK"};
    for(unsigned k=0;k<sizeof names/sizeof names[0];k++)for(unsigned j=0;j<info_text_count;j++){
        InfoText *record=&info_text[j];MRInfoLabel *label=&record->label;
        if(record->owner!=owner||label->length!=(int)strlen(names[k])||
           strncasecmp(label->text,names[k],label->length))continue;
        *x=bounds.left+(label->box.left+label->box.right)/2;
        *y=bounds.top+(label->box.top+label->box.bottom)/2;
        return 1;
    }
    if(has_titlebar(index)&&m68k_r8(owner+112)){
        *x=bounds.left+8;*y=bounds.top-8;return 1;
    }
    return 0;
}
/* Export the original menu layout and current selection to both the
 * compatibility framebuffer and the native-resolution presenter. */
int mr_menu_entries(int popup,MRMenuEntry *entries,int capacity){
    if(!menu_visible||!menu_count||capacity<=0)return 0;
    int n=0;
    if(!popup){
        for(int i=0;i<menu_count&&n<capacity;i++){
            uint32_t p=menu_data(i);
            if(menu_hidden(p))continue;
            MRMenuEntry *entry=&entries[n++];
            *entry=(MRMenuEntry){.box={0,menu_left(i),19,menu_left(i+1)},
                                 .selected=i==menu_active,.enabled=menu_enabled(p,0)};
            entry->length=localized_label(entry->text,p+15,m68k_r8(p+14));
            // Some editor menu resources use a literal star for the Apple title.
            if(m68k_r16(p)==128&&entry->length==1&&entry->text[0]=='*')entry->text[0]=(char)0xf0;
        }
        return n;
    }
    uint32_t p=menu_data(menu_active);
    if(!p)return 0;
    int left=menu_left(menu_active),width=menu_width(p);
    for(int i=1;i<=255&&n<capacity;i++){
        uint32_t o=menu_item(p,i);if(!o)break;
        int y=20+(i-1)*19,len=m68k_r8(o),enabled=menu_enabled(p,i);
        MRMenuEntry *entry=&entries[n++];
        *entry=(MRMenuEntry){.box={y,left,y+19,left+width},.enabled=enabled,
                 .selected=enabled&&menu_hover==i,.separator=len==1&&m68k_r8(o+1)=='-',
                 .checked=m68k_r8(o+3+len)!=0};
        entry->length=localized_label(entry->text,o+1,len);
    }
    return n;
}
MRMenuPalette mr_menu_palette(void){
    if(plat_system_dark_mode())return (MRMenuPalette){
        .bar=0xff29292cu,.panel=0xff303033u,.text=0xfff5f5f7u,.disabled=0xff909095u,
        .selected=0xff3d6caa,.selected_text=0xffffffffu,.border=0xff56565cu,.separator=0xff5d5d63u,.dark=1};
    return (MRMenuPalette){
        .bar=0xffedededu,.panel=0xfff3f3f3u,.text=0xff202020u,.disabled=0xff888888u,
        .selected=0xff315f9au,.selected_text=0xffffffffu,.border=0xff606060u,.separator=0xffa0a0a0u};
}
void mr_compose_desktop(uint32_t *frame,int game_view) {
    if(!frame)return;
    sync_window_order();
    int map=map_window_index();
    // In the live game only the original window rectangles are sampled.
    // The host draws the exposed desktop and menus in separate layers.
    if(game_view&&map>=0){
        overlay_scrollbars(frame);
        overlay_titlebars(frame);
        return;
    }
    uint32_t backdrop=map>=0?0xff33383du:0xff000000u;
    /* Preserve all original drawing inside windows. Neutralize the desktop
     * only where the white backing screen is exposed. Skip the entire map
     * span, including white pixels, since it is always inside a window. */
    Rect bounds=map>=0?g_win_bounds[map]:(Rect){0};
    for(int y=0;y<QD_H;y++)for(int x=0;x<QD_W;x++){
        if (x==bounds.left && y>=bounds.top && y<bounds.bottom && bounds.right>x) {
            x=bounds.right-1;
            continue;
        }
        if(frame[y*QD_W+x]!=0xffffffffu)continue;
        int inside=0;
        for(int i=0;i<g_nwins;i++)if(g_wins[i]&&m68k_r8(g_wins[i]+110)&&
            x>=g_win_bounds[i].left&&x<g_win_bounds[i].right&&
            y>=g_win_bounds[i].top&&y<g_win_bounds[i].bottom){inside=1;break;}
        if(!inside)frame[y*QD_W+x]=backdrop;
    }
    overlay_scrollbars(frame);overlay_titlebars(frame);
}
/* Keep a guest-resolution menu only for diagnostic captures and the
 * non-game desktop. The live game renders it above the scaled map. */
void mr_compose_menu(uint32_t *frame){
    if(!frame||!menu_visible||!menu_count)return;
    MRMenuPalette colors=mr_menu_palette();
    overlay_rect(frame,0,0,QD_W,20,colors.bar);
    overlay_rect(frame,0,19,QD_W,1,colors.border);
    MRMenuEntry entries[255];
    for(int popup=0;popup<=1;popup++){
        int n=mr_menu_entries(popup,entries,255);
        for(int i=0;i<n;i++){
            MRMenuEntry *e=&entries[i];Rect b=e->box;
            int w=b.right-b.left,h=b.bottom-b.top;
            uint32_t ink=e->selected?colors.selected_text:e->enabled?colors.text:colors.disabled;
            if(popup||e->selected)overlay_rect(frame,b.left,b.top,w,h,e->selected?colors.selected:colors.panel);
            if(popup){
                overlay_rect(frame,b.left,b.top,1,h,colors.border);
                overlay_rect(frame,b.right-1,b.top,1,h,colors.border);
            }
            if(e->separator){overlay_rect(frame,b.left+5,b.top+9,w-10,1,colors.separator);continue;}
            plat_ttf_text(frame,QD_W,QD_H,b.left+(popup?16:7),b.top+4,e->text,e->length,ink);
            if(e->checked)overlay_rect(frame,b.left+5,b.top+6,5,5,ink);
        }
    }
}
int mr_menu_bar_width(void){
    if(!menu_visible||!menu_count)return 0;
    return menu_left(menu_count);
}
int mr_menu_popup_bounds(Rect *box){
    uint32_t p=menu_data(menu_active);
    if(!p)return 0;
    int rows=0;while(rows<255&&menu_item(p,rows+1))rows++;
    int left=menu_left(menu_active);
    *box=(Rect){20,left,20+rows*19,left+menu_width(p)};
    return rows>0;
}
static uint32_t track_menu(int h,int v) {
    if(h==MR_GEAR_MENU_X&&v==10){
        for(int i=0;i<menu_count;i++){
            uint32_t p=menu_data(i);
            if(menu_hidden(p)&&menu_enabled(p,0)&&menu_item(p,2)&&menu_enabled(p,2))
                return (131u<<16)|2u;
        }
        return 0;
    }
    menu_active=menu_at(h);menu_hover=-1;
    if(menu_active<0||!menu_enabled(menu_data(menu_active),0)){menu_active=-1;return 0;}
    int first_release=0;
    unsigned polls=0;static const char *test;static int init;if(!init){test=getenv("MR_MENU_PICK");init=1;}
    uint32_t result=0;
    for(;;){
        plat_pump();
        if(test&&*test&&++polls==45){int x,y;if(sscanf(test,"%d,%d",&x,&y)==2){plat_inject_click(x,y);test=strchr(test,';');if(test)test++;}}
        int mh,mv;plat_get_mouse(&mh,&mv);
        if(mv<20){int i=menu_at(mh);if(i>=0&&menu_enabled(menu_data(i),0))menu_active=i;}
        uint32_t p=menu_data(menu_active);
        int left=menu_left(menu_active);
        menu_hover=mv>=20&&mh>=left&&mh<left+menu_width(p)?(mv-20)/19+1:-1;
        if(!menu_item(p,menu_hover)||!menu_enabled(p,menu_hover))menu_hover=-1;
        plat_present();
        int what,msg,x,y;
        if(plat_next_event(&what,&msg,&x,&y)){
            if(what==3&&msg==27)break;
            if(what==2|| (first_release&&what==1)){
                int row=y>=20&&x>=left&&x<left+menu_width(p)?(y-20)/19+1:-1;
                uint32_t o=menu_item(p,row);
                if(o&&menu_enabled(p,row)&&!(m68k_r8(o)==1&&m68k_r8(o+1)=='-')){
                    result=(m68k_r16(p)<<16)|(unsigned)row;break;
                }
                if(what==2&&!first_release&&y<20){first_release=1;continue;}
                if(what==1||first_release)break;
                first_release=1;
            }
        }
        if(plat_quit_requested())exit(0);
        poll_system_tasks();
        struct timespec delay={0,10000000};nanosleep(&delay,0);
    }
    menu_active=menu_hover=-1;plat_present();
    return result;
}
static uint32_t key_menu(int key) {
    for(int i=0;i<menu_count;i++){
        uint32_t p=menu_data(i);if(!menu_enabled(p,0))continue;
        for(int j=1;j<=255;j++){
            uint32_t o=menu_item(p,j);if(!o)break;
            int k=m68k_r8(o+2+m68k_r8(o));
            if(k&&menu_enabled(p,j)&&((k|32)==(key|32)))return (m68k_r16(p)<<16)|j;
        }
    }
    return 0;
}

static void draw_port_text(const uint8_t *text,int length){
    for(int i=0;i<g_nwins;i++){
        if(g_wins[i]==g_cur_port&&primary_toolbar(i)){
            int h,v;qd_get_pen(&h,&v);
            remember_toolbar_text(g_cur_port,v,text,length);
            Rect bounds=rd_rect(g_cur_port+16);qd_draw_toolbar_text(text,length,bounds.right-bounds.left);
            return;
        }
    }
    qd_draw_text(text,length);
}
void m68k_trap(uint16_t raw){
    poll_system_tasks();
    uint16_t w = norm(raw);
    /* MRTRAPS=1: what the title actually spends its traps on. A full log is
     * useless for a steady-state loop -- the shape is in the counts. */
    if(getenv("MRTRAPS")){ static int reg; if(!reg){ reg = 1; atexit(trap_hist); }
                           g_trapn[w & 0xFFF]++; }
    if(getenv("MRPROBE") && w==0xA9C8){
        uint32_t a5=M.a[5];
        fprintf(stderr,"  PROBE WTLK globals: %08x %08x %08x %08x  (a5=%08x)\n",
            m68k_r32(a5-0x2bb4), m68k_r32(a5-0x2ba8), m68k_r32(a5-0x2bac), m68k_r32(a5-0x2bb0), a5); }
    if(getenv("MRTRACE")){ static long n=0;
        fprintf(stderr,"[%5ld] $%04X  from %06x  depth %d\n", n++, w, g_last_call, g_shadow_sp);
        /* MRSTACK: the whole shadow stack per trap. The last trap before a hang
         * names every frame the loop could be in; a single caller address does
         * not, because the loop is usually in an outer frame. */
        if(getenv("MRSTACK")){ int d=g_shadow_sp<512?g_shadow_sp:512;
            for(int i=0;i<d;i++) fprintf(stderr,"        [%d] %06x\n", i, g_shadow[i]); } }
    { const char *mp=getenv("MRPRESENT"); if(mp){ int iv=atoi(mp); if(iv<=0)iv=300;
        static long p=0; if(++p%iv==0) plat_present(); } }
    switch(w){
    /* ---- init (mostly no-ops for us) ---- */
    /* InitGraf(globalsPtr). The argument points at the LAST field of QDGlobals
     * (thePort), so every other field sits at a fixed negative offset from it.
     * Discarding the pointer, as this used to, leaves screenBits, the five
     * standard patterns, the arrow cursor and randSeed as whatever happened to
     * be in memory -- and a title that reads qd.screenBits.baseAddr to learn
     * where the screen is then believes the screen is somewhere else. */
    case 0xA86A: /*HiWord*/ ret16((uint16_t)(pop32() >> 16)); break;
    case 0xA86B: /*LoWord*/ ret16((uint16_t)pop32()); break;
    case 0xA86E: { /*InitGraf*/
        uint32_t gp = pop32();
        if(getenv("MRTRACE")) fprintf(stderr,
            "  InitGraf globals=%06x (a5%+d), screenBits at a5%+d\n",
            gp, (int)(gp-M.a[5]), (int)(gp-122-M.a[5]));
        if(gp >= 128){
            g_qd_globals=gp;
            m68k_w32(gp, 0);                      /* thePort: none yet */
            bitmap_screen(gp - 122);              /* screenBits */
            /* white, black, gray, ltGray, dkGray -- 8 bytes each, walking down */
            static const uint8_t pats[5][8] = {
                {0,0,0,0,0,0,0,0},
                {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF},
                {0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55},
                {0x88,0x22,0x88,0x22,0x88,0x22,0x88,0x22},
                {0x77,0xDD,0x77,0xDD,0x77,0xDD,0x77,0xDD},
            };
            for(int i=0;i<5;i++) for(int k=0;k<8;k++)
                m68k_w8(gp - 8u*(uint32_t)(i+1) + (uint32_t)k, pats[i][k]);
            m68k_w32(gp - 126, 1);                /* randSeed */
        } } break;
    case 0xA912: { /*InitWindows*/
        uint32_t region = rgn_alloc(), port = heap_alloc(108);
        Rect desktop = {20, 0, QD_H, QD_W}, screen = {0, 0, QD_H, QD_W};
        rgn_put(region, &desktop);
        m68k_w32(0x9EE, region);
        bitmap_screen(port+2);
        wr_rect(port+16, &screen);
        port_regions(port, &screen);
        m68k_w32(0x9DE, port);
    } break;
    case 0xA8FE: /*InitFonts*/ case 0xA930: /*InitMenus*/
    case 0xA9CC: /*TEInit*/    case 0xA063: /*MaxApplZone*/ case 0xA850: /*InitCursor*/
    case 0xA036: /*MoreMasters*/ break;
    case 0xA97B: /*InitDialogs*/ (void)pop32(); break;   /* arg: resumeProc */

    /* ---- TextEdit (textedit.c) ----
     * Pascal order: the last argument pushed is the first popped, and the
     * result slot the caller reserved sits at SP once they all are. */
    case 0xA9D2: { /*TENew(destRect,viewRect): TEHandle*/
        uint32_t view=pop32(), dest=pop32(); ret32(te_new(dest,view)); } break;
    case 0xA9CD: /*TEDispose*/ te_dispose(pop32()); break;
    case 0xA9CF: { /*TESetText(text,length,hTE)*/
        uint32_t h=pop32(); uint32_t n=pop32(); uint32_t t=pop32();
        te_set_text(h,t,(int)n); } break;
    case 0xA9CB: { /*TEGetText(hTE): CharsHandle*/
        uint32_t h=pop32(); ret32(te_get_text(h)); } break;
    case 0xA9D0: /*TECalText*/ te_calc(pop32()); break;
    case 0xA9D3: { /*TEUpdate(rUpdate,hTE)*/
        uint32_t h=pop32(); (void)pop32(); te_update(h); } break;
    case 0xA9D8: /*TEActivate*/   te_activate(pop32(),1); break;
    case 0xA9D9: /*TEDeactivate*/ te_activate(pop32(),0); break;
    case 0xA9DA: /*TEIdle*/       te_idle(pop32()); break;
    case 0xA9D1: { /*TESetSelect(selStart,selEnd,hTE)*/
        uint32_t h=pop32(); uint32_t b=pop32(); uint32_t a=pop32();
        te_set_select(h,(int)a,(int)b); } break;
    case 0xA9D4: { /*TEClick(pt,extend,hTE)*/
        uint32_t h=pop32(); int ext=pop16()!=0; uint32_t pt=pop32();
        int ph,pv; pt_unpack(pt,&ph,&pv); te_click(h,ph,pv,ext); } break;
    case 0xA9DC: { /*TEKey(key,hTE)*/
        uint32_t h=pop32(); int c=pop16()&0xFF; te_key(h,c); } break;
    case 0xA9DE: { /*TEInsert(text,length,hTE)*/
        uint32_t h=pop32(); uint32_t n=pop32(); uint32_t t=pop32();
        te_insert(h,t,(int)n); } break;
    case 0xA9D7: /*TEDelete*/ te_delete(pop32()); break;
    case 0xA9D6: /*TECut*/    te_cut(pop32());    break;
    case 0xA9D5: /*TECopy*/   te_copy(pop32());   break;
    case 0xA9DB: /*TEPaste*/  te_paste(pop32());  break;
    case 0xA9CE: { /*TETextBox(text,length,box,just)*/
        int just=(int16_t)pop16(); uint32_t bx=pop32(); uint32_t n=pop32(); uint32_t t=pop32();
        Rect b=rd_rect(bx); te_text_box(t,(int)n,&b,just); } break;
    /* Scrolling is not modelled: destRect is where the text is drawn and the
     * view clips it, so a scroll that moved destRect would need the caret and
     * click mapping to follow. Accept and reflow instead of drifting.
     * ponytail: no scroll offset; add one when a title scrolls a real field. */
    case 0xA9DD: /*TEScroll*/ case 0xA812: { /*TEPinScroll(dh,dv,hTE)*/
        uint32_t h=pop32(); (void)pop16(); (void)pop16(); te_calc(h); } break;
    case 0xA813: { /*TEAutoView(auto,hTE)*/ (void)pop32(); (void)pop16(); } break;
    case 0xA811: /*TESelView*/ (void)pop32(); break;
    case 0xA032: /*FlushEvents*/ M.d[0]=(uint32_t)plat_flush_events((uint16_t)M.d[0],(uint16_t)(M.d[0]>>16)); break;
    case 0xA9F4: /*ExitToShell*/ fprintf(stderr,"[ExitToShell]\n"); plat_present(); exit(0);

    /* ---- QuickDraw: pen & text state ---- */
    case 0xA873: /*SetPort*/ { uint32_t p=pop32(); g_cur_port=p;
        if(getenv("MRGFX")) fprintf(stderr,"[gfx] SetPort %06x base=%06x\n",
            (unsigned)p, (unsigned)(p?m68k_r32(p+2):0));
        if(p){ restore_color_port(p); qd_pen_visibility((int16_t)m68k_r16(p+66)>=0);
            /* The clip belongs to the port, not to QuickDraw as a whole. It was
             * global here, so a clip narrowed for one offscreen port stayed in
             * force for every port after it -- HyperCard measures its font in a
             * port clipped to the top 64 rows, and everything drawn afterwards
             * below that line was silently discarded. */
            Rect c = rgn_get(m68k_r32(p + 28));
            if(rect_empty(&c)) c = rd_rect(p + 16);
            qd_set_clip(&c); } } break;
    case 0xA874: /*GetPort*/ { uint32_t pp=pop32(); if(pp) m68k_w32(pp,g_cur_port); } break;
    case 0xA896: /*HidePen*/ case 0xA897: /*ShowPen*/ {
        int16_t n=g_cur_port?(int16_t)m68k_r16(g_cur_port+66):0;
        if(w==0xA896&&n>-32768)n--;else if(w==0xA897&&n<32767)n++;
        if(g_cur_port)m68k_w16(g_cur_port+66,(uint16_t)n);
        qd_pen_visibility(n>=0);
    } break;
    case 0xA898: { /*GetPenState*/
        uint32_t p=pop32();int h,v,ww,hh,mode,black;
        qd_get_pen(&h,&v);qd_get_pen_attributes(&ww,&hh,&mode,&black);
        m68k_w16(p,v);m68k_w16(p+2,h);m68k_w16(p+4,hh);m68k_w16(p+6,ww);
        m68k_w16(p+8,mode);
        for(unsigned i=0;i<8;i++)m68k_w8(p+10+i,black?255:0);
    } break;
    case 0xA899: { /*SetPenState*/
        uint32_t p=pop32();
        qd_pen_to((int16_t)m68k_r16(p+2),(int16_t)m68k_r16(p));
        qd_pen_size((int16_t)m68k_r16(p+6),(int16_t)m68k_r16(p+4));
        qd_pen_mode(m68k_r16(p+8));qd_pen_pat_black(m68k_r8(p+10)!=0);
    } break;
    case 0xA89E: /*PenNormal*/ qd_pen_size(1,1); qd_pen_mode(0); qd_pen_pat_black(1); break;
    case 0xA89B: /*PenSize*/ { int16_t h=pop16(),ww=pop16(); qd_pen_size(ww,h); } break;
    case 0xA89C: /*PenMode*/ qd_pen_mode(pop16()); break;
    case 0xA89D: /*PenPat*/ (void)pop32(); qd_pen_pat_black(1); break;
    case 0xA887: /*TextFont*/ case 0xA888: /*TextFace*/ case 0xA88A: /*TextSize*/
        (void)pop16(); break;
    /* TextMode decides whether a glyph paints its background. Discarding it
     * leaves every draw an OR of black pixels, so redrawing text in place
     * never erases what was there -- the Home stack's clock field, rewritten
     * from `the time` on every idle, turns into overprinted mush. */
    case 0xA889: /*TextMode*/ qd_text_mode((int16_t)pop16()); break;

    /* ---- QuickDraw: rect utilities ---- */
    case 0xA8A7: /*SetRect*/ { int16_t b=pop16(),r=pop16(),t=pop16(),l=pop16(); uint32_t rp=pop32();
        Rect rr; rect_set(&rr,l,t,r,b); wr_rect(rp,&rr); } break;
    case 0xA8A8: /*OffsetRect*/ { int16_t dv=pop16(),dh=pop16(); uint32_t rp=pop32();
        Rect rr=rd_rect(rp); rect_offset(&rr,dh,dv); wr_rect(rp,&rr); } break;
    case 0xA8A9: /*InsetRect*/ { int16_t dv=pop16(),dh=pop16(); uint32_t rp=pop32();
        Rect rr=rd_rect(rp); rect_inset(&rr,dh,dv); wr_rect(rp,&rr); } break;
    case 0xA8AA: /*SectRect*/ { uint32_t dst=pop32(),b=pop32(),a=pop32();
        Rect ra=rd_rect(a),rb=rd_rect(b),o; int nz=rect_sect(&ra,&rb,&o);
        /* An empty intersection still writes the destination -- Inside Mac
         * specifies (0,0,0,0). Leaving it alone hands the caller whatever was
         * there before. */
        if(!nz) rect_set(&o,0,0,0,0);
        if(dst) wr_rect(dst,&o);
        if(getenv("MRGFX")){ static int n; if(n++<20)
            fprintf(stderr,"[gfx] SectRect (%d,%d,%d,%d) x (%d,%d,%d,%d) -> %d\n",
                ra.top,ra.left,ra.bottom,ra.right, rb.top,rb.left,rb.bottom,rb.right, nz); }
        retbool(nz); } break;
    case 0xA8AB: /*UnionRect*/ { uint32_t dst=pop32(),b=pop32(),a=pop32();
        Rect ra=rd_rect(a),rb=rd_rect(b),o; rect_union(&ra,&rb,&o); wr_rect(dst,&o); } break;
    case 0xA8AD: /*PtInRect*/ { uint32_t rp=pop32(); uint32_t pt=pop32();
        int h,v; pt_unpack(pt,&h,&v); Rect rr=rd_rect(rp);
        int in = pt_in_rect(h,v,&rr);
        if(in && getenv("MRHIT"))
            fprintf(stderr, "  [hit] %d,%d in %d,%d,%d,%d  (in %06x)\n",
                    h, v, rr.top, rr.left, rr.bottom, rr.right, g_last_call);
        retbool(in); } break;

    /* ---- QuickDraw: drawing ---- */
    case 0xA893: /*MoveTo*/ { int16_t v=pop16(),h=pop16();
        if(g_last_call==(mr_editor_mode?0x263970:0x260120)&&g_cur_port==mr_game_map_owner())tool_vertex(1,h,v);
        qd_pen_to(h,v); } break;
    case 0xA894: /*Move*/   { int16_t dv=pop16(),dh=pop16(); qd_pen_to(0,0); (void)dh;(void)dv; } break;
    case 0xA891: /*LineTo*/ { int16_t v=pop16(),h=pop16();
        if(g_last_call==(mr_editor_mode?0x263970:0x260120)&&g_cur_port==mr_game_map_owner())tool_vertex(0,h,v);
        qd_line_to(h,v); } break;
    case 0xA892: /*Line*/   { int16_t dv=pop16(),dh=pop16(); qd_line(dh,dv); } break;
    case 0xA8A1: /*FrameRect*/ { Rect r=rd_rect(pop32()); qd_frame_rect(&r); } break;
    case 0xA8A2: /*PaintRect*/ { Rect r=rd_rect(pop32()); qd_paint_rect(&r); } break;
    case 0xA8A3: /*EraseRect*/ { if(getenv("MRGFX")){ Rect _c; qd_get_clip(&_c);
            uint32_t _rp=m68k_r32(SP); Rect _r=rd_rect(_rp);
            fprintf(stderr,"[gfx] EraseRect %d,%d,%d,%d clip %d,%d,%d,%d base %06x\n",
                _r.top,_r.left,_r.bottom,_r.right,_c.top,_c.left,_c.bottom,_c.right,
                (unsigned)(g_cur_port?m68k_r32(g_cur_port+2):0)); } Rect r=rd_rect(pop32()); qd_erase_rect(&r); } break;
    case 0xA8A4: /*InverRect*/ { Rect r=rd_rect(pop32()); qd_invert_rect(&r); } break;
    case 0xA8A5: /*FillRect*/  { (void)pop32(); Rect r=rd_rect(pop32()); qd_fill_rect(&r,1); } break;
    case 0xA8B6: /*FrameOval*/ { Rect r=rd_rect(pop32()); qd_frame_oval(&r); } break;
    case 0xA8B7: /*PaintOval*/ { Rect r=rd_rect(pop32()); qd_fill_oval(&r,1); } break;
    case 0xA8B8: /*EraseOval*/ { Rect r=rd_rect(pop32()); qd_fill_oval(&r,0); } break;
    case 0xA8B9: /*InvertOval*/ { Rect r=rd_rect(pop32()); qd_fill_oval(&r,1); } break;
    case 0xA8BB: /*FillOval*/  { (void)pop32(); Rect r=rd_rect(pop32()); qd_fill_oval(&r,1); } break;
    case 0xA87B: /*ClipRect*/  { Rect r=rd_rect(pop32()); qd_set_clip(&r); port_set_clip(&r);
        if(getenv("MRGFX")) fprintf(stderr,"[gfx] ClipRect %d,%d,%d,%d\n",r.top,r.left,r.bottom,r.right); } break;
    case 0xA884: /*DrawString*/{ uint32_t s=pop32(); int len=m68k_r8(s); uint8_t buf[256];
        for(int i=0;i<len;i++) buf[i]=(uint8_t)m68k_r8(s+1+i);
        /* MRTEXT=1: echo what the title draws. A dialog it puts up is usually
         * telling you exactly what went wrong, and reading it off a 1-bit
         * framebuffer is a great deal harder than reading it here. */
        if(getenv("MRTEXT")){ buf[len]=0; fprintf(stderr, "[text] %.*s\n", len, buf); }
        draw_port_text(buf,len); } break;
    /* An unimplemented Toolbox trap is not free: its arguments stay on the
     * guest stack. A few bytes lost per call walk the stack pointer away from
     * where the enclosing function saved its registers, so its epilogue movem
     * restores neighbouring words instead -- which is how A3 came back holding
     * a pointer into a dead frame and HyperCard could not compile `pass`. */
    case 0xA885: /*DrawText*/ { int cnt=(int16_t)pop16(), first=(int16_t)pop16();
        uint32_t buf=pop32();
        if(cnt<0) cnt=0; if(cnt>255) cnt=255;
        uint8_t t[256];
        for(int i=0;i<cnt;i++) t[i]=(uint8_t)m68k_r8(buf+(uint32_t)first+i);
        if(getenv("MRTEXT")) fprintf(stderr, "[text] %.*s\n", cnt, t);
        draw_port_text(t,cnt); } break;
    case 0xA88B: /*GetFontInfo*/ { uint32_t info=pop32();
        /* ascent, descent, widMax, leading -- the 1-bit system font we draw. */
        if(info){ m68k_w16(info,   9); m68k_w16(info+2, 3);
                  m68k_w16(info+4, qd_text_width(1)); m68k_w16(info+6, 1); } } break;
    case 0xA9BB: /*GetIcon*/ { int16_t id=pop16(); m68k_w32(SP, res_get(0x49434F4Eu/*ICON*/, id)); } break;
    case 0xA855: /*ShieldCursor*/ (void)pop32(); (void)pop32(); break;
    case 0xA883: /*DrawChar*/  { int c=pop16();
        if(getenv("MRGFX")){ int ph,pv; qd_get_pen(&ph,&pv);
            fprintf(stderr,"[gfx] DrawChar '%c' at %d,%d\n", (c>=32&&c<127)?c:46, ph, pv); }
        uint8_t ch=(uint8_t)c;qd_draw_text(&ch,1); } break;

    /* ---- events (thin) ---- */
    case 0xA975: /*TickCount*/ time_refresh(); ret32(plat_ticks()); break;
    case 0xA972: /*GetMouse*/ { uint32_t pt=pop32(); int h,v; plat_get_mouse(&h,&v);
        int oh,ov;port_global_origin(&oh,&ov);
        m68k_w16(pt,v-ov); m68k_w16(pt+2,h-oh); } break;
    case 0xA974: /*Button*/ retbool(plat_button()); break;
    case 0xA973: /*StillDown*/ retbool(plat_button()); break;
    /* EventAvail reports the next event and *leaves it in the queue*;
     * GetNextEvent removes it. Sharing one implementation meant every peek ate
     * an event, so a title that polls with EventAvail and then fetches with
     * GetNextEvent -- which is the ordinary idiom, and what HyperCard does,
     * five times more often than it fetches -- lost nearly all of them,
     * mouse clicks included. One slot of pushback is enough to tell them
     * apart. */
    case 0xA860: /*WaitNextEvent*/ case 0xA970: /*GetNextEvent*/ case 0xA971: /*EventAvail*/ {
        if(mr_editor_mode)editor_sound_pump();
        if(pending_close_tool)apply_close_tool();
        if(demolition.map)apply_demolition();
        if(!g_front_dlg&&!applying_view)plat_finish_preferences();
        if(!applying_view&&!g_front_dlg&&mr_game_window_visible()&&(QD_W!=QD_MAX_W||QD_H!=QD_MAX_H)){
            applying_view=1;
            change_game_area(QD_MAX_W,QD_MAX_H);
            applying_view=0;
        }
        uint32_t sleep_ticks=0;
        if(w==0xA860){(void)pop32();sleep_ticks=pop32();}
        plat_present();                       /* reaching the event loop == booted */
        if(plat_quit_requested()) exit(0);
        /* MRFORCEMODE: a PROBE, not a fix. HyperCard renders a whole card only
         * when the word at a5-0x1022 is 1, and every routine that sets it is
         * itself reached only when it is already 1. Forcing it says whether the
         * rest of the pipeline -- expand, composite, blit -- is sound. */
        if(getenv("MRFORCEMODE") && M.a[5]) m68k_w16(M.a[5]-0x1022u, 1);
        /* MRFORCECARD: a PROBE, not a fix. HyperCard's card-click handler
         * (fn_16_4fd6) bails when a5-0x2396, the current card id, is zero --
         * and nothing ever sets it. a5-0x990 holds the id of the stack's first
         * card, which HyperCard reads out of the STAK header correctly. Copying
         * one to the other says whether the rest of the pipeline -- display and
         * click dispatch -- is sound, or whether the model is wrong. */
        if(getenv("MRFORCECARD") && M.a[5]){
            uint32_t first = m68k_r32(M.a[5]-0x990u);
            if(first && !m68k_r32(M.a[5]-0x2396u)) m68k_w32(M.a[5]-0x2396u, first);
            /* MRFORCECARD=<bkgd id> also fills a5-0x239a, the current
             * background, which the same handler needs; the card block names
             * its background at +0x20. */
            { unsigned bg = (unsigned)atoi(getenv("MRFORCECARD"));
              if(bg && !m68k_r32(M.a[5]-0x239au)) m68k_w32(M.a[5]-0x239au, bg); }
            /* The same handler ORs in a5-0xb2f, which is set to 1 during
             * start-up and never cleared; either one alone drops the click. */
            m68k_w8(M.a[5]-0xb2fu, 0); }
        int peek = (w == 0xA971);
        /* MRCLICK=x,y[,n]: click x,y after n trips round the title's OWN event
         * loop (default 200). Counted here rather than in the platform layer,
         * which the modal-dialog loop also polls long before the title gets
         * this far. */
        {   enum { MAXCLK = 16 };
            static struct { int x, y; long when; } clk[MAXCLK];
            static int nclk = -1, next; static long n;
            if(nclk < 0){
                nclk = 0;
                const char *e = getenv("MRCLICK");
                while(e && *e && nclk < MAXCLK){
                    int x, y; long w = 200;
                    if(sscanf(e, "%d,%d,%ld", &x, &y, &w) < 2) break;
                    clk[nclk].x = x; clk[nclk].y = y; clk[nclk].when = w; nclk++;
                    e = strchr(e, ';'); if(e) e++; } }
            /* Each click waits for its own trip count, so one run can open the
             * stack and then follow a link on the card it lands on -- which is
             * the only way to show navigation without a person at the mouse. */
            if(next < nclk && ++n >= clk[next].when){
                plat_inject_click(clk[next].x, clk[next].y); next++; } }
        uint32_t evp=pop32(); uint16_t mask=pop16(); int what=0,msg=0,h=0,v=0;
        plat_pump();
        int got;
        if(g_peek_valid){
            what=g_peek_what; msg=g_peek_msg; h=g_peek_h; v=g_peek_v; got=1;
            if(!peek) g_peek_valid=0;
        } else {
            got = plat_next_event(&what,&msg,&h,&v);
            if(got && peek){ g_peek_valid=1; g_peek_what=what; g_peek_msg=msg;
                             g_peek_h=h; g_peek_v=v; }
        }
        /* A Mac application draws a window's contents only when handed an
         * updateEvt, and nothing here raises one: the window gets shown and is
         * then never painted, which looks exactly like a title that failed to
         * draw. Deliver it once per exposure -- clearing on delivery rather
         * than waiting for BeginUpdate means an app that never calls
         * BeginUpdate cannot spin on it. */
        /* A window is not active until the Window Manager says so, and a Mac
         * application will not draw into an inactive window's content -- it
         * waits, exactly as it waits for an updateEvt. Nothing here raised one,
         * so the card window was shown, marked visible, given an update, and
         * still treated as belonging to somebody else. Activate comes first:
         * the app expects to be told it owns the window before it is told to
         * paint it. modifiers bit 0 is activeFlag. */
        if(!got&&(mask&(1u<<8))){
            for(int i=0;i<g_nwins;i++){
                uint32_t wp = g_wins[i];
                if(!wp || !g_win_activate[i] || !m68k_r8(wp+110)) continue;
                what = 8 /*activateEvt*/; msg = (int)wp; got = 1;
                if(!peek) g_win_activate[i] = 0;
                if(getenv("MRTRACE")) fprintf(stderr,"  activateEvt -> window %06x\n",
                    (unsigned)wp);
                break;
            }
        }
        if(!got&&(mask&(1u<<6))){
            /* One update per dirty, visible window. The pending flag is the
             * gate rather than the region itself, so a title that ignores the
             * event is not handed it again for ever. */
            for(int i=0;i<g_nwins;i++){
                uint32_t wp = g_wins[i];
                if(!wp || !g_win_pending[i] || !m68k_r8(wp+110)) continue;
                what = 6 /*updateEvt*/; msg = (int)wp; got = 1;
                if(!peek) g_win_pending[i] = 0;
                if(getenv("MRTRACE")) fprintf(stderr,"  updateEvt -> window %06x%s\n",
                    (unsigned)wp, peek?" (peek)":"");
                break;
            }
        }
        if(getenv("MRTRACE") && got && what)
            fprintf(stderr, "  event what=%d msg=%x at %d,%d%s\n",
                    what, (unsigned)msg, h, v, peek?" (peek)":"");
        if(evp){ m68k_w16(evp,what); m68k_w32(evp+2,msg); m68k_w32(evp+6,plat_ticks());
                 if(what!=1&&what!=2)plat_get_mouse(&h,&v); m68k_w16(evp+10,v); m68k_w16(evp+12,h);
                 m68k_w16(evp+14, what==8 ? 1 : 0); }   /* activeFlag */
        if(!got&&!peek&&mr_game_window_visible())plat_idle_wait();
        else if(!got&&sleep_ticks){struct timespec delay={0,sleep_ticks>1?16000000:1000000};nanosleep(&delay,0);}
        retbool(got); } break;

    /* ---- cursor / port (mostly no-ops; QuickDraw draws to one framebuffer) ---- */
    case 0xA852: /*HideCursor*/ case 0xA853: /*ShowCursor*/ case 0xA856: /*ObscureCursor*/
    case 0xA9B4: /*SystemTask*/ break;
    case 0xAA00: /*OpenCPort*/ case 0xAA01: /*InitCPort*/ open_color_port(pop32()); break;
    case 0xAA02: /*CloseCPort*/ { uint32_t p=pop32(); if(p==g_cur_port) g_cur_port=0; } break;
    case 0xAA03: /*NewPixMap*/ ret32(new_pixmap()); break;
    case 0xAA04: /*DisposePixMap*/ { uint32_t h=pop32(); if(h) { m68k_w32(h,0); hsz_set(h,0); } } break;
    case 0xAA05: { /*CopyPixMap*/
        uint32_t dst=pop32(),src=pop32(),p=sized_handle_data(dst,50),from=m68k_r32(src);
        if(p&&from&&from+50<=M.memsize) memcpy(M.mem+p,M.mem+from,50);
    } break;
    case 0xAA06: { /*SetPortPix*/ uint32_t h=pop32(); if(color_port_pixmap(g_cur_port)) {
        m68k_w32(g_cur_port+2,h); restore_color_port(g_cur_port); } } break;
    case 0xA86F: /*OpenPort*/ { uint32_t p=pop32(); if(p){ bitmap_screen(p+2);
        Rect s; rect_set(&s,0,0,QD_W,QD_H); wr_rect(p+16,&s); port_regions(p,&s);
        g_cur_port=p; qd_set_port(1,screen_base(),QD_W/8,0,0,QD_W,QD_H);} } break;
    case 0xA875: /*SetPortBits*/ { uint32_t bm=pop32();
        if(bm){
            /* SetPortBits *copies* the BitMap into thePort->portBits; it does
             * not merely redirect where drawing lands. Retargeting alone leaves
             * the port's own baseAddr in guest memory stale, and a title that
             * reads it back to check which buffer it is drawing into concludes
             * it is somewhere it is not. HyperCard asserts exactly that. */
            if(g_cur_port) for(int i=0;i<14;i++) m68k_w8(g_cur_port+2+i, m68k_r8(bm+i));
            set_target_from_bitmap(bm);
        }
        if(getenv("MRGFX")&&bm) fprintf(stderr,"[gfx] SetPortBits base=%x rb=%d\n",m68k_r32(bm),m68k_r16(bm+4)&0x3fff); } break;
    case 0xA9B8: /*GetPattern*/ { (void)pop16(); uint32_t h=heap_alloc(4),p=heap_alloc(8);
        for(int i=0;i<8;i++) M.mem[p+i]=0xFF; if(h)m68k_w32(h,p); ret32(h); } break;

    /* ---- Window Manager (thin: return a real WindowRecord so the game can draw) ---- */
    case 0xA913: /*NewWindow*/ {
        uint32_t refcon=pop32(); (void)pop16(); uint32_t behind=pop32(); (void)behind;
        (void)pop16(); int visible=(int16_t)pop16(); uint32_t title=pop32(); (void)title;
        uint32_t bounds=pop32(); uint32_t wstor=pop32();
        uint32_t w = wstor ? wstor : heap_alloc(256);
        Rect br = bounds?rd_rect(bounds):(Rect){0,0,QD_H,QD_W};
        /* rect_set takes (left, top, right, bottom). Passing the height as
         * the right edge transposes the port: every window came out 342 wide
         * and 512 tall on a 512x342 screen, and a title that sizes its own
         * blit from portRect then wrote 43-byte rows into a 64-byte
         * framebuffer -- which is exactly how HyperCard's card came to be
         * clipped to the left two-thirds of the screen. */
        Rect pr; rect_set(&pr,0,0,br.right-br.left,br.bottom-br.top);
        bitmap_screen(w+2);                 /* GrafPort.portBits -> the screen */
        wr_rect(w+16, &pr);                 /* GrafPort.portRect */
        m68k_w32(w+0xFC, refcon);           /* WindowRecord.refCon (approx offset) */
        /* WindowRecord past the 108-byte GrafPort: windowKind(2), visible(1),
         * hilited(1). A window whose visible byte is left at zero is one the
         * title will not draw into, however complete the port is. */
        m68k_w16(w+108, 8 /*userKind*/); m68k_w8(w+110, visible?1:0); m68k_w8(w+111, 1);
        port_regions(w, &pr);
        win_dirty(w, 1);
        { int i = win_index(w); if(i>=0){g_win_bounds[i]=br;g_win_tool[i]=toolbar_context();}
          if(getenv("MRTRACE")) fprintf(stderr,
              "  [win] NewWindow %06x bounds %d,%d,%d,%d vis=%d\n",
              w, br.top, br.left, br.bottom, br.right, visible); }
        g_front_win = w; g_update_pending = 1;
        m68k_w32(SP, w);                    /* Pascal result slot */
    } break;
    case 0xAA45: { /*NewCWindow*/
        uint32_t refcon=pop32(); int goaway=pop16()!=0; uint32_t behind=pop32();
        int proc=(int16_t)pop16(),visible=pop16()!=0; uint32_t title=pop32(),bp=pop32(),storage=pop32();
        Rect bounds=rd_rect(bp);
        ret32(create_color_window(storage,&bounds,title,visible,proc,goaway,refcon,behind));
    } break;
    case 0xAA46: { /*GetNewCWindow*/
        uint32_t behind=pop32();uint32_t storage=pop32();int16_t id=(int16_t)pop16();
        uint32_t h=res_get(0x57494e44u,id),p=m68k_r32(h);
        if(!p||hsz_get(h)<19){ret32(0);break;}
        Rect b=rd_rect(p);
        ret32(create_color_window(storage,&b,p+18,m68k_r8(p+10),m68k_r16(p+8),m68k_r8(p+12),m68k_r32(p+14),behind));
    } break;
    case 0xA9BD: /*GetNewWindow*/ {
        uint32_t behind=pop32(); (void)behind; uint32_t wstor=pop32(); (void)pop16();
        uint32_t w = wstor ? wstor : heap_alloc(256);
        Rect pr; rect_set(&pr,0,0,QD_W,QD_H); bitmap_screen(w+2); wr_rect(w+16,&pr);
        m68k_w16(w+108, 8 /*userKind*/); m68k_w8(w+110, 1); m68k_w8(w+111, 1);
        port_regions(w, &pr);
        win_dirty(w, 1);
        g_front_win = w; g_update_pending = 1;
        m68k_w32(SP, w);
    } break;
    case 0xA910: /*GetWMgrPort*/ case 0xAA48: /*GetCWMgrPort*/ { uint32_t pp=pop32(); if(pp)m68k_w32(pp,m68k_r32(0x9de)); } break;
    case 0xA914: /*DisposeWindow*/ case 0xA92D: /*CloseWindow*/ close_window(pop32()); break;
    case 0xA916: /*HideWindow*/ showhide_window(pop32(),0); break;
    case 0xA908: { /*ShowHide*/ int show=pop16()!=0; showhide_window(pop32(),show); } break;
    case 0xA91C: { /*HiliteWindow*/ int highlight=pop16()!=0; uint32_t win=pop32(); if(win)m68k_w8(win+111,highlight); } break;
    case 0xA920: /*BringToFront*/ raise_window(pop32()); break;
    case 0xA904: /*DrawGrowIcon*/ (void)pop32(); break;
    /* The Window Manager's low-level half. HyperCard calls these when a new
     * stack's window appears, and every one of them was falling through to the
     * unimplemented-trap log -- which does not pop arguments, so each call left
     * four or eight bytes of rubbish on the guest stack. They do not need real
     * region arithmetic here (one framebuffer, one visible window), but they do
     * have to take their arguments off.
     *   CalcVis(w)                PaintOne(w, clobberedRgn)
     *   CalcVBehind(w, rgn)       PaintBehind(w, clobberedRgn)
     *   ClipAbove(w)              SaveOld(w)
     *   DrawNew(w, update: Boolean) */
    case 0xA909: /*CalcVis*/    case 0xA90B: /*ClipAbove*/
    case 0xA90E: /*SaveOld*/    (void)pop32(); break;
    case 0xA90A: /*CalcVBehind*/ case 0xA90C: /*PaintOne*/
    case 0xA90D: /*PaintBehind*/ (void)pop32(); (void)pop32(); break;
    case 0xA90F: /*DrawNew*/    { (void)pop16(); uint32_t w=pop32();
        if(w) win_dirty(w, 1); g_update_pending = 1; } break;
    /* ValidRect/ValidRgn remove area from the update region -- that is the
     * whole point of them. A no-op leaves the window permanently dirty, and an
     * application that validates and then re-checks spins for ever. */
    case 0xA92A: /*ValidRect*/ case 0xA929: /*ValidRgn*/
        (void)pop32(); win_dirty(g_cur_port, 0); break;
    /* Anything that exposes window content owes the app an update event; there
     * is no real window server here to raise one. */
    /* Showing or selecting a window says which one is front far more reliably
     * than "the last one created" -- a title makes several windows and shows
     * the one it wants, so an update addressed to the newest can name a window
     * the title is not drawing into. */
    case 0xA91F: /*SelectWindow*/ case 0xA915: /*ShowWindow*/ {
        uint32_t w = pop32();
        if(getenv("MRGFX")) fprintf(stderr,"[gfx] %s %06x\n",
            w==0?"Show/Select NULL":(norm(raw)==0xA915?"ShowWindow":"SelectWindow"), (unsigned)w);
        if(w){ if(norm(raw)==0xA91F)raise_window(w);m68k_w8(w+110, 1); m68k_w8(w+111, 1); win_dirty(w, 1);
               int i = win_index(w); if(i>=0) g_win_activate[i] = 1; sync_window_order();}
        g_update_pending = 1; } break;
    /* Inval/Valid apply to the CURRENT PORT, not to whichever window is front:
     * validating one window was clearing another's pending update, so the card
     * window never got told to repaint. */
    case 0xA928: /*InvalRect*/  case 0xA927: /*InvalRgn*/
        (void)pop32(); win_dirty(g_cur_port, 1); break;
    /* BeginUpdate leaves the region set: the app is about to ask whether there
     * is anything to draw, and EndUpdate is where it stops being dirty. */
    case 0xA922: /*BeginUpdate*/ { uint32_t w = pop32();
        int i=map_window_index();if(i>=0&&g_wins[i]==w)updating_map=w;
        /* The real trap replaces the port's visRgn with what needs repainting,
         * which is how an app discovers there is anything to do. */
        if(w){ Rect u = rgn_get(m68k_r32(w + WR_UPDATERGN));
               if(rect_empty(&u)) u = rd_rect(w + 16);
               uint32_t vis = m68k_r32(w + 24);
               if(vis) rgn_put(vis, &u); }
        g_update_pending = 0; } break;
    case 0xA923: /*EndUpdate*/ { uint32_t w = pop32(); if(updating_map==w)updating_map=0;win_dirty(w, 0); } break;
    case 0xA924: /*FrontWindow*/ sync_window_order();ret32(g_front_win); break;
    /* FindWindow is what turns a click into a destination. One full-screen card
     * window means the only distinction that matters is menu bar vs. content;
     * answering inDesk for everything, as an unimplemented trap effectively
     * does, drops every click and nothing can be navigated. */
    case 0xA92C: /*FindWindow*/ { sync_window_order();uint32_t wp=pop32(), pt=pop32(); int h,v;
        pt_unpack(pt,&h,&v);
        /* Answer with the window the point is actually in, topmost first --
         * most recently created wins ties, which is the only ordering this HAL
         * keeps. Naming the front window for every click sends every one of
         * them to whichever window was made last; with HyperCard that is a
         * palette, and the card never sees a click at all. */
        uint32_t hit=0;int part=0;
        for(int i = g_nwins - 1; i >= 0 && !hit; i--){
            uint32_t cw = g_wins[i];
            if(!cw || !m68k_r8(cw + 110)) continue;      /* not visible */
            Rect b=g_win_bounds[i];
            if(pt_in_rect(h,v,&b)){hit=cw;part=g_win_proc[i]==8&&h>=b.right-14&&v>=b.bottom-14?5:3;break;}
            if(has_titlebar(i)&&h>=b.left&&h<b.right&&v>=b.top-18&&v<b.top){
                hit=cw;part=m68k_r8(cw+112)&&h<b.left+19?6:4;break;
            }
        }

        if(v<20){part=1;hit=0;}
        if(wp)m68k_w32(wp,hit);
        if(part==3 && getenv("MRHIT"))
            fprintf(stderr, "  [win] %d,%d -> window %06x (front %06x)\n",
                    h, v, hit, g_front_win);
        ret16((uint16_t)part); } break;
    case 0xA851: /*SetCursor*/ (void)pop32(); break;   /* nothing draws a cursor */
    case 0xA976: /*GetKeys*/ { uint32_t km=pop32();    /* no modifier is held */
        if(km) for(int i=0;i<16;i+=4) m68k_w32(km+i,0); } break;
    /* One full-screen port stands in for the window list, so a window's title
     * and position are accepted and discarded rather than refused: a title that
     * cannot set them has no way forward, and nothing here can show them. */
    case 0xA917: /*GetWRefCon*/ {uint32_t win=pop32();ret32(win?m68k_r32(win+152):0);} break;
    case 0xA918: /*SetWRefCon*/ {uint32_t value=pop32(),win=pop32();if(win)m68k_w32(win+152,value);} break;
    case 0xA91E: /*TrackGoAway*/ {
        uint32_t pt=pop32(),win=pop32();int x,y;pt_unpack(pt,&x,&y);
        int index=win?win_index(win):-1;if(index<0){retbool(0);break;}
        Rect b=g_win_bounds[index];
        while(plat_button()){plat_pump();plat_get_mouse(&x,&y);struct timespec delay={0,10000000};nanosleep(&delay,0);}
        retbool(x>=b.left&&x<b.left+19&&y>=b.top-18&&y<b.top);
    } break;
    case 0xA925: /*DragWindow*/ {
        uint32_t limits=pop32(),pt=pop32(),win=pop32();int x,y;pt_unpack(pt,&x,&y);
        int index=win?win_index(win):-1;if(index<0)break;
        Rect b=g_win_bounds[index],limit=rd_rect(limits);
        int h=x,v=y;
        while(plat_button()){plat_pump();plat_get_mouse(&h,&v);struct timespec delay={0,10000000};nanosleep(&delay,0);}
        rect_offset(&b,h-x,v-y);
        if(b.left<limit.left)rect_offset(&b,limit.left-b.left,0);
        if(b.top<limit.top)rect_offset(&b,0,limit.top-b.top);
        if(b.right>limit.right)rect_offset(&b,limit.right-b.right,0);
        if(b.bottom>limit.bottom)rect_offset(&b,0,limit.bottom-b.bottom);
        position_color_window(win,&b);dlg_expose_behind();
    } break;
    case 0xA91A: /*SetWTitle*/ {uint32_t title=pop32(),window=pop32();set_window_title(window,title);} break;
    case 0xA91B: { /*MoveWindow*/
        int front=pop16()!=0,top=(int16_t)pop16(),left=(int16_t)pop16();uint32_t w=pop32();
        int i=win_index(w);
        if(w&&i>=0) {Rect b=g_win_bounds[i];rect_offset(&b,left-b.left,top-b.top);position_color_window(w,&b);if(front)g_front_win=w;}
    } break;
    case 0xA92B: { /*GrowWindow*/
        Rect limits=rd_rect(pop32());uint32_t pt=pop32(),win=pop32();
        int width=requested_grow_width,height=requested_grow_height;
        if(!width||!height){
            int x,y,h,v;pt_unpack(pt,&x,&y);h=x;v=y;
            Rect b=rd_rect(win+16);
            while(plat_button()){plat_pump();plat_get_mouse(&h,&v);struct timespec delay={0,10000000};nanosleep(&delay,0);}
            width=b.right-b.left+h-x;height=b.bottom-b.top+v-y;
        }
        if(width<limits.left)width=limits.left;if(width>limits.right)width=limits.right;
        if(height<limits.top)height=limits.top;if(height>limits.bottom)height=limits.bottom;
        fprintf(stderr,"[display] grow %dx%d\n",width,height);
        ret32(((uint32_t)(uint16_t)height<<16)|(uint16_t)width);
    } break;
    case 0xA91D: { /*SizeWindow*/
        int update=pop16()!=0,height=(int16_t)pop16(),width=(int16_t)pop16();uint32_t w=pop32();
        int i=win_index(w);if(w&&i>=0&&width>0&&height>0){
            Rect b=g_win_bounds[i];b.right=b.left+width;b.bottom=b.top+height;
            position_color_window(w,&b);if(update)g_update_pending=1;
        }
    } break;
    case 0xA8A6: /*EqualRect*/ { Rect b=rd_rect(pop32()), a=rd_rect(pop32());
        retbool((a.top==b.top && a.left==b.left &&
                         a.bottom==b.bottom && a.right==b.right)); } break;
    case 0xA9B9: /*GetCursor*/ { (void)pop16();
        /* No cursor artwork is drawn, but the handle must be real: callers
         * dereference it and pass it to SetCursor. */
        uint32_t p2=heap_alloc(68), h=heap_alloc(4);
        if(h) m68k_w32(h,p2); m68k_w32(SP,h); } break;
    case 0xA8EA: /*SetStdProcs*/ (void)pop32(); break;   /* no custom drawing hooks */
    case 0xA8AE: /*EmptyRect*/ { Rect r=rd_rect(pop32());
        if(getenv("MRGFX")){ static int n; if(n++<25)
            fprintf(stderr,"[gfx] EmptyRect %d,%d,%d,%d -> %d\n",
                r.top,r.left,r.bottom,r.right,rect_empty(&r)); }
        retbool(r.right<=r.left || r.bottom<=r.top); } break;
    case 0xA919: /*GetWTitle*/ {
        uint32_t nm=pop32(),w=pop32(),title=m68k_r32(m68k_r32(w+134));
        if(nm){unsigned len=title?m68k_r8(title):0;m68k_w8(nm,len);for(unsigned i=0;i<len;i++)m68k_w8(nm+i+1,m68k_r8(title+i+1));}
    } break;                  /* untitled: one port */
    case 0xA936: /*DeleteMenu*/ {int id=pop16();for(int i=0;i<menu_count;i++)if(m68k_r16(menu_data(i))==id){
        memmove(menus+i,menus+i+1,(menu_count-i-1)*sizeof *menus);menu_count--;break;
    }} break;
    case 0xA807: { /*SndNewChannel*/
        uint32_t callback=pop32();(void)pop32();
        unsigned synth=pop16();uint32_t slot=pop32();
        if(!mr_editor_mode||synth!=5||!slot){ret16((uint16_t)-201);break;}
        if(!editor_sound.channel)editor_sound.channel=heap_alloc(1060);
        if(!editor_sound.channel){ret16((uint16_t)-108);break;}
        editor_sound.callback=callback;editor_sound.command=0;
        m68k_w32(slot,editor_sound.channel);
        ret16(0);
    } break;
    case 0xA803: { /*SndDoCommand*/
        (void)pop16();uint32_t command=pop32(),channel=pop32();
        int err=-50;
        if(channel&&channel==editor_sound.channel&&command){
            unsigned cmd=m68k_r16(command);
            if(cmd==81){
                uint32_t header=m68k_r32(command+4);
                err=editor_sample(header);
                if(getenv("MR_AUDIO_TRACE"))fprintf(stderr,"[sample] header=%08x addr=%x size=%u rate=%u encode=%u err=%d\n",header,m68k_r32(header),m68k_r32(header+4),m68k_r32(header+8)>>16,m68k_r8(header+20),err);
            }
            if(cmd==13){
                editor_sound.command=channel+36;
                for(int i=0;i<8;i++)m68k_w8(editor_sound.command+i,m68k_r8(command+i));
                err=0;
            }
            if(cmd==3){editor_sound.command=0;err=0;}
        }
        ret16((uint16_t)err);
    } break;
    case 0xA801: { /*SndDisposeChannel*/
        (void)pop16();uint32_t channel=pop32();
        if(!channel||channel!=editor_sound.channel){ret16((uint16_t)-50);break;}
        editor_sound.command=editor_sound.callback=0;
        ret16(0);
    } break;
    /* StripAddress is a **no-op here**, not a 24-bit mask. It exists because a
     * 24-bit machine kept flags in a pointer's top byte; masking on a 32-bit
     * clean address space would truncate every heap pointer above 16 MB, and
     * this runtime's heap starts at 8 MB and runs to 30 MB. The address is
     * already clean, so hand it straight back. */
    case 0xA055: /*StripAddress*/ break;
    /* PostEvent(eventNum in D0.w, eventMsg in A0): OSErr in D0. A title posts
     * an event to its own queue and expects GetNextEvent to hand it back --
     * HyperCard does this on the way into opening a document, and left
     * unimplemented the trap answered "error" and the open was abandoned. */
    case 0xA058: /*InsTime*/ M.d[0]=(uint32_t)insert_timer(M.a[0]); break;
    case 0xA059: /*RmvTime*/ M.d[0]=(uint32_t)remove_timer(M.a[0]); break;
    case 0xA05A: /*PrimeTime*/ M.d[0]=(uint32_t)prime_timer(M.a[0],(int32_t)M.d[0]); break;
    case 0xA033: /*VInstall*/ M.d[0]=(uint32_t)(int32_t)vbl_install(M.a[0]); break;
    case 0xA034: /*VRemove*/ M.d[0]=(uint32_t)(int32_t)vbl_remove(M.a[0]); break;
    case 0xA02F: /*PostEvent*/
        plat_post_event((int)(int16_t)(M.d[0] & 0xFFFFu), (int)M.a[0]);
        M.d[0] = 0; break;
    case 0xAA90: /*InitPalettes*/ (void)app_palette(); break;
    case 0xAA91: { /*NewPalette*/
        unsigned tolerance=pop16(),usage=pop16(); uint32_t table=pop32(); unsigned entries=pop16();
        ret32(new_palette(entries,table,usage,tolerance));
    } break;
    case 0xAA92: /*GetNewPalette*/ ret32(clone_handle(res_get(0x706c7474u,(int16_t)pop16()))); break;
    case 0xAA93: /*DisposePalette*/ { uint32_t h=pop32(); if(h&&h!=default_palette) { m68k_w32(h,0); hsz_set(h,0); } } break;
    case 0xAA94: /*ActivatePalette*/ apply_palette_to_screen(palette_for_window(pop32())); break;
    case 0xAA95: { /*SetPalette*/
        int update=pop16()!=0; uint32_t palette=pop32(),window=pop32();
        attach_palette(window,palette); if(update) apply_palette_to_screen(palette);
    } break;
    case 0xAA96: /*GetPalette*/ ret32(palette_for_window(pop32())); break;
    case 0xAA97: /*PmForeColor*/ palette_color(0,pop16()); break;
    case 0xAA98: /*PmBackColor*/ palette_color(1,pop16()); break;
    case 0xAA9A: { /*AnimatePalette*/
        unsigned count=pop16(),dest=pop16(),source=pop16();
        uint32_t table=m68k_r32(pop32()),palette=palette_for_window(pop32());
        unsigned available=table?m68k_r16(table+6)+1:0;
        unsigned entries=palette_count(palette);
        for(unsigned i=0;i<count&&source+i<available&&dest+i<entries;i++) {
            uint32_t from=table+8+8*(source+i)+2;
            uint32_t to=m68k_r32(palette)+16+16*(dest+i);
            for(unsigned k=0;k<6;k++)m68k_w8(to+k,m68k_r8(from+k));
        }
        apply_palette_to_screen(palette);
    } break;
    case 0xAA9F: { /*CTab2Palette*/
        unsigned tolerance=pop16(),usage=pop16(); uint32_t palette=pop32(),table=pop32();
        table_to_palette(table,palette,usage,tolerance);
    } break;
    case 0xAAA0: { /*Palette2CTab*/ uint32_t table=pop32(),palette=pop32(); palette_to_table(palette,table); } break;
    case 0xAA9B: { /*GetEntryColor*/
        uint32_t rgb=pop32(); unsigned i=pop16(); uint32_t ph=pop32();
        if(i<(unsigned)palette_count(ph)) for(int k=0;k<6;k++) m68k_w8(rgb+k,m68k_r8(m68k_r32(ph)+16+16*i+k));
    } break;
    case 0xAA9C: { /*SetEntryColor*/
        uint32_t rgb=pop32(); unsigned i=pop16(); uint32_t ph=pop32();
        if(i<(unsigned)palette_count(ph)) for(int k=0;k<6;k++) m68k_w8(m68k_r32(ph)+16+16*i+k,m68k_r8(rgb+k));
    } break;
    case 0xAA14: { /*RGBForeColor*/ uint32_t rgb=pop32(); set_port_rgb(0,m68k_r16(rgb),m68k_r16(rgb+2),m68k_r16(rgb+4)); } break;
    case 0xAA15: { /*RGBBackColor*/ uint32_t rgb=pop32(); set_port_rgb(1,m68k_r16(rgb),m68k_r16(rgb+2),m68k_r16(rgb+4)); } break;
    case 0xAA16: /*SetCPixel*/ {
        uint32_t rgb=pop32();int v=(int16_t)pop16(),h=(int16_t)pop16();
        qd_set_color_pixel(h,v,m68k_r16(rgb),m68k_r16(rgb+2),m68k_r16(rgb+4));
    } break;
    case 0xAA17: /*GetCPixel*/ {
        uint32_t rgb=pop32();int v=(int16_t)pop16(),h=(int16_t)pop16();
        uint16_t color[3];qd_get_color_pixel(h,v,color);
        for(unsigned i=0;i<3;i++)m68k_w16(rgb+2*i,color[i]);
    } break;
    case 0xAA19: /*GetForeColor*/ case 0xAA1A: /*GetBackColor*/ {
        uint32_t rgb=pop32(),p=g_cur_port+(w==0xAA19?36:42);
        for(unsigned i=0;i<3;i++)m68k_w16(rgb+2*i,m68k_r16(p+2*i));
    } break;
    case 0xAA29: /*GetDeviceList*/ case 0xAA2A: /*GetMainDevice*/ ret32(main_color_device()); break;
    case 0xAA2B: { /*GetNextDevice*/
        uint32_t h=pop32(); ret32(h?m68k_r32(m68k_r32(h)+30):0);
    } break;
    case 0xAA2F: { /*NewGDevice*/ int32_t mode=(int32_t)pop32(); int16_t ref=(int16_t)pop16(); ret32(new_gdevice(ref,mode)); } break;
    case 0xAA30: { /*DisposeGDevice*/ uint32_t h=pop32(); if(h&&h!=color_device) {
        if(current_device==h) current_device=color_device; m68k_w32(h,0); hsz_set(h,0); } } break;
    case 0xAA3F: { /* SetEntries(start, countMinusOne, ColorSpec*) */
        uint32_t entries=pop32();
        int last=(int16_t)pop16(),start=(int16_t)pop16();
        uint32_t device=current_device?current_device:main_color_device();
        uint32_t pm=device?m68k_r32(m68k_r32(m68k_r32(device)+22)):0;
        uint32_t table=pm?m68k_r32(m68k_r32(pm+42)):0;
        if(!table||!entries||last<0||last>256){qd_error=-50;break;}
        int limit=m68k_r16(table+6);
        for(int i=0;i<=last;i++){
            int index=start<0?m68k_r16(entries+i*8):start+i;
            if(index>limit)continue;
            for(int j=2;j<8;j+=2)m68k_w16(table+8+8*index+j,m68k_r16(entries+i*8+j));
        }
        m68k_w32(table,m68k_r32(table)+1);qd_error=0;
    } break;
    case 0xAA3A: /*AddSearch*/ add_color_search(pop32()); break;
    case 0xAA4C: /*DelSearch*/ remove_color_search(pop32()); break;
    case 0xAA39: { /*MakeITable*/ unsigned res=pop16(); uint32_t inv=pop32(),tab=pop32(); make_inverse_table(tab,inv,res); } break;
    case 0xAA40: /*QDError*/ ret16((uint16_t)qd_error); break;
    case 0xAA31: /*SetGDevice*/ current_device=pop32(); break;
    case 0xAA32: /*GetGDevice*/ ret32(current_device?current_device:main_color_device()); break;
    case 0xAA2C: { /*TestDeviceAttribute*/
        unsigned bit=pop16(); uint32_t h=pop32();
        retbool(h&&bit<16&&(m68k_r16(m68k_r32(h)+20)&(1u<<bit)));
    } break;
    case 0xAA2D: { /*SetDeviceAttribute*/
        unsigned enabled=pop16()!=0,bit=pop16(); uint32_t h=pop32();
        if (h&&bit<16) {
            uint32_t addr=m68k_r32(h)+20, flags=m68k_r16(addr), mask=1u<<bit;
            m68k_w16(addr,enabled?flags|mask:flags&~mask);
        }
    } break;

    /* ---- Menu Manager (thin stubs; menu bar not drawn) ---- */
    case 0xA931: /*NewMenu*/ { uint32_t title=pop32(); (void)title; (void)pop16();
        m68k_w32(SP, heap_alloc(64)); } break;
    case 0xA935: /*InsertMenu*/ {
        int before=pop16();uint32_t h=pop32(),p=m68k_r32(h);
        if(p&&menu_count<32){
            // The disabled Edit menu is resource 130 in both applications.
            if((mr_editor_mode||resize_entry==0x240cf2)&&m68k_r16(p)==130)break;
            // Omit Windows from both A-Train menu bars before computing
            // title positions and keyboard shortcuts. The editor keeps Examples.
            if((mr_editor_mode||resize_entry==0x240cf2)&&m68k_r16(p)==132){
                if(!mr_editor_mode)break;
                h=res_get(0x4d454e55u,133);
                if(!h)break;
            }
            int index=menu_count;
            for(int i=0;i<menu_count;i++)if(m68k_r16(menu_data(i))==before){index=i;break;}
            memmove(menus+index+1,menus+index,(menu_count-index)*sizeof *menus);
            menus[index]=h;menu_count++;
        }
    } break;
    /* A title that routes its menus through a script asks for the item's TEXT,
     * not its number: HyperCard turns a choice into `doMenu "Open Stack..."`.
     * Both of these were unimplemented, so the name came back empty and the
     * choice did nothing. The text is read straight out of the MENU resource,
     * which the Resource Manager shim already serves:
     *   id(2) width(2) height(2) procID(2) filler(2) enableFlags(4)
     *   title:Str, then each item Str + icon/key/mark/style(4), 0 terminates. */
    case 0xA949: /*GetMHandle*/ { int16_t id=(int16_t)pop16();
        m68k_w32(SP, res_get(0x4D454E55u /*'MENU'*/, id)); } break;
    case 0xA946: /*GetItem*/ { uint32_t out=pop32(); int item=(int16_t)pop16();
        uint32_t mh=pop32(), p = mh ? m68k_r32(mh) : 0, src=0; int len=0;
        if(p){ uint32_t o = p + 14; o += 1u + m68k_r8(o);   /* past the title */
               for(int i=1; i<=255; i++){ int l = m68k_r8(o);
                   if(!l) break;
                   if(i==item){ src=o+1; len=l; break; }
                   o += 1u + (uint32_t)l + 4u; } }
        if(out){ m68k_w8(out, (uint8_t)len);
                 for(int i=0;i<len;i++) m68k_w8(out+1+i, m68k_r8(src+i)); }
        if(len && getenv("MRTRACE")) fprintf(stderr, "  [menu] item %d text ok\n", item);
    } break;
    case 0xA947: /*SetItem*/   { (void)pop32(); (void)pop16(); (void)pop32(); } break;
    case 0xA934: /*ClearMenuBar*/ menu_count=0;menu_visible=0;break;
    case 0xA937: /*DrawMenuBar*/ menu_visible=1;plat_present();break;
    case 0xA933: /*AppendMenu*/ case 0xA94D: /*AppendResMenu*/ { (void)pop32(); (void)pop32(); } break;
    case 0xA939: /*EnableItem*/ case 0xA93A: /*DisableItem*/ {
        unsigned i=pop16();uint32_t p=m68k_r32(pop32());
        if(p&&i<32){uint32_t flags=m68k_r32(p+10),bit=1u<<i;m68k_w32(p+10,w==0xA939?flags|bit:flags&~bit);}
    } break;
    case 0xA945: /*CheckItem*/ {int check=pop16(),item=pop16();uint32_t p=m68k_r32(pop32()),o=menu_item(p,item);if(o)m68k_w8(o+3+m68k_r8(o),check?0x12:0);} break;
    case 0xA938: /*HiliteMenu*/ case 0xA94C: /*FlashMenuBar*/ (void)pop16(); break;
    /* MenuSelect/MenuKey both answer "which menu item", as menuID<<16|item, or
     * 0 for "nothing chosen". Neither was implemented, so both leaked their
     * arguments *and* left the menu bar inert -- a title whose only route to a
     * document is File > Open has no route at all.
     *
     * MRMENU=<menuID>,<item> makes the choice once: there is no menu to pull
     * down in a headless recomp, and a click in the menu bar is otherwise a
     * click into nothing. For HyperCard 1.2.2, File is menu 2 (or 10 at the
     * higher user levels) and "Open Stack..." is item 2, which lands in
     * Standard File -- answered by MRDOC. */
    case 0xA93D: /*MenuSelect*/ case 0xA93E: /*MenuKey*/ {
        int h=0,v=0,key=0;if(w==0xA93D)pt_unpack(pop32(),&h,&v);else key=pop16();
        static int armed = -1; static uint32_t choice;
        if(armed < 0){ const char *e = getenv("MRMENU"); armed = 0;
            unsigned id, item;
            if(e && sscanf(e, "%u,%u", &id, &item) == 2){
                choice = ((uint32_t)id << 16) | (item & 0xFFFFu); armed = 1; } }
        uint32_t r = 0;
        if(armed == 1){ r = choice; armed = 0;
            fprintf(stderr, "[menu] choosing menu %u item %u\n",
                    (unsigned)(r >> 16), (unsigned)(r & 0xFFFFu)); }
        if(!r)r=w==0xA93D?track_menu(h,v):key_menu(key);
        if(mr_editor_mode){
            // Pass the selection through the original Open Scenario command,
            // including its save prompt. A cancelled open expires here too.
            static char example[16];
            mr_initial_document=NULL;
            if((r>>16)==133&&(r&65535)>=1&&(r&65535)<=(plat_get_modern_houses()?7u:6u)){
                snprintf(example,sizeof example,"Example_%u",r&65535);
                mr_initial_document=example;
                r=(129u<<16)|1u;
            }
        }
#ifdef __APPLE__
        if(!mr_editor_mode&&resize_entry==0x240cf2&&r==((129u<<16)|4u)){
            plat_launch_editor();
            r=0;
        }
#endif
        fprintf(stderr,"[menu] result %u/%u\n",r>>16,r&65535);
        m68k_w32(SP,r); } break;
    case 0xA93C: /*SetMenuBar*/ (void)pop32(); break;
    case 0xA93B: /*GetMenuBar*/ ret32(heap_alloc(4)); break;
    case 0xA948: /*CalcMenuSize*/ (void)pop32(); break;
    /* CountMItems completes the search: a title looking a menu item up by name
     * asks each menu how many items it has and reads them back one by one, so
     * an answer of zero means the item is never found however well GetItem
     * works. HyperCard calls this 24 times resolving one doMenu. */
    case 0xA950: /*CountMItems*/ { uint32_t mh=pop32(), p = mh ? m68k_r32(mh) : 0;
        int n = 0;
        if(p){ uint32_t o = p + 14; o += 1u + m68k_r8(o);      /* past the title */
               while(n < 255){ int l = m68k_r8(o); if(!l) break;
                               n++; o += 1u + (uint32_t)l + 4u; } }
        m68k_w16(SP, (uint16_t)n); } break;
    /* Accepted and discarded, but their arguments must still come off: an
     * unimplemented trap leaves them on the stack, and the leak shows up later
     * as a frame that cannot be unwound. */

    case 0xADC0: /*GetNewMBar*/ { (void)pop16(); ret32(heap_alloc(4)); } break;
    case 0xA9C9: /*SysError*/ (void)pop16(); break;

    /* Pictures and indexed CopyBits use the original resource pixels. */
    case 0xA8F6: { /*DrawPicture*/
        Rect r=rd_rect(pop32()); uint32_t handle=pop32();
        uint32_t data=m68k_r32(handle), length=hsz_get(handle);
        if(data&&length>=14&&length<=M.memsize-data&&m68k_r16(data+10)==0x11&&m68k_r16(data+12)==0x2ff) {
            ClassicColorPicture picture;
            if(classic_color_pict_decode(M.mem+data,length,&picture)) {
                if(getenv("MRGFX")) fprintf(stderr,"[gfx] color DrawPicture %ux%u -> %d,%d,%d,%d\n",picture.width,picture.height,r.top,r.left,r.bottom,r.right);
                qd_color_picture(picture.pixels,picture.width,picture.height,&r);
                int id=0;
                for(int i=0;i<g_nres;i++)if(g_res[i].handle==handle&&!strcmp(g_res[i].type,"PICT")){id=g_res[i].id;break;}
                Rect clip,show;
                qd_get_clip(&clip);
                if(getenv("MR_ART_TRACE"))fprintf(stderr,"[art] id=%d owner=%x dest=%d,%d %dx%d clip=%d,%d %dx%d\n",id,g_cur_port,r.left,r.top,r.right-r.left,r.bottom-r.top,clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top);
                if(id>=256&&id<=258)intro_art=id;
                else if(id&&rect_sect(&r,&clip,&show)){
                    int ox,oy;port_global_origin(&ox,&oy);
                    Rect global=r;rect_offset(&global,ox,oy);rect_offset(&show,ox,oy);
                    int k=0;
                    for(;k<npictures;k++){
                        MRPicture *old=&pictures[k];
                        if(old->owner!=g_cur_port)continue;
                        if(old->visible.left==show.left&&old->visible.top==show.top)break;
                        if(id==149&&old->id==149)break;
                    }
                    if(k<256){
                        if(id==149)show=global;
                        pictures[k]=(MRPicture){g_cur_port,id,global,show};
                        if(k==npictures)npictures++;
                    }
                }
                if(!mr_game_window_visible()&&picture.width==504&&picture.height==347){
                    int x,y;port_global_origin(&x,&y);
                    intro_picture=r;rect_offset(&intro_picture,x,y);intro_picture_valid=1;
                }
                classic_color_pict_dispose(&picture);
            } else fprintf(stderr,"[gfx] unsupported color PICT format\n");
        } else if(data) draw_pict(data,r);
        if(getenv("MRSHOTPICT")) plat_present(); else plat_defer_present();
    } break;
    case 0xA8EC: { /*CopyBits*/
        uint32_t mask=pop32(); unsigned mode=pop16();
        Rect dest=rd_rect(pop32()),source=rd_rect(pop32());
        uint32_t dst=pop32(),src=pop32();
        if(getenv("MRGFX")) {
            static unsigned calls;
            if(calls++<80) fprintf(stderr,"[gfx] CopyBits src=%x dst=%x mode=%x dest=%d,%d,%d,%d\n",
                src,dst,mode,dest.top,dest.left,dest.bottom,dest.right);
        }
        copy_pixel_buffers(src,dst,source,dest,mode,mask);
    } break;

    /* ---- Dialogs / misc ---- */
    /* Alerts are a dialog built from an 'ALRT': boundsRect(8), itemsID(2),
     * stages(2). Draw it and run it modally like any other dialog. */
    case 0xA985: /*Alert*/ case 0xA986: /*StopAlert*/ case 0xA987: /*NoteAlert*/
    case 0xA988: /*CautionAlert*/ {
        (void)pop32();                                  /* filterProc */
        int16_t id = pop16();
        /* MRNODLG: a PROBE, not a fix. Answer an alert with its default item
         * without drawing it. A title that reports a script error on every
         * idle -- HyperCard does, once a handler ends in `pass` it cannot
         * parse -- re-posts the dialog as fast as it is dismissed, and the
         * card underneath can never be seen. This says whether the rest of
         * the picture is right. */
        if(getenv("MRNODLG")){
            fprintf(stderr, "  [nodlg] ALRT %d answered 1\n", id);
            ret16(1); break; }
        uint32_t alrth = res_get(0x414C5254u, id);      /* 'ALRT' */
        uint32_t alrt  = alrth ? m68k_r32(alrth) : 0;
        Rect b; int ditl_id = 0;
        if(alrt){ b = rd_rect(alrt); ditl_id = (int16_t)m68k_r16(alrt+8); }
        else rect_set(&b, 100, 90, 412, 230);
        if(b.right<=b.left || b.bottom<=b.top) rect_set(&b, 100, 90, 412, 230);
        uint32_t ditlh = res_get(0x4449544Cu, ditl_id); /* 'DITL' */
        uint32_t d = make_dialog(0, ditlh ? m68k_r32(ditlh) : 0, &b);
        int hit = d ? dlg_modal(d) : 1;
        if(d){dlg_dispose(d);close_window(d);}
        /* A dialog here is painted straight into the one framebuffer, and
         * nothing puts back what was under it. On real hardware the Window
         * Manager either saves those bits or hands the windows below an
         * update event; with neither, an alert leaves its rectangle stamped
         * over the card for the rest of the run -- which is exactly what was
         * covering HyperCard's card after a script error. Ask for the repaint
         * instead. */
        dlg_expose_behind();
        ret16((uint16_t)hit);
    } break;
    case 0xA895: /*ShutDown*/ M.d[0]=0; break;   /* selector-dispatched; nothing to do */
    case 0xA9F5: /*GetAppParms(VAR apName; VAR apRefNum; VAR apParam)*/ {
        uint32_t ap=pop32(), rn=pop32(), nm=pop32();
        if(nm){ const char *n=app_name(); int l=(int)strlen(n); if(l>31)l=31;
                m68k_w8(nm,(uint8_t)l);
                for(int i=0;i<l;i++) m68k_w8(nm+1+i,(uint8_t)n[i]); }
        if(rn) m68k_w16(rn,1);                  /* the app's own resource file */
        if(ap) m68k_w32(ap, 0);                 /* no Finder startup document */
    } break;
    /* ---- File Manager (files.c) ----
     * Register-based: A0 is the parameter block, D0 the result. Handled in
     * their own module because a title's documents are served from its media,
     * not from the resource fork this file already owns. */
    case 0xA000: case 0xA200: /*Open / HOpen*/
    case 0xA00A: case 0xA20A: /*OpenRF / HOpenRF*/
    case 0xA002: /*Read*/     case 0xA001: /*Close*/
    case 0xA003: /*Write*/    case 0xA011: /*GetEOF*/   case 0xA012: /*SetEOF*/
    case 0xA018: /*GetFPos*/  case 0xA044: /*SetFPos*/
    case 0xA00C: case 0xA20C: /*GetFileInfo / HGetFileInfo*/
    case 0xA00D: /*SetFileInfo*/ case 0xA008: /*Create*/ case 0xA009: /*Delete*/
    case 0xA010: /*Allocate*/ case 0xA013: /*FlushVol*/ case 0xA014: /*GetVol*/
    case 0xA015: /*SetVol*/   case 0xA017: /*Eject*/    case 0xA035: /*OffLine*/
        if(!fs_trap(w)) M.d[0]=(uint32_t)(-43);
        break;
    case 0xA060: case 0xA260: /*FSDispatch / HFSDispatch*/
        fs_dispatch(w); break;

    /* ---- Standard File (Pack3) ----
     * When a title cannot find a document it asks the user, and with no answer
     * it asks forever -- HyperCard spins here once its search for the Home
     * stack comes up short. There is no file dialog to put up in a headless
     * recomp, so the answer comes from MRDOC, which names the document to open;
     * without it the reply is "cancelled", which is also a real answer.
     *
     * SFReply: good(1), copy(1), fType(4), vRefNum(2), version(2), fName(Str255).
     * Auto-pop: the glue pops its own return address, pushes the selector
     * under it and traps, so the address comes off first and goes back on at
     * the end -- for the m68k_rts the lifter emits after an auto-pop trap. */
    case 0xA8FD: { /* Print Manager glue */
        uint32_t selector=pop32();
        switch(selector){
        case 0xc8000000:case 0xd0000000:break; /* PrOpen/PrClose */
        case 0xba000000:ret16(0);break;
        case 0x20040480: {uint32_t h=pop32(),p=m68k_r32(h);if(p&&hsz_get(h)>=120)memset(M.mem+p,0,120);} break;
        case 0x52040498:(void)pop32();retbool(0);break;
        case 0x2a040484:(void)pop32();retbool(plat_page_setup());break;
        case 0x32040488:{
            (void)pop32();
            Rect b={0,0,QD_H,QD_W};
            for(int i=0;i<g_nwins;i++)if(g_win_proc[i]==8&&m68k_r8(g_wins[i]+110)){b=g_win_bounds[i];b.right-=16;b.bottom-=16;break;}
            int width=b.right-b.left,height=b.bottom-b.top;
            if(width>0&&height>0){
                uint32_t *pixels=malloc((size_t)width*height*sizeof *pixels);
                if(pixels){for(int y=0;y<height;y++)for(int x=0;x<width;x++)pixels[y*width+x]=mr_color_screen_argb(b.left+x,b.top+y);
                    plat_print_map(pixels,width,height);free(pixels);}
            }
            retbool(0); /* native print job completed or cancelled */
        } break;
        default:fprintf(stderr,"Print Manager selector %08x unimplemented\n",selector);exit(71);
        }
    } break;
    case 0xA9E7: /*Pack0 -- List Manager*/ if(!list_trap())exit(71);break;
    case 0xA9EA: { /*Pack3 -- Standard File*/
        uint32_t ra=0;
        if(m68k_r16(SP)>4)ra=pop32();
        int16_t sel=(int16_t)pop16();
        uint32_t reply=0,suggestion=0;
        switch(sel){
        case 2: /*SFGetFile(where,prompt,filter,numTypes,typeList,hook,reply)*/
            reply=pop32(); (void)pop32(); (void)pop32(); (void)pop16();
            (void)pop32(); (void)pop32(); (void)pop32(); break;
        case 4:
            /* SFPGetFile(where, prompt, fileFilter, numTypes, typeList,
             * dlgHook, VAR reply, dlgID, filterProc) -- nine arguments, 32
             * bytes. `reply` is the THIRD thing off the stack, not the first:
             * dlgID and filterProc come after it. Taking the first pop as the
             * reply handed back filterProc, which is nil, so the answer was
             * written to address 0 and the caller saw an untouched record --
             * i.e. "cancelled" -- however well MRDOC named the document. The
             * old sequence also popped 30 bytes rather than 32. */
            (void)pop32();                  /* filterProc */
            (void)pop16();                  /* dlgID      */
            reply=pop32();                  /* VAR reply  */
            (void)pop32();                  /* dlgHook    */
            (void)pop32();                  /* typeList   */
            (void)pop16();                  /* numTypes   */
            (void)pop32();                  /* fileFilter */
            (void)pop32();                  /* prompt     */
            (void)pop32();                  /* where      */
            break;
        case 1: /*SFPutFile*/
            reply=pop32();(void)pop32();suggestion=pop32();(void)pop32();(void)pop32();break;
        case 3: /*SFPPutFile*/
            reply=pop32(); (void)pop32(); (void)pop32(); (void)pop32();
            (void)pop32(); (void)pop32(); (void)pop32(); break;
        default: break;
        }
        char path[512]={0},name[64]={0},suggested[256]={0};
        int save=sel==1||sel==3;
        if(suggestion){unsigned length=m68k_r8(suggestion);memcpy(suggested,M.mem+suggestion+1,length);}
        const char *test=getenv(save?"MR_SAVE_PATH":"MR_OPEN_PATH");
        // A pending editor template applies to precisely one Open request.
        int give=0;
        if(!save&&(sel==2||sel==4)&&mr_initial_document){
            snprintf(name,sizeof name,"%s",mr_initial_document);
            mr_initial_document=NULL;
            give=1;
        }else{
            if(test)snprintf(path,sizeof path,"%s",test);
            else if(sel>=1&&sel<=4)plat_choose_document(save,suggested,path,sizeof path);
            give=path[0]&&fs_select_document(path,save,name);
        }
        if(reply){
            m68k_w8(reply,give);m68k_w8(reply+1,0);m68k_w32(reply+2,0x41547246u);
            m68k_w16(reply+6,-1);m68k_w16(reply+8,0);
            unsigned l=give?strlen(name):0;m68k_w8(reply+10,l);
            for(unsigned i=0;i<l;i++)m68k_w8(reply+11+i,name[i]);
        }
        if(getenv("MRFILE"))fprintf(stderr,"[File] StandardFile selector %d reply=%06x -> %s\n",sel,reply,give?name:"cancelled");
        if(ra){SP-=4;m68k_w32(SP,ra);}
    } break;

    /* ---- Resource Manager (serve the app's own resources) ---- */
    case 0xA9A0: /*GetResource*/ case 0xA81F: /*Get1Resource*/ {
        int16_t id=pop16(); uint32_t ty=pop32();
        /* MRPARSE: HyperTalk's syntax errors are STR# 1002. Probing here rather
         * than at the ParamText that finally shows the text puts us ~8 frames
         * closer to the parser, where its cursor is still on the stack. */
        if(getenv("MRPARSE") && ty==0x53545223u && id==1002) mr_text_probe("STR#1002");
        m68k_w32(SP, res_get(ty,id)); } break;
    /* GetNamedResource(theType, name): Handle. Externals -- XFCN and XCMD --
     * are only ever found this way, and a stub that answers NULL tells a title
     * that none of them exist. HyperCard then reads `accUpdate( 4, ... )` as a
     * variable rather than a call, stops dead at the '(' and reports
     * "Can't understand arguments to command put". Case-insensitive, like the
     * real Resource Manager; current file first, then the application's. */
    case 0xA9A1: /*GetNamedResource*/ case 0xA820: { /*Get1NamedResource*/
        uint32_t nm = pop32(), ty = pop32();
        int one = (w == 0xA820);
        char want[5]; type4(ty, want);
        int nlen = nm ? (int)m68k_r8(nm) : 0;
        uint32_t found = 0;
        for(int pass = 0; pass < 2 && !found; pass++){
            int wantfile = pass == 0 ? g_curres : 1;
            if(pass == 1 && (one || g_curres == 1)) break;
            for(int i = 0; i < g_nres && !found; i++){
                Res *r = &g_res[i];
                if(r->file != wantfile || !r->name || r->namelen != nlen) continue;
                if(strcmp(r->type, want) != 0) continue;
                int same = 1;
                for(int k = 0; k < nlen; k++){
                    int a = r->name[k], b = (int)m68k_r8(nm + 1 + k);
                    if(a >= 'A' && a <= 'Z') a += 32;
                    if(b >= 'A' && b <= 'Z') b += 32;
                    if(a != b){ same = 0; break; } }
                if(same) found = res_get_named(r);
            }
        }
        if(getenv("MRTRACE")) fprintf(stderr, "  named '%s' %.*s -> %06x\n",
            want, nlen, nlen ? (const char *)(M.mem + nm + 1) : "", found);
        m68k_w32(SP, found);
    } break;
    case 0xA9BC: /*GetPicture*/ { int16_t id=pop16(); m68k_w32(SP, res_get(0x50494354u,id)); } break; /*'PICT'*/
    case 0xA9BF: /*GetRMenu/GetMenu*/ { int16_t id=pop16(); m68k_w32(SP, res_get(0x4D454E55u,id)); } break; /*'MENU'*/
    case 0xA9BA: /*GetString*/ { int16_t id=pop16(); m68k_w32(SP, res_get(0x53545220u,id)); } break; /*'STR '*/
    case 0xA9A5: /*SizeRsrc*/ { uint32_t h=pop32(); uint32_t sz=0;
        for(int i=0;i<g_nres;i++) if(g_res[i].handle==h){ sz=g_res[i].len; break; } ret32(sz); } break;

    /* Resource enumeration. HyperCard walks its own resources by index at
     * startup and stops if it cannot; these are cheap because the table the
     * Resource Manager already serves is the answer. Index is 1-based. */
    case 0xA99D: /*GetIndResource*/ case 0xA80E: { /*Get1IxResource*/
        int16_t ix=pop16(); uint32_t ty=pop32();
        char want[5]; type4(ty,want);
        Res *r = res_chain_nth(want, ix, w == 0xA80E);
        uint32_t h = r ? res_get_named(r) : 0;
        if(getenv("MRTRACE")) fprintf(stderr, "  ind '%s' %d -> %06x (file %d)\n",
                                      want, ix, h, r ? r->file : 0);
        m68k_w32(SP, h); } break;
    case 0xA99E: /*CountTypes*/ case 0xA81C: { /*Count1Types*/
        int n=0;
        for(int i=0;i<g_nres;i++){ int seen=0;
            for(int j=0;j<i;j++) if(strcmp(g_res[i].type,g_res[j].type)==0){ seen=1; break; }
            if(!seen) n++; }
        ret16((uint16_t)n); } break;
    case 0xA99F: /*GetIndType*/ case 0xA80F: { /*Get1IxType*/
        int16_t ix=pop16(); uint32_t tp=pop32(); int n=0;
        for(int i=0;i<g_nres;i++){ int seen=0;
            for(int j=0;j<i;j++) if(strcmp(g_res[i].type,g_res[j].type)==0){ seen=1; break; }
            if(seen) continue;
            if(++n==ix && tp){ const char *t=g_res[i].type;
                for(int k=0;k<4;k++) m68k_w8(tp+k, t[k]?(uint8_t)t[k]:' '); break; } }
        } break;
    /* GetResInfo(theResource; VAR theID; VAR theType; VAR name). The name now
     * comes from the resource fork's name list, which parse_resfork reads. A
     * title that enumerates a type and matches on the name -- how externals
     * are found -- gets nowhere against an empty Str255. */
    case 0xA9A8: { /*GetResInfo*/
        uint32_t nm=pop32(), tp=pop32(), idp=pop32(), h=pop32(); int found=0;
        for(int i=0;i<g_nres;i++) if(g_res[i].handle==h && h){ found=1;
            if(idp) m68k_w16(idp,(uint16_t)g_res[i].id);
            if(tp){ const char *t=g_res[i].type;
                for(int k=0;k<4;k++) m68k_w8(tp+k, t[k]?(uint8_t)t[k]:' '); }
            if(nm){ int L=g_res[i].namelen; if(L>255) L=255;
                m68k_w8(nm, (uint8_t)L);
                for(int k=0;k<L;k++) m68k_w8(nm+1+k, g_res[i].name[k]); }
            if(getenv("MRTRACE")) fprintf(stderr, "  resinfo %s %d '%.*s'\n",
                g_res[i].type, g_res[i].id, g_res[i].namelen,
                g_res[i].name ? (const char *)g_res[i].name : "");
            break; }
        if(nm && !found) m68k_w8(nm,0); } break;
    case 0xA9A9: /*SetResInfo*/ (void)pop32(); (void)pop32(); (void)pop16(); break;
    case 0xA9A2: /*LoadResource*/ (void)pop32(); break;  /* already in memory */
    case 0xA99C: /*CountResources*/ case 0xA80D: { /*Count1Resources*/
        uint32_t ty=pop32(); char want[5]; type4(ty,want);
        ret16((uint16_t)res_chain_count(want, w == 0xA80D)); } break;
    case 0xA9C8: /*SysBeep*/ (void)pop16(); break;      /* no audio path yet */
    case 0xA866: /*StuffHex*/ {                          /* StuffHex(ptr, Str255) */
        uint32_t sp2=pop32(), dst=pop32();
        int n = sp2 ? (int)m68k_r8(sp2) : 0;
        for(int i=0;i+1<n;i+=2){
            int hi=m68k_r8(sp2+1+i), lo=m68k_r8(sp2+2+i), v=0;
            for(int k=0;k<2;k++){
                int c = k ? lo : hi;
                c = (c>='0'&&c<='9') ? c-'0'
                  : (c>='A'&&c<='F') ? c-'A'+10
                  : (c>='a'&&c<='f') ? c-'a'+10 : 0;
                v = (v<<4)|c;
            }
            m68k_w8(dst + i/2, v);
        } } break;
    /* ---- Toolbox Utilities: the handle copiers ----
     * Register-based, like the Memory Manager: a title that asks for one of
     * these and gets nothing reads garbage out of A0 and concludes it is out of
     * memory, which is exactly the dialog HyperCard was putting up. */
    case 0xA9E3: /*PtrToHand -- A0 = src, D0 = size; returns A0 = new handle*/ {
        uint32_t src=M.a[0], n=M.d[0];
        uint32_t np=heap_alloc(n?n:4), nh=heap_alloc(4);
        if(!nh||!np){ M.a[0]=0; M.d[0]=(uint32_t)-108; break; }
        for(uint32_t i=0;i<n;i++) m68k_w8(np+i, m68k_r8(src+i));
        m68k_w32(nh,np); hsz_set(nh,n);
        M.a[0]=nh; M.d[0]=0; } break;
    case 0xA9E2: /*PtrToXHand -- A0 = src, A1 = existing handle, D0 = size*/ {
        uint32_t src=M.a[0], h=M.a[1], n=M.d[0];
        if(!h){ M.d[0]=(uint32_t)-109; break; }
        uint32_t np=heap_alloc(n?n:4);
        if(!np){ M.d[0]=(uint32_t)-108; break; }
        for(uint32_t i=0;i<n;i++) m68k_w8(np+i, m68k_r8(src+i));
        m68k_w32(h,np); hsz_set(h,n);
        M.a[0]=h; M.d[0]=0; } break;
    case 0xA9EF: /*PtrAndHand -- append D0 bytes at A0 to the handle in A1*/ {
        uint32_t src=M.a[0], h=M.a[1], n=M.d[0];
        if(!h){ M.d[0]=(uint32_t)-109; break; }
        uint32_t have=hsz_get(h), op=m68k_r32(h);
        uint32_t np=heap_alloc(have+n?have+n:4);
        if(!np){ M.d[0]=(uint32_t)-108; break; }
        for(uint32_t i=0;i<have;i++) m68k_w8(np+i, m68k_r8(op+i));
        for(uint32_t i=0;i<n;i++)    m68k_w8(np+have+i, m68k_r8(src+i));
        m68k_w32(h,np); hsz_set(h,have+n);
        M.a[0]=h; M.d[0]=0; } break;
    case 0xA9E4: /*HandAndHand -- append the handle in A0 to the one in A1*/ {
        uint32_t sh=M.a[0], h=M.a[1];
        if(!sh||!h){ M.d[0]=(uint32_t)-109; break; }
        uint32_t n=hsz_get(sh), src=m68k_r32(sh);
        uint32_t have=hsz_get(h), op=m68k_r32(h);
        uint32_t np=heap_alloc(have+n?have+n:4);
        if(!np){ M.d[0]=(uint32_t)-108; break; }
        for(uint32_t i=0;i<have;i++) m68k_w8(np+i, m68k_r8(op+i));
        for(uint32_t i=0;i<n;i++)    m68k_w8(np+have+i, m68k_r8(src+i));
        m68k_w32(h,np); hsz_set(h,have+n);
        M.a[0]=h; M.d[0]=0; } break;

    case 0xA9E1: /*HandToHand*/ {                        /* A0 = handle, in and out */
        uint32_t h=M.a[0];
        if(!h){ M.d[0]=(uint32_t)-109; break; }
        uint32_t sz=hsz_get(h), src=m68k_r32(h);
        uint32_t np=heap_alloc(sz?sz:4), nh=heap_alloc(4);
        if(!nh||!np){ M.d[0]=(uint32_t)-108; break; }
        for(uint32_t i=0;i<sz;i++) m68k_w8(np+i, m68k_r8(src+i));
        m68k_w32(nh,np); hsz_set(nh,sz);
        M.a[0]=nh; M.d[0]=0; } break;
    case 0xA9AF: /*ResError*/ ret16((uint16_t)resource_error); M.d[0]=(uint32_t)(int32_t)resource_error; break;
    case 0xA994: /*CurResFile*/ ret16((uint16_t)res_cur_file()); break;
    case 0xA997: /*OpenResFile*/ { uint32_t nm=pop32(); ret16((uint16_t)fs_open_resfork(nm)); } break;
    case 0xA998: /*UseResFile*/ res_use_file((int16_t)pop16()); break;
    /* OpenRFPerm(fileName, vRefNum, permission): INTEGER. A document's own
     * resource fork. Left unimplemented this does not merely return nothing --
     * it leaves three arguments on the Pascal stack. */
    case 0xA9C4: { /*OpenRFPerm*/
        (void)pop16(); (void)pop16(); uint32_t nm=pop32();
        ret16((uint16_t)fs_open_resfork(nm)); } break;
    /* $A99A is CloseResFile(refNum: INTEGER), $A99B is SetResLoad(load:
     * BOOLEAN). These were swapped, and CloseResFile was popping a longword,
     * eating two bytes of its caller's frame. ponytail: ResLoad is accepted
     * and ignored -- res_get always loads, which a caller cannot tell apart
     * unless it inspects the master pointer before calling LoadResource. */
    case 0xA9B1: /*CreateResFile*/ resource_error=fs_create_resfork(pop32());break;
    case 0xA999: /*UpdateResFile*/ resource_error=write_resource_file((int16_t)pop16());break;
    case 0xA99A: /*CloseResFile*/ {int ref=(int16_t)pop16();resource_error=write_resource_file(ref);fs_close_resfork(ref);} break;
    case 0xA99B: /*SetResLoad*/  (void)pop16(); break;
    case 0xA992: /*DetachResource*/ case 0xA9A3: /*ReleaseResource*/ case 0xA9A4: /*LoadResource*/
        (void)pop32(); break;
    case 0xA9AB: /*AddResource*/ {uint32_t name=pop32();int id=(int16_t)pop16();uint32_t type=pop32(),h=pop32();add_guest_resource(h,type,id,name);} break;

    /* ---- Memory Manager (register-based) ---- */
    case 0xA11E: /*NewPtr (and Clear/Sys variants)*/
        { uint32_t want=M.d[0]; M.a[0]=heap_alloc(want?want:16); M.d[0]=M.a[0]?0:-108;
          if(getenv("MRHEAP")) fprintf(stderr,"  NewPtr %u -> %06x  (slot %06x)\n",
              (unsigned)want, (unsigned)M.a[0], (unsigned)SP); } break;
    case 0xA122: /*NewHandle (and Clear/Sys variants)*/
        { uint32_t sz=M.d[0]; uint32_t p=heap_alloc(sz?sz:16); uint32_t hh=heap_alloc(4);
        if(hh){ m68k_w32(hh,p); hsz_set(hh,sz); } M.a[0]=hh; M.d[0]=hh?0:-108; } break;
    case 0xA166: /*NewEmptyHandle*/ { uint32_t hh=heap_alloc(4);
        if(hh){ m68k_w32(hh,0); hsz_set(hh,0); } M.a[0]=hh; M.d[0]=hh?0:-108; } break;
    case 0xA01F: /*DisposePtr*/ case 0xA023: /*DisposeHandle*/ M.d[0]=0; break;
    case 0xA02E: /*BlockMove*/ { uint32_t src=M.a[0],dst=M.a[1],n=M.d[0];
        /* Bounds-checked like every other guest access. Indexing M.mem directly
         * reads and writes *outside* the guest's address space when a pointer
         * is stale, corrupting the host's own heap -- which then shows up as
         * damage anywhere at all, with nothing to connect it back to here.
         * Overlapping moves must also work: BlockMove is memmove, not memcpy. */
        if(src < dst && dst - src < n)
            for(uint32_t i=n; i-- > 0; ) m68k_w8(dst+i, m68k_r8(src+i));
        else
            for(uint32_t i=0;i<n;i++) m68k_w8(dst+i, m68k_r8(src+i));
        M.d[0]=0; } break;
    case 0xA029: /*HLock*/ case 0xA02A: /*HUnlock*/ case 0xA02B: /*EmptyHandle*/
    case 0xA049: /*HPurge*/ case 0xA04A: /*HNoPurge*/ case 0xA04B: /*SetGrowZone*/
    case 0xA04C: /*CompactMem*/ case 0xA064: /*MoveHHi*/ case 0xA069: /*HGetState*/
    case 0xA06A: /*HSetState*/ break;


    /* ---- QuickDraw regions (bounding-box model; see rgn_* above) ---- */
    case 0xA8D8: /*NewRgn*/ ret32(rgn_alloc()); break;
    case 0xA8D9: /*DisposeRgn*/ (void)pop32(); break;
    case 0xA8DC: /*CopyRgn*/ { uint32_t d=pop32(),s2=pop32(); Rect r=rgn_get(s2); rgn_put(d,&r); } break;
    case 0xA8DD: /*SetEmptyRgn*/ { uint32_t h=pop32(); Rect z={0,0,0,0}; rgn_put(h,&z); } break;
    case 0xA8DE: /*SetRectRgn*/ { int16_t b=pop16(),rt=pop16(),t=pop16(),l=pop16(); uint32_t h=pop32();
        Rect r; rect_set(&r,l,t,rt,b); rgn_put(h,&r); } break;
    case 0xA8DF: /*RectRgn*/ { uint32_t rp=pop32(),h=pop32(); Rect r=rd_rect(rp); rgn_put(h,&r); } break;
    case 0xA8E0: /*OffsetRgn*/ { int16_t dv=pop16(),dh=pop16(); uint32_t h=pop32();
        Rect r=rgn_get(h); rect_offset(&r,dh,dv); rgn_put(h,&r); } break;
    case 0xA8E1: /*InsetRgn*/ { int16_t dv=pop16(),dh=pop16(); uint32_t h=pop32();
        Rect r=rgn_get(h); rect_inset(&r,dh,dv); rgn_put(h,&r); } break;
    case 0xA8E4: /*SectRgn*/ { uint32_t d=pop32(),b=pop32(),a=pop32();
        Rect ra=rgn_get(a),rb=rgn_get(b),o; if(!rect_sect(&ra,&rb,&o)) rect_set(&o,0,0,0,0);
        rgn_put(d,&o); } break;
    case 0xA8E5: /*UnionRgn*/ { uint32_t d=pop32(),b=pop32(),a=pop32();
        Rect ra=rgn_get(a),rb=rgn_get(b),o; int ea=rect_empty(&ra),eb=rect_empty(&rb);
        if(ea&&eb) rect_set(&o,0,0,0,0); else if(ea) o=rb; else if(eb) o=ra;
        else rect_union(&ra,&rb,&o);
        rgn_put(d,&o); } break;
    case 0xA8E6: /*DiffRgn*/ { uint32_t d=pop32(),b=pop32(),a=pop32();
        Rect ra=rgn_get(a),rb=rgn_get(b),o;
        /* only a full cover is exact in the bbox model; otherwise keep a */
        if(rect_covers(&rb,&ra)) rect_set(&o,0,0,0,0); else o=ra;
        rgn_put(d,&o); } break;
    case 0xA8E7: /*XOrRgn*/ { uint32_t d=pop32(),b=pop32(),a=pop32();
        Rect ra=rgn_get(a),rb=rgn_get(b),o; rect_union(&ra,&rb,&o); rgn_put(d,&o); } break;
    case 0xA8E2: /*EmptyRgn*/ { Rect r=rgn_get(pop32()); retbool(rect_empty(&r)); } break;
    case 0xA8E3: /*EqualRgn*/ { uint32_t b=pop32(),a=pop32(); Rect ra=rgn_get(a),rb=rgn_get(b);
        retbool(ra.top==rb.top&&ra.left==rb.left&&ra.bottom==rb.bottom&&ra.right==rb.right); } break;
    case 0xA8E8: /*PtInRgn*/ { uint32_t h=pop32(),pt=pop32(); int ph,pv; pt_unpack(pt,&ph,&pv);
        Rect r=rgn_get(h); retbool(pt_in_rect(ph,pv,&r)); } break;
    case 0xA8E9: /*RectInRgn*/ { uint32_t h=pop32(),rp=pop32();
        Rect a=rd_rect(rp),b=rgn_get(h),o; retbool(rect_sect(&a,&b,&o)); } break;
    case 0xA8D2: /*FrameRgn*/ { Rect r=rgn_get(pop32()); qd_frame_rect(&r); } break;
    case 0xA8D3: /*PaintRgn*/ { Rect r=rgn_get(pop32()); qd_paint_rect(&r); } break;
    case 0xA8D4: /*EraseRgn*/ { Rect r=rgn_get(pop32()); qd_erase_rect(&r); } break;
    case 0xA8D5: /*InverRgn*/ { Rect r=rgn_get(pop32()); qd_invert_rect(&r); } break;
    case 0xA8D6: /*FillRgn*/ { (void)pop32(); Rect r=rgn_get(pop32()); qd_fill_rect(&r,1); } break;
    case 0xA879: /*SetClip*/ { Rect r=rgn_get(pop32()); qd_set_clip(&r); port_set_clip(&r);
        if(getenv("MRGFX")) fprintf(stderr,"[gfx] SetClip %d,%d,%d,%d\n",r.top,r.left,r.bottom,r.right); } break;
    case 0xA87A: /*GetClip*/ { uint32_t h=pop32(); Rect r; qd_get_clip(&r); rgn_put(h,&r); } break;
    case 0xA8DA: /*OpenRgn*/ break;   /* region recording: the clip stands in */
    case 0xA8DB: /*CloseRgn*/ { uint32_t h=pop32(); Rect r; qd_get_clip(&r); rgn_put(h,&r); } break;

    /* ---- Dialog Manager ---- */
    case 0xA97C: /*GetNewDialog*/ {
        (void)pop32();                              /* behind */
        uint32_t dstor=pop32(); int16_t id=pop16();
        uint32_t dlogh=res_get(0x444C4F47u,id);     /* 'DLOG' */
        uint32_t dlog=dlogh?m68k_r32(dlogh):0;
        Rect bounds; int ditl_id=0;
        /* DLOG: boundsRect(8), procID(2), visible(2), goAwayFlag(2), refCon(4),
         * itemsID(2) at 18, then the title as a Str255. Reading the id at 20
         * lands on the title's length byte and first character instead -- for
         * HyperCard's "Error" dialog that reads as item list 1349, which does
         * not exist, so the dialog comes up empty. */
        if(dlog){ bounds=rd_rect(dlog); ditl_id=(int16_t)m68k_r16(dlog+18); }
        else rect_set(&bounds,100,80,412,262);
        uint32_t ditlh=res_get(0x4449544Cu,ditl_id); /* 'DITL' */
        ret32(make_dialog(dstor, ditlh?m68k_r32(ditlh):0, &bounds));
    } break;
    case 0xAA4B: /*NewColorDialog*/
    case 0xA97D: /*NewDialog*/ {
        uint32_t items=pop32(); (void)pop32(); (void)pop16();   /* refCon, goAwayFlag */
        (void)pop32(); (void)pop16(); (void)pop16(); (void)pop32(); /* behind, procID, visible, title */
        uint32_t bp=pop32(), dstor=pop32();
        Rect b; if(bp) b=rd_rect(bp); else rect_set(&b,100,80,412,262);
        uint32_t dialog=make_dialog(dstor, items?m68k_r32(items):0, &b);
        if(dialog&&w==0xAA4B) {open_color_port(dialog);position_color_window(dialog,&b);m68k_w8(dialog+110,1);repair_window_list();g_front_win=dialog;}
        ret32(dialog);
    } break;
    case 0xA982: /*CloseDialog*/ case 0xA983: /*DisposeDialog*/ { uint32_t d=pop32(); dlg_dispose(d);close_window(d);
    } break;
    case 0xA981: /*DrawDialog*/ case 0xA978: /*UpdtDialog*/ { uint32_t d=pop32();
        if(w==0xA978) (void)pop32();               /* UpdtDialog also takes updateRgn */
        dlg_draw(d); } break;
    case 0xA991: /*ModalDialog*/ {
        uint32_t ihp=pop32(),filter=pop32();
        if(filter&&ihp)run_modal_filter(filter,ihp);
        else {int hit=dlg_modal(g_front_dlg);if(ihp)m68k_w16(ihp,hit);}
        if(ihp)plat_preference_hit(g_front_dlg,m68k_r16(ihp));
    } break;
    case 0xA98D: /*GetDialogItem*/ {
        uint32_t bp=pop32(), hp=pop32(), tp=pop32(); int16_t n=pop16(); uint32_t d=pop32();
        int ty=0; uint32_t hh=0; Rect box={0,0,0,0};
        dlg_get_item(d,n,&ty,&hh,&box);
        if(tp) m68k_w16(tp,ty); if(hp) m68k_w32(hp,hh); if(bp) wr_rect(bp,&box);
    } break;
    case 0xA98E: /*SetDialogItem*/ {
        uint32_t bp=pop32(); (void)pop32(); (void)pop16(); int16_t n=pop16(); uint32_t d=pop32();
        if(bp){ Rect b=rd_rect(bp); dlg_set_item_rect(d,n,&b); }
    } break;
    case 0xA990: /*GetDialogItemText*/ { uint32_t out=pop32(), h=pop32(); dlg_get_text_h(h,out); } break;
    case 0xA98F: /*SetDialogItemText*/ { uint32_t str=pop32(), h=pop32(); dlg_set_text_h(h,str); } break;
    case 0xA827: /*HideDialogItem*/ { int16_t n=pop16(); uint32_t d=pop32(); dlg_hide_item(d,n,1); } break;
    case 0xA828: /*ShowDialogItem*/ { int16_t n=pop16(); uint32_t d=pop32(); dlg_hide_item(d,n,0); } break;
    case 0xA98B: /*ParamText*/ { m68k_find_probe("paramtext");
        uint32_t p3=pop32(),p2=pop32(),p1=pop32(),p0=pop32();
        /* ^0-^3 are what an alert actually says. A title that reports an error
         * by number puts the number here, so this is often the only place the
         * program tells you what went wrong. */
        if(getenv("MRTRACE")){
            uint32_t ps[4]={p0,p1,p2,p3};
            for(int k=0;k<4;k++){ if(!ps[k]) continue; int l=m68k_r8(ps[k]); if(!l) continue;
                fprintf(stderr,"  ParamText ^%d = \"", k);
                for(int i=0;i<l&&i<80;i++) fputc((int)m68k_r8(ps[k]+1+i), stderr);
                fprintf(stderr,"\"\n"); } }
        /* MRPARSE: a HyperTalk syntax error arrives here as text, and the
         * parser's position is still live in the registers. Find the script in
         * guest memory, then report every register pointing into it -- that
         * turns "Can't understand what's after end" into an exact line. */
        if(getenv("MRPARSE")) mr_text_probe("ParamText");
        dlg_param_text(p0,p1,p2,p3); } break;
    case 0xA984: /*FindDialogItem*/ { uint32_t pt=pop32(), d=pop32(); int ph,pv;
        pt_unpack(pt,&ph,&pv); ret16((uint16_t)(int16_t)dlg_find_item(d,ph,pv)); } break;
    case 0xA97F: /*IsDialogEvent*/ {uint32_t ev=pop32();int what=m68k_r16(ev);
        retbool(g_front_dlg&&(what==1||what==3||what==5||what==6||what==8));} break;
    case 0xA980: /*DialogSelect*/ {
        uint32_t ip=pop32(),dp=pop32(),ev=pop32(),dialog=g_front_dlg;
        int what=m68k_r16(ev),hit=0;
        if(dialog&&what==1){
            int h=(int16_t)m68k_r16(ev+12),v=(int16_t)m68k_r16(ev+10);
            int i=dlg_find_item(dialog,h,v),type=0;uint32_t handle=0;Rect box;
            if(i>=0&&dlg_get_item(dialog,i+1,&type,&handle,&box)&&!(type&128)&&
               (type&127)>=4&&(type&127)<=7)hit=i+1;
        }else if(dialog&&(what==3||what==5)&&(m68k_r32(ev+2)&255)==13)hit=1;
        else if(dialog&&what==6&&m68k_r32(ev+2)==dialog)dlg_draw(dialog);
        if(dp)m68k_w32(dp,dialog);if(ip)m68k_w16(ip,hit);
        if(hit)plat_preference_hit(dialog,hit);
        retbool(hit!=0);
    } break;
    case 0xA989: { /*CouldAlert: preload the alert and its item list*/
        int16_t id=(int16_t)pop16();
        uint32_t h=res_get(0x414c5254u,id);
        if(h) {
            uint32_t resource=m68k_r32(h);
            int16_t items=(int16_t)m68k_r16(resource+8);
            (void)res_get(0x4449544cu,items);
        }
    } break;
    case 0xA98A: /*FreeAlert*/ (void)pop16(); break;
    case 0xA979: /*CouldDialog*/ case 0xA97A: /*FreeDialog*/ (void)pop16(); break;

    /* ---- Control Manager ---- */
    case 0xA954: /*NewControl*/ {
        uint32_t refcon=pop32(); int proc=(int16_t)pop16(),max=(int16_t)pop16();
        int min=(int16_t)pop16(),value=(int16_t)pop16(),vis=pop16()!=0;
        uint32_t title=pop32(),bp=pop32(),owner=pop32();
        uint8_t t[256]; int tl=title?(int)m68k_r8(title):0;
        t[0]=(uint8_t)tl; for(int i=0;i<tl;i++) t[i+1]=m68k_r8(title+1+i);
        Rect b=bp?rd_rect(bp):(Rect){0,0,0,0};
        uint32_t h=new_handle_data(300),c=m68k_r32(h);
        ctl_new(owner,&b,t,vis,value,min,max,c);
        if(c) {
            m68k_w32(c+36,refcon);add_scrollbar(c,proc);
            m68k_w32(c+24,res_get(0x43444546u,proc>>4));
            if(owner){m68k_w32(c,m68k_r32(owner+140));m68k_w32(owner+140,h);}
        }
        ret32(h);
    } break;
    case 0xA9BE: /*GetNewControl*/ {
        uint32_t owner=pop32(); int16_t id=(int16_t)pop16();
        uint32_t resource=res_get(0x434e544cu,id),p=m68k_r32(resource);
        uint32_t h=p?new_handle_data(300):0,c=m68k_r32(h);
        if(c){
            Rect b=rd_rect(p);
            uint8_t title[256];unsigned n=m68k_r8(p+22);title[0]=n;
            for(unsigned i=0;i<n;i++)title[i+1]=m68k_r8(p+23+i);
            ctl_new(owner,&b,title,m68k_r8(p+10),m68k_r16(p+8),m68k_r16(p+14),m68k_r16(p+12),c);
            m68k_w32(c+36,m68k_r32(p+18));add_scrollbar(c,m68k_r16(p+16));
            m68k_w32(c+24,res_get(0x43444546u,m68k_r16(p+16)>>4));
            if(owner){m68k_w32(c,m68k_r32(owner+140));m68k_w32(owner+140,h);}
        }
        ret32(h);
    } break;
    case 0xA955: /*DisposeControl*/ {
        uint32_t h=pop32(),c=m68k_r32(h),owner=c?m68k_r32(c+4):0;
        if(c==speed_control_record){sync_speed_control(c);speed_control_record=0;}
        forget_scrollbar(c);
        if(owner) {
            uint32_t link=owner+140;
            while(m68k_r32(link)&&m68k_r32(link)!=h)link=m68k_r32(m68k_r32(link));
            if(m68k_r32(link)==h)m68k_w32(link,m68k_r32(c));
        }
        if(h){m68k_w32(h,0);hsz_set(h,0);}
    } break;
    case 0xA960: /*GetControlValue*/ ret16(ctl_value(m68k_r32(pop32()))); break;
    case 0xA961: /*GetControlMinimum*/ case 0xA962: /*GetControlMaximum*/ {
        uint32_t c=m68k_r32(pop32());ret16(c?m68k_r16(c+(w==0xA961?20:22)):0);
    } break;
    case 0xA963: /*SetControlValue*/ case 0xA964: /*SetControlMinimum*/ case 0xA965: /*SetControlMaximum*/ {
        int16_t v=pop16();uint32_t c=m68k_r32(pop32());
        if(c){
            m68k_w16(c+18+2*(w-0xA963),v);
            int16_t min=m68k_r16(c+20),max=m68k_r16(c+22);
            if(w==0xA964&&max<min)m68k_w16(c+22,max=min);
            if(w==0xA965&&min>max)m68k_w16(c+20,min=max);
            int16_t value=ctl_value(c);
            if(value<min)ctl_set_value(c,min);
            if(value>max)ctl_set_value(c,max);
            sync_speed_control(c);
            if(getenv("MR_SPEED_TRACE")&&m68k_r32(c+4)!=mr_game_map_owner())fprintf(stderr,"[control-set] record=%06x value=%d range=%d..%d\n",c,ctl_value(c),min,max);
        }
    } break;
    case 0xA959: /*MoveControl*/ case 0xA95C: /*SizeControl*/ {
        int v=(int16_t)pop16(),h=(int16_t)pop16();uint32_t c=m68k_r32(pop32());
        if(c){Rect r=rd_rect(c+8);if(w==0xA959)rect_offset(&r,h-r.left,v-r.top);else{r.right=r.left+h;r.bottom=r.top+v;}wr_rect(c+8,&r);}
    } break;
    case 0xA966: /*TestControl*/ {uint32_t pt=pop32(),c=m68k_r32(pop32());int h,v;pt_unpack(pt,&h,&v);ret16(control_part(c,h,v));} break;
    case 0xA96A: /*GetControlAction*/ {uint32_t c=m68k_r32(pop32());ret32(c?m68k_r32(c+32):0);} break;
    case 0xA96B: /*SetControlAction*/ {uint32_t a=pop32(),c=m68k_r32(pop32());if(c)m68k_w32(c+32,a);} break;
    case 0xA95A: /*GetControlReference*/ {uint32_t c=m68k_r32(pop32());ret32(c?m68k_r32(c+36):0);} break;
    case 0xA95B: /*SetControlReference*/ {uint32_t value=pop32(),c=m68k_r32(pop32());if(c)m68k_w32(c+36,value);} break;
    case 0xA95D: /*HiliteControl*/ { int16_t h=pop16(); uint32_t c=m68k_r32(pop32());
        ctl_set_hilite(c,h); ctl_draw(c); } break;
    case 0xA969: /*DrawControls*/ {uint32_t owner=pop32();for(uint32_t h=m68k_r32(owner+140);h;){uint32_t c=m68k_r32(h);if(!c)break;ctl_draw(c);h=m68k_r32(c);}} break;
    case 0xA96D: /*Draw1Control*/ ctl_draw(m68k_r32(pop32())); break;
    case 0xA968: /*TrackControl*/ {
        uint32_t action=pop32(),pt=pop32(),handle=pop32(),c=m68k_r32(handle);
        int x,y;pt_unpack(pt,&x,&y);int part=control_part(c,x,y);
        if(part==129){
            ScrollGeometry g=scroll_geometry(c);
            int grab=(g.vertical?y:x)-g.thumb,travel=g.end-g.start-3*g.arrow;
            int oh,ov;port_global_origin(&oh,&ov);
            while(plat_button()){
                plat_pump();int h,v;plat_get_mouse(&h,&v);
                int pos=(g.vertical?v-ov:h-oh)-grab-g.start-g.arrow;
                if(pos<0)pos=0;if(pos>travel)pos=travel;
                if(travel>0){
                    int rounding=c==speed_control_record?travel/2:0;
                    ctl_set_value(c,g.min+(pos*(g.max-g.min)+rounding)/travel);
                    sync_speed_control(c);
                }
                plat_present();struct timespec delay={0,16000000};nanosleep(&delay,0);
            }
        }else if(part&&action&&action!=0xffffffffu){
            uint32_t before=SP;SP-=4;m68k_w32(SP,handle);SP-=2;m68k_w16(SP,part);
            m68k_call(action);SP=before;
        }
        sync_speed_control(c);
        ret16(part);
    } break;
    case 0xA96C: /*FindControl*/ { uint32_t cp=pop32(),owner=pop32(),pt=pop32();
        int ph,pv;pt_unpack(pt,&ph,&pv);uint32_t found=0;int part=0;
        for(uint32_t h=m68k_r32(owner+140);h;){
            uint32_t c=m68k_r32(h);if(!c)break;
            part=control_part(c,ph,pv);if(part){found=h;break;}
            h=m68k_r32(c);
        }
        if(cp)m68k_w32(cp,found);ret16(found?part:0);
    } break;
    case 0xA95F: /*SetControlTitle*/ { uint32_t t=pop32(), c=m68k_r32(pop32());
        if(c&&t){ int n=m68k_r8(t); for(int i=0;i<=n;i++)m68k_w8(c+40+i,m68k_r8(t+i));} } break;
    case 0xA95E: /*GetControlTitle*/ {uint32_t t=pop32(),c=m68k_r32(pop32());if(t&&c){int n=m68k_r8(c+40);for(int i=0;i<=n;i++)m68k_w8(t+i,m68k_r8(c+40+i));}} break;
    case 0xA957: /*ShowControl*/ case 0xA958: /*HideControl*/ {
        uint32_t c=m68k_r32(pop32());if(c)m68k_w8(c+16,w==0xA957?255:0);
        if(w==0xA957)ctl_draw(c);
    } break;

    /* ---- Toolbox utilities ---- */
    case 0xA85D: /*BitTst*/ { uint32_t bit=pop32(), ptr=pop32();
        /* Mac bit 0 is the most significant bit of the first byte */
        uint32_t byte=m68k_r8(ptr + (bit>>3)); retbool((byte>>(7-(bit&7)))&1); } break;
    case 0xA85E: /*BitSet*/ { uint32_t bit=pop32(), ptr=pop32(); uint32_t a=ptr+(bit>>3);
        m68k_w8(a, m68k_r8(a) | (0x80u>>(bit&7))); } break;
    case 0xA85F: /*BitClr*/ { uint32_t bit=pop32(), ptr=pop32(); uint32_t a=ptr+(bit>>3);
        m68k_w8(a, m68k_r8(a) & (uint8_t)~(0x80u>>(bit&7))); } break;
    case 0xA858: /*BitAnd*/ { uint32_t b=pop32(),a=pop32(); ret32(a&b); } break;
    case 0xA85B: /*BitOr*/  { uint32_t b=pop32(),a=pop32(); ret32(a|b); } break;
    case 0xA85A: /*BitNot*/ { uint32_t a=pop32(); ret32(~a); } break;
    case 0xA85C: /*BitShift*/ { int16_t c=pop16(); uint32_t v=pop32();
        ret32(c>=0 ? (v<<(c&31)) : (v>>((-c)&31))); } break;
    case 0xA868: /*FixMul*/ { int32_t b=(int32_t)pop32(), a=(int32_t)pop32();
        ret32((uint32_t)(int32_t)(((int64_t)a*(int64_t)b)>>16)); } break;
    case 0xA869: /*FixRatio*/ { int16_t den=(int16_t)pop16(), num=(int16_t)pop16();
        ret32(den ? (uint32_t)(int32_t)(((int32_t)num<<16)/den) : 0x7FFFFFFFu); } break;
    case 0xA86C: /*FixRound*/ { int32_t x=(int32_t)pop32();
        ret16((uint16_t)(int16_t)((x + 0x8000) >> 16)); } break;
    case 0xA861: /*Random*/ { g_rand = g_rand*1103515245u + 12345u;
        ret16((uint16_t)(g_rand>>16)); } break;
    case 0xA88C: /*StringWidth*/ { uint32_t sp=pop32();
        ret16((uint16_t)qd_text_width(sp?(int)m68k_r8(sp):0)); } break;
    case 0xA886: /*TextWidth*/ { int16_t cnt=pop16(); (void)pop16(); (void)pop32();
        ret16((uint16_t)qd_text_width(cnt<0?0:cnt)); } break;
    case 0xA870: /*LocalToGlobal*/ case 0xA871: /*GlobalToLocal*/ {
        uint32_t pt=pop32(); int h,v;port_global_origin(&h,&v);
        if(w==0xA871){h=-h;v=-v;}
        m68k_w16(pt,(int16_t)m68k_r16(pt)+v);
        m68k_w16(pt+2,(int16_t)m68k_r16(pt+2)+h);
    } break;
    case 0xA9F1: /*UnLoadSeg*/ (void)pop32(); break;   /* every segment is resident */
    case 0xA8B0: /*FrameRoundRect*/ { (void)pop16(); (void)pop16();
        Rect r=rd_rect(pop32()); qd_frame_rect(&r); } break;   /* square corners */
    case 0xA8B1: /*PaintRoundRect*/ { (void)pop16(); (void)pop16();
        Rect r=rd_rect(pop32()); qd_paint_rect(&r); } break;
    case 0xA8B2: /*EraseRoundRect*/ { (void)pop16(); (void)pop16();
        Rect r=rd_rect(pop32()); qd_erase_rect(&r); } break;
    case 0xA8F2: /*PicComment*/ { (void)pop32(); (void)pop16(); (void)pop16(); } break;

    /* ---- Scrap Manager (no system scrap; clipboard is out of scope) ---- */
    case 0xA9FC: /*ZeroScrap*/ case 0xA9FB: /*UnloadScrap*/ case 0xA9FA: /*LoadScrap*/
        ret32(0); break;
    case 0xA9FD: /*GetScrap*/ { (void)pop32(); (void)pop32(); (void)pop32();
        ret32((uint32_t)-102); } break;    /* noTypeErr */
    case 0xA9FE: /*PutScrap*/ { (void)pop32(); (void)pop32(); (void)pop32();
        ret32(0); } break;

    /* ---- Memory Manager (register-based) ---- */
    case 0xA025: /*GetHandleSize*/ M.d[0]=hsz_get(M.a[0]); break;
    case 0xA024: /*SetHandleSize*/ { uint32_t h=M.a[0], want=M.d[0];
        if(!h){ M.d[0]=(uint32_t)-109; break; }
        int known=hsz_known(h); uint32_t have=hsz_get(h);
        if(getenv("MRHEAP")) fprintf(stderr,
            "  SetHandleSize h=%06x *h=%06x %s%u -> %u\n",
            h, m68k_r32(h), known?"":"(unknown)", have, want);
        if(known && want<=have){ hsz_set(h,want); M.d[0]=0; break; }
        uint32_t np=heap_alloc(want);
        if(!np){ M.d[0]=(uint32_t)-108; break; }
        uint32_t op=m68k_r32(h);
        /* A handle the HAL never recorded has no known length, and copying
         * `have` -- zero -- would hand back a wiped block. Copy what the caller
         * asked for instead: this heap never reuses a block, so reading past
         * the old one is harmless and the surplus is beyond what is asked for.
         * Silently emptying a handle here is indistinguishable, further on,
         * from the data having been garbage all along. */
        uint32_t n = known ? have : want;
        if(n>want) n=want;
        for(uint32_t i=0;i<n;i++) m68k_w8(np+i, m68k_r8(op+i));
        m68k_w32(h,np); hsz_set(h,want); M.d[0]=0; } break;
    case 0xA02D: /*SetApplLimit*/ M.d[0]=0; break;   /* bump heap: no limit to set */
    /* SysEnvirons(D0 = versRequested, A0 = SysEnvRec*). Describe a machine that
     * matches what this runtime actually is: a 68000 with a 1-bit screen and a
     * 128K ROM. Claiming a 68020 or Color QuickDraw would send titles down code
     * paths the HAL does not implement. */
    case 0xA1AD: { /*Gestalt: selector in D0, response in A0*/
        uint32_t selector = M.d[0];
        int color_probe = getenv("MR_COLOR_PROBE") != NULL;
        M.d[0]=0;
        switch(selector) {
        case 0x73797376u: M.a[0]=color_probe?0x0701:0x0605; break; /*sysv*/
        case 0x71642020u: M.a[0]=color_probe?0x0200:0; break; /*qd  */
        case 0x70726f63u: M.a[0]=color_probe?3:1; break; /*proc*/
        case 0x6d616368u: M.a[0]=color_probe?11:5; break; /*mach*/
        default: M.a[0]=0; M.d[0]=(uint32_t)(int32_t)-5551; break;
        }
        if(getenv("MRTRACE")) fprintf(stderr, "  Gestalt '%c%c%c%c' -> %08x (err %d)\n",
                  (int)(selector>>24),(int)((selector>>16)&255),(int)((selector>>8)&255),
                  (int)(selector&255),M.a[0],(int32_t)M.d[0]);
    } break;
    case 0xA090: /*SysEnvirons*/ {
        uint32_t r = M.a[0];
        if(r){
            m68k_w16(r+0,  1);       /* environsVersion */
            m68k_w16(r+2,  5);       /* machineType: envMacSE -- has the 128K ROM */
            m68k_w16(r+4,  0x0605);  /* systemVersion 6.0.5 */
            m68k_w16(r+6,  1);       /* processor: env68000, what m68k.c models */
            m68k_w8 (r+8,  0);       /* hasFPU */
            m68k_w8 (r+9, getenv("MR_COLOR_PROBE") != NULL); /* diagnostic color path probe */
            m68k_w16(r+10, 1);       /* keyBoardType */
            m68k_w16(r+12, 0);       /* atDrvrVersNum */
            m68k_w16(r+14, 0);       /* sysVRefNum */
        }
        M.d[0]=0;
    } break;
    case 0xA834: /*SetFScaleDisable*/ case 0xA814: /*SetFractEnable*/
        (void)pop16(); break;              /* font scaling: one fixed-pitch face */
    /* StackSpace: how much room is left before the stack would run into
     * anything else. A recursion guard reads this and stops when it looks
     * small, so an unimplemented one reads as a stack already full -- which is
     * the "too much recursion" a title then reports. The floor is where this
     * runtime is willing to let the stack grow to; everything below is
     * low-memory globals. */
    case 0xA065: /*StackSpace*/ {
        const uint32_t floor = 0x00010000u;
        M.d[0] = SP > floor ? SP - floor : 0; } break;
    case 0xA01C: /*FreeMem*/ M.d[0]=heap_free(); break;
    case 0xA04D: { /* PurgeMem: the sound module requests 8 MiB on shutdown.
                     * Handles in this heap are never purgeable. */
        int err=M.d[0]<=heap_free()?0:-108;
        m68k_w16(0x220,(uint16_t)err); /* MemErr */
        M.d[0]=(uint32_t)err;
    } break;
    case 0xA11A: /*GetZone*/ M.a[0]=m68k_r32(0x2AA); M.d[0]=0; break;
    /* Report what is actually left rather than a flattering constant: a title
     * that is told there is room and then cannot allocate has no way to cope,
     * where one told the truth can trim its appetite. */
    case 0xA11D: /*MaxMem*/ case 0xA162: /*PurgeSpace*/ case 0xA061: /*MaxBlock*/
        M.d[0]=heap_free(); M.a[0]=heap_free(); break;
    case 0xA126: /*HandleZone*/ M.a[0]=0; M.d[0]=0; break;
    case 0xA128: /*RecoverHandle*/ M.d[0]=0; break;
    /* Feature probing. Code asks "does this trap exist?" by comparing its
     * address with _Unimplemented's ($A89F); equal means absent. Returning 0
     * for everything makes every trap look absent, which is how HyperCard
     * decides it is running on a pre-128K ROM. Hand back a distinct synthetic
     * address per trap instead, and one shared address for _Unimplemented.
     * ponytail: claims every trap exists. A trap we do not actually dispatch
     * still logs and returns -- better than failing the ROM check outright.
     * Narrow this to the dispatched set if a title probes for something it
     * must not use. */
    case 0xA146: /*GetTrapAddress*/ case 0xA346: /*GetOSTrapAddress*/ {
        uint16_t t = (uint16_t)(M.d[0] & 0x0FFF);
        /* The Mac way to ask "does this machine have that trap?" is to compare
         * its address against _Unimplemented's. Handing back a distinct address
         * for every trap answers "yes" to all of them, so a title happily calls
         * things this HAL has never heard of. That is not merely a missing
         * feature: an unimplemented Toolbox trap does not pop its arguments, so
         * each such call walks the guest stack a few bytes out of place until a
         * function's epilogue restores its saved registers from the wrong slots.
         * HyperCard asks about AUXDispatch, gets "yes", calls it, and loses six
         * bytes -- which is how A3 came back pointing into a dead frame and
         * `pass idle` could no longer be compiled.
         *
         * So: name the traps we do not have, and report them absent. A trap
         * added to the switch above comes off this list. */
        static const uint16_t absent[] = {
            0xBF9,   /* AUXDispatch  -- A/UX only */
            0x8B5,   /* ScriptUtil   -- Script Manager */
            0x1AD,   /* Gestalt */
            0x1AE,   /* NewGestalt */
        };
        int have = 1;
        for (unsigned i = 0; i < sizeof absent / sizeof *absent; i++)
            if (absent[i] == t) { have = 0; break; }
        M.a[0] = (have && t != 0x89F && t != 0x09F) ? (0x40000000u | t) : 0x40000000u;
        M.d[0] = 0;
    } break;
    /* The package traps take a selector word pushed last. Leaving it -- and
     * the arguments under it -- on the stack is not a harmless omission: the
     * enclosing function's epilogue then restores its saved registers from the
     * wrong slots. HyperCard's fn_1_4d56 loses 16 bytes this way, A3 comes back
     * pointing into a dead frame, and the handler record it builds from A3 is
     * the garbage that stops `pass idle` compiling.
     *
     * Only the SANE three are safe to do here: their selector is a word on the
     * stack and nothing else is. Pack6's glue form ($ADED, auto-pop) pushes a
     * selector plus arguments whose size depends on the call, and guessing it
     * made the drift worse, so it stays unimplemented and logged. */
    case 0xA9ED: { /*Pack6 IntlUtil*/
        /* Reached through HyperCard's glue at CODE 1 0x4d56, which pops its own
         * return address, reads the length byte off each Str255 (advancing the
         * pointers it was handed), pushes lengths + selector, pushes the return
         * address back and invokes the auto-pop form. So the package sees a
         * full Pascal frame: result, aPtr, bPtr, aLen, bLen, selector, return.
         * It has to clear all of it -- leaving 14 bytes behind is what walked
         * fn_11_013e's stack out from under its saved A3. */
        int autopop = (raw & 0x0400) != 0;   /* $ADED is the glue form */
        uint32_t ret = autopop ? pop32() : 0;
        uint16_t sel = pop16();
        if(getenv("MRIU")) fprintf(stderr, "[pack6] sel=%u autopop=%d  stack: %08x %08x %08x %08x\n", sel, autopop,
            m68k_r32(SP), m68k_r32(SP+4), m68k_r32(SP+8), m68k_r32(SP+12));
        if(sel == 2){                     /* IUTimeString */
            /* Frame, read off a live call rather than assumed:
             *   SP+0 result Str255*, SP+4 wantSeconds (Boolean word, high byte),
             *   SP+6 dateTime (seconds since 1904-01-01, local).
             * The Home stack writes `the time` into a card field on every idle,
             * so with this unimplemented the field just goes blank. */
            uint32_t res  = pop32();
            int wantsecs  = (int)m68k_r8(SP); (void)pop16();
            uint32_t when = pop32();
            uint32_t sod  = when % 86400u;
            int hh = (int)(sod / 3600u), mm = (int)((sod / 60u) % 60u),
                ss = (int)(sod % 60u);
            const char *ap = hh < 12 ? "AM" : "PM";
            int h12 = hh % 12; if(!h12) h12 = 12;
            char buf[32];
            if(wantsecs) snprintf(buf, sizeof buf, "%d:%02d:%02d %s", h12, mm, ss, ap);
            else         snprintf(buf, sizeof buf, "%d:%02d %s", h12, mm, ap);
            if(res){ int n = (int)strlen(buf); if(n > 255) n = 255;
                     m68k_w8(res, (uint8_t)n);
                     for(int i = 0; i < n; i++) m68k_w8(res + 1 + i, (uint8_t)buf[i]); }
            if(getenv("MRIU")) fprintf(stderr, "[iu2] %s\n", buf);
        }
        else if(sel == 6){ // IUGetIntl(resource ID) -> Handle
            // Leave itl0 absent to preserve the default thousands separator.
            ret32(pop16()==1?calendar_handle():0);
        }
        else if(sel == 10 || sel == 12){  /* IUMagString / IUMagIDString */
            int blen = (int)(int16_t)pop16(), alen = (int)(int16_t)pop16();
            uint32_t bp = pop32(), ap = pop32();
            if(alen < 0) alen = 0; if(blen < 0) blen = 0;
            int r = 0;
            for(int i = 0; ; i++){
                if(i >= alen || i >= blen){ r = (alen==blen) ? 0 : (alen<blen ? -1 : 1); break; }
                int ca = (int)m68k_r8(ap+i), cb = (int)m68k_r8(bp+i);
                if(sel == 12){            /* IUMagIDString ignores case */
                    if(ca>='A'&&ca<='Z') ca += 32;
                    if(cb>='A'&&cb<='Z') cb += 32; }
                if(ca != cb){ r = ca < cb ? -1 : 1; break; } }
            if(getenv("MRIU")){ fprintf(stderr,"[iu%u] ", sel);
                for(int i=0;i<alen&&i<40;i++) fputc(m68k_r8(ap+i),stderr);
                fprintf(stderr," vs ");
                for(int i=0;i<blen&&i<40;i++) fputc(m68k_r8(bp+i),stderr);
                fprintf(stderr," -> %d\n", r); }
            ret16((uint16_t)(int16_t)r);
        }
        /* Put the return address back: the lifted auto-pop form does an rts
         * straight after the trap, and that is what it pops. */
        if(autopop){ SP -= 4; m68k_w32(SP, ret); }
    } break;
    case 0xA9EB: /*FP68K*/ case 0xA9EC: /*Elems68K*/ case 0xA9EE: /*DecStr68K*/
        (void)pop16(); break;
    case 0xA047: /*SetTrapAddress*/ M.d[0]=0; break;

    default: logtrap(w); break;
    }
    /* An OS trap -- the register-based half of the trap table, bit 11 clear --
     * returns its result in D0 *and leaves the condition codes set from it*.
     * Compiled code relies on that: HyperCard's string-table insert does
     *
     *     a024        _SetHandleSize
     *     660c        bne.b  <skip the append>
     *
     * and with the flags left over from whatever ran before the trap, that
     * branch is a coin toss. When it goes the wrong way the table is grown and
     * nothing is written into it, so every later lookup misses -- which is how
     * `go to stack "Whole Earth"` came to resolve to a nameless destination.
     * Toolbox traps (bit 11 set) return on the stack and must not touch the
     * flags here. */
    if(!(raw & 0x0800)) fl_logic(M.d[0], 2);
}
