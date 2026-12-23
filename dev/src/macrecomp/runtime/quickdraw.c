/* quickdraw.c - a small, faithful-enough QuickDraw over a 1-bit framebuffer.
 * Covers what a single-window B&W game needs: pen lines, rects, ovals, fills,
 * text, and CopyBits. 0 = white, 1 = black (we keep 1 byte/pixel for clarity;
 * the SDL layer packs to RGBA). */
#include "macrecomp/toolbox.h"
#include "macrecomp/m68k.h"
#include "font5x7.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int qd_width=640,qd_height=480;
uint8_t qd_fb[QD_MAX_H][QD_MAX_W];

/* The screen is the guest's own 1-bit screen block, and qd_fb is only the
 * stand-in for when there is none (the HAL selftest draws before any guest
 * memory exists). Keeping a private overlay that the presenter OR'd on top of
 * guest memory meant QuickDraw could never erase anything: a title that blits
 * its next screenful with its own code -- HyperCard painting the next card --
 * left every icon, frame and field the previous card had drawn sitting on top
 * of it. One buffer, so an erase erases. */
int qd_screen_get(int x, int y){
    if(x < 0 || x >= QD_W || y < 0 || y >= QD_H) return 0;
    if(mr_color_screen_active()) return mr_color_screen_index(x,y)!=0;
    uint32_t base = M.mem ? mr_screen_base() : 0;
    if(!base) return qd_fb[y][x];
    uint32_t a = base + (uint32_t)y * (QD_W/8) + (uint32_t)(x >> 3);
    return a < M.memsize ? (m68k_r8(a) >> (7 - (x & 7))) & 1 : 0;
}
void qd_screen_put(int x, int y, int black){
    if(x < 0 || x >= QD_W || y < 0 || y >= QD_H) return;
    if(mr_color_screen_active()){ mr_color_screen_set_index(x,y,black?15:0); return; }
    uint32_t base = M.mem ? mr_screen_base() : 0;
    if(!base){ qd_fb[y][x] = (uint8_t)(black != 0); return; }
    uint32_t a = base + (uint32_t)y * (QD_W/8) + (uint32_t)(x >> 3);
    if(a >= M.memsize) return;
    uint8_t byte = (uint8_t)m68k_r8(a), mask = 0x80u >> (x & 7);
    m68k_w8(a, black ? (byte | mask) : (byte & (uint8_t)~mask));
}

static int pen_h, pen_v, pen_w = 1, pen_h_sz = 1;
static int pen_black = 1;          /* current pen pattern: 1 black, 0 white */
static int pen_visible = 1;
static int pen_mode = 0;           /* 0 = patCopy (srcCopy-ish) */
static int txt_mode = 1;           /* srcOr: the default for a new port */
static Rect clip = { 0, 0, 480, 640 };

/* current drawing target: the screen (qd_fb) or a 1-bit BitMap in guest memory.
 * The game double-buffers -- SetPortBits to an offscreen buffer, draw, then
 * CopyBits it to the screen. */
static struct {
    int is_screen;
    uint32_t base;
    int rowbytes, bl, bt, br, bb, depth;
    uint32_t table;
    unsigned fg,bg;
} cur = { .is_screen=1, .depth=1, .fg=1 };

void qd_set_port(int is_screen, uint32_t base, int rowbytes,
                 int bl, int bt, int br, int bb){
    cur.is_screen=is_screen; cur.base=base; cur.rowbytes=rowbytes;
    cur.bl=bl; cur.bt=bt; cur.br=br; cur.bb=bb;
    cur.depth=1; cur.table=0; cur.fg=1; cur.bg=0;
}

void qd_set_color_port(uint32_t base, int rowbytes, int bl, int bt, int br, int bb,
                       int depth, uint32_t table, unsigned fg, unsigned bg) {
    qd_set_port(0,base,rowbytes,bl,bt,br,bb);
    if(depth==1||depth==2||depth==4||depth==8) cur.depth=depth;
    cur.table=table;
    cur.fg=fg; cur.bg=bg;
}

void qd_set_color_indices(unsigned fg, unsigned bg) {
    cur.fg=fg; cur.bg=bg;
}

/* Return the closest indexed color using the palette's actual 16-bit RGB. */
unsigned qd_match_color(uint32_t table, uint16_t red, uint16_t green, uint16_t blue) {
    unsigned custom;
    if(mr_lookup_custom_color(red,green,blue,&custom))return custom;
    if (!table || table+8>M.memsize) return red+green+blue<98304?1:0;
    unsigned count=m68k_r16(table+6)+1;
    if(count>256) count=256;
    uint64_t best=UINT64_MAX; unsigned chosen=0;
    for(unsigned i=0;i<count;i++) {
        uint32_t p=table+8+8*i;
        if(p+8>M.memsize) break;
        int64_t dr=(int64_t)red-m68k_r16(p+2), dg=(int64_t)green-m68k_r16(p+4),
                db=(int64_t)blue-m68k_r16(p+6);
        uint64_t distance=(uint64_t)(dr*dr+dg*dg+db*db);
        if(distance<best) {
            best=distance;
            chosen=(m68k_r16(table+4)&0x8000)?i:m68k_r16(p);
        }
    }
    return chosen;
}

static int off_ok(int lx, int ly){
    if (lx<0||ly<0||cur.rowbytes<=0||cur.depth<=0) return 0;
    if (cur.br>cur.bl&&lx>=cur.br-cur.bl) return 0;
    if (cur.bb>cur.bt&&ly>=cur.bb-cur.bt) return 0;
    if (((uint64_t)lx*cur.depth)/8 >= (unsigned)cur.rowbytes) return 0;
    return (uint64_t)cur.base+(uint64_t)ly*cur.rowbytes+((uint64_t)lx*cur.depth)/8<M.memsize;
}
static void put_index(int h,int v,unsigned index) {
    if (h<clip.left||h>=clip.right||v<clip.top||v>=clip.bottom) return;
    if (cur.is_screen) {
        if(mr_color_screen_active()) mr_color_screen_set_index(h,v,index);
        else qd_screen_put(h,v,index!=0);
        return;
    }
    int lx=h-cur.bl, ly=v-cur.bt;
    if(!off_ok(lx,ly)||!mr_pixel_visible(cur.base,lx,ly)) return;
    unsigned bit=(unsigned)lx*cur.depth;
    uint32_t a=cur.base+(uint32_t)ly*cur.rowbytes+bit/8;
    unsigned shift=8-cur.depth-(bit&7), mask=((1u<<cur.depth)-1)<<shift;
    m68k_w8(a,(m68k_r8(a)&~mask)|((index<<shift)&mask));
}
static void put(int h,int v,int black) {
    put_index(h,v,cur.is_screen&&mr_color_screen_active()?(black?15:0):(black?cur.fg:cur.bg));
}
static int getpix(int h,int v) {
    if (cur.is_screen) return mr_color_screen_active()?mr_color_screen_index(h,v):qd_screen_get(h,v);
    int lx=h-cur.bl, ly=v-cur.bt;
    if(!off_ok(lx,ly)) return 0;
    unsigned bit=(unsigned)lx*cur.depth;
    uint32_t a=cur.base+(uint32_t)ly*cur.rowbytes+bit/8;
    return (m68k_r8(a)>>(8-cur.depth-(bit&7)))&((1u<<cur.depth)-1);
}

/* QuickDraw pen-pattern modes apply to the existing destination bits.
 * In particular patXor (10) is reversible, which the original uses to
 * erase and redraw the temporary rail-placement guides. Text and explicit
 * EraseRect/DrawPicture operations retain their independent transfer modes. */
static void put_pen(int h,int v,int black){
    if(h<clip.left||h>=clip.right||v<clip.top||v>=clip.bottom)return;
    unsigned src=cur.is_screen&&mr_color_screen_active()?(black?15:0):(black?cur.fg:cur.bg);
    if(pen_mode==0||pen_mode==8){put_index(h,v,src);return;}
    if(pen_mode<0||pen_mode>15){put_index(h,v,src);return;}
    unsigned limit=cur.is_screen&&mr_color_screen_active()?15u:(1u<<cur.depth)-1;
    unsigned dest=(unsigned)getpix(h,v);
    if(pen_mode&4)src^=limit;
    switch(pen_mode&3){
        case 1:src|=dest;break;
        case 2:src^=dest;break;
        case 3:src=dest&~src;break;
    }
    put_index(h,v,src&limit);
}

void qd_get_color_pixel(int h,int v,uint16_t rgb[3]) {
    unsigned index=getpix(h,v);
    if(cur.is_screen&&mr_color_screen_active()){
        uint32_t c=mr_color_screen_argb(h,v);
        rgb[0]=((c>>16)&255)*257;rgb[1]=((c>>8)&255)*257;rgb[2]=(c&255)*257;
        return;
    }
    uint32_t table=cur.table;
    if(table&&table+8<=M.memsize){
        unsigned n=m68k_r16(table+6)+1;
        if(n<=256)for(unsigned i=0;i<n;i++){
            uint32_t p=table+8+i*8;
            if(p+8>M.memsize)break;
            if(((m68k_r16(table+4)&0x8000)?i:m68k_r16(p))==index){
                for(unsigned k=0;k<3;k++)rgb[k]=m68k_r16(p+2+k*2);
                return;
            }
        }
    }
    rgb[0]=rgb[1]=rgb[2]=index?0:65535;
}
void qd_set_color_pixel(int h,int v,uint16_t r,uint16_t g,uint16_t b) {
    put_index(h,v,qd_match_color(cur.table,r,g,b));
}

static Rect screen_rect(Rect r){
    if(!cur.is_screen)rect_offset(&r,-cur.bl,-cur.bt);
    return r;
}
static void update_text_rect(const Rect *r,unsigned invert_mask){
    /* Drawing operations are clipped per pixel by put_index(). Retained
     * vector labels must be invalidated only in that same visible region. */
    Rect part;
    if(!rect_sect(r,&clip,&part))return;
    if(cur.is_screen){
        Rect bounds={0,0,QD_H,QD_W};
        if(!rect_sect(&part,&bounds,&part))return;
    }else if(cur.br>cur.bl&&cur.bb>cur.bt){
        Rect bounds={cur.bt,cur.bl,cur.bb,cur.br};
        if(!rect_sect(&part,&bounds,&part))return;
    }
    Rect b=screen_rect(part);
    mr_update_info_text(cur.base,cur.is_screen,b,invert_mask);
}
void qd_color_picture(const uint32_t *pixels,unsigned width,unsigned height,const Rect *dest) {
    int dw=dest->right-dest->left,dh=dest->bottom-dest->top;
    if(!pixels||!width||!height||dw<=0||dh<=0) return;
    update_text_rect(dest,0);
    if(getenv("MRGFX")) fprintf(stderr,"[gfx] picture target base=%x depth=%d rb=%d table=%x bounds=%d,%d,%d,%d clip=%d,%d,%d,%d\n",cur.base,cur.depth,cur.rowbytes,cur.table,cur.bt,cur.bl,cur.bb,cur.br,clip.top,clip.left,clip.bottom,clip.right);
    uint32_t colors[256];unsigned indices[256],used=0;
    for(int y=0;y<dh;y++) for(int x=0;x<dw;x++) {
        uint32_t rgb=pixels[((uint64_t)y*height/dh)*width+((uint64_t)x*width/dw)];
        unsigned i=0;
        while(i<used&&colors[i]!=rgb)i++;
        unsigned idx;
        if(i<used)idx=indices[i];
        else{
            idx=qd_match_color(cur.table,(uint16_t)(((rgb>>16)&255)*257),
                (uint16_t)(((rgb>>8)&255)*257),(uint16_t)((rgb&255)*257));
            if(used<256){colors[used]=rgb;indices[used++]=idx;}
        }
        put_index(dest->left+x,dest->top+y,idx);
    }
}

/* A dialog belongs on the screen, always. The title may have SetPortBits'd to
 * an offscreen buffer -- HyperCard draws its card into one -- and a dialog
 * drawn there *erases the card art* instead of covering it, permanently. */
int  qd_port_to_screen(void){ int was = cur.is_screen; cur.is_screen = 1; return was; }
void qd_port_restore(int was){ cur.is_screen = was; }

void qd_init(void){ memset(qd_fb, 0, sizeof qd_fb); pen_h=pen_v=0; pen_w=pen_h_sz=1;
                    pen_black=1; pen_mode=0; rect_set(&clip,0,0,QD_W,QD_H); }
void qd_set_clip(const Rect *r){ if(r) clip=*r; }
void qd_get_clip(Rect *r){ if(r) *r=clip; }
void qd_pen_size(int w, int h){ pen_w=w>0?w:1; pen_h_sz=h>0?h:1; }
void qd_pen_visibility(int visible){pen_visible=visible!=0;}
void qd_get_pen_attributes(int *width,int *height,int *mode,int *black){
    if(width)*width=pen_w;if(height)*height=pen_h_sz;
    if(mode)*mode=pen_mode;if(black)*black=pen_black;
}

void qd_pen_mode(int mode){
    pen_mode=mode;
    if(getenv("MR_PEN_TRACE")){
        static unsigned traces;
        if(traces++<600)fprintf(stderr,"[pen-mode] caller=%06x mode=%d\n",g_last_call,mode);
    }
}
void qd_text_mode(int mode){ txt_mode=mode; }
void qd_pen_pat_black(int black){ pen_black=black?1:0; }
void qd_pen_to(int h, int v){ pen_h=h; pen_v=v; }
void qd_get_pen(int *h, int *v){ if(h)*h=pen_h; if(v)*v=pen_v; }

static void pen_span(int x0,int x1,int y){
    for(int x=x0;x<=x1;x++)put_pen(x,y,pen_black);
}
static void thick(int h, int v, int black){
    if(!pen_visible)return;
    for(int dy=0;dy<pen_h_sz;dy++)for(int dx=0;dx<pen_w;dx++)put_pen(h+dx,v+dy,black);
}

static uint64_t pen_line_hash(int x0,int y0,int x1,int y1){
    uint64_t hash=1469598103934665603ull;
    int dx=abs(x1-x0),dy=-abs(y1-y0),sx=x0<x1?1:-1,sy=y0<y1?1:-1,e=dx+dy;
    for(;;){
        hash^=(uint64_t)getpix(x0,y0);hash*=1099511628211ull;
        if(x0==x1&&y0==y1)break;
        int e2=2*e;if(e2>=dy){e+=dy;x0+=sx;}if(e2<=dx){e+=dx;y0+=sy;}
    }
    return hash;
}
void qd_line_to(int h, int v){
    int trace=getenv("MR_PEN_TRACE")&&(pen_mode==10||pen_mode==2);
    uint64_t before=trace?pen_line_hash(pen_h,pen_v,h,v):0;
    if(trace){
        static unsigned traces;
        if(traces++<1000)fprintf(stderr,"[xor-line] caller=%06x fg=%u from=%d,%d to=%d,%d size=%dx%d clip=%d,%d-%d,%d\n",
                               g_last_call,cur.fg,pen_h,pen_v,h,v,pen_w,pen_h_sz,clip.left,clip.top,clip.right,clip.bottom);
    }
    /* Bresenham from (pen_h,pen_v) to (h,v) */
    int x0=pen_h,y0=pen_v,x1=h,y1=v;
    int dx=abs(x1-x0), dy=-abs(y1-y0), sx=x0<x1?1:-1, sy=y0<y1?1:-1, e=dx+dy;
    /* A wide XOR pen covers overlapping pixels as it traverses a line.
     * Merge each scanline of its footprint so every covered pixel toggles
     * only once, just as a QuickDraw line does. */
    int merge=pen_visible&&(pen_mode&3)==2&&(pen_w>1||pen_h_sz>1);
    int top=y0<y1?y0:y1,bottom=(y0>y1?y0:y1)+pen_h_sz;
    if(top<clip.top)top=clip.top;if(bottom>clip.bottom)bottom=clip.bottom;
    int rows=bottom-top;
    int *spans=merge&&rows>0?malloc((size_t)rows*2*sizeof *spans):NULL;
    if(spans)for(int i=0;i<rows;i++){spans[2*i]=clip.right;spans[2*i+1]=clip.left-1;}
    for(;;){
        if(spans){
            for(int y=y0;y<y0+pen_h_sz;y++)if(y>=top&&y<bottom){
                int *row=spans+2*(y-top);
                if(x0<row[0])row[0]=x0;
                if(x0+pen_w-1>row[1])row[1]=x0+pen_w-1;
            }
        }else thick(x0,y0,pen_black);
        if(x0==x1&&y0==y1)break;
        int e2=2*e; if(e2>=dy){e+=dy;x0+=sx;} if(e2<=dx){e+=dx;y0+=sy;}
    }
    if(spans){
        for(int y=top;y<bottom;y++){
            int *row=spans+2*(y-top);
            if(row[0]<=row[1])pen_span(row[0],row[1],y);
        }
        free(spans);
    }
    if(trace)fprintf(stderr,"[xor-result] from=%d,%d to=%d,%d before=%016llx after=%016llx\n",
                     pen_h,pen_v,h,v,(unsigned long long)before,(unsigned long long)pen_line_hash(pen_h,pen_v,h,v));
    pen_h=h;pen_v=v;
}
void qd_line(int dh, int dv){ qd_line_to(pen_h+dh, pen_v+dv); }

void qd_fill_rect(const Rect *r, int black){
    update_text_rect(r,0);
    for(int y=r->top;y<r->bottom;y++) for(int x=r->left;x<r->right;x++) put(x,y,black);
}
void qd_paint_rect(const Rect *r){
    if(!pen_visible)return;
    update_text_rect(r,0);
    for(int y=r->top;y<r->bottom;y++)for(int x=r->left;x<r->right;x++)put_pen(x,y,pen_black);
}
void qd_erase_rect(const Rect *r){ qd_fill_rect(r, 0); }
void qd_invert_rect(const Rect *r){
    unsigned mask=cur.is_screen&&mr_color_screen_active()?15u:(1u<<cur.depth)-1;
    update_text_rect(r,mask);
    for(int y=r->top;y<r->bottom;y++) for(int x=r->left;x<r->right;x++) put_index(x,y,mask^(unsigned)getpix(x,y));
}
void qd_frame_rect(const Rect *r){
    if(!pen_visible||r->right<=r->left||r->bottom<=r->top)return;
    pen_span(r->left,r->right-1,r->top);
    if(r->bottom-r->top>1)pen_span(r->left,r->right-1,r->bottom-1);
    for(int y=r->top+1;y<r->bottom-1;y++){
        put_pen(r->left,y,pen_black);
        if(r->right-r->left>1)put_pen(r->right-1,y,pen_black);
    }
}
static void oval(const Rect *r, int fill, int black){
    int cx=(r->left+r->right)/2, cy=(r->top+r->bottom)/2;
    int a=(r->right-r->left)/2, b=(r->bottom-r->top)/2; if(a<=0||b<=0)return;
    for(int y=r->top;y<r->bottom;y++) for(int x=r->left;x<r->right;x++){
        double nx=(x-cx)/(double)a, ny=(y-cy)/(double)b, d=nx*nx+ny*ny;
        if(fill){ if(d<=1.0) put(x,y,black); }
        else    { if(d<=1.0 && d>0.72)put_pen(x,y,black); }
    }
}
void qd_frame_oval(const Rect *r){ if(pen_visible)oval(r,0,pen_black); }
void qd_fill_oval(const Rect *r, int black){ oval(r,1,black); }

/* tiny 5x7 glyphs are overkill here; draw text as filled boxes so strings show */
/* Text. The pen sits on the baseline, as QuickDraw defines it, so a glyph
 * occupies the FONT_ROWS rows above it. Fixed pitch: five columns and one of
 * side bearing. Characters outside the font's range advance without drawing. */
#define GLYPH_W (FONT_COLS + 1)
void qd_char_trace(int ch);
void qd_draw_char(int c){
    c &= 0xFF;
    qd_char_trace(c);
    /* Mac Roman above $7E, folded to the nearest ASCII the font has. The
     * catalog is full of curly quotes and dashes; drawn as blanks they turn
     * "The New Laurel's Kitchen" into "The New Laurel s Kitchen". */
    switch(c){
        case 0xD0: case 0xD1: c = '-';  break;   /* en dash, em dash */
        case 0xD2: case 0xD3: c = '"';  break;   /* curly double quotes */
        case 0xD4: case 0xD5: c = 0x27; break;  /* curly single quotes */
        case 0xA5:            c = '*';  break;   /* bullet */
        case 0xC9:            c = '.';  break;   /* ellipsis */
        case 0xCA:            c = ' ';  break;   /* non-breaking space */
        default: break;
    }
    /* srcCopy paints the whole cell, background included; srcOr and the rest
     * only add ink. Without this, text redrawn in place accumulates. */
    if(txt_mode == 0 /*srcCopy*/ || txt_mode == 4 /*notSrcCopy*/){
        int bg = (txt_mode == 4);
        for(int col=0; col<GLYPH_W; col++)
            for(int row=0; row<FONT_ROWS+1; row++)
                put(pen_h+col, pen_v-FONT_ROWS+row, bg);
    }
    if(c >= FONT_FIRST && c <= FONT_LAST){
        const uint8_t *g = FONT5X7[c - FONT_FIRST];
        /* Eight rows, not seven: bit 7 hangs below the baseline. */
        int ink = (txt_mode == 4) ? !pen_black : pen_black;
        for(int col=0; col<FONT_COLS; col++)
            for(int row=0; row<FONT_ROWS+1; row++)
                if(g[col] & (1u << row)) put(pen_h+col, pen_v-FONT_ROWS+row, ink);
    }
    pen_h += GLYPH_W;
}
/* Retain a TrueType raster in the guest framebuffer as well, so legacy
 * modal compositing and screenshots can show complete labels. The SDL
 * presenter replaces this small raster with native-resolution glyphs. */
void qd_draw_toolbar_text(const uint8_t *text,int len,int width){
    int w=width-10,h=9;
    uint32_t pixels[80*9];
    if(w>0&&w<=80&&plat_ttf_textbox(pixels,w,h,(const char*)text,len,0xff000000u)){
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)
            if((pixels[(size_t)y*w+x]>>24)>=110)put(5+x,pen_v-6+y,pen_black);
    }
    pen_h+=len*GLYPH_W;
}
int qd_text_width(int len){ return len*GLYPH_W; }
void qd_draw_text(const uint8_t *p, int len){
    if(len>0&&len<=255){
        int w=len*GLYPH_W,h=9,ink=txt_mode==4?!pen_black:pen_black;
        Rect local={pen_v-7,pen_h,pen_v+2,pen_h+w};
        Rect global=screen_rect(local);
        unsigned foreground=cur.is_screen&&mr_color_screen_active()?(ink?15:0):(ink?cur.fg:cur.bg);
        if(mr_capture_info_text(cur.base,cur.is_screen,global,p,len,foreground)){
            uint32_t *pixels=malloc((size_t)w*h*4);
            if(pixels&&plat_ttf_linebox(pixels,w,h,(const char*)p,len,0xff000000u)){
                for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                    if(txt_mode==0||txt_mode==4)put(local.left+x,local.top+y,txt_mode==4);
                    if((pixels[(size_t)y*w+x]>>24)>=110)put(local.left+x,local.top+y,ink);
                }
                free(pixels);pen_h+=w;return;
            }
            free(pixels);
        }
    }
    for(int i=0;i<len;i++)qd_draw_char(p[i]);
}

/* TextEdit's read-only blocks use native proportional text with wrapping.
 * Retain the original bounds and text for translation at presentation time. */
int qd_draw_paragraph(const uint8_t *text,int length,const Rect *box,MRTextAlignment alignment){
    int w=box->right-box->left,h=box->bottom-box->top;
    if(length<1||length>255||w<2||h<2||w>QD_MAX_W||h>QD_MAX_H)return 0;
    int ink=txt_mode==4?!pen_black:pen_black;
    unsigned foreground=cur.is_screen&&mr_color_screen_active()?(ink?15:0):(ink?cur.fg:cur.bg);
    if(!mr_capture_info_paragraph(cur.base,cur.is_screen,screen_rect(*box),text,length,foreground,alignment))return 0;
    const char *localized=mr_localized_message((const char*)text,length);
    int localized_length=localized==(const char*)text?length:(int)strlen(localized);
    uint32_t *pixels=malloc((size_t)w*h*4);
    if(pixels&&plat_ttf_paragraph(pixels,w,h,localized,localized_length,0xff000000u,alignment,10.5)){
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)if((pixels[(size_t)y*w+x]>>24)>=110)put(box->left+x,box->top+y,ink);
    }
    free(pixels);
    return 1;
}

/* MRCHARS=1: every glyph with the pen position it landed at, and which
 * bitmap it went into. Text that is laid out wrongly looks identical to
 * text that is drawn wrongly once it is pixels; the pen says which. */
void qd_char_trace(int ch){
    static int on = -1;
    if(on < 0) on = getenv("MRCHARS") != 0;
    if(!on) return;
    fprintf(stderr, "[ch] %3d,%3d %s clip=%d,%d,%d,%d %c\n", pen_h, pen_v,
            cur.is_screen ? "scr" : "off",
            clip.top, clip.left, clip.bottom, clip.right,
            (ch >= 32 && ch < 127) ? ch : 46);
}

/* CopyBits: 1-bit source (row-padded to src_rowbytes) -> framebuffer, scaled by
 * simple nearest sampling from srcR to dstR. mode ignored except invert. */
void qd_copybits(const uint8_t *src, int src_rowbytes, int sw, int sh,
                 const Rect *srcR, const Rect *dstR, int mode){
    (void)sw;(void)sh;
    int sW=srcR->right-srcR->left, sH=srcR->bottom-srcR->top;
    int dW=dstR->right-dstR->left, dH=dstR->bottom-dstR->top;
    if(sW<=0||sH<=0||dW<=0||dH<=0) return;
    for(int dy=0;dy<dH;dy++){
        int sy=srcR->top + dy*sH/dH;
        for(int dx=0;dx<dW;dx++){
            int sx=srcR->left + dx*sW/dW;
            int bit=(src[sy*src_rowbytes + (sx>>3)] >> (7-(sx&7))) & 1; /* Mac: 1 bit = black */
            int px=dstR->left+dx, py=dstR->top+dy;
            if(mode==0x24 /*notSrcCopy*/) bit=!bit;
            put(px,py,bit);
        }
    }
}

/* ---- rect utilities ---- */
void rect_set(Rect *r,int l,int t,int rt,int b){ r->left=l;r->top=t;r->right=rt;r->bottom=b; }
void rect_offset(Rect *r,int dh,int dv){ r->left+=dh;r->right+=dh;r->top+=dv;r->bottom+=dv; }
void rect_inset(Rect *r,int dh,int dv){ r->left+=dh;r->right-=dh;r->top+=dv;r->bottom-=dv; }
int rect_sect(const Rect *a,const Rect *b,Rect *o){
    o->left=a->left>b->left?a->left:b->left; o->top=a->top>b->top?a->top:b->top;
    o->right=a->right<b->right?a->right:b->right; o->bottom=a->bottom<b->bottom?a->bottom:b->bottom;
    return o->right>o->left && o->bottom>o->top;
}
int rect_union(const Rect *a,const Rect *b,Rect *o){
    o->left=a->left<b->left?a->left:b->left; o->top=a->top<b->top?a->top:b->top;
    o->right=a->right>b->right?a->right:b->right; o->bottom=a->bottom>b->bottom?a->bottom:b->bottom;
    return 1;
}
int pt_in_rect(int h,int v,const Rect *r){ return h>=r->left&&h<r->right&&v>=r->top&&v<r->bottom; }
