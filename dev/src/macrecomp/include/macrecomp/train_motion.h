#ifndef MACRECOMP_TRAIN_MOTION_H
#define MACRECOMP_TRAIN_MOTION_H
#include "macrecomp/toolbox.h"
int mr_track_height(unsigned tile);
const uint8_t *mr_track_map(void);
int64_t mr_company_assets(void);
void mr_project_lot(int cell,int *x,int *y);
int mr_skip_factory(unsigned x,unsigned y,unsigned sx,unsigned sy);
unsigned mr_approach_stock(unsigned cell);
int mr_satellite_train(unsigned id,int *u,int *v);
int mr_train_at(double x,double y);
int mr_train_focus(unsigned id,int origin_x,int origin_y,double *x,double *y);
typedef struct {
    unsigned used,selected,model,cars,load,status;
} MRTrainRegistry;
MRTrainRegistry mr_train_registry(void);
typedef struct {
    double x,y,ux,uy; // roof centre and outward unit vector in the 2:1 projection
    int target_x,target_y;
} MRDirectionArrow;
void mr_train_arrows(int ox,int oy,MRDirectionArrow out[2]);

/* Original draw-call observer. Only the presentation layer consumes its data. */
typedef struct {
    int kind;
    uint32_t sprite, source, bitmap, clip;
    uint16_t cell;
    int x,y;
    unsigned house,original_y;
    uint16_t world_cell;
    uint32_t source_arg,original_source;
} MRTrainDrawCall;

extern int mr_train_motion_enabled,mr_map_turn;
typedef struct { uint32_t sp,x,y,ox,oy; } MRProjection;
void mr_projection_enter(MRProjection *,uint32_t,uint32_t);
void mr_projection_leave(const MRProjection *,uint32_t);
unsigned mr_oriented_slot(unsigned);
extern uint32_t mr_train_display_entry,mr_train_blit_entry,mr_train_movement_entry,mr_train_direction_entry;
void mr_train_motion_configure(uint32_t display_entry,uint32_t blit_entry,
                               uint32_t draw_entry,uint32_t map_buffer_slot,
                               uint32_t movement_entry,uint32_t train_table_slot,
                               uint32_t full_tile_entry,uint32_t partial_tile_entry,uint32_t height_table_slot,
                               uint32_t direction_entry);
int mr_train_motion_update_active(void);
int mr_train_covers_pixel(unsigned pos,int interpolating);
int mr_train_pixel_restored(unsigned pos,int interpolating);
void mr_train_motion_enable(int enabled);
void mr_train_motion_reset(void);
void mr_train_motion_turn(void);
void mr_map_scroll(uint32_t base,Rect dest,int dx,int dy);
void mr_train_motion_cadence_changed(void);
void mr_train_motion_begin_call(MRTrainDrawCall *call,uint32_t addr,uint32_t caller,uint32_t sp,uint32_t frame);
void mr_train_motion_end_call(const MRTrainDrawCall *call);
void mr_train_motion_copy(uint32_t base,Rect source,Rect global_dest,Rect clip,
                          const uint8_t *map_pixels,const uint8_t *map_valid,int direct);
void mr_train_motion_apply(uint32_t *frame,const uint32_t palette[16],Rect area,double sample);
const uint32_t *mr_train_motion_preview(const uint32_t *frame);
struct SDL_Renderer;
struct SDL_Rect;
void mr_train_lights(struct SDL_Renderer *renderer,const struct SDL_Rect *view,int reflections);
int mr_train_motion_render(struct SDL_Renderer *renderer,const struct SDL_Rect *view,int smooth);
#endif
