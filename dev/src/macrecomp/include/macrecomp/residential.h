#ifndef MR_RESIDENTIAL_H
#define MR_RESIDENTIAL_H
#include "macrecomp/toolbox.h"
struct SDL_Renderer;
struct SDL_Rect;
enum { MR_BASE_TILES=402, MR_HOUSE_COUNT=MR_BASE_TILES+3*16, MR_ART_BITS=20, MR_ART_MASK=(1u<<MR_ART_BITS)-1 };
extern int mr_houses_enabled,mr_lot_boundaries;
enum { MR_HEADLIGHT_REACH=50 };
int mr_car_resident(unsigned);
void mr_car_strip(struct SDL_Renderer *,unsigned,float,float,float,float,float,float,float,float);
void mr_car_submit(struct SDL_Renderer *);
int mr_foreground_mask(unsigned pos,uint8_t alpha[8][8]);
void mr_car_edge(struct SDL_Renderer *,unsigned,float,float,float,float,float,float,const uint8_t alpha[8][8]);
uint64_t mr_scene_ticks(void);
int mr_rail_light_level(void);
unsigned mr_facade_glow(struct SDL_Renderer *,const struct SDL_Rect *,double,double,double,double,int,double,double);
extern uint64_t *mr_house_buffer;
extern uint16_t *mr_lot_cell;
int mr_visible_lot(int x,int y);
void mr_storage_open(const char *path);
void mr_storage_save(const char *path);
void mr_storage_update(const uint8_t *map);
void mr_color_curve(const unsigned char *,unsigned,uint32_t *,int stride,int size);
uint32_t *mr_set_curve_pixels(const unsigned char *,unsigned);
uint32_t mr_train_art(unsigned slot,double x,double y);
enum { MR_SKI_FIRST=394, MR_SKI_END=402 };
// The two 2x2 ski layouts replace slope IDs 12 and 13. The terrain
// sprites for all four compass directions occupy atlas slots 9..12.
static inline int mr_ski_slope(unsigned n,int turn){
    if(n<MR_SKI_FIRST||n>=MR_SKI_END)return 0;
    return 9+(((n-MR_SKI_FIRST)/4+4-turn)&3);
}
static inline int mr_station_tile(unsigned n){
    return (n>=252&&n<264)||(n>=268&&n<272);
}
static inline int mr_vehicle_tile(unsigned n){
    return (n>=284&&n<=289)||(n>=298&&n<370);
}
extern uint8_t mr_house_edge[MR_HOUSE_COUNT*1024+1];
void mr_preview_scene(struct SDL_Renderer *renderer,unsigned id,const struct SDL_Rect *target);
void mr_preview_sprite(struct SDL_Renderer *renderer,unsigned slot,const struct SDL_Rect *target);
void mr_houses_configure(uint32_t source_table);
void mr_houses_enable(int on);
void mr_houses_preload(struct SDL_Renderer *renderer);
void mr_houses_reset(void);
uint32_t mr_house_source(uint32_t source, unsigned *slot, unsigned cell);
int mr_ground_at(unsigned pos);
void mr_houses_copy(Rect part,int ox,int oy,int direct);
void mr_houses_scroll(int dx,int dy);
void mr_houses_warm_ride(const struct SDL_Rect *target);
int mr_houses_follow_area(const struct SDL_Rect *screen,Rect *area);
void mr_houses_palette(const uint32_t colors[16]);
int mr_arrow_input(double map_x,double map_y,int *x,int *y);
void mr_buffer_foreground(struct SDL_Renderer *,const struct SDL_Rect *,int,int);
void mr_tower_roof(int left,int top);
void mr_airport_bay(int left,int top,int cell);
void mr_runway_flight(int behind);
int mr_draw_map_base(void);
int mr_houses_render(struct SDL_Renderer *renderer,const struct SDL_Rect *view,const uint32_t *frame,int interpolating,int following);
#endif
