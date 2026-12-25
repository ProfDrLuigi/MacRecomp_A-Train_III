// Runtime profiles use the same roof, side panels, glazing and wheelsets
// as the atlas compiler. The wagon is redrawn from its two current couplers.
#include <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "macrecomp/rail_geometry.h"
#include "airport_rescue.h"
namespace {
using namespace std;
#include "map_primitives.hpp"
// A worker draws into its own bitmap. AppKit and SDL stay on the main thread.
static thread_local uint8_t surface[256][256][4];
struct Bitmap {
    CGContextRef context=nullptr;
    ~Bitmap(){ if(context)CGContextRelease(context); }
};
template<size_t N> static bool begin_frame(uint8_t (&pixels)[N][N][4]){
    static thread_local Bitmap storage;
    CGContextRef &bitmap=storage.context;
    if(!bitmap){
        auto space=CGColorSpaceCreateDeviceRGB();
        bitmap=CGBitmapContextCreate(pixels,N,N,8,4*N,space,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(space);
        if(!bitmap)return false;
        const int scale=N==128?4:8;
        CGContextTranslateCTM(bitmap,0,N);CGContextScaleCTM(bitmap,scale,-scale);
    }
    ctx=bitmap;
    memset(pixels,0,sizeof pixels);
    CGContextSaveGState(ctx);
    return true;
}
static bool begin_frame(){return begin_frame(surface);}
#include "car_model.hpp"
}
template<size_t N> static const unsigned char *draw_car(uint8_t (&pixels)[N][N][4],unsigned tile,const MRRailPose *pose){
    if(!begin_frame(pixels))return nullptr;
    auto g=*pose;
    CGContextTranslateCTM(ctx,g.x,g.y);
    CGContextScaleCTM(ctx,1,g.z);
    car_model(tile,(tile-298)/12,{0,0},{g.ux,g.uy/g.z},{g.vx,g.vy/g.z});
    CGContextRestoreGState(ctx);
    return pixels[0][0];
}
extern "C" const unsigned char *mr_render_car(unsigned tile,const MRRailPose *pose){
    return draw_car(surface,tile,pose);
}
extern "C" const unsigned char *mr_render_car_small(unsigned tile,const MRRailPose *pose){
    static thread_local uint8_t pixels[128][128][4];
    return draw_car(pixels,tile,pose);
}

// Coordinates are in the tower sprite, with eight units of headroom
// above the roof so the aerial and the beacon's halo never get clipped.
extern "C" const unsigned char *mr_render_tower(double seconds,int night){
    if(!begin_frame())return nullptr;
    CGContextTranslateCTM(ctx,0,8);
    double angle=seconds*1.57079632679;
    P u={cos(angle),.5*sin(angle)},v={-sin(angle),.5*cos(angle)};
    P base={17.13,1.9};
    line({base.x,3.35},base,.52,0x414347);
    line({base.x-.1,3.35},base-P{.1,0},.17,0xe5dcc4);
    box(base,u*3.1,v*.42,1.05,night?0x9ca7bb:0xfff9df,night?0x525e70:0x9ea6ad,night?0x465063:0x767d85);
    for(double sign:{-1.,1.})
        box(base+u*(sign*2.85),u*.38,v*.43,1.07,0xff7151,0xe03c25,0xa52b1a);
    double pulse=.5+.5*cos(seconds*3.14159265359);
    for(int i=1;i<=9;i++){
        double d=1.2+i*.33;
        oval(11.13,.42,d,d,0xff210a,(night?.12:.07)*pulse);
    }
    oval(11.13,.42,1.23,1.23,0xa30904);
    oval(11.13,.36,1.05,1.05,0xff2813);
    oval(11.04,.24,.42,.42,0xffefb5,.64+.36*pulse);
    CGContextRestoreGState(ctx);
    return surface[0][0];
}

// The inner face of each black pad is exactly at c. Build once per
// direction, with the same gauge and isometric projection as the tracks.
extern "C" const unsigned char *mr_render_buffer(int dir){
    if(!begin_frame())return nullptr;
    double angle=dir*3.141592653589793/4;
    P u={sin(angle),-.5*cos(angle)},v={cos(angle),.5*sin(angle)},c={16,16};
    for(double sign:{-1.,1.}){
        P foot=c+v*(sign*1.95);
        box(foot+u*1.35,u*2.2,v*.39,.51,0x596068,0x34363a,0x23252b);
        P top=foot+u*1.06-P{0,3.25};
        for(double f:{.1,3.14}){
            P p=foot+u*f-P{0,.42};
            line(p,top,1.02,0x181b1e);
            line(p,top,.65,0x51585a);
            line(p-P{0,.21},top-P{0,.21},.12,0xa9a8a2);
        }
    }
    P bar=c+u*(.61+.30)-P{0,2.54};
    box(bar,u*.42,v*3.68,1.21,0xeee7d9,0xacb1ab,0xe6ddc9);
    for(double j:{-2.85,0.,2.85})
        box(bar+v*j,u*.45,v*(j==0?.58:.76),1.22,0xff775a,0x9d251b,0xd73020);
    for(double j:{-1.95,1.95}){
        P p=bar+v*j-u*.61-P{0,.11};
        box(p,u*.3,v*.46,.96,0x585858,0x28272a,0x12141a);
    }
    CGContextRestoreGState(ctx);
    return surface[0][0];
}

// World-space silhouettes are projected along the current heading. Height,
// wing articulation and rotor phase are independent of the map projection.
namespace {
struct Airframe{
    double x,y,bank,time,pitch,gear;
    bool night;
    P at(double f,double s,double z=0)const{
        double forward=f*cos(pitch)-z*sin(pitch);
        double height=f*sin(pitch)+z*cos(pitch);
        return {forward*x-s*y*cos(bank),.5*(forward*y+s*x*cos(bank))-height-s*sin(bank)};
    }
    void disc(P p,double w,double h,Col c,double a=1)const{
        oval(p.x,p.y,w,h,c,a);
    }
    void beacon(P p,Col c)const{
        disc(p,.98,.80,c,.14);disc(p,.55,.44,c,.5);disc(p,.26,.23,0xfffcdd);
    }
    void bird(int kind)const{
        bool owl=kind==2,falcon=kind==1;
        double phase=time*(owl?17:falcon?26:14);
        double pulse=clamp(2.5*sin(time*(falcon?1.31:.87))-1.1,0.,1.);
        double flap=sin(phase)*pulse;
        double reach=(owl?5.8:falcon?6.7:8.1)*(1-.18*flap*flap);
        Col dark=owl?0x543931:0x241d21,mid=owl?0x927157:falcon?0x444956:0x5e4232;
        Col sun=owl?0xcdab7b:falcon?0x777e89:0x916842;
        double tail=owl?2.45:3.55;
        for(int i=-3;i<=3;i++){
            P t=at(-tail+.045*i*i,i*.235,.18);
            line(at(-.7,0),t,.38,dark);
            line(at(-.8,0),t+(at(.4,0)),.22,kind?mid:0xe9dac1);
        }
        for(int side:{-1,1}){
            double s=side*reach,z=flap*reach*.52;
            P shoulder=at(1.05,side*.2),elbow=at(.32,s*.38,z*.29);
            P wrist=at(falcon?1.65:1.04,s*.64,z*.54);
            P tip=at(falcon?-1.8:-.67,s,z);
            P back=at(-1.32,s*.51,z*.42);
            poly({shoulder,elbow,wrist,tip,back,at(-1.1,0)},dark);
            for(int j=0;j<9;j++){
                double t=j/9.;
                P toe=at(-1.7+.23*t,s*(.12+t*.51),z*(.09+.39*t));
                line(at(.22,s*(.09+t*.42),z*(.06+t*.33)),toe,.56,j%2?dark:mid);
            }
            int fingers=falcon?4:6;
            for(int j=0;j<fingers;j++){
                double t=(double)j/(fingers-1);
                P end=at((falcon?-1.86:.55)-2.36*t,s*(1.-t*(falcon?.34:.24)),z*(1-.28*t));
                line(wrist+at(-.86*t,0),end,.35,dark);
            }
            poly({shoulder,elbow,wrist,at(.03,s*.78,z*.72),back,at(-.95,0)},mid);
            line(shoulder,elbow,.24,sun);line(elbow,wrist,.18,sun);
            for(int i=1;i<=5;i++){
                double a=i*.095;
                line(at(.3,s*a,z*a*.6),at(-.68,s*(a+.06),z*(a+.04)*.7),.12,sun,.65);
            }
        }
        line(at(-1.32,0),at(1.08,0),1.3,dark);
        line(at(-1,0,.24),at(1,0,.22),.93,mid);
        disc(at(1.9,0,.19),.54,.29,0xf5b540);
        disc(at(1.34,0,.14),owl?1.61:1.08,owl?1.45:.98,dark);
        disc(at(1.39,0,.23),owl?1.41:.92,owl?1.24:.8,kind==0?0xf9eed7:sun);
        if(owl)for(int s:{-1,1}){
            poly({at(1,.29*s,.45),at(.68,.77*s,1.05),at(1.4,.61*s,.41)},dark);
            disc(at(1.8,.3*s,.18),.24,.21,0xfdd14b);
        }
    }
    void rotor(double f,double z,double radius,int blades,double speed)const{
        P hub=at(f,0,z);
        line(at(f,0,z-.95),hub,.33,0x303338);
        disc(hub,2*radius,radius,0x425969,.13);
        for(int k=0;k<blades;k++){
            double a=speed*time+k*2.*M_PI/blades;
            auto p=[&](double l){return at(f+l*cos(a),l*sin(a),z);};
            line(p(.15),p(radius),.29,0x233141,.79);
            line(p(radius-.62),p(radius),.32,0xffd341,.92);
        }
        disc(hub,.73,.60,0xacb6c4);
    }
    void rotorcraft(unsigned variant)const{
        unsigned model=variant%HELICOPTERS;
        if(model==3){
            // Heavy transport. Counter-rotating tandem rotors, raised aft
            // pylon, wheeled landing gear and twin sponsons.
            for(int s:{-1,1})for(int a:{-1,1}){
                line(at(a*3.65,s*1.),at(a*3.65,s*1.5,-1.35),.21,0x33394c);
                disc(at(a*3.65,s*1.5,-1.38),.71,.78,0x17232b);
            }
            line(at(-5.3,0),at(4.53,0),3.7,0x384239);
            line(at(-5.3,0,.62),at(4.5,0,.62),3.57,0x727e50);
            for(int s:{-1,1}){
                line(at(-4.3,s*1.65,-.12),at(3.2,s*1.65,-.12),.98,0x566245);
                for(int j=0;j<5;j++)disc(at(j*1.44-3.1,s*1.73,.95),.71,.73,0x172e3b);
                line(at(-5.53,s*1.49,1.66),at(-3.2,s*1.49,1.55),1.,0x485044);
                disc(at(-5.53,s*1.49,1.66),.65,.63,0x282e31);
            }
            disc(at(5.3,0,.76),2.3,2.52,0x132f42);
            disc(at(5.54,0,1.22),1.86,.8,0x6a919f);
            line(at(-5.,0,1.),at(-5.,0,3.54),1.81,0x68784c);
            line(at(4.,0,1.),at(4.,0,2.64),1.71,0x879263);
            rotor(-5.,4.46,6.45,3,-19.);rotor(4.,3.55,6.45,3,19.);
            if(fmod(time,1.18)<.12)beacon(at(-5.68,0,3.75),0xff2020);
            return;
        }
        for(int s:{-1,1}){
            if(model!=1&&s*x>=0)continue;
            line(at(-2,s*.98,-.84),at(2.2,s*.98,-.84),.21,0x28303a);
            for(int i:{-1,1})line(at(i,s*.5),at(i,s*.98,-.84),.15,0x2d3946);
        }
        if(model==1){
            // Bell 47 style bubble canopy, exposed frame and short tanks.
            for(int s:{-1,1}){
                line(at(-.25,s*.7,.02),at(-7.35,0,.91),.14,0x77412e);
                line(at(-.25,s*.7,1.63),at(-7.35,0,1.16),.15,0xde5523);
                for(int j=0;j<7;j++){
                    auto joint=[&](int i){
                        double t=i/7.;
                        return at(-.25-t*7.1,s*.7*(1.-t),i%2?1.63-.47*t:.02+.89*t);
                    };
                    line(joint(j),joint(j+1),.115,0xaa391b);
                }
                line(at(-1.16,s*.68,1.44),at(-.12,s*.68,1.54),.76,0xe8521e);
            }
            line(at(-.84,0,.1),at(.91,0,.1),1.48,0x4f5151);
            disc(at(1.38,0,.71),3.54,3.13,0x193b4f);
            disc(at(1.68,0,1.05),2.83,1.99,0x609ab5);
            disc(at(1.95,-.2,1.62),1.43,.46,0xcaeef5);
            line(at(.22,0,-.28),at(2.45,0,-.28),.53,0xf57b2f);
            P hub=at(-7.36,0,1.05),b=at(cos(32*time),0,sin(32*time));
            line(hub-b,hub+b,.19,0x263344);
            disc(hub,.44,.44,0xffd353);
            line(at(0,0,.76),at(0,0,2.83),.25,0x394252);
            rotor(0,2.9,6.63,2,24.);
            if(fmod(time,1.18)<.12)beacon(at(-7.36,0,1.1),0xff2929);
            return;
        }
        bool rescue=model==2;
        Col body=rescue?0xffd31c:0xf35c30;
        poly({at(-1,-.72),at(-8,-.25,.84),at(-8,.25,.84),at(-1,.72)},rescue?0xeea114:0xb72d1f);
        line(at(-1,0,.6),at(-8,0,1.05),.28,rescue?0xe33618:0xffedcd);
        poly({at(-8,0,.86),at(-8.66,0,2.77),at(-7.93,0,2.49),at(-6.77,0,.71)},body);
        double r=time*30;
        P tail=at(-8,.18,1.4),blade=at(1.19*cos(r),0,1.19*sin(r));
        if(rescue){
            disc(tail,2.77,2.77,body);disc(tail,2.,2.,0x22303d);
            line(tail-blade*.7,tail+blade*.7,.16,0xabc4d3);
        }else line(tail-blade,tail+blade,.16,0x22303d);
        disc(tail,.38,.38,0xffcf3c);
        line(at(-1.6,0),at(1.7,0),2.68,rescue?0xad6d13:0x781e15);
        line(at(-1.6,0,.36),at(1.7,0,.36),2.78,body);
        line(at(-.8,0,.94),at(1.7,0,.94),2.06,rescue?0xffe747:0xffe6ba);
        disc(at(2.2,0,.53),2.35,2.16,0x15344a);
        disc(at(2.35,-.11,1.05),1.64,.72,0x5494a5);
        for(int s:{-1,1})for(int j=0;j<2;j++)
            line(at(-1.62+1.26*j,1.13*s,.56),at(-.64+1.26*j,1.13*s,.56),.81,0x193952);
        if(rescue){
            line(at(-1.65,0,1.74),at(.46,0,1.74),.78,0xf29a14);
            line(at(-1.6,0,1.83),at(-1.,0,1.83),.64,0x57616a);
            for(int s:{-1,1})line(at(-2.51,s*.73,.43),at(-2.12,s*.73,1.15),.51,0xd73116);
        }
        double nearSide=x>0?1.:-1.;
        for(int i:{-1,1})line(at(i,nearSide*1.17,-.55),at(i,nearSide*1.22,-1.34),.16,0x2d3946);
        line(at(-2,nearSide*1.22,-1.34),at(2.2,nearSide*1.22,-1.34),.21,0x28303a);
        rotor(0,2.55,7.7,rescue?5:4,22.);
        if(fmod(time,1.18)<.12)beacon(at(-8,0,2.6),0xfe2312);
    }
    void plane(bool small,unsigned paint)const{
        // Airline-inspired palettes, with our own geometry and tail motifs.
        struct Livery {Col trim,accent,belly,crown;bool bands;};
        static constexpr Livery schemes[JET_PAINTS]={
            {0x1558aa,0xffdc5d,0x5b6d84,0xfffef3,false},
            {0x142958,0xffc526,0x112658,0xfffef8,false}, // navy and gold
            {0x17a25d,0xffde30,0x9caea3,0xffffff,true}, // island stripes
            {0xec402f,0xffebaf,0x981e26,0xfffdfa,false},
            {0xf4b616,0x134575,0xa29675,0xffffff,true},
            {0x027c84,0xffa220,0x065363,0x8cdfdc,false},
            {0x3086df,0xffcb22,0x7890ae,0xffffff,true}
        };
        auto scheme=schemes[paint%JET_PAINTS];
        Col trim=scheme.trim;
        auto wing=[&](int side){
            double span=side*(small?7.4:10.8),z=small?1.2:0;
            P a=at(small?1.58:1.92,0,z),b=at(small?1.45:-3.24,span,z+.56);
            P c=at(small?-.41:-4.49,span,z+.56),d=at(small?-.47:-2.16,0,z);
            poly({a,b,c,d},0x9caab7);
            poly({a+P{0,-.2},b+P{0,-.2},c+P{0,-.17},d+P{0,-.2}},0xe5eaf0);
            line(a,b,.19,0xffffff);line(b,c,.34,trim);
            if(!small){
                double e=span*.43;
                line(at(-.75,e,-.46),at(1.2,e,-.46),1.47,0x243b52);
                line(at(-.83,e,-.18),at(1.1,e,-.18),1.35,trim);
                line(at(-.73,e,.12),at(.84,e,.12),.28,scheme.accent);
                disc(at(1.23,e,-.36),.79,.95,0x203040);
                line(c,at(-3.92,span,1.48),.25,trim);
            }else line(at(.2,side*.67,-.4),at(.23,span*.62,1.51),.112,0x767d85);
            if(night||fmod(time,1.39)<.13)beacon(b,side>0?0x2eeb8b:0xfe3526);
        };
        double l=small?5.5:10.35,w=small?.94:1.38;
        for(int s:{-1,1}){
            P a=at(-l*.68,0,.2),b=at(-l*.92,s*l*.4,.47),c=at(-l*1.04,s*l*.4,.47);
            poly({a,b,c,at(-l,0,.21)},0xdadfe2);line(b,c,.19,trim);
        }
        if(gear>0){
            // Extend the main gear and nose strut below the fuselage.
            auto wheel=[&](double f,double side){
                double drop=(small?1.55:2.25)*gear;
                P axle=at(f,side,.31-drop);
                line(at(f,side*.54),axle,.21,0x394659);
                disc(axle,.72*gear,.62*gear,0x152033);
                disc(axle,.25*gear,.23*gear,0x9caab7);
            };
            for(int side:{-1,1})wheel(-.14*l,side*w*1.35);
            wheel(.66*l,0);
        }
        if(!small){wing(-1);wing(1);}
        P tail=at(-l*.93,0),nose=at(l*.85,0);
        line(at(-l*.66,0),nose,w*1.99,scheme.belly);
        poly({tail,at(-l*.49,-w),at(-l*.49,w)},0xbed0db);
        line(at(-l*.68,0,.38),nose+P{0,-.43},w*1.85,0xc0d0da);
        line(at(-l*.71,0,.82),nose+P{0,-.79},w*1.36,scheme.crown);
        disc(nose+P{0,-.23},w*2.15,w*1.75,0xe9eff5);
        int face=x>0?1:-1;
        if(scheme.bands&&!small){
            // Wrap each band over the crown and down both sides. The
            // projected cross section foreshortens with the aircraft.
            for(double f=-6.66;f<7.64;f+=2.31){
                for(int s:{-1,1}){
                    P a=at(f,0,1.63);
                    for(int j=1;j<=6;j++){
                        double angle=j*.325;
                        P b=at(f,s*w*.91*sin(angle),.27+1.36*cos(angle));
                        double width=.56;
                        P q=at(width,0);
                        poly({a-q,a+q,b+q,b-q},trim,s==face?1.:.88);
                        a=b;
                    }
                }
            }
        }else{
            line(at(-l*.74,face*w,.03),at(l*.81,face*w,.03),.48,trim);
            line(at(-l*.72,face*w,-.16),at(l*.79,face*w,-.16),.17,scheme.accent);
        }
        for(int i=0;i<(small?3:14);i++){
            P p=at(-l*.54+i*(small?1.6:.93),face*w,.43);
            disc(p,small?1.05:.36,small?.7:.33,0x173853);
        }
        line(at(l*.76,-w*.65,.93),at(l*.76,w*.65,.93),small?.64:.44,0x143352);
        poly({at(-l*.61,0,.67),at(-l*.92,0,small?2.61:4.15),at(-l*1.03,0,small?2.68:4.12),at(-l*.95,0,.49)},trim);
        if(!small&&(paint%JET_PAINTS)==1){
            poly({at(-l*.78,0,1.24),at(-l*.96,0,2.98),at(-l*.91,0,1.21)},scheme.accent);
        }else{
            line(at(-l*.86,0,1.81),at(-l*.94,0,2.27),.36,scheme.accent);
            if(!small)disc(at(-l*.92,0,2.15),1.04,.94,scheme.accent);
        }
        if(small){
            wing(-1);wing(1);
            P hub=at(l,0,.41),q=at(0,1.21*cos(28*time),1.21*sin(28*time));
            line(hub-q,hub+q,.19,0x39404a,.73);disc(hub,.38,.38,trim);
        }
        if(night)beacon(at(l*.98,0,.28),0xfff0ac);
    }
};
}
extern "C" const unsigned char *mr_render_flyer(int kind,double x,double y,double time,int dark,double pitch,double gear,int variant){
    if(!begin_frame())return nullptr;
    CGContextTranslateCTM(ctx,16,16);
    CGContextSetLineCap(ctx,kCGLineCapRound);
    double bank=(kind<3?.16:.045)*sin(time*1.37)*(1.-gear);
    Airframe f={x,y,bank,time,pitch,gear,dark!=0};
    if(kind<3)f.bird(kind);
    else if(kind==5)f.rotorcraft((unsigned)variant);
    else f.plane(kind==4,(unsigned)variant);
    CGContextRestoreGState(ctx);
    return surface[0][0];
}

// Local axes point along the runway and out through the door. The front
// wall and portal use the same scale for drawing and cab occlusion.
static constexpr double hallScale=.81,hallHeight=.70,truckScale=.608;
// Match the flatter roof lines of the adjacent terminal. Use the same
// projection for the parapet, facade and portal clip, not for the road.
static constexpr double facadeSlope=.44,sideSlope=.39;
static_assert(7.35*hallScale*hallHeight > 5.63*truckScale, "Nozzle must fit through the door");
static constexpr double bayFront=7.5,bayWidth=8.7,bayHeight=10.4;
static double ramp(double s){
    s=clamp(s,0.,1.);return s*s*(3.-2.*s);
}
extern "C" const unsigned char *mr_render_firehouse(int turn,int night,double t){
    if(!begin_frame())return nullptr;
    CGContextTranslateCTM(ctx,16,22.5);
    CGContextScaleCTM(ctx,hallScale,hallScale);
    P d={M_SQRT1_2,M_SQRT1_2};
    for(int k=0;k<turn;k++)d={-d.y,d.x};
    P u={d.y,-facadeSlope*d.x},v={d.x,sideSlope*d.y},up={0,-hallHeight};
    auto p=[&](double l,double s,double z){return u*l+v*s+up*z;};
    auto colour=[&](Col day,Col dark){return night?dark:day;};
    Col wall=colour(0xf1dfc4,0x59617a),shade=colour(0xb7afa4,0x424964);
    Col red=colour(0xc23223,0x802629),trim=colour(0xfff3d9,0x81859b);
    Col slate=colour(0x5b636f,0x242b3d);
    constexpr double w=bayWidth,b=bayFront,h=bayHeight;
    double open=ramp((t+.1)/1.1)*(1.-ramp((t-13.35)/1.15));
    // Concrete apron continues to the midfield taxiway, below the sill.
    poly({p(-9.8,-9.6,0),p(9.8,-9.6,0),p(9.8,9.6,0),p(-9.8,9.6,0)},0x192331,.27);
    auto road=[&](double l,double s){
        return p(l,s,0)+P{0,d.y*(.5-sideSlope)*(s-b)};
    };
    double apron=15.2/hallScale;
    poly({p(-5.,6,0),p(5.,6,0),road(5.,apron),road(-5.,apron)},colour(0xbab5a9,0x52596c));
    for(int s:{-1,1})line(p(4.5*s,7.3,0),road(4.5*s,apron),.21,0xffcb43);
    auto block=[](P origin,P length,P width,double height,Col roof,Col left,Col right){
        box(origin,length,width,height*hallHeight,roof,left,right);
    };
    block({},u*w,v*b,h,shade,wall,shade);
    // Fluted metal cladding, raised sill, red fascia and clerestory.
    for(int side=0;side<2;side++){
        P axis=side?v:u,normal=side?u:v;
        double half=side?b:w;
        double face=(normal.y>0?1.:-1.)*(side?w:b);
        auto at=[&](double l,double z){return axis*l+normal*face+up*z;};
        auto panel=[&](double l,double r,double low,double high,Col c){
            poly({at(l,low),at(r,low),at(r,high),at(l,high)},c);
        };
        panel(-half,half,0,h,axis.x*axis.y>0?wall:shade);
        panel(-half,half,0,.62,slate);
        for(double x=-half+.35;x<half;x+=.55)line(at(x,.66),at(x,h),.08,0x5a554c,.26);
        panel(-half,half,h-1.6,h-.24,red);
        panel(-half,half,h-.28,h,trim);
        if(side||face<0){
            for(int j=-2;j<=2;j++){
                double x=j*2.6;
                panel(x-1.18,x+1.18,4.24,6.96,trim);
                panel(x-1.,x+1.,4.4,6.8,night&&j%2?0xffcd6c:0x274362);
                panel(x-1.,x+1.,6.4,6.75,0x526e89);
                line(at(x,4.4),at(x,6.8),.12,shade);
            }
            continue;
        }
        panel(-5.,5.,0,8.35,trim);
        panel(-4.64,4.64,0,8.,slate);
        panel(-4.34,4.34,.08,7.54,0x191d28);
        panel(-4.26,4.26,.08,1.08,0x414753);
        double bottom=.1+7.25*open;
        panel(-4.3,4.3,bottom,7.55,red);
        for(double i=bottom+.38;i<7.51;i+=.42)
            line(at(-4.25,i),at(4.25,i),.084,0x672129,.73);
        if(bottom<4.2)for(int j=-1;j<=1;j++){
            double x=j*2.72;
            panel(x-1.21,x+1.21,bottom+2.,bottom+3.26,trim);
            panel(x-1.08,x+1.08,bottom+2.12,bottom+3.13,0x263e57);
        }
        for(int s:{-1,1}){
            panel(s*5.45,s*7.58,.58,5.64,slate);
            panel(s*5.62,s*7.41,.63,5.46,night?0xffcd62:0x2a4662);
            for(double z=1.5;z<5.4;z+=1.)line(at(s*5.48,z),at(s*7.5,z),.12,shade);
            P a=at(s*4.86,8.49);
            oval(a.x,a.y,.83,.57,0xffe6aa);
            if(t>=0&&t<BAY_CLOSED&&((int)(7*t)&1)==(s>0)){
                oval(a.x,a.y,2.4,2.,0xff5400,.38);oval(a.x,a.y,.8,.67,0xffdd37);
            }
        }
        panel(-1.85,1.85,8.95,9.35,0xffdf8b);
    }
    // Parapet, standing seams, translucent skylight and exhaust housings.
    block(up*h,u*(w+.24),v*(b+.24),.32,trim,shade,slate);
    block(up*(h+.33),u*(w-.43),v*(b-.43),.06,colour(0x92969a,0x3c465e),slate,slate);
    for(double i=-7;i<=7;i+=1.4)line(p(i,-6.8,h+.4),p(i,6.8,h+.4),.1,slate,.55);
    block(p(-1,0,h+.42),u*2.22,v*5.6,.38,trim,shade,slate);
    block(p(-1,0,h+.81),u*1.94,v*5.35,.12,colour(0x6994ac,0x243e5c),shade,slate);
    for(int i=-4;i<=4;i+=2)line(p(-2.95,i,h+.96),p(.95,i,h+.96),.13,trim);
    for(int i:{-4,-1}){
        block(p(5.,i,h+.4),u*1.37,v*1.1,.98,shade,slate,slate);
        P a=p(5.,i,h+1.4);
        oval(a.x,a.y,1.52,.83,0x293848);
    }
    CGContextRestoreGState(ctx);
    return surface[0][0];
}

// The same aircraft-local projection is used for the nacelle, the truck
// and the foam arc. Keep the truck at the same texel density as the aircraft.
extern "C" const unsigned char *mr_render_rescue(double x,double y,double time,double pitch,
                                                  int dark,int side,double t){
    static uint8_t rescue[RESCUE_PIXELS][RESCUE_PIXELS][4];
    if(!begin_frame(rescue))return nullptr;
    CGContextTranslateCTM(ctx,RESCUE_RADIUS,RESCUE_RADIUS);
    CGContextSetLineCap(ctx,kCGLineCapRound);
    auto ease=ramp;
    Airframe f={x,y,0,time,pitch,1.,dark!=0};
    P engine=f.at(0,side*10.8*.43,-.36);
    double flame=ease(t+6.)*(1.-ease((t-5.)/(FIRE_OUT-5.)));
    double wind=ease(-t/2.);
    // The smoke trail bends upwards as the aircraft slows.
    for(int i=0;i<24;i++){
        double u=fmod(time*.58+i/24.,1.);
        double age=t-u*1.72;
        double a=ease(age+6.)*(1.-ease((age-5.)/(FIRE_OUT-5.)))*(1.-u);
        if(a<=0)continue;
        P p=engine+f.at(-u*(3.+19.*wind),sin(7.7*i+u*6.)*u*2.,1.4+u*(13.-8.*wind));
        double w=1.5+5.*u;
        oval(p.x,p.y,w,w*.88,i%3?0x323441:0x606572,a*.69);
    }
    if(flame>0){
        oval(engine.x,engine.y,9,6,0xff5300,flame*(dark?.49:.23));
        for(int i=0;i<9;i++){
            double u=fmod(time*2.7+i/9.,1.);
            P p=engine+f.at(-u*(1.+5.*wind),.7*sin(i*7.+time*9.),flame*u*4.);
            double w=(2.8-2.*u)*flame;
            oval(p.x,p.y,w,w*1.4,0xff4306,.95);
            oval(p.x,p.y+.25,w*.6,w*.91,i%2?0xffdf36:0xff9f14);
        }
        oval(engine.x,engine.y,1.8*flame,1.45*flame,0xfff7ad);
    }
    if(t>=.85&&t<13.55){
        // Reverse along the same taxiway after the nozzle shuts down.
        double in=ease((t-.85)/3.12)*(1.-ease((t-10.)/3.55));
        double angle=1.570796327*ease((in-.55)/.45);
        double a=-sin(angle),b=-side*cos(angle);
        P u=f.at(a,b),v=f.at(-b,a),up={0,-1};
        double inside=BAY_DISTANCE-bayFront*hallScale+5.25*truckScale;
        P base=f.at(RESCUE_STOP-5.*sin(angle),side*(inside+(4.-inside)*in),-2.25);
        auto at=[&](double l,double s,double z){return base+u*l+v*s+up*z;};
        CGContextSaveGState(ctx);
        // Clip the truck to the opening while it crosses the threshold.
        // Seen from the opposite side the entire hall is in front of it.
        P hall=f.at(RESCUE_STOP,side*BAY_DISTANCE,-2.25);
        P out=f.at(0,-side),along=f.at(1,0);
        out.y*=2*sideSlope;
        along.y*=2*facadeSlope;
        auto facade=[&](double l,double s,double z){return hall+(along*l+out*s+up*(z*hallHeight))*hallScale;};
        auto path=[](P q){CGContextAddLineToPoint(ctx,q.x,q.y);};
        CGContextBeginPath(ctx);
        if(out.y>0){
            P p=facade(-80,bayFront,0);
            CGContextMoveToPoint(ctx,p.x,p.y);
            path(facade(-4.3,bayFront,0));path(facade(-4.3,bayFront,7.35));
            path(facade(4.3,bayFront,7.35));path(facade(4.3,bayFront,0));
            path(facade(80,bayFront,0));path(facade(80,bayFront,-100));
            path(facade(-80,bayFront,-100));CGContextClip(ctx);
        }else{
            CGContextAddRect(ctx,CGRectMake(-50,-50,100,100));
            double w=along.y>0?bayWidth:-bayWidth,b=bayFront,h=bayHeight+.4;
            P p=facade(-w,b,h);
            CGContextMoveToPoint(ctx,p.x,p.y);
            path(facade(w,b,h));path(facade(w,b,0));path(facade(w,-b,0));
            path(facade(-w,-b,0));path(facade(-w,-b,h));CGContextEOClip(ctx);
        }
        CGContextSetAlpha(ctx,ease((t-.85)/.72)*ease((13.55-t)/.82));
        CGContextTranslateCTM(ctx,base.x,base.y);
        CGContextScaleCTM(ctx,truckScale,truckScale);
        CGContextTranslateCTM(ctx,-base.x,-base.y);
        CGContextBeginTransparencyLayer(ctx,nullptr);
        oval(base.x+.5,base.y+.2,11.,4.7,0x151c24,.35);
        Col red=dark?0xa82a24:0xdd3021,white=dark?0xadbaca:0xfff6df;
        box(at(0,0,.5),u*5.25,v*1.98,.83,0x51535c,0x222535,0x151b26);
        box(at(-1.6,0,1.1),u*3.49,v*1.95,2.52,red,0x901a1a,0xb7271d);
        box(at(3.43,0,1.1),u*1.64,v*1.93,2.93,red,0xc92822,0x9a1f25);
        box(at(3.45,0,2.48),u*1.69,v*1.97,1.31,0xb4e3ef,0x264960,0x15334a);
        box(at(3.42,0,3.83),u*1.78,v*2.02,.29,white,0xcdcece,0x8c95a6);
        box(at(-1.7,0,3.65),u*2.86,v*1.63,.18,0xc3cdd2,0x78838d,0x6a7280);
        double face=v.y>0?1.:-1.;
        for(int k=0;k<2;k++){
            double l=-3.4+2.55*k;
            line(at(l-1.,face*1.97,2.63),at(l+1.,face*1.97,2.63),1.22,0x929ca6);
            line(at(l-1.,face*1.97,2.86),at(l+1.,face*1.97,2.86),.23,white);
        }
        line(at(-5.,face*1.98,1.75),at(5.,face*1.98,1.75),.41,0xffdf42);
        for(double l:{-3.75,-1.34,3.5}){
            P p=at(l,face*1.99,.84);
            oval(p.x,p.y,1.56,1.86,0x121b26);oval(p.x,p.y,.74,.92,0x8b9aac);
        }
        for(int k:{-1,1}){
            P lamp=at(3.36,k*1.36,4.52);
            bool flash=(int(t*7)%2)==(k>0);
            oval(lamp.x,lamp.y,1.29,1.1,0x004cec);
            if(flash){
                oval(lamp.x,lamp.y,5.,4.3,0x008cff,.4);
                oval(lamp.x,lamp.y,2.25,2.,0x32b4ff,.92);
                oval(lamp.x,lamp.y,1.17,1.08,0xeaffff);
                P bounce=at(3.,k*3.,.1);
                oval(bounce.x,bounce.y,6.,2.8,0x3086ff,dark?.53:.23);
            }
            P p=at(5.08,k*1.3,1.98);
            oval(p.x,p.y,.87,.61,0xfff8b5);
        }
        P turret=at(.33,0,4.35),nozzle=at(3.64,0,5.63);
        line(turret,nozzle,.94,0x28323c);
        line(turret+up*.22,nozzle+up*.22,.43,0xd3dadb);
        CGContextEndTransparencyLayer(ctx);
        CGContextRestoreGState(ctx);

        nozzle=base+(nozzle-base)*truckScale;
        // A short flight time lets the jet reach the engine, then drain
        // from the nozzle. Foam spreads and dissipates before departure.
        double foam=ease((t-4.55)/1.8)*(1.-ease((t-9.6)/3.4));
        if(foam>0){
            for(int i=0;i<22;i++){
                double r=foam*(1.+i%5)*.81;
                P p=engine+f.at(r*cos(i*2.4),r*sin(i*2.4),-1.42+.4*sin(i));
                oval(p.x,p.y,2.2,1.46,i%2?0xf9fcff:0xc2deef,.92*foam);
            }
        }
        for(int i=0;i<60;i++){
            double q=(i+fmod(t*100.,1.))/60.,spray=t-.55*q;
            if(spray<FOAM_START||spray>9.6)continue;
            P p=nozzle*(1.-q)+engine*q+up*(12.*q*(1.-q));
            double r=.44+.53*q;
            oval(p.x,p.y,r+.26,r+.28,0x88cbea,.86);
            oval(p.x,p.y-.16,r,r,0xfaffff);
            double j=i+floor(t*100.);
            oval(p.x+q*.53*cos(j*2.3),p.y+q*.9*sin(j*1.4),.42,.38,0xe4f6ff,.83);
        }
        if(t>4.75&&t<10.9)for(int i=0;i<18;i++){
            double u=fmod(t*1.1+i/18.,1.);
            P p=engine+f.at(cos(i*2.4)*u*3.,sin(i*2.4)*u*3.,5.*u*(1.-u));
            oval(p.x,p.y,.68,.67,0xffffff,(1.-u)*ease(10.9-t));
        }
    }
    CGContextRestoreGState(ctx);
    return rescue[0][0];
}

// Static overview layer, rebuilt only when the live ground map changes.
// One staggered cell spans two units in a north-up 128x112 map.
#include "rail_topology.h"
extern "C" int mr_satellite_pixels(const uint8_t *map,uint8_t *out,int scale){
    if(!map||!out||scale<1||scale>24)return 0;
    int w=128*scale,h=112*scale;
    auto space=CGColorSpaceCreateDeviceRGB();
    auto old=ctx;
    ctx=CGBitmapContextCreate(out,w,h,8,w*4,space,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if(!ctx){ctx=old;return 0;}
    CGContextTranslateCTM(ctx,0,h);CGContextScaleCTM(ctx,scale,-scale);
    fill(0x9cbc77);CGContextFillRect(ctx,CGRectMake(0,0,128,112));
    CGContextSetLineCap(ctx,kCGLineCapRound);
    auto centre=[](int i){return P{2.*(i%64)+(i/64&1)+.5,i/64+.5};};
    auto water=[](int v){return v>=32&&v<64;};
    auto join=[](P p,int d){
        MRTrackEnd e=mr_track_end(d);return p+P{e.x/16.,e.y/8.};
    };
    for(int pass=0;pass<4;pass++)for(int i=0;i<64*112;i++){
        unsigned v=mr_track_raw(map,i);
        P p=centre(i);
        unsigned mask=mr_track_ports(v);
        if(pass==0){
            Col c=water(v)?0x418fa9:v>=7&&v<32?0x598860:v>=192&&v<204?0x669758:
                  v>=176&&v<192?0xb7bd68:v>=128&&v<176?0xcacf9b:v>=216&&v<=287?0xc9bd96:0x9cbc77;
            poly({{p.x-1.08,p.y},{p.x,p.y-1.08},{p.x+1.08,p.y},{p.x,p.y+1.08}},c);
        }else if(pass==1){
            if(v>=100&&v<128){
                unsigned stream=mr_track_ports(v-36);
                for(int d=0;d<8;d++)if(stream&(1u<<d))line(p,join(p,d),.62,0x459ab5);
            }else if(v>=192&&v<204){
                oval(p.x-.18,p.y+.13,.72,.72,0x376b46);oval(p.x+.21,p.y-.15,.67,.67,0x4c8149);
            }else if((v>=128&&v<176)||(v>=216&&v<232)||v==255||(v>=280&&v<=287)){
                bool city=v<176;
                double b=!city?.70:v<160?.63:.45;
                fill(city?0x966b4d:0x5b6673);CGContextFillRect(ctx,CGRectMake(p.x-b,p.y-b*.83,b*2,b*1.83));
                fill(city?(v<160?0xf3cb8b:0xec995d):0x99a3ae);CGContextFillRect(ctx,CGRectMake(p.x-b,p.y-b,b*2,b*1.35));
            }else if(v>=256&&v<=275){
                oval(p.x,p.y,1.52,1.52,0x744022);oval(p.x,p.y,1.15,1.15,0xffdb6e);
            }
        }else if(mask){
            for(int d=0;d<8;d++)if(mask&(1u<<d))
                line(p,join(p,d),pass==2?.64:.23,pass==2?0x223845:0xf7edd0);
        }
    }
    CGContextRelease(ctx);ctx=old;
    return 1;
}
