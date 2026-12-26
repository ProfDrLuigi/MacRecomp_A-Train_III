// Track ports in world space, clockwise from north. The game's ground
// layer is a staggered 64 x 112 grid of big-endian QuickDraw tile IDs.
#ifndef MR_RAIL_TOPOLOGY_H
#define MR_RAIL_TOPOLOGY_H
#include <stdint.h>
static inline unsigned mr_track_ports(unsigned raw){
    if(raw<64||raw>=100)return 0;
    if(raw>=96)return 0x11u<<(raw%2?3:1);
    int i=raw<68?raw-64:raw-68;
    unsigned ports=i<4||i>=12?0x11u<<((4-i%4)%4):0;
    if(i>=4){
        int j=(i-4+(i>=20?3:0))%8;
        ports|=(1u<<((8-j)%8))|(1u<<((11-j)%8));
    }
    return ports;
}
static inline unsigned mr_track_raw(const uint8_t *map,int cell){
    return map[2*cell]*256u+map[2*cell+1];
}
// Exact end of a simulation chord, measured from the projected cell centre.
// These are half the differences between adjacent cell centres. The
// extra rail overdraw in the atlas is only for overlapping tile seams.
typedef struct { int x,y; } MRTrackEnd;
static inline MRTrackEnd mr_track_end(int d){
    static const MRTrackEnd end[8]={{0,-8},{8,-4},{16,0},{8,4},{0,8},{-8,4},{-16,0},{-8,-4}};
    return end[d&7];
}
// World-space centre sprite of the selected three-lot platform. The
// guest's button order is neither clockwise nor the order of PICT 209.
static inline unsigned mr_station_slot(unsigned choice){
    static const unsigned offsets[4]={0,3,1,2};
    return (choice<4?260:268)+offsets[choice&3];
}
// Outward normal of the platform, in the same projection as the rails.
static inline MRTrackEnd mr_station_side(unsigned slot){
    static const int direction[4]={5,3,1,7};
    return mr_track_end(direction[slot&3]);
}
static inline int mr_next_cell(int cell,int d){
    if((unsigned)cell>=64*112)return -1;
    MRTrackEnd e=mr_track_end(d);
    int y=cell/64,v=y+e.y/4,w=2*(cell%64)+(y&1)+e.x/8;
    return (unsigned)v<112&&(unsigned)w<128?v*64+w/2:-1;
}
static inline int mr_end_inset(const uint8_t *map,int cell,int world){
    int other=mr_next_cell(cell,world);
    if(other<0)return 0;
    unsigned n=mr_track_raw(map,other);
    return (n>=128&&n<=175)||(n>=216&&n<=241)||(n>=248&&n<=250)||
           (n>=255&&n<=287)||(n>=390&&n<=393);
}
static inline MRTrackEnd mr_inset_vector(int d){
    MRTrackEnd e=mr_track_end(d);
    return (MRTrackEnd){e.x==16?6:e.x==-16?-6:e.x/2,e.y==8?3:e.y==-8?-3:e.y/2};
}
static inline unsigned mr_buffer_ends(const uint8_t *map,int cell,int turn){
    if(cell<0||cell>=64*112)return 0;
    unsigned mask=mr_track_ports(mr_track_raw(map,cell)),ends=0;
    for(int d=0;d<8;d++)if(mask&(1u<<d)){
        int other=mr_next_cell(cell,d);
        if(other<0)continue;
        unsigned next=mr_track_raw(map,other);
        // 254 is a portal for off-map services, not a dead end.
        if(next!=254&&!(mr_track_ports(next)&(1u<<(d^4))))
            ends|=1u<<((d+2*turn)&7);
    }
    return ends;
}
#endif
