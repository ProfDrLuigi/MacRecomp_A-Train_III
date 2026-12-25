/* Rail centre and half chord in projected tile pixels. These anchors are
 * shared by the atlas compiler and SDL, including the two ends of a bend. */
#ifndef MR_RAIL_GEOMETRY_H
#define MR_RAIL_GEOMETRY_H
#include <math.h>
typedef struct { double x,y,ux,uy,vx,vy,z; } MRRailPose;
static inline const int *mr_rail_chord(unsigned tile){
    static const int chord[12][4]={
        {0,0,0,8},{4,-2,4,6},{0,0,8,4},{4,-2,12,2},
        {0,0,16,0},{-4,-2,12,-2},{0,0,8,-4},{-4,-2,4,-6},
        {-4,2,4,6},{-4,2,12,2},{4,2,12,-2},{4,2,4,-6}
    };
    return chord[(tile-298)%12];
}
// Empty freight sprites were originally only 10..16 pixels high. Give
// their deck headroom in the atlas without moving it off the rail axis.
static inline int mr_rail_padding(unsigned tile){return tile>=346&&tile<358?3:0;}
static inline int mr_rail_height(unsigned tile){
    /* Original draw routine's rail baseline, not the opaque bounds. */
    static const int height[3][12]={{22,23,19,18,16,18,19,23,18,15,15,18},
        {15,16,14,13,10,13,14,16,12,11,11,12},{20,20,17,18,15,18,17,20,16,15,15,16}};
    unsigned k=(tile-298)%12, row=tile<346?0:tile<358?1:2;
    return height[row][k]+mr_rail_padding(tile);
}
// A diagonal cell is the shortest straight. Keep its coupler spacing
// for every heading, measuring length before the isometric Y projection.
#define MR_HALF_PITCH (8.0 * 1.4142135623730951)
static inline MRRailPose mr_car_pose(double dx,double dy){
    double length=hypot(dx,2*dy);
    if(dx<0){dx=-dx;dy=-dy;}
    dx/=length;dy=2*dy/length;
    double half=MR_HALF_PITCH-.29;
    MRRailPose g={16,16,dx*half,dy*half*.5,-dy*3.65,dx*1.825,.93};
    return g;
}
static inline MRRailPose mr_rail_pose(unsigned tile){
    const int *c=mr_rail_chord(tile);
    return mr_car_pose(c[2],c[3]);
}
// The moving curve and the pre-rendered straight share one night palette.
typedef struct { unsigned r,g,b; int glass; } MRRailColor;
static inline MRRailColor mr_rail_night(unsigned tile,unsigned r,unsigned g,unsigned b){
    int passenger=tile<346;
    int glass=passenger&&((b>r+35&&b>g+9&&r>31&&r<104&&g>83&&b<169)||
                          (r>242&&g>172&&b<150));
    MRRailColor c;
    c.glass=glass;
    c.r=glass?255:(unsigned)((passenger?.46:.30)*r+3.5);
    c.g=glass?(unsigned)fmin(255,159.5+.69*g):(unsigned)((passenger?.51:.36)*g+4.5);
    c.b=glass?(unsigned)(41.5+.58*g):(unsigned)((passenger?.64:.49)*b+12.5);
    return c;
}
#ifdef __cplusplus
extern "C"
#endif
const unsigned char *mr_render_buffer(int dir);
#ifdef __cplusplus
extern "C"
#endif
const unsigned char *mr_render_car(unsigned tile,const MRRailPose *pose);
#ifdef __cplusplus
extern "C"
#endif
const unsigned char *mr_render_car_small(unsigned tile,const MRRailPose *pose);
#endif