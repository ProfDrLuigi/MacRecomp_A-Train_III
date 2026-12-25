/* Optional interpolation of original train drawing. Read the original train
 * record's ordered cars and the original tile renderer's coordinates. The
 * original simulation, palette, track layout and sprite pixels are unchanged. */
#include "macrecomp/train_motion.h"
#include "rail_topology.h"
#include "macrecomp/rail_geometry.h"
#include "macrecomp/residential.h"
#include "macrecomp/m68k.h"
#include <SDL.h>
#include "map_projection.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif

enum { W=QD_MAX_W,H=QD_MAX_H,PIXELS=W*H,MAX_EVENT_CARS=128,TRAINS=128,CARS=3,MAX_ANIMATIONS=TRAINS*CARS };
typedef struct {
    uint32_t *key;
    uint16_t *cell,*background_depth,*background_sprite,*edge_depth;
    uint8_t *background,*foreground;
} Layer;
typedef struct { uint32_t key; uint16_t cell; unsigned pixels; } Car;
enum { MAX_PATH_POINTS=5 };
typedef struct {
    double x,y,depth,step;
    unsigned pose;
} MotionPoint;
typedef struct {
    uint32_t key,start,duration;
    uint16_t cell;
    unsigned pixels,point_count,braking;
    int arrival_load;
    uint32_t rest_ms;
    int stopped_frame;
    double entry_rate;
    MotionPoint path[MAX_PATH_POINTS];
} Animation;
typedef struct {
    Animation motion;
    int x,y;
    double offset_x,offset_y,depth;
    unsigned train,slot,source_pixels,art_slot;
    MRRailPose curve;
    double track_half;
    uint32_t pixels[32*32];
} Draw;
typedef struct {
    uint32_t id;
    uint16_t cells[CARS];
    int count,active,returning,loads,dwell;
    unsigned last_station,freight;
    unsigned engine;
} TrainState;
typedef struct {
    uint32_t serial,id;
    Rect bounds;
    TrainState previous,current;
    Car before[MAX_EVENT_CARS],after[MAX_EVENT_CARS];
    uint32_t placements[CARS],screen_placements[CARS];
    int before_count,after_count,active,overflow;
} Update;

int mr_train_motion_enabled;
uint32_t mr_train_display_entry,mr_train_blit_entry,mr_train_movement_entry,mr_train_direction_entry;
static uint32_t draw_entry,buffer_slot,train_slot,full_tile,partial_tile,offscreen_base,height_slot;
static Layer offscreen,screen;
static uint32_t *stamp;
static TrainState movement;
// One freight train carries at most two pairs of crates. Compare the
// actual depot changes, not candidates visited by the factory search.
typedef struct { unsigned cell,slot; } Transfer;
static Transfer arrival[25][CARS-1];
static uint8_t stock_before[2*64*112];
static const uint8_t *transfer_map;
static unsigned short held_stock[64*112+1];
static uint16_t last_lead[TRAINS];
static int travel_x[TRAINS],travel_y[TRAINS];
static Update update;
static Animation animations[TRAINS][CARS];
/* Partial tile updates can omit a middle wagon whose bitmap stays identical
 * when the consist advances. Retain the screen placement of every car,
 * including cells that were not copied during the most recent movement. */
enum { MAP_CELLS=64*128+1,CELL_KEYS=3 };
static uint32_t screen_cell_keys[MAP_CELLS][CELL_KEYS];
static Draw draws[MAX_ANIMATIONS];
static int draw_count;
static Rect draw_area;
static uint32_t draw_palette[16];
static uint8_t *restored;
static uint32_t *preview;
typedef struct { SDL_Texture *texture; int width,height; } TrainTexture;
static TrainTexture train_textures[TRAINS][CARS];
// Keep one transparent pixel between patches for the linear sampler.
enum { BEND_COLS=8 };
typedef struct {
    const Draw *car;
    SDL_Rect src;
    int ready;
} BendPatch;
static BendPatch bends[MAX_ANIMATIONS];
static SDL_Texture *bend_atlas;
static uint32_t *bend_pixels;
static int bend_width,bend_height,bend_size;
static unsigned opaque_count[432],art_slots[432];
static double body_x[432],body_y[432];
static uint8_t sprite_raster[432][512],sprite_heights[432];
static uint8_t sprite_colors[432][16];
static uint32_t sprite_sources[432],last_step[TRAINS],step_duration[TRAINS],observed_step[TRAINS];
static unsigned event_trace_count,frame_trace_count,depth_trace_count;

int mr_track_height(unsigned tile){
    unsigned id=tile+4;
    return tile>=60&&tile<96&&sprite_heights[id]?sprite_heights[id]:15;
}
static int is_train(unsigned sprite){
    return (sprite>=320&&sprite<=391)||(sprite>=288&&sprite<=293);
}
static uint32_t make_key(unsigned sprite,int x,int y){
    if(sprite>=432||x< -64||x>1983||y< -64||y>1983)return 0;
    return ((sprite+1)<<22)|((unsigned)(x+64)<<11)|(unsigned)(y+64);
}
static unsigned sprite_id(uint32_t key){return (key>>22)-1;}
static int sprite_x(uint32_t key){return (int)((key>>11)&2047)-64;}
static int sprite_y(uint32_t key){return (int)(key&2047)-64;}
static uint32_t translate_key(uint32_t key,int dx,int dy){
    return key?make_key(sprite_id(key),sprite_x(key)+dx,sprite_y(key)+dy):0;
}
/* The game stores a staggered diamond grid. Work in half-columns so
 * both axes have equal length in the ground plane. The renderer visits
 * projected rows back to front; only source lookups go the other way.
 * The simulation, train records and scenario arrays stay in world space. */
int mr_map_turn;
static void turn_cell(int *x,int *y,int turns){
    int u=2*(*x)+(*y&1)-64,v=*y-56;
    for(int i=0;i<turns;i++){int t=u;u=-v;v=t;}
    *y=v+56;*x=(u+64-(*y&1))/2;
}
// Ground centre relative to the backing map's origin, in guest pixels.
void mr_project_lot(int cell,int *x,int *y){
    int u=cell%64,v=cell/64;
    turn_cell(&u,&v,mr_map_turn);
    *x=32*u+16*(v&1);*y=8*v;
}
static unsigned turn_slot(unsigned n){
    // Orientation families from the colour tile table. Static buildings
    // are upright billboards. Track bends and vehicle chords have 8/12 poses.
    static const unsigned char chord[]={4,10,6,11,0,1,2,3,5,7,8,9};
    static const unsigned char shore[]={29,30,31,28,33,32,35,43,38,46,54,41,44,57,34,42,
                                        56,45,53,40,48,37,51,59,36,49,52,39,47,55,50,58};
    if(n>=28&&n<60)return shore[n-28];
    if((n>=60&&n<68)||(n>=96&&n<100))return n^2;
    if((n>=68&&n<92)||(n>=100&&n<124)){
        unsigned first=n<100?68:100;
        return first+((n-first)&~7u)+((n-first+6)%8);
    }
    if(n>=92&&n<96)return n^1;
    if((n>=252&&n<264)||(n>=268&&n<272))return (n&~3u)+((n+3)%4);
    if(n>=284&&n<290)return n<287?n+3:n-3;
    if(n>=298&&n<370)return n-(n-298)%12+chord[(n-298)%12];
    if(n>=370&&n<386)return 370+((n-370)&~7u)+((n-370+6)%8);
    return n;
}
unsigned mr_oriented_slot(unsigned n){
    for(int i=0;i<mr_map_turn;i++)n=turn_slot(n);
    return n;
}
void mr_projection_enter(MRProjection *p,uint32_t addr,uint32_t sp){
    p->sp=0;
    if(!mr_map_turn||!mr_houses_enabled||(!mr_editor_mode&&full_tile!=0x24225c)||sp>M.memsize-32)return;
    uint32_t point_to_cell=mr_editor_mode?0x26845a:0x265ae4;
    if(addr==point_to_cell){p->sp=sp;return;} // screen point -> world cell after return
    int inverse=addr==full_tile||addr==partial_tile;
    int projection=mr_editor_mode?(addr==0x25ee68||addr==0x268404):
        (addr==0x25aaea||addr==0x25ad76||addr==0x265a8e);
    if(!inverse&&!projection)return;
    int x=(int32_t)m68k_r32(sp),y=(int32_t)m68k_r32(sp+4);
    if(x< -2||y< -4||x>65||y>132)return;
    int a=x,b=y;
    turn_cell(&a,&b,inverse?4-mr_map_turn:mr_map_turn);
    if(inverse){
        // Extra margin requested by the original painter at the map edges.
        if(b<0)b&=1;if(b>111)b=110+(b&1);
        if(a<0)a=0;if(a>63)a=63;
    }
    p->sp=sp;p->x=x;p->y=y;
    if(addr==full_tile){
        p->ox=m68k_r32(sp+24);p->oy=m68k_r32(sp+28);
        m68k_w32(sp+24,p->ox+32*(x-a)+16*((y&1)-(b&1)));
        m68k_w32(sp+28,p->oy+8*(y-b));
    }
    m68k_w32(sp,a);m68k_w32(sp+4,b);
}
void mr_projection_leave(const MRProjection *p,uint32_t addr){
    uint32_t sp=p->sp;
    if(!sp)return;
    if(addr==(mr_editor_mode?0x26845a:0x265ae4)){
        uint32_t ax=m68k_r32(sp+8),ay=m68k_r32(sp+12);
        if(!ax||!ay||ax>M.memsize-4||ay>M.memsize-4)return;
        int x=(int32_t)m68k_r32(ax),y=(int32_t)m68k_r32(ay);
        if(x<0||x>=64||y<0||y>=112)return;
        turn_cell(&x,&y,4-mr_map_turn);
        m68k_w32(ax,x);m68k_w32(ay,y<0?0:y>111?111:y);
        return;
    }
    m68k_w32(sp,p->x);m68k_w32(sp+4,p->y);
    if(addr==full_tile){m68k_w32(sp+24,p->ox);m68k_w32(sp+28,p->oy);}
}
static uint16_t map_cell(unsigned x,unsigned y){
    if(mr_map_turn&&x<64&&y<128){
        int a=x,b=y;turn_cell(&a,&b,mr_map_turn);x=a;y=b;
    }
    return x<64&&y<128?(uint16_t)(1+x+y*64):0;
}
static int allocate_layer(Layer *layer){
    layer->key=calloc(PIXELS,sizeof *layer->key);
    layer->cell=calloc(PIXELS,sizeof *layer->cell);
    layer->background_depth=calloc(PIXELS,sizeof *layer->background_depth);
    layer->edge_depth=calloc(PIXELS,sizeof *layer->edge_depth);
    if(getenv("MR_TRAIN_PART_TRACE"))layer->background_sprite=calloc(PIXELS,sizeof *layer->background_sprite);
    layer->background=malloc(PIXELS);
    layer->foreground=malloc(PIXELS);
    if(!layer->key||!layer->cell||!layer->background_depth||!layer->edge_depth||(getenv("MR_TRAIN_PART_TRACE")&&!layer->background_sprite)||!layer->background||!layer->foreground)return 0;
    memset(layer->background,255,PIXELS);
    return 1;
}
static void free_layer(Layer *layer){
    free(layer->key);free(layer->cell);free(layer->background_depth);free(layer->edge_depth);free(layer->background_sprite);free(layer->background);free(layer->foreground);
    *layer=(Layer){0};
}
void mr_train_motion_configure(uint32_t display,uint32_t blit,uint32_t draw,uint32_t slot,
                               uint32_t move,uint32_t table,uint32_t full,uint32_t partial,uint32_t heights,
                               uint32_t direction){
    mr_train_direction_entry=direction;
    mr_train_display_entry=display;mr_train_blit_entry=blit;draw_entry=draw;buffer_slot=slot;
    mr_train_movement_entry=move;train_slot=table;full_tile=full;partial_tile=partial;height_slot=heights;
}
void mr_train_motion_cadence_changed(void){
    memset(last_step,0,sizeof last_step);
    memset(step_duration,0,sizeof step_duration);
    memset(observed_step,0,sizeof observed_step);
}
static uint32_t turn_started;
static void clear_placements(void){
    if(offscreen.key){memset(offscreen.key,0,PIXELS*sizeof *offscreen.key);memset(offscreen.cell,0,PIXELS*sizeof *offscreen.cell);memset(offscreen.background_depth,0,PIXELS*sizeof *offscreen.background_depth);if(offscreen.background_sprite)memset(offscreen.background_sprite,0,PIXELS*sizeof *offscreen.background_sprite);memset(offscreen.background,255,PIXELS);}
    if(screen.key){memset(screen.key,0,PIXELS*sizeof *screen.key);memset(screen.cell,0,PIXELS*sizeof *screen.cell);memset(screen.background_depth,0,PIXELS*sizeof *screen.background_depth);if(screen.background_sprite)memset(screen.background_sprite,0,PIXELS*sizeof *screen.background_sprite);memset(screen.background,255,PIXELS);}
    if(offscreen.edge_depth)memset(offscreen.edge_depth,0,PIXELS*sizeof *offscreen.edge_depth);
    if(screen.edge_depth)memset(screen.edge_depth,0,PIXELS*sizeof *screen.edge_depth);
    if(stamp)memset(stamp,0,PIXELS*sizeof *stamp);
    memset(screen_cell_keys,0,sizeof screen_cell_keys);
    offscreen_base=0;draw_count=0;
}
void mr_train_motion_reset(void){
    clear_placements();
    turn_started=0;
    memset(arrival,0,sizeof arrival);memset(held_stock,0,sizeof held_stock);
    memset(last_lead,0,sizeof last_lead);
    memset(travel_x,0,sizeof travel_x);memset(travel_y,0,sizeof travel_y);
    movement=(TrainState){0};update=(Update){0};
    memset(animations,0,sizeof animations);
    mr_train_motion_cadence_changed();
}
static int cell_delta(uint16_t a,uint16_t b,int vertical){
    int i=a-1,j=b-1;
    return vertical ? 8*(i/64-j/64) : 32*(i%64-j%64)+16*((i/64&1)-(j/64&1));
}
static unsigned sprite_for_slot(unsigned slot,unsigned first){
    uint32_t table=mr_editor_mode?0xf7fe2:0xf89a8;
    for(unsigned id=first;id<432;id++)if(m68k_r16(table+2*id)==slot)return id;
    return 432;
}
static uint16_t turned_cell(int cell){
    if(cell<=0||cell>=MAP_CELLS)return 0;
    int x=(cell-1)%64,y=(cell-1)/64;
    turn_cell(&x,&y,1);
    return (unsigned)x<64&&(unsigned)y<128?1+x+64*y:0;
}
// A camera turn only invalidates the bitmap placements. Keep the train's
// measured cadence, braking and progress along each remaining rail segment.
void mr_train_motion_turn(void){
    if(!mr_train_motion_enabled){mr_train_motion_reset();return;}
    clear_placements();
    if(!turn_started)turn_started=(uint32_t)mr_scene_ticks();
    for(unsigned id=0;id<TRAINS;id++){
        last_lead[id]=turned_cell(last_lead[id]);
        int dx=travel_x[id];
        travel_x[id]=-2*travel_y[id];travel_y[id]=dx/2;
        for(int j=0;j<CARS;j++){
            Animation *a=&animations[id][j];
            if(!a->cell)continue;
            uint16_t dest=turned_cell(a->cell);
            if(!dest){*a=(Animation){0};continue;}
            // Modern paths retain complete tile contacts. Depth is twice
            // the signed cell offset, even for an unfinished bend.
            for(unsigned k=0;k<a->point_count;k++){
                MotionPoint *p=&a->path[k];
                uint16_t cell=turned_cell(a->cell+(int)lround(p->depth*.5));
                if(!cell){*a=(Animation){0};break;}
                p->x=cell_delta(cell,dest,0);p->y=cell_delta(cell,dest,1);
                p->depth=2.0*(cell-dest);
                if(p->pose){
                    unsigned slot=turn_slot(art_slots[p->pose-1]);
                    unsigned sprite=sprite_for_slot(slot,0);
                    p->pose=is_train(sprite)?sprite+1:0;
                    if(p->pose)art_slots[sprite]=slot;
                }
            }
            if(a->cell){a->cell=dest;a->key=0;a->pixels=0;}
        }
    }
}
// The full map repaint blocks simulation and presentation. Exclude its
// duration from both the running animation and the next step measurement.
static void resume_after_turn(uint32_t now){
    if(!turn_started)return;
    uint32_t delay=now-turn_started;
    turn_started=0;
    for(unsigned id=0;id<TRAINS;id++){
        if(last_step[id])last_step[id]+=delay;
        for(int j=0;j<CARS;j++)if(animations[id][j].cell)animations[id][j].start+=delay;
    }
}
static void release_train_textures(void){
    if(bend_atlas)SDL_DestroyTexture(bend_atlas);
    bend_atlas=NULL;
    free(bend_pixels);
    bend_pixels=NULL;
    bend_width=bend_height=0;
    for(unsigned id=0;id<TRAINS;id++)for(unsigned slot=0;slot<CARS;slot++){
        TrainTexture *texture=&train_textures[id][slot];
        if(texture->texture)SDL_DestroyTexture(texture->texture);
        *texture=(TrainTexture){0};
    }
}
static void release_layers(void){
        mr_train_motion_enabled=0;
        free_layer(&offscreen);free_layer(&screen);free(stamp);stamp=NULL;
        free(restored);restored=NULL;free(preview);preview=NULL;
        release_train_textures();
        mr_train_motion_reset();
}
/* Modern headlights need the same visibility/cell registry when the
 * player selects stepped motion. Keep sound and interpolation independent. */
void mr_train_motion_enable(int enabled){
    if(!enabled&&!mr_houses_enabled){release_layers();return;}
    if(screen.key){
        if(!enabled&&mr_train_motion_enabled){draw_count=0;release_train_textures();}
        mr_train_motion_enabled=!!enabled;
        return;
    }
    if(!allocate_layer(&offscreen)||!allocate_layer(&screen)||(stamp=calloc(PIXELS,sizeof *stamp))==NULL||
       (restored=calloc(PIXELS,1))==NULL){
        release_layers();fprintf(stderr,"Train interpolation: allocation failed\n");return;
    }
    mr_train_motion_reset();mr_train_motion_enabled=!!enabled;
}
int mr_train_motion_update_active(void){return mr_train_motion_enabled&&(movement.active||update.active);}
/* The original movement function indexes a 24-byte record by train number.
 * Bytes 3..8 hold the three ordered tile-coordinate pairs, and byte 12
 * contains the current number of sprite sections in the train. */
static TrainState train_state(uint32_t id){
    TrainState result={.id=id};
    if(id>=TRAINS||!train_slot)return result;
    uint32_t table=m68k_r32(train_slot);
    if(!table||table>=M.memsize||24*(id+1)>M.memsize-table)return result;
    uint32_t p=table+24*id;
    int count=m68k_r8(p+12);
    if(m68k_r8(p)!=2||count<1||count>CARS)return result;
    result.count=count;result.active=1;
    result.dwell=m68k_r8(p+14);
    // CODE 1, 19cca/19f46: freight type, material count, orientation
    // and the original livery table for the locomotive.
    unsigned type=m68k_r8(p+1);
    if(type>=15&&type<20&&M.memsize>(mr_editor_mode?0xfe058:0xfded4)+type){
        result.freight=1;
        result.last_station=m68k_r8(p+17)+64u*m68k_r8(p+18);
        result.returning=m68k_r8(p+16)!=0;
        result.loads=m68k_r8(p+13);
        result.engine=m68k_r8((mr_editor_mode?0xfe058:0xfded4)+type);
    }
    for(int i=0;i<count;i++){
        result.cells[i]=map_cell(m68k_r8(p+3+2*i),m68k_r8(p+4+2*i));
        if(!result.cells[i])result.active=0;
    }
    return result;
}
const uint8_t *mr_track_map(void){
    uint32_t base=M.memsize>=0xfac78?m68k_r32((mr_editor_mode?0xfa1f4:0xfac74)):0;
    return base&&base<=M.memsize-64*112*2?M.mem+base:NULL;
}
// Distances on the staggered grid in half-tiles. The original eight-tile
// search can reach back into the previous stop's factory. Prefer that
// closer stop only for this train, not unrelated stations on other lines.
static int factory_distance(int x,int y,int sx,int sy){
    return abs(2*(x-sx)+(y&1)-(sy&1))+abs(y-sy);
}
int mr_skip_factory(unsigned x,unsigned y,unsigned sx,unsigned sy){
    if(!movement.active||!movement.freight||x>=64||y>=112||sx>=64||sy>=112)return 0;
    const uint8_t *map=mr_track_map();
    if(!map)return 0;
    unsigned cell=y*64+x,raw=mr_track_raw(map,cell);
    if(raw<284||raw>287)return 0;
    unsigned prev=movement.last_station;
    int skip=0;
    if(prev<64*112){
        unsigned station=mr_track_raw(map,prev);
        if((station>=264&&station<=267)||(station>=272&&station<=275))
            skip=factory_distance(x,y,prev%64,prev/64)<factory_distance(x,y,sx,sy);
    }
    if(getenv("MR_LOAD_TRACE"))
        fprintf(stderr,"[pickup] train=%u lot=%u stop=%u previous=%u skip=%d\n",movement.id,cell+1,sy*64+sx+1,prev+1,skip);
    return skip;
}
static void remember_transfer(TrainState current){
    Transfer *lots=arrival[current.id];
    memset(lots,0,sizeof arrival[0]);
    if(!transfer_map||transfer_map!=mr_track_map()||current.loads==movement.loads)return;
    int count=0;
    for(int cell=0;cell<64*112&&count<CARS-1;cell++){
        unsigned old=mr_track_raw(stock_before,cell),next=mr_track_raw(transfer_map,cell);
        if(old==next)continue;
        int from_store=old>=280&&old<=287,to_store=next>=280&&next<=287;
        if(current.loads>movement.loads?!from_store:!to_store)continue;
        lots[count++]=(Transfer){cell+1,from_store?old-4:251};
        if(getenv("MR_LOAD_TRACE"))fprintf(stderr,"[transfer] train=%u lot=%d raw=%u->%u hold=%u\n",
            current.id,cell+1,old,next,lots[count-1].slot);
    }
}
unsigned mr_approach_stock(unsigned cell){
    return cell<=64*112?held_stock[cell]:0;
}
// Market-value column of the balance sheet (CODE 1, 1dbbe). The game's
// aggregate is only refreshed when a report opens. Read the underlying
// records without running its accounting routines from the renderer.
int64_t mr_company_assets(void){
    const uint8_t *map=mr_track_map();
    if(!map)return 0;
    uint32_t stations=m68k_r32(0xfac58),points=m68k_r32(0xfac5c),trains=m68k_r32(0xfac54);
    uint32_t prices=m68k_r32(0xfac60);
    int64_t total=0;
    for(int i=0;i<128&&m68k_r8(stations+34*i);i++)
        total+=m68k_r8(stations+34*i+2)<4?48000:196000;
    for(int i=0;i<256&&m68k_r8(points+i*32);i++)total+=50;
    for(int i=0;i<25;i++)if(m68k_r8(trains+24*i))
        total+=m68k_r32(0xfcd60+4*m68k_r8(trains+24*i+1));
    for(int i=0;i<8;i++){
        int count=m68k_r16(0xf9dd0+8*i),id=m68k_r16(0xf9dce +8*i);
        if(!count)break;
        total+=(int64_t)count*m68k_r16(0xfa9be +2*id);
    }
    // Individual subsidiary appraisals maintained by the business report.
    for(int i=0;i<60&&m68k_r16(0xf9994+8*i);i++)total+=m68k_r32(0xf94ec+12*i);
    for(int y=0;y<112;y++)for(int x=0;x<64;x++){
        int tile=mr_track_raw(map,y*64+x),rail=tile>=64&&tile<96;
        if(!rail&&tile!=2&&(tile<280||tile>283))continue;
        int area=y/2*32+x/2;
        int base=mr_track_raw(map,y/2*64+x/2)<8?5:m68k_r16(0xf9002)>=100?6:4;
        total+=(base+m68k_r8(prices+area))*500+(rail?100:0);
    }
    // Track length uses the wider scroll buffer scan of 126a2.
    for(int y=0;y<111;y++)for(int x=0;x<112;x++){
        unsigned tile=mr_track_raw(map,y*64+x);
        if(tile>=64&&tile<96)total+=1500;
    }
    return total;
}
// Same records and selected index as CODE 1, 0x1119e and 0x117ae.
// The list includes parked trains as well as trains on the map.
MRTrainRegistry mr_train_registry(void){
    unsigned limit=mr_editor_mode?27:25;
    MRTrainRegistry out={.selected=limit};
    if(!train_slot||M.memsize<0xfab48||train_slot>M.memsize-4)return out;
    uint32_t table=m68k_r32(train_slot);
    if(!table||table>=M.memsize||M.memsize-table<limit*24)return out;
    unsigned sel=m68k_r16((mr_editor_mode?0xfa0b8:0xfab46));
    for(unsigned i=0;i<limit;i++){
        uint32_t p=table+i*24;
        unsigned state=m68k_r8(p);
        if(!state)continue;
        out.used|=1u<<i;
        if(i!=sel)continue;
        out.selected=i;
        out.model=m68k_r8(p+1);
        out.cars=m68k_r8(p+12);
        out.load=m68k_r8(p+13)*(out.model<15?10:2);
        out.status=state+(m68k_r8(p+19)>1);
    }
    return out;
}
int mr_satellite_train(unsigned id,int *u,int *v){
    TrainState train=train_state(id);
    if(!train.active)return 0;
    int i=train.cells[0]-1,x=i%64,y=i/64;
    if(mr_map_turn)turn_cell(&x,&y,4-mr_map_turn);
    *u=2*x+(y&1);*v=y;return (unsigned)*u<128&&(unsigned)y<112;
}
static void begin_update(uint32_t id,TrainState current){
    uint32_t serial=update.serial+1;
    if(!serial){memset(stamp,0,PIXELS*sizeof *stamp);serial=1;}
    update=(Update){.serial=serial,.id=id,.bounds={H,W,0,0},.previous=movement,.current=current,.active=1};
}
// CODE 1, 2a298 takes a train index and a world cell. The first
// end confirms the current order, the last reverses it. A mouse move or
// a click beside the train must not consume this choice.
static unsigned confirmed_train=TRAINS;
static void mr_train_direction_click(unsigned id,unsigned x,unsigned y){
    if(id>=(mr_editor_mode?27:25)||x>=64||y>=112)return;
    TrainState s=train_state(id);
    uint16_t cell=map_cell(x,y);
    if(getenv("MR_DIRECTION_TRACE"))
        fprintf(stderr,"[direction] click %u world=%u,%u cell=%u first=%u last=%u\n",
            id,x,y,cell,s.cells[0],s.active?s.cells[s.count-1]:0);
    if(s.active&&id==mr_train_registry().selected&&
       (cell==s.cells[0]||cell==s.cells[s.count-1]))confirmed_train=id;
}
static int sprite_padding(unsigned slot){
    // Leave room above the two coaster crests for the moving cars.
    if(mr_houses_enabled&&(slot==228||slot==230))return 2;
    // Seen from behind, the steep slopes have a 16-row anchor instead of 23.
    if(mr_houses_enabled&&mr_ski_slope(slot,mr_map_turn)>=11)return -7;
    return mr_rail_padding(slot);
}
void mr_train_motion_begin_call(MRTrainDrawCall *call,uint32_t addr,uint32_t caller,uint32_t sp,uint32_t frame){
    if(addr==mr_train_direction_entry){
        mr_train_direction_click(m68k_r32(sp),m68k_r32(sp+4),m68k_r32(sp+8));
        return;
    }
    if(addr==mr_train_movement_entry){
        call->kind=3;movement=train_state(m68k_r32(sp));
        transfer_map=mr_houses_enabled&&mr_train_motion_enabled&&movement.freight&&movement.id<25
                     ?mr_track_map():NULL;
        if(transfer_map)memcpy(stock_before,transfer_map,sizeof stock_before);
        return;
    }
    if(addr==mr_train_display_entry){
        uint32_t id=m68k_r32(sp);
        if(caller==mr_train_movement_entry&&movement.active&&movement.id==id&&m68k_r32(sp+12)==1){
            TrainState current=train_state(id);
            if(current.active&&current.count==movement.count){call->kind=1;begin_update(id,current);}
        }
        return;
    }
    if(addr!=mr_train_blit_entry||caller!=draw_entry||!buffer_slot)return;
    uint32_t bitmap=m68k_r32(sp+4);
    if(bitmap!=m68k_r32(m68k_r32(buffer_slot)))return;
    call->kind=2;call->source=m68k_r32(sp);call->bitmap=bitmap;
    call->world_cell=0;call->original_y=m68k_r32(sp+12);
    call->house=MR_HOUSE_COUNT;call->source_arg=sp;call->original_source=call->source;
    call->x=(int32_t)m68k_r32(sp+8);call->y=(int32_t)m68k_r32(sp+12);
    call->clip=m68k_r32(sp+16);call->sprite=m68k_r32(frame+8);call->cell=0;
    /* Both original tile-drawing routines pass the same two coordinate
     * arguments to their frame. This associates every sprite with its tile. */
    if(g_prev_call==full_tile||g_prev_call==partial_tile){
        uint32_t parent=m68k_r32(frame);
        if(parent&&parent<=M.memsize-16){
            unsigned x=m68k_r32(parent+8),y=m68k_r32(parent+12);
            call->cell=map_cell(x,y);
            if(x<64&&y<128)call->world_cell=1+x+y*64;
        }
    }
    if(mr_houses_enabled||!mr_lot_boundaries){
        call->source=mr_house_source(call->original_source,&call->house,call->world_cell);
        if(call->source!=call->original_source)m68k_w32(sp,call->source);
    }
    if(mr_map_turn&&call->house<MR_BASE_TILES&&call->sprite<432){
        // The six slope families encode the low/high corner in the
        // sprite ID. Two saddle orientations share an image, so rotate
        // the ID before resolving the image and its vertical anchor.
        unsigned raw=call->sprite;
        int slope=raw>=8&&raw<32&&call->house>=5&&call->house<=27;
        unsigned rotated=(raw&~3u)|((raw+4-mr_map_turn)&3);
        unsigned slot=slope?m68k_r16((mr_editor_mode?0xf7fe2:0xf89a8)+2*rotated):mr_oriented_slot(call->house);
        if(slot!=call->house){
            uint32_t heights=m68k_r32(height_slot);
            unsigned id=sprite_for_slot(slot,slope?rotated:0);
            if(id<432&&slot<MR_HOUSE_COUNT&&heights&&heights<=M.memsize-432){
                call->y+=m68k_r8(heights+call->sprite)-m68k_r8(heights+id);
                call->source=call->source-call->house*512+slot*512;
                call->sprite=id;call->house=slot;
                m68k_w32(sp,call->source);m68k_w32(sp+12,call->y);
            }
        }
    }
    int padding=sprite_padding(call->house);
    if(padding){
        call->y-=padding;
        m68k_w32(sp+12,call->y);
    }
}
static Rect guest_rect(uint32_t p){
    return (Rect){(int16_t)m68k_r16(p),(int16_t)m68k_r16(p+2),
                  (int16_t)m68k_r16(p+4),(int16_t)m68k_r16(p+6)};
}
static unsigned source_index(uint32_t source,int x,int y){
    unsigned b=M.mem[source+(size_t)y*16+x/2];
    return (x&1)?b&15:b>>4;
}
static void record_blit(const MRTrainDrawCall *call){
    if(mr_houses_enabled&&call->house>=370&&call->house<386)return;
    uint32_t base=m68k_r32(call->bitmap);
    unsigned row=m68k_r16(call->bitmap+4)&0x1fff;
    Rect bounds=guest_rect(call->bitmap+6),clip=guest_rect(call->clip);
    int x=call->x,y=call->y;uint32_t source=call->source;
    if(!row||!base||source>M.memsize-512||base>=M.memsize)return;
    if(offscreen_base&&offscreen_base!=base){mr_train_motion_reset();mr_houses_reset();}
    offscreen_base=base;
    Rect sprite={y,x,y+32,x+32},part,canvas={0,0,H,W};
    if(!rect_sect(&sprite,&clip,&part)||!rect_sect(&part,&bounds,&part)||!rect_sect(&part,&canvas,&part))return;
    if((uint64_t)base+(uint64_t)(part.bottom-bounds.top-1)*row+(part.right-bounds.left-1)/2>=M.memsize)return;
    unsigned id=call->sprite;uint32_t key=offscreen.key&&is_train(id)?make_key(id,x,y):0;
    /* The original sprite-height table determines where each sprite is
     * anchored above its ground tile. Flat terrain and rails belong to
     * the ground plane even when a neighbouring tile is painted later. */
    unsigned height=0;
    uint32_t heights=m68k_r32(height_slot);
    if(id<432&&heights&&heights<=M.memsize-432){
        height=m68k_r8(heights+id)+sprite_padding(call->house);sprite_heights[id]=height;
    }
    static uint8_t traced[432];
    static int trace=-1;
    if(trace<0)trace=getenv("MR_TRAIN_DEPTH_TRACE")!=NULL;
    if(trace&&id<432&&!traced[id]){
        if(id>=320&&id<392&&!traced[431]){
            traced[431]=1;
            fprintf(stderr,"[rail-heights]");
            for(int j=320;j<392;j++)fprintf(stderr," %d",m68k_r8(heights+j)+(mr_houses_enabled?mr_rail_padding(m68k_r16((mr_editor_mode?0xf7fe2:0xf89a8)+2*j)):0));
            fprintf(stderr,"\n");
        }
        traced[id]=1;
        fprintf(stderr,"[sprite-height] id=%u h=%u\n",id,height);
    }

    static int lot_trace=-1;
    if(lot_trace<0)lot_trace=getenv("MR_LOT_TRACE")!=NULL;
    if(lot_trace&&((call->house>=172&&call->house<184)||(call->house>=251&&call->house<=283)||
                  call->house==1||call->house==3))
        fprintf(stderr,"[lot] cell=%u tile=%u at=%d,%d height=%d\n",call->cell,call->house,x,y,height);
    if(key)art_slots[id]=call->house;
    if(key&&(sprite_sources[id]!=source||memcmp(sprite_raster[id],M.mem+source,512))){
        memcpy(sprite_raster[id],M.mem+source,512);
        for(unsigned color=0;color<16;color++)sprite_colors[id][color]=color;
        unsigned count=0;
        int left=32,right=0,top=32,bottom=0;
        for(int sy=0;sy<32;sy++)for(int sx=0;sx<32;sx++)if(source_index(source,sx,sy)!=7){
            count++;if(sx<left)left=sx;if(sx>=right)right=sx+1;
            if(sy<top)top=sy;if(sy>=bottom)bottom=sy+1;
        }
        body_x[id]=(left+right)*.5;body_y[id]=(top+bottom)*.5-height;
        if(call->house>=298&&call->house<370){
            const int *c=mr_rail_chord(call->house);
            body_x[id]=16+c[0];body_y[id]=c[1]-7.5;
        }
        opaque_count[id]=count;sprite_sources[id]=source;
    }
    if(key&&update.active)for(int slot=0;slot<update.current.count;slot++)
        if(call->cell==update.current.cells[slot])update.placements[slot]=key;
    for(int py=part.top;py<part.bottom;py++)for(int px=part.left;px<part.right;px++){
        unsigned index=source_index(source,px-x,py-y);
        size_t k=(size_t)py*W+px;
        if(index==7&&call->house>=MR_HOUSE_COUNT)continue;
        if(mr_houses_enabled){
            unsigned code=call->house<MR_HOUSE_COUNT?1+call->house*1024+(py-y)*32+px-x:0;
            // Transparent roof pixels retain the cell of their own facade.
            // The opaque background beneath them still has its original depth.
            if(offscreen.edge_depth&&!mr_vehicle_tile(call->house)){
                if(index!=7)offscreen.edge_depth[k]=0;
                else if(mr_house_edge[code])offscreen.edge_depth[k]=2*call->cell;
            }
            // Keep the two layers behind a train for subpixel edges and
            // when the interpolation pass moves it away from this cell.
            if(index!=7&&!mr_vehicle_tile(call->house)){
                mr_house_buffer[k]=code;
                if(mr_lot_cell)mr_lot_cell[k]=call->world_cell;
            }
            else if((index!=7||mr_house_edge[code])&&(mr_house_buffer[k]&MR_ART_MASK)!=code)
                mr_house_buffer[k]=((mr_house_buffer[k]&((UINT64_C(1)<<40)-1))<<MR_ART_BITS)|code;
        }
        if(index==7)continue;
        if(!offscreen.key)continue;
        int local_x=px-bounds.left,local_y=py-bounds.top;
        unsigned b=M.mem[base+(size_t)local_y*row+local_x/2];
        unsigned value=(local_x&1)?b&15:b>>4;
        if(key){
            offscreen.foreground[k]=value;
            sprite_colors[id][index]=value;
            if(call->cell&&offscreen.background_depth[k]>2*call->cell)
                offscreen.background_depth[k]=2*call->cell;
        }else{
            unsigned same_tile_foreground=offscreen.key[k]&&offscreen.cell[k]==call->cell;
            offscreen.background[k]=value;
            if(offscreen.background_sprite)offscreen.background_sprite[k]=id<432?(uint16_t)(id+1):0;
            /* Low scenery can also have an opaque foreground silhouette.
             * The ground test later removes the lawn under the same sprite. */
            int ground_track=mr_houses_enabled&&((call->house>=60&&call->house<92)||mr_station_tile(call->house));
            int scenery=call->house>=124&&call->house<MR_HOUSE_COUNT&&
                        !(call->house>=172&&call->house<188)&&call->house!=251&&
                        !(call->house>=276&&call->house<=283);
            offscreen.background_depth[k]=call->cell?((!ground_track&&(height>16||scenery))?(uint16_t)(2*call->cell+same_tile_foreground):1):0;
        }
        offscreen.key[k]=key;offscreen.cell[k]=key?call->cell:0;
    }
}
static unsigned visible_car_pixels(uint32_t key,uint16_t cell){
    int x=sprite_x(key),y=sprite_y(key);
    int left=x<0?0:x,top=y<0?0:y,right=x+32>W?W:x+32,bottom=y+32>H?H:y+32;
    unsigned count=0;
    for(int py=top;py<bottom;py++)for(int px=left;px<right;px++){
        size_t i=(size_t)py*W+px;
        if(screen.key[i]==key&&screen.cell[i]==cell)count++;
    }
    return count;
}
static void remember_cell_key(uint16_t cell,uint32_t key){
    if(!cell||cell>=MAP_CELLS||!key)return;
    uint32_t *keys=screen_cell_keys[cell];
    if(keys[0]==key)return;
    int index=0;
    while(index<CELL_KEYS-1&&keys[index]!=key)index++;
    for(;index>0;index--)keys[index]=keys[index-1];
    keys[0]=key;
}
static Car remembered_car(uint16_t cell){
    Car best={0};
    if(!cell||cell>=MAP_CELLS)return best;
    for(int i=0;i<CELL_KEYS;i++){
        uint32_t key=screen_cell_keys[cell][i];
        if(!key)continue;
        /* A registry entry is only a candidate until it has been checked
         * against the actual pixels of the currently displayed map. */
        unsigned pixels=visible_car_pixels(key,cell);
        if(pixels>best.pixels)best=(Car){key,cell,pixels};
    }
    return best;
}
static void add_car(Car *cars,int *count,uint32_t key,uint16_t cell){
    if(!key||!cell)return;
    for(int i=0;i<*count;i++)if(cars[i].key==key&&cars[i].cell==cell)return;
    if(*count>=MAX_EVENT_CARS){update.overflow=1;return;}
    cars[(*count)++]=(Car){key,cell,visible_car_pixels(key,cell)};
}
// The original renderer scrolls its indexed bitmap in place and may
// repaint only the exposed strips. Follow exactly that clipped copy in
// the parallel tile, depth and vehicle buffers, including overlap.
void mr_map_scroll(uint32_t base,Rect dest,int dx,int dy){
    Rect canvas={0,0,H,W},part;
    if(!mr_houses_enabled||(!dx&&!dy)||!rect_sect(&dest,&canvas,&part))return;
    if(part.left<dx)part.left=dx;
    if(part.top<dy)part.top=dy;
    if(part.right>W+dx)part.right=W+dx;
    if(part.bottom>H+dy)part.bottom=H+dy;
    if(part.left>=part.right||part.top>=part.bottom)return;
    if(offscreen_base&&offscreen_base!=base)return;
    offscreen_base=base;
    mr_houses_scroll(dx,dy);
    int count=part.right-part.left;
    for(int j=0;j<part.bottom-part.top;j++){
        int y=dy>0?part.bottom-1-j:part.top+j;
        int target=y*W+part.left,src=target-dy*W-dx;
#define MOVE_ROW(a) do { if(a)memmove((a)+target,(a)+src,count*sizeof *(a)); } while(0)
        MOVE_ROW(mr_house_buffer);MOVE_ROW(mr_lot_cell);
        MOVE_ROW(offscreen.cell);MOVE_ROW(offscreen.background_depth);MOVE_ROW(offscreen.background_sprite);
        MOVE_ROW(offscreen.edge_depth);
        MOVE_ROW(offscreen.background);MOVE_ROW(offscreen.foreground);MOVE_ROW(offscreen.key);
#undef MOVE_ROW
        if(offscreen.key)for(int i=target;i<target+count;i++)
            if(offscreen.key[i])offscreen.key[i]=translate_key(offscreen.key[i],dx,dy);
    }
}
typedef struct {
    Rect area;
    const uint8_t *map_pixels,*map_valid;
    int direct,ox,oy,parallel;
} LayerCopy;

static void copy_layer_rows(void *context,size_t index){
    const LayerCopy *job=context;
    Rect part=job->area;
    int direct=job->direct,ox=job->ox,oy=job->oy,parallel=job->parallel;
    const uint8_t *map_pixels=job->map_pixels,*map_valid=job->map_valid;
    if(parallel){
        part.top+=(int)index*128;
        part.bottom=SDL_min(part.top+128,part.bottom);
    }
    for(int y=part.top;y<part.bottom;y++)for(int x=part.left;x<part.right;x++){
        size_t i=(size_t)y*W+x;
        if(!map_valid[i])continue;
        if(update.active&&stamp[i]!=update.serial){
            stamp[i]=update.serial;add_car(update.before,&update.before_count,screen.key[i],screen.cell[i]);
        }
        unsigned value=map_pixels[i]&15;uint32_t key=0;uint16_t cell=0,depth=0,background_sprite=0;uint8_t bg=value;
        int sx=x-ox,sy=y-oy;
        screen.edge_depth[i]=0;
        if(direct&&sx>=0&&sy>=0&&sx<W&&sy<H){
            size_t j=(size_t)sy*W+sx;
            screen.edge_depth[i]=offscreen.edge_depth[j];
            if(offscreen.key[j]&&offscreen.foreground[j]==value&&offscreen.background[j]<16){
                key=translate_key(offscreen.key[j],ox,oy);cell=offscreen.cell[j];bg=offscreen.background[j];
                depth=offscreen.background_depth[j];if(offscreen.background_sprite)background_sprite=offscreen.background_sprite[j];
            }else if(!offscreen.key[j]&&offscreen.background[j]==value){
                depth=offscreen.background_depth[j];if(offscreen.background_sprite)background_sprite=offscreen.background_sprite[j];
            }
        }
        if(direct&&mr_houses_enabled&&depth>1&&mr_ground_at(i))depth=1;
        screen.key[i]=key;screen.cell[i]=cell;screen.background[i]=bg;screen.foreground[i]=value;screen.background_depth[i]=depth;if(screen.background_sprite)screen.background_sprite[i]=background_sprite;
        if(key&&!parallel)remember_cell_key(cell,key);
    }
}
void mr_train_motion_copy(uint32_t base,Rect source,Rect dest,Rect clip,
                          const uint8_t *map_pixels,const uint8_t *map_valid,int direct){
    Rect canvas={0,0,H,W},part;
    if(!rect_sect(&dest,&clip,&part)||!rect_sect(&part,&canvas,&part))return;
    direct=direct&&base==offscreen_base;
    int ox=dest.left-source.left,oy=dest.top-source.top;
    if(mr_houses_enabled)mr_houses_copy(part,ox,oy,direct);
    if(!screen.key)return;
    if(update.active){
        if(part.left<update.bounds.left)update.bounds.left=part.left;
        if(part.top<update.bounds.top)update.bounds.top=part.top;
        if(part.right>update.bounds.right)update.bounds.right=part.right;
        if(part.bottom>update.bounds.bottom)update.bounds.bottom=part.bottom;
        if(direct)for(int slot=0;slot<update.current.count;slot++){
            uint32_t key=update.placements[slot];
            if(!key)continue;
            int x=sprite_x(key)+ox,y=sprite_y(key)+oy;
            Rect sprite={y,x,y+32,x+32},intersection;
            if(rect_sect(&sprite,&part,&intersection))
                update.screen_placements[slot]=translate_key(key,ox,oy);
        }
    }
    LayerCopy job={part,map_pixels,map_valid,direct,ox,oy,0};
#ifdef __APPLE__
    int height=part.bottom-part.top;
    if(!update.active&&direct&&height>=256&&height*(part.right-part.left)>=262144){
        // The large scroll blit has independent destination rows. Keep
        // the shared car registry in the original order on the main thread.
        job.parallel=1;
        dispatch_apply_f((height+127)/128,DISPATCH_APPLY_AUTO,&job,copy_layer_rows);
        for(int y=part.top;y<part.bottom;y++)for(int x=part.left;x<part.right;x++){
            size_t i=(size_t)y*W+x;
            if(screen.key[i]&&map_valid[i])remember_cell_key(screen.cell[i],screen.key[i]);
        }
        return;
    }
#endif
    copy_layer_rows(&job,0);
}
static int full_car(const Car *car){
    unsigned n=opaque_count[sprite_id(car->key)];
    return n&&car->pixels*100>=n*88&&car->pixels<=n;
}
static int car_at_cell(Car *cars,int count,uint16_t cell){
    int found=-1;
    for(int i=0;i<count;i++)if(cars[i].cell==cell){if(found>=0)return -2;found=i;}
    return found;
}
static double path_progress(const Animation *a,double sample){
    if(a->point_count<2)return 0;
    double end=a->path[a->point_count-1].step;
    // Preserve fractional milliseconds at high refresh rates. Only the
    // whole-millisecond part wraps with the guest's 32-bit scene clock.
    double whole=floor(sample);
    double elapsed=(int32_t)((uint32_t)(uint64_t)whole-a->start)+(sample-whole);
    if(!a->duration||elapsed>=a->duration)return end;
    double u=elapsed/a->duration;
    // A presentation can trail a new simulation step. Continue along
    // the retained segment up to its original start instead of snapping.
    if(a->braking||!a->entry_rate){
        if(u<0)return fmax(a->path[0].step,end*u);
        return end*(a->braking?u*(2.-u):u);
    }
    if(u<0)return fmax(a->path[0].step,a->entry_rate*elapsed);
    // Match the preceding segment's speed at the join and the new
    // estimate at the far end. The correction vanishes at both anchors.
    double change=a->entry_rate*a->duration-end;
    return end*u+change*u*(1-u)*(1-u);
}
static MotionPoint path_position(const Animation *a,double progress){
    if(a->point_count<2)return (MotionPoint){0};
    for(unsigned i=1;i<a->point_count;i++){
        MotionPoint p=a->path[i-1],q=a->path[i];
        if(q.step<=p.step)continue;
        if(progress<=q.step){
            double t=fmax(0.,(progress-p.step)/(q.step-p.step));
            return (MotionPoint){p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t,
                                 p.depth+(q.depth-p.depth)*t,progress,t<.5?p.pose:q.pose};
        }
    }
    return a->path[a->point_count-1];
}
/* Preserve any remaining rail segments at an early simulation update.
 * Every car uses the same step progress, so a curve does not become a
 * straight chord and cars do not acquire independent movement phases. */
static void extend_path(Animation *next,const Animation *prior,uint16_t old_cell,
                        int dx,int dy,double depth_change,uint32_t now,uint32_t old_key){
    double remaining=0;
    MotionPoint current={0};
    if(prior->cell==old_cell&&prior->point_count>=2){
        double end=prior->path[prior->point_count-1].step;
        double progress=path_progress(prior,now);
        /* At maximum speed the original simulation can execute multiple
         * steps between presentations. Limit visual lag to two steps. */
        if(end-progress>2.0)progress=end-2.0;
        remaining=end-progress;
        // Retain the complete segment, including its negative start
        // time, so that a carried bend resumes at the same two contacts.
        // A simulation step can arrive after the previous segment ended,
        // but before a presentation retired it. Its endpoint is now time
        // zero. Reusing the old time here creates a zero-length segment.
        current=path_position(prior,progress);
        current.step=0;
        if(remaining<=1e-8){
            remaining=0;
            current=prior->path[prior->point_count-1];
            current.step=0;
        }else if(mr_houses_enabled){
            for(unsigned j=1;j<prior->point_count;j++)if(prior->path[j].step>progress+1e-8){
                current=prior->path[j-1];current.step-=progress;break;
            }
        }
        next->path[next->point_count++]=(MotionPoint){current.x-dx,current.y-dy,current.depth+depth_change,current.step,current.pose};
        for(unsigned i=1;i<prior->point_count;i++){
            MotionPoint p=prior->path[i];
            if(p.step<=progress+1e-8)continue;
            if(next->point_count>=MAX_PATH_POINTS-1)break;
            next->path[next->point_count++]=(MotionPoint){p.x-dx,p.y-dy,p.depth+depth_change,p.step-progress,p.pose};
        }
    }else{
        next->path[next->point_count++]=(MotionPoint){-dx,-dy,depth_change,0,old_key?1+sprite_id(old_key):0};
    }
    next->path[next->point_count++]=(MotionPoint){0,0,0,remaining+1.0,next->key?1+sprite_id(next->key):0};
}
/* Use actual move intervals once available. The idle budget also provides
 * a useful starting estimate when a train starts or the user changes speed. */
static uint32_t movement_duration(uint32_t id,uint32_t now){
    uint32_t dt=last_step[id]?now-last_step[id]:0;
    uint32_t duration=step_duration[id];
    if(!duration){
        unsigned idle=plat_simulation_idle_us();
        duration=20+60*idle/1000;
        // The first step also includes the time spent updating the map.
        if(mr_houses_enabled)duration+=SDL_min(50,100000/idle);
    }
    last_step[id]=now;
    if(dt&&dt<=3000){
        uint32_t previous=observed_step[id];
        /* A long pause at a station must not become the next drive speed.
         * Accept longer intervals after two comparable movement steps. */
        int repeated=previous&&dt*4>=previous*3&&dt*3<=previous*4;
        if(dt<=duration*3/2||(mr_houses_enabled&&!step_duration[id]&&dt<=duration*3)||repeated){
            if(mr_houses_enabled&&step_duration[id]){
                // A sustained change in cadence needs a new baseline. In
                // particular, following a train can add map scroll events
                // to every simulation step. A single stall is still filtered.
                if(repeated&&(dt*2>duration*3||dt*3<duration*2))
                    duration=(previous+dt)/2;
                else{
                    uint32_t sample=SDL_clamp(dt,duration*3/4,duration*5/4);
                    duration=(7*duration+sample+4)/8;
                }
            }else duration=dt;
            step_duration[id]=duration;
        }
        observed_step[id]=dt;
    }
    if(duration<16)duration=16;
    return duration;
}

static void finish_update(void){
    if(!update.active)return;
    update.active=0;
    uint32_t id=update.id,now=(uint32_t)mr_scene_ticks();
    resume_after_turn(now);
    if(!memcmp(update.previous.cells,update.current.cells,sizeof update.current.cells))return;
    Animation prior[CARS];memcpy(prior,animations[id],sizeof prior);memset(animations[id],0,sizeof prior);
    uint32_t duration=movement_duration(id,now);
    if(!update.overflow&&update.bounds.right>update.bounds.left&&update.bounds.bottom>update.bounds.top&&
       update.bounds.right-update.bounds.left<=512&&update.bounds.bottom-update.bounds.top<=512){
        for(int y=update.bounds.top;y<update.bounds.bottom;y++)for(int x=update.bounds.left;x<update.bounds.right;x++){
            size_t i=(size_t)y*W+x;
            if(stamp[i]==update.serial)add_car(update.after,&update.after_count,screen.key[i],screen.cell[i]);
        }
    }
    Animation next[CARS]={0};int matches=0,turns=0,partial=0,hidden=0;
    double largest_carry=0;
    for(int slot=0;slot<update.current.count;slot++){
        uint16_t old_cell=update.previous.cells[slot],new_cell=update.current.cells[slot];
        int ox=(old_cell-1)%64,oy=(old_cell-1)/64,nx=(new_cell-1)%64,ny=(new_cell-1)/64;
        int expected_x=32*(nx-ox)+16*((ny&1)-(oy&1)),expected_y=8*(ny-oy);
        if(abs(expected_x)>32||abs(expected_y)>16)return;
        int ai=car_at_cell(update.before,update.before_count,old_cell),bi=car_at_cell(update.after,update.after_count,new_cell);
        Car *a=ai>=0?&update.before[ai]:NULL,*b=bi>=0?&update.after[bi]:NULL;
        Car cached={0};
        if(!b){
            cached=remembered_car(new_cell);
            if(cached.key){
                b=&cached;
                if(getenv("MR_TRAIN_PART_TRACE"))fprintf(stderr,"[train-retained-car] %u train=%u slot=%d cell=%u sprite=%u pixels=%u\n",
                                                       now,id,slot,new_cell,sprite_id(cached.key),cached.pixels);
            }
        }
        uint32_t old_key=a?a->key:(prior[slot].cell==old_cell?prior[slot].key:0);
        uint32_t new_key=b?b->key:update.screen_placements[slot];
        int dx=expected_x,dy=expected_y;
        // The HD rail centres are fixed to cells. A clipped bitmap or a
        // change of sprite height must never displace a contact sideways.
        if(!mr_houses_enabled&&old_key&&new_key){
            int actual_x=sprite_x(new_key)-sprite_x(old_key);
            /* The original sprite origin moves when a taller or shorter
             * bitmap represents a turn. Interpolate the rail-contact anchor. */
            int actual_y=sprite_y(new_key)+sprite_heights[sprite_id(new_key)]
                        -sprite_y(old_key)-sprite_heights[sprite_id(old_key)];
            if(abs(actual_x-expected_x)<=8&&abs(actual_y-expected_y)<=16){dx=actual_x;dy=actual_y;}
        }
        /* The record contains all ordered cars, including the cars hidden by
         * scenery or another wagon. Keep their movement phase even when the
         * renderer has no visible sprite for that particular cell. */
        next[slot]=(Animation){.key=new_key,.cell=new_cell,.start=now,.duration=duration,
                               .pixels=b?b->pixels:0};
        extend_path(&next[slot],&prior[slot],old_cell,dx,dy,2.0*((int)old_cell-new_cell),now,old_key);
        MotionPoint initial=next[slot].path[0];
        double carry=fabs(initial.x+dx)+fabs(initial.y+dy);
        if(carry>largest_carry)largest_carry=carry;
        if(b){
            matches++;
            if(!a||!full_car(a)||!full_car(b))partial++;
            if(a&&sprite_id(a->key)!=sprite_id(b->key))turns++;
        }else hidden++;
    }
    if(mr_houses_enabled&&next[0].point_count>=2){
        // A bend shifts the rail centre inside its tile. Use the actual
        // distance between the two anchors when both poses are known.
        Animation *anchor=&next[update.current.count>1?1:0];
        unsigned last=anchor->point_count-1;
        MotionPoint a=anchor->path[last-1],b=anchor->path[last];
        double dx=b.x-a.x,dy=b.y-a.y;
        if(a.pose&&b.pose){
            unsigned u=art_slots[a.pose-1],v=art_slots[b.pose-1];
            if(u>=298&&u<370&&v>=298&&v<370){
                const int *ca=mr_rail_chord(u),*cb=mr_rail_chord(v);
                dx+=cb[0]-ca[0];
                dy+=cb[1]-ca[1];
            }
        }
        double length=hypot(dx,2*dy)/(2*MR_HALF_PITCH);
        if(length<=0)length=1.;
        double carry=a.step;
        double travel=carry+length;
        // A late update can leave some of the previous segment in flight.
        // Adjust the speed of the whole consist, including cars in bends.
        int index=update.current.count>1?1:0;
        const Animation *previous=&prior[index];
        double rate=(1.+.14*(carry-.16))/duration;
        double entry=0;
        if(previous->cell==update.previous.cells[index]&&previous->point_count>=2&&
           previous->duration&&!previous->braking){
            entry=previous->path[previous->point_count-1].step/previous->duration;
            rate=entry+.25*(rate-entry);
            entry=fmax(.65*rate,fmin(1.35*rate,entry));
        }
        duration=(uint32_t)lround(travel/rate);
        for(int slot=0;slot<update.current.count;slot++){
            Animation *car=&next[slot];
            car->path[car->point_count-1].step=travel;
            car->duration=duration;
            car->entry_rate=entry;
        }
    }
    memcpy(animations[id],next,sizeof next);
    if(getenv("MR_TRAIN_PART_TRACE"))for(int slot=0;slot<update.current.count;slot++){
        Animation *a=&next[slot];
        fprintf(stderr,"[train-step-part] %u train=%u slot=%d cell=%u sprite=%d target=%d,%d original=%u expected=%u\n",
                now,id,slot,a->cell,a->key?(int)sprite_id(a->key):-1,a->key?sprite_x(a->key):0,a->key?sprite_y(a->key):0,
                a->pixels,a->key?opaque_count[sprite_id(a->key)]:0);
    }
    if(matches&&getenv("MR_TRAIN_MOTION_TRACE")&&event_trace_count++<500)
        fprintf(stderr,"[train-motion] train=%u cars=%d/%d curves=%d partial=%d hidden=%d duration=%u ms carry=%.2f before=%d after=%d\n",id,matches,update.current.count,turns,partial,hidden,duration,largest_carry,update.before_count,update.after_count);
}
static int reached_buffer(const uint8_t *map,TrainState old,TrainState next){
    if(!map)return 0;
    for(int i=0;i<next.count;i++){
        int cell=next.cells[i]-1,previous=old.cells[i]-1,occupied=0;
        for(int j=0;j<old.count;j++)if(old.cells[j]==cell+1)occupied=1;
        if(occupied||cell<0||previous<0)continue;
        int x=cell%64,y=cell/64;
        if(mr_map_turn)turn_cell(&x,&y,4-mr_map_turn);
        if((unsigned)x>=64||(unsigned)y>=112)continue;
        unsigned ends=mr_buffer_ends(map,y*64+x,mr_map_turn);
        for(int d=0;d<8;d++)if((ends&(1u<<d))&&mr_next_cell(cell,d^4)==previous)return 1;
    }
    return 0;
}
void mr_train_motion_end_call(const MRTrainDrawCall *call){
    if(call->kind==2){
        if(call->source!=call->original_source)m68k_w32(call->source_arg,call->original_source);
        if(call->original_y!=(uint32_t)call->y)m68k_w32(call->source_arg+12,call->original_y);
        if(mr_houses_enabled||mr_train_motion_enabled)record_blit(call);
    }
    else if(call->kind==1)finish_update();
    else if(call->kind==3){
        if(mr_houses_enabled&&mr_train_motion_enabled&&movement.active){
            TrainState current=train_state(movement.id);
            // The guest writes the dwell countdown after the final blit.
            // Byte 19 alone would also brake through trains and departures.
            if(current.active&&current.count==movement.count&&
               ((movement.freight&&current.loads!=movement.loads)||
                (memcmp(current.cells,movement.cells,sizeof current.cells)&&
                 (current.dwell||reached_buffer(mr_track_map(),movement,current))))){
                Animation *cars=animations[current.id];
                // The original books the transfer at the start of the final
                // interpolated step. Keep both sides of it visible until rest.
                if(current.id<25)remember_transfer(current);
                int exchange=movement.freight&&current.loads!=movement.loads;
                for(int i=0;i<current.count;i++)if(cars[i].cell==current.cells[i]){
                    Animation *a=cars+i;
                    if(!a->braking){
                        a->arrival_load=movement.loads;
                        a->braking=1;
                        a->duration*=2;
                    }
                    if(exchange){
                        // Reserve part of the final interval for standing still.
                        // A double-length brake can otherwise outlast the dwell
                        // at high speed, carrying the train straight into reverse.
                        uint32_t step=a->duration/2;
                        a->duration=step+(step>100?step/3:0);
                        a->rest_ms=step>300?150:step/2;
                    }
                }
                if(getenv("MR_TRAIN_STOP_TRACE"))fprintf(stderr,"[brake] train=%u cell=%u dwell=%d duration=%u ms\n",
                    current.id,current.cells[0],current.dwell,cars->duration);
            }
        }
        movement=(TrainState){0};update.active=0;
    }
}
int mr_train_pixel_restored(unsigned pos,int interpolating){
    return interpolating&&draw_count&&restored[pos];
}
int mr_train_covers_pixel(unsigned pos,int interpolating){
    return screen.key&&screen.key[pos]&&(!interpolating||!draw_count||!restored[pos]);
}
// Follow the centreline with the two couplers independently. In the
// staggered grid each step runs from the entry to the exit of a tile.
// A car between two tiles has one end on each path. Consecutive cars
// consequently share a joint even through a transition to a straight.
typedef struct { double x,y; } Contact;
static Contact rail_contact(unsigned tile,MotionPoint p,int sign,double t){
    const int *c=mr_rail_chord(tile);
    double ax=c[0]-sign*c[2],ay=c[1]-sign*c[3];
    double bx=c[0]+sign*c[2],by=c[1]+sign*c[3];
    double s=1-t,l=s,r=t;
    if(c[0]||c[1]){
        l=s*s*(s+1.04*t);r=t*t*(t+1.04*s);
    }
    return (Contact){p.x+16+l*ax+r*bx,p.y-7.5+l*ay+r*by};
}
static int curve_pose(Draw *d,MotionPoint a,MotionPoint b,unsigned u,unsigned v,
                      double t,int height,double *dx,double *dy){
    if(u<298||u>=370||v<298||v>=370||(u-298)%12==(v-298)%12)return 0;
    const int *ca=mr_rail_chord(u),*cb=mr_rail_chord(v);
    double mx=b.x-a.x,my=b.y-a.y;
    int sa=ca[2]*mx+4*ca[3]*my<0?-1:1;
    int sb=cb[2]*mx+4*cb[3]*my<0?-1:1;
    Contact join_a=rail_contact(u,a,sa,1),join_b=rail_contact(v,b,sb,0);
    if(hypot(join_a.x-join_b.x,2*(join_a.y-join_b.y))>.05)return 0;
    // The contact at the curved end travels a different distance from
    // the straight end. Match the midpoint speed to the whole chord.
    double start=hypot(ca[2],2*ca[3]),end=hypot(cb[2],2*cb[3]);
    t+=.96*(end-start)/(end+start)*t*(1-t);
    Contact back=rail_contact(u,a,sa,t),front=rail_contact(v,b,sb,t);
    double fx=(front.x-back.x)*.5,fy=front.y-back.y;
    double length=hypot(fx,fy);
    if(length<4||length>17)return 0;
    d->track_half=length;
    MRRailPose g=mr_car_pose(fx,fy*.5);
    *dx=(front.x+back.x)*.5-g.x;
    *dy=(front.y+back.y)*.5+height-g.y;
    d->curve=g;
    return 1;
}
// The original train record is ordered in the direction of travel, even
// when the last slot is the engine. Keep all contact points and simulation
// data intact. Reverse only the rolling stock shown on those contacts.
static unsigned forward_car(TrainState state,int part,unsigned tile){
    if(!mr_houses_enabled||(!state.returning&&!state.freight)||state.count<2||part<0||part>=state.count||
       state.engine>3||tile<298||tile>=370)return tile;
    unsigned family=part==0?state.engine:(state.loads>=state.count-part?5:4);
    return 298+family*12+(tile-298)%12;
}
static int collect_draw(Draw *draw,TrainState state,int part,
                        const Animation *animation,const uint32_t *frame,
                        const uint32_t palette[16],Rect area,double sample){
    int x=sprite_x(animation->key),y=sprite_y(animation->key);
    double progress=path_progress(animation,sample);
    MotionPoint position=path_position(animation,progress);
    double dx=position.x,dy=position.y;
    if(!mr_houses_enabled&&fabs(dx)<1e-8&&fabs(dy)<1e-8)return 0;
    unsigned target=sprite_id(animation->key);
    draw->curve=(MRRailPose){0};draw->track_half=0;
    draw->art_slot=art_slots[target];
    // Do not show the exit pose while this car is still entering a bend.
    // Different views have different origins. Blend their body centres
    // relative to the rail anchor, then compensate the selected origin.
    if(mr_houses_enabled&&mr_vehicle_tile(draw->art_slot)){
        for(unsigned j=1;j<animation->point_count;j++){
            MotionPoint a=animation->path[j-1],b=animation->path[j];
            if(progress>b.step)continue;
            if(!a.pose||!b.pose||b.step<=a.step)break;
            unsigned u=a.pose-1,v=b.pose-1;
            if(!mr_vehicle_tile(art_slots[u])||!mr_vehicle_tile(art_slots[v]))break;
            double t=(progress-a.step)/(b.step-a.step);
            unsigned shown=t<.5?u:v;
            draw->art_slot=art_slots[shown];
            if(curve_pose(draw,a,b,forward_car(state,part,art_slots[u]),
                          forward_car(state,part,art_slots[v]),t,sprite_heights[target],&dx,&dy))break;
            double s=t;
            if(art_slots[u]>=298&&art_slots[v]>=298){
                if(!(art_slots[u]%2)&&art_slots[v]%2)s=t*t;
                if(art_slots[u]%2&&!(art_slots[v]%2))s=t*(2-t);
            }
            dx+=body_x[u]+(body_x[v]-body_x[u])*s-body_x[shown];
            dy+=body_y[u]+(body_y[v]-body_y[u])*s-body_y[shown]+
                (int)sprite_heights[target]-(int)sprite_heights[shown];
            break;
        }
    }
    unsigned original=draw->art_slot;
    draw->art_slot=forward_car(state,part,original);
    if(mr_houses_enabled&&!draw->curve.z&&draw->art_slot>=298&&draw->art_slot<370){
        const int *c=mr_rail_chord(original);
        draw->track_half=hypot(c[2],2*c[3]);
        dx+=c[0];dy+=mr_rail_height(original)-7.5+c[1]-16;
    }
    // Validate before clearing the original. If the motion record is
    // unusable the stationary drawing must survive this entire frame.
    if(!isfinite(dx)||!isfinite(dy)||!isfinite(position.depth)||
       fabs(dx)>32*MAX_PATH_POINTS||fabs(dy)>32*MAX_PATH_POINTS){
        if(getenv("MR_TRAIN_PART_TRACE"))fprintf(stderr,"[rail-invalid] cell=%u offset=%g,%g\n",animation->cell,dx,dy);
        return 0;
    }
    Rect source={y,x,y+32,x+32},visible;
    Rect shifted={(int)floor(y+dy),(int)floor(x+dx),
                  (int)ceil(y+dy+32),(int)ceil(x+dx+32)},intersection;
    int has_source=rect_sect(&source,&area,&visible);
    if(!has_source&&!rect_sect(&shifted,&area,&intersection))return 0;
    unsigned count=0;memset(draw->pixels,0,sizeof draw->pixels);
    if(has_source)for(int gy=visible.top;gy<visible.bottom;gy++)for(int gx=visible.left;gx<visible.right;gx++){
        int px=gx-x,py=gy-y;
        size_t i=(size_t)gy*W+gx;
        if(screen.key[i]!=animation->key||screen.cell[i]!=animation->cell)continue;
        if(screen.background[i]>=16||frame[(size_t)gy*QD_W+gx]!=palette[screen.foreground[i]&15])continue;
        draw->pixels[py*32+px]=frame[(size_t)gy*QD_W+gx];count++;
    }
    if(!count&&has_source&&!rect_sect(&shifted,&area,&intersection))return 0;
    draw->motion=*animation;draw->x=x;draw->y=y;draw->offset_x=dx;draw->offset_y=dy;draw->source_pixels=count;
    draw->depth=2.0*animation->cell+0.5+position.depth;
    return 1;
}
static int compare_draw_depth(const void *p,const void *q){
    const Draw *a=p,*b=q;
    if(a->depth<b->depth)return -1;
    if(a->depth>b->depth)return 1;
    double ax=a->x+a->offset_x,bx=b->x+b->offset_x;
    return ax<bx?-1:ax>bx;
}
/* Optional bounded diagnostic snapshots of the same original and interpolated
 * map region, useful when checking a train travelling behind scenery. */
static void capture_region(const char *prefix,unsigned sample,const char *phase,
                           const uint32_t *frame,Rect region){
    char path[1024];
    if(snprintf(path,sizeof path,"%s-%u-%s.ppm",prefix,sample,phase)>=(int)sizeof path)return;
    FILE *f=fopen(path,"wb");
    if(!f)return;
    fprintf(f,"P6\n%d %d\n255\n",region.right-region.left,region.bottom-region.top);
    for(int y=region.top;y<region.bottom;y++)for(int x=region.left;x<region.right;x++){
        uint32_t color=frame[(size_t)y*QD_W+x];
        uint8_t rgb[3]={color>>16,color>>8,color};
        fwrite(rgb,1,3,f);
    }
    fclose(f);
}
/* Static depth and stationary vehicles are tested at the destination
 * coordinate, independently of the position of the moving sprite. */
static int destination_visible(const Draw *d,int gx,int gy){
    if(gx<0||gx>=QD_W||gy<0||gy>=QD_H||!pt_in_rect(gx,gy,&draw_area))return 0;
    size_t pos=(size_t)gy*W+gx;
    if(screen.background_depth[pos]>d->depth)return 0;
    uint32_t key=screen.key[pos];uint16_t cell=screen.cell[pos];
    if(key&&(key!=d->motion.key||cell!=d->motion.cell)&&!restored[pos]&&2.0*cell+0.5>=d->depth)return 0;
    return 1;
}
static int edge_mask(const Draw *d,int gx,int gy,uint8_t alpha[8][8]){
    unsigned pos=(unsigned)gy*W+gx;
    return mr_houses_enabled&&screen.edge_depth[pos]>d->depth&&mr_foreground_mask(pos,alpha);
}

static unsigned edge_opacity(const Draw *d,double x,double y){
    uint8_t alpha[8][8];
    if(!edge_mask(d,(int)x,(int)y,alpha))return 255;
    return 255-alpha[(int)(y*8)&7][(int)(x*8)&7];
}

// Test the last presented pose, front to back. Use the same subpixel
// offset, alpha and foreground test as the Metal and software draw paths.
int mr_train_at(double x,double y){
    if(!mr_houses_enabled||!screen.key)return -1;
    for(int i=draw_count-1;i>=0;i--){
        const Draw *d=&draws[i];
        double u=x-d->x-d->offset_x,v=y-d->y-d->offset_y;
        if(d->train>=(mr_editor_mode?27:25)||u<0||v<0||u>=32||v>=32||!mr_vehicle_tile(d->art_slot)||
           !destination_visible(d,(int)x,(int)y)||edge_opacity(d,x,y)<128)continue;
        if(d->curve.z){
            const unsigned char *p=mr_render_car(d->art_slot,&d->curve);
            if(p&&p[((int)(v*8)*256+(int)(u*8))*4+3]>64)return (int)d->train;
        }else if((mr_train_art(d->art_slot,u,v)>>24)>64)return (int)d->train;
    }
    return -1;
}
// Track the middle of the consist, independent of cab direction. A train
// beyond the backing bitmap still has a world position in the registry.
int mr_train_focus(unsigned id,int origin_x,int origin_y,double *x,double *y){
    TrainState train=train_state(id);
    if(!train.active||id>=(mr_editor_mode?27:25))return 0;
    double sx=0,sy=0;
    for(int slot=0;slot<train.count;slot++){
        int cell=train.cells[slot]-1;
        double px=origin_x+32*(cell%64)+16*((cell/64)&1);
        double py=origin_y+8*(cell/64)-.5;
        Animation *a=&animations[id][slot];
        if(a->cell==cell+1&&a->point_count){
            MotionPoint p=path_position(a,path_progress(a,turn_started?turn_started:(uint32_t)mr_scene_ticks()));
            px+=p.x;py+=p.y;
        }
        for(int i=0;i<draw_count;i++){
            const Draw *d=draws+i;
            if(d->train!=id||d->slot!=slot||d->motion.cell!=cell+1||d->art_slot<298||d->art_slot>=370)continue;
            MRRailPose g=d->curve.z?d->curve:mr_rail_pose(d->art_slot);
            double ax=d->x+d->offset_x+g.x,ay=d->y+d->offset_y+g.y;
            if(getenv("MR_FOLLOW_TRACE")&&slot==0)
                fprintf(stderr,"[anchor] train=%u origin=%d,%d delta=%.1f,%.1f\n",id+1,origin_x,origin_y,ax-px,ay-py);
            px=ax;py=ay;break;
        }
        sx+=px;sy+=py;
    }
    *x=sx/train.count;*y=sy/train.count-3;
    return 1;
}
static uint32_t sprite_color(const Draw *d,unsigned id,int x,int y,int known_background){
    if(x<0||x>=32||y<0||y>=32)return 0;
    unsigned packed=sprite_raster[id][y*16+x/2];
    unsigned index=(x&1)?packed&15:packed>>4;
    if(index==7||(!known_background&&!d->pixels[y*32+x]))return 0;
    return draw_palette[sprite_colors[id][index]];
}
static void draw_preview(uint32_t *frame,int trace){
    for(int i=0;i<draw_count;i++){
        Draw *d=&draws[i];
        unsigned id=sprite_id(d->motion.key),revealed=0,occluded=0,painted=0;
        int left=(int)lround(d->x+d->offset_x),top=(int)lround(d->y+d->offset_y);
        for(int y=0;y<32;y++)for(int x=0;x<32;x++){
            uint32_t color=sprite_color(d,id,x,y,1);
            if(!color)continue;
            int gx=left+x,gy=top+y;
            if(gx<0||gx>=QD_W||gy<0||gy>=QD_H||!pt_in_rect(gx,gy,&draw_area))continue;
            if(!destination_visible(d,gx,gy)){occluded++;continue;}
            if(!screen.background_depth[(size_t)gy*W+gx]&&!d->pixels[y*32+x])continue;
            if(frame)frame[(size_t)gy*QD_W+gx]=color;
            painted++;
            if(!d->pixels[y*32+x])revealed++;
        }
        if(trace&&(revealed||occluded)&&depth_trace_count++<300)
            fprintf(stderr,"[train-depth] train=%u slot=%u sprite=%u cell=%u visible=%u opaque=%u drawn=%u revealed=%u occluded=%u pos=%.4f,%.4f\n",
                    d->train,d->slot,id,d->motion.cell,d->motion.pixels,opaque_count[id],painted,revealed,occluded,d->x+d->offset_x,d->y+d->offset_y);
    }
}
const uint32_t *mr_train_motion_preview(const uint32_t *frame){
    if(!draw_count)return frame;
    if(!preview)preview=malloc((size_t)PIXELS*sizeof *preview);
    if(!preview)return frame;
    memcpy(preview,frame,(size_t)QD_W*QD_H*sizeof *preview);
    draw_preview(preview,0);
    return preview;
}
// The simulation advances one cell per car. Axial cells are longer
// than diagonal ones. Anchor the middle car (or the shared coupling of
// a pair) and pivot the outer cars about its couplers in ground space.
static void couple_cars(Draw *cars,int count,int total){
    if(total<2||count<2)return;
    Draw *mid=NULL;
    for(int j=0;j<count;j++)if(cars[j].slot==1)mid=cars+j;
    if(!mid||!mid->track_half)return;
    MRRailPose m=mid->curve.z?mid->curve:mr_rail_pose(mid->art_slot);
    double mx=mid->x+mid->offset_x+m.x,my=mid->y+mid->offset_y+m.y;
    for(int j=0;j<count;j++){
        Draw *car=cars+j;
        if(car==mid||!car->track_half)continue;
        MRRailPose g=car->curve.z?car->curve:mr_rail_pose(car->art_slot);
        double x=car->x+car->offset_x+g.x,y=car->y+car->offset_y+g.y;
        double dx=x-mx,dy=y-my;
        // Never connect a stale placement across a map edge or teleport.
        if(hypot(dx,2*dy)>35)continue;
        double s=m.ux*dx+4*m.uy*dy<0?-1.:1.;
        double r=g.ux*dx+4*g.uy*dy<0?-1.:1.;
        double a=s/(MR_HALF_PITCH-.29),b=r/(MR_HALF_PITCH-.29);
        double jx=mx+a*m.ux*MR_HALF_PITCH,jy=my+a*m.uy*MR_HALF_PITCH;
        if(total==2){
            double shift=a*(mid->track_half-MR_HALF_PITCH);
            mid->offset_x+=shift*m.ux;mid->offset_y+=shift*m.uy;
            jx+=shift*m.ux;jy+=shift*m.uy;
        }
        // Aim at the original far contact without stretching the body.
        double vx=x+b*g.ux*car->track_half-jx,vy=y+b*g.uy*car->track_half-jy;
        double len=hypot(vx,2*vy);
        if(len<1)continue;
        car->offset_x+=jx+vx*MR_HALF_PITCH/len-x;
        car->offset_y+=jy+vy*MR_HALF_PITCH/len-y;
        if(fabs(vx*g.uy-vy*g.ux)>.0001)car->curve=mr_car_pose(vx,vy);
    }
}
// Keep the distance between cars constant. Interpolate the common offset
// on the final approach and release it over the same chord on departure.
static void stop_clearance(const uint8_t *map,TrainState state,Draw *cars,int count){
    if(!map||!count||!state.active)return;
    for(int i=0;i<count;i++){
        Draw *car=cars+i;
        int cell=car->motion.cell,slot=car->slot;
        if(!cell||(slot!=0&&slot!=state.count-1)||car->art_slot<298||car->art_slot>=370)continue;
        int x=(cell-1)%64,y=(cell-1)/64;
        if(mr_map_turn)turn_cell(&x,&y,4-mr_map_turn);
        if((unsigned)x>=64||(unsigned)y>=112)continue;
        int own=y*64+x;
        MRRailPose g=car->curve.z?car->curve:mr_rail_pose(car->art_slot);
        double rx=car->offset_x+g.x-16;
        double ry=car->offset_y+g.y+7.5-sprite_heights[sprite_id(car->motion.key)];
        unsigned ports=mr_track_ports(mr_track_raw(map,own));
        for(int w=0;w<8;w++){
            if(!(ports&(1u<<w)))continue;
            int d=(w+2*mr_map_turn)&7;
            MRTrackEnd e=mr_track_end(d);
            double norm=e.x*e.x+4*e.y*e.y;
            if(fabs(g.ux*e.x+4*g.uy*e.y)<.80*sqrt(norm)*hypot(g.ux,2*g.uy))continue;
            if(state.count>1){
                int inner=state.cells[slot?slot-1:1];
                if(cell_delta(cell,inner,0)*e.x+4*cell_delta(cell,inner,1)*e.y<=0)continue;
            }
            double projected=(rx*e.x+4*ry*e.y)/(2*norm);
            int next=!(mr_buffer_ends(map,own,0)&(1u<<w));
            if(next&&projected<=0)continue;
            int end=next?mr_next_cell(own,w):own;
            if(end<0||!(mr_buffer_ends(map,end,0)&(1u<<w))||!mr_end_inset(map,end,w))continue;
            double f=fmin(1,fmax(0,1+projected-next));
            if(f<1e-6)continue;
            MRTrackEnd shift=mr_inset_vector(d);
            for(int j=0;j<count;j++){
                cars[j].offset_x-=shift.x*f;cars[j].offset_y-=shift.y*f;
            }
            if(getenv("MR_BUFFER_TRACE"))fprintf(stderr,"[stop] cell=%d end=%d amount=%.3f dx=%.2f dy=%.2f\n",end+1,d,f,-shift.x*f,-shift.y*f);
            return;
        }
    }
}
void mr_train_motion_apply(uint32_t *frame,const uint32_t palette[16],Rect area,double sample){
    uint32_t now=(uint32_t)(uint64_t)sample;
    draw_count=0;
    if(!screen.key||(!mr_train_motion_enabled&&!mr_houses_enabled))return;
    resume_after_turn(now);
    int count=0;
    memset(held_stock,0,sizeof held_stock);
    for(unsigned id=0;id<TRAINS;id++){
        int first=count;
        TrainState state=mr_houses_enabled?train_state(id):(TrainState){0};
        int hold=0;
        if(state.active&&state.freight&&id<25){
            Animation *lead=&animations[id][0];
            int actual=state.loads;
            if(mr_train_motion_enabled&&lead->braking&&lead->cell==state.cells[0]&&
               lead->arrival_load!=actual){
                // Use the entire consist, including obscured wagons. Show at
                // least one stationary frame with the old load on both sides.
                int stopped=1;
                for(int j=0;j<state.count;j++){
                    Animation *car=&animations[id][j];
                    if(car->cell!=state.cells[j])continue;
                    uint32_t elapsed=(int32_t)(now-car->start)<0?0:now-car->start;
                    if(elapsed<car->duration)stopped=0;
                    if(elapsed<car->duration+car->rest_ms)hold=1;
                }
                if(stopped&&!lead->stopped_frame){
                    lead->stopped_frame=1;hold=1;
                    if(getenv("MR_LOAD_TRACE"))fprintf(stderr,"[cargo-rest] time=%u id=%u cell=%u\n",
                                                       now,id,state.cells[0]);
                }
            }
            if(hold){
                state.loads=lead->arrival_load;
                for(int j=0;j<CARS-1;j++){
                    Transfer lot=arrival[id][j];
                    if(lot.cell&&lot.slot>held_stock[lot.cell])held_stock[lot.cell]=lot.slot;
                }
            }
            if(getenv("MR_LOAD_TRACE")){
                static int prior[25];
                int value=1+actual+4*state.loads+16*state.returning;
                if(value!=prior[id]){
                    prior[id]=value;
                    fprintf(stderr,"[cargo] time=%u h=%d id=%u cell=%u dwell=%d loaded=%d shown=%d reverse=%d\n",
                        now,mr_game_hour(),id,state.cells[0],state.dwell,actual,state.loads,state.returning);
                }
            }
        }
        for(int slot=0;slot<CARS;slot++){
            Animation *a=&animations[id][slot],rest={0};
            if(a->cell&&(!mr_train_motion_enabled||(!hold&&(int32_t)(now-a->start)>=(int32_t)a->duration)||
                (mr_houses_enabled&&(!state.active||slot>=state.count||state.cells[slot]!=a->cell))))
                *a=(Animation){0};
            // Overlapping rail ends are drawn in the terrain pass. Keep
            // complete HD cars above those ends even between simulation
            // steps and with interpolation off. Retain the same building
            // depth test as on moving frames.
            if(!a->key){
                if(!state.active||slot>=state.count)continue;
                Car car=remembered_car(state.cells[slot]);
                if(!car.key)continue;
                unsigned tile=art_slots[sprite_id(car.key)];
                if(tile<298||tile>=370)continue;
                // Reattach a running path to its freshly painted target.
                if(a->cell){a->key=car.key;a->pixels=car.pixels;}
                else{
                    rest=(Animation){.key=car.key,.cell=car.cell,.pixels=car.pixels};
                    a=&rest;
                }
            }
            if(!collect_draw(&draws[count],state,slot,a,frame,palette,area,sample))continue;
            if(state.returning&&getenv("MR_TRAIN_PART_TRACE"))
                fprintf(stderr,"[return-car] %u train=%u slot=%d load=%d model=%u tile=%u cell=%u\n",
                        now,id,slot,state.loads,state.engine,draws[count].art_slot,a->cell);
            draws[count].train=id;draws[count].slot=(unsigned)slot;count++;
        }
        if(mr_houses_enabled&&count>first){
            couple_cars(draws+first,count-first,state.count);
            stop_clearance(mr_track_map(),state,draws+first,count-first);
        }
    }
    if(!count)return;
    const char *capture=getenv("MR_TRAIN_DEPTH_CAPTURE");
    static unsigned samples;static uint32_t last_capture;
    Rect capture_area={0};int capturing=0;
    if(capture&&samples<8&&(!last_capture||now-last_capture>=125)){
        const char *test_id=getenv("MR_TRAIN_DEPTH_CAPTURE_ID");
        for(int i=0;i<count;i++){
            Draw *d=&draws[i];
            unsigned id=sprite_id(d->motion.key);
            if((test_id&&d->train!=(unsigned)atoi(test_id))||d->motion.pixels>=opaque_count[id])continue;
            Rect region={d->y-48,d->x-80,d->y+80,d->x+112};
            if(rect_sect(&region,&area,&capture_area)){
                capture_region(capture,samples,"raw",frame,capture_area);
                capturing=1;break;
            }
        }
    }
    draw_count=count;draw_area=area;memcpy(draw_palette,palette,sizeof draw_palette);
    // Depth tests only sample the current draw area. Clear its rows
    // before restoring the ground beneath the moving vehicles.
    for(int y=area.top;y<area.bottom;y++)
        memset(restored+(size_t)y*W+area.left,0,area.right-area.left);
    for(int i=0;i<count;i++){
        Draw *d=&draws[i];
        for(int y=0;y<32;y++)for(int x=0;x<32;x++)if(d->pixels[y*32+x]){
            int gx=d->x+x,gy=d->y+y;
            size_t pos=(size_t)gy*W+gx;
            frame[(size_t)gy*QD_W+gx]=palette[screen.background[pos]];
            restored[pos]=1;
        }
    }
    qsort(draws,(size_t)count,sizeof *draws,compare_draw_depth);
    if(getenv("MR_TRAIN_DEPTH_TRACE")&&depth_trace_count<300)draw_preview(NULL,1);
    if(capturing){
        capture_region(capture,samples,"smooth",mr_train_motion_preview(frame),capture_area);
        fprintf(stderr,"[train-depth-capture] sample=%u region=%d,%d-%d,%d\n",samples,capture_area.left,capture_area.top,capture_area.right,capture_area.bottom);
        samples++;last_capture=now;
    }
    const char *path_test=getenv("MR_TRAIN_PATH_TEST");
    if(path_test){
        int requested=atoi(path_test);
        for(int i=0;i<count;i++)if(draws[i].train==(unsigned)requested){
            Draw *d=&draws[i];
            unsigned height=sprite_heights[sprite_id(d->motion.key)];
            if(mr_houses_enabled&&d->art_slot>=298&&d->art_slot<370){
                MRRailPose g=d->curve.z>0?d->curve:mr_rail_pose(d->art_slot);
                fprintf(stderr,"[rail-pose] %u train=%u slot=%u cell=%u center=%.5f,%.5f axis=%.5f,%.5f\n",
                        now,d->train,d->slot,d->motion.cell,d->x+d->offset_x+g.x,d->y+d->offset_y+g.y,g.ux,g.uy);
            }
            fprintf(stderr,"[train-path] %u train=%u slot=%u cell=%u target=%d,%d pos=%.6f,%.6f offset=%.6f,%.6f anchor=%.6f,%.6f\n",
                    now,d->train,d->slot,d->motion.cell,d->x,d->y,d->x+d->offset_x,d->y+d->offset_y,
                    d->offset_x,d->offset_y,d->x+d->offset_x,d->y+height+d->offset_y);
        }
    }
    if(getenv("MR_TRAIN_MOTION_TRACE")&&frame_trace_count++<250)
        fprintf(stderr,"[train-motion-frame] %u cars=%d pos=%d,%d offset=%.4f,%.4f\n",now,count,draws[0].x,draws[0].y,draws[0].offset_x,draws[0].offset_y);
}

/* Each destination pixel samples the moving sprite at its actual fractional
 * position. With nearest map zoom, only physical pixels straddling a shifted
 * texel edge are blended. The rest retain the original sprite colors. */
typedef struct { int index; double weight; } SampleAxis;
static SampleAxis sample_axis(double coordinate,double footprint,int smooth){
    if(smooth){
        double center=coordinate-0.5;
        int i=(int)floor(center);
        return (SampleAxis){i,center-i};
    }
    double start=coordinate-0.5*footprint;
    int i=(int)floor(start);
    double weight=(start+footprint-i-1.0)/footprint;
    if(weight<0)weight=0;
    if(weight>1)weight=1;
    return (SampleAxis){i,weight};
}
static uint32_t sample_color(const Draw *d,unsigned id,SampleAxis x,SampleAxis y,int known){
    uint32_t a=sprite_color(d,id,x.index,y.index,known);
    if(x.weight<=1e-8&&y.weight<=1e-8)return a;
    uint32_t b=sprite_color(d,id,x.index+1,y.index,known);
    uint32_t c=sprite_color(d,id,x.index,y.index+1,known);
    uint32_t e=sprite_color(d,id,x.index+1,y.index+1,known);
    if(a==b&&a==c&&a==e)return a;
    uint32_t colors[4]={a,b,c,e};
    double weights[4]={(1-x.weight)*(1-y.weight),x.weight*(1-y.weight),
                       (1-x.weight)*y.weight,x.weight*y.weight};
    double alpha=0,r=0,g=0,blue=0;
    for(int i=0;i<4;i++)if(colors[i]&&weights[i]>0){
        double w=weights[i];alpha+=w;
        r+=((colors[i]>>16)&255)*w;g+=((colors[i]>>8)&255)*w;blue+=(colors[i]&255)*w;
    }
    if(alpha<=1.0/510.0)return 0;
    return ((uint32_t)lround(alpha*255)<<24)|((uint32_t)lround(r/alpha)<<16)|
           ((uint32_t)lround(g/alpha)<<8)|(uint32_t)lround(blue/alpha);
}
static SDL_Texture *patch_texture(SDL_Renderer *renderer,const Draw *d,int w,int h){
    TrainTexture *p=&train_textures[d->train][d->slot];
    if(p->texture&&p->width>=w&&p->height>=h)return p->texture;
    /* Round up to avoid reallocating as the fractional position changes. */
    int width=(w+15)&~15,height=(h+15)&~15;
    SDL_Texture *texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,width,height);
    if(!texture)return NULL;
    SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture,SDL_ScaleModeNearest);
    if(p->texture)SDL_DestroyTexture(p->texture);
    *p=(TrainTexture){texture,width,height};
    return texture;
}
// A bend changes the model angle every frame. Clip its native 8x
// raster once, then let Metal scale it. At Retina zoom the output patch
// can be several times larger than the source.
static void rasterize_bend(void *data,size_t index){
    BendPatch *patch=(BendPatch *)data+index;
    const Draw *d=patch->car;
    int size=patch->src.w,scale=size/32;
    const unsigned char *model=size==128?mr_render_car_small(d->art_slot,&d->curve):
                                          mr_render_car(d->art_slot,&d->curve);
    patch->ready=model!=NULL;
    if(!model)return;
    uint32_t *pixels=bend_pixels+patch->src.y*bend_width+patch->src.x;
    mr_color_curve(model,d->art_slot,pixels,bend_width,size);
    double ox=d->x+d->offset_x,oy=d->y+d->offset_y;
    // Map occluders to whole source spans, including fractional offsets.
    for(int j=floor(oy);j<oy+32;j++){
        int y0=fmax(0,ceil((j-oy)*scale-.5)),y1=fmin(size,ceil((j+1-oy)*scale-.5));
        for(int i=floor(ox);i<ox+32;i++){
            int visible=destination_visible(d,i,j);
            uint8_t mask[8][8];
            if(visible&&!edge_mask(d,i,j,mask))continue;
            int x0=fmax(0,ceil((i-ox)*scale-.5)),x1=fmin(size,ceil((i+1-ox)*scale-.5));
            for(int row=y0;row<y1;row++){
                uint32_t *p=pixels+row*bend_width;
                if(!visible){memset(p+x0,0,(x1-x0)*sizeof *p);continue;}
                int my=SDL_clamp((int)floor((oy-j)*8+(row+.5)*8/scale),0,7);
                for(int col=x0;col<x1;col++){
                    int mx=SDL_clamp((int)floor((ox-i)*8+(col+.5)*8/scale),0,7);
                    unsigned a=(p[col]>>24)*(255-mask[my][mx])/255;
                    p[col]=(p[col]&0xffffff)|(a<<24);
                }
            }
        }
    }
}

// A texture write after a draw interrupts the Metal render pass. Stage
// all the curved cars in one upload, then draw them in normal depth order.
static int reserve_bend_atlas(SDL_Renderer *renderer,int width,int height,int size){
    if(bend_atlas&&size==bend_size){
        if(width<=bend_width&&height<=bend_height)return 1;
        width=SDL_max(width,bend_width);
        height=SDL_max(height,bend_height);
    }
    uint32_t *pixels=calloc((size_t)width*height,sizeof *pixels);
    if(!pixels)return 0;
    SDL_Texture *texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,
                                           SDL_TEXTUREACCESS_STATIC,width,height);
    if(!texture){free(pixels);return 0;}
    SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture,SDL_ScaleModeLinear);
    if(bend_atlas)SDL_DestroyTexture(bend_atlas);
    free(bend_pixels);
    bend_atlas=texture;
    bend_pixels=pixels;
    bend_width=width;
    bend_height=height;
    bend_size=size;
    return 1;
}

static int prepare_bends(SDL_Renderer *renderer,const SDL_Rect *view,int out_w,int out_h){
    // Use the smallest raster that still covers the drawable footprint.
    // The projected pose, coupler spacing and depth test are unchanged.
    int size=out_w<=4*view->w&&out_h<=4*view->h?128:256;
    int pitch=size+2;
    int count=0;
    for(int i=0;i<draw_count;i++){
        const Draw *car=draws+i;
        if(!car->curve.z)continue;
        double x=car->x+car->offset_x-view->x,y=car->y+car->offset_y-view->y;
        if(x<-33||y<-33||x>view->w+1||y>view->h+1)continue;
        int left=(count%BEND_COLS)*pitch,top=(count/BEND_COLS)*pitch;
        bends[count++]=(BendPatch){car,{left+1,top+1,size,size},0};
    }
    if(!count)return 0;
    int width=SDL_min(count,BEND_COLS)*pitch;
    int height=((count+BEND_COLS-1)/BEND_COLS)*pitch;
    if(!reserve_bend_atlas(renderer,width,height,size))return 0;
#ifdef __APPLE__
    if(count>1)dispatch_apply_f(count,DISPATCH_APPLY_AUTO,bends,rasterize_bend);
    else
#endif
    for(int i=0;i<count;i++)rasterize_bend(bends,i);
    SDL_Rect area={0,0,width,height};
    if(SDL_UpdateTexture(bend_atlas,&area,bend_pixels,bend_width*sizeof *bend_pixels)!=0)return 0;
    return count;
}

/* Draw only the animated train patches in the renderer's output resolution.
 * The low-resolution map texture already contains the original background,
 * and the depth test uses that same map at every output pixel. */
int mr_train_motion_render(SDL_Renderer *renderer,const SDL_Rect *view,int smooth){
    if(!draw_count)return 1;
    int out_w,out_h,logical_w,logical_h;
    if(SDL_GetRendererOutputSize(renderer,&out_w,&out_h)!=0||out_w<1||out_h<1)return 0;
    SDL_RenderGetLogicalSize(renderer,&logical_w,&logical_h);
    if(logical_w<1||logical_h<1){logical_w=out_w;logical_h=out_h;}
    double inv_x=(double)view->w/out_w,inv_y=(double)view->h/out_h;
    double logical_x=(double)logical_w/out_w,logical_y=(double)logical_h/out_h;
    unsigned rendered=0;
    int trace=getenv("MR_TRAIN_PART_TRACE")!=NULL;
    const char *capture=getenv("MR_TRAIN_NATIVE_CAPTURE");
    const char *capture_id=getenv("MR_TRAIN_NATIVE_CAPTURE_ID");
    static unsigned captured;
    int hour=mr_game_hour(),night=hour>=20||hour<6;
    int capture_frame=capture&&capture_id&&hour>=0&&!(captured&(1u<<night));
    unsigned capture_train=capture_id?(unsigned)atoi(capture_id):0;
    int capture_count=0,leftmost=out_w,topmost=out_h,rightmost=0,bottommost=0;
    double minimum_anchor=1e9,maximum_anchor=-1e9;
    uint32_t frame_tick=SDL_GetTicks();
    int bend_count=(!capture_frame&&!trace)?prepare_bends(renderer,view,out_w,out_h):0;
    int bend_index=0;
    for(int i=0;i<draw_count;i++){
        Draw *d=&draws[i];
        unsigned id=sprite_id(d->motion.key);
        double x=d->x+d->offset_x-view->x,y=d->y+d->offset_y-view->y;
        /* Include the filter footprint around the sprite. */
        double border_x=smooth?0.5:inv_x/2,border_y=smooth?0.5:inv_y/2;
        int left=(int)floor((x-border_x)/inv_x),top=(int)floor((y-border_y)/inv_y);
        int right=(int)ceil((x+32+border_x)/inv_x),bottom=(int)ceil((y+32+border_y)/inv_y);
        int complete=left>=0&&top>=0&&right<=out_w&&bottom<=out_h;
        if(left<0)left=0;if(top<0)top=0;if(right>out_w)right=out_w;if(bottom>out_h)bottom=out_h;
        if(left>=right||top>=bottom)continue;
        int w=right-left,h=bottom-top;
        // Clip the moving texture against world-depth spans, not the
        // physical Retina pixels. Only changing bend models need a fresh
        // raster. Keep the CPU route for diagnostics and older backends.
        if(mr_houses_enabled&&!d->curve.z&&!capture_frame&&!trace&&mr_vehicle_tile(d->art_slot)&&mr_car_resident(d->art_slot)){
            double sx=(double)logical_w/view->w,sy=(double)logical_h/view->h;
            double ox=x+view->x,oy=y+view->y;
            int x0=floor(ox),x1=ceil(ox+32),y0=floor(oy),y1=ceil(oy+32);
            for(int j=y0;j<y1;j++){
                double v0=fmax(0,j-oy),v1=fmin(32,j+1-oy);
                for(int k=x0;k<x1;){
                    while(k<x1&&!destination_visible(d,k,j))k++;
                    if(k==x1)break;
                    int first=k;
                    while(k<x1&&destination_visible(d,k,j)&&screen.edge_depth[j*W+k]<=d->depth)k++;
                    if(first==k){
                        uint8_t mask[8][8];
                        if(edge_mask(d,k,j,mask)){
                            mr_car_edge(renderer,d->art_slot,x*sx,y*sy,sx,sy,k-ox,j-oy,mask);
                            k++;
                            continue;
                        }
                        k++;
                    }
                    double u0=fmax(0,first-ox),u1=fmin(32,k-ox);
                    mr_car_strip(renderer,d->art_slot,(x+u0)*sx,(y+v0)*sy,(u1-u0)*sx,(v1-v0)*sy,u0,v0,u1-u0,v1-v0);
                }
            }
            rendered++;continue;
        }
        // Flush straight cars together, respecting any intervening curve.
        mr_car_submit(renderer);
        if(d->curve.z&&bend_index<bend_count){
            while(bend_index<bend_count&&bends[bend_index].car<d)bend_index++;
            if(bend_index<bend_count&&bends[bend_index].car==d){
                const BendPatch *patch=&bends[bend_index++];
                double sx=(double)logical_w/view->w,sy=(double)logical_h/view->h;
                SDL_FRect dst={x*sx,y*sy,32*sx,32*sy};
                if(patch->ready&&mr_map_copy(renderer,bend_atlas,&patch->src,&dst)==0){
                    rendered++;continue;
                }
            }
        }
        SDL_Texture *texture=patch_texture(renderer,d,w,h);
        if(!texture)return 0;
        SDL_SetTextureScaleMode(texture,SDL_ScaleModeNearest);
        SDL_Rect patch={0,0,w,h};
        uint32_t *pixels;int pitch;
        if(SDL_LockTexture(texture,&patch,(void**)&pixels,&pitch)!=0)return 0;
        unsigned opaque=0,blocked=0,unknown=0;
        unsigned sample_slot=d->art_slot;
        if(d->curve.z>0){
            const unsigned char *pixels8=mr_render_car(sample_slot,&d->curve);
            if(pixels8){
                mr_set_curve_pixels(pixels8,sample_slot);sample_slot=MR_HOUSE_COUNT;
                if(trace)fprintf(stderr,"[curve] t=%u train=%u slot=%u ux=%.2f uy=%.2f\n",frame_tick,d->train,d->slot,d->curve.ux,d->curve.uy);
            }
        }
        int count_pixels=trace||(capture_frame&&d->train==capture_train);
        for(int py=0;py<h;py++){
            double map_y=view->y+(top+py+0.5)*inv_y;
            int gy=(int)floor(map_y);
            SampleAxis sy=sample_axis(map_y-d->y-d->offset_y,inv_y,smooth);
            uint32_t *row=(uint32_t*)((uint8_t*)pixels+(size_t)py*pitch);
            for(int px=0;px<w;px++){
                double map_x=view->x+(left+px+0.5)*inv_x;
                int gx=(int)floor(map_x);
                row[px]=0;
                if(!destination_visible(d,gx,gy)){if(trace)blocked++;continue;}
                SampleAxis sx=sample_axis(map_x-d->x-d->offset_x,inv_x,smooth);
                int known=screen.background_depth[(size_t)gy*W+gx]!=0;
                if(mr_houses_enabled&&mr_vehicle_tile(d->art_slot)){
                    uint32_t color=mr_train_art(sample_slot,map_x-d->x-d->offset_x,map_y-d->y-d->offset_y);
                    unsigned a=(color>>24)*edge_opacity(d,map_x,map_y)/255;
                    row[px]=(color&0xffffff)|(a<<24);
                }else row[px]=sample_color(d,id,sx,sy,known);
                if(count_pixels){if(row[px]>>24)opaque++;if(!known)unknown++;}
            }
        }
        SDL_UnlockTexture(texture);
        SDL_FRect target={(float)(left*logical_x),(float)(top*logical_y),
                          (float)(w*logical_x),(float)(h*logical_y)};
        if(mr_map_copy(renderer,texture,&patch,&target)!=0)return 0;
        rendered++;
        if(capture_frame&&d->train==capture_train&&complete&&opaque*inv_x*inv_y>=opaque_count[id]*0.55){
            capture_count++;
            if(left<leftmost)leftmost=left;if(top<topmost)topmost=top;
            if(right>rightmost)rightmost=right;if(bottom>bottommost)bottommost=bottom;
            double anchor=d->y+d->offset_y+sprite_heights[id];
            if(anchor<minimum_anchor)minimum_anchor=anchor;if(anchor>maximum_anchor)maximum_anchor=anchor;
        }
        if(trace&&complete&&d->source_pixels>=opaque_count[id]*0.65&&opaque*inv_x*inv_y<opaque_count[id]*0.2){
            static unsigned misses;
            if(misses++<150){
                unsigned histogram[433]={0},stationary=0;
                int sx=(int)lround(d->x+d->offset_x),sy=(int)lround(d->y+d->offset_y);
                for(int yy=0;yy<32;yy++)for(int xx=0;xx<32;xx++){
                    if(!sprite_color(d,id,xx,yy,1))continue;
                    int gx=sx+xx,gy=sy+yy;
                    if(gx<0||gx>=QD_W||gy<0||gy>=QD_H)continue;
                    size_t pos=(size_t)gy*W+gx;
                    if(screen.background_depth[pos]>d->depth)histogram[screen.background_sprite?screen.background_sprite[pos]:0]++;
                    else if(!destination_visible(d,gx,gy))stationary++;
                }
                fprintf(stderr,"[train-mask-loss] %u train=%u slot=%u cell=%u sprite=%u stationary=%u background=",frame_tick,d->train,d->slot,d->motion.cell,id,stationary);
                for(unsigned j=0;j<433;j++)if(histogram[j])fprintf(stderr,"%d:%u,",j?(int)j-1:-1,histogram[j]);
                fprintf(stderr,"\n");
            }
        }
        if(trace)fprintf(stderr,"[train-patch] %u hour=%d train=%u slot=%u cell=%u sprite=%u complete=%d original=%u source=%u full=%u painted=%.1f blocked=%.1f unknown=%.1f pos=%.3f,%.3f depth=%.3f\n",
                         frame_tick,mr_game_hour(),d->train,d->slot,d->motion.cell,id,complete,d->motion.pixels,d->source_pixels,opaque_count[id],
                         opaque*inv_x*inv_y,blocked*inv_x*inv_y,unknown*inv_x*inv_y,d->x+d->offset_x,d->y+d->offset_y,d->depth);
    }
    mr_car_submit(renderer);
    if(capture_frame&&capture_count==3&&maximum_anchor-minimum_anchor<1.0){
        int pad_x=(int)ceil(12/inv_x),pad_y=(int)ceil(18/inv_y);
        int l=leftmost-pad_x,t=topmost-pad_y,r=rightmost+pad_x,b=bottommost+pad_y;
        if(l<0)l=0;if(t<0)t=0;if(r>out_w)r=out_w;if(b>out_h)b=out_h;
        SDL_Rect area={l,t,r-l,b-t};
        uint32_t *pixels=malloc((size_t)area.w*area.h*4);
        char name[1024];
        if(pixels&&SDL_RenderReadPixels(renderer,&area,SDL_PIXELFORMAT_ARGB8888,pixels,area.w*4)==0&&
           snprintf(name,sizeof name,"%s-%s.ppm",capture,night?"night":"day")<(int)sizeof name){
            FILE *f=fopen(name,"wb");
            if(f){
                fprintf(f,"P6\n%d %d\n255\n",area.w,area.h);
                for(int y=0;y<area.h;y++)for(int x=0;x<area.w;x++){
                    uint32_t v=pixels[(size_t)y*area.w+x];uint8_t rgb[3]={v>>16,v>>8,v};
                    fwrite(rgb,1,3,f);
                }
                fclose(f);captured|=1u<<night;
                fprintf(stderr,"[train-native-capture] hour=%d train=%u cars=%d %s\n",hour,capture_train,capture_count,name);
            }
        }
        free(pixels);
    }
    if(getenv("MR_TRAIN_RENDER_TRACE")&&rendered){
        static unsigned traces;
        if(traces++<200)fprintf(stderr,"[train-render] %u patches=%u output=%dx%d scale=%.4f,%.4f\n",
                               SDL_GetTicks(),rendered,out_w,out_h,1.0/inv_x,1.0/inv_y);
    }
    return 1;
}

/* Follow the visible pose, including the fractional offset used by the
 * moving sprite. All lighting is composited below the game UI. */
typedef struct {
    const SDL_Rect *view;
    double sx,sy,brightness;
    SDL_Vertex vertices[16*8*6+2*2*16*3];
    int count;
} RailLight;
static void light_vertex(RailLight *l,double x,double y,int tail,double alpha){
    SDL_Color col=tail?(SDL_Color){255,34,19,0}:(SDL_Color){255,230,151,0};
    col.a=(Uint8)(alpha*l->brightness);
    SDL_Vertex v={{(x-l->view->x)*l->sx,(y-l->view->y)*l->sy},col,{0,0}};
    l->vertices[l->count++]=v;
}
static void lamp(RailLight *l,double x,double y,int tail){
    for(int pass=0;pass<2;pass++){
        double r=pass?.52:1.75;
        for(int i=0;i<16;i++){
            light_vertex(l,x,y,tail,pass?255:154);
            for(int j=i;j<=i+1;j++){
                double angle=j*3.141592653589793/8;
                light_vertex(l,x+r*cos(angle),y+r*sin(angle),tail,pass?222:0);
            }
        }
    }
}
// The far marker is hidden by the car end. Cast its spill beyond
// the coupler in the ground pass, so roofs and cargo mask it naturally.
static void tail_spill(RailLight *l,double x,double y,double dx,double dy){
    for(int ring=0;ring<2;ring++){
        double r=ring?.82:2.08;
        for(int i=0;i<20;i++){
            light_vertex(l,x,y,1,ring?122:153);
            for(int j=i;j<=i+1;j++){
                double a=j*3.141592653589793/10;
                double u=cos(a)*r*1.25,v=sin(a)*r;
                light_vertex(l,x+dx*u-dy*v,y+(dy*u+dx*v)*.66,1,0);
            }
        }
    }
}
static void cone(RailLight *l,double x,double y,double dx,double dy){
    // Feather the beam in the ground plane, then project its width to the map.
    static const int quad[]={0,1,2,2,1,3};
    for(int i=0;i<16;i++)for(int j=-4;j<4;j++)for(int a=0;a<6;a++){
        double t=(i+(quad[a]&1))/16.,u=(j+(quad[a]>>1))/4.;
        double w=(2.7+8.8*t)*u;
        double px=x+dx*MR_HEADLIGHT_REACH*t-dy*w,py=y+(dy*MR_HEADLIGHT_REACH*t+dx*w)*.5;
        double alpha=148*(1-t)*(1-.81*t)*(1-u*u);
        if(px>=0&&py>=0&&px<QD_W&&py<QD_H){
            size_t pos=(size_t)(int)py*W+(int)px;
            if(screen.background_depth[pos]>1||(screen.key[pos]&&(!draw_count||!restored[pos])))alpha*=.16;
        }
        light_vertex(l,px,py,0,alpha);
    }
}
/* Soft, short pools on the ground alongside the passenger windows.
 * Fade the mullions with distance, and don't brighten foreground objects. */
static void passenger_light(RailLight *l,SDL_Renderer *renderer,MRRailPose g,double x,double y){
    static const int quad[]={0,1,2,2,1,3};
    for(int side=-1;side<=1;side+=2){
        l->count=0;
        for(int i=0;i<36;i++)for(int j=0;j<4;j++)for(int a=0;a<6;a++){
            double u=(i+(quad[a]&1))/36., t=(j+(quad[a]>>1))*.25;
            double along=(2*u-1)*(.94+.09*t),across=side*(1.08+t*1.98);
            double px=x+g.ux*along+g.vx*across;
            double py=y+g.uy*along+g.vy*across;
            double alpha=65*(1-t)*(1-t)*fmin(1.,fmin(u,1-u)*10.);
            alpha*=1.-.53*(1.-t)*(.5+.5*cos(u*56.54866776));
            if(px<0||py<0||px>=QD_W||py>=QD_H)alpha=0;
            else{
                size_t pos=(size_t)(int)py*W+(int)px;
                if(screen.background_depth[pos]>1||(screen.key[pos]&&(!draw_count||!restored[pos])))alpha=0;
                if(side<0&&fabs(g.ux)>1)alpha*=.24;
            }
            light_vertex(l,px,py,0,alpha);
        }
        mr_map_geometry(renderer,NULL,l->vertices,l->count,NULL,0);
    }
}
/* Soft projected shadow on the track. Draw before interpolated sprites
 * and fade it out continuously as the daylight palette changes. */
static void train_shadow(RailLight *l,SDL_Renderer *renderer,MRRailPose g,double x,double y,unsigned tile){
    static const int quad[]={0,1,2,2,1,3};
    double amount=1.-l->brightness;
    if(amount<=0)return;
    double height=(tile>=346&&tile<358?1.9:6.7)*g.z;
    l->count=0;
    for(int i=0;i<16;i++)for(int j=0;j<9;j++)for(int a=0;a<6;a++){
        double u=(i+(quad[a]&1))/8.-1.,v=(j+(quad[a]>>1))/4.5-1.;
        double px=x+g.ux*u*1.1+g.vx*v*1.33+height*.24;
        double py=y+g.uy*u*1.1+g.vy*v*1.33+height*.31+.16;
        double alpha=amount*105*fmin(1.,(1.-fabs(u))*7)*fmin(1.,(1.-fabs(v))*3.6);
        if(px<0||py<0||px>=QD_W||py>=QD_H)alpha=0;
        else{
            size_t pos=(size_t)(int)py*W+(int)px;
            if(screen.background_depth[pos]>1||(screen.key[pos]&&(!draw_count||!restored[pos])))alpha=0;
        }
        SDL_Vertex vertex={{(px-l->view->x)*l->sx,(py-l->view->y)*l->sy},{13,17,29,(Uint8)alpha},{0,0}};
        l->vertices[l->count++]=vertex;
    }
    mr_map_geometry(renderer,NULL,l->vertices,l->count,NULL,0);
}
void mr_train_arrows(int ox,int oy,MRDirectionArrow out[2]){
    memset(out,0,2*sizeof *out);
    if(!mr_train_tool_open()||M.memsize<0xfc7f8||m68k_r16((mr_editor_mode?0xfbb4e:0xfc7f6))){
        confirmed_train=TRAINS;return;
    }
    unsigned id=m68k_r16((mr_editor_mode?0xfa0b8:0xfab46));
    TrainState s=train_state(id);
    if(!s.active||id>=(mr_editor_mode?27:25)||s.count<2){confirmed_train=TRAINS;return;}
    if(id==confirmed_train)return;
    confirmed_train=TRAINS;
    for(int i=0;i<2;i++){
        int slot=i?s.count-1:0;
        uint16_t cell=s.cells[slot],neighbor=s.cells[slot+(i?-1:1)];
        for(int j=0;j<draw_count;j++){
            const Draw *d=&draws[j];
            if(d->train!=id||d->slot!=slot||d->motion.cell!=cell||d->art_slot<298||d->art_slot>=370)continue;
            MRRailPose g=d->curve.z?d->curve:mr_rail_pose(d->art_slot);
            double len=hypot(g.ux,2*g.uy);
            if(len<.01)break;
            if(g.ux*cell_delta(cell,neighbor,0)+4*g.uy*cell_delta(cell,neighbor,1)<0)len=-len;
            double roof=d->art_slot<346?7.8:d->art_slot<358?2.1:7.;
            int c=cell-1;
            // Rendering follows the moving roof. CODE 1, 29288 tests
            // the logical cell with a one-row scroll offset instead.
            out[i]=(MRDirectionArrow){
                d->x+d->offset_x+g.x,d->y+d->offset_y+g.y-roof*g.z,
                g.ux/len,g.uy/len,ox+32*(c%64)+16*((c/64)&1),oy+8*(c/64)-8};
            if(getenv("MR_DIRECTION_TRACE"))
                fprintf(stderr,"[direction] train=%u slot=%d cell=%u roof=%.1f,%.1f axis=%.3f,%.3f target=%d,%d\n",
                    id,slot,cell,out[i].x,out[i].y,out[i].ux,out[i].uy,out[i].target_x,out[i].target_y);
            break;
        }
    }
}
void mr_train_lights(SDL_Renderer *renderer,const SDL_Rect *view,int reflections){
    int strength=mr_rail_light_level();
    if(!mr_houses_enabled||!screen.key||(!reflections&&strength<=0)||view->w<=0||view->h<=0)return;
    int w,h;SDL_RenderGetLogicalSize(renderer,&w,&h);
    if((!w||!h)&&SDL_GetRendererOutputSize(renderer,&w,&h))return;
    RailLight l={.view=view,.sx=(double)w/view->w,.sy=(double)h/view->h,.brightness=strength/255.};
    static unsigned samples;
    unsigned walls=0;
    SDL_BlendMode prior;
    SDL_GetRenderDrawBlendMode(renderer,&prior);
    SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND);
    for(unsigned id=0;id<TRAINS;id++){
        TrainState state=train_state(id);
        if(!state.active)continue;
        int n=state.count;
        if(last_lead[id]&&last_lead[id]!=state.cells[0]){
            int dx=cell_delta(state.cells[0],last_lead[id],0);
            int dy=cell_delta(state.cells[0],last_lead[id],1);
            if(abs(dx)<=32&&abs(dy)<=16){
                travel_x[id]=dx;travel_y[id]=dy;
            }
        }
        last_lead[id]=state.cells[0];
        for(int part=0;part<(n==1?2:n);part++){
            int slot=n==1?0:part;
            int tail=n==1?part:slot==n-1;
            uint16_t cell=state.cells[slot];
            Draw *draw=NULL;
            for(int i=0;i<draw_count;i++)if(draws[i].train==id&&draws[i].slot==(unsigned)slot){draw=&draws[i];break;}
            uint32_t key=draw?draw->motion.key:remembered_car(cell).key;
            if(!key)continue;
            unsigned tile=draw?draw->art_slot:art_slots[sprite_id(key)];
            if(tile<298||tile>=370)continue;
            MRRailPose g=draw&&draw->curve.z>0?draw->curve:mr_rail_pose(tile);
            double x=(draw?draw->x+draw->offset_x:sprite_x(key))+g.x;
            double y=(draw?draw->y+draw->offset_y:sprite_y(key))+g.y;
            if(!draw){
                const int *c=mr_rail_chord(tile);
                x+=c[0];y+=mr_rail_height(tile)-7.5+c[1]-g.y;
            }
            if(x<view->x-68||y<view->y-44||x>view->x+view->w+68||y>view->y+view->h+44)continue;
            if(reflections&&part<n)train_shadow(&l,renderer,g,x,y,tile);
            if(!strength)continue;
            if(tile<346&&part<n){
                if(reflections)walls+=mr_facade_glow(renderer,view,x,y,g.ux,g.uy,0,l.sx,l.sy);
                else passenger_light(&l,renderer,g,x,y);
            }
            if(slot!=0&&slot!=n-1)continue;
            int vx=travel_x[id],vy=travel_y[id];
            if(n>1){
                uint16_t neighbor=state.cells[slot?slot-1:1];
                vx=cell_delta(cell,neighbor,0);vy=cell_delta(cell,neighbor,1);
            }
            int sign=(g.ux*vx+4*g.uy*vy<0)?-1:1;
            if(n==1&&tail)sign=-sign;
            double len=hypot(g.ux,2*g.uy);
            double dx=sign*g.ux/len,dy=sign*2*g.uy/len;
            x+=sign*g.ux;y+=sign*g.uy;
            if(x<view->x-52||y<view->y-29||x>view->x+view->w+52||y>view->y+view->h+29)continue;
            double z=(tile>=346?1.36:2.55)*g.z;
            // The camera may lose sight of the cab while the track in
            // front is still visible. Clip the beam at its receivers.
            if(reflections&&!tail){
                walls+=mr_facade_glow(renderer,view,x,y,dx,dy*.5,1,l.sx,l.sy);
                l.count=0;
                cone(&l,x,y-z*.60,dx,dy);
                mr_map_geometry(renderer,NULL,l.vertices,l.count,NULL,0);
                continue;
            }
            if(reflections){
                if(tail&&dy<=.05){
                    l.count=0;
                    for(int side=-1;side<=1;side+=2){
                        double lx=x+g.vx*.84*side+dx*1.13;
                        double ly=y+g.vy*.84*side+dy*.565-fmin(z,1.21);
                        int ix=(int)floor(lx),iy=(int)floor(ly);
                        if((unsigned)ix>=QD_W||(unsigned)iy>=QD_H)continue;
                        if(screen.background_depth[(size_t)iy*W+ix]>(draw?draw->depth:2.*cell+.5))continue;
                        tail_spill(&l,lx,ly,dx,dy);
                    }
                    if(l.count)mr_map_geometry(renderer,NULL,l.vertices,l.count,NULL,0);
                }
                continue;
            }
            l.count=0;
            // Keep the lights on the end panel, below the windscreen.
            // From behind the panel only the near corner can be seen.
            for(int s=-1;s<=1;s+=2){
                double lateral=.67*s;
                if(dy<=.05){
                    if(s<0||fabs(dx)<.1)continue;
                    lateral=.98;
                }
                double lx=x+g.vx*lateral,ly=y-z+g.vy*lateral;
                int ix=(int)floor(lx-dx*.55),iy=(int)floor(ly-dy*.27);
                if(ix<0||iy<0||ix>=QD_W||iy>=QD_H)continue;
                size_t pos=(size_t)iy*W+ix;
                if(draw){
                    if(!destination_visible(draw,ix,iy)||edge_opacity(draw,lx-dx*.55,ly-dy*.27)<128)continue;
                }else if(screen.key[pos]!=key)continue;
                lamp(&l,lx,ly,tail);
            }
            if(l.count)mr_map_geometry(renderer,NULL,l.vertices,l.count,NULL,0);
            if(getenv("MR_LIGHT_TRACE")&&samples++<120)
                fprintf(stderr,"[lights] train=%u slot=%d tail=%d pose=%u pos=%.2f,%.2f dir=%.2f,%.2f level=%d moving=%d\n",id,slot,tail,tile,x,y,dx,dy,strength,draw&&draw->motion.point_count>=2);
        }
    }
    if(walls&&getenv("MR_LIGHT_TRACE"))fprintf(stderr,"[reflections] facade_samples=%u strength=%d\n",walls,strength);
    SDL_SetRenderDrawBlendMode(renderer,prior);
}
