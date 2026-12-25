/* toolbox.h - macrecomp Mac Toolbox HAL (QuickDraw/Event/... -> SDL2).
 *
 * The lifted code calls m68k_trap($Axxx); toolbox.c routes it here. QuickDraw
 * draws into a classic 512x342 1-bit framebuffer that platform_sdl.c presents
 * (scaled, black-on-white) in an SDL2 window. Geometry mirrors Inside Macintosh;
 * no Apple code is used. */
#ifndef MACRECOMP_TOOLBOX_H
#define MACRECOMP_TOOLBOX_H

#include <stdint.h>
#include "macrecomp/native_text.h"

#define QD_MAX_W 1920
#define QD_MAX_H 1200
extern int qd_width,qd_height,mr_editor_mode;
extern const char *mr_initial_document;
void plat_launch_editor(void);
void plat_pause_for_editor(void);
#define QD_W qd_width
#define QD_H qd_height

void toolbox_init(void);   /* qd_init + heap; call once after M.mem is allocated */
void res_add(const char *type, int id, const uint8_t *data, int len);  /* register a resource */
/* Resources belonging to an opened file rather than to the application. A
 * document carries its own, and a title expects the one it just opened to be
 * searched first. refnum 1 is the application itself. */
void res_add_file(int refnum, const char *type, int id, const uint8_t *data, int len);
/* Same, carrying the resource's name. XFCNs and XCMDs are found by name,
 * never by id, so a resource fork parsed without its name list is a fork
 * whose externals do not exist. `name` points into caller-owned storage
 * that must outlive the resource (the fork buffer does). */
void res_add_file_named(int refnum, const char *type, int id,
                        const uint8_t *data, int len,
                        const uint8_t *name, int namelen);
void res_use_file(int refnum);
int  res_cur_file(void);

typedef struct { int16_t top, left, bottom, right; } Rect;   /* Mac field order */
typedef struct { int16_t v, h; } Point;
void qd_get_color_pixel(int h,int v,uint16_t rgb[3]);
void qd_set_color_pixel(int h,int v,uint16_t r,uint16_t g,uint16_t b);
void qd_color_picture(const uint32_t *pixels, unsigned width, unsigned height, const Rect *dest);

/* ---- QuickDraw (quickdraw.c) ---- */
/* The fallback screen, used only when there is no guest memory to draw into.
 * Read the screen with qd_screen_get, never this directly. */
extern uint8_t qd_fb[QD_MAX_H][QD_MAX_W];       /* 1 byte/pixel, 0=white 1=black (simple) */
int  qd_screen_get(int x, int y);
int mr_color_screen_active(void);
uint32_t mr_color_screen_argb(int x, int y);
void mr_color_frame(uint32_t *frame);
int mr_color_screen_index(int x, int y);
void mr_color_screen_set_index(int x, int y, unsigned value);
void qd_set_color_port(uint32_t base, int rowbytes, int bl, int bt, int br, int bb,
                      int depth, uint32_t table, unsigned fg, unsigned bg);
void qd_set_color_indices(unsigned fg, unsigned bg);
unsigned qd_match_color(uint32_t table, uint16_t red, uint16_t green, uint16_t blue);
int mr_lookup_custom_color(uint16_t red,uint16_t green,uint16_t blue,unsigned *index);

int mr_handle_allocation(uint32_t address, uint32_t *base, uint32_t *length);
void qd_screen_put(int x, int y, int black);
void qd_init(void);
void qd_pen_to(int h, int v);
void qd_get_pen(int *h, int *v);
/* Base of the 1-bit screen block in guest memory: the framebuffer. QuickDraw
 * and a title blitting with its own code both write here. */
uint32_t mr_screen_base(void);
/* Queue a synthetic click (MRCLICK); driven by the HAL's event loop. */
void plat_inject_click(int x, int y);
/* Queue an event the guest posted with PostEvent. */
void plat_post_event(int what, int msg);
int plat_flush_events(uint16_t which,uint16_t stop);

void qd_line_to(int h, int v);
void qd_line(int dh, int dv);
void qd_pen_size(int w, int h);
void qd_pen_visibility(int visible);
void qd_get_pen_attributes(int *width,int *height,int *mode,int *black);
void qd_pen_mode(int mode);
void qd_text_mode(int mode);   /* srcCopy paints the glyph's background */
void qd_pen_pat_black(int black);       /* 1 = black pattern, 0 = white */
void qd_frame_rect(const Rect *r);
void qd_paint_rect(const Rect *r);      /* fill with pen pattern */
int  qd_port_to_screen(void);           /* force screen, returns old */
void qd_port_restore(int was);
void qd_erase_rect(const Rect *r);      /* fill white */
void qd_invert_rect(const Rect *r);
void qd_fill_rect(const Rect *r, int black);
void qd_frame_oval(const Rect *r);
void qd_fill_oval(const Rect *r, int black);
void qd_draw_char(int c);
int qd_draw_paragraph(const uint8_t *text,int length,const Rect *box,MRTextAlignment alignment);
void qd_draw_toolbar_text(const uint8_t *text,int len,int width);
int  qd_text_width(int len);   /* width of len chars in the current font */
void qd_draw_text(const uint8_t *p, int len);
/* CopyBits: blit a 1-bit source into the framebuffer (core of the game's art). */
void qd_copybits(const uint8_t *src, int src_rowbytes, int sw, int sh,
                 const Rect *srcR, const Rect *dstR, int mode);
void qd_set_clip(const Rect *r);
void qd_get_clip(Rect *r);
/* set the current drawing target: the screen (is_screen=1) or a 1-bit BitMap in
 * guest memory (base/rowbytes and the bitmap bounds' left/top origin) */
void qd_set_port(int is_screen, uint32_t base, int rowbytes,
                 int bl, int bt, int br, int bb);

/* rect utilities */
void rect_set(Rect *r, int l, int t, int rt, int b);
void rect_offset(Rect *r, int dh, int dv);
void rect_inset(Rect *r, int dh, int dv);
int  rect_union(const Rect *a, const Rect *b, Rect *out);
int  rect_sect(const Rect *a, const Rect *b, Rect *out);
int  pt_in_rect(int h, int v, const Rect *r);

/* ---- Dialog + Control Manager (dialog.c) ----
 * Dialogs are parsed from their DITL into a host-side item table; the guest
 * sees a DialogPtr and, for control items, a real ControlRecord. */
uint32_t dlg_new(uint32_t dlgptr, uint32_t ditl, uint32_t arena, uint32_t arena_end);
void dlg_set_bounds(uint32_t dlgptr, const Rect *b);  /* place window + items */
void dlg_dispose(uint32_t dlgptr);
int  dlg_count(uint32_t dlgptr);
int  dlg_get_item(uint32_t dlgptr, int n, int *type, uint32_t *h, Rect *box);
void dlg_set_item_rect(uint32_t dlgptr, int n, const Rect *box);
void dlg_set_text_h(uint32_t itemHandle, uint32_t pstr);  /* SetDialogItemText */
void dlg_get_text_h(uint32_t itemHandle, uint32_t out);   /* GetDialogItemText */
void dlg_hide_item(uint32_t dlgptr, int n, int hide);
void dlg_param_text(uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3);
int dlg_cancel_item(uint32_t dlgptr);
int  dlg_find_item(uint32_t dlgptr, int h, int v);  /* 0-based, -1 = none */
void dlg_draw(uint32_t dlgptr);
int  dlg_modal(uint32_t dlgptr);                    /* 1-based item hit */

uint32_t ctl_new(uint32_t owner, const Rect *box, const uint8_t *title,
                 int vis, int value, int min, int max, uint32_t rec);
int  ctl_value(uint32_t c);
void ctl_set_value(uint32_t c, int v);
void ctl_set_hilite(uint32_t c, int h);
Rect ctl_rect(uint32_t c);
void ctl_draw(uint32_t c);

/* ---- platform (platform_sdl.c) ---- */
int  plat_open(const char *title, int scale);   /* create window; returns 0 ok */
void mr_set_resize_entry(uint32_t entry);
void mr_set_text_alignment_entries(uint32_t centered,uint32_t right);
void mr_set_indexed_map_source(uint32_t source,uint32_t redraw);
void mr_set_close_tool_entry(uint32_t entry,uint32_t slot);
void mr_set_toolbar_entry(uint32_t entry,uint32_t table);
int mr_toolbar_button_at(int x,int y);
int mr_toolbar_cell(int row,int column,Rect *box);
typedef struct { uint32_t owner; int id; Rect dest,visible; } MRPicture;
const MRPicture *mr_pictures(int *count);
int mr_intro_art(void);
uint32_t mr_toolbar_panel_owner(void);
int mr_window_is_visible(uint32_t owner);
int mr_dismiss_window_point(uint32_t owner,int *x,int *y);
int mr_queue_close_tool(void);
enum { MR_DOZE_NONE,MR_DOZE_TRAIN,MR_DOZE_RAIL,MR_DOZE_STATION,MR_DOZE_LAND,MR_DOZE_BUSINESS };
int mr_company_lots(uint8_t lots[64*112]);
int mr_demolition_target(int x,int y,int train);
void mr_queue_demolition(int x,int y,int train);
int mr_queue_close_tool_for(uint32_t owner);
void plat_recreate_texture(void);
void plat_configure_display(int width,int height,int fullscreen);
void plat_set_window_size(int width,int height);
int plat_refresh_resolution_modes(void);
int plat_resolution_at(int index,int *width,int *height);
void plat_select_resolution(int index);
void plat_get_resolution(int *width,int *height);
int plat_is_fullscreen(void);
void plat_install_native_menus(void);
void plat_drain_hud_events(void);
void plat_preference_hit(uint32_t owner,int item);
void plat_finish_preferences(void);
void plat_set_zoom(int level);
int plat_get_language(void);
void plat_set_language(int german);
int plat_get_simulation_speed(void);
unsigned plat_simulation_idle_us(void);
void plat_set_simulation_speed(int speed);
int mr_speed_slider_drag_points(int step,int *start_x,int *start_y,int *end_x,int *end_y);
int mr_speed_slider_arrow(int maximum,int *x,int *y,int *value,int *target);
void plat_configure_toolbar(int x,int y);
int mr_localize_text(char text[256],int length);
int mr_game_string(unsigned index,char text[256]);
const char *mr_localized_message(const char *text,int length);
int plat_get_zoom(void);
void plat_window_large(void);
void plat_fullscreen(void);
int mr_game_window_visible(void);
void mr_refresh_map(void);
int mr_game_hour(void);
int mr_game_clock(char date[16],char time[8],int show_year);
int mr_night_clock(void);
int mr_map_frame_ready(void);
int mr_game_content_bounds(Rect *box,Rect *status);
uint32_t mr_game_map_owner(void);
int mr_game_map_bounds(Rect *box);
// A toolbar shortcut is routed through the game's standard MenuSelect
// handler, using a position outside the guest's clickable desktop.
enum { MR_GEAR_MENU_X=QD_MAX_W+1 };
int plat_preferences_gear(void);
int mr_menu_bar_width(void);
typedef struct {
    Rect box;
    int length,selected,enabled,separator,checked;
    char text[256];
} MRMenuEntry;
int mr_menu_entries(int popup,MRMenuEntry *entries,int capacity);
typedef struct {
    uint32_t bar,panel,text,disabled,selected,selected_text,border,separator;
    int dark;
} MRMenuPalette;
MRMenuPalette mr_menu_palette(void);
int plat_system_dark_mode(void);

int mr_scroll_point(int horizontal,int direction,int *x,int *y);
int mr_can_pan(void);
int mr_menu_popup_bounds(Rect *box);
int mr_intro_content_bounds(Rect *box);
int mr_modal_bounds(Rect *box);
int mr_toolbar_bounds(Rect *box);
typedef struct { Rect box; uint32_t owner; int floating,modal,satellite; } MRWindowOverlay;
int mr_window_overlays(MRWindowOverlay *out,int capacity);
int mr_stock_page(uint32_t owner);
int mr_selected_stock(uint32_t owner);
void mr_request_stock_page(uint32_t owner,int page);
typedef struct { int count,x[3],y[3]; } MRTrackGuide;
extern MRTrackGuide mr_track_guide;
typedef struct { int x[4],y[4],valid; } MRMapOutline;
extern MRMapOutline mr_map_outline;
void mr_map_frame(const uint32_t *composed,uint32_t *frame,const Rect *region);
void mr_interpolate_train_frame(uint32_t *frame,double sample,const Rect *region);
int mr_dismiss_point(int *x,int *y);
int mr_has_floating_palette(void);
int mr_train_tool_open(void);
void mr_suppress_floating_palette(int suppressed);
int mr_floating_palette_suppressed(void);
typedef struct { Rect box; int length; uint32_t argb; char text[256]; } MRToolbarLabel;
int mr_toolbar_labels(MRToolbarLabel *labels,int capacity);
typedef struct { Rect box,layout; int length,paragraph; MRTextAlignment alignment; uint32_t argb,background; char text[256]; } MRInfoLabel;
int mr_capture_info_text(uint32_t base,int screen,Rect box,const uint8_t *text,int length,unsigned foreground);
int mr_capture_info_paragraph(uint32_t base,int screen,Rect box,const uint8_t *text,int length,unsigned foreground,MRTextAlignment alignment);
void mr_update_info_text(uint32_t base,int screen,Rect box,unsigned invert_mask);
int mr_info_labels(uint32_t owner,MRInfoLabel *labels,int capacity);
int mr_pixel_visible(uint32_t base,int x,int y);
void mr_compose_desktop(uint32_t *frame,int game_view);
void mr_compose_menu(uint32_t *frame);
void plat_audio_pcm(const uint8_t *samples,unsigned count);
void plat_defer_present(void);
void plat_idle_wait(void);
void plat_simulation_yield(void);
void plat_enable_display_settings(int enable);
enum { MR_MIN_FPS=30, MR_MAX_FPS=240, MR_DEFAULT_FPS=60 };
void plat_set_frame_options(int vsync,int fps);
int plat_get_vsync(void);
int plat_get_frame_limit(void);
void plat_set_smoothing(int enabled);
int plat_get_smoothing(void);
void plat_set_train_smoothing(int enabled);
int plat_get_train_smoothing(void);
int plat_get_modern_houses(void);
void plat_set_modern_music(int enabled);
void plat_toggle_lot_boundaries(void);
void plat_set_modern_houses(int enabled);
void plat_present(void);                         /* push qd_fb -> screen */
void plat_pump(void);                            /* poll OS events into the queue */
int  plat_quit_requested(void);
void plat_get_mouse(int *h, int *v);
int  plat_button(void);
int  plat_intro_wait(unsigned seconds);           /* true on a left click */
uint32_t plat_ticks(void);                        /* 1/60 s since start */
void plat_shutdown(void);
/* next event; fills a minimal EventRecord-ish; returns 1 if a real event */
int  plat_next_event(int *what, int *msg, int *modh, int *modv);

/* ---- allocation out of the guest heap (toolbox.c owns the bump heap) ---- */
uint32_t mr_alloc(uint32_t n);   /* 0 if the heap cannot satisfy it */

/* ---- File Manager (files.c). Register the files a title's media holds, then
 * the register-based File Manager traps serve them read-only. Forks are read
 * from the host on demand, so a CD-ROM's hundreds of megabytes stay on disk. */
void fs_add(const char *name, const char *type, const char *creator,
            const char *dpath, uint32_t dlen, const char *rpath, uint32_t rlen);
int  fs_trap(uint16_t w);        /* 1 if this trap was a File Manager call */
int  fs_dispatch(uint16_t w);    /* FSDispatch / HFSDispatch (selector in D0) */
void fs_add_preferences(const char *path);
int plat_preferences_path(char *path,unsigned capacity);
int plat_load_display_settings(int *width,int *height,int *zoom,int *smooth,int *fullscreen,int *german,int *toolbar_x,int *toolbar_y,int *speed,int *train_smoothing,int *modern_houses);
void plat_save_display_settings(int width,int height,int zoom,int smooth,int fullscreen,int german,int toolbar_x,int toolbar_y,int speed,int train_smoothing,int modern_houses);
int fs_select_document(const char *path,int save,char name[64]);
const char *fs_document_path(int refnum);
void fs_close_resfork(int refnum);
int fs_create_resfork(uint32_t namePtr);
int fs_write_resfork(int refnum,const uint8_t *data,uint32_t len);
void res_clear_file(int refnum);
int plat_page_setup(void);
int plat_print_map(const uint32_t *pixels,int width,int height);
int plat_choose_document(int save,const char *suggestion,char *path,unsigned capacity);
int  fs_open_resfork(uint32_t namePtr);  /* a document's own resource fork */

/* ---- TextEdit (textedit.c). The TERec lives in guest memory; a TEHandle
 * dereferences to it, so the guest reads teLength/selStart/hText directly. ---- */
uint32_t te_new(uint32_t destPtr, uint32_t viewPtr);   /* -> TEHandle */
void     te_dispose(uint32_t hTE);
void     te_set_text(uint32_t hTE, uint32_t src, int len);
uint32_t te_get_text(uint32_t hTE);                    /* -> the hText Handle */
void     te_calc(uint32_t hTE);                        /* reflow line starts */
void     te_update(uint32_t hTE);                      /* draw text + caret */
void     te_set_select(uint32_t hTE, int a, int b);
void     te_activate(uint32_t hTE, int on);
void     te_idle(uint32_t hTE);                        /* blink the caret */
void     te_click(uint32_t hTE, int h, int v, int extend);
void     te_key(uint32_t hTE, int ch);
void     te_insert(uint32_t hTE, uint32_t src, int len);
void     te_delete(uint32_t hTE);
void     te_cut(uint32_t hTE);
void     te_copy(uint32_t hTE);
void     te_paste(uint32_t hTE);
void     te_text_box(uint32_t src, int len, const Rect *box, int just);

#endif /* MACRECOMP_TOOLBOX_H */
