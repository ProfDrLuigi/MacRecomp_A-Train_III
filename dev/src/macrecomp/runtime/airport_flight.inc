/* Airport ground tracks use the same staggered half-columns as the map.
 * A complete strip runs southwest from 412 to 415, with a taxiway at 414.
 * Read the live map so imported scenarios and new editor layouts both work. */
static int complete_runway(const uint8_t *map,int cell){
    if(cell<0||mr_track_raw(map,cell)!=412)return 0;
    for(int i=1;i<=8;i++){
        cell=mr_next_cell(cell,5);
        unsigned expected=i==8?415:i==4?414:413;
        if(cell<0||mr_track_raw(map,cell)!=expected)return 0;
    }
    return 1;
}

static int runway_start(const uint8_t *map,int previous){
    if(!map)return -1;
    if(complete_runway(map,previous))return previous;
    for(int cell=0;cell<64*112;cell++)
        if(complete_runway(map,cell))return cell;
    return -1;
}

static double flight_ease(double t){
    t=fmin(1.,fmax(0.,t));
    return t*t*(3.-2.*t);
}

// An arrival and the subsequent departure count as two movements.
// Schedule once per visit, independently of camera position and frame rate.
static int next_rescue(void){
    return 7+(int)((SDL_GetPerformanceCounter()>>7)%7);
}
#include "airport_rescue.h"
typedef struct {
    int kind,fire_side;
    double response;
    double x,y,vx,vy,height,gear,pitch;
} AirportFlight;

static int airport_flight(int cell,double elapsed,int turn_back,int kind,int rescue,unsigned paint,AirportFlight *plane){
    // Use the approach with more room before the edge of this particular map.
    int row=cell/64,column=2*(cell%64)+(row&1);
    int northeast=128-column<row?128-column:row;
    int southwest=column-8<104-row?column-8:104-row;
    double step=16.*M_SQRT2;
    double length=8.*step;
    // Allow room for projected height and wings even if the departing
    // aircraft is heading towards the bottom of a rotated map.
    double cruise=kind==3?112.:76.;
    double margin=2.*M_SQRT2*(cruise+20.);
    double inbound=step*fmax(northeast,southwest)+margin;
    double outbound=turn_back?inbound:step*fmin(northeast,southwest)+margin;
    // Use the same speed for the glide, braking distance and takeoff.
    // Response and hold times stay in seconds regardless of livery.
    double speed=paint%JET_PAINTS==RED_WHITE_JET?32.:48.,touchdown=step;
    // Stop short of the midfield taxiway to leave the fire engine room.
    double stop=rescue?length*.5-RESCUE_STOP:turn_back?length-15.:length*.5;
    double roll=2.*(stop-touchdown)/speed;
    double hold=turn_back?4.:2.;
    double response=elapsed-(inbound+touchdown)/speed-roll;
    double t=response-hold;
    if(rescue)t-=fmin(RESCUE_DURATION,fmax(0.,response));
    plane->response=response;
    plane->fire_side=rescue?(northeast>=southwest?1:-1):0;
    if(t>hold+roll+(outbound+touchdown)/speed)return 0;

    // Mirror the braking profile for takeoff. Straight departures stop
    // at midfield and use the other half of the runway for acceleration.
    double moving=fmax(0.,fabs(t)-hold);
    double ground=fmin(roll,moving);
    double flying=fmax(0.,moving-roll)*speed;
    double distance=.5*speed*ground*ground/roll+flying;
    double along=stop+(!turn_back&&t>0?distance:-distance);
    double across=0.,angle=0.;
    if(turn_back){
        // Roll through a semicircle and merge back onto the centre line.
        angle=M_PI*flight_ease((t+1.8)/3.6);
        double radius=3.6;
        across=radius*((rescue?1.:0.)-cos(angle))*flight_ease(1.-distance/42.);
        along+=radius*sin(angle);
    }

    double direction=northeast>=southwest?1.:-1.;
    if(direction<0){column-=8;row+=8;}
    double ux=-direction*M_SQRT1_2,uy=-ux;
    plane->x=16.*(column-64)+ux*along-uy*across;
    plane->y=16.*(row-56)+uy*along+ux*across;
    plane->vx=ux*cos(angle)-uy*sin(angle);
    plane->vy=uy*cos(angle)+ux*sin(angle);
    plane->kind=kind;
    double climb=t<0?.21:.28;
    double rise=climb*flying*flying/(flying+14.);
    plane->height=cruise*tanh(rise/cruise);
    plane->gear=1.-flight_ease((flying-48.)/65.);
    plane->pitch=(t<0?.065:.115)*flight_ease((moving-roll+.65)/.65)
                 *(1.-flight_ease(flying/260.));
    return 1;
}
