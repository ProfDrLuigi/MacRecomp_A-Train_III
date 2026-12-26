/* Optional 8x art for resource tiles 0..401. QuickDraw still clips,
 * scrolls and draws the scene in order using a matching indexed silhouette.
 * A per-pixel atlas address follows that same path up to presentation. */
#include "macrecomp/residential.h"
#include "macrecomp/toolbox.h"
#include "window_lighting.h"
#include "rail_topology.h"
#include "macrecomp/rail_geometry.h"
#include "macrecomp/train_motion.h"
#include "macrecomp/m68k.h"
#include <SDL.h>
#include "map_projection.h"
#include <zlib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#endif
enum { FIRST=0, COUNT=MR_HOUSE_COUNT, COLS=21, ROWS=(COUNT+COLS-1)/COLS, STRIDE=QD_MAX_W, N=STRIDE*QD_MAX_H, BLOCKS=COUNT*1024 };
typedef struct { uint8_t r,g,b,a; } RGBA;
static struct { uint8_t proxy[COUNT][512]; RGBA art[2][COUNT][256][256]; } sprites;
static SDL_Texture *preview_textures[COUNT];
static SDL_Rect preview_bounds[COUNT];
void mr_preview_sprite(SDL_Renderer *renderer,unsigned slot,const SDL_Rect *target){
    if(slot>=COUNT||target->w<1||target->h<1||!mr_houses_enabled)return;
    if(slot==0||slot==48){mr_preview_scene(renderer,slot==0?700:701,target);return;}
    SDL_Texture *texture=preview_textures[slot];
    if(!texture){
        int l=256,t=256,r=0,b=0;
        for(int y=0;y<256;y++)for(int x=0;x<256;x++)if(sprites.art[0][slot][y][x].a){
            if(x<l)l=x;if(y<t)t=y;if(x>=r)r=x+1;if(y>=b)b=y+1;
        }
        if(l>=r||t>=b)return;
        texture=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,256,256);
        if(!texture)return;
        if(SDL_UpdateTexture(texture,NULL,sprites.art[0][slot],256*4)){
            SDL_DestroyTexture(texture);return;
        }
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture,SDL_ScaleModeLinear);
        preview_textures[slot]=texture;preview_bounds[slot]=(SDL_Rect){l,t,r-l,b-t};
    }
    SDL_Rect source=preview_bounds[slot],dest=*target;
    double factor=fmin((double)dest.w/source.w,(double)dest.h/source.h);
    dest.w=(int)(source.w*factor+.5);dest.h=(int)(source.h*factor+.5);
    dest.x+=(target->w-dest.w)/2;dest.y+=(target->h-dest.h)/2;
    SDL_RenderCopy(renderer,texture,&source,&dest);
}
uint8_t mr_house_edge[BLOCKS+1];
static uint8_t indices[BLOCKS+1],ground_mask[BLOCKS+1];
// Opaque blocks next to partially transparent ones, one mask per sprite row.
static uint32_t filtered_edges[COUNT][32];
// A tile in front of a track may paint its ground over the overhanging
// sleepers. Rebuild only the caps supported by a visible track center.
static uint8_t joins[64][1024];
static uint16_t caps[64][1024],num_caps[64];
static uint32_t palette[16],source_table,proxy_base;
int mr_houses_enabled,mr_lot_boundaries;
/* Three atlas addresses per map pixel. A partially covered edge may
 * reveal the detailed house immediately behind it, even at night. */
MRMapTransform mr_map_transform;
uint64_t *mr_house_buffer;
static uint64_t *placed;
static SDL_Texture *texture,*buffers[8];
static void invalidate_terrain(void);
// Keep each resolution on the renderer once requested. Zooming back and
// forth must not destroy the live atlas before a replacement is available.
static SDL_Texture *atlases[4];
static int atlas_premultiplied[4];
static int tex_scale,level=-1,lamps=-1,dirty,trace;
static int requested_level=-1,requested_lamps=-1;
static uint64_t dusk_ms;
static unsigned night_number;
static void find_facades(void);
static void find_water(void);
static unsigned char seen[COUNT];
static unsigned seen_count;
/* Only glass in a facade can be switched. Platform/dock lights, signals,
 * vehicle lamps and red obstruction markers stay on their original ramp.
 * Keep a packed mask per connected pane, so the frame, mullions and
 * occluding pixels remain intact. Draw it with the same clips as the lot. */
enum { MASK_WIDTH=2048, MASK_HEIGHT=2048, MAX_ROOMS=4096 };
typedef struct {
    int x,y,w,h,u,v;
    float foot,offset;
    unsigned salt;
} Room;
static Room rooms[MAX_ROOMS];
static int first_room[COUNT],last_room[COUNT],room_count;
static SDL_Texture *glass;
static uint16_t *visible_cell;
int mr_visible_lot(int x,int y){
    if(!visible_cell||x<0||x>=QD_W||y<0||y>=QD_H)return -1;
    return (int)visible_cell[y*STRIDE+x]-1;
}
uint16_t *mr_lot_cell;
static uint8_t ground_base[MR_BASE_TILES];
static int runway_tile(unsigned n){return n>=390&&n<=393;}
static int airport_building(unsigned n){return n>=386&&n<=389;}
static int material_stack(unsigned n){return n>=276&&n<=283;}
static int lawn_texel(RGBA p){
    return p.a==255&&p.g==p.r+24&&p.g>p.b+78&&p.g<p.b+102;
}
#include "editor_previews.inc"
static int building(unsigned n){
    return n>=MR_BASE_TILES||(n>=124&&n<=145&&n!=139)||(n>=148&&n<172)||
        (n>=212&&n<=217)||(n>=220&&n<=227)||(n>=244&&n<=246)||
        (n>=260&&n<=263)||(n>=268&&n<=271)||(n>=386&&n<=389);
}
static int glass_pixel(unsigned n,int x,int y){
    RGBA p=sprites.art[1][n][y][x];
    return p.a>=200&&p.r==255&&p.g>147;
}
static float window_base(int n,int x,int y){
    if(n>=132&&n<148)return 0; // added storeys and roof sections
    int bottom=-1;
    for(int j=255;j>=0;j--){
        RGBA p=sprites.art[0][n][j][x];
        if(p.a>225&&p.g<=p.r+15&&p.b+60>=p.g){bottom=j;break;}
    }
    if(bottom<y-2||bottom-y>45)return 0;
    for(int j=y+4;j<=bottom;j++)if(glass_pixel(n,x,j))return 0;
    return bottom+1;
}
// Night art marks which windows can light up, but a reflection can
// leave only a sliver of a pane marked. Recover the connected blue
// glass in the day art. Reject roofs, signs and unmarked blue surfaces.
static void complete_glazing(unsigned n,uint8_t mask[256][256],unsigned short *queue){
    if(n>=220&&n<=223)return; // measured facade and skylight contours
    uint8_t blue[256][256];
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        RGBA p=sprites.art[0][n][y][x];
        blue[y][x]=p.a>220&&p.b>p.r+30&&p.b>p.g+15;
    }
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        if(!blue[y][x])continue;
        int end=1,seeds=0,bottom=y;
        queue[0]=y*256+x;blue[y][x]=0;
        for(int i=0;i<end;i++){
            int a=queue[i]%256,b=queue[i]/256;
            seeds+=mask[b][a];
            if(b>bottom)bottom=b;
            for(int d=0;d<4;d++){
                int u=a+(int[]){-1,1,0,0}[d],v=b+(int[]){0,0,-1,1}[d];
                if((unsigned)u>=256||(unsigned)v>=256||!blue[v][u])continue;
                blue[v][u]=0;queue[end++]=v*256+u;
            }
        }
        if(seeds<3||seeds*16<end||bottom-y>96)continue;
        for(int i=0;i<end;i++)mask[queue[i]/256][queue[i]%256]=1;
    }
}
static int prepare_glass(SDL_Renderer *ren){
    if(glass)return 1;
    SDL_Surface *s=SDL_CreateRGBSurfaceWithFormat(0,MASK_WIDTH,MASK_HEIGHT,32,SDL_PIXELFORMAT_RGBA32);
    if(!s)return 0;
    int u=1,v=1,row=0;
    room_count=0;
    for(int n=124;n<COUNT;n++)if(building(n)){
        uint8_t used[256][256]={0};
        static unsigned short queue[65536];
        // Bridge short vertical breaks in the sampled glazing. Keeping
        // horizontal gaps transparent preserves the dark window frames.
        uint8_t mask[256][256];
        for(int y=0;y<256;y++)for(int x=0;x<256;x++)mask[y][x]=glass_pixel(n,x,y);
        complete_glazing(n,mask,queue);
        for(int x=0;x<256;x++){
            int last=-10;
            for(int y=0;y<256;y++)if(mask[y][x]){
                if(y-last<=4)for(int j=last+1;j<y;j++)mask[j][x]=1;
                mask[y][x]=1;last=y;
            }
        }
        first_room[n]=room_count;
        for(int y=0;y<256;y++)for(int x=0;x<256;x++){
            if(used[y][x]||!mask[y][x])continue;
            int left=x,right=x,top=y,bottom=y,end=1;
            used[y][x]=1;queue[0]=y*256+x;
            for(int i=0;i<end;i++){
                int a=queue[i]%256,b=queue[i]/256;
                if(a<left)left=a;if(a>right)right=a;if(b>bottom)bottom=b;
                for(int j=b-1;j<=b+1;j++)for(int k=a-3;k<=a+3;k++){
                    if((unsigned)j>=256||(unsigned)k>=256||used[j][k]||!mask[j][k])continue;
                    used[j][k]=1;queue[end++]=j*256+k;
                }
            }
            if(end<9)continue;
            // One state per glazed opening. A mullion can separate
            // panes in the mask, but must never split the light switch.
            int w=right-left+1,h=bottom-top+1;
            if(w<3||h<3)continue;
            if(u+w+2>=MASK_WIDTH){u=1;v+=row+2;row=0;}
            if(v+h+2>=MASK_HEIGHT||room_count>=MAX_ROOMS){SDL_FreeSurface(s);return 0;}
            int middle=(left+right)/2,sill=top;
            for(int i=0;i<end;i++){
                int a=queue[i]%256,b=queue[i]/256;
                if(abs(a-middle)<=2&&b>sill)sill=b;
                RGBA *dst=(RGBA*)((uint8_t*)s->pixels+(v+b-top)*s->pitch)+u+a-left;
                // Keep gentle glazing detail. Sunlit reflections in the
                // source should not become pinholes in an illuminated pane.
                int tint=sprites.art[0][n][b][a].g;
                *dst=(RGBA){255,195+tint/4,78+tint/4,255};
            }
            float foot=window_base(n,middle,sill);
            rooms[room_count++]=(Room){left,top,w,h,u,v,foot,middle<128?-1.f:1.f,
                scatter(n*65536u+top*256u+left)};
            u+=w+2;if(h>row)row=h;
        }
        last_room[n]=room_count;
    }
    // A soft ellipse for the short throw from a ground-floor window.
    for(int j=0;j<64;j++)for(int i=0;i<64;i++){
        float x=(i-31.5f)/31.f,y=(j-31.5f)/31.f,t=fmaxf(0,1-x*x-y*y);
        RGBA *p=(RGBA*)((uint8_t*)s->pixels+(MASK_HEIGHT-64+j)*s->pitch);
        p[i]=(RGBA){255,195,102,(unsigned char)(255*t*t)};
    }
    glass=SDL_CreateTextureFromSurface(ren,s);
    SDL_FreeSurface(s);if(!glass)return 0;
    SDL_SetTextureBlendMode(glass,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(glass,SDL_ScaleModeLinear);
    if(trace)fprintf(stderr,"[windows] groups=%d maskHeight=%d\n",room_count,v+row);
    return 1;
}
_Static_assert(BLOCKS <= MR_ART_MASK && MR_ART_BITS*3<=64, "Map address overflow");

// The same local outline drives drawing and picking. Work in a circular
// ground plane before halving the vertical component for the map.
static MRDirectionArrow arrows[2];
int mr_arrow_input(double map_x,double map_y,int *x,int *y){
    if(!mr_houses_enabled||(!arrows[0].ux&&!arrows[0].uy&&!arrows[1].ux&&!arrows[1].uy))return 0;
    if(!mr_train_tool_open())return 0;
    for(int i=0;i<2;i++){
        MRDirectionArrow a=arrows[i];
        if(!a.ux&&!a.uy)continue;
        double dx=map_x-a.x,dy=map_y-a.y;
        double u=dx*a.ux+4*dy*a.uy,v=fabs(2*(dy*a.ux-dx*a.uy));
        if(u< -8||u>9||v>(u< -2?3.5:(9-u)*.58))continue;
        *x=a.target_x;*y=a.target_y;return 1;
    }
    return 0;
}
void mr_houses_configure(uint32_t table){source_table=table;}
void mr_houses_reset(void){
    if(!mr_houses_enabled)return;
    invalidate_terrain();
    memset(arrows,0,sizeof arrows);
    memset(mr_house_buffer,0,2*N*sizeof *mr_house_buffer);
    if(mr_lot_cell)memset(mr_lot_cell,0,2*N*sizeof *mr_lot_cell);
}
static int read_sheet(const char *path,const char *magic,size_t first,size_t count){
    if(first>=COUNT||count>COUNT-first)return 0;
    FILE *f=fopen(path,"rb");
    if(!f)return 0;
    char tag[8];
    int ok=fread(tag,1,8,f)==8&&!memcmp(tag,magic,8)&&
        fread(sprites.proxy+first,sizeof sprites.proxy[0],count,f)==count;
    for(int t=0;t<2&&ok;t++)
        ok=fread(sprites.art[t]+first,sizeof sprites.art[0][0],count,f)==count;
    ok=ok&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    return ok;
}
// Reserve the width of the raised track bed on the adjacent half-column.
// Scale about the opposite side of the diamond, including the night mask.
// Preserve the full ground footprint and use the same silhouette for the
// indexed blitter and the high-resolution renderer.
static void rail_lots(void){
    for(int n=156;n<172;n++){
        int bottom=256;
        while(bottom>0){
            int x=0;
            while(x<256&&!sprites.art[0][n][bottom-1][x].a)x++;
            if(x<256)break;
            bottom--;
        }
        int base=(bottom+7)/8*8-120;
        for(int sides=1;sides<=3;sides++){
            int tile=MR_BASE_TILES+16*(sides-1)+n-156;
            int left=(sides&1)?44:0,right=(sides&2)?44:0;
            int width=256-left-right;
            for(int y=0;y<256;y++)for(int x=0;x<256;x++){
                int sx=(int)floor((x-left+.5)*256/width);
                int sy=base+60+(int)floor((y-base-60+.5)*256/width);
                int ground=(y-base)>=0&&y-base<120&&
                    abs(2*(x/8)-31)+4*abs((y-base)/8-7)<=31;
                for(int t=0;t<2;t++){
                    RGBA p={0};
                    if((unsigned)sx<256&&(unsigned)sy<256)p=sprites.art[t][n][sy][sx];
                    if(ground&&p.a<255){
                        RGBA g=sprites.art[t][0][48+y%22][64+x%128];
                        p=(RGBA){(p.r*p.a+g.r*(255-p.a))/255,(p.g*p.a+g.g*(255-p.a))/255,
                                 (p.b*p.a+g.b*(255-p.a))/255,255};
                    }
                    sprites.art[t][tile][y][x]=p;
                }
            }
            for(int i=0;i<1024;i++){
                unsigned v=6;
                for(int j=0;j<64;j++){
                    RGBA p=sprites.art[0][tile][i/32*8+j/8][i%32*8+j%8];
                    if(p.a!=255){v=7;break;}
                    if(!lawn_texel(p))v=8;
                }
                sprites.proxy[tile][i/2]|=v<<((i&1)?0:4);
                indices[1+tile*1024+i]=v;
            }
        }
    }
}
static unsigned rail_lot_slot(unsigned n,unsigned cell,const uint8_t *map,int turn){
    if(n<156||n>=172||!cell||!map)return n;
    unsigned sides=0;
    for(int i=0;i<4;i++){
        int dir=(1+2*i+8-2*turn)&7;
        int other=mr_next_cell(cell-1,dir);
        if(other<0)continue;
        unsigned ports=mr_track_ports(mr_track_raw(map,other));
        if(ports&(0x11u<<(2*(turn&1))))sides|=i<2?2:1;
    }
    return sides?MR_BASE_TILES+16*(sides-1)+n-156:n;
}
static void park_prepare(void);
static int read_art(void){
    static int loaded;
    if(loaded)return 1;
    if(!read_sheet("work/hochbau/Highrise.bin","ATHIGH02",124,32)||
       !read_sheet("work/wohnhaeuser/Residential.bin","ATHOME02",156,16))return 0;
    gzFile f=gzopen("work/kartenwelt/World.gz","rb");
    if(!f)return 0;
    char tag[8];
    int ok=gzread(f,tag,8)==8&&!memcmp(tag,"ATWORLD2",8)&&
        gzread(f,joins,sizeof joins)==sizeof joins;
    memset(num_caps,0,sizeof num_caps);
    if(ok)for(int tile=0;tile<64;tile++)for(int k=0;k<1024;k++){
        if(joins[tile][k]&&(k%32<8||k%32>=24||k/32<5||k/32>=11||(tile>=8&&tile<32)))
            caps[tile][num_caps[tile]++]=k;
    }
    // Keep the approved high-rise and residential resources intact.
    for(int t=-1;t<2&&ok;t++){
        int stride=t<0?512:256*256*4;
        uint8_t *dst=t<0?(uint8_t*)sprites.proxy:(uint8_t*)sprites.art[t];
        ok=gzread(f,dst,124*stride)==124*stride&&
           gzread(f,dst+172*stride,(MR_BASE_TILES-172)*stride)==(MR_BASE_TILES-172)*stride;
    }
    ok=ok&&gzgetc(f)<0&&gzeof(f);
    if(gzclose(f)!=Z_OK||!ok)return 0;
    for(int k=0;k<MR_BASE_TILES*1024;k++){
        unsigned v=sprites.proxy[k/1024][(k%1024)/2];
        indices[k+1]=(k&1)?v&15:v>>4;
        // White is a fixed QuickDraw UI colour at night. Use the same
        // map proxy as World.gz so it cannot punch holes in a facade.
        if(k/1024>=124&&k/1024<172&&indices[k+1]==12){
            indices[k+1]=14;
            sprites.proxy[k/1024][(k%1024)/2]=v|((k&1)?2:32);
        }
        unsigned alpha=0;
        for(int p=0;p<64;p++){
            int x=k%32*8+p%8,y=k%1024/32*8+p/8;
            unsigned a=sprites.art[0][k/1024][y][x].a;
            if(a!=sprites.art[1][k/1024][y][x].a)return 0;
            alpha+=a;
        }
        if((indices[k+1]==7)!=(mr_vehicle_tile(k/1024)?alpha==0:alpha<64*255))return 0;
        // Isolated lamps outside the runway diamond interrupt the diagonal
        // between two ground tiles. Place them separately on the pavement.
        mr_house_edge[k+1]=indices[k+1]==7&&alpha!=0&&!runway_tile(k/1024);
    }
    // Match the flat grass mat at the outer edge of the two older sets.
    // The exported and embedded building sheets remain byte-identical.
    for(int id=124;id<172;id++)for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        RGBA *p=&sprites.art[0][id][y][x];
        if(p->a==255&&p->r==204&&p->g==204&&p->b==119){
            int u=80+(x%96),v=38+(y%42);
            for(int t=0;t<2;t++)sprites.art[t][id][y][x]=sprites.art[t][0][v][u];
        }
    }
    // Keep the indexed masks for original blits. The HD atlas and the
    // intermediate turn angles must use exactly the same rigid model.
    for(unsigned tile=298;tile<370;tile++){
        MRRailPose pose=mr_rail_pose(tile);
        const unsigned char *p=mr_render_car(tile,&pose);
        if(!p)return 0;
        for(int y=0;y<256;y++)for(int x=0;x<256;x++,p+=4){
            unsigned a=p[3];
            RGBA day={0},night={0};
            if(a>=6){
                day=(RGBA){(p[0]*255+a/2)/a,(p[1]*255+a/2)/a,(p[2]*255+a/2)/a,a};
                MRRailColor c=mr_rail_night(tile,day.r,day.g,day.b);
                night=(RGBA){c.r,c.g,c.b,a};
            }
            sprites.art[0][tile][y][x]=day;
            sprites.art[1][tile][y][x]=night;
        }
    }
    rail_lots();
    for(unsigned k=MR_BASE_TILES*1024;k<BLOCKS;k++)if(indices[k+1]==7){
        for(int j=0;j<64;j++)if(sprites.art[0][k/1024][k/32%32*8+j/8][k%32*8+j%8].a){
            mr_house_edge[k+1]=1;break;
        }
    }
    // The station is drawn separately at the platform edge. Only paint
    // the ground diamond in the modern backing bitmap. An opaque copy of
    // the unshifted roof would otherwise erase rails and cars behind it.
    // Give stacked crates the same flat backing as an empty depot. The
    // stack and the freight car then change on the same display frame,
    // including the part of a tall stack above the ground diamond.
    // Airport structures also need a clean floor. Draw their full alpha
    // silhouettes in depth order rather than clipping to the old lot mask.
    for(int id=252;id<=389;id++)if(mr_station_tile(id)||material_stack(id)||airport_building(id)){
        int base=material_stack(id)?251:0;
        unsigned char *proxy=sprites.proxy[id];
        int end=512;
        while(end&&proxy[end-1]==0x77)end--;
        int offset=(end+15)/16-15; // same bottom anchor as the art packer
        if(offset<0||offset>17)return 0;
        ground_base[id]=offset;
        memset(proxy,0x77,512);
        memcpy(proxy+offset*16,sprites.proxy[base],15*16);
        memset(indices+1+id*1024,7,1024);
        memcpy(indices+1+id*1024+offset*32,indices+1+base*1024,15*32);
        memset(mr_house_edge+1+id*1024,0,1024);
        if(base)continue;
        for(int y=0;y<256;y++)for(int x=0;x<256;x++)
            if(lawn_texel(sprites.art[0][id][y][x]))
                sprites.art[0][id][y][x].a=sprites.art[1][id][y][x].a=0;
    }
    // Depth tests run for every covered pixel during a map copy. Cache
    // the ground classification once per tile after the artwork is final.
    for(unsigned n=0;n<COUNT;n++){
        uint8_t *mask=ground_mask+1+n*1024;
        if((n>=60&&n<92)||mr_station_tile(n)||material_stack(n)||airport_building(n)||n==251)memset(mask,1,1024);
        else if(n>=124)for(int y=0;y<32;y++)for(int x=0;x<32;x++)
            mask[y*32+x]=lawn_texel(sprites.art[0][n][y*8+4][x*8+4]);
    }
    park_prepare();
    // stage_art pads unused blocks. Partially transparent blocks need their
    // original alpha to show the ground between branches.
    for(unsigned n=0;n<COUNT;n++){
        if(mr_vehicle_tile(n))continue;
        for(int y=0;y<32;y++)for(int x=0;x<32;x++){
            unsigned k=1+n*1024+y*32+x;
            if(!mr_house_edge[k])continue;
            for(int j=y-1;j<=y+1;j++)for(int i=x-1;i<=x+1;i++){
                if((unsigned)i<32&&(unsigned)j<32&&indices[1+n*1024+j*32+i]!=7)
                    filtered_edges[n][j]|=UINT32_C(1)<<i;
            }
        }
    }
    find_facades();find_water();
    loaded=1;
    return 1;
}
static void release_terrain(void);
void mr_houses_enable(int on){
    if(!!on==mr_houses_enabled)return;
    trace=getenv("MR_HOUSE_TRACE")!=NULL;
    if(!on){
        mr_map_turn=0;mr_houses_enabled=0;
        release_terrain();
        for(unsigned n=0;n<sizeof brush_textures/sizeof *brush_textures;n++)if(brush_textures[n]){
            SDL_DestroyTexture(brush_textures[n]);brush_textures[n]=NULL;
        }
        for(unsigned n=0;n<COUNT;n++)if(preview_textures[n]){
            SDL_DestroyTexture(preview_textures[n]);preview_textures[n]=NULL;
        }
        for(int i=0;i<4;i++){
            if(atlases[i])SDL_DestroyTexture(atlases[i]);
            atlases[i]=NULL;
        }
        texture=NULL;tex_scale=0;
        for(int i=0;i<8;i++)if(buffers[i]){SDL_DestroyTexture(buffers[i]);buffers[i]=NULL;}
        if(glass)SDL_DestroyTexture(glass);
        glass=NULL;free(mr_lot_cell);mr_lot_cell=visible_cell=NULL;
        free(mr_house_buffer);mr_house_buffer=placed=NULL;
    }else{
        if(!read_art()||!(mr_house_buffer=calloc(2*N,sizeof *mr_house_buffer))){
            fprintf(stderr,"Modern map artwork unavailable, using classic graphics\n");return;
        }
        mr_lot_cell=calloc(2*N,sizeof *mr_lot_cell);
        if(mr_lot_cell)visible_cell=mr_lot_cell+N;
        placed=mr_house_buffer+N;
        seen_count=0;memset(seen,0,sizeof seen);dirty=1;level=requested_level=-1;mr_houses_enabled=1;
    }
    if(trace)fprintf(stderr,"[housing] mode=%s\n",on?"modern":"original");
}
/* Use the address actually selected by the game's tile remapping table.
 * Only the map blitter's source argument is redirected. Resource bytes,
 * game state, construction tools and other picture consumers are untouched. */
uint32_t mr_house_source(uint32_t source,unsigned *slot,unsigned cell){
    if(!source_table)return source;
    uint32_t handle=m68k_r32(source_table),base=handle?m68k_r32(handle):0;
    if(!base||base>=M.memsize||M.memsize-base<(FIRST+MR_BASE_TILES)*512u)return source;
    uint32_t start=base+FIRST*512u;
    if(source<start||source-start>=MR_BASE_TILES*512u||(source-start)%512)return source;
    if(!mr_houses_enabled){
        // Original grass tiles 2 and 3 include the dotted lot outline.
        unsigned tile=(source-start)/512;
        return !mr_lot_boundaries&&(tile==2||tile==3)?source-2*512:source;
    }
    if(!proxy_base){
        proxy_base=mr_alloc(sizeof sprites.proxy);
        if(!proxy_base)return source;
        memcpy(M.mem+proxy_base,sprites.proxy,sizeof sprites.proxy);
        // The guest also animates its own airliner. Only the modern
        // flight controller paints aircraft over the HD map.
        memset(M.mem+proxy_base+247*512,0x77,512);
        memset(mr_house_edge+1+247*1024,0,1024);
        // Keep the guest's unrotated arrows out of both backing stores.
        // They are UI, and their previous positions can outlive a train.
        memset(M.mem+proxy_base+370*512,0x77,16*512);
    }
    *slot=(source-start)/512;
    if(trace&&!seen[*slot]){
        seen[*slot]=1;fprintf(stderr,"[housing] resource=%u seen=%u\n",FIRST+*slot,++seen_count);
    }
    if(*slot>=156&&*slot<172)*slot=rail_lot_slot(*slot,cell,mr_track_map(),mr_map_turn);
    // Retain the resort's atlas ID but clip it to the same slope as
    // neighbouring terrain, including the two shallow reverse views.
    int slope=mr_ski_slope(*slot,mr_map_turn);
    if(slope){
        static int mask[MR_SKI_END-MR_SKI_FIRST];
        int i=*slot-MR_SKI_FIRST;
        if(mask[i]!=slope){
            mask[i]=slope;
            // Keep the occlusion test in sync with the indexed blit.
            memcpy(indices+1+*slot*1024,indices+1+slope*1024,1024);
            memcpy(mr_house_edge+1+*slot*1024,mr_house_edge+1+slope*1024,1024);
        }
        return proxy_base+slope*512;
    }
    return proxy_base+*slot*512;
}
static int detailed_lot(unsigned tile){
    return tile>=MR_BASE_TILES||(tile>=124&&tile<172)||(tile>=188&&tile<238)||(tile>=244&&tile<=246)||
           (tile>=252&&tile<=275)||(tile>=386&&tile<=389);
}
/* A later QuickDraw lawn can cover the bottom of an earlier facade in
 * 1x1 source blocks. Resolve those few rows from the same currently visible
 * atlas column, retaining the native 8x alpha rather than a block edge.
 * Reconstruct only in the destination so clearing a lot leaves no ghosts. */
static void extend_lot(Rect r,int x,int y,int ox,int oy,unsigned address){
    unsigned tile=address/1024,local=address%1024;
    int dx=x+ox,dy=y+oy;
    if(dx<r.left||dx>=r.right||dy>=r.bottom||dy+7<r.top)return;
    for(int j=1;j<=7&&local+32*j<1024&&y+j<QD_MAX_H;j++){
        unsigned code=address+32*j+1;
        if(indices[code]==7&&!mr_house_edge[code])break;
        unsigned active=(mr_house_buffer[(y+j)*STRIDE+x]&MR_ART_MASK)-1;
        unsigned under=active/1024;
        if(under==tile||under>=COUNT)break;
        // Modern grass is quantized to original palette entries 6 and
        // 10. Identify the lawn of track cells by their ballast mask.
        int grass=indices[active+1]==6||indices[active+1]==10;
        int field=under>=172&&under<188&&tile<172;
        int plain_lawn=under<96||(under>=394&&under<MR_BASE_TILES);
        if(detailed_lot(under)){
            // Preserve a neighbouring bush only over bare ground, never
            // over another tree or park object.
            RGBA p=sprites.art[0][under][(active%1024/32)*8+4][(active%32)*8+4];
            // Bare grass uses a fixed chroma with luminance noise. Other
            // lots (including platforms) may also supply this foreground.
            plain_lawn=p.a==255&&p.g==p.r+24&&p.g>p.b+78&&p.g<p.b+102;
            if(plain_lawn)grass=1;
        }
        if(!field&&!(plain_lawn&&grass))break;
        if(under>=60&&under<96&&joins[under-60][active%1024])break;
        if(dy+j<r.top)continue;
        if(dy+j>=r.bottom)break;
        uint64_t *at=placed+(dy+j)*STRIDE+dx;
        if((*at&MR_ART_MASK)!=active+1)break;
        *at=(UINT64_C(1)<<60)|((*at&((UINT64_C(1)<<40)-1))<<MR_ART_BITS)|code;
    }
}
static void connect_rails(Rect r,int ox,int oy){
    int l=r.left-ox-16,t=r.top-oy-16,b=r.bottom-oy+16,right=r.right-ox+16;
    if(l<0)l=0;if(t<0)t=0;if(b>QD_MAX_H)b=QD_MAX_H;if(right>STRIDE)right=STRIDE;
    for(int y=t;y<b;y++)for(int x=l;x<right;x++){
        uint64_t address=mr_house_buffer[y*STRIDE+x];
        if(!address)continue;
        unsigned a=(address&MR_ART_MASK)-1;
        if(mr_vehicle_tile(a/1024))a=((address>>MR_ART_BITS)&MR_ART_MASK)-1;
        unsigned n=a/1024;
        if(n<60||n>=COUNT)continue;
        if(n>=124&&!mr_station_tile(n)&&detailed_lot(n)){
            // A facade can only extend across a boundary between tiles.
            // Most pixels inside a sprite have the same tile below them.
            if(y+1<QD_MAX_H&&((mr_house_buffer[(y+1)*STRIDE+x]&MR_ART_MASK)-1)/1024!=n)
                extend_lot(r,x,y,ox,oy,a);
            continue;
        }
        if((a&1023)!=(7*32+16)||a/1024<60||a/1024>=124)continue;
        unsigned tile=a/1024-60;
        for(unsigned j=0;j<num_caps[tile];j++){
            int local=caps[tile][j],dx=x+ox-16+local%32,dy=y+oy-7+local/32;
            if(dx<r.left||dx>=r.right||dy<r.top||dy>=r.bottom)continue;
            uint64_t *at=placed+dy*STRIDE+dx;
            unsigned old=(*at&MR_ART_MASK)-1,base=old/1024;
            if(base>=COUNT)continue;
            // Keep the train in the top layer. Its old pixels are removed
            // during interpolation, revealing the same bed as on empty track.
            int vehicle=mr_vehicle_tile(base);
            if(vehicle){
                old=((*at>>MR_ART_BITS)&MR_ART_MASK)-1;base=old/1024;
                if(base>=COUNT||mr_vehicle_tile(base))continue;
            }
            // A river end can meet a tree on the near bank. Its crown
            // already covers the water in the map blit. Reapplying that
            // end would cut the crown and evict the ground from the stack.
            if(tile>=36&&base>=188&&base<198&&
               !lawn_texel(sprites.art[0][base][old/32%32*8+4][old%32*8+4]))continue;
            int inner=local%32>=8&&local%32<24&&local/32>=5&&local/32<11;
            if(inner&&(base<60||base>=68))continue;
            int bend_join=0;
            if(base>=60&&base<124){
                // The diagonal straight bleeds past its last sleeper.
                // Keep the curve up to the shared tangent, in either
                // draw order. Only take over the connected neighbour.
                int bx=local%32-(int)(old%32),by=local/32-(int)(old%1024/32);
                // Source origins include sprite headroom. Compare ground anchors
                // instead, or a 16-row curve misses a 15-row straight by one row.
                int head=mr_track_height(tile+60)-15;
                by+=mr_track_height(base)-15-head;
                bend_join=tile>=8&&tile<32&&base>=60&&base<68&&
                    abs(bx)==16&&abs(by)==8&&(base-60)%4==(bx*by>0?1:3)&&
                    (local%32-15.5)*bx+4*(local/32-7.-head)*by<=256;
                if(!bend_join&&(inner||joins[base-60][old%1024]))continue;
            }else if(base>=MR_BASE_TILES||(base>=124&&base<172)){
                if(indices[old+1]!=6||!lawn_texel(sprites.art[0][base][old/32%32*8+4][old%32*8+4]))continue;
            }else if(base>=124&&!(base>=172&&base<212)&&base<394&&
                     !mr_station_tile(base)&&indices[old+1]!=6)continue;
            // A station contributes only lawn here. Its deck and buildings
            // are projected separately, after the entire track bed.
            unsigned code=1+(tile+60)*1024+local;
            // Never push a duplicate cap over an alpha edge. All three
            // slots may already be needed for the foreground and ground.
            if(((*at>>MR_ART_BITS)&MR_ART_MASK)==code){
                // The diagonal's overhang can already be sitting on top
                // of this bend. Swap the two layers at the tangent instead
                // of leaving the end of the straight across both rails.
                if(bend_join&&!vehicle)
                    *at=(UINT64_C(1)<<60)|(*at&((uint64_t)MR_ART_MASK<<(2*MR_ART_BITS)))|
                        ((uint64_t)(old+1)<<MR_ART_BITS)|code;
                continue;
            }
            if(vehicle){
                *at=(*at&MR_ART_MASK)|((uint64_t)code<<MR_ART_BITS)|((uint64_t)(old+1)<<(2*MR_ART_BITS));
                continue;
            }
            *at=(UINT64_C(1)<<60)|((*at&((UINT64_C(1)<<40)-1))<<MR_ART_BITS)|code;
        }
    }
}
// A transparent QuickDraw block can contain a roof, foliage, a ride or
// other scenery. Recover native coverage underneath any train sprite.
int mr_foreground_mask(unsigned pos,uint8_t alpha[8][8]){
    if(!placed||pos>=N)return 0;
    uint64_t stack=placed[pos];
    while(stack){
        unsigned code=stack&MR_ART_MASK;
        if(!code||code>BLOCKS)return 0;
        unsigned n=(code-1)/1024;
        if(n>=124&&!mr_vehicle_tile(n)&&mr_house_edge[code]){
            unsigned x=(code-1)%32*8,y=(code-1)/32%32*8;
            for(int j=0;j<8;j++)for(int i=0;i<8;i++)
                alpha[j][i]=sprites.art[0][n][y+j][x+i].a;
            return 1;
        }
        if(!mr_vehicle_tile(n)&&indices[code]!=7)break;
        stack>>=MR_ART_BITS;
    }
    return 0;
}

// Use the displayed layer for depth, including restored ballast below a
// moving car. The original drawing order also assigns depth to flat lawns.
int mr_ground_at(unsigned pos){
    if(!placed||pos>=N)return 0;
    uint64_t stack=placed[pos];
    unsigned a=(stack&MR_ART_MASK)-1;
    while(mr_vehicle_tile(a/1024)){
        stack>>=MR_ART_BITS;a=(stack&MR_ART_MASK)-1;
    }
    return a<BLOCKS&&ground_mask[a+1];
}
#ifdef __APPLE__
typedef struct { Rect area; int ox,oy; } RailJoin;
static void connect_rail_columns(void *context,size_t index){
    const RailJoin *job=context;
    Rect part=job->area;
    part.left+=(int)index*256;
    part.right=SDL_min(part.left+256,part.right);
    // Each column range writes only its own destination. The read-only
    // source includes the neighbouring 16 pixels used by rail end caps.
    connect_rails(part,job->ox,job->oy);
}
#endif
static void check_terrain_changes(Rect part);
void mr_houses_copy(Rect r,int ox,int oy,int direct){
    for(int y=r.top;y<r.bottom;y++){
        int sy=y-oy;
        uint64_t *row=placed+y*STRIDE;
        int left=r.left>ox?r.left:ox,right=r.right<ox+STRIDE?r.right:ox+STRIDE;
        if(!direct||sy<0||sy>=QD_MAX_H||right<=left){
            memset(row+r.left,0,(r.right-r.left)*sizeof *row);continue;
        }
        memset(row+r.left,0,(left-r.left)*sizeof *row);
        memcpy(row+left,mr_house_buffer+sy*STRIDE+(left-ox),(right-left)*sizeof *row);
        if(visible_cell)memcpy(visible_cell+y*STRIDE+left,mr_lot_cell+sy*STRIDE+left-ox,
                               (right-left)*sizeof *visible_cell);
        memset(row+right,0,(r.right-right)*sizeof *row);
    }
    if(direct){
#ifdef __APPLE__
        int width=r.right-r.left;
        if(width>=512&&width*(r.bottom-r.top)>=262144){
            RailJoin job={r,ox,oy};
            dispatch_apply_f((width+255)/256,DISPATCH_APPLY_AUTO,&job,connect_rail_columns);
        }else
#endif
        {
            connect_rails(r,ox,oy);
        }
        check_terrain_changes(r);
    }else invalidate_terrain();
}
static unsigned mix(unsigned a,unsigned b,int t){return (a*(255-t)+b*t+127)/255;}
int mr_rail_light_level(void){return level>48?(level-48)*255/207:0;}
void mr_houses_palette(const uint32_t colors[16]){
    memcpy(palette,colors,sizeof palette);
    // Follow the active map palette, including dawn/dusk and paused time.
    // 6 is the original ground color (red channel 204 by day, 85 at night).
    int t=(204-(int)((colors[6]>>16)&255))*255/119;
    if(t<0)t=0;if(t>255)t=255;
    // Window illumination follows the separate light ramp of index 13.
    int light=((int)((colors[13]>>16)&255)-68)*255/187;
    if(light<0)light=0;if(light>255)light=255;
    if(requested_level==t&&requested_lamps==light)return;
    if(light>0&&requested_lamps<=0){dusk_ms=mr_scene_ticks();night_number++;}
    requested_level=t;
    requested_lamps=light;
    if(trace)fprintf(stderr,"[housing] hour=%d light=%d lamps=%d ground=%06x glass=%06x\n",mr_game_hour(),t,light,colors[6]&0xffffff,colors[13]&0xffffff);
}
/* Upload one filtered atlas when the light or the output scale changes.
 * The CPU never expands the full map to 8x. A one-texel guard isolates
 * adjacent lots when sampling right at a tile edge. */
// Native intermediate poses use the same material colours as the atlas.
static uint32_t curve_pixels[256][256];
void mr_color_curve(const unsigned char *pixels,unsigned tile,uint32_t *output,int stride,int size){
    for(int y=0;y<size;y++)for(int x=0;x<size;x++,pixels+=4){
        uint32_t *dst=output+y*stride+x;
        unsigned a=pixels[3];
        if(a<6){*dst=0;continue;}
        unsigned r=pixels[0],g=pixels[1],b=pixels[2];
        if(a!=255){
            r=(r*255+a/2)/a;
            g=(g*255+a/2)/a;
            b=(b*255+a/2)/a;
        }
        if(!level&&!lamps){
            *dst=a<<24|r<<16|g<<8|b;
            continue;
        }
        MRRailColor c=mr_rail_night(tile,r,g,b);
        int t=c.glass?lamps:level;
        *dst=a<<24|mix(r,c.r,t)<<16|mix(g,c.g,t)<<8|mix(b,c.b,t);
    }
}
uint32_t *mr_set_curve_pixels(const unsigned char *pixels,unsigned tile){
    mr_color_curve(pixels,tile,&curve_pixels[0][0],256,256);
    return &curve_pixels[0][0];
}
static inline uint32_t vehicle_texel(unsigned slot,int x,int y){
    if((unsigned)x>=256||(unsigned)y>=256)return 0;
    if(slot==COUNT)return curve_pixels[y][x];
    RGBA a=sprites.art[0][slot][y][x],b=sprites.art[1][slot][y][x];
    if(!a.a)return 0;
    int amount=b.r==255?lamps:level;
    return (uint32_t)a.a<<24|mix(a.r,b.r,amount)<<16|mix(a.g,b.g,amount)<<8|mix(a.b,b.b,amount);
}
uint32_t mr_train_art(unsigned slot,double x,double y){
    // Filter in premultiplied space at the interpolated sub-pixel position.
    if(slot>COUNT||level<0)return 0;
    x=x*8-.5;y=y*8-.5;
    int u=(int)floor(x),v=(int)floor(y);
    double a=0,r=0,g=0,b=0;
    for(int j=0;j<=1;j++)for(int i=0;i<=1;i++){
        uint32_t c=vehicle_texel(slot,u+i,v+j);
        double w=(c>>24)*(i?x-u:1-x+u)*(j?y-v:1-y+v);
        a+=w;r+=w*((c>>16)&255);g+=w*((c>>8)&255);b+=w*(c&255);
    }
    if(a<.5)return 0;
    return (uint32_t)(a+.5)<<24|(uint32_t)(r/a+.5)<<16|(uint32_t)(g/a+.5)<<8|(uint32_t)(b/a+.5);
}
/* The two fountains share a basin, mirrored in the second tile. Animate
 * only the 8x8 source-pixel region containing the jets. The existing
 * depth/alpha compositor clips it against buildings and moving trains. */
static void spray(RGBA a[64][64],float x,float y,float radius,float strength){
    int x0=fmaxf(0,x-radius),y0=fmaxf(0,y-radius);
    for(int j=y0;j<64&&j<=y+radius;j++)for(int i=x0;i<64&&i<=x+radius;i++){
        float dx=i+.5f-x,dy=j+.5f-y,t=1-(dx*dx+dy*dy)/(radius*radius);
        if(t<=0)continue;
        RGBA *p=&a[j][i];
        int k=(int)(strength*t);
        p->r=mix(p->r,244-level*119/255,k);
        p->g=mix(p->g,252-level*86/255,k);
        p->b=mix(p->b,255-level*42/255,k);
    }
}
// Each scale owns its texture and its own residency map. A zoom round
// trip can reuse the previous upload unless the lighting has changed.
static unsigned char resident[4][COUNT];
static unsigned char *current_art;
static int atlas_light[4], atlas_lamps[4];
static void fountains(int scale,int refresh,uint32_t now){
    static uint32_t last;
    if(!refresh&&now-last<32)return;
    last=now;
    int pitch=32*scale+2,step=8/scale;
    for(int n=200;n<=202;n+=2){
        if(!current_art[n])continue;
        RGBA a[64][64],out[64][64];
        for(int y=0;y<64;y++)for(int x=0;x<64;x++){
            RGBA p=sprites.art[0][n][y+8][x+96],q=sprites.art[1][n][y+8][x+96];
            a[y][x]=(RGBA){mix(p.r,q.r,level),mix(p.g,q.g,level),mix(p.b,q.b,level),255};
        }
        float t=(now%600000)*.001f+(n-200)*.27f,cx=n==200?33.5f:30.5f;
        for(int jet=0;jet<7;jet++){
            float angle=jet*6.2831853f/7,dx=cosf(angle),dy=sinf(angle);
            float reach=17+1.25f*sinf(t*3+angle),height=29+3.1f*sinf(t*4+angle);
            // Ballistic arcs and individual drops follow the same trajectory.
            for(int j=0;j<42;j++){
                float s=fmodf((t*1.35f+j/42.f),1.f);
                float dist=reach*s;
                float px=cx+dx*dist,py=28+(18+dy*5)*s-height*s*(1-s)*2.65f;
                float glint=0.5f+0.5f*cosf(j*2.7f);
                spray(a,px,py,1.22f+.38f*glint,62+119*glint);
            }
            float phase=fmodf(t*1.6f+jet*.439f,1.f);
            float px=cx+dx*reach,py=46+dy*5;
            for(int j=0;j<18;j++){
                float phi=j*6.2831853f/18;
                spray(a,px+phase*4*cosf(phi),py+phase*1.4f*sinf(phi),1.25f,140*(1-phase));
            }
            spray(a,px+3*phase-1.5f,py-10*phase*(1-phase),1.6f,195);
        }
        for(int y=0;y<64;y+=step)for(int x=0;x<64;x+=step){
            unsigned r=0,g=0,b=0,d=step*step;
            for(int j=y;j<y+step;j++)for(int i=x;i<x+step;i++){
                RGBA p=a[j][i];r+=p.r;g+=p.g;b+=p.b;
            }
            out[y/step][x/step]=(RGBA){r/d,g/d,b/d,255};
        }
        SDL_Rect area={n%COLS*pitch+1+12*scale,n/COLS*pitch+1+scale,8*scale,8*scale};
        SDL_UpdateTexture(texture,&area,out,sizeof out[0]);
    }
}
static uint8_t open_water[COUNT][1024];
static void find_water(void){
    for(int n=0;n<COUNT;n++){
        if(!((n>=28&&n<60)||(n>=96&&n<124)||n==198||n==199||(n>=206&&n<=209)))continue;
        for(int y=1;y<31;y++)for(int x=2;x<30;x++){
            int clear=1;
            for(int j=-4;j<=4&&clear;j+=4)for(int i=-13;i<=13;i+=3){
                RGBA p=sprites.art[0][n][y*8+4+j][x*8+4+i];
                if(p.a!=255||p.b<p.r+31||p.g<p.r+13||p.b<p.g+6){clear=0;break;}
            }
            open_water[n][32*y+x]=clear;
        }
    }
}
static int water_batch,water_total;
typedef struct {short x,y;unsigned seed;} WaterMark;
static WaterMark highlights[N/10],swimmers[1024];
static SDL_Vertex wave[6144];
static void flush_water(SDL_Renderer *ren){
    if(water_batch)mr_map_geometry(ren,NULL,wave,water_batch,NULL,0);
    water_batch=0;
}
/* One small swimming bird on occasional open-water cells. Pose, orbit
 * and wake use the same projected forward vector. No random choices
 * in screen space, and no effect on simulation state or save files. */
typedef struct { SDL_Renderer *ren;float x,y,sx,sy,ux,uy; } Swim;
static int duck_count;
static float water_opacity=1;
static SDL_Color water_colour(unsigned rgb,int a){
    return (SDL_Color){((rgb>>16)&255)*(255-level*162/255)/255,
                       ((rgb>>8)&255)*(255-level*139/255)/255,
                       (rgb&255)*(255-level*90/255)/255,a};
}
static SDL_FPoint duck_point(const Swim *d,float f,float side,float height){
    return (SDL_FPoint){(d->x+d->ux*f-d->uy*side)*d->sx,
                         (d->y+.5f*(d->uy*f+d->ux*side)-height)*d->sy};
}
static void duck_oval(const Swim *d,float f,float side,float z,float a,float b,float h,unsigned rgb,int alpha){
    // Project the ellipsoid to an ellipse. Its major axis follows the
    // body as the bird turns from a side view to a head-on view.
    if(water_batch+36>6144)flush_water(d->ren);
    SDL_Color c=water_colour(rgb,alpha*water_opacity);
    SDL_FPoint ctr=duck_point(d,f,side,z);
    float r=hypotf(a*d->ux,b*d->uy);
    float slope=(a*a-b*b)*d->ux*d->uy*.5f/r;
    float ry=hypotf(.5f*a*b/r,h);
    static const float circle[13]={1,.8660254f,.5f,0,-.5f,-.8660254f,-1,-.8660254f,-.5f,0,.5f,.8660254f,1};
    SDL_FPoint prev={ctr.x+r*d->sx,ctr.y+slope*d->sy};
    for(int i=1;i<=12;i++){
        SDL_FPoint next={ctr.x+r*circle[i]*d->sx,ctr.y+(slope*circle[i]+ry*circle[(i+9)%12])*d->sy};
        wave[water_batch++]=(SDL_Vertex){ctr,c,{0,0}};
        wave[water_batch++]=(SDL_Vertex){prev,c,{0,0}};
        wave[water_batch++]=(SDL_Vertex){next,c,{0,0}};prev=next;
    }
}
#include "pasture.inc"
static void duck_head(const Swim *d,int hen,float bob){
    float z=1.42f+bob;
    if(d->uy<0)duck_oval(d,1.88f,0,z-.17f,.49f,.24f,.06f,0xec9929,255);
    duck_oval(d,1.06f,0,.91f,.38f,.37f,.46f,hen?0xb0824d:0xf7eed4,255);
    duck_oval(d,1.19f,0,z,.58f,.52f,.51f,hen?0x935729:0x063e38,255);
    duck_oval(d,1.17f,0,z+.19f,.46f,.43f,.27f,hen?0xc38c51:0x117252,255);
    duck_oval(d,1.11f,0,z+.36f,.25f,.31f,.10f,hen?0xf0c48a:0x3baa74,220);
    if(d->uy>=0||fabsf(d->ux)>.53f){
        duck_oval(d,1.87f,0,z-.16f,.48f,.265f,.091f,0xd58411,255);
        duck_oval(d,1.9f,0,z-.086f,.4f,.21f,.04f,0xffcb45,255);
    }
    for(int s=-1;s<=1;s+=2)if(d->ux*s>-.25f){
        duck_oval(d,1.43f,s*.385f,z+.066f,.12f,.09f,.116f,0x101822,255);
        duck_oval(d,1.46f,s*.39f,z+.114f,.041f,.04f,.04f,0xfff1bc,255);
    }
}
static void swim(SDL_Renderer *ren,const SDL_Rect *view,int ox,int oy,unsigned cell,unsigned tile,float dx,float dy,double seconds){
    unsigned key=scatter(cell+713u);
    int pond=tile!=48;
    if(!cell||(!pond&&key%29))return;
    float fade=1;
    if(pond){
        double visit=fmod(seconds+key%107,107.);
        fade=ease(visit/2)*ease((38-visit)/2);
        if(fade<=0)return;
    }
    double t=seconds*(.153+.058*((key>>16)&255)/255.)+key%251;
    double a=t+.12*sin(t*3),u=6.9*cos(a),v=4.5*sin(a),fx=-6.9*sin(a),fy=4.5*cos(a);
    // Tiny landscaped ponds are fixed illustrations. Keep each orbit
    // inside its actual pool, even when the map is rotated.
    if(pond){
        float cx=tile==198?12.4f:tile==206?19.1f:tile==207?13.5f:tile==208?12.9f:18.5f;
        float cy=tile==198?13.8f:(tile&1?7.3f:11.0f);
        double slope=tile==198||tile==208||tile==207?.49:-.49;
        u=1.98*cos(a);v=1.24*sin(a)+u*slope;
        fx=-1.98*sin(a);fy=1.24*cos(a)+fx*slope;
        u+=cx-16;v+=2*(cy-7.5);
    }
    for(int k=0;!pond&&k<mr_map_turn;k++){
        double q=u;u=-v;v=q;q=fx;fx=-fy;fy=q;
    }
    float len=hypot(fx,fy);
    Swim d={ren,ox+16+u,oy+7.5+v*.5,dx,dy,fx/len,fy/len};
    // Do not float over a foreground object or spill across the shore.
    for(int y=-2;y<=1;y++)for(int x=-2;x<=2;x++){
        int i=(int)floorf(d.x)+x,j=(int)floorf(d.y)+y;
        if(i<0||j<0||i>=view->w||j>=view->h)return;
        unsigned address=(placed[(j+view->y)*STRIDE+view->x+i]&MR_ART_MASK)-1;
        if(address/1024!=tile)return;
    }
    if(trace&&duck_count==0)fprintf(stderr,"[duck] cell=%u xy=%.2f,%.2f heading=%.2f,%.2f\n",cell,d.x,d.y,d.ux,d.uy);
    if(pond){pond_ducks++;water_opacity=fade;}
    duck_count++;
    float bob=.067f*sinf(seconds*3.1+key%23);
    int hen=key&1;
    for(int s=-1;s<=1;s+=2)for(int j=0;j<3;j++){
        float age=fmod(seconds*1.1+j,3.);
        duck_oval(&d,-.58f-age*1.07f,s*(.79f+.37f*age),0,.65f,.14f,.035f,
                  0xd7faff,(int)(130-42*age));
    }
    duck_oval(&d,-.15f,0,-.13f,1.93f,1.12f,0,0x103850,108);
    duck_oval(&d,-.13f,0,0,1.66f,1.09f,0,0xc0e5eb,131);
    if(d.uy<0)duck_head(&d,hen,bob);
    duck_oval(&d,-1.31f,0,.48f,.68f,.53f,.12f,0x292a30,255);
    duck_oval(&d,0,0,.41f,1.49f,.98f,.54f,hen?0x9d693a:0xbbc5c6,255);
    duck_oval(&d,.87f,0,.55f,.60f,.84f,.47f,hen?0xc79150:0x7b4026,255);
    duck_oval(&d,-.33f,0,.71f,1.15f,.84f,.31f,hen?0x6d482b:0x676863,255);
    duck_oval(&d,-.27f,0,.84f,1.03f,.71f,.22f,hen?0xb9864e:0xb5b0a1,255);
    for(int s=-1;s<=1;s+=2)if(d.ux*s>-.12f){
        duck_oval(&d,-.56f,s*.69f,.64f,.57f,.14f,.09f,0xf6e6c6,250);
        duck_oval(&d,-.59f,s*.7f,.73f,.48f,.12f,.08f,0x28448d,255);
    }
    if(d.uy>=0)duck_head(&d,hen,bob);
    water_opacity=1;
}
static void surface_ripple(SDL_Renderer *ren,int x,int y,float dx,float dy,unsigned seed,float seconds){
    // Gently drifting, tapered highlights on a stationary shoreline.
    float p=seconds*(.97f+.000014f*(seed&65535))+(seed>>16)*.00096f;
    float s=sinf(p);
    if(s<-.52f)return;
    float px=(x+.5f+.41f*cosf(p*.7f))*dx,py=(y+.45f+.21f*s)*dy;
    float w=(.72f+.47f*s)*dx,h=fmaxf(.61f,dy*.145f);
    SDL_Color c={202,242,255,(Uint8)((s+.52f)*(55-32*level/255))};
    SDL_Color fade={196,237,251,0};
    if(water_batch+12>6144)flush_water(ren);
    SDL_FPoint point[]={{px-w,py},{px,py-h},{px+w,py},{px,py+h}};
    for(int i=0;i<4;i++){
        wave[water_batch++]=(SDL_Vertex){{px,py},c,{0,0}};
        wave[water_batch++]=(SDL_Vertex){point[i],fade,{0,0}};
        wave[water_batch++]=(SDL_Vertex){point[(i+1)%4],fade,{0,0}};
    }
    water_total++;
}

// Stage a bounded group of independent tiles on CPU workers. The SDL
// renderer and all texture operations stay on the main thread.
#include "park_rides.inc"
#include "ski_area.inc"
enum { STAGING_TILES=16 };
typedef struct {int n[STAGING_TILES],scale,premultiplied;uint32_t now;} AtlasWork;
static RGBA staging[STAGING_TILES][258*258];
static inline RGBA shade_texel(RGBA day,RGBA night,int unlit_glass){
    // Leave the glazing dark until its separate window mask is drawn.
    if(unlit_glass&&night.r==255&&night.g>147)
        night=(RGBA){day.r*28/100+4,day.g*35/100+5,day.b*47/100+13,day.a};
    int t=night.r==255?lamps:level;
    return (RGBA){mix(day.r,night.r,t),mix(day.g,night.g,t),mix(day.b,night.b,t),day.a};
}
static void stage_art(void *ctx,size_t index){
    const AtlasWork *job=ctx;
    int n=job->n[index],premultiplied=job->premultiplied,scale=job->scale;
    int step=8/scale,tile=32*scale,pitch=tile+2,bytes=pitch*4;
    ParkFrame ride=park_animated(n)?park_paint(n,job->now):
                   mr_ski_slope(n,mr_map_turn)?ski_paint(n,job->now):NULL;
    int unlit_glass=glass&&building(n);
    RGBA *base=staging[index];
    RGBA *start=(RGBA*)base+bytes/4+1;
    for(int y=0;y<tile;y++){
        RGBA *row=start+y*(bytes/4);
        for(int x=0;x<tile;x++){
            // At native resolution there is no box filter. Most texels
            // are opaque, so these can be written without accumulating
            // or dividing three colour channels by their own alpha.
            if(step==1&&!ride){
                RGBA d=sprites.art[0][n][y][x];
                if(!d.a){row[x]=(RGBA){0};continue;}
                RGBA p=shade_texel(d,sprites.art[1][n][y][x],unlit_glass);
                if(premultiplied&&d.a!=255){
                    p.r=p.r*d.a/255;
                    p.g=p.g*d.a/255;
                    p.b=p.b*d.a/255;
                }
                row[x]=p;
                continue;
            }
            unsigned r=0,g=0,b=0,a=0;
            for(int j=0;j<step;j++)for(int i=0;i<step;i++){
                if(ride){
                    RGBA p=ride[y*step+j][x*step+i];
                    r+=p.r*p.a;g+=p.g*p.a;b+=p.b*p.a;a+=p.a;
                    continue;
                }
                RGBA d=sprites.art[0][n][y*step+j][x*step+i];
                if(!d.a)continue;
                RGBA p=shade_texel(d,sprites.art[1][n][y*step+j][x*step+i],unlit_glass);
                r+=p.r*p.a;g+=p.g*p.a;b+=p.b*p.a;a+=p.a;
            }
            unsigned divisor=premultiplied?(unsigned)(step*step*255):a;
            row[x]=a?(RGBA){r/divisor,g/divisor,b/divisor,(a+step*step/2)/(step*step)}:(RGBA){0};
        }
        row[-1]=row[0];row[tile]=row[tile-1];
    }
    /* Opaque ground cells abut transparent stair steps within the
     * same atlas tile. Linear filtering must not pick up the old
     * indexed day palette beneath them when the map is dark. Fill
     * only unused texels that the map never draws on their own. */
    if(!mr_vehicle_tile(n)&&!mr_station_tile(n)){
        int stride=bytes/4;
        for(int y=0;y<tile;y++)for(int x=0;x<tile;x++){
            RGBA *dst=start+y*stride+x;
            if(dst->a)continue;
            int block=1+n*1024+y/scale*32+x/scale;
            if(indices[block]!=7||mr_house_edge[block])continue;
            for(int j=-1;j<=1&&!dst->a;j++)for(int i=-1;i<=1;i++){
                if(x+i<0||x+i>=tile||y+j<0||y+j>=tile)continue;
                int adjacent=1+n*1024+(y+j)/scale*32+(x+i)/scale;
                if(indices[adjacent]!=7&&dst[j*stride+i].a==255){*dst=dst[j*stride+i];break;}
            }
        }
        for(int y=0;y<tile;y++){
            RGBA *row=start+y*stride;row[-1]=row[0];row[tile]=row[tile-1];
        }
    }
    memcpy(start-bytes/4-1,start-1,pitch*4);
    memcpy(start+tile*(bytes/4)-1,start+(tile-1)*(bytes/4)-1,pitch*4);
}
#include "material_yards.inc"
static void collect_tiles(unsigned char *need,uint64_t stack){
    stack&=(UINT64_C(1)<<60)-1;
    for(;stack;stack>>=MR_ART_BITS){
        unsigned n=((stack&MR_ART_MASK)-1)/1024;
        if(n<COUNT)need[n]=1;
    }
}
// Upload a group of independent tiles. Staging runs on CPU workers;
// the SDL renderer is only accessed by the presentation thread.
static int upload_tiles(AtlasWork *work,int used){
    int pitch=32*work->scale+2;
#ifdef __APPLE__
    dispatch_apply_f(used,DISPATCH_APPLY_AUTO,work,stage_art);
#else
    for(int j=0;j<used;j++)stage_art(work,j);
#endif
    for(int j=0;j<used;j++){
        int n=work->n[j];
        SDL_Rect area={(n%COLS)*pitch,(n/COLS)*pitch,pitch,pitch};
        if(SDL_UpdateTexture(texture,&area,staging[j],pitch*4))return 0;
        current_art[n]=1;
    }
    return 1;
}
enum { ATLAS_FAILED, ATLAS_READY, ATLAS_UPDATING };
static int prepare_atlas(SDL_Renderer *ren,int scale,const SDL_Rect *view,
                         const unsigned char *refresh_tiles,int limit){
    int tile=32*scale,pitch=tile+2;
    int index=scale==8?3:scale==4?2:scale==2?1:0;
    if(!atlases[index]){
        SDL_Texture *t=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,COLS*pitch,ROWS*pitch);
        if(!t)return 0;
        SDL_BlendMode blend=SDL_ComposeCustomBlendMode(
            SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD,
            SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD);
        atlas_premultiplied[index]=SDL_SetTextureBlendMode(t,blend)==0;
        if(!atlas_premultiplied[index])SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t,SDL_ScaleModeLinear);
        atlases[index]=t;
        memset(resident[index],0,COUNT);
    }
    int first_use = texture != atlases[index];
    texture=atlases[index];
    tex_scale=scale;
    current_art=resident[index];
    if (atlas_light[index] != level || atlas_lamps[index] != lamps) {
        // Old colours are still usable by live vehicles while the next
        // lighting pass uploads only a few sprites per display interval.
        for(int i=0;i<COUNT;i++)if(current_art[i])current_art[i]=2;
        atlas_light[index]=level;
        atlas_lamps[index]=lamps;
    }
    int premultiplied=atlas_premultiplied[index];
    // Light changes invalidate colours, not the set of occupied texels.
    // Upload each visible type once, before the first draw using the atlas.
    if (dirty || first_use) {
        // Animated tiles use the current scene time, even on a cached scale.
        for(int i=PARK_FIRST;i<=PARK_LAST;i++) if(park_animated(i)) current_art[i]=0;
        for(int i=MR_SKI_FIRST;i<MR_SKI_END;i++) current_art[i]=0;
    }
    unsigned char need[COUNT]={1,1};need[184]=need[251]=1;
    // The old stock may have disappeared from the map during braking.
    for(int i=276;i<=283;i++)need[i]=1;
    // On the first upload include a margin around the camera, so a pan
    // or an approaching train can use tiles already in the GPU atlas.
    int margin=first_use?64:0;
    int x0=SDL_max(0,view->x-margin), x1=SDL_min(QD_W,view->x+view->w+margin);
    int y0=SDL_max(0,view->y-margin), y1=SDL_min(QD_H,view->y+view->h+margin);
    if(refresh_tiles)for(int n=0;n<COUNT;n++)need[n]|=refresh_tiles[n];
    for(int y=y0;!refresh_tiles&&y<y1;y++){
        const uint64_t *row=placed+y*STRIDE;
        for(int x=x0;x<x1;x++) collect_tiles(need,row[x]);
    }
    // A consist can enter a bend or change its cargo before the next
    // tile blit. Include every orientation for the visible rolling stock.
    if(first_use && mr_train_motion_enabled){
        for(int i=298;i<370;i+=12){
            int visible=0;
            for(int j=0;j<12;j++) visible|=need[i+j];
            if(visible || i>=346) memset(need+i,1,12);
        }
    }
    AtlasWork work={.scale=scale,.premultiplied=premultiplied,.now=(uint32_t)mr_scene_ticks()};
    static uint32_t last_ride[PARK_LAST-PARK_FIRST+1];
    for(int n=PARK_FIRST;n<=PARK_LAST;n++)if(need[n]&&park_animated(n)){
        uint32_t *last=&last_ride[n-PARK_FIRST];
        if(!current_art[n]||work.now-*last>=30){
            current_art[n]=0;*last=work.now;
        }
    }
    // All four parts of a visible slope need the same animation time.
    // Rebuild its fixed scenery on the main thread before staging starts.
    static int facing[2]={-1,-1};
    static uint32_t ski_time[2];
    for(int group=0;group<2;group++){
        int first=MR_SKI_FIRST+4*group,visible=0,refresh=facing[group]!=mr_map_turn;
        for(int i=first;i<first+4;i++)if(need[i]){
            visible=1;
            if(!current_art[i])refresh=1;
        }
        if(!visible||(!refresh&&work.now-ski_time[group]<30))continue;
        for(int i=first;i<first+4;i++){
            if(facing[group]!=mr_map_turn)ski_ground(i,ski_view(i,mr_map_turn));
            current_art[i]=0;
        }
        facing[group]=mr_map_turn;
        ski_time[group]=work.now;
    }
    int used=0,uploaded=0,complete=1;
    for(int i=0;i<=COUNT;i++){
        if(i<COUNT&&need[i]&&current_art[i]!=1){
            if(limit&&uploaded+used>=limit)complete=0;
            else work.n[used++]=i;
        }
        if(!used||(i<COUNT&&used<STAGING_TILES))continue;
        if(!upload_tiles(&work,used))return 0;
        uploaded+=used;
        used=0;
    }
    if(first_use&&getenv("MR_PERF_TRACE"))
        fprintf(stderr,"[preload] atlas %dx, %d tiles uploaded\n",scale,uploaded);
    dirty=0;
    return complete?ATLAS_READY:ATLAS_UPDATING;
}
enum { BATCH=4096 };
static SDL_Vertex vertices[BATCH*4];
static int triangles[BATCH*6];
static int submit(SDL_Renderer *ren,int n){
    if(!triangles[1]){
        for(int i=0;i<BATCH;i++){
            int q[6]={4*i,4*i+1,4*i+2,4*i,4*i+2,4*i+3};
            memcpy(triangles+6*i,q,sizeof q);
        }
    }
    if(mr_map_geometry(ren,texture,vertices,n*4,triangles,n*6)==0)return 1;
    static int warned;
    if(!warned++)fprintf(stderr,"Residential artwork: %s\n",SDL_GetError());
    return 0;
}
static SDL_Vertex panes[BATCH*4],pools[BATCH*4];
static int pane_count,pool_count;
static void glass_quad(SDL_Renderer *ren,SDL_Vertex *batch,int *count,float x0,float y0,float x1,float y1,
                       float u,float v,float width,float height,int alpha){
    if(*count==BATCH){
        mr_map_geometry(ren,glass,batch,*count*4,triangles,*count*6);*count=0;
    }
    SDL_Vertex *p=batch+(*count)++*4;
    SDL_Color c={255,255,255,(Uint8)alpha};
    p[0]=(SDL_Vertex){{x0,y0},c,{u/MASK_WIDTH,v/MASK_HEIGHT}};
    p[1]=(SDL_Vertex){{x1,y0},c,{(u+width)/MASK_WIDTH,v/MASK_HEIGHT}};
    p[2]=(SDL_Vertex){{x1,y1},c,{(u+width)/MASK_WIDTH,(v+height)/MASK_HEIGHT}};
    p[3]=(SDL_Vertex){{x0,y1},c,{u/MASK_WIDTH,(v+height)/MASK_HEIGHT}};
}
static int overlaps_room(const Room *r,int l,int b,int width){
    return b<r->y+r->h&&b+8>r->y&&l<r->x+r->w&&l+width*8>r->x;
}
static void draw_window(SDL_Renderer *ren,const Room *r,int on,int tx,int ty,int width,
                    int start,int y,float dx,float dy,int top){
    int b=ty*8,l=tx*8;
    float ox=start-tx,oy=y-ty;
    int x0=l>r->x?l:r->x,x1=l+width*8<r->x+r->w?l+width*8:r->x+r->w;
    int y0=b>r->y?b:r->y,y1=b+8<r->y+r->h?b+8:r->y+r->h;
    glass_quad(ren,panes,&pane_count,(ox+x0*.125f)*dx,(oy+y0*.125f)*dy,
        (ox+x1*.125f)*dx,(oy+y1*.125f)*dy,r->u+x0-r->x,r->v+y0-r->y,
        x1-x0,y1-y0,on*lamps/255);
    int cx=r->x+r->w/2,cy=r->y+r->h/2;
    if(!top||!r->foot||cx<l||cx>=l+width*8||cy<b||cy>=b+8)return;
    float px=ox+cx*.125f+r->offset*.7f,py=oy+r->foot*.125f+.69f;
    float radius=fminf(4.6f,2.1f+r->w*.063f);
    glass_quad(ren,pools,&pool_count,(px-radius)*dx,(py-1.65f)*dy,(px+radius)*dx,
               (py+1.65f)*dy,0,MASK_HEIGHT-64,64,64,43*on*lamps/(255*255));
}
static void light_span(SDL_Renderer *ren,int n,int cell,uint64_t ms,int tx,int ty,int width,
                       int start,int y,float dx,float dy,int top){
    for(int i=first_room[n];i<last_room[n];i++){
        const Room *r=rooms+i;
        if(!overlaps_room(r,tx*8,ty*8,width))continue;
        int on=window_light(window_key(r->salt,cell,night_number),ms);
        if(on)draw_window(ren,r,on,tx,ty,width,start,y,dx,dy,top);
    }
}
static int covered(unsigned k,int pos,uint32_t color,int interpolating){
    unsigned slot=(k-1)/1024;
    if(mr_vehicle_tile(slot)&&mr_train_pixel_restored(pos,interpolating))return 1;
    if((placed[pos]&MR_ART_MASK)!=k)return 0;
    if(placed[pos]>>60)k=(placed[pos]>>MR_ART_BITS)&MR_ART_MASK;
    return indices[k]!=7&&color!=palette[indices[k]];
}
// Endpoints belong to the live layout. Query the actual neighbour even
// when it lies beyond the viewport or a moving train obscures its tile.
typedef struct { int x,y,dir,cell,inset; } BufferStop;
static BufferStop stops[8192];
static unsigned stop_count;
static float buffer_dx,buffer_dy;
static SDL_Rect buffer_view;
static MRMapTransform buffer_transform;
static uint8_t stop_seen[64*112];
static int stockyard(unsigned n){return n==218||n==219||material_stack(n);}
static void find_stops(const uint8_t *map,unsigned cell,unsigned tile,int x,int y){
    if(!cell||cell>64*112||stop_seen[cell-1])return;
    unsigned raw=mr_track_raw(map,cell-1);
    if(raw<64||raw>=100||mr_oriented_slot(raw-4)!=tile)return;
    stop_seen[cell-1]=1;
    unsigned mask=mr_buffer_ends(map,cell-1,mr_map_turn);
    for(int d=0;d<8;d++)if((mask&(1u<<d))&&stop_count<sizeof stops/sizeof stops[0]){
        MRTrackEnd e=mr_track_end(d);
        int height=mr_track_height(tile);
        int inset=mr_end_inset(map,cell-1,(d-2*mr_map_turn)&7);
        MRTrackEnd k=inset?mr_inset_vector(d):(MRTrackEnd){0};
        stops[stop_count++]=(BufferStop){x+e.x-k.x,y+height-15+e.y-k.y,d,(int)cell,inset};
    }
}
// A native 2:1 boundary crosses the middle of every pair of pixels.
// Split only exposed asphalt/lawn steps. Internal seams, crates and
// foreground foliage are left in the original depth order.
// Keep the edge pass in front of the terrain even on a large overview.
// A fixed batch can otherwise flush in the middle of drawing a row.
static SDL_Vertex *edge_vertices;
static int edge_capacity;
static int edge_count;
static void flush_edges(SDL_Renderer *renderer){
    if(edge_count)mr_map_geometry(renderer,NULL,edge_vertices,edge_count,NULL,0);
    edge_count=0;
}
// The four runway tiles share one diagonal in the art sheet. Use the same
// 32 x 15 reflection for the marking, the edge texels and their antialiasing.
static void runway_uv(unsigned n,float *x,float *y){
    int turn=n==392?(4-mr_map_turn)&3:mr_map_turn; // terminal spur
    if(turn>=2)*x=32-*x;
    if(turn==1||turn==2)*y=15-*y;
}
static RGBA lot_sample(unsigned a,int t){
    unsigned n=a/1024;
    int x=a%32,y=a/32%32;
    if(runway_tile(n)&&mr_map_turn&&y<15){
        float u=x+.5f,v=y+.5f;
        runway_uv(n,&u,&v);
        x=(int)u;y=(int)v;
    }
    return sprites.art[t][n][y*8+4][x*8+4];
}
static unsigned storage_slot(unsigned n,int pos){
    return (n==1||n==3)&&visible_cell&&paved_storage(visible_cell[pos])?251:n;
}
static int ground_color(unsigned a,SDL_Color *c){
    unsigned n=a/1024;
    if(n>=COUNT)return 0;
    if(n==185||n==186){n=184;a=n*1024+a%1024;}
    if(!mr_lot_boundaries&&(n==2||n==3))a-=2048;
    RGBA p=lot_sample(a,0);
    if(p.a!=255)return 0;
    int yard=n==251||(n>=276&&n<=283&&abs((int)p.r-p.g)<=7&&p.g-p.b<=12);
    // Solid terrain tiles have no partial alpha at their QuickDraw
    // boundary. Include the two solid landscape variants alongside the
    // fields, land, runways and hills when resolving their exposed edges.
    if(n>=60&&!(n>=390&&n<MR_BASE_TILES)&&!(n>=172&&n<188)&&
       n!=194&&n!=199&&!yard&&!lawn_texel(p))return 0;
    RGBA q=lot_sample(a,1);
    *c=(SDL_Color){mix(p.r,q.r,level),mix(p.g,q.g,level),mix(p.b,q.b,level),255};
    return 1;
}
// A field edge has texture on both sides. Draw the two touching half
// rows from the atlas, stretching their edge texels to the true diagonal.
// Queue only one row ahead, so the lower lot cannot overpaint the join.
typedef struct {unsigned a,b;int x;} CropJoin;
static CropJoin crop_row[2][STRIDE/2];
static int crop_count[2];
static SDL_Vertex crop_vertex(unsigned address,int offset,float row,float x,float y,int alpha){
    int pitch=32*tex_scale+2;
    unsigned n=address/1024;
    float tx=address%32+offset,ty=address/32%32+row;
    if(runway_tile(n)&&mr_map_turn)runway_uv(n,&tx,&ty);
    float u=(n%COLS*pitch+1+tx*tex_scale)/(COLS*pitch);
    float v=(n/COLS*pitch+1+ty*tex_scale)/(ROWS*pitch);
    SDL_Color color={alpha,alpha,alpha,alpha};
    return (SDL_Vertex){{x,y},color,{u,v}};
}
static int draw_crop_row(SDL_Renderer *ren,int y,float dx,float dy,float aa,int *count){
    int row=y&1;
    float v=(y+.5f)*dy;
    for(int k=0;k<crop_count[row];k++){
        CropJoin join=crop_row[row][k];
        unsigned a=join.a,b=join.b;
        int left=a%32<16?0:2,right=2-left;
        float l=(join.x+left)*dx,r=(join.x+right)*dx;
        // The next ordinary quad is written before its count is
        // incremented. Never return an exactly full batch to that loop.
        if(*count+3>=BATCH){
            if(trace&&*count+3==BATCH)fprintf(stderr,"[housing] full field boundary\n");
            if(!submit(ren,*count))return 0;
            *count=0;
        }
        SDL_Vertex *q=vertices+4*(*count);
        SDL_Vertex tl=crop_vertex(a,left,.5f,l,v-aa,255),tr=crop_vertex(a,right,.5f,r,v-aa,255);
        SDL_Vertex te=crop_vertex(a,right,1,r,v+dy-aa,255);
        SDL_Vertex bl=crop_vertex(b,left,.5f,l,v+dy+aa,255),br=crop_vertex(b,right,.5f,r,v+dy+aa,255);
        SDL_Vertex be=crop_vertex(b,left,0,l,v-aa,255);
        SDL_Vertex strip[]={tl,tr,te,tl,be,br,bl,be,tl,te,
            crop_vertex(a,right,1,r,v+dy+aa,0),crop_vertex(a,left,.5f,l,v+aa,0)};
        memcpy(q,strip,sizeof strip);
        *count+=3;
    }
    crop_count[row]=0;
    return 1;
}
// A stacked yard, station or airport building has a separate overlay.
// The backing diamond is the same as the corresponding empty lot.
static unsigned ground_address(unsigned address,int pos){
    unsigned n=address/1024;
    if(material_stack(n)||mr_station_tile(n)||airport_building(n)){
        unsigned local=address%1024;
        unsigned offset=32*ground_base[n];
        if(local<offset||local>=offset+15*32)return address;
        return (material_stack(n)?251:0)*1024+local-offset;
    }
    return storage_slot(n,pos)*1024+address%1024;
}
// Find the surface that will remain when the animated train is drawn.
// Some cells contain a restored vehicle above a second, opaque layer.
static unsigned ground_below(int pos,uint32_t color,int interpolating){
    uint64_t stack=placed[pos];
    unsigned code=stack&MR_ART_MASK;
    if(!code)return 0;
    if(mr_vehicle_tile((code-1)/1024)&&mr_train_pixel_restored(pos,interpolating)){
        code=(stack>>MR_ART_BITS)&MR_ART_MASK;
        if(!code)return 0;
    }
    return covered(code,pos,color,interpolating)?0:code;
}
// Two interlocking diamonds meet in two-column steps. Replace just the
// exposed half-rows with the projected diagonal. A one-device-pixel ramp
// filters the edge without blurring the adjoining ground or the scenery.
static void ground_edges(SDL_Renderer *ren,int pos,int start,int end,int y,unsigned address,
                         float dx,float dy,float aa,const uint32_t *below,int interpolating){
    for(int x=start+(address&1);x+1<end;x+=2){
        unsigned a=address+x-start;
        int lower=pos+STRIDE+x;
        unsigned b=ground_below(lower,below[x],interpolating)-1;
        if(b/1024>=COUNT||abs((int)(a%32)-(int)(b%32))!=16||
           ground_below(lower+1,below[x+1],interpolating)!=b+2)continue;
        a=ground_address(a,pos+x);
        b=ground_address(b,lower);
        // Periodic fields already join across the mask. Flat colour
        // triangles would interrupt rows that continue into the next lot.
        if(a/1024==b/1024&&(a/1024<=3||a/1024==48||a/1024==251||
                             (a/1024>=172&&a/1024<180)))continue;
        if(runway_tile(a/1024)&&runway_tile(b/1024))continue;
        // The entire ski surface already matches across the join.
        if(mr_ski_slope(a/1024,mr_map_turn)&&mr_ski_slope(b/1024,mr_map_turn))continue;
        if(a/1024>=184&&a/1024<=187&&b/1024>=184&&b/1024<=187)continue;
        // Grass texture varies even within a tile. Do not flatten its
        // natural variation into little triangles along a shared lawn.
        if(lawn_texel(lot_sample(a,0))&&lawn_texel(lot_sample(b,0)))continue;
        SDL_Color t,u;
        if(!ground_color(a,&t)||!ground_color(b,&u))continue;

        if(runway_tile(a/1024)||runway_tile(b/1024)||
           (a/1024>=172&&a/1024<184)||(b/1024>=172&&b/1024<184)){
            if(!mr_lot_boundaries){
                if(a/1024==2||a/1024==3)a-=2048;
                if(b/1024==2||b/1024==3)b-=2048;
            }
            if(visible_cell&&(a/1024==185||a/1024==186))a=184*1024+a%1024;
            if(visible_cell&&(b/1024==185||b/1024==186))b=184*1024+b%1024;
            crop_row[y&1][crop_count[y&1]++]=(CropJoin){a,b,x};
            continue;
        }
        if(abs(t.r-u.r)+abs(t.g-u.g)+abs(t.b-u.b)<18)continue;
        float l=(x+(a%32<16?0:2))*dx,r=(x+(a%32<16?2:0))*dx;
        float v=(y+.5f)*dy;
        SDL_Vertex tl={{l,v-aa},t,{0}},tr={{r,v-aa},t,{0}},te={{r,v+dy-aa},t,{0}};
        SDL_Vertex bl={{l,v+dy+aa},u,{0}},br={{r,v+dy+aa},u,{0}},be={{l,v+aa},u,{0}};
        SDL_Vertex strip[12]={tl,tr,te,tl,te,br,tl,br,be,be,br,bl};
        if(edge_count+12>edge_capacity){
            int capacity=edge_capacity?edge_capacity*2:12288;
            SDL_Vertex *grown=realloc(edge_vertices,(size_t)capacity*sizeof *grown);
            if(grown){
                edge_vertices=grown;
                edge_capacity=capacity;
            }else{
                flush_edges(ren);
                if(!edge_capacity)continue;
            }
        }
        memcpy(edge_vertices+edge_count,strip,sizeof strip);
        edge_count+=12;
    }
}
// Combine the visible strips of platforms, bumper feet and carriages
// into the existing indexed geometry batch. All UVs keep subpixel positions.
static int atlas_quads;
static void atlas_flush(SDL_Renderer *ren){
    if(atlas_quads)submit(ren,atlas_quads);
    atlas_quads=0;
}
static void atlas_quad(SDL_Renderer *ren,float x,float y,float w,float h,float u,float v,float a,float b,SDL_Color c){
    float pitch=32*tex_scale+2;
    SDL_Vertex *q=vertices+4*atlas_quads;
    float s=u/(pitch*COLS),t=v/(pitch*ROWS),r=(u+a)/(pitch*COLS),l=(v+b)/(pitch*ROWS);
    q[0]=(SDL_Vertex){{x,y},c,{s,t}};q[1]=(SDL_Vertex){{x+w,y},c,{r,t}};
    q[2]=(SDL_Vertex){{x+w,y+h},c,{r,l}};q[3]=(SDL_Vertex){{x,y+h},c,{s,l}};
    if(++atlas_quads==BATCH)atlas_flush(ren);
}
static void atlas_rect(SDL_Renderer *ren,float x,float y,float w,float h,float u,float v,float a,float b){
    atlas_quad(ren,x,y,w,h,u,v,a,b,(SDL_Color){255,255,255,255});
}
int mr_car_resident(unsigned n){return texture&&n<COUNT&&current_art[n]&&tex_scale>=2;}
void mr_car_strip(SDL_Renderer *ren,unsigned n,float x,float y,float w,float h,float u,float v,float a,float b){
    int pitch=32*tex_scale+2;
    atlas_rect(ren,x,y,w,h,n%COLS*pitch+1+u*tex_scale,n/COLS*pitch+1+v*tex_scale,a*tex_scale,b*tex_scale);
}
// Clip only the partially covered cell at native artwork resolution.
// Adjacent samples with the same coverage share a quad.
void mr_car_edge(SDL_Renderer *ren,unsigned n,float x,float y,float sx,float sy,
                 float u,float v,const uint8_t alpha[8][8]){
    int pitch=32*tex_scale+2;
    int premultiplied=atlas_premultiplied[tex_scale==8?3:tex_scale==4?2:tex_scale==2?1:0];
    for(int j=0;j<8;j++){
        float top=fmaxf(0,v+j*.125f),bottom=fminf(32,v+(j+1)*.125f);
        if(top>=bottom)continue;
        for(int i=0;i<8;){
            int first=i;
            uint8_t opacity=255-alpha[j][i++];
            while(i<8&&alpha[j][i]==alpha[j][first])i++;
            if(!opacity)continue;
            float left=fmaxf(0,u+first*.125f),right=fminf(32,u+i*.125f);
            if(left>=right)continue;
            uint8_t rgb=premultiplied?opacity:255;
            atlas_quad(ren,x+left*sx,y+top*sy,(right-left)*sx,(bottom-top)*sy,
                       n%COLS*pitch+1+left*tex_scale,n/COLS*pitch+1+top*tex_scale,
                       (right-left)*tex_scale,(bottom-top)*tex_scale,(SDL_Color){rgb,rgb,rgb,opacity});
        }
    }
}
void mr_car_submit(SDL_Renderer *ren){atlas_flush(ren);}
static Habitat deck_lots[LAND_CELLS];
// Reuse one amber lens from the sheet at even intervals, just inside
// the two long edges. The light mask no longer cuts holes in the grass.
static void runway_lamps(SDL_Renderer *ren,Habitat d,float dx,float dy){
    int pitch=32*tex_scale+2;
    float u=(d.tile%COLS)*pitch+1+9.f*tex_scale;
    float v=(d.tile/COLS)*pitch+1+.45f*tex_scale;
    int slope=mr_map_turn&1?1:-1;
    for(int s=-1;s<=1;s+=2)for(int j=-4;j<=4;j+=8){
        float x=d.x+16+j+s*6.6f;
        float y=d.y+7.5f+.5f*slope*(j-s*6.6f);
        atlas_rect(ren,(x-.8f)*dx,(y-.65f)*dy,1.6f*dx,1.3f*dy,u,v,1.6f*tex_scale,1.3f*tex_scale);
    }
}
static uint8_t deck_seen[64*112];
static int deck_depth(const void *a,const void *b){
    const Habitat *u=a,*v=b;
    return (u->y+ground_base[u->tile])-(v->y+ground_base[v->tile]);
}
// Replay complete platforms at a shared distance from the track. The
// underlying QuickDraw grid can hide part of a neighbouring sprite, so
// recovering only individually visible pixels would break up the roof.
static void stations(SDL_Renderer *ren,const SDL_Rect *view,float dx,float dy,int decks,uint64_t ms,int active){
    qsort(deck_lots,decks,sizeof(Habitat),deck_depth);
    int pitch=32*tex_scale+2;
    const uint8_t *map=mr_track_map();
    for(int i=0;i<decks;i++){
        Habitat d=deck_lots[i];
        unsigned n=d.tile;
        if(n==251){
            // The yard anchor lies on the ground. Keep the old stack
            // until the braking train has stopped, then use the live load.
            unsigned held=mr_approach_stock(d.cell);
            unsigned raw=map?mr_track_raw(map,d.cell-1):0;
            n=held?held:raw>=280&&raw<=287?raw-4:251;
            if(!material_stack(n))continue;
            d.y-=ground_base[n];
        }
        if(n==388){
            atlas_flush(ren);
            mr_airport_bay(d.x,d.y,d.cell-1);
            continue;
        }
        if(airport_building(n)){
            // The tower, hangar and offices meet the apron along the
            // original 8x alpha edges, even across a shared tile boundary.
            for(int j=0;j<32;j++){
                atlas_rect(ren,d.x*dx,(d.y+j)*dy,32*dx,dy,
                           (n%COLS)*pitch+1,(n/COLS)*pitch+1+j*tex_scale,32*tex_scale,tex_scale);
                if(active&&last_room[n]>first_room[n])
                    light_span(ren,n,d.cell,ms-dusk_ms,0,j,32,d.x,d.y+j,dx,dy,1);
            }
            continue;
        }
        // Leave the raised edge of the track bed clear as it enters
        // a bend. Shift the entire platform including its lamps together.
        MRTrackEnd side=material_stack(n)?(MRTrackEnd){0}:mr_station_side(n);
        int left=d.x+side.x/2,top=d.y+side.y/2;
        int own=d.cell-1;
        for(int j=0;j<32;j++){
            if((unsigned)(top+j)>=view->h)continue;
            int start=0;
            for(int k=0;k<=32;k++){
                int x=left+k,y=top+j;
                int clip=k==32||(unsigned)x>=view->w;
                if(!clip){
                    int pos=(y+view->y)*STRIDE+x+view->x;
                    unsigned base=((placed[pos]&MR_ART_MASK)-1)/1024;
                    if((building(base)&&!mr_station_tile(base))||(base>=188&&base<198)){
                        int other=visible_cell[pos]-1;
                        int rx=2*(other%64-own%64)+(other/64&1)-(own/64&1),ry=other/64-own/64;
                        clip=other>=0&&!mr_ground_at(pos)&&((int[]){ry,rx,-ry,-rx})[mr_map_turn&3]>0;
                    }
                }
                if(!clip)continue;
                int end=k;
                if(material_stack(n)&&j>=ground_base[n]+7){
                    // The yard floor is already part of the ground pass.
                    // Keep the solid cargo above it without stamping the
                    // two stepped border blocks back over the diagonal.
                    int side=2*(j-ground_base[n]-7);
                    start=SDL_max(start,side+2);
                    end=SDL_min(end,30-side);
                }
                if(start<end){
                    SDL_Rect src={(int)(n%COLS)*pitch+1+start*tex_scale,(int)(n/COLS)*pitch+1+j*tex_scale,(end-start)*tex_scale,tex_scale};
                    SDL_FRect dst={(left+start)*dx,y*dy,(end-start)*dx,dy};
                    atlas_rect(ren,dst.x,dst.y,dst.w,dst.h,src.x,src.y,src.w,src.h);
                    if(active&&last_room[n]>first_room[n])light_span(ren,n,d.cell,ms-dusk_ms,start,j,end-start,left+start,y,dx,dy,1);
                }
                start=k+1;
            }
        }
    }
    atlas_flush(ren);
    if(pane_count){mr_map_geometry(ren,glass,panes,pane_count*4,triangles,pane_count*6);pane_count=0;}
}
static unsigned terrain_at(int pos){
    uint64_t stack=placed[pos];
    unsigned n=((stack&MR_ART_MASK)-1)/1024;
    if(mr_vehicle_tile(n))n=(((stack>>MR_ART_BITS)&MR_ART_MASK)-1)/1024;
    return n;
}
// A cap can cover the bottom of the next lot even where its proxy
// was opaque. Recover that lot from its visible column, just as in
// extend_lot(), and let its actual alpha determine the edge.
static unsigned end_lot(int pos,int y){
    for(int j=1;j<=7&&j<=y;j++){
        uint64_t stack=placed[pos-j*STRIDE];
        if(mr_vehicle_tile(((stack&MR_ART_MASK)-1)/1024))stack>>=MR_ART_BITS;
        unsigned a=(stack&MR_ART_MASK)-1,n=a/1024;
        if(n>=60&&n<96)continue;
        if(n>=COUNT||!building(n)||mr_station_tile(n)||a%1024+32*j>=1024)break;
        unsigned k=a+32*j+1;
        if(indices[k]!=7||mr_house_edge[k])return k;
        break;
    }
    return 0;
}
// Cut the texture quad at the exact end plane. A clipped square
// has at most five vertices and fits in two ordinary atlas quads.
static void end_surface(SDL_Renderer *ren,int x,int y,float dx,float dy,unsigned a,
                        float distance,MRTrackEnd e){
    int tile=a/1024,tx=a%32,ty=a/32%32;
    if(distance>=.5f*abs(e.x)+2*abs(e.y)){
        mr_car_strip(ren,tile,x*dx,y*dy,dx,dy,tx,ty,1,1);
        return;
    }
    static const SDL_FPoint box[]={{0,0},{1,0},{1,1},{0,1}};
    SDL_FPoint q[5];int n=0;
    for(int i=0;i<4;i++){
        SDL_FPoint p=box[i],r=box[(i+1)%4];
        float f=distance+(p.x-.5f)*e.x+4*(p.y-.5f)*e.y;
        float g=distance+(r.x-.5f)*e.x+4*(r.y-.5f)*e.y;
        if(f>=0)q[n++]=p;
        if((f<0&&g>0)||(f>0&&g<0)){
            float t=f/(f-g);
            q[n++]=(SDL_FPoint){p.x+t*(r.x-p.x),p.y+t*(r.y-p.y)};
        }
    }
    int pitch=32*tex_scale+2;
    for(int i=1;i+1<n;i+=2){
        SDL_Vertex *v=vertices+4*atlas_quads;
        for(int j=0;j<4;j++){
            int index=j?i+j-1:0;
            SDL_FPoint p=q[index<n?index:n-1];
            float u=(tile%COLS*pitch+1+(tx+p.x)*tex_scale)/(COLS*pitch);
            float t=(tile/COLS*pitch+1+(ty+p.y)*tex_scale)/(ROWS*pitch);
            v[j]=(SDL_Vertex){{(x+p.x)*dx,(y+p.y)*dy},{255,255,255,255},{u,t}};
        }
        if(++atlas_quads==BATCH)atlas_flush(ren);
    }
}
static void trim_track(SDL_Renderer *ren,const SDL_Rect *view,BufferStop b,float dx,float dy){
    MRTrackEnd e=mr_track_end(b.dir);
    float len=hypotf(e.x,2*e.y);
    MRTrackEnd inset=mr_inset_vector(b.dir);
    // Clip only this end, in track coordinates. On overhanging joints
    // restore the underlying lot instead of stamping a square of grass.
    for(int j=-8;j<=8;j++)for(int k=-15;k<=15;k++){
        int x=b.x+k,y=b.y+j;
        if((unsigned)x>=view->w||(unsigned)y>=view->h)continue;
        float u=((k+.5f)*e.x+4*j*e.y)/len,v=((k+.5f)*2*e.y-2*j*e.x)/len;
        if(u<2||fabsf(v)>7.5f)continue;
        int pos=(y+view->y)*STRIDE+x+view->x;
        uint64_t stack=placed[pos];
        if(mr_vehicle_tile(((stack&MR_ART_MASK)-1)/1024))stack>>=MR_ART_BITS;
        unsigned a=(stack&MR_ART_MASK)-1,n=a/1024;
        if(n<60||n>=96||k+16-(int)(a%32)!=inset.x-e.x||
           j+mr_track_height(n)-8-(int)(a/32%32)!=inset.y-e.y)continue;
        unsigned under=(stack>>MR_ART_BITS)&MR_ART_MASK;
        if(under&&((under-1)/1024>=60&&(under-1)/1024<124))under=0;
        if(!under)under=end_lot(pos,y);
        float distance=(u-3.25f)*len;
        if(!under||indices[under]==7)
            end_surface(ren,x,y,dx,dy,11+(k&7)+32*(5+(j&3)),distance,e);
        if(under)end_surface(ren,x,y,dx,dy,under-1,distance,e);
    }
}
static SDL_Texture *buffer_texture(SDL_Renderer *ren, int direction) {
    if (buffers[direction]) return buffers[direction];
    const unsigned char *rgba = mr_render_buffer(direction);
    if (!rgba) return NULL;
    SDL_Texture *tex=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,256,256);
    if (!tex) return NULL;
    if (SDL_UpdateTexture(tex,NULL,rgba,1024)) {
        SDL_DestroyTexture(tex);
        return NULL;
    }
    SDL_SetTextureBlendMode(tex,SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD,
        SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD));
    SDL_SetTextureScaleMode(tex,SDL_ScaleModeLinear);
    return buffers[direction]=tex;
}

void mr_houses_preload(SDL_Renderer *ren) {
    if (!mr_houses_enabled) return;
    // The mask is needed on the first night and when staging dark windows.
    prepare_glass(ren);
    for(int d=0;d<8;d++) buffer_texture(ren,d);
}

static void draw_buffers(SDL_Renderer *ren,const SDL_Rect *view,float dx,float dy,int front){
    static unsigned traces;
    for(unsigned i=0;i<stop_count;i++){
        BufferStop b=stops[i];
        int d=b.dir;
        if(!front&&b.inset){
            trim_track(ren,view,b,dx,dy);
            atlas_flush(ren);
        }
        if((d>=3&&d<=5)!=front)continue;
        SDL_Texture *tex=buffer_texture(ren,d);
        if(!tex)continue;
        SDL_SetTextureColorMod(tex,255-level*129/255,255-level*124/255,255-level*85/255);
        int x=b.x,y=b.y;
        // Clip the small prop at foreground facades and tree canopies.
        for(int j=-7;j<5;j++){
            if(y+j<0||y+j>=view->h)continue;
            int start=-6;
            for(int k=-6;k<=6;k++){
                int clip=k==6||x+k<0||x+k>=view->w;
                if(!clip){
                    int pos=(y+j+view->y)*STRIDE+x+k+view->x;
                    unsigned n=terrain_at(pos);
                    if(stockyard(n))clip=1;
                    else if(building(n)||(n>=188&&n<198)){
                        int other=visible_cell[pos]-1,own=b.cell-1;
                        int rx=2*(other%64-own%64)+(other/64&1)-(own/64&1);
                        int ry=other/64-own/64;
                        int depth=(int[]){ry,rx,-ry,-rx}[mr_map_turn&3];
                        clip=n<COUNT&&other>=0&&depth>0;
                    }
                }
                if(!clip)continue;
                if(start<k){
                    SDL_Rect src={(16+start)*8,(16+j)*8,(k-start)*8,8};
                    SDL_FRect dst={(x+start)*dx,(y+j+.5f)*dy,(k-start)*dx,dy};
                    mr_map_copy(ren,tex,&src,&dst);
                }
                start=k+1;
            }
        }
        if(getenv("MR_BUFFER_TRACE")&&traces++<80)
            fprintf(stderr,"[buffer] cell=%d end=%d pos=%d,%d\n",b.cell,d,x,y);
    }
}
void mr_buffer_foreground(SDL_Renderer *ren,const SDL_Rect *view,int px,int py){
    if(!mr_houses_enabled)return;
    if(stop_count){
        MRMapTransform camera=mr_map_transform;
        mr_map_transform=buffer_transform;
        draw_buffers(ren,&buffer_view,buffer_dx,buffer_dy,1);
        mr_map_transform=camera;
    }
    mr_train_arrows(px,py,arrows);
    static const int tris[]={0,1,5,0,5,6,2,3,4};
    for(int i=0;i<2;i++){
        MRDirectionArrow a=arrows[i];
        if(!a.ux&&!a.uy)continue;
        for(int border=1;border>=0;border--){
            float b=.65f*border;
            float shape[][2]={{-6.5f-b,-2-b},{0,-2-b},{-1-b,-4.8f-b},{7+1.6f*b,0},
                              {-1-b,4.8f+b},{0,2+b},{-6.5f-b,2+b}};
            SDL_Color color=border?(SDL_Color){23,43,59,255}:
                i?(SDL_Color){255,251,211,255}:(SDL_Color){255,191,57,255};
            SDL_Vertex v[7];
            for(int j=0;j<7;j++){
                double u=shape[j][0],w=shape[j][1];
                float x=(a.x-view->x+u*a.ux-2*w*a.uy)*buffer_dx;
                float y=(a.y-view->y+u*a.uy+.5*w*a.ux)*buffer_dy;
                v[j]=(SDL_Vertex){{x,y},color,{0}};
            }
            mr_map_geometry(ren,NULL,v,7,tris,9);
        }
    }
}
// Scrolls can leave a strip of the indexed bitmap with no matching
// modern tiles. The old "found != 0" check also counted independent
// decorations, so even one surviving building hid an incomplete redraw.
static int missing_strip(const SDL_Rect *view){
    int consecutive=0;
    for(int y=0;y<view->h;y++){
        const uint64_t *row=placed+(view->y+y)*STRIDE+view->x;
        int valid=0;
        for(int x=0;x<view->w;x+=8)valid+=row[x]!=0;
        consecutive=valid*16<view->w?consecutive+1:0;
        if(consecutive>=3)return 1;
    }
    return 0;
}
// A partial alpha block on a hill crest may have no opaque pixel
// below it. Back only bare white gaps with a patch of the grass atlas.
// Do this before the edge pass so tree silhouettes remain intact.
static void back_terrain(SDL_Renderer *ren,const SDL_Rect *view,const uint32_t *frame,
                         float dx,float dy,SDL_Rect area){
    for(int y=area.y;y<area.y+area.h;y++){
        const uint32_t *line=frame+(view->y+y)*QD_W+view->x;
        const uint64_t *row=placed+(view->y+y)*STRIDE+view->x;
        for(int x=area.x;x<area.x+area.w;x++){
            if(line[x]!=0xffffffff)continue;
            uint64_t stack=row[x]&((UINT64_C(1)<<60)-1);
            while(stack&&indices[stack&MR_ART_MASK]==7)stack>>=MR_ART_BITS;
            if(stack)continue;
            int u=10+(view->x+x)%12,v=5+(view->y+y)%5;
            atlas_rect(ren,x*dx,y*dy,dx,dy,1+u*tex_scale,1+v*tex_scale,tex_scale,tex_scale);
        }
    }
    atlas_flush(ren);
}
// The overview can contain more than a million source pixels. Cache the
// terrain pass at the drawable size, leaving the water, vehicles, shadows,
// aircraft, station details and interface on their own animation clocks.
typedef struct {
    int tower_x,tower_y,tower_visible;
    int decks,habitat_count,marks,birds,fountain_count;
    int found,lit_spans;
} TerrainDetails;
enum {
    TERRAIN_SIDE=64,
    TERRAIN_COLS=(QD_MAX_W+TERRAIN_SIDE-1)/TERRAIN_SIDE,
    TERRAIN_ROWS=(QD_MAX_H+TERRAIN_SIDE-1)/TERRAIN_SIDE
};
// Keep the window masks in map coordinates. Their brightness changes
// independently of the underlying image, including while a train moves.
typedef struct {
    uint16_t x,y,cell,room;
    uint8_t tx,ty,width;
    unsigned key;
} WindowSpan;
typedef struct {
    SDL_Texture *image,*relit;
    int light_row,restart_light,scroll_x,scroll_y,scroll_ready;
    float bias_x,bias_y;
    SDL_Rect view,exposed;
    uint8_t changed[TERRAIN_ROWS][TERRAIN_COLS];
    unsigned pending;
    MRMapTransform transform;
    int width,height,logical_w,logical_h,turn,lot,interpolating;
    int screen_w,screen_h,view_w,view_h,following;
    int valid;
    TerrainDetails details;
    WindowSpan *lights;
    int light_count,light_capacity;
    unsigned light_night;
    Habitat lots[LAND_CELLS];
    // Re-submit the animated atlas spans and any overlying spans in
    // depth order. Store the original UVs so the clips follow the scenery.
    SDL_Vertex moving[8192*4];
    int moving_count;
    unsigned char refresh_tiles[COUNT],changed_tiles[COUNT];
} TerrainCache;
static TerrainCache terrain_cache;
static int warm_row;

static int window_in_area(WindowSpan span,SDL_Rect area){
    return span.y>=area.y&&span.y<area.y+area.h&&
           span.x<area.x+area.w&&span.x+span.width>area.x;
}

static void remove_windows(TerrainCache *cache,SDL_Rect area){
    int kept=0;
    for(int i=0;i<cache->light_count;i++){
        WindowSpan span=cache->lights[i];
        if(!window_in_area(span,area))cache->lights[kept++]=span;
    }
    cache->light_count=kept;
}

static int remember_window(TerrainCache *cache,WindowSpan span,int n){
    // Resolve each visible strip to its actual window once. The seed
    // only changes on the next night, even while the window fades.
    for(int room=first_room[n];room<last_room[n];room++){
        const Room *r=rooms+room;
        if(!overlaps_room(r,span.tx*8,span.ty*8,span.width))continue;
        span.room=room;
        span.key=window_key(r->salt,span.cell,night_number);
        if(cache->light_count==cache->light_capacity){
            int capacity=cache->light_capacity?2*cache->light_capacity:4096;
            WindowSpan *grown=realloc(cache->lights,(size_t)capacity*sizeof *grown);
            if(!grown)return 0;
            cache->lights=grown;
            cache->light_capacity=capacity;
        }
        cache->lights[cache->light_count++]=span;
    }
    return 1;
}

// Keep a border around a moving camera. The cached pixels stay at
// their original scale and are sampled from a new origin each frame.
static SDL_Rect ride_bounds(const SDL_Rect *view){
    Rect content,window;
    if(!mr_game_content_bounds(&content,NULL)||!mr_game_map_bounds(&window))return *view;
    int mx=SDL_min(96,view->w/4),my=SDL_min(48,view->h/4);
    // Keep the target size constant when the camera reaches a map edge.
    int w=SDL_min(content.right-window.left,view->w+2*mx);
    int h=SDL_min(content.bottom-window.top,view->h+2*my);
    int left=SDL_clamp(view->x-mx,window.left,content.right-w);
    int top=SDL_clamp(view->y-my,window.top,content.bottom-h);
    return (SDL_Rect){left,top,w,h};
}

// While the follow button is open, warm the missing static tiles around
// the train. Leave the live atlas and the current lighting pass in charge
// of animated sprites and any changes of palette or zoom.
void mr_houses_warm_ride(const SDL_Rect *target){
    TerrainCache *cache=&terrain_cache;
    if(!cache->valid||cache->following||cache->light_row||!texture||
       level!=requested_level||lamps!=requested_lamps)return;
    SDL_Rect area=ride_bounds(target);
    static SDL_Rect last;
    static int scale,light,lighting;
    if(area.w!=last.w||area.h!=last.h||abs(area.x-last.x)>32||abs(area.y-last.y)>16||
       scale!=tex_scale||light!=level||lighting!=lamps){
        last=area;
        scale=tex_scale;
        light=level;
        lighting=lamps;
        warm_row=0;
    }
    if(warm_row>=last.h)return;
    unsigned char need[COUNT]={0};
    int bottom=SDL_min(last.h,warm_row+48);
    for(int y=warm_row;y<bottom;y++){
        const uint64_t *row=placed+(last.y+y)*STRIDE+last.x;
        for(int x=0;x<last.w;x++)collect_tiles(need,row[x]);
    }
    int index=scale==8?3:scale==4?2:scale==2?1:0;
    AtlasWork work={.scale=scale,.premultiplied=atlas_premultiplied[index]};
    int used=0,limit=scale==8?2:4;
    for(int n=0;n<COUNT&&used<limit;n++){
        if(!need[n]||current_art[n]==1||park_animated(n)||(n>=MR_SKI_FIRST&&n<MR_SKI_END))continue;
        work.n[used++]=n;
    }
    if(used&&!upload_tiles(&work,used))return;
    if(used<limit)warm_row=bottom;
}

// The camera may sample the current terrain, shift its origin by one
// strip, or rebuild around the new view. Include both possible bounds
// and one tile of padding for cars crossing the edge during interpolation.
int mr_houses_follow_area(const SDL_Rect *screen,Rect *area){
    const TerrainCache *cache=&terrain_cache;
    if(!cache->valid||!cache->following)return 0;
    SDL_Rect v=cache->view, next=ride_bounds(screen);
    area->left=SDL_max(0,SDL_min(v.x,next.x)-32);
    area->top=SDL_max(0,SDL_min(v.y,next.y)-32);
    area->right=SDL_min(QD_W,SDL_max(v.x+v.w,next.x+next.w)+32);
    area->bottom=SDL_min(QD_H,SDL_max(v.y+v.h,next.y+next.h)+32);
    return 1;
}

static int terrain_matches(const SDL_Rect *view,int ow,int oh,int lw,int lh,
                           int interpolating,int following) {
    TerrainCache *cache=&terrain_cache;
    if (!cache->valid || cache->screen_w!=ow || cache->screen_h!=oh ||
        cache->logical_w!=lw || cache->logical_h!=lh ||
        cache->turn!=mr_map_turn || cache->lot!=mr_lot_boundaries ||
        cache->interpolating!=interpolating || cache->following!=following ||
        cache->view_w!=view->w || cache->view_h!=view->h) return 0;
    if(following)return 1;
    return !memcmp(&cache->view,view,sizeof *view)&&
           !memcmp(&cache->transform,&mr_map_transform,sizeof mr_map_transform);
}

// Draw the premultiplied terrain over the indexed backing. The SDL
// target also keeps the exact subpixel projection used for the map.
static int begin_terrain_cache(SDL_Renderer *ren,int ow,int oh,int lw,int lh,int partial) {
    TerrainCache *cache=&terrain_cache;
    if (cache->image && (cache->width!=ow || cache->height!=oh)) {
        SDL_DestroyTexture(cache->image);
        if(cache->relit)SDL_DestroyTexture(cache->relit);
        cache->image=cache->relit=NULL;
    }
    cache->valid=0;
    SDL_Texture **target=(cache->light_row||cache->scroll_ready)?&cache->relit:&cache->image;
    if (!*target) {
        *target=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,ow,oh);
        if (!*target) return 0;
        SDL_BlendMode blend=SDL_ComposeCustomBlendMode(
            SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD,
            SDL_BLENDFACTOR_ONE,SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(*target,blend)!=0) {
            SDL_DestroyTexture(*target);
            *target=NULL;
            return 0;
        }
        cache->width=ow;
        cache->height=oh;
    }
    if (SDL_SetRenderTarget(ren,*target)!=0) return 0;
    SDL_RenderSetLogicalSize(ren,lw,lh);
    if(!partial||cache->light_row==1||cache->scroll_ready){
        SDL_SetRenderDrawColor(ren,0,0,0,0);
        SDL_RenderClear(ren);
    }
    return 1;
}

static void invalidate_terrain(void) {
    warm_row=0;
    terrain_cache.valid=0;
    terrain_cache.light_row=terrain_cache.restart_light=0;
    terrain_cache.scroll_x=terrain_cache.scroll_y=terrain_cache.scroll_ready=0;
    terrain_cache.bias_x=terrain_cache.bias_y=0;
    terrain_cache.pending=0;
    memset(terrain_cache.changed,0,sizeof terrain_cache.changed);
}

// QuickDraw scrolls the backing bitmap before the next screen copy.
// Only a matching, complete copy can reuse the displaced terrain.
void mr_houses_scroll(int dx,int dy){
    TerrainCache *cache=&terrain_cache;
    if(!cache->valid||!cache->following)return;
    if(cache->scroll_x||cache->scroll_y||abs(dx)>32||abs(dy)>16||
       (dx&&dy)||cache->view.w<128||cache->view.h<128){
        invalidate_terrain();
        return;
    }
    cache->scroll_x=dx;
    cache->scroll_y=dy;
}

static void mark_terrain(TerrainCache *cache,int left,int top,int right,int bottom){
    int first_col=SDL_max(0,left)/TERRAIN_SIDE;
    int last_col=SDL_min(cache->view.w-1,right-1)/TERRAIN_SIDE;
    int first_row=SDL_max(0,top)/TERRAIN_SIDE;
    int last_row=SDL_min(cache->view.h-1,bottom-1)/TERRAIN_SIDE;
    for(int row=first_row;row<=last_row;row++)for(int col=first_col;col<=last_col;col++){
        if(!cache->changed[row][col]){
            cache->changed[row][col]=1;
            cache->pending++;
        }
    }
}

static int shift_terrain(TerrainCache *cache,SDL_Rect v){
    int x=cache->scroll_x,y=cache->scroll_y;
    if((!x&&!y)||cache->scroll_ready)return 0;
    // Repaint the exposed strip and the joins along its inner edge.
    int left=x<0?v.w+x-2:0,right=x>0?x+2:v.w;
    int top=y<0?v.h+y-2:0,bottom=y>0?y+2:v.h;
    for(int j=top;j<bottom;j++)for(int i=left;i<right;i++){
        uint64_t stack=placed[(v.y+j)*STRIDE+v.x+i];
        collect_tiles(cache->changed_tiles,stack);
    }
    // A small train update can still be queued when the camera moves.
    // Include the adjacent cell if the displacement crosses its boundary.
    if(cache->pending){
        uint8_t previous[TERRAIN_ROWS][TERRAIN_COLS];
        memcpy(previous,cache->changed,sizeof previous);
        for(int row=0;row<TERRAIN_ROWS;row++)for(int col=0;col<TERRAIN_COLS;col++){
            if(!previous[row][col])continue;
            int r=row+(y>0)-(y<0),c=col+(x>0)-(x<0);
            if(r>=0&&c>=0&&r*TERRAIN_SIDE<v.h&&c*TERRAIN_SIDE<v.w&&!cache->changed[r][c]){
                cache->changed[r][c]=1;
                cache->pending++;
            }
        }
    }
    cache->view=v;
    cache->exposed=(SDL_Rect){left,top,right-left,bottom-top};
    cache->scroll_ready=1;
    return 1;
}

// Move the cached origin near the edge of its margin. Limit each
// move to one strip so the next refresh still has time for trains.
static int follow_terrain(TerrainCache *cache,const SDL_Rect *screen){
    SDL_Rect v=cache->view;
    int gap_x=SDL_min(screen->x-v.x,v.x+v.w-screen->x-screen->w);
    int gap_y=SDL_min(screen->y-v.y,v.y+v.h-screen->y-screen->h);
    // Start just before the camera reaches an edge. On a diagonal
    // approach, the other axis can then be updated on the next frame.
    const int margin=8;
    if(gap_x>=margin&&gap_y>=margin)return 1;
    if(cache->scroll_x||cache->scroll_y)return gap_x>=0&&gap_y>=0;
    SDL_Rect target=ride_bounds(screen);
    if(target.w!=v.w||target.h!=v.h)return 0;
    int dx=gap_x<margin&&target.x!=v.x;
    int dy=gap_y<margin&&target.y!=v.y;
    if(!dx&&!dy)return gap_x>=0&&gap_y>=0;
    if(dx&&(!dy||gap_x<=gap_y))v.x+=SDL_clamp(target.x-v.x,-32,32);
    else v.y+=SDL_clamp(target.y-v.y,-32,32);
    if(screen->x<v.x||screen->y<v.y||screen->x+screen->w>v.x+v.w||
       screen->y+screen->h>v.y+v.h)return 0;
    cache->scroll_x=cache->view.x-v.x;
    cache->scroll_y=cache->view.y-v.y;
    return shift_terrain(cache,v);
}

// A train's blit also changes the indexed colours beneath its sprite.
// The same tile address can go from covered to visible, so mark the
// complete blit plus the adjacent pixels used by diagonal joins.
static void check_terrain_changes(Rect part) {
    TerrainCache *cache=&terrain_cache;
    if(!cache->valid)return;
    SDL_Rect v=cache->view;
    int left=SDL_max(v.x,part.left),right=SDL_min(v.x+v.w,part.right);
    int top=SDL_max(v.y,part.top),bottom=SDL_min(v.y+v.h,part.bottom);
    if(left>=right||top>=bottom)return;
    // The world map separately invalidates changes to buildings, tracks
    // and other layout data. Small copies also occur outside train calls
    // when the simulation repaints a yard or a neighbouring tile.
    if(right-left>TERRAIN_SIDE||bottom-top>TERRAIN_SIDE){
        if(left!=v.x||right!=v.x+v.w||top!=v.y||bottom!=v.y+v.h||
           !shift_terrain(cache,v))invalidate_terrain();
        return;
    }
    mark_terrain(cache,left-v.x-2,top-v.y-2,right-v.x+2,bottom-v.y+2);
    // A train can expose a tile that was completely hidden before.
    for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
        uint64_t stack=placed[y*STRIDE+x];
        collect_tiles(cache->changed_tiles,stack);
        unsigned n=((stack&MR_ART_MASK)-1)/1024;
        if(mr_vehicle_tile(n))cache->refresh_tiles[n]=1;
    }
}

// Use a shared target with an exact clip. The projection is identical
// to the complete map pass, including the offset of the bottom toolbar.
static int clip_terrain(SDL_Renderer *ren,SDL_Rect area,float dx,float dy,int lw,int lh) {
    MRMapTransform t=mr_map_transform;
    if(!t.sx)t=(MRMapTransform){0,0,1,1};
    int left=SDL_max(0,(int)floorf(t.x+area.x*dx*t.sx));
    int right=SDL_min(lw,(int)ceilf(t.x+(area.x+area.w)*dx*t.sx));
    int top=SDL_max(0,(int)floorf(t.y+area.y*dy*t.sy));
    int bottom=SDL_min(lh,(int)ceilf(t.y+(area.y+area.h)*dy*t.sy));
    SDL_Rect clip={left,top,right-left,bottom-top};
    if(clip.w<=0||clip.h<=0)return 0;
    if(SDL_RenderSetClipRect(ren,&clip)!=0)return 0;
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ren,0,0,0,0);
    int ok=SDL_RenderFillRect(ren,&clip)==0;
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    return ok;
}

// Merge adjacent cells into a rectangle, including vertical scroll strips.
static int next_terrain_section(TerrainCache *cache,SDL_Rect *area) {
    for(int row=0;row<TERRAIN_ROWS;row++)for(int col=0;col<TERRAIN_COLS;col++){
        if(!cache->changed[row][col])continue;
        int end=col;
        while(end<TERRAIN_COLS&&cache->changed[row][end])end++;
        int bottom=row;
        while(bottom<TERRAIN_ROWS){
            int c=col;
            while(c<end&&cache->changed[bottom][c])c++;
            if(c!=end)break;
            memset(&cache->changed[bottom][col],0,end-col);
            cache->pending-=end-col;
            bottom++;
        }
        int x=col*TERRAIN_SIDE,y=row*TERRAIN_SIDE;
        *area=(SDL_Rect){x,y,SDL_min(cache->view.w,end*TERRAIN_SIDE)-x,
                         SDL_min(cache->view.h,bottom*TERRAIN_SIDE)-y};
        return 1;
    }
    return 0;
}

// A foreground sprite may partly cover a moving ride. Keep the affected
// span with the ride, including any transparent pixels along its edge.
static int moving_span(unsigned n,int pos,int width,int shift) {
    if (park_animated(n) || (n>=MR_SKI_FIRST&&n<MR_SKI_END) || n==200 || n==202)
        return 1;
    if (shift==2*MR_ART_BITS) return 0;
    for(int i=0;i<width;i++){
        uint64_t below=placed[pos+i]>>(shift+MR_ART_BITS);
        while(below){
            unsigned tile=((below&MR_ART_MASK)-1)/1024;
            if(park_animated(tile)||(tile>=MR_SKI_FIRST&&tile<MR_SKI_END)||tile==200||tile==202)
                return 1;
            below>>=MR_ART_BITS;
        }
    }
    return 0;
}

// Shift the retained objects in the same coordinate system as the
// terrain. Keep a sprite until its entire footprint has left the view.
static int inside_margin(SDL_Rect v,int x,int y){
    return x>=-32&&y>=-32&&x<v.w+32&&y<v.h+32;
}

static void shift_details(TerrainCache *cache,float dx,float dy){
    int x=cache->scroll_x,y=cache->scroll_y;
    SDL_Rect v=cache->view;
    TerrainDetails *d=&cache->details;
    d->tower_x+=x;
    d->tower_y+=y;
    if(!inside_margin(v,d->tower_x,d->tower_y))d->tower_visible=0;
    int kept=0;
    memset(deck_seen,0,sizeof deck_seen);
    for(int i=0;i<d->decks;i++){
        Habitat lot=cache->lots[i];
        lot.x+=x;lot.y+=y;
        if(!inside_margin(v,lot.x,lot.y))continue;
        deck_seen[lot.cell-1]=1;
        deck_lots[kept++]=lot;
    }
    d->decks=kept;
    kept=0;
    memset(stop_seen,0,sizeof stop_seen);
    for(unsigned i=0;i<stop_count;i++){
        BufferStop stop=stops[i];
        stop.x+=x;stop.y+=y;
        if(!inside_margin(v,stop.x,stop.y))continue;
        stop_seen[stop.cell-1]=1;
        stops[kept++]=stop;
    }
    stop_count=kept;
    kept=0;
    for(int i=0;i<d->habitat_count;i++){
        Habitat lot=habitats[i];
        lot.x+=x;lot.y+=y;
        if(inside_margin(v,lot.x,lot.y))habitats[kept++]=lot;
    }
    d->habitat_count=kept;
    WaterMark *lists[]={highlights,swimmers};
    int *counts[]={&d->marks,&d->birds};
    for(int j=0;j<2;j++){
        kept=0;
        for(int i=0;i<*counts[j];i++){
            WaterMark mark=lists[j][i];
            mark.x+=x;mark.y+=y;
            if((unsigned)mark.x<(unsigned)v.w&&(unsigned)mark.y<(unsigned)v.h)
                lists[j][kept++]=mark;
        }
        *counts[j]=kept;
    }
    kept=0;
    for(int i=0;i<cache->light_count;i++){
        WindowSpan span=cache->lights[i];
        int u=span.x+x,w=span.y+y;
        if(u+span.width<=0||u>=v.w||w<0||w>=v.h)continue;
        if(u<0){
            span.tx-=u;
            span.width+=u;
            u=0;
        }
        span.width=SDL_min(span.width,v.w-u);
        span.x=u;span.y=w;
        cache->lights[kept++]=span;
    }
    cache->light_count=kept;
    kept=0;
    for(int i=0;i<cache->moving_count;i++){
        SDL_Vertex *q=cache->moving+4*i;
        for(int j=0;j<4;j++){
            q[j].position.x+=x*dx;
            q[j].position.y+=y*dy;
        }
        if(q[2].position.x<=0||q[2].position.y<=0||q[0].position.x>=v.w*dx||q[0].position.y>=v.h*dy)continue;
        if(kept!=i)memcpy(cache->moving+4*kept,q,4*sizeof *q);
        kept++;
    }
    cache->moving_count=kept;
}

static int shift_image(SDL_Renderer *ren,TerrainCache *cache,float dx,float dy,int lw,int lh){
    // Copy whole device pixels, retaining the fractional remainder in
    // the projection rather than filtering the old texture repeatedly.
    int sx=cache->screen_w/lw,sy=cache->screen_h/lh;
    float mx=cache->scroll_x*dx*sx,my=cache->scroll_y*dy*sy;
    int x=(int)lroundf(mx-cache->bias_x*sx),y=(int)lroundf(my-cache->bias_y*sy);
    cache->bias_x+=(x-mx)/sx;
    cache->bias_y+=(y-my)/sy;
    SDL_Rect moved={x,y,cache->width,cache->height};
    SDL_RenderSetLogicalSize(ren,0,0);
    int ok=SDL_RenderCopy(ren,cache->image,NULL,&moved)==0;
    SDL_RenderSetLogicalSize(ren,(int)ceilf(cache->view.w*dx),(int)ceilf(cache->view.h*dy));
    return ok;
}

static void release_terrain(void) {
    if (terrain_cache.image) SDL_DestroyTexture(terrain_cache.image);
    if (terrain_cache.relit) SDL_DestroyTexture(terrain_cache.relit);
    free(terrain_cache.lights);
    free(edge_vertices);
    edge_vertices=NULL;
    edge_count=edge_capacity=0;
    terrain_cache=(TerrainCache){0};
}

int mr_houses_render(SDL_Renderer *ren,const SDL_Rect *view,const uint32_t *frame,int interpolating,int following){
    if(!mr_houses_enabled)return mr_draw_map_base();
    if(requested_level<0)return 0;

    int w=view->w,h=view->h,lw,lh,ow,oh;
    if(view->x<0||view->y<0||w<1||h<1||view->x+w>QD_W||view->y+h>QD_H)return 0;
    static int retry_strip;
    if(missing_strip(view)){
        if(!mr_map_frame_ready())return 0;
        if(!retry_strip){
            retry_strip=1;
            if(trace)fprintf(stderr,"[housing] refreshing incomplete strip\n");
            mr_refresh_map();
            return 0;
        }
    }else retry_strip=0;
    if(SDL_GetRendererOutputSize(ren,&ow,&oh))return 0;
    SDL_RenderGetLogicalSize(ren,&lw,&lh);
    if(lw<=0||lh<=0){lw=ow;lh=oh;}
    int scale=ow>=w*6?8:ow>=w*3?4:ow*2>=w*3?2:1;
    // A device may reject a large texture or an upload. Use a smaller
    // modern atlas for this frame, including its matching UV coordinates.
    uint64_t lighting_ms=mr_scene_ticks();
    // A close view still uses the largest atlas. Reuse its terrain and
    // spread colour changes across frames at every map zoom.
    int cacheable=mr_train_motion_enabled && interpolating &&
                  SDL_RenderTargetSupported(ren) && !SDL_GetRenderTarget(ren);
    TerrainCache *cache=&terrain_cache;
    MRMapTransform camera=mr_map_transform;
    const SDL_Rect *screen=view;
    following=following&&cacheable&&camera.sx&&ow%lw==0&&oh%lh==0;
    int reuse=cacheable && texture && scale==tex_scale &&
              terrain_matches(screen,ow,oh,lw,lh,interpolating,following);
    SDL_Rect bounds;
    int target_w=lw,target_h=lh;
    float dx=(float)lw/screen->w,dy=(float)lh/screen->h;
    if(following){
        if(reuse)reuse=follow_terrain(cache,screen);
        bounds=reuse?cache->view:ride_bounds(screen);
        view=&bounds;
        w=view->w;
        h=view->h;
        target_w=(int)ceilf(w*dx);
        target_h=(int)ceilf(h*dy);
    }
    // If a large update covers most of the view, avoid repeated clip
    // changes and rebuild the terrain in a single pass.
    if(reuse&&!cache->light_row&&cache->pending*TERRAIN_SIDE*TERRAIN_SIDE>=(unsigned)(w*h)/2)reuse=0;
    if(!reuse) invalidate_terrain();
    // Complete one consistent lighting pass before picking up the latest
    // palette. Dusk can advance several shades during a single pass.
    // A scroll uses the second target, so finish the shift first.
    int shifting=reuse&&cache->scroll_ready;
    if(shifting&&cache->light_row){
        cache->light_row=0;
        cache->restart_light=1;
    }
    if(!shifting&&!cache->light_row){
        if(level!=requested_level||lamps!=requested_lamps||cache->restart_light){
            level=requested_level;
            lamps=requested_lamps;
            dirty=1;
            cache->restart_light=0;
        }
    }
    int refresh=dirty||!texture||scale!=tex_scale;
    int active=lamps>0&&visible_cell&&prepare_glass(ren);
    // At dawn and dusk build the next image behind the displayed one.
    // Upload only the sprites used by this strip, plus the moving layers.
    if(reuse&&dirty){
        cache->light_row=1;
        if(!active)cache->light_count=0;
    }
    unsigned char strip_tiles[COUNT];
    const unsigned char *needed=NULL;
    if(reuse){
        for(int i=0;i<COUNT;i++)
            strip_tiles[i]=cache->refresh_tiles[i]|cache->changed_tiles[i];
        needed=strip_tiles;
    }
    SDL_Rect strip={0,0,0,0};
    if(cache->light_row){
        int y=cache->light_row-1;
        int rows=SDL_clamp(12288/w,8,24);
        strip=(SDL_Rect){0,y,w,SDL_min(rows,h-y)};
        for(int j=SDL_max(0,y-2);j<SDL_min(h,y+strip.h+2);j++){
            const uint64_t *row=placed+(view->y+j)*STRIDE+view->x;
            for(int i=0;i<w;i++)collect_tiles(strip_tiles,row[i]);
        }
    }
    // When the camera is still inside the old image, a shift can wait
    // for the next upload batch. Keep the old image and its overlays
    // together until all the incoming tiles are ready.
    SDL_Rect previous=*view;
    int can_wait=0;
    if(shifting&&following){
        previous.x+=cache->scroll_x;
        previous.y+=cache->scroll_y;
        can_wait=previous.x>=0&&previous.y>=0&&previous.x+previous.w<=QD_W&&
                 previous.y+previous.h<=QD_H&&screen->x>=previous.x&&screen->y>=previous.y&&
                 screen->x+screen->w<=previous.x+previous.w&&
                 screen->y+screen->h<=previous.y+previous.h;
    }
    // Cap uploads by texel count. An 8x tile has four times the pixels
    // of a 4x tile.
    int upload_limit=(cache->light_row||can_wait)?SDL_min(64/scale,256/(scale*scale)):0;
    int prepared;
    while((prepared=prepare_atlas(ren,scale,view,needed,upload_limit))==ATLAS_FAILED){
        if(trace)fprintf(stderr,"[housing] atlas %dx unavailable: %s\n",scale,SDL_GetError());
        if(scale==1)return 0;
        scale/=2;
        refresh=1;
        reuse=0;
        needed=NULL;
        invalidate_terrain();
    }
    if(prepared==ATLAS_READY)memset(cache->changed_tiles,0,sizeof cache->changed_tiles);
    uint32_t now=(uint32_t)mr_scene_ticks();
    fountains(scale,refresh,now);
    int scrolling=reuse&&cache->scroll_ready;
    if(scrolling&&prepared==ATLAS_UPDATING){
        view=&previous;
        scrolling=0;
    }
    if(scrolling)shift_details(cache,dx,dy);
    TerrainDetails detail=reuse?cache->details:(TerrainDetails){0};
    int tower_x=detail.tower_x,tower_y=detail.tower_y,tower_visible=detail.tower_visible;
    int decks=detail.decks,habitat_count=detail.habitat_count;
    int marks=detail.marks,birds=detail.birds,fountain_count=detail.fountain_count;
    cows=pond_ducks=duck_count=water_total=water_batch=0;
    pool_count=0;
    SDL_BlendMode saved;SDL_GetRenderDrawBlendMode(ren,&saved);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    const int pitch=32*scale+2;
    const float du=1.f/(COLS*pitch),dv=1.f/(ROWS*pitch);
    const SDL_Color white={255,255,255,255};
    int count=0,found=detail.found,lit_spans=detail.lit_spans;
    int capture=0;
    int partial=reuse&&prepared==ATLAS_READY&&(cache->pending||cache->light_row||scrolling);
    if(!reuse||partial){
        int pixel_w=following?target_w*(ow/lw):ow,pixel_h=following?target_h*(oh/lh):oh;
        capture=cacheable&&begin_terrain_cache(ren,pixel_w,pixel_h,target_w,target_h,partial);
        if((following||partial)&&!capture)goto terrain_error;
        if(!capture&&!mr_draw_map_base())goto terrain_error;
        if(scrolling&&!shift_image(ren,cache,dx,dy,lw,lh))goto terrain_error;
        if(following)mr_map_transform=(MRMapTransform){cache->bias_x,cache->bias_y,1,1};
        int overflow=0;
        if(!partial){
            cache->moving_count=0;
            memset(cache->refresh_tiles,0,sizeof cache->refresh_tiles);
            memset(deck_seen,0,sizeof deck_seen);
            stop_count=0;
            memset(stop_seen,0,sizeof stop_seen);
            cache->light_count=0;
        }
        const float ground_aa=fminf(.42f*dy,.62f*lh/oh);
        const uint8_t *map=mr_track_map();
        SDL_Rect area={0,0,w,h};
        unsigned sections=0;
        do{
            SDL_Rect scan=area;
            if(partial){
                if(!sections&&cache->light_row)area=strip;
                else if(!sections&&scrolling)area=cache->exposed;
                else if(!next_terrain_section(cache,&area))goto terrain_error;
                if(!clip_terrain(ren,area,dx,dy,target_w,target_h))goto terrain_error;
                // Keep each original 32-pixel span intact across a section
                // boundary. Edges and field joins also sample the next row.
                scan.x=SDL_max(0,area.x-32);
                scan.y=SDL_max(0,area.y-2);
                scan.w=SDL_min(w,area.x+area.w+32)-scan.x;
                scan.h=SDL_min(h,area.y+area.h+2)-scan.y;
                if(active)remove_windows(cache,area);
                sections++;
            }
            back_terrain(ren,view,frame,dx,dy,scan);
            crop_count[0]=crop_count[1]=0;
            pane_count=0;
            /* A contiguous span has one source rectangle on the high-res atlas.
             * Split at occlusions, the map cursor and the edge of each tile. */
            for(int shift=2*MR_ART_BITS;shift>=0;shift-=MR_ART_BITS){
              for(int y=scan.y;y<scan.y+scan.h;y++){
                int pos=(y+view->y)*STRIDE+view->x;
                const uint32_t *line=frame+(y+view->y)*QD_W+view->x;
                for(int x=scan.x;x<scan.x+scan.w;){
                    unsigned k=(placed[pos+x]>>shift)&MR_ART_MASK;
                    if(!k||covered(k,pos+x,line[x],interpolating)){x++;continue;}
                    unsigned address=k-1,n=address/1024,tx=address%32,ty=address/32%32;
                    int last=x+32-(int)tx;
                    if(last>w)last=w;
                    int start=x++;
                    while(x<last&&((placed[pos+x]>>shift)&MR_ART_MASK)==k+(x-start)&&
                          !covered(k+(x-start),pos+x,line[x],interpolating))x++;
                    if((!partial||scrolling)&&(mr_vehicle_tile(n)||mr_station_tile(n)||airport_building(n)||runway_tile(n)))
                        cache->refresh_tiles[n]=1;
                    if((!partial||scrolling)&&(airport_building(n)||runway_tile(n))&&visible_cell){
                        unsigned c=visible_cell[pos+start];
                        if(c&&c<=LAND_CELLS&&!deck_seen[c-1]){
                            deck_seen[c-1]=1;
                            deck_lots[decks++]=(Habitat){start-(int)tx,y-(int)ty,c,n};
                        }
                    }
                    if((!partial||scrolling)&&n==386&&start-(int)tx+19>=0&&start-(int)tx+9<w){
                        tower_x=start-(int)tx;tower_y=y-(int)ty;tower_visible=1;
                    }
                    if(mr_station_tile(n)){
                        int solid=indices[k]!=7;
                        for(int q=start+1;q<x;q++)if((indices[k+q-start]!=7)!=solid){x=q;break;}
                        if(!solid)continue;
                        int cx=start-(int)tx,cy=y-(int)ty;
                        unsigned c=visible_cell?visible_cell[pos+start]:0;
                        if((!partial||scrolling)&&c&&c<=64*112&&!deck_seen[c-1]){
                            deck_seen[c-1]=1;
                            deck_lots[decks++]=(Habitat){cx,cy,c,n};
                        }
                    }
                    if((!partial||scrolling)&&visible_cell&&(n==251||material_stack(n)||n==1||n==3)){
                        unsigned c=visible_cell[pos+start];
                        if(c&&c<=LAND_CELLS&&!deck_seen[c-1]){
                            if(n==251||material_stack(n)||paved_storage(c)){
                                deck_seen[c-1]=1;
                                deck_lots[decks++]=(Habitat){start-(int)tx,y-(int)ty+ground_base[n],c,251};
                            }
                        }
                    }
                    if(y+1<h&&x-start>=2&&(!shift||(shift==MR_ART_BITS&&
                       mr_vehicle_tile(((placed[pos+start]&MR_ART_MASK)-1)/1024)&&
                       mr_train_pixel_restored(pos+start,interpolating))))
                        ground_edges(ren,pos,start,x,y,address,dx,dy,ground_aa,line+QD_W,interpolating);
                    if((!partial||scrolling)&&n>=60&&n<96&&map&&visible_cell){
                        // Only an original opaque blit owns visible_cell. A cap
                        // restored over another tile can have the same rail ID.
                        for(int q=start;q<x;q++){
                            if(indices[k+q-start]==7)continue;
                            if(shift<2*MR_ART_BITS&&((placed[pos+q]>>(shift+MR_ART_BITS))&MR_ART_MASK))continue;
                            find_stops(map,visible_cell[pos+q],n,start+16-tx,y+7-ty);
                            break;
                        }
                    }
                    // Only the first section contributes newly exposed water
                    // and animals. A queued train patch may overlap it.
                    if((!partial||(scrolling&&sections==1))&&!shift&&y>=area.y&&y<area.y+area.h){
                        int first=SDL_max(start,area.x),last_pixel=SDL_min(x,area.x+area.w);
                        if(scrolling&&y>=cache->scroll_y&&y<h+cache->scroll_y){
                            if(cache->scroll_x>0)last_pixel=SDL_min(last_pixel,cache->scroll_x);
                            else first=SDL_max(first,w+cache->scroll_x);
                        }
                        int center=start+16-(int)tx;
                        int new_center=center>=first&&center<last_pixel;
                        if(visible_cell&&(n==185||n==186||n==198||(n>=206&&n<=209))&&ty==(n==198?13:7)&&new_center&&habitat_count<1024){
                            unsigned cell=visible_cell[pos+16+start-tx];
                            if(cell)habitats[habitat_count++]=(Habitat){start-(int)tx,y-(int)ty,cell,n};
                        }
                        if(n==48&&visible_cell&&ty==7&&new_center&&birds<1024){
                            unsigned cell=visible_cell[pos+16+start-tx];
                            if(cell&&scatter(cell+713u)%29==0)swimmers[birds++]=(WaterMark){start-tx,y-ty,cell};
                        }
                        if((n==200||n==202)&&ty==6&&new_center)fountain_count++;
                        if((n>=28&&n<60)||(n>=96&&n<124)||(n>=198&&n<=209)){
                            for(int i=first;i<last_pixel;i++){
                                unsigned local=address%1024+i-start;
                                if(!open_water[n][local])continue;
                                unsigned cell=visible_cell?visible_cell[pos+i]:0;
                                unsigned seed=scatter(1024*cell+local);
                                if(seed%14||i<=start||i+1>=x)continue;
                                if(marks<N/10)highlights[marks++]=(WaterMark){i,y,seed};
                            }
                        }
                    }
                    if((mr_station_tile(n)||material_stack(n)||airport_building(n))&&visible_cell){
                        ty-=ground_base[n];n=material_stack(n)?251:0;
                    }
                    if(active&&last_room[n]>first_room[n]){
                        // Occluded and recovered rows may belong to a different
                        // map cell. Seed all spans from the same sprite anchor.
                        int cx=start-(int)tx+16,cy=y-(int)ty+16;
                        unsigned cell=visible_cell[pos+start];
                        if((unsigned)cx<w&&(unsigned)cy<h){
                            int anchor=pos+cx+(cy-y)*STRIDE;
                            cell=visible_cell[anchor];
                        }
                        if(capture&&!shift){
                            WindowSpan span={.x=start,.y=y,.cell=cell,.tx=tx,.ty=ty,.width=x-start};
                            if(window_in_area(span,area)&&!remember_window(cache,span,n))goto terrain_error;
                        }else{
                            // A lower layer must remain behind the sprite
                            // covering it, even at a partially transparent edge.
                            light_span(ren,n,cell,lighting_ms-dusk_ms,tx,ty,x-start,start,y,dx,dy,!shift);
                        }
                    }
                    // A scroll retains the existing animation quads. Add
                    // only the new pixels, excluding the two-pixel seam
                    // and the extra rows read for terrain edge joins.
                    int moving=capture&&moving_span(n,pos+start,x-start,shift);
                    int end=x;
                    if(moving&&partial){
                        if(!scrolling||sections!=1)continue;
                        int sx=cache->scroll_x,sy=cache->scroll_y;
                        if(sy>0&&y>=sy)continue;
                        if(sy<0&&y<h+sy)continue;
                        if(sx>0)end=SDL_min(end,sx);
                        if(sx<0&&start<w+sx){
                            tx+=w+sx-start;
                            start=w+sx;
                        }
                        if(end<=start)continue;
                    }
                    float x0=dx*start,x1=dx*end,y0=dy*y,y1=dy*(y+1);
                    // Tiles 2 and 3 differ from 0 and 1 only by the dashed
                    // property border. Leave ownership and hit testing untouched.
                    n=storage_slot(n,pos+start);
                    if(!mr_lot_boundaries&&(n==2||n==3))n-=2;
                    if(visible_cell&&(n==185||n==186))n=184; // pasture without the two baked-in animals
                    float left=tx,top=ty,right=left+(end-start),bottom=top+1;
                    if(runway_tile(n)&&mr_map_turn){
                        runway_uv(n,&left,&top);
                        runway_uv(n,&right,&bottom);
                    }
                    float s=(n%COLS*pitch+1+left*scale)*du,t=(n/COLS*pitch+1+top*scale)*dv;
                    float u=s+(right-left)*scale*du,v=t+(bottom-top)*scale*dv;
                    // The indexed map is visible through a fraction of a texel at
                    // the boundary between opaque ground and an alpha-cut sprite.
                    // Back only those solid blocks with their own interior colour,
                    // then draw the original filtered span with its alpha intact.
                    uint32_t edges=ty<32?filtered_edges[n][ty]>>tx:0;
                    if(end-start<32)edges&=(1u<<(end-start))-1;
                    if(moving&&cache->moving_count+1+__builtin_popcount(edges)>8192){
                        overflow=1;
                        moving=0;
                    }
                    for(int i=0;edges&&i<end-start;i++,edges>>=1){
                        if(!(edges&1))continue;
                        float l=(start+i)*dx,r=(start+i+1)*dx;
                        SDL_FPoint uv={s+(i+.5f)*scale*du,t+.5f*scale*dv};
                        SDL_Vertex *q=moving?cache->moving+cache->moving_count*4:vertices+count*4;
                        q[0]=(SDL_Vertex){{l,y0},white,uv};
                        q[1]=(SDL_Vertex){{r,y0},white,uv};
                        q[2]=(SDL_Vertex){{r,y1},white,uv};
                        q[3]=(SDL_Vertex){{l,y1},white,uv};
                        if(moving)cache->moving_count++;
                        else if(++count==BATCH){if(!submit(ren,count)){goto terrain_error;}count=0;}
                    }
                    SDL_Vertex *p=moving?cache->moving+cache->moving_count*4:vertices+count*4;
                    p[0]=(SDL_Vertex){{x0,y0},white,{s,t}};
                    p[1]=(SDL_Vertex){{x1,y0},white,{u,t}};
                    p[2]=(SDL_Vertex){{x1,y1},white,{u,v}};
                    p[3]=(SDL_Vertex){{x0,y1},white,{s,v}};
                    if(!partial)found+=x-start;
                    if(moving){
                        cache->refresh_tiles[n]=1;
                        cache->moving_count++;
                        continue;
                    }
                    if(++count==BATCH){if(!submit(ren,count)){goto terrain_error;}count=0;}
                }
                if(y&&!draw_crop_row(ren,y-1,dx,dy,ground_aa,&count)){
                    goto terrain_error;
                }
              }
              if(count&&!submit(ren,count)){goto terrain_error;}
              count=0;
              if(pane_count){
                  mr_map_geometry(ren,glass,panes,pane_count*4,triangles,pane_count*6);
                  if(!partial)lit_spans+=pane_count;
                  pane_count=0;
              }
            }
            flush_edges(ren);
        }while(partial&&cache->pending);
        if(capture){
            if(partial)SDL_RenderSetClipRect(ren,NULL);
            if(SDL_SetRenderTarget(ren,NULL)!=0)goto terrain_error;
            SDL_RenderSetLogicalSize(ren,lw,lh);
            mr_map_transform=camera;
            capture=0;
            if(partial){
                if(scrolling){
                    SDL_Texture *old=cache->image;
                    cache->image=cache->relit;
                    cache->relit=old;
                    cache->scroll_x=cache->scroll_y=cache->scroll_ready=0;
                    cache->details=(TerrainDetails){tower_x,tower_y,tower_visible,decks,habitat_count,
                                                   marks,birds,fountain_count,found,lit_spans};
                    memcpy(cache->lots,deck_lots,decks*sizeof *deck_lots);
                }
                if(cache->light_row){
                    cache->light_row+=strip.h;
                    if(cache->light_row>h){
                        SDL_Texture *old=cache->image;
                        cache->image=cache->relit;
                        cache->relit=old;
                        cache->light_row=0;
                    }
                }
                cache->valid=!overflow;
                if(getenv("MR_PERF_TRACE"))
                    fprintf(stderr,"[terrain] sections=%u\n",sections);
            }else{
                cache->view=*view;
                cache->view_w=screen->w;
                cache->view_h=screen->h;
                cache->screen_w=ow;
                cache->screen_h=oh;
                cache->following=following;
                cache->transform=camera;
                cache->logical_w=lw;
                cache->logical_h=lh;
                cache->turn=mr_map_turn;
                cache->lot=mr_lot_boundaries;
                cache->interpolating=interpolating;
                cache->details=(TerrainDetails){tower_x,tower_y,tower_visible,decks,habitat_count,
                                               marks,birds,fountain_count,found,lit_spans};
                cache->valid=found>0 && !overflow;
                memcpy(cache->lots,deck_lots,decks*sizeof *deck_lots);
                if(getenv("MR_PERF_TRACE"))
                    fprintf(stderr,"[terrain] cached=%d blocks=%d\n",cache->valid,found);
            }
            reuse=1;
        }
    }
    if(reuse){
        if(!mr_draw_map_base())goto terrain_error;
        if(following){
            mr_map_transform.x+=dx*(view->x-screen->x)*camera.sx;
            mr_map_transform.y+=dy*(view->y-screen->y)*camera.sy;
            SDL_FRect destination={-cache->bias_x,-cache->bias_y,target_w,target_h};
            if(mr_map_copy(ren,cache->image,NULL,&destination)!=0)goto terrain_error;
        }else if(SDL_RenderCopy(ren,cache->image,NULL,NULL)!=0)goto terrain_error;
        memcpy(deck_lots,cache->lots,decks*sizeof *deck_lots);
        if(active){
            if(cache->light_night!=night_number){
                for(int i=0;i<cache->light_count;i++){
                    WindowSpan *span=&cache->lights[i];
                    span->key=window_key(rooms[span->room].salt,span->cell,night_number);
                }
                cache->light_night=night_number;
            }
            for(int i=0;i<cache->light_count;i++){
                WindowSpan span=cache->lights[i];
                int on=window_light(span.key,lighting_ms-dusk_ms);
                if(on)draw_window(ren,rooms+span.room,on,span.tx,span.ty,span.width,
                                  span.x,span.y,dx,dy,1);
            }
            if(pane_count){
                mr_map_geometry(ren,glass,panes,pane_count*4,triangles,pane_count*6);
                lit_spans+=pane_count;
                pane_count=0;
            }
        }
        for(int i=0;i<cache->moving_count;i+=BATCH){
            int n=SDL_min(BATCH,cache->moving_count-i);
            memcpy(vertices,cache->moving+i*4,n*4*sizeof *vertices);
            if(!submit(ren,n))goto terrain_error;
        }
    }
    // A cached indexed bitmap can survive an invalidated tile pass.
    // Ask the game to rebuild the map once instead of showing the proxy.
    static int awaiting_tiles;
    if(!found){
        mr_map_transform=camera;
        SDL_SetRenderDrawBlendMode(ren,saved);
        if(!awaiting_tiles&&mr_map_frame_ready()){
            mr_refresh_map();
            awaiting_tiles=1;
        }
        return 0;
    }
    awaiting_tiles=0;
    int buildings=0;
    for(int i=0;i<decks;i++){
        if(runway_tile(deck_lots[i].tile))runway_lamps(ren,deck_lots[i],dx,dy);
        else deck_lots[buildings++]=deck_lots[i];
    }
    decks=buildings;
    atlas_flush(ren);
    // Aircraft are positioned in the actual viewport, outside the cache.
    MRMapTransform scene=mr_map_transform;
    mr_map_transform=camera;
    mr_runway_flight(1);
    mr_map_transform=scene;
    if(decks)stations(ren,view,dx,dy,decks,lighting_ms,active);
    if(tower_visible)mr_tower_roof(tower_x,tower_y);
    buffer_dx=dx;buffer_dy=dy;
    buffer_view=*view;
    buffer_transform=mr_map_transform;
    if(stop_count)draw_buffers(ren,view,dx,dy,0);
    // Emit all water details after the last terrain batch, including
    // earlier flushes on maps with several thousand ripples.
    for(int i=0;i<marks;i++){
        WaterMark m=highlights[i];surface_ripple(ren,m.x,m.y,dx,dy,m.seed,(now%600000)*.001f);
    }
    for(int i=0;i<birds;i++){
        WaterMark m=swimmers[i];swim(ren,view,m.x,m.y,m.seed,48,dx,dy,now*.001);
    }
    for(int i=0;i<habitat_count;i++){
        Habitat m=habitats[i];
        if(m.tile<=186)pasture(ren,view,m,dx,dy,lighting_ms*.001);
        else swim(ren,view,m.x,m.y,m.cell,m.tile,dx,dy,lighting_ms*.001);
    }
    if(trace&&habitat_count&&getenv("MR_ANIMAL_TRACE")){
        fprintf(stderr,"[pasture] t=%u cows=%d ponds=%d lots=%d first=%u x=%d y=%d\n",now,cows,pond_ducks,habitat_count,habitats[0].cell,habitats[0].x,habitats[0].y);
    }
    flush_water(ren);SDL_SetRenderDrawBlendMode(ren,saved);
    if(trace&&found)fprintf(stderr,"[surface] t=%u fountains=%d ripples=%d ducks=%d\n",now,fountain_count,water_total,duck_count);
    if(pool_count)mr_map_geometry(ren,glass,pools,pool_count*4,triangles,pool_count*6);
    static uint64_t last_log;
    if(trace&&active&&lighting_ms-last_log>=500){
        fprintf(stderr,"[windows] ms=%llu night=%u elapsed=%llu minutes=%d litSpans=%d pools=%d lamps=%d\n",
                (unsigned long long)lighting_ms,night_number,(unsigned long long)(lighting_ms-dusk_ms),mr_night_clock(),lit_spans,pool_count,lamps);
        last_log=lighting_ms;
    }
    mr_map_transform=camera;
    if(trace&&found)fprintf(stderr,"[housing] frame=%u hour=%d light=%d blocks=%d view=%dx%d motion=%d scale=%d\n",SDL_GetTicks(),mr_game_hour(),level,found,screen->w,screen->h,mr_train_motion_enabled,scale);
    return 1;

terrain_error:
    mr_map_transform=camera;
    if(capture){
        SDL_RenderSetClipRect(ren,NULL);
        SDL_SetRenderTarget(ren,NULL);
        SDL_RenderSetLogicalSize(ren,lw,lh);
    }
    invalidate_terrain();
    SDL_SetRenderDrawBlendMode(ren,saved);
    return 0;
}

/* Reuse the visible facade texture for reflected light. A depth estimate
 * along each column rejects rooflines and the lawn under the building. */
static uint8_t facade_z[COUNT][1024];
static void find_facades(void){
    for(int n=124;n<COUNT;n++){
        if(!(n>=MR_BASE_TILES||n<172||(n>=212&&n<=237)||(n>=244&&n<=246)||(n>=260&&n<=275)||(n>=386&&n<=389)))continue;
        for(int x=0;x<32;x++){
            int top=32,base=-1;
            for(int y=0;y<32;y++){
                RGBA p=sprites.art[0][n][8*y+4][8*x+4];
                if(p.a>225&&p.g<=p.r+20&&p.b+60>=p.g){
                    if(y<top)top=y;base=y;
                }
            }
            if(base-top<4)continue;
            for(int y=top+(base-top+2)/3;y<=base&&y<32;y++){
                RGBA p=sprites.art[0][n][8*y+4][8*x+4];
                if(p.a>225&&p.g<=p.r+20&&p.b+60>=p.g&&base-y<10)
                    facade_z[n][y*32+x]=base-y+1;
            }
        }
    }
}
unsigned mr_facade_glow(SDL_Renderer *ren,const SDL_Rect *view,double cx,double cy,
                        double ux,double uy,int beam,double sx,double sy){
    if(!texture||!placed||!tex_scale||level<49)return 0;
    int count=0,radius=beam?MR_HEADLIGHT_REACH/2+6:14;
    double len=hypot(ux,2*uy);
    if(len<.1)return 0;
    double dx=ux/len,dy=2*uy/len;
    if(beam){cx+=dx*MR_HEADLIGHT_REACH*.5;cy+=dy*MR_HEADLIGHT_REACH*.25;}
    int x0=fmax(view->x,floor(cx)-radius-len),x1=fmin(view->x+view->w,ceil(cx)+radius+len);
    int y0=fmax(view->y,floor(cy)-(beam?26:18)-len*.5),y1=fmin(view->y+view->h,ceil(cy)+(beam?17:10)+len*.5);
    int pitch=32*tex_scale+2;
    float du=1.f/(COLS*pitch),dv=1.f/(ROWS*pitch);
    for(int y=y0;y<y1&&count<BATCH;y++)for(int x=x0;x<x1;x++){
        uint64_t stack=placed[y*STRIDE+x];
        if(mr_train_pixel_restored(y*STRIDE+x,1))stack>>=MR_ART_BITS;
        unsigned address=(stack&MR_ART_MASK)-1,n=address/1024,local=address%1024;
        if(n>=COUNT||!facade_z[n][local])continue;
        double z=facade_z[n][local]-1,rx=x+.5-cx,ry=2*(y+.5+z-cy);
        double along=dx*rx+dy*ry,cross=dx*ry-dy*rx;
        double distance;
        if(beam){
            along+=MR_HEADLIGHT_REACH*.5;
            if(along<0||along>MR_HEADLIGHT_REACH)continue;
            double t=along/MR_HEADLIGHT_REACH;
            distance=hypot(cross/(3.5+10*t),t);
        }else distance=hypot(fmax(0,fabs(along)-len*.76),cross)/14;
        double falloff=(1.-distance)*(1.-fabs(z-3.)/8);
        if(falloff<.04)continue;
        int a=(beam?201:140)*falloff*mr_rail_light_level()/255;
        SDL_Color color={255,192,103,(Uint8)a};
        float left=(x-view->x)*sx,top=(y-view->y)*sy;
        float u=(n%COLS*pitch+1+local%32*tex_scale)*du,v=(n/COLS*pitch+1+local/32*tex_scale)*dv;
        SDL_Vertex *p=vertices+count*4;
        for(int j=0;j<4;j++){
            int ix=j==1||j==2,iy=j>1;
            p[j]=(SDL_Vertex){{left+ix*sx,top+iy*sy},color,{u+ix*tex_scale*du,v+iy*tex_scale*dv}};
        }
        if(++count==BATCH)break;
    }
    if(count){
        SDL_BlendMode old;SDL_GetTextureBlendMode(texture,&old);
        SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_ADD);
        submit(ren,count);SDL_SetTextureBlendMode(texture,old);
    }
    return count;
}
