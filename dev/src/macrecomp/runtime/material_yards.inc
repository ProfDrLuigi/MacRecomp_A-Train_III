// CODE 1 represents purchased land, removed tracks and cleared stations by 2.
// Keep a display-only history in world coordinates, independent of scrolling,
// the graphics mode, and which of the two removal tools made the change.
#ifdef __APPLE__
#include <sys/xattr.h>
static const char lawn_attr[]="local.atrain.arm64.cleared-rails.v1";
#endif
enum { LAND_CELLS=64*112 };
static uint8_t last_land[2*LAND_CELLS],cleared_lawn[LAND_CELLS/8],storage[LAND_CELLS];
void mr_storage_open(const char *path){
    invalidate_terrain();
    memset(last_land,0,sizeof last_land);
    memset(storage,0,sizeof storage);
#ifdef __APPLE__
    if(path&&getxattr(path,lawn_attr,cleared_lawn,sizeof cleared_lawn,0,0)==sizeof cleared_lawn)return;
#endif
    memset(cleared_lawn,0,sizeof cleared_lawn);
}
void mr_storage_save(const char *path){
#ifdef __APPLE__
    // Optional Finder metadata on the newly saved document. Keep the
    // original resource fork byte-compatible with the classic game.
    if(!path)return;
    for(unsigned i=0;i<sizeof cleared_lawn;i++)if(cleared_lawn[i]){
        if(setxattr(path,lawn_attr,cleared_lawn,sizeof cleared_lawn,0,0))
            fprintf(stderr,"Cannot save cleared-land display metadata\n");
        return;
    }
    // Overwriting a save after reusing the last cleared lot.
    removexattr(path,lawn_attr,0);
#endif
}
static int yard_tile(unsigned raw){
    return raw==2||raw==255||(raw>=280&&raw<=287);
}
static int ground_or_trees(unsigned raw){
    return raw<=1||(raw>=192&&raw<202);
}
// A residential lot is repainted by QuickDraw in its own area. The
// exception is a neighbouring rail end, whose buffer needs a new inset.
static int local_growth(const uint8_t *map,int cell,unsigned old,unsigned raw){
    if(raw<160||raw>=176)return 0;
    if(old>=160&&old<176)return 1;
    if(old>1)return 0;
    for(int dir=0;dir<8;dir++){
        int other=mr_next_cell(cell,dir);
        if(other>=0&&(mr_track_ports(mr_track_raw(map,other))&(1u<<(dir^4))))return 0;
    }
    return 1;
}
void mr_storage_update(const uint8_t *map){
    if(!map||!memcmp(last_land,map,sizeof last_land))return;
    // Residential growth repaints a single lot. A load transfer keeps
    // the same yard floor. Neither changes the station or rail geometry.
    for(int cell=0;cell<LAND_CELLS;cell++){
        unsigned old=mr_track_raw(last_land,cell),raw=mr_track_raw(map,cell);
        if(old==raw)continue;
        if(ground_or_trees(old)&&ground_or_trees(raw))continue;
        if(local_growth(map,cell,old,raw))continue;
        if(yard_tile(old)&&yard_tile(raw)&&!(cleared_lawn[cell/8]&(1u<<(cell&7))))continue;
        invalidate_terrain();
        break;
    }
    memset(storage,0,sizeof storage);
    for(int cell=0;cell<LAND_CELLS;cell++){
        unsigned raw=mr_track_raw(map,cell),bit=1u<<(cell&7);
        if(raw!=2)cleared_lawn[cell/8]&=~bit;
        else{
            unsigned old=mr_track_raw(last_land,cell);
            // Both platform ends and the centre become owned land. A
            // nearby station must not immediately pave these lots again.
            if(mr_track_ports(old)||(old>=256&&mr_station_tile(old-4)))cleared_lawn[cell/8]|=bit;
        }
        // Station centre, both sizes. Search the same eight rings as
        // freight handling, using doubled X on the staggered grid.
        if(!((raw>=264&&raw<268)||(raw>=272&&raw<276)))continue;
        int sy=cell/64,sx=2*(cell%64)+(sy&1);
        for(int y=sy-16;y<=sy+16;y++){
            if((unsigned)y>=112)continue;
            int reach=16-abs(y-sy);
            for(int u=sx-reach;u<=sx+reach;u+=2){
                if((unsigned)u>=128)continue;
                int lot=y*64+u/2;
                if(mr_track_raw(map,lot)==2)storage[lot]=1;
            }
        }
    }
    memcpy(last_land,map,sizeof last_land);
}
static int paved_storage(unsigned one_based){
    unsigned i=one_based-1;
    return i<LAND_CELLS&&storage[i]&&!(cleared_lawn[i/8]&(1u<<(i&7)));
}
