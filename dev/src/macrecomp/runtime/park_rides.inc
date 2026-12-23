// Rides share the scenery atlas. Draw in its native 8x coordinates before
// downsampling, so the normal depth, clipping and zoom rules still apply.
enum { PARK_FIRST=228, PARK_LAST=237, PARK_LIFT=16 };
typedef RGBA (*ParkFrame)[256];
static int park_animated(int n){
    return n>=PARK_FIRST&&n<=PARK_LAST&&n!=232&&n!=234;
}
typedef struct { int n,x,y,w,h; unsigned color; } Pennant;
static const Pennant pennants[]={
    {228,14,67,13,7,0xf43119},{228,66,42,10,6,0xe93119},{228,90,29,8,7,0xff5316},
    {230,78,24,16,6,0xffb521},{230,122,6,15,6,0xffb521},
    {230,146,20,6,4,0xffae19},{230,166,30,5,4,0xffb521},
    {231,126,1,16,6,0xed3216},
    {235,111,1,17,6,0xffbb16},{235,84,33,12,5,0xffad21},{235,174,38,12,5,0xffb121},
    {236,114,1,14,5,0xe73613},{236,64,49,12,5,0xffad15},
    {236,167,51,13,5,0xffad15},{236,227,45,11,5,0xf14521}
};
typedef struct { float x,y; } RidePoint;
typedef struct { RidePoint p; float distance,time; } RailSample;
typedef struct { RailSample points[320]; int count; } RideTrack;
static RideTrack coaster[2];

// Sample the two visible runs from tunnel to tunnel. Time and distance
// are independent: the cars stay coupled even on the slow lift hill.
static void park_track(RideTrack *track,const RidePoint *p,int count){
    for(int j=0;j<count-1;j++){
        RidePoint a=p[j?j-1:j],b=p[j],c=p[j+1],d=p[j+2<count?j+2:j+1];
        for(int s=0;s<12||(s==12&&j==count-2);s++){
            float u=s/12.f,v=1-u;
            float k0=-.5f*u*v*v,k1=v*v*(1+2*u)+.5f*u*u*v;
            float k2=u*u*(1+2*v)+.5f*u*v*v,k3=-.5f*u*u*v;
            RailSample *r=&track->points[track->count++];
            r->p=(RidePoint){k0*a.x+k1*b.x+k2*c.x+k3*d.x,
                              k0*a.y+k1*b.y+k2*c.y+k3*d.y+PARK_LIFT};
            if(j||s){
                RailSample prev=r[-1];
                float length=hypotf(r->p.x-prev.p.x,r->p.y-prev.p.y);
                // Chain lift on the left, gravitational acceleration on the drop.
                float speed=r->p.x<(track==coaster?138:211)&&r->p.y<117
                    ?46:sqrtf(46*46+245*fmaxf(0,r->p.y-PARK_LIFT-4));
                r->distance=prev.distance+length;
                r->time=prev.time+length/speed;
            }
        }
    }
}
// The art has fifteen ground rows, but adjacent centres are eight rows
// apart. Carry the paths to the exact shared diagonal of the 32x16 lot.
static int park_center(int n){
    static const int heights[]={184+PARK_LIFT,216,160+PARK_LIFT,136,136,128,136,152,128,120};
    return heights[n-PARK_FIRST]-60;
}
static void park_paths(int n){
    int cy=park_center(n);
    for(int y=0;y<cy+65;y++)for(int x=0;x<256;x++){
        float edge=64-fabsf(y+.5f-cy)-.5f*fabsf(x-127.5f);
        if(edge< -1&&y<cy)continue;
        RGBA a=sprites.art[0][n][y][x];
        if(edge>0&&a.a==255&&!lawn_texel(a))continue;
        if(edge<0&&y<cy&&!lawn_texel(a)&&a.a)continue;
        // A narrow gravel walkway meanders between the original flower
        // beds. Use world-periodic paving so neighbouring tiles line up.
        int u=(2*y+x)%16,v=(2*y-x+256)%16;
        int tile=(x*37+y*71+x*y*3)%13;
        int k=(u==0||v==0?-18:0)+tile;
        RGBA path={198+k,167+k,112+k,255};
        if(edge>5)path=(RGBA){115+tile,147+tile,53+tile,255};
        for(int t=0;t<2;t++){
            RGBA *p=&sprites.art[t][n][y][x];
            RGBA c=t?(RGBA){4+path.r*30/100,5+path.g*35/100,13+path.b*48/100,255}:path;
            if(lawn_texel(a)||a.a==0)*p=c;
            else if(a.a!=255){
                p->r=mix(c.r,p->r,a.a);p->g=mix(c.g,p->g,a.a);p->b=mix(c.b,p->b,a.a);
            }
            p->a=edge>=0?255:edge> -1?(uint8_t)(255*(edge+1)):0;
        }
    }
}
static void park_prepare(void){
    static const RidePoint lift[]={{121,153},{104,150},{90,142},{78,130},{65,116},{53,110},
        {62,106},{76,93},{90,71},{105,35},{118,13},{130,5},{142,4},{155,9},
        {168,22},{184,50},{202,80},{220,100},{241,112},{247,113}};
    static const RidePoint turn[]={{96,94},{121,88},{139,78},{162,57},{180,32},
        {196,11},{207,4},{219,6},{229,18},{234,43},{233,65},{225,88},{206,105},
        {184,114},{155,113},{123,103},{106,99},{89,99},{76,106}};
    park_track(&coaster[0],lift,sizeof lift/sizeof *lift);
    park_track(&coaster[1],turn,sizeof turn/sizeof *turn);
    for(int n=PARK_FIRST;n<=PARK_LAST;n++){
        int pad=n==228||n==230?PARK_LIFT:0;
        uint8_t *proxy=sprites.proxy[n],*idx=indices+1+n*1024,*edge=mr_house_edge+1+n*1024;
        if(pad){
            // Preserve the ground anchor and reserve headroom for the train.
            for(int t=0;t<2;t++){
                ParkFrame image=sprites.art[t][n];
                memmove(image+pad,image,(256-pad)*sizeof *image);
                memset(image,0,pad*sizeof *image);
            }
            memmove(proxy+pad*2,proxy,512-pad*2);memset(proxy,0x77,pad*2);
            memmove(idx+pad*4,idx,1024-pad*4);memset(idx,7,pad*4);
            memmove(edge+pad*4,edge,1024-pad*4);memset(edge,0,pad*4);
        }
        park_paths(n);
        // Keep the landscape behind moving parts. A block which used to
        // contain a solid gondola can be entirely empty on the next frame.
        for(int k=0;k<1024;k++){
            int x=k%32*8,y=k/32*8;
            int moving=(n==229&&x<144&&y<176)||(n==231&&y<104&&x>=16&&x<240);
            float border=abs(y+4-park_center(n))+.5f*abs(x+4-128);
            if(border>=57&&border<=71)moving=1;
            for(unsigned i=0;i<sizeof pennants/sizeof *pennants;i++){
                const Pennant *f=pennants+i;
                if(n==f->n&&x+8>f->x&&x<=f->x+f->w+1&&y+8>f->y+pad-3&&y<f->y+pad+f->h+3)moving=1;
            }
            if(moving){
                idx[k]=7;
                proxy[k/2]=(k&1)?(proxy[k/2]&0xf0)|7:(proxy[k/2]&15)|0x70;
            }
            if(moving||(pad&&idx[k]==7&&y<144&&x>=32))edge[k]=1;
        }
    }
}
static RGBA ride_color(unsigned rgb){
    unsigned r=rgb>>16,g=(rgb>>8)&255,b=rgb&255;
    return (RGBA){mix(r,4+r*30/100,level),mix(g,5+g*35/100,level),mix(b,13+b*48/100,level),255};
}
static RGBA ride_art(int n,int x,int y){
    RGBA p=sprites.art[0][n][y][x],q=sprites.art[1][n][y][x];
    int t=q.r==255?lamps:level;
    return (RGBA){mix(p.r,q.r,t),mix(p.g,q.g,t),mix(p.b,q.b,t),p.a};
}
// Straight alpha here, then one premultiplication in stage_art.
static void ride_pixel(ParkFrame img,int x,int y,RGBA c,float coverage){
    if((unsigned)x>=256||(unsigned)y>=256||coverage<=0)return;
    RGBA *p=&img[y][x];
    int a=coverage>=1?c.a:(int)(c.a*coverage+.5f);
    if(!a)return;
    if(a==255){*p=c;return;}
    int b=(p->a*(255-a)+127)/255,t=a+b;
    *p=(RGBA){(a*c.r+b*p->r)/t,(a*c.g+b*p->g)/t,(a*c.b+b*p->b)/t,t};
}
static void ride_oval(ParkFrame img,float x,float y,float rx,float ry,RGBA c){
    for(int j=(int)(y-ry-1);j<=y+ry+1;j++)for(int i=(int)(x-rx-1);i<=x+rx+1;i++){
        float dx=(i-x)/rx,dy=(j-y)/ry;
        ride_pixel(img,i,j,c,.5f+(1-sqrtf(dx*dx+dy*dy))*fminf(rx,ry));
    }
}
static void ride_line(ParkFrame img,float x,float y,float u,float v,float width,RGBA c){
    float dx=u-x,dy=v-y,len=dx*dx+dy*dy,rad=.5f*(width+1);
    for(int j=(int)(fminf(y,v)-rad);j<=fmaxf(y,v)+rad;j++){
        for(int i=(int)(fminf(x,u)-rad);i<=fmaxf(x,u)+rad;i++){
            float f=len>0?fminf(1,fmaxf(0,((i-x)*dx+(j-y)*dy)/len)):0;
            float a=i-x-f*dx,b=j-y-f*dy;
            ride_pixel(img,i,j,c,rad-sqrtf(a*a+b*b));
        }
    }
}
static RGBA ride_lamp(void){
    RGBA c=ride_color(0xfff0a2);
    return (RGBA){mix(c.r,255,lamps),mix(c.g,211,lamps),mix(c.b,104,lamps),255};
}
static void ride_flags(ParkFrame img,int n,float time){
    for(unsigned i=0;i<sizeof pennants/sizeof *pennants;i++){
        const Pennant *p=pennants+i;
        if(n!=p->n)continue;
        int x=p->x,y=p->y+(n==228||n==230?PARK_LIFT:0);
        float phase=time*4.2f+i*1.7f+.48f*sinf(time*1.5f);
        RGBA color=ride_color(p->color);
        for(int j=-2;j<=p->h+1;j++)for(int k=1;k<=p->w+1;k++){
            if(y+j<0)continue;
            RGBA *a=&img[y+j][x+k];
            if(a->r>a->g&&a->g>a->b&&a->r>2*a->b)*a=(RGBA){0};
        }
        for(int k=0;k<p->w;k++){
            float f=(float)k/p->w,angle=phase-f*5;
            float wave=f*(1.15f*sinf(angle)+.48f*sinf(phase*.42f));
            float h=p->h*(1-f*(p->color==0xed3216?.45f:.65f));
            float shade=.86f+.14f*cosf(angle);
            RGBA ink={color.r*shade,color.g*shade,color.b*shade,255};
            float top=y+wave+(p->h-h)*.45f;
            for(int j=(int)top-1;j<top+h+1;j++)
                ride_pixel(img,x+k,j,ink,fminf(j-top+1,top+h-j));
        }
    }
}
static void ride_train(ParkFrame img,int n,float time){
    const RideTrack *track=coaster+(n==230);
    const RailSample *r=track->points,*last=r+track->count-1;
    float t=fmodf(time+(n==230?2.3f:0),last->time+1.5f);
    int i=1;
    while(r+i<last&&r[i].time<t)i++;
    float distance=r[i-1].distance+(t-r[i-1].time)*(r[i].distance-r[i-1].distance)/(r[i].time-r[i-1].time);
    for(int car=0;car<4;car++,distance-=11){
        if(distance<0||distance>last->distance)continue;
        while(i>1&&r[i-1].distance>distance)i--;
        RidePoint a=r[i-1].p,b=r[i].p;
        float len=r[i].distance-r[i-1].distance;
        float dx=(b.x-a.x)/len,dy=(b.y-a.y)/len;
        float x=a.x+dx*(distance-r[i-1].distance),y=a.y+dy*(distance-r[i-1].distance);
        // Keep the riders on the upper side of both rails, including
        // the return leg and the vertical part of the second drop.
        float nx=dy*(n==228||distance<last->distance*.58f?1:-1),ny=-fabsf(dx);
        if(n==228&&distance<75)nx=-dy;
        float size=fminf(1,fminf(distance,last->distance)/9);
        if(size<.08f)continue;
        nx*=size;ny*=size;
        RGBA body=ride_color(car%2?0x0b72bf:0x1259a9);
        for(int j=-1;j<=1;j+=2){
            float wx=x+dx*j*3.1f,wy=y+dy*j*3.1f;
            ride_oval(img,wx,wy,1.8f,1.8f,ride_color(0x302539));
            ride_oval(img,wx,wy-.25f,.76f,.76f,ride_color(0xf7b736));
            ride_oval(img,wx+nx*7,wy+ny*7-1,1.9f,2.1f,ride_color(0x512d23));
            ride_oval(img,wx+nx*7+.35f,wy+ny*7,1.45f,1.45f,ride_color(0xffbf78));
        }
        for(int j=0;j<4;j++){
            float u=x+nx*(2+j*1.35f),v=y+ny*(2+j*1.35f);
            RGBA color=j==0?ride_color(0x1e2844):j==3?ride_color(0xffcc37):body;
            ride_line(img,u-4*dx,v-4*dy,u+4*dx,v+4*dy,2*size,color);
        }
        if(!car)ride_oval(img,x+nx*4+dx*3,y+ny*4+dy*3,1.3f,1.3f,ride_lamp());
    }
}
static void ride_wheel(ParkFrame img,float time){
    // Clear the old wheel right down to the grass. Leave the ticket
    // office, hedges and foreground trees in their original positions.
    for(int y=0;y<180;y++)for(int x=9;x<137;x++){
        RGBA p=sprites.art[0][229][y][x];
        if((x>=119&&y>=105)||(x>=108&&y>=120)||(y>147&&p.g>p.r&&p.g>p.b))continue;
        if(y>159&&x>68)continue;
        float edge=64-fabsf(y+.5f-156)-.5f*fabsf(x-127.5f);
        if(edge>0&&edge<5&&y>147)continue;
        img[y][x]=edge>=0?ride_color(0x779535+((x*37+y*13+x*y)%17)*0x10101):(RGBA){0};
    }
    RGBA steel=ride_color(0x958680),ivory=ride_color(0xfff5dd),blue=ride_color(0x184892);
    RGBA gold=ride_color(0xf4a421),white=ride_color(0xfffdf0);
    for(int j=0;j<2;j++){
        float x=j?103:35,y=j?146:162;
        ride_oval(img,x+4,y,14,4,(RGBA){29,21,6,80});
        ride_line(img,x,y,69,76,6,steel);ride_line(img,x-1,y,68,76,3,ivory);
    }
    RidePoint seats[16];
    for(int side=0;side<2;side++){
        float cx=side?78:69,cy=side?82:76;
        RidePoint prev={0};
        for(int i=0;i<=64;i++){
            float a=time*.36f+i*.09817477f,s=sinf(a),c=cosf(a);
            float x=cx+49*c-7*s,y=cy+67*s;
            if(i){
                ride_line(img,prev.x,prev.y,x,y,3,steel);
                ride_line(img,prev.x,prev.y-.55f,x,y-.55f,1.6f,ivory);
            }
            if(!(i%4)&&i<64){
                ride_line(img,cx,cy,x,y,1.55f,side?ivory:steel);
                ride_line(img,cx+10*c,cy+14*s,cx+49*cosf(a+.3927f)-7*sinf(a+.3927f),
                          cy+67*sinf(a+.3927f),.86f,side?ivory:steel);
                if(side){
                    seats[i/4]=(RidePoint){x-2,y};
                    ride_line(img,x-9,y-6,x,y,2,ivory);
                }
            }
            prev=(RidePoint){x,y};
        }
    }
    for(int j=0;j<16;j++){
        float x=seats[j].x+.55f*sinf(time*1.8f+j),y=seats[j].y+4;
        ride_line(img,seats[j].x,seats[j].y-2,x,y,2.5f,steel);
        ride_oval(img,x,y,9,8,ride_color(0x743c1f));
        ride_oval(img,x,y,8.5f,7.4f,gold);
        ride_oval(img,x,y-.65f,8.8f,5.6f,blue);
        for(int k=-1;k<=1;k++){
            ride_oval(img,x+4.9f*k,y-1,1.95f,3.55f,ride_color(0x429ada));
            ride_line(img,x+4.9f*k-.7f,y-3,x+4.9f*k+.35f,y-2,1.1f,ivory);
        }
        ride_oval(img,x,y-5.3f,7.5f,2.4f,ivory);
        ride_oval(img,x+.8f,y-6,3.7f,1.8f,gold);
        ride_line(img,x-4,y+4.5f,x+4,y+4.5f,1.35f,ride_lamp());
    }
    for(int j=0;j<2;j++){
        float x=j?104:65,y=j?158:173;
        ride_oval(img,x,y,10,3.7f,steel);ride_oval(img,x,y-1.6f,9,3,ivory);
        ride_line(img,x,y-2,81,82,6.6f,steel);
        ride_line(img,x-1,y-2,80,82,4.2f,white);
    }
    ride_oval(img,80,83,12,12,ride_color(0xa15a20));
    ride_oval(img,80,81,11,11,gold);ride_oval(img,82,81,7,9,ride_lamp());
    ride_oval(img,84,82,5,6,gold);ride_oval(img,84,80,2,2,white);
    for(int y=151;y<180;y++)for(int x=70;x<105;x++){
        RGBA c=sprites.art[0][229][y][x];
        if(c.g>c.b*1.55f&&c.r<c.g*1.3f)img[y][x]=ride_art(229,x,y);
    }
}
static void ride_swing(ParkFrame img,float time){
    // Replace the fixed arms and baskets. The central column and its
    // fluted canopy sit between the back and front halves of the ride.
    for(int y=0;y<94;y++)for(int x=24;x<232;x++){
        if(y>63&&abs(x-127)>98-(y-63))continue;
        if(y>85&&abs(x-127)<21)continue;
        float u=(x-127)/73.f,v=(y-94)/25.f,r=sqrtf(u*u+v*v);
        float edge=64-fabsf(y+.5f-76)-.5f*fabsf(x-127.5f);
        if(r<=1.02f){
            int on=(int)((atan2f(v,u)+3.142f)*11.46f)&1;
            unsigned color=r>.94f?0xac4c2b:r>.80f?(on?0x6593bf:0xe9b870):
                           r>.77f?0xffdb94:((int)(r*25)%3?0xe0b68a:0xcfa77a);
            img[y][x]=ride_color(color);
        }else if(edge<0)img[y][x]=(RGBA){0};
        else if(edge<4)img[y][x]=ride_color(0xcfb47c);
        else img[y][x]=ride_color(0x779535+((x*37+y*13+x*y)%17)*0x10101);
    }
    RGBA amber=ride_color(0xe9981e),gold=ride_color(0xffcd46),blue=ride_color(0x215aab);
    for(int layer=0;layer<2;layer++){
        for(int i=0;i<12;i++){
            float a=time*.89f+i*.5235988f,s=sinf(a),c=cosf(a);
            if((s>=0)!=layer)continue;
            float x=127+c*85,y=55+s*27+3.1f*sinf(2*a+time*.6f);
            RGBA paint=i%3==0?blue:ride_color(0xcd3e18);
            if(layer)ride_oval(img,x+2,91+s*22,11,3,(RGBA){45,26,12,65});
            ride_line(img,127,42,x,y-5,3.8f,ride_color(0x744132));
            ride_line(img,127,41,x,y-6,2.4f,i%2?blue:amber);
            ride_line(img,127,40,x,y-7,.8f,gold);
            ride_oval(img,x,y+1,12.7f,6.6f,ride_color(0x8c4a24));
            ride_oval(img,x,y,12.6f,6.5f,paint);
            ride_oval(img,x,y-2,12.4f,5.5f,ride_color(0xffedb5));
            ride_oval(img,x,y-2,10.2f,4.4f,paint);
            ride_oval(img,x,y-2,7.3f,3.4f,ride_color(0x593326));
            for(int j=-1;j<=1;j+=2){
                ride_oval(img,x+j*3,y-3,2.9f,2.1f,j>0?blue:amber);
                ride_oval(img,x+j*3,y-6,2.2f,2.5f,ride_color(0xffb475));
                ride_oval(img,x+j*3,y-7,2.35f,1.9f,ride_color(0x552c1d));
            }
            ride_line(img,x-7,y+3,x+7,y+3,1.3f,ride_lamp());
        }
        if(!layer)for(int y=40;y<=91;y++)for(int x=108;x<=146;x++)
            if(abs(x-127)<10+(y-40)*.2f)img[y][x]=ride_art(231,x,y);
    }
    for(int y=9;y<50;y++)for(int x=93;x<=161;x++){
        int dx=abs(x-127);
        if((y<=29&&dx<=3+(y-9)*2.65f)||(y>29&&dx<30&&y<50-dx*dx*.012f)){
            RGBA a=ride_art(231,x,y);
            if(a.a&&!(a.g>a.r&&a.g>a.b))img[y][x]=a;
        }
    }
    for(int j=0;j<10;j++){
        float a=time*.89f+j*.628319f;
        ride_oval(img,127+24*cosf(a),44+3*sinf(a),1.2f,1.1f,ride_lamp());
    }
}
static void ride_merry(ParkFrame img,float t){
    // Rotating striped canvas and the poles beneath its stationary finial.
    const int cx=134,cy=108+PARK_LIFT;
    for(int j=0;j<16;j++){
        float a=t*.66f+j*.3926991f,c=cosf(a),s=sinf(a);
        float b=a+.3926991f;
        RGBA col=ride_color(j%2?0xe45124:0xfff3d9);
        for(int k=0;k<=24;k++){
            float f=k/24.f;
            ride_line(img,cx,cy-16,cx+26*cosf(a+f*(b-a)),cy+7*sinf(a+f*(b-a)),1,col);
        }
        if(s<0||j%2)continue;
        float x=cx+22*c,y=cy+16+s*6;
        ride_line(img,x,cy+10*s,x,y,1.25f,ride_color(0xffbc41));
        ride_oval(img,x,y-2.7f+1.6f*sinf(t*3+j),3.3f,1.8f,ride_color(j%4?0xffead0:0xc2722a));
    }
}
static void ride_water(ParkFrame img,float t,int fountain){
    for(int j=0;j<8;j++){
        float a=j*.78539816f;
        float x=fountain?134:(j<4?92:115),y=fountain?95:(j<4?79:75);
        float dx=fountain?14*cosf(a):8+4*cosf(a),dy=fountain?8+4*sinf(a):2+4*sinf(a);
        float h=fountain?15+3*cosf(t*2+a):4;
        for(int k=0;k<12;k++){
            float u=fmodf(t*(fountain?1.32f:2.6f)+k/12.f+j*.17f,1);
            RGBA color=ride_color(k%3?0x97eaff:0xf4ffff);
            color.a=k%3?155:239;
            ride_oval(img,x+u*dx,y+u*dy-4*h*u*(1-u),.8f,1.3f,color);
        }
        float wave=fmodf(t*1.6f+j*.28f,1);
        RGBA foam=ride_color(0xe5ffff);foam.a=190*(1-wave);
        ride_oval(img,x+dx,y+dy,1+3*wave,.9f,foam);
    }
}
static ParkFrame park_paint(int n,uint32_t now){
    // At most one job per tile type per dispatch group. No shared scratch
    // between workers and no feedback from the previous frame.
    static RGBA frames[PARK_LAST-PARK_FIRST+1][256][256];
    ParkFrame img=frames[n-PARK_FIRST];
    float time=now*.001f;
    if(!level&&!lamps)memcpy(img,sprites.art[0][n],sizeof frames[0]);
    else for(int y=0;y<256;y++)for(int x=0;x<256;x++)img[y][x]=ride_art(n,x,y);
    if(n==228)ride_merry(img,time);
    if(n==228||n==230)ride_train(img,n,time);
    if(n==229)ride_wheel(img,time);
    if(n==231)ride_swing(img,time);
    if(n==233||n==237)ride_water(img,time,n==233);
    ride_flags(img,n,time);
    return img;
}
