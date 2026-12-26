/* platform_sdl.c - SDL2 window + input for the Toolbox HAL.
 * Presents the 1-bit QuickDraw framebuffer (black on white) scaled up, and
 * turns SDL input into a tiny event queue the Event Manager shim reads. */
#include "macrecomp/language.h"
#include "macrecomp/toolbox.h"
#include "macrecomp/train_motion.h"
#include "macrecomp/residential.h"
#include "macrecomp/m68k.h"
#include "macrecomp/music.h"
#include <SDL.h>
#include "map_projection.h"
#include "rail_topology.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

static SDL_AudioDeviceID audio_device;
static int audio_started;static unsigned audio_underruns;
static SDL_Window   *win;
static SDL_Renderer *ren;
static SDL_Texture  *tex,*map_tex;
static SDL_Rect uploaded_map;
static uint32_t *uploaded_pixels;
static int g_scale = 2;
static int quit_req = 0;
static uint32_t start_ms;
static Uint64 pause_start,paused_ms;
static int paused;
uint64_t mr_scene_ticks(void){
    return (paused?pause_start:SDL_GetTicks64())-paused_ms;
}
static void toggle_pause(void){
    Uint64 now=SDL_GetTicks64();
    if(paused)paused_ms+=now-pause_start;
    else pause_start=now;
    paused=!paused;
    mr_music_pause(paused);
    if(audio_started&&audio_device)SDL_PauseAudioDevice(audio_device,paused);
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[pause] active=%d tick=%u scene=%llu wall=%llu\n",
        paused,plat_ticks(),(unsigned long long)mr_scene_ticks(),(unsigned long long)now);
}
void plat_pause_for_editor(void){
    if(mr_editor_mode||!mr_game_window_visible()||paused)return;
    toggle_pause();
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[pause] Construction Set opened\n");
}
static int zoom_level=1,effective_zoom,smooth_zoom=1,display_settings_enabled;
static int selected_width,selected_height,fullscreen_selected,current_language;
static int presentation_pending=1,train_smoothing_selected;
static int vsync_enabled=1,frame_limit=MR_DEFAULT_FPS;
int plat_get_vsync(void){return vsync_enabled;}
int plat_get_frame_limit(void){return frame_limit;}
static int simulation_speed=10,simulation_speed_initialized;
static const unsigned idle_interval_us[11]={16000,12000,9000,6500,4500,3000,2000,1250,750,350,125};
static int toolbar_selection_closed,toolbar_panel_was_open,dozer_active,show_properties;
static uint32_t *neutral_toolbar;
static int neutral_toolbar_width,neutral_toolbar_height;
static int toolbar_anchor_x,toolbar_anchor_y=-1;
static int toolbar_drag,toolbar_drag_x,toolbar_drag_y;
void plat_configure_toolbar(int x,int y){toolbar_anchor_x=x>=0&&x<=10000?x:0;toolbar_anchor_y=y>=0&&y<=10000?y:-1;}
static SDL_DisplayMode *resolution_modes;
static int resolution_count;
static int requested_window_width,requested_window_height;
void plat_configure_display(int width,int height,int fullscreen){
    selected_width=width;selected_height=height;fullscreen_selected=fullscreen!=0;
}
void plat_get_resolution(int *width,int *height){*width=selected_width;*height=selected_height;}
int plat_is_fullscreen(void){return fullscreen_selected;}
static int compare_modes(const void *a,const void *b){
    const SDL_DisplayMode *x=a,*y=b;
    if(x->w!=y->w)return x->w<y->w?-1:1;
    return x->h<y->h?-1:x->h>y->h;
}
int plat_refresh_resolution_modes(void){
    if(!win)return 0;
    int display=SDL_GetWindowDisplayIndex(win);if(display<0)display=0;
    int count=SDL_GetNumDisplayModes(display);
    if(count<0)count=0;
    SDL_DisplayMode *modes=calloc((size_t)count+1,sizeof *modes);
    if(!modes)return resolution_count;
    int n=0;
    for(int i=0;i<count;i++){
        SDL_DisplayMode mode;
        if(SDL_GetDisplayMode(display,i,&mode)!=0||mode.w<=0||mode.h<=0)continue;
        int duplicate=0;
        for(int j=0;j<n;j++)if(modes[j].w==mode.w&&modes[j].h==mode.h){
            if(mode.refresh_rate>modes[j].refresh_rate)modes[j]=mode;
            duplicate=1;break;
        }
        if(!duplicate)modes[n++]=mode;
    }
    SDL_DisplayMode desktop;
    if(SDL_GetDesktopDisplayMode(display,&desktop)==0){
        int found=0;for(int j=0;j<n;j++)if(modes[j].w==desktop.w&&modes[j].h==desktop.h)found=1;
        if(!found)modes[n++]=desktop;
    }
    qsort(modes,n,sizeof *modes,compare_modes);
    free(resolution_modes);resolution_modes=modes;resolution_count=n;
    if(getenv("MR_VIEW_TRACE")){
        fprintf(stderr,"[display] macOS display %d, %d distinct resolutions\n",display,n);
        for(int i=0;i<n;i++)fprintf(stderr,"[display] mode %d %dx%d\n",i,modes[i].w,modes[i].h);
    }
    return n;
}
int plat_resolution_at(int index,int *width,int *height){
    if(index<0||index>=resolution_count)return 0;
    *width=resolution_modes[index].w;*height=resolution_modes[index].h;return 1;
}

static int modern_houses_selected;
int plat_get_modern_houses(void){return modern_houses_selected;}
int plat_get_language(void){return current_language;}
static void store_display_settings(void){
    if(display_settings_enabled)plat_save_display_settings(selected_width,selected_height,zoom_level,smooth_zoom,fullscreen_selected,current_language,toolbar_anchor_x,toolbar_anchor_y,plat_get_simulation_speed(),plat_get_train_smoothing(),plat_get_modern_houses());
}
static int panel_percent=140,toolbar_percent=100,toolbar_bottom;
static int auto_hide_menu=1,rail_cursor=1,edge_scroll;
static void update_cursor(void);
static void show_game_menu(int mode);
int plat_auto_hide_menu(void){return auto_hide_menu;}
int plat_rail_cursor(void){return rail_cursor;}
int plat_edge_scroll(void){return edge_scroll;}
int plat_panel_percent(void){return panel_percent;}
int plat_toolbar_percent(void){return toolbar_percent;}
int plat_toolbar_bottom(void){return toolbar_bottom;}
void plat_set_ui_sizes(int panels,int toolbar,int bottom,int hide,int cursor,int scroll){
    auto_hide_menu=hide!=0;
    show_game_menu(0);
    rail_cursor=cursor!=0;
    edge_scroll=scroll!=0;
    toolbar_bottom=bottom!=0;
    if(toolbar_bottom)toolbar_drag=0;
    panel_percent=panels>=100&&panels<=150?panels:140;
    toolbar_percent=toolbar>=100&&toolbar<=150?toolbar:100;
    presentation_pending=1;
    store_display_settings();
    update_cursor();
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[ui] panels=%d toolbar=%d bottom=%d\n",panel_percent,toolbar_percent,toolbar_bottom);
}
void plat_set_modern_music(int enabled){
    mr_music_choose(enabled);
    store_display_settings();
    presentation_pending=1;
}
void plat_enable_display_settings(int enable){
    if(enable&&!display_settings_enabled){
        display_settings_enabled=1;atexit(store_display_settings);
    }
}
static void refresh_editor_title(void){
    if(!win||!mr_editor_mode)return;
    static const char *const zoom[]={
        "Map zoom","Kartenzoom","Zoom carte","Zoom del mapa",
        "地図ズーム","地图缩放","Kaartzoom","Ζουμ χάρτη","Zoom mappa"
    };
    _Static_assert(sizeof zoom/sizeof zoom[0]==MR_LANGUAGES,"title translations");
    char title[160];
    snprintf(title,sizeof title,"A-Train Construction Set 1.0 • %s %d×",zoom[current_language],zoom_level);
    SDL_SetWindowTitle(win,title);
}
void plat_set_language(int language){
    current_language=language>=0&&language<MR_LANGUAGES?language:MR_EN;
    refresh_editor_title();
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[language] selected=%d game=%d\n",current_language,mr_game_window_visible());
#ifdef __APPLE__
    extern void mr_menu_language_changed(void);
    mr_menu_language_changed();
#endif
    presentation_pending=1;store_display_settings();
}
int plat_get_simulation_speed(void){return simulation_speed_initialized?simulation_speed:-1;}
unsigned plat_simulation_idle_us(void){return idle_interval_us[simulation_speed];}
void plat_set_simulation_speed(int speed){
    if(speed<0)speed=0;if(speed>10)speed=10;
    simulation_speed_initialized=1;
    if(speed==simulation_speed)return;
    simulation_speed=speed;presentation_pending=1;
    mr_train_motion_cadence_changed();
    if(getenv("MR_SPEED_TRACE"))fprintf(stderr,"[speed] step=%d/10 interval=%u us\n",speed,idle_interval_us[speed]);
    store_display_settings();
}
void plat_toggle_lot_boundaries(void){
    mr_lot_boundaries=!mr_lot_boundaries;
    if(!mr_houses_enabled)mr_refresh_map();
    presentation_pending=1;store_display_settings();
}
static void preload_game_pictures(void);
void plat_set_modern_houses(int enabled){
    if(!!enabled==modern_houses_selected)return;
    dozer_active=show_properties=0;
    mr_houses_enable(enabled);
    modern_houses_selected=mr_houses_enabled;
    if(mr_houses_enabled&&ren){
        preload_game_pictures();
        mr_houses_preload(ren);
    }
    mr_train_motion_enable(train_smoothing_selected);
    mr_train_motion_reset();
    mr_refresh_map();presentation_pending=1;store_display_settings();
}
int plat_get_train_smoothing(void){return train_smoothing_selected;}
void plat_set_train_smoothing(int enabled){
    int was_enabled=mr_train_motion_enabled;
    mr_train_motion_enable(enabled);
    train_smoothing_selected=mr_train_motion_enabled;
    if(was_enabled!=train_smoothing_selected&&(train_smoothing_selected||mr_houses_enabled))mr_refresh_map();
    presentation_pending=1;store_display_settings();
}
int plat_get_smoothing(void){return smooth_zoom;}
void plat_set_smoothing(int enabled){smooth_zoom=enabled!=0;store_display_settings();}

static SDL_Rect view_area,map_frame;
static int map_floor(void);
static int map_top(void);
static int window_width,window_height;
static Rect content_bounds,status_bounds;
static double ui_scale=1.0;
static int game_presentation;
#include "frame_clock.inc"

void plat_set_frame_options(int vsync,int fps) {
    vsync=!!vsync;
    fps=SDL_clamp(fps,MR_MIN_FPS,MR_MAX_FPS);
    if(vsync==vsync_enabled&&fps==frame_limit)return;
    if(ren&&vsync!=vsync_enabled&&SDL_RenderSetVSync(ren,vsync)!=0){
        fprintf(stderr,"VSync: %s\n",SDL_GetError());
        return;
    }
    vsync_enabled=vsync;
    frame_limit=fps;
    if(ren)reset_frame_clock();
    presentation_pending=1;
    store_display_settings();
}
static int modal_pan;
#include "rail_cursor.inc"
static void update_view(void){
    if(!ren||!win)return;
    SDL_GetWindowSize(win,&window_width,&window_height);
    if(window_width<1||window_height<1)return;
    // SDL lays out the UI in window points. Metal already applies the
    // backing scale. Keep the same screen fraction above 1200 points too.
    ui_scale=fmax(1.,window_height/600.);
    game_presentation=mr_game_content_bounds(&content_bounds,&status_bounds);
    if(!game_presentation)show_game_menu(0);
    update_cursor();
    Rect map;
    if(game_presentation&&mr_game_map_bounds(&map)){
        content_bounds.left=map.left;content_bounds.top=map.top;
    }else{
        content_bounds=(Rect){0,0,QD_H,QD_W};status_bounds=(Rect){0,0,0,0};
    }
    int max_w=content_bounds.right-content_bounds.left;
    int max_h=content_bounds.bottom-content_bounds.top;
    int w=max_w,h=max_h;
    if(game_presentation){
        /* 1x is the largest map view at native window resolution that fills
         * its aspect ratio. Higher zoom levels crop the map independently. */
        if(w>window_width)w=window_width;
        if(h>window_height)h=window_height;
        if((int64_t)w*window_height>(int64_t)h*window_width)w=(int)((int64_t)h*window_width/window_height);
        else h=(int)((int64_t)w*window_height/window_width);
        w=(w+zoom_level-1)/zoom_level;h=(h+zoom_level-1)/zoom_level;
    }
    // Only count rows visible between permanent bars. At 1x the entire
    // backing map can fit in the window, including rows hidden by the dock.
    // Keep the zoom factor and use this same frame for drawing and input.
    int top=game_presentation?map_top():0;
    int floor_y=game_presentation?map_floor():window_height;
    map_frame=(SDL_Rect){0,top,window_width,SDL_max(1,floor_y-top)};
    h=(int)lround((double)h*map_frame.h/window_height);
    if(w<1)w=1;if(h<1)h=1;
    view_area.w=w;view_area.h=h;
    if(view_area.x<content_bounds.left)view_area.x=content_bounds.left;
    if(view_area.y<content_bounds.top)view_area.y=content_bounds.top;
    if(view_area.x+w>content_bounds.right)view_area.x=content_bounds.right-w;
    if(view_area.y+h>content_bounds.bottom)view_area.y=content_bounds.bottom-h;
    SDL_RenderSetLogicalSize(ren,window_width,window_height);
    effective_zoom=game_presentation?zoom_level:0;
    presentation_pending=1;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[view] window=%dx%d viewport=%dx%d+%d+%d zoom=%d map=%dx%d ui=%.2f fullscreen=%d\n",window_width,window_height,w,h,view_area.x,view_area.y,effective_zoom,max_w,max_h,ui_scale,fullscreen_selected);
}
static void zoom_at(int level,int x,int y){
    SDL_Rect old=view_area,frame=map_frame;
    zoom_level=level<1?1:level>5?5:level;
    update_view();
    if(game_presentation&&window_width>0&&frame.h>0){
        // Use the same pixel rounding as guest_mouse before clamping to the map.
        view_area.x=old.x+x*old.w/window_width-x*view_area.w/window_width;
        view_area.y=old.y+(y-frame.y)*old.h/frame.h-(y-map_frame.y)*view_area.h/map_frame.h;
        update_view();
    }
    refresh_editor_title();
    if(win&&getenv("MR_VIEW_TRACE"))fprintf(stderr,"[view] title=%s\n",SDL_GetWindowTitle(win));
    store_display_settings();
}
void plat_set_zoom(int level){zoom_at(level,window_width/2,window_height/2);}
int plat_get_zoom(void){return zoom_level;}
static int enter_fullscreen(void){
    SDL_DisplayMode *mode=NULL;
    for(int i=0;i<resolution_count;i++)if(resolution_modes[i].w==selected_width&&resolution_modes[i].h==selected_height){
        mode=&resolution_modes[i];break;
    }
    if(mode&&SDL_SetWindowDisplayMode(win,mode)==0){
        if(SDL_SetWindowFullscreen(win,SDL_WINDOW_FULLSCREEN)==0)return 1;
    }
    SDL_SetWindowDisplayMode(win,NULL);
    return SDL_SetWindowFullscreen(win,SDL_WINDOW_FULLSCREEN_DESKTOP)==0;
}
void plat_set_window_size(int width,int height){
    if(!win||width<=0||height<=0)return;
    selected_width=width;selected_height=height;
    if(fullscreen_selected){
        SDL_SetWindowFullscreen(win,0);
        if(!enter_fullscreen()){fullscreen_selected=0;SDL_SetWindowSize(win,width,height);}
    }else SDL_SetWindowSize(win,width,height);
    update_view();store_display_settings();
}
void plat_select_resolution(int index){
    int width,height;
    if(plat_resolution_at(index,&width,&height)){
        requested_window_width=width;
        requested_window_height=height;
        if(getenv("MR_VIEW_TRACE"))
            fprintf(stderr,"[display] requested=%dx%d paused=%d\n",width,height,paused);
    }
}
static void apply_requested_window_size(void){
    if(!requested_window_width||!requested_window_height)return;
    const int width=requested_window_width,height=requested_window_height;
    requested_window_width=requested_window_height=0;
    plat_set_window_size(width,height);
    if(getenv("MR_VIEW_TRACE"))
        fprintf(stderr,"[display] applied=%dx%d actual=%dx%d paused=%d\n",
                width,height,window_width,window_height,paused);
}
void plat_window_large(void){
    int display=SDL_GetWindowDisplayIndex(win);SDL_Rect bounds;
    if(display>=0&&SDL_GetDisplayUsableBounds(display,&bounds)==0)plat_set_window_size(bounds.w,bounds.h);
}
void plat_recreate_texture(void){
    if(!ren)return;
    SDL_Texture *new_tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,QD_W,QD_H);
    SDL_Texture *new_map=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,QD_W,QD_H);
    if(!new_tex||!new_map){fprintf(stderr,"Texture resize: %s\n",SDL_GetError());exit(1);}
    if(tex)SDL_DestroyTexture(tex);if(map_tex)SDL_DestroyTexture(map_tex);
    tex=new_tex;map_tex=new_map;
    uploaded_map=(SDL_Rect){0};
    SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_NONE);SDL_SetTextureBlendMode(map_tex,SDL_BLENDMODE_NONE);
    update_view();
}
void plat_fullscreen(void){
    if(!win)return;
    if(fullscreen_selected){
        SDL_SetWindowFullscreen(win,0);fullscreen_selected=0;
        SDL_SetWindowSize(win,selected_width,selected_height);
    }else{
        plat_refresh_resolution_modes();
        fullscreen_selected=enter_fullscreen();
    }
    reset_frame_clock();
    update_view();store_display_settings();
}

/* minimal event ring */
#define EVQ 64
static struct { int what, msg, h, v; } evq[EVQ];
static int evhead, evtail;
static void evpush(int what,int msg,int h,int v){
    int n=(evtail+1)%EVQ; if(n==evhead) return; evq[evtail].what=what; evq[evtail].msg=msg;
    evq[evtail].h=h; evq[evtail].v=v; evtail=n;
}
/* Synthetic-click state; see plat_inject_click. */
static int syn_x, syn_y, syn_down, syn_live,syn_pan;
static int pan_x_steps,pan_y_steps,right_drag,pan_x_remainder,pan_y_remainder;
static int right_pressed,right_moved,ignore_left_release,right_motion_x,right_motion_y;
static double drag_fraction_x,drag_fraction_y;
/* The press has to age on every way the guest can observe the mouse, not just
 * on the event queue: a title that tracks a click with Button()/GetMouse()
 * stops calling GetNextEvent while it waits, so a release timed off the event
 * loop alone never arrives and the button stays down for good. */
static void syn_tick(void){
    if(!syn_live) return;
    if(syn_down && !--syn_down) evpush(2/*mouseUp*/, 0, syn_x, syn_y);
    /* The position must stay pinned well past the release. A title tracks a
     * press in a tight loop and, on release, asks whether the mouse is STILL
     * over the control before it sends mouseUp -- HyperCard will not run a
     * button's script otherwise. That loop can ask thousands of times, so a
     * short pin expires mid-track and the click reads as "dragged off".
     * MRPIN tunes it. */
    else if(!syn_down){
        static long lim = -1;
        if(lim < 0){ const char *e = getenv("MRPIN"); lim = e ? atol(e) : 200000; }
        if(++syn_live > lim) syn_live = 0; }
}

int plat_open(const char *title, int scale){
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)!=0){ fprintf(stderr,"SDL:%s\n",SDL_GetError()); return 1; }
    g_scale = scale>0?scale:2;
    unsigned window_flags=SDL_WINDOW_ALLOW_HIGHDPI;
    window_flags|=getenv("MR_TEST_HIDDEN_WINDOW")?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN;
    win = SDL_CreateWindow(title?title:"macrecomp", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, selected_width?selected_width:QD_W*g_scale, selected_height?selected_height:QD_H*g_scale, window_flags);
    if(win)SDL_SetWindowMinimumSize(win,320,240);
    if(!win){ fprintf(stderr,"win:%s\n",SDL_GetError()); return 1; }
    // Naming the Metal backend disables SDL2-compat's batching by default.
    // Queue the complete pass instead of flushing after every draw call.
    SDL_SetHint(SDL_HINT_RENDER_BATCHING,"1");
    unsigned flags=SDL_RENDERER_ACCELERATED;
    if(vsync_enabled)flags|=SDL_RENDERER_PRESENTVSYNC;
    ren = SDL_CreateRenderer(win, -1, flags);
    if(ren) {
        SDL_RendererInfo info;SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"0");
        update_view();
        if(!SDL_GetRendererInfo(ren,&info)) fprintf(stderr,"Native renderer: %s\n",info.name);
    }
    if(!selected_width||!selected_height)SDL_GetWindowSize(win,&selected_width,&selected_height);
    plat_recreate_texture();
    plat_refresh_resolution_modes();
    if(fullscreen_selected&&!enter_fullscreen())fullscreen_selected=0;
    update_view();
    if(SDL_InitSubSystem(SDL_INIT_AUDIO)==0){
        SDL_AudioSpec want={0},have;
        want.freq=22200;want.format=AUDIO_U8;want.channels=1;want.samples=1024;
        audio_device=SDL_OpenAudioDevice(NULL,0,&want,&have,0);
        if(audio_device){fprintf(stderr,"Native audio: %d Hz, %d channel\n",have.freq,have.channels);}
        else fprintf(stderr,"Audio: %s\n",SDL_GetError());
    }
    reset_frame_clock();
    start_ms = SDL_GetTicks();
    plat_install_native_menus();
    return (ren&&tex&&map_tex)?0:1;
}

/* MRSHOT=<path> writes the framebuffer to a PGM on every present (overwriting),
 * so a run can be inspected without a display -- useful for CI and for capturing
 * a frame from a title that is sitting in a modal loop. */
static int screen_px(int x, int y);
static void shot(void){
    const char *path = getenv("MRSHOT");
    if(!path) return;
    /* Skip a blank frame, white or black. Every present overwrites this file,
     * so a title that clears or fills the screen on its way out would
     * otherwise replace the one frame worth keeping with an empty one -- and
     * HyperCard paints the screen solid black as it quits. */
    {   long on=0;
        for(int y=0;y<QD_H;y++) for(int x=0;x<QD_W;x++) if(screen_px(x,y)) on++;
        long total=(long)QD_W*QD_H;
        if(on==0 || on==total) return; }
    /* Write then rename: this runs on every present, so a run killed by a
     * timeout would otherwise leave a half-written file exactly when the
     * picture is wanted. */
    char tmp[300], real[300];
    /* MRSHOTSEQ=1 keeps every frame instead of overwriting. One frame cannot
     * tell "never drew" from "drew then lost it", and that is the whole
     * question when a dialog and a card fight over the screen. */
    {   static long seq; const char *q = getenv("MRSHOTSEQ");
        if(q && atoi(q)){ snprintf(real, sizeof real, "%s.%04ld", path, seq++); path = real; } }
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if(!f) return;
    fprintf(f, "P5\n%d %d\n255\n", QD_W, QD_H);
    for(int y=0;y<QD_H;y++) for(int x=0;x<QD_W;x++) fputc(screen_px(x,y) ? 0 : 255, f);
    fclose(f);
    remove(path); rename(tmp, path);
}

/* MRBMSHOT=<hexbase>:<rowbytes>:<height>:<path> writes a 1-bit bitmap out of
 * guest memory as a PGM. A title that draws its card into an offscreen buffer
 * and never blits it leaves the screen blank, and a blank screen cannot tell
 * you whether the drawing happened at all. This can. */
static void bmshot(void){
    const char *spec = getenv("MRBMSHOT");
    if(!spec) return;
    /* MRBMSHOT=scan: report the densest 4 KB blocks of the heap. "Nothing is on
     * screen" and "nothing was drawn anywhere" look identical from the
     * framebuffer; this tells them apart without guessing a buffer address. */
    if(!strcmp(spec, "scan")){
        static int n; if(++n != 400) return;   /* late enough to see the end state */
        struct { unsigned base, bits; } top[8] = {{0,0}};
        for(unsigned a = 0x800000u; a + 4096 < M.memsize && a < 0x1000000u; a += 4096){
            unsigned bits = 0;
            for(unsigned k = 0; k < 4096; k++){
                unsigned char c = M.mem[a+k];
                while(c){ bits += c & 1; c >>= 1; } }
            for(int i = 0; i < 8; i++) if(bits > top[i].bits){
                for(int j = 7; j > i; j--) top[j] = top[j-1];
                top[i].base = a; top[i].bits = bits; break; } }
        fprintf(stderr, "[bmscan] densest 4K blocks (of 32768 bits):\n");
        for(int i = 0; i < 8; i++) if(top[i].bits)
            fprintf(stderr, "  %06x  %u bits set (%.1f%%)\n",
                    top[i].base, top[i].bits, 100.0*top[i].bits/32768.0);
        return;
    }
    unsigned base=0, rb=0, h=0; char path[256];
    if(sscanf(spec, "%x:%u:%u:%255s", &base, &rb, &h, path) != 4) return;
    if(!rb || !h || rb > 4096 || h > 4096) return;
    /* Write then rename: this runs on every present, so a run ended by a
     * timeout would otherwise leave a half-written file exactly when the
     * picture is wanted. */
    char tmp[300];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if(!f) return;
    fprintf(f, "P5\n%u %u\n255\n", rb*8, h);
    for(unsigned y=0;y<h;y++) for(unsigned x=0;x<rb*8u;x++){
        unsigned a = base + y*rb + (x>>3);
        int bit = a < M.memsize ? (M.mem[a] >> (7-(x&7))) & 1 : 0;
        fputc(bit ? 0 : 255, f); }
    fclose(f);
    remove(path); rename(tmp, path);
}

/* QuickDraw and the title's own blitter now write the same bits, so the
 * presented frame is just that block. */
static int screen_px(int x, int y){ return qd_screen_get(x, y); }


static uint32_t composed[QD_MAX_W*QD_MAX_H],map_composed[QD_MAX_W*QD_MAX_H];
static void color_shot(void) {
    const char *path=getenv("MR_COLOR_SHOT");
    if(!path||!mr_color_screen_active()) return;
    static uint32_t last;
    uint32_t now=SDL_GetTicks();
    if(last&&now-last<100) return;
    last=now?now:1;
    char temporary[4096];
    if(snprintf(temporary,sizeof temporary,"%s.tmp",path)>=(int)sizeof temporary)return;
    FILE *f=fopen(temporary,"wb"); if(!f)return;
    const uint32_t *frame=composed;
    if(game_presentation){
        memcpy(map_composed,composed,(size_t)QD_W*QD_H*sizeof *map_composed);
        mr_compose_menu(map_composed);
        frame=map_composed;
    }
    fprintf(f,"P6\n%d %d\n255\n",QD_W,QD_H);
    for(int y=0;y<QD_H;y++) {
        unsigned char row[QD_W*3];
        for(int x=0;x<QD_W;x++) {
            uint32_t rgb=frame[y*QD_W+x];
            row[3*x]=rgb>>16;row[3*x+1]=rgb>>8;row[3*x+2]=rgb;
        }
        fwrite(row,1,sizeof row,f);
    }
    if(!fclose(f))rename(temporary,path);
}
static void update_game_view(void){
    if(!win)return;
    Rect bounds,status,map;
    int visible=mr_game_content_bounds(&bounds,&status);
    if(visible&&mr_game_map_bounds(&map)){bounds.left=map.left;bounds.top=map.top;}
    else bounds=(Rect){0,0,QD_H,QD_W};
    Rect modal;modal_pan=mr_modal_bounds(&modal);
    if(visible!=game_presentation||bounds.left!=content_bounds.left||bounds.top!=content_bounds.top||
       bounds.right!=content_bounds.right||bounds.bottom!=content_bounds.bottom||
       (visible&&(map_frame.y!=map_top()||map_frame.y+map_frame.h!=map_floor()))){
        if(visible!=game_presentation)view_area.x=view_area.y=0;
        update_view();
    }
}
static void intro_rects(SDL_Rect *source,SDL_Rect *dest){
    Rect b;
    double scale=fmin((double)window_width/QD_W,(double)window_height/QD_H);
    *source=(SDL_Rect){0,0,QD_W,QD_H};
    if(mr_intro_content_bounds(&b)){
        /* The startup picture and dialog are deliberately enlarged together.
         * Fit the entire active area at smaller resolutions so every button
         * remains reachable, regardless of the window's aspect ratio. */
        int left=b.left>6?b.left-6:0,top=b.top>6?b.top-6:0;
        int right=b.right+6<QD_W?b.right+6:QD_W;
        int bottom=b.bottom+6<QD_H?b.bottom+6:QD_H;
        *source=(SDL_Rect){left,top,right-left,bottom-top};
        scale=fmin(2.0*scale,fmin((double)window_width/source->w,(double)window_height/source->h));
    }
    int w=(int)lround(source->w*scale),h=(int)lround(source->h*scale);
    if(w<1)w=1;if(h<1)h=1;
    *dest=(SDL_Rect){(window_width-w)/2,(window_height-h)/2,w,h};
}

#include "picture_art.inc"
static int modern_toolbar(void){return plat_get_modern_houses()&&art_texture(2000)!=NULL;}
// In the bottom layout each original pair forms one column. The modern
// game has an extra column for demolition and the property overlay.
enum { DOCK_H=108, DOCK_STEP=78, DOCK_REPORT=150, DOCK_CONTROLS=210, DOCK_STATUS=260 };
static int dock_reports_x(void){
    int columns=(!mr_editor_mode&&modern_toolbar())?9:8;
    return 8+columns*DOCK_STEP+8+8;
}
static int dock_controls_x(void){return dock_reports_x()+2*DOCK_REPORT+8;}
static int dock_width(void){
    return dock_controls_x()+DOCK_CONTROLS+8+(mr_editor_mode?0:8+DOCK_STATUS);
}
static SDL_Rect dock_region(SDL_Rect body,int x,int y,int w,int h){
    return project_art((SDL_Rect){0,0,dock_width(),DOCK_H},body,(Rect){y,x,y+h,x+w});
}
// The combined status strip stays on the map when the top menu hides.
// Reserve its height when sizing or moving the vertical toolbar.
static int status_strip_height(void){
    if(mr_editor_mode||toolbar_bottom||!modern_toolbar())return 0;
    return (int)lround(23*ui_scale*toolbar_percent/100.);
}
static int toolbar_grip_height(void){return toolbar_bottom?0:(int)(((modern_toolbar()?15:8)*toolbar_percent/100.)*ui_scale+0.5);}
static int toolbar_top(void){return (int)(20*ui_scale+0.5)+2+toolbar_grip_height();}
static int toolbar_rect(SDL_Rect *source,SDL_Rect *dest){
    Rect b;
    if(!mr_toolbar_bounds(&b))return 0;
    *source=(SDL_Rect){b.left,b.top,b.right-b.left,b.bottom-b.top};
    if(source->w<=0||source->h<=0)return 0;
    if(toolbar_bottom){
        // The entire bottom edge is reserved, even when the height is
        // capped on a wide display. Never touch the saved floating anchor.
        int h=(int)lround(fmin(window_height*.20,
            (double)window_width*DOCK_H/dock_width()*toolbar_percent/100.));
        *dest=(SDL_Rect){0,window_height-h,window_width,h};
        return h>0;
    }
    double scale=ui_scale*toolbar_percent/100.;
    int top=toolbar_top();
    int modern=modern_toolbar();
    int width=modern?105:source->w,height=modern?375:source->h+18;
    if(!mr_editor_mode)height+=modern?44:18;
    int floor_y=window_height-status_strip_height();
    scale=fmin(scale,fmin((floor_y-top)/(double)height,window_width/(double)width));
    if(scale<=0)return 0;
    int w=(int)(width*scale+0.5),h=(int)(height*scale+0.5);
    int available_x=window_width-w,available_y=floor_y-h-top;
    int x=(int)((int64_t)available_x*toolbar_anchor_x/10000);
    int y=toolbar_anchor_y<0?(int)(b.top*ui_scale):top+(int)((int64_t)available_y*toolbar_anchor_y/10000);
    if(y<top)y=top;
    if(y+h>floor_y)y=floor_y-h;
    *dest=(SDL_Rect){x,y,w,h};
    return w>0&&h>0;
}
int plat_preferences_gear(void){
    SDL_Rect src,body;
    return game_presentation&&!mr_editor_mode&&modern_toolbar()&&toolbar_rect(&src,&body);
}
static int map_floor(void){
    SDL_Rect src,body;
    return toolbar_bottom&&toolbar_rect(&src,&body)?body.y:window_height;
}
static SDL_Rect toolbar_grip(SDL_Rect body){
    int h=toolbar_grip_height();
    return (SDL_Rect){body.x,body.y-h,body.w,h};
}
// The bar overlays the map. No viewport resize or pan on reveal.
enum { MENU_HIDDEN, MENU_EDGE, MENU_TAB };
static int menu_reveal;
static Uint32 menu_hide_at;
static void show_game_menu(int mode){
    menu_hide_at=0;
    if(menu_reveal==mode)return;
    menu_reveal=mode;
    presentation_pending=1;
    if(getenv("MR_MENU_RENDER_TRACE"))fprintf(stderr,"[menu-reveal] %s\n",
        mode==MENU_EDGE?"edge":mode==MENU_TAB?"tab":"hidden");
}
static int game_menu_auto(void){
    return game_presentation&&!mr_editor_mode&&auto_hide_menu;
}
static int map_top(void){
    // A temporarily revealed menu remains an overlay, so it never moves the map.
    return !game_menu_auto()&&mr_menu_bar_width()>0?(int)lround(20*ui_scale):0;
}
static int menu_rect(SDL_Rect *source,SDL_Rect *dest){
    Rect popup;
    if(game_menu_auto()&&!menu_reveal&&!mr_menu_popup_bounds(&popup))return 0;
    int width=mr_menu_bar_width();
    if(width<=0)return 0;
    if(width>QD_W)width=QD_W;
    int w=(int)(width*ui_scale+0.5);
    if(w>window_width)w=window_width;
    *source=(SDL_Rect){0,0,width,20};
    *dest=(SDL_Rect){0,0,w,(int)(20*ui_scale+0.5)};
    return 1;
}
static int popup_rect(SDL_Rect *source,SDL_Rect *dest){
    Rect b;
    if(!mr_menu_popup_bounds(&b))return 0;
    *source=(SDL_Rect){b.left,b.top,b.right-b.left,b.bottom-b.top};
    SDL_Rect bar_src,bar_dst;
    int x=(int)(b.left*ui_scale),y=(int)(20*ui_scale+0.5);
    if(menu_rect(&bar_src,&bar_dst))x=b.left*bar_dst.w/bar_src.w;
    int w=(int)(source->w*ui_scale+0.5),h=(int)(source->h*ui_scale+0.5);
    if(w>window_width)w=window_width;
    if(x+w>window_width)x=window_width-w;
    if(h>window_height-y)h=window_height-y;
    *dest=(SDL_Rect){x,y,w,h};
    return w>0&&h>0;
}
static int status_rect(SDL_Rect *source,SDL_Rect *dest){
    if(status_bounds.right<=status_bounds.left||status_bounds.bottom<=status_bounds.top)return 0;
    *source=(SDL_Rect){status_bounds.left,status_bounds.top,status_bounds.right-status_bounds.left,status_bounds.bottom-status_bounds.top};
    int strip=status_strip_height();
    if(strip){
        *dest=(SDL_Rect){0,window_height-strip,SDL_min(window_width,strip*21),strip};
        return 1;
    }
    SDL_Rect ts,td;int x=0;
    int w=(int)(source->w*ui_scale+0.5),h=(int)(source->h*ui_scale+0.5);
    if(toolbar_rect(&ts,&td)){
        if(toolbar_bottom)return 0; // the dock contains the game clock
        if(td.x<w&&td.y+td.h>window_height-h)x=td.x+td.w+4;
    }
    if(x+w>window_width)x=window_width-w;
    if(x<0)x=0;
    *dest=(SDL_Rect){x,window_height-h,w,h};
    return w>0&&h>0;
}
static int map_coordinates(SDL_Rect src,SDL_Rect dest,int *x,int *y);
static int inside_rect(SDL_Rect r,int x,int y);
static void pan_map(int dx,int dy);
static int ride_id=-1,ride_offer=-1,offer_x,offer_y;
static SDL_Rect ride_map;
static double ride_dx,ride_dy;
static SDL_Rect map_destination(void){
    if(ride_id>=0&&ride_map.w>0)return ride_map;
    return map_frame;
}
static void end_ride(void){
    if(ride_id>=0){
        pan_x_steps=pan_y_steps=pan_x_remainder=pan_y_remainder=0;
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[ride] stopped train=%d\n",ride_id+1);
    }
    ride_id=ride_offer=-1;ride_map=(SDL_Rect){0};ride_dx=ride_dy=0;
}
#include "satellite_layout.inc"
enum { PREF_W=444, PREF_H=332, PREF_FRAME_ROW=32 };
static int preferences_shape(SDL_Rect src,uint32_t owner){
    return src.w==261&&src.h==(mr_editor_mode?130:141)&&dlg_count(owner)==6;
}
static int overlay_rects(const MRWindowOverlay *window,SDL_Rect *source,SDL_Rect *dest){
    Rect b=window->box;
    *source=(SDL_Rect){b.left,b.top,b.right-b.left,b.bottom-b.top};
    if(source->w<=0||source->h<=0)return 0;
    SatLayout sat;
    if(sat_layout(window,&sat)){*dest=sat.outer;return 1;}
    int top=(int)(20*ui_scale+0.5)+2;
    SDL_Rect ts,td;
    int beside=window->floating&&!toolbar_bottom&&toolbar_rect(&ts,&td);
    int gap=(int)(12*ui_scale+0.5);
    int bottom=window->floating&&toolbar_bottom?map_floor()-gap:window_height;
    int left_space=beside?td.x-gap:0,right_space=beside?window_width-td.x-td.w-gap:window_width;
    // Keep satellite sizing independent. Use one scale for painting and
    // hit-testing and cap it to the free area on small displays.
    double scale=ui_scale*(window->satellite?1.:panel_percent/100.);
    SDL_Rect layout=*source;
    if(preferences_shape(layout,window->owner)){layout.w=PREF_W;layout.h=PREF_H;}
    int preferred_width=(int)(layout.w*scale+0.5);
    int on_left=beside&&right_space<preferred_width&&left_space>right_space;
    int available=on_left?left_space:right_space;
    if(available/(double)layout.w<scale)scale=available/(double)layout.w;
    scale=fmin(scale,(bottom-top)/(double)layout.h);
    if(scale<=0)return 0;
    int w=(int)(layout.w*scale+0.5),h=(int)(layout.h*scale+0.5);
    int x=beside?(on_left?td.x-gap-w:td.x+td.w+gap):(window_width-w)/2;
    int y=beside?td.y:(bottom-h)/2;
    if(window->floating&&toolbar_bottom){
        x=SDL_min(gap,window_width-w);
        y=bottom-h;
    }
    if(y<top)y=top;if(y+h>bottom)y=bottom-h;
    *dest=(SDL_Rect){x,y,w,h};
    return w>0&&h>0;
}
static int inside_rect(SDL_Rect r,int x,int y){
    return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;
}
// Shared geometry for rendering, mouse input and drag tests.
enum { DOZER_TOP=1196, DOZER_HEIGHT=134 };
static SDL_Rect toolbar_region(SDL_Rect body,int x,int y,int w,int h){
    int g=toolbar_grip_height();
    SDL_Rect panel={body.x,body.y-g,body.w,body.h+g};
    return project_art((SDL_Rect){0,0,574,mr_editor_mode?2132:2242+DOZER_HEIGHT},panel,(Rect){y,x,y+h,x+w});
}
static SDL_Rect panel_region(SDL_Rect body,int x,int y,int w,int h){
    if(!mr_editor_mode&&y>=DOZER_TOP)y+=DOZER_HEIGHT;
    return toolbar_region(body,x,y,w,h);
}
static SDL_Rect dock_icon(SDL_Rect body,int i){
    int col=i/2;
    return dock_region(body,8+col*DOCK_STEP+(col>=3?8:0),7+(i%2)*48,DOCK_STEP-2,46);
}
static SDL_Rect site_button(SDL_Rect body,int right){
    if(toolbar_bottom)return dock_icon(body,16+right);
    return toolbar_region(body,right?290:35,DOZER_TOP+5,250,124);
}
static SDL_Rect icon_art(int i){
    static const int top[]={91,244,392,539,672,802,932,1061};
    static const int height[]={144,141,139,125,125,122,121,134};
    return (SDL_Rect){(i%2)?290:35,top[i/2],250,height[i/2]};
}
static SDL_Rect icon_region(SDL_Rect body,int i){
    if(toolbar_bottom)return dock_icon(body,i);
    SDL_Rect a=icon_art(i);
    return panel_region(body,a.x,a.y,a.w,a.h);
}
static SDL_Rect report_region(SDL_Rect body,int i){
    if(toolbar_bottom){
        // The Macintosh edition supplies seven commands. The last row
        // spans both columns instead of leaving a false eighth button.
        return dock_region(body,dock_reports_x()+i/4*DOCK_REPORT,7+i%4*24,
                           (i==3?2:1)*DOCK_REPORT-2,22);
    }
    return panel_region(body,30,1230+107*i,514,97);
}
static SDL_Rect toolbar_item(SDL_Rect body,int i){
    return i<16?icon_region(body,i):report_region(body,i-16);
}
static int control_width(SDL_Rect row,int zoom){
    // Align both rows with the gear and rotation column.
    if(!mr_editor_mode&&modern_toolbar())return row.w/4;
    return zoom?row.w*140/510:row.w/5;
}
static int zoom_delta(SDL_Rect z,int x){
    int w=control_width(z,1);
    return x<z.x+w?-1:x>=z.x+z.w-w?1:0;
}
static SDL_Rect zoom_region(SDL_Rect body){
    if(toolbar_bottom)return dock_region(body,dock_controls_x(),mr_editor_mode?31:7,
                                        DOCK_CONTROLS-(modern_toolbar()?48:0),46);
    if(modern_toolbar())return panel_region(body,32,1979,396,98);
    int h=(int)(18*ui_scale*toolbar_percent/100.+0.5);
    return (SDL_Rect){body.x,body.y+body.h-(mr_editor_mode?1:2)*h,body.w,h};
}
static SDL_Rect speed_region(SDL_Rect body){
    if(mr_editor_mode)return (SDL_Rect){0};
    if(toolbar_bottom)return dock_region(body,dock_controls_x(),55,DOCK_CONTROLS-(modern_toolbar()?48:0),46);
    if(modern_toolbar())return panel_region(body,32,2089,396,98);
    SDL_Rect z=zoom_region(body);z.y+=z.h;return z;
}
static SDL_Rect speed_button(SDL_Rect row,int plus){
    int w=control_width(row,0);
    return (SDL_Rect){row.x+(plus?row.w-w:0),row.y,w,row.h};
}
static SDL_Rect classic_area(SDL_Rect body){
    body.h=zoom_region(body).y-body.y;return body;
}
static int map_coordinates(SDL_Rect src,SDL_Rect dest,int *x,int *y);
static int toolbar_input(SDL_Rect src,SDL_Rect body,int *x,int *y){
    if(!inside_rect(body,*x,*y))return 0;
    if(!modern_toolbar()&&!toolbar_bottom){
        if(map_coordinates(src,classic_area(body),x,y))return 1;
    }else{
        for(int i=0;i<23;i++){
            SDL_Rect cell=toolbar_item(body,i);
            Rect r;
            if(inside_rect(cell,*x,*y)&&mr_toolbar_cell(i<16?i/2:i-8,i%2,&r)){
                *x=(r.left+r.right)/2;*y=(r.top+r.bottom)/2;return 1;
            }
        }
    }
    *x=*y=-1;return 1;
}
static SDL_Rect turn_region(SDL_Rect body){
    if(toolbar_bottom)return dock_region(body,dock_controls_x()+DOCK_CONTROLS-46,mr_editor_mode?31:7,46,46);
    return panel_region(body,438,1979,104,98);
}
// Project ground tracks first, then apply height in screen space. Both
// scheduled flights and passing wildlife follow the rotating map camera.
#include "airport_flight.inc"
extern const unsigned char *mr_render_flyer(int,double,double,double,int,double,double,int);
static SDL_Texture *air_texture,*rescue_texture;
static double bay_time=-1.;
static int responding_bay=-1;
extern const unsigned char *mr_render_tower(double seconds,int night);
static SDL_Texture *air_layer(int pixels){
    SDL_Texture *layer=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,pixels,pixels);
    if(!layer)return NULL;
    SDL_SetTextureScaleMode(layer,SDL_ScaleModeLinear);
    SDL_SetTextureBlendMode(layer,SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD,
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD));
    return layer;
}
static int prepare_air_texture(void){
    if(!air_texture)air_texture=air_layer(256);
    return air_texture!=NULL;
}
void mr_tower_roof(int left,int top){
    if(!prepare_air_texture())return;
    const unsigned char *pixels=mr_render_tower(mr_scene_ticks()*.001,mr_rail_light_level()>100);
    if(!pixels||SDL_UpdateTexture(air_texture,NULL,pixels,1024))return;
    SDL_SetTextureAlphaMod(air_texture,255);
    SDL_SetTextureColorMod(air_texture,255,255,255);
    float sx=(float)window_width/view_area.w,sy=(float)window_height/view_area.h;
    SDL_FRect b={left*sx,(top-8)*sy,32*sx,32*sy};
    mr_map_copy(ren,air_texture,NULL,&b);
}
void mr_airport_bay(int left,int top,int cell){
    if(!prepare_air_texture())return;
    double t=cell==responding_bay?bay_time:-1.;
    const unsigned char *pixels=mr_render_firehouse(mr_map_turn,mr_rail_light_level()>100,t);
    if(!pixels||SDL_UpdateTexture(air_texture,NULL,pixels,1024))return;
    SDL_SetTextureAlphaMod(air_texture,255);
    SDL_SetTextureColorMod(air_texture,255,255,255);
    float sx=(float)window_width/view_area.w,sy=(float)window_height/view_area.h;
    SDL_FRect b={left*sx,(top-15)*sy,32*sx,32*sy};
    mr_map_copy(ren,air_texture,NULL,&b);
}
static SDL_Point map_centre(void){
    int x=content_bounds.left+(32-(int16_t)m68k_r16(mr_editor_mode?0xfa09e:0xfab2c))*32;
    int y=content_bounds.top+(56-(int16_t)m68k_r16(mr_editor_mode?0xfa09c:0xfab2a))*8;
    return (SDL_Point){x,y};
}
static void draw_flyer(int kind,double x,double y,double vx,double vy,int turn,
                       double altitude,double t,double gear,double pitch,int side,double response,int variant){
    for(int k=0;k<((mr_map_turn-turn+4)%4);k++){
        double old=x;x=-y;y=old;old=vx;vx=-vy;vy=old;
    }
    int night=mr_rail_light_level()>100;
    SDL_Point centre=map_centre();
    x+=centre.x-view_area.x;
    y=y*.5+centre.y-view_area.y-altitude;
    double dx=altitude*5/13,dy=altitude;
    // A fire engine on the taxiway can still be visible with the jet off screen.
    int responding=side&&response>=-6.&&response<RESCUE_DURATION;
    int margin=responding?RESCUE_RADIUS:22;
    if(x+dx< -margin||y+dy< -margin||x>view_area.w+margin||y>view_area.h+margin)return;
    if(!prepare_air_texture())return;
    double len=hypot(vx,vy);
    const unsigned char *pixels=mr_render_flyer(kind,vx/len,vy/len,t,night,pitch,gear,variant);
    if(!pixels||SDL_UpdateTexture(air_texture,NULL,pixels,1024))return;
    float sx=(float)window_width/view_area.w,sy=(float)window_height/view_area.h;
    int high=kind==3||kind==4;
    double radius=16*(high?1/(1+.0045*fmax(0.,altitude-13)):1);
    SDL_FRect b={(x-radius)*sx,(y-radius)*sy,2*radius*sx,2*radius*sy};
    int shade=mr_rail_light_level();
    double shadow_alpha=kind==3?15.:23.;
    if(high)shadow_alpha+=48.*exp(-altitude/12.);
    if(shade<220&&x+dx<view_area.w+20&&y+dy<view_area.h+20){
        SDL_SetTextureColorMod(air_texture,0,0,0);
        // High aircraft cast a faint, diffuse shadow. Keep the low-altitude
        // rotorcraft and bird shadows as sharp as before.
        int taps=high?1:0;
        double blur=high?altitude*.015:0;
        for(int i=-taps;i<=taps;i++)for(int j=-taps;j<=taps;j++){
            int weight=high?(i?1:2)*(j?1:2):1;
            int opacity=(int)lround((high?shadow_alpha/16.:43.)*weight*(220-shade)/220.);
            if(!opacity)continue;
            SDL_FRect shadow=b;shadow.x+=sx*(dx+i*blur);shadow.y+=sy*(dy+j*blur);
            SDL_SetTextureAlphaMod(air_texture,opacity);
            mr_map_copy(ren,air_texture,NULL,&shadow);
        }
    }
    SDL_SetTextureAlphaMod(air_texture,255);
    SDL_SetTextureColorMod(air_texture,255-shade*134/255,255-shade*118/255,255-shade*73/255);
    mr_map_copy(ren,air_texture,NULL,&b);
    if(responding){
        if(!rescue_texture)rescue_texture=air_layer(RESCUE_PIXELS);
        if(!rescue_texture)return;
        pixels=mr_render_rescue(vx/len,vy/len,t,pitch,night,side,response);
        if(!pixels||SDL_UpdateTexture(rescue_texture,NULL,pixels,4*RESCUE_PIXELS))return;
        double extent=radius*RESCUE_RADIUS/16.;
        SDL_FRect scene={(x-extent)*sx,(y-extent)*sy,2*extent*sx,2*extent*sy};
        mr_map_copy(ren,rescue_texture,NULL,&scene);
    }
}
// Update once per frame. Drawing may replay a frame and can occur on
// either side of the airport facades, depending on the camera angle.
// A runway visit and a passing jet share one slot. Let a flight
// finish before starting the other, including when a runway is built.
static struct {
    Uint64 next,started;
    unsigned seed;
    int kind,turn,active;
    double x,y,reach,sign,slope,altitude;
} air;
static int is_airliner(int kind){return kind==3||kind==4;}
static AirportFlight runway_plane;
static int runway_visible,runway_paint;
static double runway_time;
static void prepare_runway_flight(void){
    runway_visible=0;
    static int runway=-1,flight,first_turn,rescue_in,phase;
    static unsigned first_paint;
    const char *test_rescue=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_AIRPORT_RESCUE"):NULL;
    static Uint64 arrival,check;
    bay_time=-1.;responding_bay=-1;
    if(!modern_toolbar()||!mr_houses_enabled||!game_presentation){
        runway=-1;check=0;return;
    }
    Uint64 now=mr_scene_ticks();
    if(runway>=0||now>=check){
        int cell=runway_start(mr_track_map(),runway);
        check=now+250; // Avoid scanning an empty map every frame.
        if(cell!=runway){
            runway=cell;arrival=now;flight=0;phase=-1;
            first_paint=(unsigned)(SDL_GetPerformanceCounter()>>9)%JET_PAINTS;
            rescue_in=test_rescue?0:(int)((SDL_GetPerformanceCounter()>>8)%10);
            first_turn=(SDL_GetPerformanceCounter()>>8)&1;
            if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[airport] runway=%d scene=%llu\n",cell,(unsigned long long)now);
        }
    }
    if(runway>=0&&now>=arrival){
        if(air.active&&is_airliner(air.kind)){arrival=now;return;}
        // Each pair gets one straight departure and one turnaround, in
        // random order. Decide only once, independent of camera or FPS.
        int turn_back=first_turn^(flight&1);
        AirportFlight plane;
        double elapsed=(now-arrival)*.001;
        int rescue=rescue_in==0;
        int kind=rescue?3:3+(flight&1);
        // A complete rotation visits every paint scheme on both aircraft
        // sizes. Neither camera changes nor the ground stop changes paint.
        int paint=(first_paint+flight*3u)%JET_PAINTS;
        if(test_rescue&&rescue){
            // Isolated runtime tests can start on final approach.
            double rate=1.,start=-4.;
            sscanf(test_rescue,"%lf,%lf,%d,%d",&rate,&start,&turn_back,&paint);
            airport_flight(runway,0,turn_back,kind,1,paint,&plane);
            elapsed=elapsed*rate+start-plane.response;
        }
        if(airport_flight(runway,elapsed,turn_back,kind,rescue,paint,&plane)){
            if(rescue&&plane.response>=0&&plane.response<BAY_CLOSED){
                // The firehouse is one tile off the midfield taxiway.
                int apron=runway;
                for(int i=0;i<4;i++)apron=mr_next_cell(apron,5);
                responding_bay=mr_next_cell(apron,7);
                bay_time=plane.response;
            }
            if(rescue&&getenv("MR_VIEW_TRACE")){
                double s=plane.response;
                int current=s<0?0:s<FOAM_START?1:s<FIRE_OUT?2:s<BAY_CLOSED?3:s<RESCUE_DURATION?4:plane.height<.1?5:6;
                if(current!=phase){
                    static const char *const names[]={"approach","dispatch","foam","extinguished","clear","ready","airborne"};
                    fprintf(stderr,"[airport] rescue=%s seconds=%.2f altitude=%.1f\n",names[current],s,plane.height);
                    phase=current;
                }
            }
            runway_visible=1;
            runway_plane=plane;runway_time=elapsed;runway_paint=paint;
        }else{
            if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[airport] departure=%s\n",turn_back?"turn":"straight");
            if(rescue)rescue_in=next_rescue();
            rescue_in--;phase=-1;
            flight++;
            if(!(flight&1))first_turn=(SDL_GetPerformanceCounter()>>8)&1;
            arrival=now+16000;
        }
    }

}

void mr_runway_flight(int behind){
    if(!runway_visible)return;
    AirportFlight plane=runway_plane;
    // At 180 and 270 degrees the terminal lies between the camera and
    // runway. Use the actual roof pixels to hide the far wing and foam.
    int obscured=mr_map_turn>=2&&plane.height<12.;
    if(behind!=obscured)return;
    double clearance=plane.kind==3?2.25:1.55;
    draw_flyer(plane.kind,plane.x,plane.y,plane.vx,plane.vy,0,
               plane.height+clearance,runway_time,plane.gear,plane.pitch,
               plane.fire_side,plane.response,runway_paint);
}
static void air_traffic(void){
    if(!modern_toolbar()||!mr_houses_enabled||!game_presentation){
        air.active=0;air.next=0;return;
    }
    Uint64 now=mr_scene_ticks();
    const char *test=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_OVERFLIGHT"):NULL;
    const char *crossing=test?getenv("MR_TEST_CROSSING"):NULL;
    if(!air.next&&!air.active){
        air.seed=(unsigned)SDL_GetPerformanceCounter();
        air.next=now+18000+air.seed%16000;
    }
    int night=mr_rail_light_level()>100;
    SDL_Point centre=map_centre();
    int px=centre.x,py=centre.y;
    if(!air.active){
        if((!test||crossing)&&now<air.next&&(!crossing||air.started))return;
        air.seed=1664525u*air.seed+1013904223u;
        unsigned draw=(air.seed>>8)%10;
        air.kind=test?atoi(test):draw<6?(night?2:(int)(draw%2)):draw==6?5:draw==7&&!night?4:3;
        if(air.kind<0||air.kind>5)return;
        if(runway_visible&&is_airliner(air.kind)){
            air.next=now+1000;
            return;
        }
        air.sign=(air.seed&1)?1:-1;
        air.turn=mr_map_turn;air.started=now;air.active=1;
        air.x=view_area.x+view_area.w*.5-px;
        // Ground position rotates with the map. Project altitude vertically
        // afterwards, in map units, so zoom cannot lower a plane onto a roof.
        static const double minimum_height[]={13,13,13,112,76,13};
        air.altitude=minimum_height[air.kind];
        if(!test&&is_airliner(air.kind))air.altitude+=(air.seed>>9)%17;
        air.y=2*(view_area.y+view_area.h*(test?.5:.31+((air.seed>>16)%37)*.01)-py+air.altitude);
        // The map spans 128 by 112 half-cells, 16 units each. Keep
        // the route in the launch axes even when the camera rotates.
        double half_width=16*(air.turn&1?56:64);
        double half_height=16*(air.turn&1?64:56);
        // Include the sprite and projected altitude after a quarter turn.
        air.reach=half_width+2*(air.altitude+24);
        air.slope=((air.seed>>24)/255.-.5)*.49;
        if(!test||crossing){
            double limit=half_height-32;
            air.x=fmax(-half_width,fmin(half_width,air.x));
            air.y=fmax(-limit,fmin(limit,air.y));
            // Fit a crossing through the target without leaving the map early.
            double low=fmax((air.y-limit)/(air.x+half_width+1),(-limit-air.y)/(half_width-air.x+1));
            double high=fmin((air.y+limit)/(air.x+half_width+1),(limit-air.y)/(half_width-air.x+1));
            air.slope=fmax(low,fmin(high,air.slope));
        }
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[air] type=%d night=%d turn=%d height=%.0f\n",air.kind,night,air.turn,air.altitude);
    }
    static const double speed[]={42.,60.,34.,83.,55.,47.};
    double t=(now-air.started)*.001;
    double travel=crossing?t*air.reach*atof(crossing):t*speed[air.kind];
    double u=test&&!crossing?air.sign*12*sin(t*.4):air.sign*(travel-air.reach)-air.x;
    if((!test||crossing)&&travel>2*air.reach){
        if(crossing)fprintf(stderr,"[air-end] kind=%d x=%.1f edge=%d\n",air.kind,air.x+u,16*(air.turn&1?56:64));
        air.next=now+55000+(air.seed>>2)%59000;air.active=0;return;
    }
    double sway=air.kind<3?19:air.kind==5?7:1;
    double x=air.x+u,y=air.y+air.slope*u+sway*sin(u*.023);
    double vx=air.sign,vy=air.sign*(air.slope+.023*sway*cos(u*.023));
    unsigned variant=air.seed>>17;
    if(test&&strchr(test,','))variant=atoi(strchr(test,',')+1);
    draw_flyer(air.kind,x,y,vx,vy,air.turn,air.altitude,t,0.,0.,0,0.,variant);
}
static void turn_view(void){
    if(!modern_toolbar()||!mr_houses_enabled||!mr_map_frame_ready()||mr_train_motion_update_active())return;
    // Rotate around the map centre. Keep the point in the middle of
    // the viewport fixed unless it would expose the outside of the map.
    SDL_Point centre=map_centre();
    int px=centre.x,py=centre.y;
    static int anchor_x,anchor_y,last_x,last_y,last_zoom,last_px,last_py;
    if(!mr_map_turn||view_area.x!=last_x||view_area.y!=last_y||last_zoom!=zoom_level||px!=last_px||py!=last_py){
        anchor_x=view_area.x+view_area.w/2-px;
        anchor_y=2*(view_area.y+view_area.h/2-py);
    }
    int old=anchor_x;anchor_x=-anchor_y;anchor_y=old;
    mr_map_turn=(mr_map_turn+1)&3;
    view_area.x=px+anchor_x-view_area.w/2;
    view_area.y=py+anchor_y/2-view_area.h/2;
    update_view();
    last_x=view_area.x;last_y=view_area.y;last_zoom=zoom_level;last_px=px;last_py=py;
    mr_train_motion_turn();mr_houses_reset();mr_refresh_map();presentation_pending=1;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[turn] angle=%d centre=%d,%d view=%d,%d\n",mr_map_turn*90,px,py,last_x,last_y);
}
static SDL_Rect gear_region(SDL_Rect body){
    SDL_Rect b=turn_region(body);
    b.y=speed_region(body).y;
    return b;
}
static void toolbar_icon_frame(SDL_Rect b){
    SDL_SetRenderDrawColor(ren,1,25,32,255);SDL_RenderFillRect(ren,&b);
    SDL_Rect inner={b.x+1,b.y+1,b.w-2,b.h-2};
    SDL_SetRenderDrawColor(ren,2,76,76,255);SDL_RenderFillRect(ren,&inner);
    SDL_SetRenderDrawColor(ren,51,157,150,255);SDL_RenderDrawRect(ren,&inner);
}
static void draw_gear_button(SDL_Rect body){
    SDL_Rect b=gear_region(body);
    toolbar_icon_frame(b);
    // Eight teeth around an open hub. Keep the pitch circle round even
    // when the dock is wider than its design aspect ratio.
    const float cx=b.x+.5f*b.w,cy=b.y+.5f*b.h,r=.36f*SDL_min(b.w,b.h);
    SDL_Vertex v[8*4*2];
    int indices[8*4*6];
    SDL_Color gold={255,210,72,255};
    for(int i=0;i<32;i++){
        double t=(i/4+((double[]){-.24,-.14,.14,.24})[i%4])*M_PI/4;
        float dx=r*cos(t),dy=r*sin(t),rim=i%4==1||i%4==2?1.f:.74f;
        v[2*i]=(SDL_Vertex){{cx+rim*dx,cy+rim*dy},gold,{0}};
        v[2*i+1]=(SDL_Vertex){{cx+.35f*dx,cy+.35f*dy},gold,{0}};
        for(int j=0;j<6;j++)indices[6*i+j]=(2*i+(int[]){0,2,3,0,3,1}[j])%64;
    }
    SDL_RenderGeometry(ren,NULL,v,64,indices,192);
}
static void draw_turn_button(SDL_Rect body){
    SDL_Rect b=turn_region(body);
    toolbar_icon_frame(b);
    // Circular arrow with a four-position compass dot, drawn at output resolution.
    float cx=b.x+.5f*b.w,cy=b.y+.51f*b.h,r=.302f*SDL_min(b.w,b.h);
    SDL_Vertex v[40*6+3];int count=0;
    SDL_Color gold={255,210,72,255};
    for(int i=0;i<40;i++){
        for(int j=0;j<6;j++){
            int k=(int[]){0,1,2,0,2,3}[j];
            double t=.4+(i+(k==1||k==2))*5.16/40;
            float radius=r*(k>=2?.69f:1.04f);
            v[count++]=(SDL_Vertex){{cx+radius*cos(t),cy+radius*sin(t)},gold,{0,0}};
        }
    }
    v[count++]=(SDL_Vertex){{cx+.09f*r,cy-.29f*r},gold,{0,0}};
    v[count++]=(SDL_Vertex){{cx+1.02f*r,cy-.18f*r},gold,{0,0}};
    v[count++]=(SDL_Vertex){{cx+1.03f*r,cy-1.10f*r},gold,{0,0}};
    SDL_RenderGeometry(ren,NULL,v,count,NULL,0);
    int s=SDL_min(b.w,b.h)/8;
    SDL_Rect dot={(int)(cx+r*.31f*((int[]){0,1,0,-1})[mr_map_turn])-s/2,
                  (int)(cy+r*.31f*((int[]){-1,0,1,0})[mr_map_turn])-s/2,s,s};
    SDL_SetRenderDrawColor(ren,255,243,210,255);SDL_RenderFillRect(ren,&dot);
}
static int toolbar_control(int x,int y){
    SDL_Rect src,body;Rect popup;
    if(!game_presentation||mr_menu_popup_bounds(&popup)||!toolbar_rect(&src,&body))return 0;
    SDL_Rect z=zoom_region(body);
    int turn=modern_toolbar()&&inside_rect(turn_region(body),x,y);
    SDL_Rect speed=speed_region(body);
    int sites=modern_toolbar()&&!mr_editor_mode;
    int gear=sites&&inside_rect(gear_region(body),x,y);
    int dozer=sites&&inside_rect(site_button(body,0),x,y);
    int properties=sites&&inside_rect(site_button(body,1),x,y);
    if(!gear&&!dozer&&!properties&&!turn&&!inside_rect(z,x,y)&&!inside_rect(speed,x,y))return 0;
    MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
    for(int i=0;i<n;i++){
        SDL_Rect area;
        if(overlay_rects(&windows[i],&src,&area)&&inside_rect(area,x,y))return 0;
    }
    if(gear){
        if(!modal_pan&&mr_can_pan()&&!paused){
            show_game_menu(MENU_HIDDEN);
            evpush(1,0,MR_GEAR_MENU_X,10);
        }
        return 1;
    }
    if(properties){
        if(mr_can_pan()&&!modal_pan&&!paused){
            show_properties=!show_properties;
            presentation_pending=1;
            if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[ownership] visible=%d\n",show_properties);
        }
        return 1;
    }
    if(dozer){
        if(!mr_can_pan()||modal_pan||paused)return 1;
        if(mr_has_floating_palette()&&!mr_queue_close_tool())return 1;
        end_ride();dozer_active=!dozer_active;
        toolbar_selection_closed=1;presentation_pending=1;
        return 1;
    }
    if(inside_rect(speed,x,y)){
        for(int plus=0;plus<2;plus++)if(inside_rect(speed_button(speed,plus),x,y))
            plat_set_simulation_speed(simulation_speed+(plus?1:-1));
        return 1;
    }
    if(turn){turn_view();return 1;}
    int delta=zoom_delta(z,x);
    if(delta&&zoom_level+delta>=1&&zoom_level+delta<=5)plat_set_zoom(zoom_level+delta);
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[toolbar] zoom delta=%d level=%d\n",delta,zoom_level);
    return 1;
}
static void draw_toolbar_grip(SDL_Rect body){
    SDL_Rect grip=toolbar_grip(body);
    SDL_SetRenderDrawColor(ren,199,200,170,255);SDL_RenderFillRect(ren,&grip);
    SDL_SetRenderDrawColor(ren,106,108,84,255);SDL_RenderDrawRect(ren,&grip);
    int line=grip.w/3;if(line<4)line=4;
    int x=grip.x+(grip.w-line)/2,y=grip.y+grip.h/2;
    SDL_SetRenderDrawColor(ren,119,120,99,255);
    SDL_RenderDrawLine(ren,x,y-1,x+line,y-1);
    SDL_RenderDrawLine(ren,x,y+1,x+line,y+1);
}
static int start_toolbar_drag(int x,int y){
    if(toolbar_bottom)return 0;
    SDL_Rect source,body;Rect popup;
    if(!game_presentation||modal_pan||mr_menu_popup_bounds(&popup)||!toolbar_rect(&source,&body)||!inside_rect(toolbar_grip(body),x,y))return 0;
    toolbar_drag=1;toolbar_drag_x=x-body.x;toolbar_drag_y=y-body.y;
    syn_live=syn_down=syn_pan=0;
    return 1;
}
static void move_toolbar(int x,int y){
    SDL_Rect source,body;if(!toolbar_rect(&source,&body))return;
    int top=toolbar_top(),range_x=window_width-body.w,range_y=window_height-status_strip_height()-body.h-top;
    x-=toolbar_drag_x;y-=toolbar_drag_y+top;
    if(x<0)x=0;if(x>range_x)x=range_x;
    if(y<0)y=0;if(y>range_y)y=range_y;
    toolbar_anchor_x=range_x>0?(int)((int64_t)x*10000/range_x):0;
    toolbar_anchor_y=range_y>0?(int)((int64_t)y*10000/range_y):0;
    presentation_pending=1;
}
static void finish_toolbar_drag(void){
    if(!toolbar_drag)return;
    toolbar_drag=0;store_display_settings();
    SDL_Rect source,body;
    if(getenv("MR_VIEW_TRACE")&&toolbar_rect(&source,&body))fprintf(stderr,"[toolbar] position %d,%d size %dx%d anchor %d,%d\n",body.x,body.y,body.w,body.h,toolbar_anchor_x,toolbar_anchor_y);
}
static int map_coordinates(SDL_Rect src,SDL_Rect dest,int *x,int *y){
    if(!inside_rect(dest,*x,*y))return 0;
    *x=src.x+(*x-dest.x)*src.w/dest.w;
    *y=src.y+(*y-dest.y)*src.h/dest.h;
    return 1;
}
static int panel_mouse(uint32_t owner,SDL_Rect dest,int *x,int *y);
static void guest_mouse(int *x,int *y){
    SDL_Rect source,dest;
    if(!game_presentation){
        intro_rects(&source,&dest);
        if(!map_coordinates(source,dest,x,y))*x=*y=-1;
        return;
    }
    if(popup_rect(&source,&dest)&&map_coordinates(source,dest,x,y))return;
    if(menu_rect(&source,&dest)){
        if(map_coordinates(source,dest,x,y))return;
        if(*y<dest.h){*x=source.w;*y=0;return;}
    }
    MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
    for(int i=n-1;i>=0;i--)if(overlay_rects(&windows[i],&source,&dest)){
        SatLayout a;
        if(panel_mouse(windows[i].owner,dest,x,y))return;
        if(sat_layout(&windows[i],&a)?sat_mouse(source,&a,x,y):map_coordinates(source,dest,x,y))return;
    }
    if(toolbar_rect(&source,&dest)&&toolbar_input(source,dest,x,y))return;
    if(status_rect(&source,&dest)&&map_coordinates(source,dest,x,y))return;
    dest=map_destination();
    if(mr_houses_enabled&&inside_rect(dest,*x,*y)&&
       mr_arrow_input(view_area.x+(*x+.5-dest.x)*view_area.w/dest.w,
                      view_area.y+(*y+.5-dest.y)*view_area.h/dest.h,x,y))return;
    map_coordinates(view_area,dest,x,y);
}
static double text_luminance(uint32_t rgb){
    static double linear[256];static int ready;
    if(!ready){
        for(int i=0;i<256;i++){
            double c=i/255.0;linear[i]=c<=0.04045?c/12.92:pow((c+0.055)/1.055,2.4);
        }
        ready=1;
    }
    return 0.2126*linear[(rgb>>16)&255]+0.7152*linear[(rgb>>8)&255]+0.0722*linear[rgb&255];
}
static double text_contrast(uint32_t ink,uint32_t background){
    double a=text_luminance(ink),b=text_luminance(background);
    return a>b?(a+0.05)/(b+0.05):(b+0.05)/(a+0.05);
}
static uint32_t readable_ink(uint32_t ink,uint32_t background){
    double contrast=text_contrast(ink,background);
    if(contrast>=4.5)return ink;
    uint32_t best=text_contrast(0xffffffffu,background)>text_contrast(0xff000000u,background)?0xffffffffu:0xff000000u;
    int r=(ink>>16)&255,g=(ink>>8)&255,b=ink&255;
    int lo=r<g?r:g;lo=lo<b?lo:b;int hi=r>g?r:g;hi=hi>b?hi:b;
    /* Muted controls remain visually muted, with a readable contrast. */
    if(lo>22&&hi<235&&hi-lo<48){
        if(contrast>=3.5)return ink;
        int target=best&255;
        for(int i=1;i<=16;i++){
            uint32_t adjusted=0xff000000u|((r+(target-r)*i/16)<<16)|((g+(target-g)*i/16)<<8)|(b+(target-b)*i/16);
            if(text_contrast(adjusted,background)>=3.5)return adjusted;
        }
    }
    return best;
}
typedef struct {
    SDL_Texture *texture;
    int width,height,length,paragraph,logical_height;
    MRTextAlignment alignment;
    uint32_t argb;
    char text[1024];
} LabelTexture;
static LabelTexture label_textures[32];
static void draw_toolbar_labels(SDL_Rect src,SDL_Rect dest){
    MRToolbarLabel labels[32];
    int count=mr_toolbar_labels(labels,32),out_w=0,out_h=0;
    SDL_GetRendererOutputSize(ren,&out_w,&out_h);
    double scale=(double)out_w/window_width;
    if((double)out_h/window_height<scale)scale=(double)out_h/window_height;
    if(scale<=0)return;
    for(int i=0;i<count;i++){
        MRToolbarLabel *label=&labels[i];Rect modal,overlap;
        label->length=mr_localize_text(label->text,label->length);
        if(modal_pan&&mr_modal_bounds(&modal)&&rect_sect(&modal,&label->box,&overlap))continue;
        SDL_Rect box={
            dest.x+(label->box.left-src.x)*dest.w/src.w,
            dest.y+(label->box.top-src.y)*dest.h/src.h,
            (label->box.right-label->box.left)*dest.w/src.w,
            (label->box.bottom-label->box.top)*dest.h/src.h
        };
        int width=(int)(box.w*scale+0.5),height=(int)(box.h*scale+0.5);
        if(width<2||height<2)continue;
        int sx=label->box.left,sy=(label->box.top+label->box.bottom)/2;
        uint32_t bg=sx>=0&&sx<QD_W&&sy>=0&&sy<QD_H?composed[(size_t)sy*QD_W+sx]:0xffccccaa;
        if(modern_toolbar()){
            int row=-1;
            for(int j=0;j<7;j++){
                Rect button;
                if(mr_toolbar_cell(j+8,0,&button)&&sy>=button.top&&sy<button.bottom){row=j;break;}
            }
            if(row<0)continue;
            SDL_Rect line=report_region(dest,row);
            int disabled=(label->argb&0xffffffu)>0x404040u;
            if(disabled){
                SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(ren,0,23,30,125);SDL_RenderFillRect(ren,&line);
                SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
            }
            box=panel_region(dest,146,1248+107*row,337,61);
            width=(int)(box.w*scale+0.5);height=(int)(box.h*scale+0.5);
            label->argb=disabled?0xff94aaa4u:0xffffebc6u;
        }else label->argb=readable_ink(label->argb,bg);
        LabelTexture *cached=&label_textures[i];
        if(!cached->texture||cached->width!=width||cached->height!=height||cached->argb!=label->argb||
           cached->length!=label->length||memcmp(cached->text,label->text,label->length)){
            uint32_t *pixels=malloc((size_t)width*height*4);
            if(!pixels)continue;
            int ok=modern_toolbar()?plat_ttf_linebox(pixels,width,height,label->text,label->length,label->argb):
                                    plat_ttf_textbox(pixels,width,height,label->text,label->length,label->argb);
            if(!ok){free(pixels);continue;}
            SDL_Texture *texture=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,width,height);
            if(texture&&SDL_UpdateTexture(texture,NULL,pixels,width*4)==0){
                SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(texture,SDL_ScaleModeLinear);
                if(cached->texture)SDL_DestroyTexture(cached->texture);
                *cached=(LabelTexture){.texture=texture,.width=width,.height=height,.length=label->length,.argb=label->argb};
                memcpy(cached->text,label->text,label->length+1);
                if(getenv("MR_TTF_TRACE"))fprintf(stderr,"[ttf] %.*s %dx%d\n",label->length,label->text,width,height);
            }else if(texture)SDL_DestroyTexture(texture);
            free(pixels);
        }
        if(cached->texture){
            /* The compact indexed framebuffer also contains the fallback
             * glyph. Replace only the label's interior, not its bevel. */
            if(!modern_toolbar()&&sx>=0&&sx<QD_W&&sy>=0&&sy<QD_H){
                SDL_SetRenderDrawColor(ren,(bg>>16)&255,(bg>>8)&255,bg&255,255);
                SDL_RenderFillRect(ren,&box);
            }
            SDL_RenderCopy(ren,cached->texture,NULL,&box);
        }
    }
}
enum { INFO_TEXTURE_CAP=512 };
typedef struct { LabelTexture label;uint64_t used; } InfoTexture;
static InfoTexture info_textures[INFO_TEXTURE_CAP];
static uint64_t info_generation;
static SDL_Texture *info_texture(const MRInfoLabel *label,int width,int height){
    const char *text=label->paragraph?mr_localized_message(label->text,label->length):label->text;
    int length=text==label->text?label->length:(int)strlen(text);
    int logical_height=label->layout.bottom-label->layout.top;
    if(length>=(int)sizeof info_textures[0].label.text||logical_height<=0)return NULL;
    InfoTexture *entry=NULL,*oldest=&info_textures[0];
    for(int i=0;i<INFO_TEXTURE_CAP;i++){
        InfoTexture *candidate=&info_textures[i];LabelTexture *c=&candidate->label;
        if(c->texture&&c->width==width&&c->height==height&&c->argb==label->argb&&
           c->length==length&&c->alignment==label->alignment&&c->paragraph==label->paragraph&&
           c->logical_height==logical_height&&!memcmp(c->text,text,length)){
            candidate->used=++info_generation;return c->texture;
        }
        if(!c->texture&&!entry)entry=candidate;
        if(candidate->used<oldest->used)oldest=candidate;
    }
    if(!entry)entry=oldest;
    uint32_t *pixels=malloc((size_t)width*height*4);
    if(!pixels)return NULL;
    int rendered=label->paragraph?plat_ttf_paragraph(pixels,width,height,text,length,label->argb,label->alignment,10.5*height/logical_height):
                                 plat_ttf_aligned_box(pixels,width,height,text,length,label->argb,label->alignment);
    if(!rendered){free(pixels);return NULL;}
    SDL_Texture *texture=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,width,height);
    if(!texture||SDL_UpdateTexture(texture,NULL,pixels,width*4)!=0){
        if(texture)SDL_DestroyTexture(texture);free(pixels);return NULL;
    }
    free(pixels);
    SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(texture,SDL_ScaleModeLinear);
    if(entry->label.texture)SDL_DestroyTexture(entry->label.texture);
    entry->label=(LabelTexture){.texture=texture,.width=width,.height=height,.length=length,.alignment=label->alignment,.argb=label->argb,.paragraph=label->paragraph,.logical_height=logical_height};
    memcpy(entry->label.text,text,length);entry->label.text[length]=0;entry->used=++info_generation;
    if(getenv("MR_TTF_TRACE"))fprintf(stderr,"[info-ttf] %.*s %dx%d\n",length,text,width,height);
    return texture;
}
static SDL_Rect menu_transform(Rect box,SDL_Rect source,SDL_Rect dest){
    int left=dest.x+(box.left-source.x)*dest.w/source.w;
    int top=dest.y+(box.top-source.y)*dest.h/source.h;
    int right=dest.x+(box.right-source.x)*dest.w/source.w;
    int bottom=dest.y+(box.bottom-source.y)*dest.h/source.h;
    return (SDL_Rect){left,top,right-left,bottom-top};
}
static void fill_menu_rect(SDL_Rect box,uint32_t color){
    SDL_SetRenderDrawColor(ren,(color>>16)&255,(color>>8)&255,color&255,255);
    SDL_RenderFillRect(ren,&box);
}
static void format_funds(char buf[32],int64_t amount){
    char digits[24];
    snprintf(digits,sizeof digits,"%lld",(long long)amount);
    int end=(int)strlen(digits),at=0;
    for(int i=0;i<end;i++){
        if(i>(digits[0]=='-')&&!((end-i)%3))buf[at++]=',';
        buf[at++]=digits[i];
    }
    buf[at]=0;
}
static const char *ui_word(const char *key){
    return mr_extra_string(key,(int)strlen(key));
}
static const char *ui_choice(const char *const names[]){
    return current_language<MR_JA?names[current_language]:ui_word(names[0]);
}
static const char *funds_label(int cash){
    static const char *const names[][4]={{"Company assets","Firmenverm\232gen","Actifs","Activos"},
                                         {"Cash","Bargeld","Liquidit\216s","Efectivo"}};
    return ui_choice(names[cash]);
}
static void draw_funds(SDL_Rect menu,MRMenuPalette colors,double sx,double sy){
    int room=window_width-menu.w-menu.h/2;
    if(mr_editor_mode||room<menu.h*3||!game_presentation||!mr_track_map()||toolbar_bottom||status_strip_height())return;
    char assets[32],cash[32],text[128];
    int64_t value=mr_company_assets();
    int32_t available=(int32_t)m68k_r32(0xfaa10);
    format_funds(assets,value);format_funds(cash,available);
    const char *labels[]={funds_label(0),funds_label(1)};
    snprintf(text,sizeof text,"%s  %s     %s  %s",labels[0],assets,labels[1],cash);
    int height=menu.h-2;
    if(room<mr_text_columns(text)*height*.44)
        snprintf(text,sizeof text,"%s  %s",labels[0],assets);
    if(room<mr_text_columns(text)*height*.39)snprintf(text,sizeof text,"%s",assets);
    SDL_Rect box={window_width-room-menu.h/3,1,room,height};
    MRInfoLabel label={.layout={0,0,18,240},.alignment=MR_TEXT_RIGHT,.argb=colors.text};
    label.length=snprintf(label.text,sizeof label.text,"%s",text);
    SDL_Texture *img=info_texture(&label,(int)lround(box.w*sx),(int)lround(box.h*sy));
    if(img)SDL_RenderCopy(ren,img,NULL,&box);
    if(getenv("MR_MENU_RENDER_TRACE")){
        static int64_t old_assets,old_cash;
        if(old_assets!=value||old_cash!=available){
            fprintf(stderr,"[funds] market=%lld cash=%d\n",(long long)value,available);
            old_assets=value;old_cash=available;
        }
    }
}
/* Present the menu as native-resolution geometry and cached Core Text
 * glyphs. The same guest rectangles still drive MenuSelect and hover. */
static void draw_native_menu(int popup,SDL_Rect source,SDL_Rect dest){
    MRMenuEntry entries[255];
    int count=mr_menu_entries(popup,entries,255),out_w=0,out_h=0;
    if(!count||SDL_GetRendererOutputSize(ren,&out_w,&out_h)!=0)return;
    double scale_x=(double)out_w/window_width,scale_y=(double)out_h/window_height;
    if(scale_x<=0||scale_y<=0)return;
    MRMenuPalette colors=mr_menu_palette();
    SDL_Rect panel=popup?dest:(SDL_Rect){0,0,window_width,dest.h};
    fill_menu_rect(panel,popup?colors.panel:colors.bar);
    if(getenv("MR_MENU_RENDER_TRACE")){
        static int last_dark=-1;
        if(last_dark!=colors.dark){
            fprintf(stderr,"[menu-appearance] %s\n",colors.dark?"dark":"light");
            last_dark=colors.dark;
        }
    }
    SDL_Rect old_clip;int clipped=SDL_RenderIsClipEnabled(ren);
    SDL_RenderGetClipRect(ren,&old_clip);
    SDL_RenderSetClipRect(ren,&panel);
    for(int i=0;i<count;i++){
        MRMenuEntry *e=&entries[i];Rect box=e->box;
        SDL_Rect row=menu_transform(box,source,dest);
        uint32_t ink=e->selected?colors.selected_text:e->enabled?colors.text:colors.disabled;
        if(e->selected)fill_menu_rect(row,colors.selected);
        if(e->separator){
            Rect line={box.top+9,box.left+5,box.top+10,box.right-5};
            SDL_Rect rule=menu_transform(line,source,dest);
            rule.h=1;fill_menu_rect(rule,colors.separator);continue;
        }
        if(e->checked){
            Rect mark={box.top+5,box.left+4,box.top+14,box.left+13};
            SDL_Rect m=menu_transform(mark,source,dest);
            SDL_FPoint check[3]={{m.x+0.12f*m.w,m.y+0.55f*m.h},
                                 {m.x+0.40f*m.w,m.y+0.83f*m.h},
                                 {m.x+0.93f*m.w,m.y+0.14f*m.h}};
            SDL_SetRenderDrawColor(ren,(ink>>16)&255,(ink>>8)&255,ink&255,255);
            SDL_RenderDrawLinesF(ren,check,3);
        }
        Rect text_box={box.top+1,box.left+(popup?16:7),box.bottom,box.right-3};
        SDL_Rect target=menu_transform(text_box,source,dest);
        int width=(int)lround(target.w*scale_x),height=(int)lround(target.h*scale_y);
        if(width<2||height<2||e->length<=0)continue;
        MRInfoLabel label={.layout=text_box,.length=e->length,.alignment=MR_TEXT_LEFT,.argb=ink};
        memcpy(label.text,e->text,e->length+1);
        SDL_Texture *texture=info_texture(&label,width,height);
        if(!texture)texture=info_texture(&label,target.w,target.h);
        if(texture)SDL_RenderCopy(ren,texture,NULL,&target);
        if(getenv("MR_MENU_RENDER_TRACE")){
            static unsigned traces[2];
            if(traces[popup]++<180)fprintf(stderr,"[native-menu] %s text=%.*s glyph=%dx%d box=%d,%d,%d,%d selected=%d enabled=%d\n",
                                   popup?"popup":"bar",e->length,e->text,width,height,target.x,target.y,target.w,target.h,e->selected,e->enabled);
        }
    }
    if(!popup)draw_funds(dest,colors,scale_x,scale_y);
    SDL_SetRenderDrawColor(ren,(colors.border>>16)&255,(colors.border>>8)&255,colors.border&255,255);
    if(popup)SDL_RenderDrawRect(ren,&panel);
    else SDL_RenderDrawLine(ren,0,panel.h-1,panel.w-1,panel.h-1);
    SDL_RenderSetClipRect(ren,clipped?&old_clip:NULL);
}

/* Grow isolated labels and spacious control captions without touching
 * their surrounding linework. Adjacent columns retain a common baseline. */
static int info_row_clear(const MRInfoLabel *label,const MRInfoLabel *labels,int count,
                          SDL_Rect source,int y){
    Rect b=label->layout;
    if(y<source.y||y>=source.y+source.h||y<0||y>=QD_H)return 0;
    if(b.left<source.x||b.right>source.x+source.w||b.left<0||b.right>QD_W)return 0;
    for(int i=0;i<count;i++){
        const MRInfoLabel *other=&labels[i];
        if(other->box.top>y+3)break;
        if(other!=label&&y>=other->layout.top-1&&y<other->layout.bottom+1&&
           b.left<other->layout.right&&b.right>other->layout.left)return 0;
    }
    for(int x=b.left;x<b.right;x++)
        if(composed[(size_t)y*QD_W+x]!=label->background)return 0;
    return 1;
}
static void info_row_growth(const MRInfoLabel *labels,int count,int begin,int end,
                            int row_top,SDL_Rect source,int *above,int *below){
    *above=*below=0;
    if(labels[begin].paragraph)return;
    int centered=1;
    for(int i=begin;i<end;i++)if(labels[i].alignment!=MR_TEXT_CENTER)centered=0;
    int goal=end-begin==1||centered?12:10;
    int extra=3,up=2,down=2;
    for(int i=begin;i<end;i++){
        const MRInfoLabel *label=&labels[i];
        int h=label->layout.bottom-label->layout.top;
        int available=goal-h;
        if(available<extra)extra=available;
        if(extra<=0)return;
        int top=row_top+label->layout.top-label->box.top;
        int j=0;while(j<up&&info_row_clear(label,labels,count,source,top-j-1))j++;
        up=j;
        j=0;while(j<down&&info_row_clear(label,labels,count,source,top+h+j))j++;
        down=j;
    }
    if(up+down>extra){
        int preferred=(extra+1)/2;
        if(up>preferred&&down>=extra-preferred)up=preferred;
        if(up+down>extra)down=extra-up;
    }
    *above=up;*below=down;
}
static int compare_info_rows(const void *a,const void *b){
    const MRInfoLabel *x=a,*y=b;
    if(x->box.top!=y->box.top)return x->box.top-y->box.top;
    return x->box.left-y->box.left;
}
static void draw_info_labels(uint32_t owner,SDL_Rect source,SDL_Rect dest){
    static MRInfoLabel labels[1024];
    int count=mr_info_labels(owner,labels,1024),out_w=0,out_h=0;
    SDL_GetRendererOutputSize(ren,&out_w,&out_h);
    double scale=(double)out_w/window_width;
    if((double)out_h/window_height<scale)scale=(double)out_h/window_height;
    if(scale<=0||source.w<=0||source.h<=0)return;
    qsort(labels,(size_t)count,sizeof labels[0],compare_info_rows);
    int row_top=0,row_end=0,row_above=0,row_below=0;
    for(int i=0;i<count;i++){
        MRInfoLabel *label=&labels[i];
        if(i>=row_end){
            row_end=i+1;
            while(!label->paragraph&&row_end<count&&!labels[row_end].paragraph&&labels[row_end].box.top-label->box.top<=2)row_end++;
            row_top=labels[i+(row_end-i)/2].box.top;
            row_above=row_below=0;
            if(game_presentation&&owner!=mr_game_map_owner())
                info_row_growth(labels,count,i,row_end,row_top,source,&row_above,&row_below);
        }
        if(!label->paragraph)label->length=mr_localize_text(label->text,label->length);
        Rect r=label->box;
        if(r.left<source.x||r.top<source.y||r.right>source.x+source.w||r.bottom>source.y+source.h)continue;
        SDL_Rect box={
            dest.x+(r.left-source.x)*dest.w/source.w,
            dest.y+(r.top-source.y)*dest.h/source.h,
            (r.right-r.left)*dest.w/source.w,
            (r.bottom-r.top)*dest.h/source.h
        };
        Rect layout=label->layout;
        layout.top-=row_above;layout.bottom+=row_below;
        int aligned_top=dest.y+(row_top+layout.top-r.top-source.y)*dest.h/source.h;
        int aligned_bottom=dest.y+(row_top+layout.bottom-r.top-source.y)*dest.h/source.h;
        SDL_Rect aligned={
            dest.x+(layout.left-source.x)*dest.w/source.w,aligned_top,
            (layout.right-layout.left)*dest.w/source.w,aligned_bottom-aligned_top
        };
        if(aligned.x<dest.x)aligned.x=dest.x;
        if(aligned.x+aligned.w>dest.x+dest.w)aligned.w=dest.x+dest.w-aligned.x;
        if(aligned.y<dest.y)aligned.y=dest.y;
        if(aligned.y+aligned.h>dest.y+dest.h)aligned.y=dest.y+dest.h-aligned.h;
        int width=(int)(aligned.w*scale+0.5),height=(int)(aligned.h*scale+0.5);
        if(width<2||height<2)continue;
        label->argb=readable_ink(label->argb,label->background);
        label->layout=layout;
        if(getenv("MR_INFO_SIZE_TRACE")&&(row_above||row_below)){
            static unsigned traces;
            if(traces++<300)fprintf(stderr,"[info-size] %.*s line=%d -> %d output=%dx%d\n",
                                   label->length,label->text,r.bottom-r.top,layout.bottom-layout.top,width,height);
        }
        SDL_Texture *texture=info_texture(label,width,height);
        if(texture){
            uint32_t bg=label->background;
            SDL_SetRenderDrawColor(ren,(bg>>16)&255,(bg>>8)&255,bg&255,255);
            SDL_RenderFillRect(ren,&box);
            SDL_RenderCopy(ren,texture,NULL,&aligned);
            if(getenv("MR_INFO_LAYOUT_TEST")&&!game_presentation){
                static unsigned lines;
                if(lines++<32)fprintf(stderr,"[readable] %.*s ink=%08x bg=%08x contrast=%.2f width=%d textwidth=%d alignment=%d\n",
                    label->length,label->text,label->argb,bg,text_contrast(label->argb,bg),aligned.w,box.w,label->alignment);
            }
        }
    }
}

#include "satellite_draw.inc"
#include "window_skin.inc"

#include "dozer_button.inc"
static void toolbar_background(SDL_Rect body){
    SDL_Texture *artwork=art_texture(2000);
    if(mr_editor_mode){
        SDL_Rect panel=panel_region(body,0,0,574,2132);
        SDL_RenderCopy(ren,artwork,NULL,&panel);return;
    }
    SDL_Rect top=panel_region(body,0,0,574,DOZER_TOP);
    SDL_Rect lower=panel_region(body,0,DOZER_TOP,574,2132-DOZER_TOP);
    SDL_Rect gap={body.x,top.y+top.h,body.w,lower.y-top.y-top.h};
    SDL_RenderCopy(ren,artwork,&(SDL_Rect){0,0,574,DOZER_TOP},&top);
    SDL_RenderCopy(ren,artwork,&(SDL_Rect){0,1980,574,98},&gap);
    SDL_RenderCopy(ren,artwork,&(SDL_Rect){0,DOZER_TOP,574,2132-DOZER_TOP},&lower);
    draw_dozer(site_button(body,0));
    draw_properties_button(site_button(body,1));
    // Repeat the empty part of the frame above the brass foot, without
    // stretching the buttons or moving the grip.
    SDL_Rect foot=panel_region(body,0,2190,574,52);
    SDL_Rect strip=panel_region(body,0,2080,574,110);
    strip.h=foot.y-strip.y;
    SDL_RenderCopy(ren,artwork,&(SDL_Rect){0,1980,574,98},&strip);
    SDL_RenderCopy(ren,artwork,&(SDL_Rect){0,2080,574,52},&foot);
}
// Extra controls in the classic mode share the original toolbar palette.
// Draw square bevels at native resolution so the additional buttons remain
// readable at every display size.
static void classic_control_button(SDL_Rect box,int plus,int enabled){
    if(box.w<4||box.h<4)return;
    const int edge=(int)fmax(1.,round(ui_scale));
    fill_art(box,0x000000);
    SDL_Rect inside=inset(box,edge);
    fill_art(inside,0xccccaa);
    fill_art((SDL_Rect){inside.x,inside.y,inside.w,edge},0xffffff);
    fill_art((SDL_Rect){inside.x,inside.y,edge,inside.h},0xffffff);
    fill_art((SDL_Rect){inside.x,inside.y+inside.h-edge,inside.w,edge},0x999977);
    fill_art((SDL_Rect){inside.x+inside.w-edge,inside.y,edge,inside.h},0x999977);
    int radius=(int)fmax(1.,fmin(box.w,box.h)*.22),stroke=(int)fmax(1.,round(ui_scale));
    int x=box.x+box.w/2,y=box.y+box.h/2;
    uint32_t ink=enabled?0xff000000:0xff777766;
    fill_menu_rect((SDL_Rect){x-radius,y-stroke/2,2*radius+1,stroke},ink);
    if(plus)fill_menu_rect((SDL_Rect){x-stroke/2,y-radius,stroke,2*radius+1},ink);
}
static void draw_classic_controls(SDL_Rect row,int zoom,const char *label){
    if(!row.h||!row.w)return;
    int side=control_width(row,zoom);
    fill_art(row,0x999977);
    SDL_Rect center={row.x+side,row.y,row.w-2*side,row.h};
    fill_art(inset(center,1),0xccccaa);
    sat_caption(inset(center,(int)fmax(2,row.h*.16)),label,MR_TEXT_CENTER,0xff000000);
    for(int plus=0;plus<2;plus++){
        SDL_Rect box=zoom?(SDL_Rect){row.x+(plus?row.w-side:0),row.y,side,row.h}:speed_button(row,plus);
        int enabled=zoom?(plus?zoom_level<5:zoom_level>1):(plus?simulation_speed<10:simulation_speed>0);
        classic_control_button(inset(box,1),plus,enabled);
    }
}
// Render the zoom value as text at the final size. A pre-rendered
// strip would scale the digits independently in X and Y.
static void draw_toolbar_control(SDL_Rect row,int zoom){
    if(row.w<5||row.h<2)return;
    char label[48];
    if(zoom)snprintf(label,sizeof label,"%dx",zoom_level);
    else snprintf(label,sizeof label,"%s %d",sat_string("Speed:"),simulation_speed);
    if(!modern_toolbar()){
        draw_classic_controls(row,zoom,label);
        return;
    }
    fill_art(row,0x073135);
    int w=control_width(row,zoom);
    int space=row.w-2*w;
    int h=SDL_min((row.h*2+1)/3,zoom?space*3/4:space*3/10);
    SDL_Rect caption={row.x+w+2,row.y+(row.h-h)/2,space-4,h};
    sat_caption(caption,label,MR_TEXT_CENTER,CREAM);
    for(int plus=0;plus<2;plus++){
        SDL_Rect b={row.x+(plus?row.w-w:0),row.y,w,row.h};
        int enabled=zoom?(plus?zoom_level<5:zoom_level>1):(plus?simulation_speed<10:simulation_speed>0);
        well(b,enabled?PRIMARY:DISABLED);
        int s=(int)fmin(b.h,b.w)/4,t=s/2+1;
        int x=b.x+b.w/2,y=b.y+b.h/2;
        uint32_t ink=enabled?INK:0xff9aafab;
        fill_menu_rect((SDL_Rect){x-s,y-t/2,2*s,t},ink);
        if(plus)fill_menu_rect((SDL_Rect){x-t/2,y-s,t,2*s},ink);
    }
}
static int mouse_over_ui(int x,int y);
#include "train_ride.inc"
#include "toolbar_hints.inc"
#include "bottom_toolbar.inc"
// Name the actual operation before the click. In particular a vacant
// company lot can look identical to ordinary grass after track removal.
static void draw_dozer_hint(void){
    if(!dozer_active||modal_pan||paused||!mr_can_pan()||SDL_GetMouseFocus()!=win)return;
    int x,y;SDL_GetMouseState(&x,&y);
    if(mouse_over_ui(x,y)||!inside_rect(map_destination(),x,y))return;
    int gx=x,gy=y;
    guest_mouse(&gx,&gy);
    int action=mr_demolition_target(gx,gy,ride_hit(x,y));
    if(action==MR_DOZE_NONE)return;
    static const char *names[][6]={
        {"","Return train to depot","Remove track","Remove station","Sell land","Demolish building"},
        {"","Zug ins Depot","Gleis entfernen","Bahnhof entfernen","Grundst\237ck verkaufen","Geb\212ude abrei\247en"},
        {"","Rentrer le train","Retirer la voie","Retirer la gare","Vendre le terrain","D\216molir le b\211timent"},
        {"","Retirar tren","Retirar v\222a","Retirar estaci\227n","Vender terreno","Demoler edificio"}};
    const char *label=current_language<MR_JA?names[current_language][action]:ui_word(names[0][action]);
    int h=(int)(22*ui_scale),w=(int)((14+6.6*mr_text_columns(label))*ui_scale);
    SDL_Rect box={x+h/2,y+h,w,h};
    if(box.x+w>window_width)box.x=x-w-h/2;
    if(box.y+h>map_floor())box.y=y-h-h/2;
    well(box,TEAL);
    sat_caption(inset(box,h/6),label,MR_TEXT_CENTER,action==MR_DOZE_LAND?GOLD:CREAM);
}

// Yield to the renderer from long guest loops only between complete map
// and train updates. Never pump events or advance the game from this path.
void plat_simulation_yield(void) {
    if (!game_presentation || !mr_train_motion_enabled || paused || modal_pan ||
        !tex || !next_frame || !frame_due(SDL_GetPerformanceCounter())) return;
    if (mr_train_motion_update_active() || !mr_map_frame_ready()) return;
    plat_present();
}

void plat_idle_wait(void){
    if(!win)return;
    /* The original slider controls the simulation's idle-poll budget.
     * System TickCount, sound callbacks and rendering retain real time. */
    unsigned interval=modal_pan?16000:plat_simulation_idle_us();
    int timed=game_presentation&&!paused&&!modal_pan&&mr_train_motion_enabled&&mr_houses_enabled;
    // Allow for guest event processing between polls. A render can span
    // several short polls at high game speeds, especially while following.
    if(timed)interval+=1000;
    static uint64_t last;
    uint64_t now=SDL_GetPerformanceCounter(),frequency=SDL_GetPerformanceFrequency();
    uint64_t deadline=last+interval*frequency/1000000u;
    if(last&&frequency){
        while(now<deadline){
            uint64_t wake=deadline;
            if(game_presentation&&!paused&&!modal_pan&&next_frame){
                if(frame_due(now)&&!mr_train_motion_update_active()&&mr_map_frame_ready()){
                    plat_present();
                    now=SDL_GetPerformanceCounter();
                    if(now>=deadline) break;
                }
                if(next_frame>now&&next_frame<wake) wake=next_frame;
            }
            struct timespec delay={0,(long)((wake-now)*1000000000u/frequency)};
            nanosleep(&delay,NULL);
            now=SDL_GetPerformanceCounter();
        }
    }
    // Keep the simulation on its own schedule. Limit catch-up after a
    // stall to one display interval, so a long pause cannot cause a burst.
    uint64_t end=SDL_GetPerformanceCounter();
    if(timed&&last&&frequency){
        uint64_t credit=SDL_min(frame_period,frequency/100);
        last=SDL_max(deadline,end-credit);
    }else last=end;
}
/* The classic application retains its pressed tool bitmap when a custom
 * palette is dismissed by the host. Restore the corresponding unpressed
 * pixels from the original toolbar, without changing unrelated icon art. */
static void update_toolbar_selection(uint32_t *frame){
    Rect b,modal;
    if(!game_presentation||!mr_toolbar_bounds(&b)){
        free(neutral_toolbar);neutral_toolbar=NULL;
        neutral_toolbar_width=neutral_toolbar_height=0;
        toolbar_panel_was_open=toolbar_selection_closed=0;return;
    }
    int open=mr_has_floating_palette()||mr_modal_bounds(&modal);
    if(open)toolbar_selection_closed=0;
    else if(toolbar_panel_was_open||mr_floating_palette_suppressed())toolbar_selection_closed=1;
    toolbar_panel_was_open=open;
    MRToolbarLabel labels[32];int count=mr_toolbar_labels(labels,32);
    if(!count)return;
    int bottom=b.bottom;
    for(int i=0;i<count;i++)if(labels[i].box.top<bottom)bottom=labels[i].box.top;
    int width=b.right-b.left,height=bottom-b.top;
    if(width<=0||height<=0||b.left<0||b.top<0||b.right>QD_W||bottom>QD_H)return;
    if(neutral_toolbar_width!=width||neutral_toolbar_height!=height){
        free(neutral_toolbar);neutral_toolbar=NULL;
        neutral_toolbar_width=width;neutral_toolbar_height=height;
    }
    if(!neutral_toolbar&&!open&&!toolbar_selection_closed){
        neutral_toolbar=malloc((size_t)width*height*sizeof *neutral_toolbar);
        if(!neutral_toolbar)return;
        for(int y=0;y<height;y++)memcpy(neutral_toolbar+(size_t)y*width,frame+(size_t)(b.top+y)*QD_W+b.left,(size_t)width*4);
    }
    // A Macintosh dialog can cover part of the original toolbar even
    // though its host layout is centered elsewhere. Restore only that overlap.
    Rect overlap;
    if(neutral_toolbar&&mr_modal_bounds(&modal)&&rect_sect(&modal,&b,&overlap)){
        for(int y=overlap.top;y<overlap.bottom&&y<bottom;y++)
            memcpy(frame+(size_t)y*QD_W+overlap.left,
                   neutral_toolbar+(size_t)(y-b.top)*width+overlap.left-b.left,
                   (size_t)(overlap.right-overlap.left)*sizeof *frame);
    }
    if(!neutral_toolbar||!toolbar_selection_closed||open)return;
    int left=width,top=height,right=0,lower=0,changed=0;
    for(int y=0;y<height;y++)for(int x=0;x<width;x++){
        uint32_t current=frame[(size_t)(b.top+y)*QD_W+b.left+x];
        uint32_t original=neutral_toolbar[(size_t)y*width+x];
        if(current!=0xffdd5511u||original!=0xffccccaau)continue;
        if(x<left)left=x;if(y<top)top=y;if(x+1>right)right=x+1;if(y+1>lower)lower=y+1;
        changed++;
    }
    if(changed<12)return;
    left=left>3?left-3:0;top=top>3?top-3:0;
    right=right+3<width?right+3:width;lower=lower+3<height?lower+3:height;
    for(int y=top;y<lower;y++)memcpy(frame+(size_t)(b.top+y)*QD_W+b.left+left,neutral_toolbar+(size_t)y*width+left,(size_t)(right-left)*4);
    static int reported;
    if(getenv("MR_VIEW_TRACE")&&!reported){fprintf(stderr,"[toolbar] removed pressed background (%d pixels)\n",changed);reported=1;}
}
void plat_defer_present(void){presentation_pending=1;}
/* Bounded local comparison at nighttime; the raw and interpolated frames
 * are written from the same real presentation. */
static void night_capture(const uint32_t *frame,uint32_t now,int after){
    const char *path=getenv("MR_NIGHT_CAPTURE");if(!path)return;
    static unsigned samples;static uint32_t last;
    static int pending;static int hour;
    if(!after){
        int h=mr_game_hour();
        const char *test_speed=getenv("MR_NIGHT_TEST_SPEED");
        static int slowed;
        if(test_speed&&!slowed&&h>=21){plat_set_simulation_speed(atoi(test_speed));slowed=1;}
        pending=samples<6&&h>=22&&(!last||now-last>=130);
        if(pending)hour=h;
    }
    if(!pending)return;
    char name[1024];snprintf(name,sizeof name,"%s-%u-%s.ppm",path,samples,after?"smooth":"raw");
    FILE *f=fopen(name,"wb");if(!f)return;
    fprintf(f,"P6\n%d %d\n255\n",QD_W,QD_H);
    for(int y=0;y<QD_H;y++){
        unsigned char row[QD_MAX_W*3];
        for(int x=0;x<QD_W;x++){uint32_t v=frame[(size_t)y*QD_W+x];row[x*3]=v>>16;row[x*3+1]=v>>8;row[x*3+2]=v;}
        fwrite(row,1,(size_t)QD_W*3,f);
    }
    fclose(f);
    if(after){fprintf(stderr,"[night-test] hour=%d sample=%u\n",hour,samples);samples++;last=now;pending=0;}
}
// Thin screen-space strokes with a feathered edge. Project the rail gauge
// in the ground plane first so the two rails remain parallel at every zoom.
static void guide_line(SDL_FPoint a,SDL_FPoint b,float radius,SDL_Color color){
    float x=b.x-a.x,y=b.y-a.y,len=hypotf(x,y);
    if(len<.01f)return;
    float nx=-y/len,ny=x/len;
    SDL_Vertex v[8];
    float d[]={-radius-.65f,-radius,radius,radius+.65f};
    for(int i=0;i<4;i++){
        SDL_Color c=color;
        if(!i||i==3)c.a=0;
        v[2*i]=(SDL_Vertex){{a.x+d[i]*nx,a.y+d[i]*ny},c,{0,0}};
        v[2*i+1]=(SDL_Vertex){{b.x+d[i]*nx,b.y+d[i]*ny},c,{0,0}};
    }
    static const int ix[]={0,1,2,2,1,3,2,3,4,4,3,5,4,5,6,6,5,7};
    mr_map_geometry(ren,NULL,v,8,ix,18);
}
// Shared miter vertices keep the dark trim and the yellow line closed
// at all four corners, including narrow isometric footprints.
static void guide_border(const SDL_Vertex corners[4],float radius,SDL_Color color){
    SDL_FPoint normal[4];
    SDL_Vertex strip[16];
    int indices[72],n=0;
    for(int i=0;i<4;i++){
        SDL_FPoint a=corners[i].position,b=corners[(i+1)&3].position;
        float x=b.x-a.x,y=b.y-a.y,len=hypotf(x,y);
        if(len<.1f)return;
        normal[i]=(SDL_FPoint){-y/len,x/len};
    }
    const float d[]={-radius-.65f,-radius,radius,radius+.65f};
    for(int i=0;i<4;i++){
        SDL_FPoint a=normal[(i+3)&3],b=normal[i],c=corners[i].position;
        float denom=fmaxf(.1f,1+a.x*b.x+a.y*b.y);
        float x=(a.x+b.x)/denom,y=(a.y+b.y)/denom;
        for(int j=0;j<4;j++){
            SDL_Color ink=color;
            if(j==0||j==3)ink.a=0;
            int k=4*i+j,l=(k+4)&15;
            strip[k]=(SDL_Vertex){{c.x+x*d[j],c.y+y*d[j]},ink,{0,0}};
            if(j<3){
                indices[n++]=k;indices[n++]=l;indices[n++]=k+1;
                indices[n++]=k+1;indices[n++]=l;indices[n++]=l+1;
            }
        }
    }
    // mr_map_geometry already projected the fill corners in place. The
    // border is built from those screen positions, including any dock offset.
    SDL_RenderGeometry(ren,NULL,strip,16,indices,n);
}
// Ground footprints in the same world pass as the trains and build guides.
// Shared sides merge into one parcel. Keep the outside edge visible over
// light grass, building facades and the night palette.
static void draw_company_lots(void){
    if(!show_properties||mr_editor_mode||!mr_houses_enabled)return;
    uint8_t lots[64*112];
    if(!mr_company_lots(lots))return;
    int ox=content_bounds.left-32*(int16_t)m68k_r16(0xfab2c)-view_area.x;
    int oy=content_bounds.top-8*(int16_t)m68k_r16(0xfab2a)-view_area.y;
    float sx=(float)window_width/view_area.w,sy=(float)window_height/view_area.h;
    float radius=fminf(1.1f,fmaxf(.5f,.16f*sx));
    SDL_BlendMode blend;SDL_GetRenderDrawBlendMode(ren,&blend);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    static const int ix[]={0,1,2,2,3,0};
    for(int cell=0;cell<64*112;cell++){
        if(!lots[cell])continue;
        int x,y;mr_project_lot(cell,&x,&y);
        x+=ox;y+=oy;
        if(x< -18||y< -10||x>view_area.w+18||y>view_area.h+10)continue;
        // The ride camera transforms vertex buffers in place. Keep the
        // untransformed corners for guide_line's own projection.
        SDL_FPoint corners[4];
        SDL_Vertex v[4];
        for(int i=0;i<4;i++){
            MRTrackEnd e=mr_track_end(6+2*i);
            corners[i]=(SDL_FPoint){(x+e.x)*sx,(y+e.y)*sy};
            v[i]=(SDL_Vertex){corners[i],{9,216,99,76},{0,0}};
        }
        mr_map_geometry(ren,NULL,v,4,ix,6);
        for(int i=0;i<4;i++){
            int neighbour=mr_next_cell(cell,(7+2*i-2*mr_map_turn)&7);
            if(neighbour>=0&&lots[neighbour])continue;
            SDL_FPoint a=corners[i],b=corners[(i+1)&3];
            guide_line(a,b,radius+.67f,(SDL_Color){5,68,39,190});
            guide_line(a,b,radius,(SDL_Color){103,255,158,240});
        }
    }
    SDL_SetRenderDrawBlendMode(ren,blend);
}
static void draw_track_guide(void){
    MRTrackGuide g=mr_track_guide;
    if(!g.count&&!mr_map_outline.valid)return;
    int w,h;SDL_RenderGetLogicalSize(ren,&w,&h);
    if(w<=0||h<=0)SDL_GetRendererOutputSize(ren,&w,&h);
    float sx=(float)w/view_area.w,sy=(float)h/view_area.h;
    SDL_BlendMode blend;SDL_GetRenderDrawBlendMode(ren,&blend);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    // The combined station outline and rail use exact lot coordinates.
    int station=g.count&&mr_map_outline.valid;
    float bias=station?0.f:.5f;
    // The bright rail heads sit just above the centre of the ground diamond.
    float rail_y=station?.75f:bias;
    SDL_FPoint p[3];
    for(int i=0;i<g.count;i++)
        p[i]=(SDL_FPoint){(g.x[i]-bias-view_area.x)*sx,(g.y[i]-rail_y-view_area.y)*sy};
    SDL_FPoint offsets[3]={{0}};
    for(int i=0;i<g.count;i++){
        int prev=i?i-1:0,next=i+1<g.count?i+1:i;
        float ax=g.x[i]-g.x[prev],ay=2*(g.y[i]-g.y[prev]);
        float bx=g.x[next]-g.x[i],by=2*(g.y[next]-g.y[i]);
        float la=hypotf(ax,ay),lb=hypotf(bx,by);
        if(la>0){ax/=la;ay/=la;}
        if(lb>0){bx/=lb;by/=lb;}
        // Intersect both offset rails at the shared corner.
        float m=1.95f/fmaxf(.5f,1+ax*bx+ay*by);
        offsets[i]=(SDL_FPoint){-m*sx*(ay+by),m*.5f*sy*(ax+bx)};
    }
    for(int i=1;i<g.count;i++){
        float x=g.x[i]-g.x[i-1],y=2*(g.y[i]-g.y[i-1]),length=hypotf(x,y);
        if(length<.1f)continue;
        float vx=-1.95f*sx*y/length,vy=.975f*sy*x/length;
        int count=(int)roundf(length/2.75f);
        for(int j=0;j<count;j++){
            float t=(j+.5f)/count;
            SDL_FPoint q={p[i-1].x+t*x*sx,p[i-1].y+t*y*sy*.5f};
            guide_line((SDL_FPoint){q.x-1.42f*vx,q.y-1.42f*vy},
                       (SDL_FPoint){q.x+1.42f*vx,q.y+1.42f*vy},
                       fmaxf(.42f,.17f*sx),(SDL_Color){9,50,73,170});
        }
        for(int s=-1;s<=1;s+=2){
            SDL_FPoint a={p[i-1].x+offsets[i-1].x*s,p[i-1].y+offsets[i-1].y*s};
            SDL_FPoint b={p[i].x+offsets[i].x*s,p[i].y+offsets[i].y*s};
            float r=fmaxf(.56f,sx*.155f);
            guide_line(a,b,r+.77f,(SDL_Color){3,38,64,215});
            guide_line(a,b,r,(SDL_Color){75,224,255,255});
        }
    }
    SDL_Vertex v[4];
    static const int ox[]={-16,0,16,0},oy[]={0,-8,0,8},ix[]={0,1,2,2,3,0};
    for(int i=0;i<4;i++){
        SDL_FPoint point;
        if(mr_map_outline.valid){
            point.x=(mr_map_outline.x[i]+bias-view_area.x)*sx;
            point.y=(mr_map_outline.y[i]+bias-view_area.y)*sy;
        }else point=(SDL_FPoint){p[0].x+ox[i]*sx,p[0].y+oy[i]*sy};
        v[i]=(SDL_Vertex){point,{255,204,23,41},{0,0}};
    }
    if(getenv("MR_PEN_TRACE")){
        static SDL_FPoint last;
        if(last.x!=v[0].position.x||last.y!=v[0].position.y){
            last=v[0].position;
            fprintf(stderr,"[map-guide] polygon=%d track=%d top=%.1f,%.1f\n",
                    mr_map_outline.valid,g.count,last.x,last.y);
        }
    }
    mr_map_geometry(ren,NULL,v,4,ix,6);
    float radius=fmaxf(.66f,.19f*sx);
    guide_border(v,radius+.76f,(SDL_Color){69,48,9,213});
    guide_border(v,radius,(SDL_Color){255,224,72,255});
    SDL_SetRenderDrawBlendMode(ren,blend);
}
// Upload only the portions the current frame actually samples.
static int upload_region(SDL_Texture *t,const uint32_t *frame,SDL_Rect rect){
    SDL_Rect bounds={0,0,QD_W,QD_H},a;
    if(!SDL_IntersectRect(&rect,&bounds,&a))return 0;
    return SDL_UpdateTexture(t,&a,frame+a.y*QD_W+a.x,QD_W*sizeof *frame);
}
// The interpolator restores the background under moving cars. Most
// frames therefore have identical indexed pixels even as the cars move.
// Avoid a Metal upload and command-buffer boundary for those frames.
static int upload_map(SDL_Rect region){
    SDL_Rect bounds={0,0,QD_W,QD_H},a;
    if(!SDL_IntersectRect(&region,&bounds,&a))return 0;
    if(!uploaded_pixels)uploaded_pixels=malloc((size_t)QD_MAX_W*QD_MAX_H*sizeof *uploaded_pixels);
    if(!uploaded_pixels)return upload_region(map_tex,map_composed,a);
    // A following camera shifts a few pixels per frame. Keep the
    // adjacent indexed rows resident so a pan need not re-upload them.
    int contained=a.x>=uploaded_map.x&&a.y>=uploaded_map.y&&
                  a.x+a.w<=uploaded_map.x+uploaded_map.w&&
                  a.y+a.h<=uploaded_map.y+uploaded_map.h;
    if(!contained&&ride_id>=0){
        SDL_Rect expanded={a.x-96,a.y-48,a.w+192,a.h+96};
        SDL_IntersectRect(&expanded,&bounds,&a);
    }
    int top=a.y,bottom=a.y+a.h;
    size_t bytes=(size_t)a.w*sizeof *map_composed;
    if(contained){
        while(top<bottom){
            size_t pos=(size_t)top*QD_W+a.x;
            if(memcmp(uploaded_pixels+pos,map_composed+pos,bytes))break;
            top++;
        }
        if(top==bottom)return 0;
        while(bottom>top+1){
            size_t pos=(size_t)(bottom-1)*QD_W+a.x;
            if(memcmp(uploaded_pixels+pos,map_composed+pos,bytes))break;
            bottom--;
        }
    }
    SDL_Rect changed={a.x,top,a.w,bottom-top};
    if(upload_region(map_tex,map_composed,changed))return -1;
    for(int y=top;y<bottom;y++){
        size_t pos=(size_t)y*QD_W+a.x;
        memcpy(uploaded_pixels+pos,map_composed+pos,bytes);
    }
    if(!contained)uploaded_map=a;
    return 0;
}

// Submit the indexed backdrop only after any offscreen terrain work.
// Switching render targets otherwise flushes the window halfway through
// the map pass, even when the camera exposes just one strip.
int mr_draw_map_base(void){
    SDL_FRect screen={0,0,window_width,window_height};
    SDL_SetRenderDrawColor(ren,51,56,61,255);
    if(SDL_RenderClear(ren)!=0)return 0;
    SDL_SetTextureScaleMode(map_tex,smooth_zoom?SDL_ScaleModeLinear:SDL_ScaleModeNearest);
    return mr_map_copy(ren,map_tex,&view_area,&screen)==0;
}

static int map_layers(void){
    prepare_runway_flight();
    if(!mr_houses_render(ren,&view_area,map_composed,1,ride_id>=0))return 0;
    mr_train_lights(ren,&view_area,1);
    if(!mr_train_motion_render(ren,&view_area,smooth_zoom)){
        /* A renderer allocation failure must not make trains disappear. */
        mr_map_frame(composed,map_composed,NULL);
        uploaded_map=(SDL_Rect){0};
        if(SDL_UpdateTexture(map_tex,NULL,map_composed,QD_W*(int)sizeof *map_composed)!=0)return 0;
        if(!mr_houses_render(ren,&view_area,map_composed,0,0))return 0;
    }
    mr_train_lights(ren,&view_area,0);
    if(mr_houses_enabled)mr_buffer_foreground(ren,&view_area,
        content_bounds.left-(int16_t)m68k_r16((mr_editor_mode?0xfa09e:0xfab2c))*32,
        content_bounds.top-(int16_t)m68k_r16((mr_editor_mode?0xfa09c:0xfab2a))*8);
    mr_runway_flight(0);
    draw_company_lots();
    draw_track_guide();
    air_traffic();
    return 1;
}
// The world bitmap scrolls in whole guest pixels. Move all map layers by
// the remaining fraction in window coordinates. A one-pixel overscan
// keeps the edges filled without an extra full-frame texture or copy.
static int draw_map_layers(void){
    ride_map=(SDL_Rect){0};
    SDL_Rect dst=map_frame;
    if(ride_id>=0&&mr_train_motion_enabled&&view_area.w>=4&&view_area.h>=4){
        double scale=1.+1./fmin(view_area.w-1,view_area.h-1);
        int w=(int)ceil(dst.w*scale),h=(int)ceil(dst.h*scale);
        ride_map=(SDL_Rect){(int)lround((dst.w-w)*.5-ride_dx*w/view_area.w),
                            dst.y+(int)lround((dst.h-h)*.5-ride_dy*h/view_area.h),w,h};
        dst=ride_map;
    }
    if(dst.w==window_width&&dst.h==window_height)return map_layers();
    mr_map_transform=(MRMapTransform){dst.x,dst.y,(float)dst.w/window_width,(float)dst.h/window_height};
    if(ride_map.w){
        // Keep subpixel movement until the last projection. The integer
        // rectangle remains available to the mouse hit tests.
        mr_map_transform.x=(window_width-dst.w)*.5-ride_dx*dst.w/view_area.w;
        mr_map_transform.y=map_frame.y+(map_frame.h-dst.h)*.5-ride_dy*dst.h/view_area.h;
    }
    int ok=map_layers();
    mr_map_transform=(MRMapTransform){0};
    return ok;
}
void plat_present(void){
    if(mr_train_motion_update_active())return;
    update_game_view();
    if(!game_presentation||!mr_houses_enabled){hint_item=-1;dozer_active=show_properties=0;end_ride();}
    static uint32_t last,blocked_since;
    uint32_t now=SDL_GetTicks();
    int paced=game_presentation&&tex&&!paused;
    int smooth=paced&&mr_train_motion_enabled;
    uint64_t clock=SDL_GetPerformanceCounter();
    if(paced?!frame_due(clock):last&&now-last<16)return;
    if(win&&(SDL_GetWindowFlags(win)&SDL_WINDOW_MINIMIZED)&&!getenv("MR_TEST_HIDDEN_WINDOW"))return;
    if(!mr_map_frame_ready()){
        if(!blocked_since)blocked_since=now?now:1;
        /* A pending Window Manager update may have erased the old map.
         * Leave the last completed texture visible until the redraw ends. */
        if(now-blocked_since<120)return;
    }else blocked_since=0;
    if(!tex&&!getenv("MR_COLOR_SHOT")&&!getenv("MRSHOT")&&!getenv("MRBMSHOT"))return;
    if(!tex&&last&&now-last<90)return;
    if(paced) schedule_frame(clock);
    else {
        next_frame=0;
        last_scene_ms=0;
    }
    last=now?now:1;presentation_pending=0;
    uint64_t started=SDL_GetPerformanceCounter();
    shot();bmshot();
    if(mr_color_screen_active())mr_color_frame(composed);
    else for(int y=0;y<QD_H;y++)for(int x=0;x<QD_W;x++)
        composed[y*QD_W+x]=screen_px(x,y)?0xff000000u:0xffffffffu;
    mr_compose_desktop(composed,game_presentation&&!getenv("MR_COLOR_SHOT"));
    if(!game_presentation&&mr_editor_mode)mr_compose_menu(composed);
    update_toolbar_selection(composed);
    color_shot();
    if(!tex)return;
    if(!game_presentation&&SDL_UpdateTexture(tex,NULL,composed,QD_W*4))return;
    if(!game_presentation){
        SDL_SetRenderDrawColor(ren,0,0,0,255);
        if(SDL_RenderClear(ren)!=0)return;
    }
    if(game_presentation){
        mr_storage_update(mr_track_map());
        // Include the full consist at the edge of the view as well as
        // the one-pixel sampling margin around the map texture.
        SDL_Rect previous=view_area;
        Rect margin={SDL_max(0,view_area.y-48),SDL_max(0,view_area.x-96),
                     SDL_min(QD_H,view_area.y+view_area.h+48),SDL_min(QD_W,view_area.x+view_area.w+96)};
        const Rect *region=NULL;
        if(mr_houses_enabled&&!getenv("MR_NIGHT_CAPTURE")&&!getenv("MR_TRAIN_DEPTH_CAPTURE")){
            if(ride_id<0||mr_houses_follow_area(&view_area,&margin))region=&margin;
        }
        mr_map_frame(composed,map_composed,region);
        night_capture(map_composed,now,0);
        double sample = smooth ? sample_motion_time() : (double)mr_scene_ticks();
        mr_interpolate_train_frame(map_composed,sample,region);
        follow_train();
        if(smooth&&ride_offer>=0&&ride_id<0){
            double x,y;
            if(ride_focus(ride_offer,&x,&y)){
                SDL_Rect target=view_area;
                target.x=(int)lround(x-target.w*.5);
                target.y=(int)lround(y-target.h*.5);
                mr_houses_warm_ride(&target);
            }
        }
        // A change of target or map origin can move more than one tile.
        // In that case the new view needs a fresh sample of the whole map.
        if(region&&ride_id>=0&&(abs(view_area.x-previous.x)>32||abs(view_area.y-previous.y)>32)){
            mr_map_frame(composed,map_composed,NULL);
            mr_interpolate_train_frame(map_composed,sample,NULL);
        }
        if(getenv("MR_NIGHT_CAPTURE"))night_capture(mr_train_motion_preview(map_composed),now,1);
        SDL_Rect map_upload={view_area.x-1,view_area.y-1,view_area.w+2,view_area.h+2};
        if(upload_map(map_upload))return;
        // Never present QuickDraw silhouettes alone. Retain the last
        // complete Metal frame while the requested zoom is being prepared.
        if(!draw_map_layers()){presentation_pending=1;return;}
        SDL_SetTextureScaleMode(tex,SDL_ScaleModeNearest);
        MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
        SDL_Rect ss,sd,toolbar_source,toolbar_dest;
        hit_count=0;market_owner=0;memset(schedule_actions,0,sizeof schedule_actions);
        // Submit all writes before any UI draws to avoid breaking a
        // Metal render pass for each individual overlay.
        if(toolbar_rect(&toolbar_source,&toolbar_dest)&&!modern_toolbar())upload_region(tex,composed,toolbar_source);
        if(!status_strip_height()&&status_rect(&ss,&sd))upload_region(tex,composed,ss);
        for(int i=0;i<n;i++){
            SDL_Rect source,dest;
            if(overlay_rects(&windows[i],&source,&dest))upload_region(tex,composed,source);
        }
        if(toolbar_rect(&toolbar_source,&toolbar_dest)){
            SDL_Rect z=zoom_region(toolbar_dest);
            int dock_cached=toolbar_bottom&&draw_cached_dock(toolbar_dest);
            if(!dock_cached&&toolbar_bottom){
                draw_bottom_toolbar(toolbar_dest);
                if(!mr_editor_mode)dock_status(toolbar_dest,modern_toolbar());
            }else if(!dock_cached&&modern_toolbar()){
                toolbar_background(toolbar_dest);
                for(int i=0;!dozer_active&&i<16;i++){
                    Rect button;
                    if(!mr_toolbar_cell(i/2,i%2,&button)||!original_orange(button))continue;
                    SDL_Rect target=icon_region(toolbar_dest,i);
                    SDL_Texture *active=art_texture(2010+i);
                    if(active)SDL_RenderCopy(ren,active,NULL,&target);
                }
                if(mr_editor_mode)editor_toolbar(toolbar_dest);
                else draw_toolbar_labels(toolbar_source,toolbar_dest);
            }else if(!dock_cached){
                SDL_Rect classic=classic_area(toolbar_dest);
                draw_toolbar_grip(toolbar_dest);
                SDL_RenderCopy(ren,tex,&toolbar_source,&classic);
                draw_toolbar_labels(toolbar_source,classic);
            }
            if(!dock_cached){
                draw_toolbar_control(z,1);
                if(modern_toolbar())draw_turn_button(toolbar_dest);
                draw_toolbar_control(speed_region(toolbar_dest),0);
                if(!mr_editor_mode&&modern_toolbar())draw_gear_button(toolbar_dest);
            }
        }
        if(status_rect(&ss,&sd)){
            if(status_strip_height())draw_status_strip(sd);
            else{
                SDL_RenderCopy(ren,tex,&ss,&sd);
                draw_info_labels(mr_game_map_owner(),ss,sd);
            }
        }
        for(int i=0;i<n;i++){
            SDL_Rect source,dest;
            if(overlay_rects(&windows[i],&source,&dest)){
                SatLayout a;
                if(sat_layout(&windows[i],&a)){sat_draw(source,&a);continue;}
                int modern=draw_custom_panel(windows[i],source,dest);
                if(!modern){
                    SDL_RenderCopy(ren,tex,&source,&dest);
                    draw_pictures(windows[i].owner,source,dest);
                    draw_info_labels(windows[i].owner,source,dest);
                }
                if(source.w==423&&source.h==224)
                    draw_stock_pages(windows[i].owner,source,dest,modern);
            }
        }
        draw_ride();
        draw_dozer_hint();
        draw_toolbar_hint(now,windows,n);
        SDL_Rect menu_source,menu_dest;
        if(menu_rect(&menu_source,&menu_dest))draw_native_menu(0,menu_source,menu_dest);
        SDL_Rect popup_source,popup_dest;
        if(popup_rect(&popup_source,&popup_dest))draw_native_menu(1,popup_source,popup_dest);
    }else{
        SDL_Rect intro_source,dest;
        intro_rects(&intro_source,&dest);
        if(getenv("MR_INTRO_TRACE")){
            static SDL_Rect last_source,last_dest;
            if(memcmp(&last_source,&intro_source,sizeof intro_source)||memcmp(&last_dest,&dest,sizeof dest)){
                fprintf(stderr,"[intro] source=%dx%d+%d+%d dest=%dx%d+%d+%d\n",
                        intro_source.w,intro_source.h,intro_source.x,intro_source.y,dest.w,dest.h,dest.x,dest.y);
                last_source=intro_source;last_dest=dest;
            }
        }
        SDL_SetTextureScaleMode(tex,SDL_ScaleModeNearest);
        if(SDL_RenderCopy(ren,tex,&intro_source,&dest)!=0)return;
        int art_intro=draw_intro_art(intro_source,dest);
        MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
        for(int i=0;i<n;i++){
            Rect b=windows[i].box;
            SDL_Rect source={b.left,b.top,b.right-b.left,b.bottom-b.top};
            int left=dest.x+(b.left-intro_source.x)*dest.w/intro_source.w;
            int top=dest.y+(b.top-intro_source.y)*dest.h/intro_source.h;
            int right=dest.x+(b.right-intro_source.x)*dest.w/intro_source.w;
            int bottom=dest.y+(b.bottom-intro_source.y)*dest.h/intro_source.h;
            SDL_Rect target={left,top,right-left,bottom-top};
            if(art_intro&&source.w<504)SDL_RenderCopy(ren,tex,&source,&target);
            draw_pictures(windows[i].owner,source,target);
            draw_info_labels(windows[i].owner,source,target);
        }
    }
    if(paused&&game_presentation){
        SDL_BlendMode mode;
        SDL_GetRenderDrawBlendMode(ren,&mode);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ren,0,14,24,94);
        SDL_RenderFillRect(ren,NULL);
        int h=(int)fmin(window_height*.146,window_width*.14),w=h*5;
        SDL_Rect badge={(window_width-w)/2,(window_height-h)/2,w,h};
        bevel(badge,h/6,0xff021a23,0xff001219);
        bevel(inset(badge,3),h/6,0xffffdd64,0xffe39921);
        bevel(inset(badge,6),h/6,0xff065b60,0xff003036);
        sat_caption(inset(badge,h/9),ui_word("** Pause **"),MR_TEXT_CENTER,0xffffedbf);
        SDL_SetRenderDrawBlendMode(ren,mode);
    }
    draw_cursor();
    const char *render_path=getenv("MR_RENDER_SHOT");
    if(render_path){
        static uint32_t previous;
        static int last_intro;
        int intro=game_presentation?0:mr_intro_art();
        // Test a bounded region of consecutive Metal presentations. A single
        // full-size shot every 250ms cannot detect a missing intermediate car.
        const char *series=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_FRAME_REGION"):NULL;
        static unsigned samples;
        if(series&&(!game_presentation||samples>=120))render_path=NULL;
        if(render_path&&(series||!previous||now-previous>=250||intro!=last_intro)){
            last_intro=intro;
            previous=now?now:1;
            int w,h;SDL_GetRendererOutputSize(ren,&w,&h);
            SDL_Rect crop;char name[4096];
            if(series){
                if(sscanf(series,"%d,%d,%d,%d",&crop.x,&crop.y,&crop.w,&crop.h)!=4||
                   crop.x<0||crop.y<0||crop.w<=0||crop.h<=0||crop.w>1024||crop.h>1024||
                   crop.x>w-crop.w||crop.y>h-crop.h||
                   snprintf(name,sizeof name,"%s-%03u.ppm",render_path,samples)>=(int)sizeof name)
                    goto present_frame;
                w=crop.w;h=crop.h;render_path=name;
                fprintf(stderr,"[test-frame] %u ms=%u\n",samples++,now);
            }
            uint32_t *pixels=malloc((size_t)w*h*4);
            if(pixels&&SDL_RenderReadPixels(ren,series?&crop:NULL,SDL_PIXELFORMAT_ARGB8888,pixels,w*4)==0){
                char temporary[4096];
                if(snprintf(temporary,sizeof temporary,"%s.tmp",render_path)<(int)sizeof temporary){
                    FILE *f=fopen(temporary,"wb");
                    if(f){
                        fprintf(f,"P6\n%d %d\n255\n",w,h);
                        for(int y=0;y<h;y++){
                            unsigned char row[w*3];
                            for(int x=0;x<w;x++){
                                uint32_t rgb=pixels[(size_t)y*w+x];
                                row[x*3]=rgb>>16;row[x*3+1]=rgb>>8;row[x*3+2]=rgb;
                            }
                            fwrite(row,1,sizeof row,f);
                        }
                        if(!fclose(f))rename(temporary,render_path);
                    }
                }
            }
            free(pixels);
        }
    }
present_frame:
    SDL_RenderPresent(ren);
    // A busy renderer can occupy nearly every simulation poll at high
    // software limits. Reserve a quarter interval for guest work, using
    // any time already left before the next deadline. Skipping a complete
    // slot here would double the frame interval on a small overrun.
    if(smooth&&mr_houses_enabled&&!vsync_enabled&&frame_period<SDL_GetPerformanceFrequency()/70){
        uint64_t ready=SDL_GetPerformanceCounter()+frame_period/4;
        if(next_frame<ready)next_frame=ready;
    }
    if(getenv("MR_FRAME_TRACE")&&mr_game_window_visible()){
        /* Sample the map area of each frame that was actually submitted.
         * This avoids a costly full-size GPU readback for every frame. */
        unsigned count=0;uint64_t sum=0,squares=0;
        int left=view_area.x+view_area.w/3,right=view_area.x+view_area.w*9/10;
        int top=view_area.y+view_area.h/6,bottom=view_area.y+view_area.h*5/6;
        if(right>QD_W)right=QD_W;if(bottom>QD_H)bottom=QD_H;
        for(int y=top;y<bottom;y+=8)for(int x=left;x<right;x+=8){
            uint32_t rgb=map_composed[(size_t)y*QD_W+x];
            unsigned l=(((rgb>>16)&255)+((rgb>>8)&255)+(rgb&255))/3;
            sum+=l;squares+=(uint64_t)l*l;count++;
        }
        if(count){double mean=(double)sum/count,variance=(double)squares/count-mean*mean;
            fprintf(stderr,"[frame] %u %.2f %.2f\n",now,mean,variance);}
    }
    if(getenv("MR_PERF_TRACE")){
        static unsigned samples;static double total,max;
        double ms=1000.0*(SDL_GetPerformanceCounter()-started)/SDL_GetPerformanceFrequency();
        total+=ms;if(ms>max)max=ms;
        if(++samples%60==0){fprintf(stderr,"[perf] present mean %.2f ms max %.2f ms\n",total/60,max);total=max=0;}
    }
}

/* Move the visible viewport first. At its edge, dispatch regular mouse
 * events to the retained Window Manager controls for further scrolling. */
static void pan_map(int dx,int dy){
    if(!mr_can_pan()||modal_pan)return;
    int old_x=view_area.x,old_y=view_area.y;
    view_area.x+=dx;view_area.y+=dy;
    update_view();
    int remaining_x=dx-(view_area.x-old_x),remaining_y=dy-(view_area.y-old_y);
    pan_x_remainder+=remaining_x;pan_y_remainder+=remaining_y;
    pan_x_steps+=pan_x_remainder/16;pan_y_steps+=pan_y_remainder/8;
    pan_x_remainder%=16;pan_y_remainder%=8;
    if(pan_x_steps>6)pan_x_steps=6;if(pan_x_steps<-6)pan_x_steps=-6;
    if(pan_y_steps>6)pan_y_steps=6;if(pan_y_steps<-6)pan_y_steps=-6;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[pan] delta=%d,%d viewport=%d,%d queued=%d,%d\n",dx,dy,view_area.x,view_area.y,pan_x_steps,pan_y_steps);
}
static void dispatch_pan(void){
    if(syn_down||syn_pan||evhead!=evtail)return;
    if(!mr_can_pan()){pan_x_steps=pan_y_steps=pan_x_remainder=pan_y_remainder=0;return;}
    int horizontal=pan_x_steps!=0;
    int *steps=horizontal?&pan_x_steps:&pan_y_steps;
    if(!*steps)return;
    int direction=*steps>0?1:-1,x,y;
    if(!mr_scroll_point(horizontal,direction,&x,&y)){*steps=0;return;}
    *steps-=direction;
    if(mr_train_motion_enabled&&!mr_houses_enabled)mr_train_motion_reset();
    plat_inject_click(x,y);syn_pan=1;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[pan] map control %s %d at %d,%d\n",horizontal?"horizontal":"vertical",direction,x,y);
}
static void inject_pan_test(void){
    const char *test=getenv("MR_TEST_PAN");
    if(!test||!mr_can_pan())return;
    static uint32_t since;static int stage;
    int target_x,target_y;
    if(sscanf(test,"%d,%d",&target_x,&target_y)==2){
        if(!stage&&game_presentation){
            pan_map(target_x-view_area.x,target_y-view_area.y);stage=1;
        }
        return;
    }
    uint32_t now=SDL_GetTicks();
    if(!since){since=now?now:1;return;}
    SDL_Event e={0};
    if(stage==0&&now-since>=1200){
        e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RIGHT;SDL_PushEvent(&e);
        e.key.keysym.sym=SDLK_DOWN;SDL_PushEvent(&e);
        stage++;fprintf(stderr,"[test] arrow keys\n");
    }else if(stage==1&&now-since>=2700){
        e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_RIGHT;e.button.x=200;e.button.y=200;SDL_PushEvent(&e);
        memset(&e,0,sizeof e);e.type=SDL_MOUSEMOTION;e.motion.xrel=-80;e.motion.yrel=-32;SDL_PushEvent(&e);
        memset(&e,0,sizeof e);e.type=SDL_MOUSEBUTTONUP;e.button.button=SDL_BUTTON_RIGHT;SDL_PushEvent(&e);
        stage++;fprintf(stderr,"[test] right mouse drag\n");
    }else if(stage==2&&now-since>=4200){
        e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_LEFT;SDL_PushEvent(&e);
        e.key.keysym.sym=SDLK_UP;SDL_PushEvent(&e);
        stage++;fprintf(stderr,"[test] reverse arrow keys\n");
    }else if(stage==3&&now-since>=5700){
        e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RIGHT;SDL_PushEvent(&e);
        stage++;fprintf(stderr,"[test] horizontal return\n");
    }
}
static int mouse_over_panel(int x,int y){
    SDL_Rect source,dest;
    if(popup_rect(&source,&dest)&&inside_rect(dest,x,y))return 1;
    MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
    for(int i=0;i<n;i++)
        if(overlay_rects(&windows[i],&source,&dest)&&inside_rect(dest,x,y))return 1;
    return 0;
}
static int mouse_over_ui(int x,int y){
    SDL_Rect source,dest;
    if(menu_rect(&source,&dest)&&y<dest.h)return 1;
    if(toolbar_rect(&source,&dest)&&(inside_rect(dest,x,y)||inside_rect(toolbar_grip(dest),x,y)))return 1;
    if(status_rect(&source,&dest)&&inside_rect(dest,x,y))return 1;
    return mouse_over_panel(x,y);
}
// Arm only after mouse motion. A stationary pointer can keep scrolling,
// but a click, focus change or modal dialog must require a fresh motion.
static int edge_armed,edge_x,edge_y;
static void edge_motion(const SDL_Event *event){
    if(event->type==SDL_MOUSEMOTION){
        edge_x=event->motion.x;edge_y=event->motion.y;
        edge_armed=edge_scroll&&!event->motion.state;
    }else if(event->type==SDL_MOUSEBUTTONDOWN||event->type==SDL_MOUSEWHEEL||
             event->type==SDL_KEYDOWN||(event->type==SDL_WINDOWEVENT&&
             (event->window.event==SDL_WINDOWEVENT_LEAVE||event->window.event==SDL_WINDOWEVENT_FOCUS_LOST||
              event->window.event==SDL_WINDOWEVENT_SIZE_CHANGED)))edge_armed=0;
}
static void scroll_at_edge(void){
    static int last_x,last_y;
    static Uint64 tick;
    static double distance;
    int x=edge_x,y=edge_y,dx=0,dy=0;
    if(!edge_scroll||!game_presentation||paused||modal_pan||sat_drag||toolbar_drag||
       right_pressed||ride_id>=0||!mr_can_pan())edge_armed=0;
    if(edge_armed&&!getenv("MR_TEST_HIDDEN_WINDOW")&&
       (SDL_GetMouseFocus()!=win||SDL_GetKeyboardFocus()!=win||SDL_GetMouseState(NULL,NULL)))edge_armed=0;
    if(!edge_armed&&!last_x&&!last_y)return;
    if(edge_armed&&x>=0&&x<window_width&&y>=0&&y<window_height){
        SDL_Rect src,bar;
        int band=(int)lround(8*ui_scale),vertical=(int)lround(14*ui_scale);
        int left=0,right=window_width,top=0,bottom=window_height;
        // The visible map and the outer window edge are both usable.
        // Only the empty trim of a bar can extend the vertical scroll zone.
        int rim=0;
        if(menu_rect(&src,&bar)){
            top=bar.h;
            if(!game_menu_auto()&&x>=bar.w&&y<band)rim=-1;
        }
        if(toolbar_rect(&src,&bar)){
            if(toolbar_bottom){
                bottom=bar.y;
                SDL_Rect first=dock_icon(bar,0),last=dock_icon(bar,1);
                if(y>=bottom&&(y<first.y||y>=last.y+last.h))rim=1;
            }else if(y>=bar.y&&y<bar.y+bar.h){
                if(bar.x<band)left=bar.x+bar.w;
                if(bar.x+bar.w>right-band)right=bar.x;
            }
        }
        if(status_rect(&src,&bar)&&x>=bar.x&&x<bar.x+bar.w){
            bottom=bar.y;
            if(y>=window_height-band)rim=1;
        }
        if(rim){
            if(!mouse_over_panel(x,y))dy=rim;
        }else if(x>=left&&x<right&&y>=top&&y<bottom){
            dx=(x>=right-band)-(x<left+band);
            dy=(y>=bottom-vertical)-(y<top+vertical);
            if((dx||dy)&&mouse_over_ui(x,y))dx=dy=0;
        }
        if((dx||dy)&&ride_control_visible()&&inside_rect(ride_box(),x,y))dx=dy=0;
    }
    Uint64 now=SDL_GetTicks64();
    if(dx!=last_x||dy!=last_y){
        last_x=dx;last_y=dy;tick=now+170;distance=0;
        return;
    }
    if((!dx&&!dy)||now<tick+16)return;
    // Travel at a constant screen speed independent of zoom, FPS and game speed.
    double speed=.00038*window_height*view_area.h/map_frame.h;
    distance+=SDL_min(now-tick,50)*speed*(dx&&dy?.70710678:1.);
    tick=now;
    int step=(int)distance;
    if(!step)return;
    distance-=step;
    if(syn_pan||pan_x_steps||pan_y_steps)return;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[edge] direction=%d,%d step=%d\n",dx,dy,step);
    pan_map(dx*step,dy*step);
}
static void map_wheel(const SDL_MouseWheelEvent *wheel){
    static double pending;
    static Uint64 previous;
    int x=wheel->mouseX,y=wheel->mouseY;
    if(!game_presentation||!mr_can_pan()||modal_pan||sat_drag||toolbar_drag||right_pressed||
       (ride_control_visible()&&inside_rect(ride_box(),x,y))||
       x<0||y<0||x>=window_width||y>=window_height||mouse_over_ui(x,y)){
        pending=0;return;
    }
    double amount=wheel->preciseY?wheel->preciseY:wheel->y;
    if(!amount||!isfinite(amount))return;
    if(wheel->direction==SDL_MOUSEWHEEL_FLIPPED)amount=-amount;
    // Accumulate fractional trackpad ticks only within one continuous gesture.
    Uint64 now=SDL_GetTicks64();
    if(now-previous>300||amount*pending<0)pending=0;
    previous=now;
    pending+=amount;
    int steps=(int)fmax(-4,fmin(4,trunc(pending)));
    if(!steps)return;
    pending-=trunc(pending);
    int target=zoom_level+steps;
    if(target>5)target=5;
    if(target<1)target=1;
    if(target==zoom_level)return;
    zoom_at(target,x,y);
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[wheel] cursor=%d,%d zoom=%d anchor=%d,%d\n",x,y,zoom_level,
        view_area.x+x*view_area.w/window_width,view_area.y+(y-map_frame.y)*view_area.h/map_frame.h);
}
/* A tool click during a modal report is replayed only after the previous
 * tool's original close handler has returned. This also handles floating
 * construction palettes using their existing native close entry. */
static void inject_click_raw(int x,int y);
static struct { uint32_t owner,deadline; int x,y,active; } toolbar_switch;
static int close_toolbar_panel(uint32_t owner){
    if(mr_queue_close_tool_for(owner)){
        mr_suppress_floating_palette(1);presentation_pending=1;return 1;
    }
    int x,y;
    if(!mr_dismiss_window_point(owner,&x,&y))return 0;
    inject_click_raw(x,y);return 1;
}
static int queue_toolbar_switch(int x,int y){
    int button=mr_toolbar_button_at(x,y);
    if(!button)return 0;
    if(toolbar_switch.active){toolbar_switch.x=x;toolbar_switch.y=y;return 1;}
    uint32_t owner=mr_toolbar_panel_owner();
    if(!owner||!close_toolbar_panel(owner))return 0;
    toolbar_switch.owner=owner;toolbar_switch.x=x;toolbar_switch.y=y;
    toolbar_switch.deadline=SDL_GetTicks()+5000;toolbar_switch.active=1;
    if(getenv("MR_TOOL_SWITCH_TRACE"))fprintf(stderr,"[tool-switch] closing %06x for button %d\n",owner,button);
    return 1;
}
static void dispatch_toolbar_switch(void){
    if(!toolbar_switch.active)return;
    if((int32_t)(SDL_GetTicks()-toolbar_switch.deadline)>=0){toolbar_switch.active=0;return;}
    if(mr_window_is_visible(toolbar_switch.owner)||syn_down||evhead!=evtail)return;
    uint32_t owner=mr_toolbar_panel_owner();
    if(owner){
        if(close_toolbar_panel(owner))toolbar_switch.owner=owner;
        else toolbar_switch.active=0;
        return;
    }
    Rect modal;
    if(mr_modal_bounds(&modal))return;
    int x=toolbar_switch.x,y=toolbar_switch.y;
    toolbar_switch.active=0;
    if(getenv("MR_TOOL_SWITCH_TRACE"))fprintf(stderr,"[tool-switch] opening %d,%d\n",x,y);
    inject_click_raw(x,y);
}
static void dismiss_requested(void){
    int x,y;Rect popup;
    if(mr_menu_popup_bounds(&popup)){evpush(3,27,0,0);return;}
    if(dozer_active&&!modal_pan&&mr_can_pan()){dozer_active=0;presentation_pending=1;return;}
    if(mr_dismiss_point(&x,&y)){
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[dismiss] control %d,%d\n",x,y);
        inject_click_raw(x,y);return;
    }
    if(mr_has_floating_palette()){
        int queued=mr_queue_close_tool();
        mr_suppress_floating_palette(1);toolbar_selection_closed=1;presentation_pending=1;
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[dismiss] floating tool%s\n",queued?" (original close queued)":"");
        if(queued)return;
    }
    evpush(3,27,0,0);
}
// Exercise the real event path, including button-up consumption after zoom.
static void inject_toolbar_controls(void){
    static uint32_t when;static const char *seq;static int init;
    if(!init){seq=getenv("MR_TEST_TOOLS");init=1;}
    if(!seq||!*seq||!game_presentation)return;
    SDL_Rect src,body;if(!toolbar_rect(&src,&body))return;
    if(!when){when=SDL_GetTicks()+600;return;}
    if((int32_t)(SDL_GetTicks()-when)<0)return;
    const char *hour=getenv("MR_TEST_TOOL_HOUR");
    if(hour&&mr_game_hour()!=atoi(hour))return;
    char c=*seq++;SDL_Rect box;int x,y;
    if(c=='.'&&getenv("MR_TEST_HIDDEN_WINDOW")){when=SDL_GetTicks()+400;return;}
    if((c=='R'||c=='T'||c=='E')&&getenv("MR_TEST_HIDDEN_WINDOW")){
        ride_test(c);when=SDL_GetTicks()+450;return;
    }
    if(c=='@'&&getenv("MR_TEST_HIDDEN_WINDOW")){
        static const char *point;
        if(!point)point=getenv("MR_TEST_EDGE_POINTS");
        SDL_Event event={0};event.type=SDL_MOUSEMOTION;
        if(!point||sscanf(point,"%d,%d",&event.motion.x,&event.motion.y)!=2)return;
        point=strchr(point,';');point=point?point+1:"";
        SDL_PushEvent(&event);when=SDL_GetTicks()+500;return;
    }
    if((c=='U'||c=='L'||c=='K')&&getenv("MR_TEST_HIDDEN_WINDOW")){
        SDL_Event event={0};
        if(c=='K'){event.type=SDL_KEYDOWN;event.key.keysym.sym=SDLK_TAB;}
        else{event.type=SDL_MOUSEMOTION;event.motion.x=window_width/2;event.motion.y=c=='U'?1:window_height/2;}
        SDL_PushEvent(&event);when=SDL_GetTicks()+420;return;
    }
    if(c=='P'&&getenv("MR_TEST_HIDDEN_WINDOW")){
        SDL_Event key={0};key.type=SDL_KEYDOWN;key.key.keysym.sym=SDLK_p;
        SDL_PushEvent(&key);when=SDL_GetTicks()+850;return;
    }
    if((c=='^'||c=='~')&&getenv("MR_TEST_WHEEL")){
        SDL_Event wheel={0};
        wheel.type=SDL_MOUSEWHEEL;
        wheel.wheel.windowID=SDL_GetWindowID(win);
        wheel.wheel.y=c=='^'?1:-1;
        wheel.wheel.mouseX=window_width*2/3;wheel.wheel.mouseY=window_height/2;
        const char *point=getenv("MR_TEST_WHEEL");
        if(point)sscanf(point,"%d,%d",&wheel.wheel.mouseX,&wheel.wheel.mouseY);
        SDL_PushEvent(&wheel);when=SDL_GetTicks()+180;return;
    }
    if((c=='B'||c=='O')&&getenv("MR_TEST_HIDDEN_WINDOW")&&modern_toolbar()&&!mr_editor_mode){
        box=site_button(body,c=='O');x=box.x+box.w/2;
    }else if(c=='D'&&getenv("MR_TEST_HIDDEN_WINDOW")&&getenv("MR_TEST_DOZE")){
        static const char *point;
        if(!point)point=getenv("MR_TEST_DOZE");
        if(sscanf(point,"%d,%d",&x,&y)!=2)return;
        point=strchr(point,';');if(point)point++;else point="";
        box=(SDL_Rect){x,y,1,1};
    }else if(c>='1'&&c<='3'&&market_owner&&getenv("MR_TEST_HIDDEN_WINDOW")){
        box=market_ranges[c-'1'];x=box.x+box.w/2;
    }else if((c=='['||c==']')&&!mr_editor_mode){
        box=speed_button(speed_region(body),c==']');x=box.x+box.w/2;
    }else if(c=='G'&&plat_preferences_gear()){
        box=gear_region(body);x=box.x+box.w/2;
    }else if(c=='>'&&modern_toolbar()){
        box=turn_region(body);x=box.x+box.w/2;
    }else if(c=='+'||c=='-'||c=='='){
        box=zoom_region(body);x=box.x+box.w*(c=='-'?1:c=='+'?5:3)/6;
    }else{
        int i=c-'a';if(i<0||i>22)return;
        if(modern_toolbar()||toolbar_bottom)box=toolbar_item(body,i);
        else{
            Rect cell;
            if(!mr_toolbar_cell(i<16?i/2:i-8,i%2,&cell))return;
            box=project_art(src,classic_area(body),cell);
        }
        x=box.x+box.w/2;
    }
    y=box.y+box.h/2;
    int gx=x,gy=y;guest_mouse(&gx,&gy);
    fprintf(stderr,"[test-tools] %c at %d,%d guest %d,%d command %d\n",c,x,y,gx,gy,mr_toolbar_button_at(gx,gy));
    for(int k=0;k<2;k++){
        SDL_Event e={0};e.type=k?SDL_MOUSEBUTTONUP:SDL_MOUSEBUTTONDOWN;
        e.button.button=SDL_BUTTON_LEFT;e.button.x=x;e.button.y=y;SDL_PushEvent(&e);
    }
    when=SDL_GetTicks()+350;
}
static void inject_toolbar_test(void){
    if(!getenv("MR_TEST_TOOLBAR_DRAG")||!game_presentation||modal_pan)return;
    static uint32_t since;static int stage;
    SDL_Rect source,body;if(!toolbar_rect(&source,&body))return;
    uint32_t now=SDL_GetTicks();
    if(!since){since=now?now:1;return;}
    if(stage==0&&now-since>=1200){
        SDL_Rect grip=toolbar_grip(body);
        SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
        e.button.x=grip.x+grip.w/2;e.button.y=grip.y+grip.h/2;SDL_PushEvent(&e);
        memset(&e,0,sizeof e);e.type=SDL_MOUSEMOTION;e.motion.x=window_width*4/5;e.motion.y=window_height/3;SDL_PushEvent(&e);
        memset(&e,0,sizeof e);e.type=SDL_MOUSEBUTTONUP;e.button.button=SDL_BUTTON_LEFT;e.button.x=window_width*4/5;e.button.y=window_height/3;SDL_PushEvent(&e);
        stage++;fprintf(stderr,"[test] drag toolbar\n");
    }else if(stage==1&&now-since>=3000){
        int grid=toolbar_bottom||modern_toolbar();
        SDL_Rect target=grid?icon_region(body,8):classic_area(body);
        int x=target.x+(grid?target.w/2:(14-source.x)*target.w/source.w);
        int y=target.y+(grid?target.h/2:(137-source.y)*target.h/source.h);
        guest_mouse(&x,&y);
        fprintf(stderr,"[test] relocated toolbar click guest %d,%d\n",x,y);
        plat_inject_click(x,y);stage++;
    }
}
static void inject_speed_drag_test(void){
    static const char *test;
    static int initialized,stage,end_x,end_y,requested;
    static uint32_t when,dwell;
    if(!initialized){
        test=getenv("MR_TEST_SPEED_DRAG");
        const char *wait=getenv("MR_TEST_SPEED_DWELL");
        dwell=wait?(unsigned)atoi(wait):test&&strchr(test,',')?3500:1500;
        initialized=1;
    }
    if(!test||!*test)return;
    int x,y,value,target;
    uint32_t now=SDL_GetTicks();
    if(stage==0){
        requested=atoi(test);
        if(!mr_speed_slider_drag_points(requested,&x,&y,&end_x,&end_y)||syn_down||evhead!=evtail)return;
        plat_inject_click(x,y);stage=1;
        fprintf(stderr,"[speed-test] drag thumb from %d,%d to %d,%d\n",x,y,end_x,end_y);
    }else if(stage==1&&syn_down){
        syn_x=end_x;syn_y=end_y;stage=2;
    }else if(stage==2&&!syn_down&&mr_speed_slider_arrow(requested!=0,&x,&y,&value,&target)){
        if(mr_dismiss_point(&x,&y)){
            fprintf(stderr,"[speed-test] thumb reached value %d\n",value);
            plat_inject_click(x,y);stage=3;
        }
    }else if(stage==3&&!mr_speed_slider_arrow(requested!=0,&x,&y,&value,&target)){
        when=now;stage=4;
        fprintf(stderr,"[speed-test] resumed step=%d time=%u\n",simulation_speed,now);
    }else if(stage==4&&now-when>=dwell){
        const char *next=strchr(test,',');
        if(next&&next[1]){
            if(syn_down||evhead!=evtail)return;
            test=next+1;stage=0;
            plat_inject_click(current_language?230:150,10);
        }else{
            SDL_Event event={0};event.type=SDL_QUIT;SDL_PushEvent(&event);stage=5;
        }
    }
}
static void inject_speed_test(void){
    const char *test=getenv("MR_TEST_SPEED_ENDPOINT");if(!test)return;
    static uint32_t next,finished;static int closing;
    uint32_t now=SDL_GetTicks();
    if(finished){
        if(now-finished>=8000){SDL_Event event={0};event.type=SDL_QUIT;SDL_PushEvent(&event);}
        return;
    }
    int x,y,value,target;
    if(!mr_speed_slider_arrow(!strcmp(test,"max"),&x,&y,&value,&target)){
        if(closing){finished=now?now:1;fprintf(stderr,"[speed-test] measurement start tick=%u\n",plat_ticks());}
        return;
    }
    if(closing||now<next||syn_down||evhead!=evtail)return;
    next=now+180;
    if(value!=target){
        plat_inject_click(x,y);fprintf(stderr,"[speed-test] arrow value=%d target=%d\n",value,target);
    }else if(mr_dismiss_point(&x,&y)){
        plat_inject_click(x,y);closing=1;fprintf(stderr,"[speed-test] selected endpoint %d\n",value);
    }
}
static void inject_dismiss_test(void){
    const char *test=getenv("MR_TEST_DISMISS");
    if(!test||!mr_game_window_visible())return;
    static uint32_t since;static int fired;
    Rect modal;
    if(!mr_has_floating_palette()&&!mr_modal_bounds(&modal)){since=0;return;}
    uint32_t now=SDL_GetTicks();
    if(!since){since=now?now:1;return;}
    if(fired||now-since<1100)return;
    fired=1;SDL_Event e={0};
    if(!strcmp(test,"right")){
        e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_RIGHT;
        e.button.x=window_width/2;e.button.y=window_height/2;SDL_PushEvent(&e);
        e.type=SDL_MOUSEBUTTONUP;SDL_PushEvent(&e);
    }else{
        e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_ESCAPE;SDL_PushEvent(&e);
    }
    fprintf(stderr,"[test] dismiss %s\n",test);
}
static void push_test_click(int x,int y){
    SDL_Event e={0};
    e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
    e.button.x=x;e.button.y=y;SDL_PushEvent(&e);
    e.type=SDL_MOUSEBUTTONUP;SDL_PushEvent(&e);
}
static void inject_intro_input_test(void){
    static const char *test;
    static int initialized;
    static uint32_t since;
    if(!initialized){test=getenv("MR_TEST_INTRO_CLICK");initialized=1;}
    Rect modal;
    if(!test||!*test||game_presentation||!mr_modal_bounds(&modal))return;
    uint32_t now=SDL_GetTicks();
    if(!since){since=now?now:1;return;}
    int x,y,delay=1500;
    if(sscanf(test,"%d,%d,%d",&x,&y,&delay)<2)return;
    if(now-since<(unsigned)delay)return;
    push_test_click(x,y);
    fprintf(stderr,"[test] intro click window=%d,%d\n",x,y);
    test=strchr(test,';');if(test)test++;
    since=now;
}
// A popup owns input until the original MenuSelect loop finishes. A
// keyboard reveal stays open while the pointer travels towards the bar.
static int handle_game_menu(const SDL_Event *e){
    if(!game_menu_auto())return 0;
    if(e->type==SDL_WINDOWEVENT&&(e->window.event==SDL_WINDOWEVENT_LEAVE||
                                  e->window.event==SDL_WINDOWEVENT_FOCUS_LOST)){
        show_game_menu(MENU_HIDDEN);
        return 0;
    }
    if(paused||modal_pan||toolbar_drag||sat_drag||right_pressed||!mr_can_pan())return 0;
    if(e->type==SDL_KEYDOWN){
        if(e->key.keysym.sym==SDLK_TAB&&!(e->key.keysym.mod&(KMOD_CTRL|KMOD_GUI|KMOD_ALT|KMOD_SHIFT))){
            if(!e->key.repeat)show_game_menu(menu_reveal?MENU_HIDDEN:MENU_TAB);
            return 1;
        }
        if(e->key.keysym.sym==SDLK_ESCAPE&&menu_reveal){
            show_game_menu(MENU_HIDDEN);
            return 1;
        }
    }
    int click=e->type==SDL_MOUSEBUTTONDOWN;
    if(!click&&(e->type!=SDL_MOUSEMOTION||e->motion.state))return 0;
    int y=click?e->button.y:e->motion.y;
    int x=click?e->button.x:e->motion.x;
    // With edge scrolling enabled, reserve the upper left for menu reveal.
    // Once visible, every translated title must remain reachable.
    int width=edge_scroll?window_width/4:window_width;
    SDL_Rect src,bar;
    if(menu_reveal&&menu_rect(&src,&bar))width=SDL_max(width,bar.w);
    if(x>=0&&x<width&&y>=0&&y<(int)lround((menu_reveal?20:4)*ui_scale))
        show_game_menu(MENU_EDGE);
    else if(click)show_game_menu(MENU_HIDDEN);
    else if(menu_reveal==MENU_EDGE&&!menu_hide_at)menu_hide_at=SDL_GetTicks()+280;
    return 0;
}
static void inject_track_cursor_test(int from_pump);
static int intro_waiting,intro_clicked;
void plat_pump(void){
    mr_music_pump();
    inject_intro_input_test();
    inject_track_cursor_test(1);
    // While paused, service the native window and keyboard here, without
    // returning an idle event to the simulation or advancing scene time.
    uint32_t last_pause_draw=0;
    do{
    const char *quit_after=getenv("MR_TEST_QUIT_AFTER");
    if(quit_after&&mr_game_window_visible()){
        static uint32_t started;static int sent;
        uint32_t now=SDL_GetTicks();
        if(!started)started=now?now:1;
        if(!sent&&now-started>=(unsigned)atoi(quit_after)*1000u){
            sent=1;SDL_Event quit={0};quit.type=SDL_QUIT;SDL_PushEvent(&quit);
        }
    }
    if(paused)edge_armed=0;
    else{inject_pan_test();inject_dismiss_test();}
    if(!paused||getenv("MR_TEST_HIDDEN_WINDOW"))inject_toolbar_controls();
    sat_event_test();
    inject_toolbar_test();
    inject_speed_test();
    inject_speed_drag_test();
    SDL_Event e;
    if(menu_reveal&&(!mr_can_pan()||paused||
        (menu_hide_at&&SDL_TICKS_PASSED(SDL_GetTicks(),menu_hide_at))))show_game_menu(MENU_HIDDEN);
    while(SDL_PollEvent(&e)){
        cursor_event(&e);
        if(intro_waiting){
            // A complete click can arrive between two polls. Consume both
            // halves here, including a release after the menu has appeared.
            if(e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP){
                if(e.button.button==SDL_BUTTON_LEFT){
                    ignore_left_release=e.type==SDL_MOUSEBUTTONDOWN;
                    if(ignore_left_release)intro_clicked=1;
                }
                continue;
            }
            if(e.type==SDL_KEYDOWN||e.type==SDL_MOUSEWHEEL)continue;
        }
        if(prefs.drag_fps){
            if(e.type==SDL_MOUSEMOTION){
                preference_fps_at(e.motion.x);
                continue;
            }
            if(e.type==SDL_MOUSEBUTTONUP&&e.button.button==SDL_BUTTON_LEFT){
                preference_fps_at(e.button.x);
                prefs.drag_fps=0;
                ignore_left_release=0;
                continue;
            }
            if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)
                prefs.drag_fps=0;
        }
        edge_motion(&e);
        if(handle_game_menu(&e))continue;
        if(e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEWHEEL||e.type==SDL_KEYDOWN||
           (e.type==SDL_WINDOWEVENT&&(e.window.event==SDL_WINDOWEVENT_LEAVE||
                                      e.window.event==SDL_WINDOWEVENT_FOCUS_LOST))){
            hint_item=-1;
            presentation_pending=1;
        }
        /* Nothing polls plat_quit_requested, so closing the window has to
         * act here or the title keeps running with no way to stop it. */
        if(e.type==SDL_QUIT){ quit_req=1; plat_shutdown(); exit(0); }
        else if(e.type==SDL_WINDOWEVENT&&(e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED||e.window.event==SDL_WINDOWEVENT_DISPLAY_CHANGED)){
            if(e.window.event==SDL_WINDOWEVENT_DISPLAY_CHANGED)reset_frame_clock();
            update_view();
        }
        else if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){sat_drag=0;right_pressed=right_drag=right_moved=0;finish_toolbar_drag();}
        else if(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_p&&
                !(e.key.keysym.mod&(KMOD_CTRL|KMOD_GUI|KMOD_ALT))&&
                (paused||(game_presentation&&mr_houses_enabled&&mr_can_pan()&&!modal_pan&&
                 !toolbar_drag&&!sat_drag&&!right_pressed&&!mr_train_motion_update_active()))){
            if(!e.key.repeat)toggle_pause();
        }
        else if(paused){
            if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_ESCAPE)toggle_pause();
            if(e.type==SDL_WINDOWEVENT)last_pause_draw=0;
        }
        else if(e.type==SDL_MOUSEWHEEL)map_wheel(&e.wheel);
        else if(e.type==SDL_MOUSEMOTION&&sat_drag){
            int dx=e.motion.x-sat_dx,dy=e.motion.y-sat_dy;
            sat_width=(int)fmax(1,sat_anchor+(abs(dx)>=abs(dy)?dx:dy*128/112));
            presentation_pending=1;
        }
        else if(e.type==SDL_MOUSEMOTION&&toolbar_drag)move_toolbar(e.motion.x,e.motion.y);
        else if((e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP)&&e.button.button==SDL_BUTTON_RIGHT){
            if(e.type==SDL_MOUSEBUTTONDOWN){
                right_pressed=1;right_moved=right_motion_x=right_motion_y=0;
                right_drag=mr_can_pan()&&!mouse_over_ui(e.button.x,e.button.y);
                pan_x_remainder=pan_y_remainder=0;drag_fraction_x=drag_fraction_y=0;
            }else{
                if(right_pressed&&!right_moved)dismiss_requested();
                right_pressed=right_drag=right_moved=0;
            }
        }else if(e.type==SDL_MOUSEMOTION&&right_pressed){
            right_motion_x+=e.motion.xrel;right_motion_y+=e.motion.yrel;
            if(!right_moved&&abs(right_motion_x)<4&&abs(right_motion_y)<4)continue;
            int dx_pixels=right_moved?e.motion.xrel:right_motion_x;
            int dy_pixels=right_moved?e.motion.yrel:right_motion_y;
            right_moved=1;
            if(!right_drag)continue;
            drag_fraction_x-=dx_pixels*(double)view_area.w/window_width;
            drag_fraction_y-=dy_pixels*(double)view_area.h/map_frame.h;
            int dx=(int)drag_fraction_x,dy=(int)drag_fraction_y;
            drag_fraction_x-=dx;drag_fraction_y-=dy;
            if(dx||dy){end_ride();pan_map(dx,dy);}
        }else if((e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP)&&e.button.button==SDL_BUTTON_LEFT){
            if(sat_drag){if(e.type==SDL_MOUSEBUTTONUP)sat_drag=0;continue;}
            if(e.type==SDL_MOUSEBUTTONDOWN){
                SatLayout a;Rect popup;
                int mx=e.button.x,my=e.button.y;
                if(preference_click(mx,my)||stock_page_click(mx,my)){ignore_left_release=1;continue;}
                if(dozer_active&&game_presentation&&!mr_editor_mode&&mr_houses_enabled&&
                   !modal_pan&&mr_can_pan()&&!mouse_over_ui(mx,my)&&inside_rect(map_destination(),mx,my)){
                    int train=ride_hit(mx,my);
                    guest_mouse(&mx,&my);
                    // A second click must never sell the plot just exposed.
                    if(e.button.clicks<2)mr_queue_demolition(mx,my,train);
                    ignore_left_release=1;continue;
                }
                if(ride_click(mx,my)){ignore_left_release=1;continue;}
                if(panel_close_click(mx,my)){ignore_left_release=1;continue;}
                if(!mr_menu_popup_bounds(&popup)&&front_sat(&a)){
                    if(inside_rect(a.grip,mx,my)){
                        sat_drag=1;sat_dx=mx;sat_dy=my;sat_anchor=a.map.w;continue;
                    }
                    if(inside_rect(a.map,mx,my)){
                        sat_pan(a.map,mx,my);ignore_left_release=1;continue;
                    }
                    if(inside_rect(a.outer,mx,my)&&!inside_rect(a.list,mx,my)&&
                       !(inside_rect(a.title,mx,my)&&mx<a.title.x+a.title.h)){
                        ignore_left_release=1;continue;
                    }
                }
            }
            if(toolbar_drag){if(e.type==SDL_MOUSEBUTTONUP)finish_toolbar_drag();continue;}
            if(e.type==SDL_MOUSEBUTTONDOWN&&toolbar_control(e.button.x,e.button.y)){ignore_left_release=1;continue;}
            if(e.type==SDL_MOUSEBUTTONDOWN&&start_toolbar_drag(e.button.x,e.button.y))continue;
            int x=e.button.x,y=e.button.y;
            if(e.type==SDL_MOUSEBUTTONDOWN){
                SDL_Rect source,dest;
                if(toolbar_rect(&source,&dest)&&inside_rect(dest,x,y)){
                    int gx=x,gy=y;
                    guest_mouse(&gx,&gy);
                    if(gx<0||gy<0){ignore_left_release=1;continue;}
                    dozer_active=0;
                    if(queue_toolbar_switch(gx,gy)){ignore_left_release=1;continue;}
                    mr_suppress_floating_palette(0);toolbar_selection_closed=0;
                }
                syn_live=syn_down=syn_pan=0;pan_x_steps=pan_y_steps=pan_x_remainder=pan_y_remainder=0;
                ignore_left_release=mr_floating_palette_suppressed()&&!mouse_over_ui(x,y);
            }
            if(ignore_left_release){if(e.type==SDL_MOUSEBUTTONUP)ignore_left_release=0;continue;}
            guest_mouse(&x,&y);
            if(!game_presentation&&getenv("MR_INTRO_TRACE")&&e.type==SDL_MOUSEBUTTONDOWN)
                fprintf(stderr,"[intro-input] window=%d,%d guest=%d,%d\n",e.button.x,e.button.y,x,y);
            if(e.type==SDL_MOUSEBUTTONDOWN)schedule_click(x,y);
            evpush(e.type==SDL_MOUSEBUTTONDOWN?1:2,0,x,y);
        }
        else if(e.type==SDL_KEYDOWN){
            SDL_Keycode key=e.key.keysym.sym;
            if(key==SDLK_ESCAPE&&(ride_offer>=0||ride_id>=0)&&!modal_pan&&mr_can_pan())end_ride();
            else if(key==SDLK_ESCAPE)dismiss_requested();
            else if(key==SDLK_F9)plat_set_zoom(zoom_level==5?1:zoom_level+1);
            else if(key==SDLK_F10)plat_window_large();
            else if(key==SDLK_F11)plat_fullscreen();
            else if(key==SDLK_EQUALS||key==SDLK_PLUS||key==SDLK_MINUS){
                int z=zoom_level+(key==SDLK_MINUS?-1:1);plat_set_zoom(z);
            }else if(mr_can_pan()&&(key==SDLK_LEFT||key==SDLK_RIGHT||key==SDLK_UP||key==SDLK_DOWN)){
                end_ride();
                pan_map(key==SDLK_LEFT?-32:key==SDLK_RIGHT?32:0,key==SDLK_UP?-16:key==SDLK_DOWN?16:0);
            }else evpush(3,key,0,0);
        }
    }
    // SDL/AppKit can receive native menu actions during a paused simulation
    // or an introductory modal dialog. Host window resizing must not depend
    // on the translated game's event loop or resume the simulation.
    if(paused&&getenv("MR_TEST_HIDDEN_WINDOW")){
        static int test_resize_done;
        const char *test=getenv("MR_TEST_PAUSED_RESOLUTION");
        if(test&&!test_resize_done){
            test_resize_done=1;
            plat_select_resolution(atoi(test));
        }
    }
    apply_requested_window_size();
    if(paused){
        uint32_t tick=SDL_GetTicks();
        if(cursor_dirty||!last_pause_draw||tick-last_pause_draw>=250){
            plat_present();last_pause_draw=tick;
        }
        SDL_Delay(16);
    }
    }while(paused);
    if(cursor_dirty)plat_present();
    dispatch_toolbar_switch();
    if(!toolbar_switch.active){
        scroll_at_edge();
        dispatch_pan();
    }
}

int plat_quit_requested(void){ return quit_req; }
static void inject_track_cursor_test(int from_pump){
    static const char *test;
    static int initialized,drag,holding,cancelled;
    static uint32_t since;
    if(!initialized){test=getenv("MR_TEST_TRACK_CURSOR");drag=getenv("MR_TEST_TRACK_DRAG")!=NULL;initialized=1;}
    if(!mr_game_window_visible())return;
    uint32_t now=SDL_GetTicks();
    if(!test||!*test){
        if(holding&&now-since>=400){
            syn_down=1;holding=0;since=now;
            fprintf(stderr,"[test-track-cursor] release %u\n",now);
        }else if(initialized&&since&&from_pump&&!cancelled&&getenv("MR_TEST_TRACK_CANCEL")&&now-since>=700){
            SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_ESCAPE;SDL_PushEvent(&e);
            cancelled=1;fprintf(stderr,"[test-track-cursor] cancel %u\n",now);
        }
        return;
    }
    Rect modal;
    int dialog_click=*test=='!'&&game_presentation&&getenv("MR_TEST_HIDDEN_WINDOW")&&mr_modal_bounds(&modal);
    if(!holding&&((!mr_has_floating_palette()&&!dialog_click)||syn_down||(drag&&!from_pump)))return;
    if(!since){since=now?now:1;return;}
    int x,y,delay=150;
    // A leading ! clicks a tool option in window coordinates before
    // continuing the cursor sequence on the map in guest coordinates.
    int click=*test=='!';
    if(click&&(!from_pump||holding))return;
    if(sscanf(test+click,"%d,%d,%d",&x,&y,&delay)<2)return;
    if(now-since<(unsigned)delay)return;
    if(click){
        if(!preference_click(x,y)){
            guest_mouse(&x,&y);
            plat_inject_click(x,y);
        }else prefs.drag_fps=0;
    }else if(drag&&!holding){
        plat_inject_click(x,y);syn_down=1000000000;holding=1;
    }else{
        syn_x=x;syn_y=y;syn_live=1;
    }
    fprintf(stderr,"[test-track-cursor] %u guest=%d,%d\n",now,x,y);
    test=strchr(test,';');if(test)test++;
    since=now;
}
void plat_get_mouse(int *h,int *v){
    inject_track_cursor_test(0);syn_tick();
    if(syn_live){if(h)*h=syn_x;if(v)*v=syn_y;return;}
    if(!win){if(h)*h=0;if(v)*v=0;return;}
    int x,y;window_pointer(&x,&y);
    float lx=x,ly=y;
    if(ren)SDL_RenderWindowToLogical(ren,x,y,&lx,&ly);
    int gh=(int)lx,gv=(int)ly;
    guest_mouse(&gh,&gv);
    if(h)*h=gh;
    if(v)*v=gv;
}
static void inject_button_test(void){
    static unsigned calls;
    const char *test_click=getenv("MR_BUTTONCLICK");
    if(test_click) {
        unsigned after=100;int x=320,y=240;
        if(sscanf(test_click,"%d,%d,%u",&x,&y,&after)>=2&&++calls==after){
            if(intro_waiting)push_test_click(x,y);
            else plat_inject_click(x,y);
        }
    }
}

// Run the original slideshow on a monotonic clock. Service the window even
// when the game is not yet polling for events or drawing its main menu.
int plat_intro_wait(unsigned seconds){
    uint32_t start=SDL_GetTicks();
    intro_waiting=1;
    intro_clicked=0;
    if(getenv("MR_INTRO_TRACE"))fprintf(stderr,"[intro] picture=%d seconds=%u\n",mr_intro_art(),seconds);
    do{
        inject_button_test();
        plat_pump();
        if(presentation_pending)plat_present();
        if(intro_clicked)break;
        SDL_Delay(8);
    }while(SDL_GetTicks()-start<seconds*1000u);
    intro_waiting=0;
    return intro_clicked;
}
int plat_button(void){
    inject_track_cursor_test(0);
    if(toolbar_drag||sat_drag)return 0;
    if(presentation_pending&&!mr_game_window_visible())plat_present();
    inject_button_test();
    syn_tick();
    if(syn_live) return syn_down>0;
    SDL_PumpEvents();
    return (SDL_GetMouseState(NULL,NULL)&SDL_BUTTON(SDL_BUTTON_LEFT))!=0;
}
uint32_t plat_ticks(void){ return (uint32_t)((mr_scene_ticks()-start_ms)*60u/1000u); }

/* Injected from the Toolbox HAL rather than counted here: this function is
 * also polled by the modal-dialog loop long before the title reaches its own
 * event loop, so a count kept here fires the click into the wrong consumer. */
/* PostEvent: the title putting an event into its own queue. It expects to
 * read it back out of GetNextEvent like any other. */
void plat_post_event(int what, int msg){ evpush(what, msg, syn_x, syn_y); }

int plat_flush_events(uint16_t which,uint16_t stop) {
    unsigned write_index=evhead; int stopped=0;
    for(unsigned i=evhead;i!=(unsigned)evtail;i=(i+1)%EVQ){
        unsigned bit=evq[i].what>=0&&evq[i].what<16?1u<<evq[i].what:0;
        if(!stopped&&(stop&bit)) stopped=evq[i].what;
        if(stopped||!(which&bit)){evq[write_index]=evq[i];write_index=(write_index+1)%EVQ;}
    }
    evtail=(int)write_index;
    return stopped;
}


void plat_inject_click(int x,int y){
    if(queue_toolbar_switch(x,y))return;
    inject_click_raw(x,y);
}
static void inject_click_raw(int x,int y){
    Rect toolbar;
    if(mr_toolbar_bounds(&toolbar)&&x>=toolbar.left&&x<toolbar.right&&y>=toolbar.top&&y<toolbar.bottom){mr_suppress_floating_palette(0);toolbar_selection_closed=0;}
    syn_x = x; syn_y = y; syn_live = 1; syn_pan=0;
    /* How long the press is held, counted in guest observations of the mouse.
     * Too short and a title that has not reached its tracking loop yet sees
     * the button already up; MRHOLD tunes it. */
    {   const char *e = getenv("MRHOLD"); syn_down = e ? atoi(e) : 30;
        if(syn_down < 1) syn_down = 1; }
    schedule_click(x,y);
    evpush(1/*mouseDown*/, 0, x, y);
    fprintf(stderr, "[click] %d,%d\n", x, y);
}

int plat_next_event(int *what,int *msg,int *h,int *v){
    if(evhead==evtail){
        syn_tick();
        /* MRKEYS=1: answer modal dialogs with Return so an unattended run keeps
         * going. Off by default here -- with a window open there is a person to
         * click, and a synthetic keypress would fight them for the dialog. */
        static int on=-1; static long polls; static long sent;
        static long cap;
        if(on<0){ const char *e=getenv("MRKEYS"); on = e?atoi(e):0;
                  const char *c=getenv("MRKEYSN"); cap = c?atol(c):0; }
        /* MRKEYSN=<n>: stop after n keys. Unattended Returns are needed to get
         * past a modal dialog, but a title that keeps receiving them walks its
         * own menus and eventually quits -- which is what was ending these
         * runs a few seconds after the dialog was dismissed. */
        if(on && (!cap || sent < cap) && ++polls % 3000 == 0){
            sent++;
            if(what)*what=3; if(msg)*msg=13; if(h)*h=0; if(v)*v=0; return 1; }
        if(what)*what=0; return 0; }
    if(what)*what=evq[evhead].what; if(msg)*msg=evq[evhead].msg;
    if(h)*h=evq[evhead].h; if(v)*v=evq[evhead].v;
    if(syn_pan&&evq[evhead].what==2){syn_live=syn_pan=0;}
    evhead=(evhead+1)%EVQ; return 1;
}

void plat_audio_pcm(const uint8_t *samples,unsigned count) {
    const char *path=getenv("MR_AUDIO_CAPTURE");
    static FILE *capture;
    if(path&&!capture)capture=fopen(path,"wb");
    if(capture){fwrite(samples,1,count,capture);fflush(capture);}
    if(!audio_device)return;
    unsigned queued=SDL_GetQueuedAudioSize(audio_device);
    if(audio_started&&queued==0){
        audio_underruns++;SDL_PauseAudioDevice(audio_device,1);audio_started=0;
        if(getenv("MR_AUDIO_TRACE"))fprintf(stderr,"[audio] rebuffer %u\n",audio_underruns);
    }
    if(queued<22200/2)SDL_QueueAudio(audio_device,samples,count);
    if(!audio_started&&(mr_editor_mode||SDL_GetQueuedAudioSize(audio_device)>=370*6)){
        SDL_PauseAudioDevice(audio_device,0);audio_started=1;
    }
}

void plat_shutdown(void){
#ifdef __APPLE__
    plat_stop_display_link();
    // The Metal HUD asks the main queue for layer insets after a present.
    // Let pending callbacks run with a live layer, before SDL destroys
    // the renderer and Cocoa_VideoQuit runs the main loop one last time.
    if(ren&&getenv("MTL_HUD_ENABLED")){
        SDL_RenderFlush(ren);
        plat_drain_hud_events();
    }
#endif
    mr_music_shutdown();
    art_release();
    reset_dock();
    mr_houses_enable(0);
    mr_train_motion_enable(0);
    free(neutral_toolbar);neutral_toolbar=NULL;
    free(uploaded_pixels);uploaded_pixels=NULL;
    for(int i=0;i<INFO_TEXTURE_CAP;i++)if(info_textures[i].label.texture)SDL_DestroyTexture(info_textures[i].label.texture);
    for(int i=0;i<32;i++)if(label_textures[i].texture){SDL_DestroyTexture(label_textures[i].texture);label_textures[i].texture=NULL;}
    if(audio_device)SDL_CloseAudioDevice(audio_device);
    if(sat_land)SDL_DestroyTexture(sat_land);sat_land=NULL;
    if(rescue_texture)SDL_DestroyTexture(rescue_texture);
    rescue_texture=NULL;
    if(air_texture)SDL_DestroyTexture(air_texture);air_texture=NULL;
    if(win)reset_cursor();
    if(tex)SDL_DestroyTexture(tex);if(map_tex)SDL_DestroyTexture(map_tex);if(ren)SDL_DestroyRenderer(ren);free(resolution_modes);resolution_modes=NULL;
    if(win)SDL_DestroyWindow(win); SDL_Quit();
}
