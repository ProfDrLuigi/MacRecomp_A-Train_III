// Runtime profiles use the same roof, side panels, glazing and wheelsets
// as the atlas compiler. The wagon is redrawn from its two current couplers.
#include <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "macrecomp/rail_geometry.h"
namespace {
using namespace std;
#include "map_primitives.hpp"
static uint8_t surface[256][256][4];
static bool begin_frame(){
    if(!ctx){
        auto space=CGColorSpaceCreateDeviceRGB();
        ctx=CGBitmapContextCreate(surface,256,256,8,1024,space,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(space);
        if(!ctx)return false;
        CGContextTranslateCTM(ctx,0,256);CGContextScaleCTM(ctx,8,-8);
    }
    memset(surface,0,sizeof surface);
    CGContextSaveGState(ctx);
    return true;
}
#include "car_model.hpp"
}
extern "C" const unsigned char *mr_render_car(unsigned tile,const MRRailPose *pose){
    if(!begin_frame())return nullptr;
    auto g=*pose;
    CGContextTranslateCTM(ctx,g.x,g.y);
    CGContextScaleCTM(ctx,1,g.z);
    car_model(tile,(tile-298)/12,{0,0},{g.ux,g.uy/g.z},{g.vx,g.vy/g.z});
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
    double x,y,bank,time;
    bool night;
    P at(double f,double s,double z=0)const{
        return {f*x-s*y*cos(bank),.5*(f*y+s*x*cos(bank))-z-s*sin(bank)};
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
    void rotorcraft()const{
        for(int s:{-1,1}){
            line(at(-2,s*.98,-.84),at(2.2,s*.98,-.84),.21,0x28303a);
            for(int i:{-1,1})line(at(i,s*.5),at(i,s*.98,-.84),.15,0x2d3946);
        }
        poly({at(-1,-.72),at(-8,-.25,.84),at(-8,.25,.84),at(-1,.72)},0xb72d1f);
        line(at(-1,0,.6),at(-8,0,1.05),.28,0xffedcd);
        poly({at(-8,0,.86),at(-8.66,0,2.77),at(-7.93,0,2.49),at(-6.77,0,.71)},0xed4e27);
        double r=time*30;
        P tail=at(-8,.18,1.4),blade=at(1.19*cos(r),0,1.19*sin(r));
        line(tail-blade,tail+blade,.16,0x22303d);
        disc(tail,.38,.38,0xffcf3c);
        line(at(-1.6,0),at(1.7,0),2.68,0x781e15);
        line(at(-1.6,0,.36),at(1.7,0,.36),2.78,0xf35c30);
        line(at(-.8,0,.94),at(1.7,0,.94),2.06,0xffe6ba);
        disc(at(2.2,0,.53),2.35,2.16,0x15344a);
        disc(at(2.35,-.11,1.05),1.64,.72,0x5494a5);
        for(int s:{-1,1})for(int j=0;j<2;j++)
            line(at(-1.62+1.26*j,1.13*s,.56),at(-.64+1.26*j,1.13*s,.56),.81,0x193952);
        line(at(0,0,1),at(0,0,2.5),.44,0x303338);
        disc(at(0,0,2.52),15.8,7.88,0x425969,.12);
        for(int k=0;k<4;k++){
            double a=22*time+k*1.570796327;
            auto p=[&](double l){return at(l*cos(a),l*sin(a),2.55);};
            line(p(.15),p(7.7),.29,0x233141,.79);
            line(p(7.12),p(7.7),.31,0xffd341,.9);
        }
        disc(at(0,0,2.55),.81,.61,0xacb6c4);
        if(fmod(time,1.18)<.12)beacon(at(-8,0,2.6),0xfe2312);
    }
    void plane(bool small)const{
        Col trim=small?0xb32622:0x1558aa;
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
                line(at(-.73,e,.12),at(.84,e,.12),.36,0x65b3df);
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
        if(!small){wing(-1);wing(1);}
        P tail=at(-l*.93,0),nose=at(l*.85,0);
        line(at(-l*.66,0),nose,w*1.99,0x5b6d84);
        poly({tail,at(-l*.49,-w),at(-l*.49,w)},0xbed0db);
        line(at(-l*.68,0,.38),nose+P{0,-.43},w*1.85,0xc0d0da);
        line(at(-l*.71,0,.82),nose+P{0,-.79},w*1.36,0xfffef3);
        disc(nose+P{0,-.23},w*2.15,w*1.75,0xe9eff5);
        int face=x>0?1:-1;
        line(at(-l*.74,face*w,.03),at(l*.81,face*w,.03),.33,trim);
        for(int i=0;i<(small?3:14);i++){
            P p=at(-l*.54+i*(small?1.6:.93),face*w,.43);
            disc(p,small?1.05:.36,small?.7:.33,0x173853);
        }
        line(at(l*.76,-w*.65,.93),at(l*.76,w*.65,.93),small?.64:.44,0x143352);
        poly({at(-l*.61,0,.67),at(-l*.92,0,small?2.61:4.15),at(-l*1.03,0,small?2.68:4.12),at(-l*.95,0,.49)},trim);
        line(at(-l*.86,0,1.81),at(-l*.94,0,2.27),.34,0xffdc5d);
        if(small){
            wing(-1);wing(1);
            P hub=at(l,0,.41),q=at(0,1.21*cos(28*time),1.21*sin(28*time));
            line(hub-q,hub+q,.19,0x39404a,.73);disc(hub,.38,.38,trim);
        }
        if(night)beacon(at(l*.98,0,.28),0xfff0ac);
    }
};
}
extern "C" const unsigned char *mr_render_flyer(int kind,double x,double y,double time,int dark){
    if(!begin_frame())return nullptr;
    CGContextTranslateCTM(ctx,16,16);
    CGContextSetLineCap(ctx,kCGLineCapRound);
    Airframe f={x,y,(kind<3?.16:.045)*sin(time*1.37),time,dark!=0};
    if(kind<3)f.bird(kind);
    else if(kind==5)f.rotorcraft();
    else f.plane(kind==4);
    CGContextRestoreGState(ctx);
    return surface[0][0];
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
