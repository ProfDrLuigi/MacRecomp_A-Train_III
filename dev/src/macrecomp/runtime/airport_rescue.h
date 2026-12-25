#pragma once
// The CG scene covers the truck on the apron as well as the aircraft.
enum { JET_PAINTS=7, RED_WHITE_JET=3, HELICOPTERS=4 };
enum { RESCUE_DURATION=15, RESCUE_RADIUS=40, RESCUE_PIXELS=2*RESCUE_RADIUS*8 };
#define BAY_DISTANCE (16.*M_SQRT2)
#define RESCUE_STOP 23.
#define FOAM_START 4.2
#define FIRE_OUT 8.5
#define BAY_CLOSED 14.5
#ifdef __cplusplus
extern "C" {
#endif
const unsigned char *mr_render_rescue(double,double,double,double,int,int,double);
const unsigned char *mr_render_firehouse(int turn,int night,double response);
#ifdef __cplusplus
}
#endif
