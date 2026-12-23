// Both resort layouts cover a 2 x 2 patch of steep terrain. Work in a
// single slope coordinate system (u downhill, v across the piste). Each
// atlas job clips the same scene to its own 256-pixel window. This keeps
// the moving cable, tracks and skiers continuous across the four blits.
typedef struct {
    int u0,v0,mirror,side,rear;
} SkiView;

static SkiView ski_view(unsigned tile,int turn){
    static const int downhill[]={1,0,1,0, 1,0,0,1};
    static const int across[]=  {0,0,1,1, 1,1,0,0};
    int i=tile-MR_SKI_FIRST,s=mr_ski_slope(tile,turn);
    int reverse=i<4?(turn==2||turn==3):(turn==1||turn==2);
    return (SkiView){128*downhill[i],128*(across[i]^reverse),reverse,s==9||s==12?-1:1,s>=11};
}
static RidePoint ski_xy(SkiView s,float u,float v){
    float a=u-s.u0,b=(s.mirror?256-v:v)-s.v0;
    return (RidePoint){128+s.side*(s.rear?a+b-128:a-b),.5f*b+(s.rear?4:a-4)};
}
static float ski_unit(float f){return fminf(1,fmaxf(0,f));}
static RGBA ski_rgb(unsigned rgb){return (RGBA){rgb>>16,rgb>>8,rgb,255};}
static RGBA ski_tint(RGBA a,RGBA b,float amount){
    int k=(int)(255*ski_unit(amount));
    return (RGBA){mix(a.r,b.r,k),mix(a.g,b.g,k),mix(a.b,b.b,k),255};
}
static unsigned ski_noise(int x,int y){
    uint32_t h=(unsigned)x*0x9e3779b1u+(unsigned)y*0x85ebca77u;
    h=(h^(h>>16))*0x7feb352du;
    return h^(h>>15);
}
static void ski_pine(ParkFrame img,RidePoint p,float h,unsigned seed){
    if(p.x< -24||p.x>278||p.y<0||p.y>300)return;
    ride_oval(img,p.x+h*.16f,p.y,h*.39f,h*.12f,(RGBA){19,50,53,75});
    ride_line(img,p.x,p.y,p.x,p.y-h*.7f,h*.09f,ski_rgb(0x5d4331));
    for(int k=0;k<8;k++){
        float f=k*.117f,scale=h*(1-f);
        float y=p.y-h*(.29f+f*.79f);
        for(int j=0;j<14;j++){
            unsigned rnd=ski_noise(seed+k,j);
            float a=j*2.4f+k,r=scale*(.18f+(rnd&63)*.0012f);
            float x=p.x+cosf(a)*r,b=y+r*(.67f+.32f*sinf(a));
            RGBA dark=ski_rgb(0x163f3f),sage=ski_rgb(0x77a459);
            float light=.25f-.3f*cosf(a)+.21f*f+.22f*((rnd>>8)&31)/31.f;
            ride_line(img,p.x,y,x,b,1.15f+scale*.057f,ski_tint(dark,sage,light));
            if((rnd&3)==0)ride_line(img,(p.x+x)*.5f,(y+b)*.5f-1,x,b-1,1.2f,
                                      ski_tint(ski_rgb(0x8db5c4),ski_rgb(0xf5fffa),light));
        }
    }
}

// The fixed surface is generated only when a resort is first seen or
// turned. Patches of natural grass surround the groomed snow year round.
static void ski_ground(int tile,SkiView s){
    ParkFrame img=sprites.art[0][tile];
    ParkFrame terrain=sprites.art[0][mr_ski_slope(tile,mr_map_turn)];
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        float dx=(x-127.5f)*s.side,dy=y+.5f-(s.rear?4:-4);
        float b=s.rear?dy*2:(dy-dx)*(2.f/3);
        float u=s.u0+(s.rear?dx+128-b:dx+b),v=s.v0+b;
        if(s.mirror)v=256-v;
        int a=(int)floorf(u),c=(int)floorf(v);
        unsigned seed=ski_noise(a,c);
        float grain=(int)(seed&15)-7;
        float turf=grain*.65f+5*sinf(.19f*u)*sinf(.12f*v)+4*cosf(.33f*v+.14f*u);
        RGBA grass=ski_rgb(s.side<0?0x92b254:0x577d42);
        grass.r+=turf;grass.g+=turf;grass.b+=turf*.85f;
        float border=fminf(fminf(u,256-u)*1.6f,fminf(v-32,250-v));
        border+=3.8f*sinf(.078f*u+.04f*v)+1.4f*sinf(.29f*u-.2f*v)+grain*.5f;
        float bank=ski_unit((29-border)/20);
        float shade=.1f+.4f*bank+.07f*sinf(v*.13f+u*.026f)+.05f*cosf(v*.05f);
        shade+=s.rear?.34f:s.side>0?.14f:0;
        // Parallel grooming lines and uneven banks in the shade.
        shade+=.04f*cosf(v*1.95f)+grain*.005f;
        RGBA snow=ski_tint(ski_rgb(0xf9fcff),ski_rgb(0x84b0d7),shade);
        RGBA edge=terrain[y][x];
        if(edge.a)grass=ski_tint(edge,grass,(border+4)*.06f);
        img[y][x]=ski_tint(grass,snow,(border-8)*.07f);
    }
    for(int k=0;k<2;k++)for(int j=0;j<12;j++){
        unsigned seed=ski_noise(j+34,k);
        float u=18+j*19+(seed&7),v=k?240-(seed>>5&15):25+(seed>>5&15);
        RidePoint p=ski_xy(s,u,v);
        float h=20+(seed>>9&15);
        float top=s.rear?.5f*(s.mirror?256-v:v):u+.5f*(s.mirror?256-v:v);
        if(s.rear&&(top<25||u>198))continue;
        if(s.rear)h*=.61f;
        if(!s.rear&&(top<47||u<h*.74f||top-u<h*.23f))continue;
        if((seed&3)!=1)ski_pine(img,(RidePoint){p.x+8,p.y-2},h*.72f,seed+7);
        ski_pine(img,p,h,seed);
    }
    // Downhill piste markers, set back from the lift.
    for(int j=0;j<10;j++){
        float u=26+j*22;
        RidePoint p=ski_xy(s,u,217);
        ride_line(img,p.x,p.y,p.x,p.y-8,1.5f,ski_rgb(0x594e47));
        ride_line(img,p.x,p.y-5,p.x,p.y-9,2,ski_rgb(0xf24727));
        if(j!=9){
            RidePoint q=ski_xy(s,u+22,217);
            ride_line(img,p.x,p.y-6,q.x,q.y-6,1,(RGBA){231,91,36,175});
        }
    }
    for(int y=0;y<256;y++)for(int x=0;x<256;x++){
        RGBA p=img[y][x];
        sprites.art[1][tile][y][x]=(RGBA){4+p.r*26/100,6+p.g*34/100,14+p.b*50/100,255};
    }
}

// A ski run has a pair of steel ropes and a return loop hidden inside
// the stations. The carriers hang vertically even on the steep face.
// The back face is seen almost edge-on. Leave room for the station
// roof at the ridge, where the original terrain mask clips the sky.
static RidePoint ski_base(SkiView s,float u,int lane){
    return ski_xy(s,s.rear?u*.76f+5:u*.92f+13,(s.rear?83:69)+lane*7);
}
static RidePoint ski_rope(SkiView s,float u,int lane){
    RidePoint p=ski_base(s,u,lane);
    float span=(u-33)/96;
    p.y-=s.rear?23:34;
    p.y+=3*sinf(3.141593f*(span-floorf(span)));
    return p;
}
static void ski_cabin(ParkFrame img,RidePoint p,float time,int car){
    float x=p.x+.65f*sinf(time*1.9f+car),y=p.y+13;
    if(x< -14||x>270||y< -10||y>270)return;
    RGBA steel=ride_color(0x293449),glint=ride_color(0xc3eeff);
    RGBA paint=ride_color(car%3==0?0xffab0c:car%3==1?0xe43721:0x1589c9);
    ride_line(img,p.x,p.y,x,y-5,1.8f,steel);
    ride_line(img,p.x-2,p.y,p.x+2,p.y,2,steel);
    for(int i=-7;i<=7;i++){
        float half=9-fmaxf(0,abs(i)-5)*1.2f;
        RGBA body=i==7||i==-7?steel:i< -4||i>2?paint:ride_color(0x194263);
        ride_line(img,x-half,y+i,x+half,y+i,1.55f,body);
    }
    for(int j=-1;j<2;j++){
        float cx=x+5*j;
        ride_line(img,cx,y-3,cx,y,3.8f,ride_color(j==1?0x376a89:0x368fc5));
        ride_line(img,cx-1,y-3,cx+.5f,y-2,1.1f,glint);
    }
    ride_line(img,x+5,y+3,x+7,y+3,1.35f,ride_lamp());
    ride_line(img,x-6,y+4,x+2,y+4,1.2f,ride_color(0xfff0c4));
    ride_line(img,x-6,y-6,x+6,y-6,1.6f,glint);
}
static void ski_lift(ParkFrame img,SkiView s,float time){
    RGBA steel=ride_color(0x384554),sun=ride_color(0xabb9c2);
    RidePoint tower=ski_base(s,129,0),a=ski_rope(s,129,-1),b=ski_rope(s,129,1);
    ride_oval(img,tower.x,tower.y,7,3,ride_color(0x758594));
    ride_line(img,tower.x,tower.y,tower.x,(a.y+b.y)*.5f,5,steel);
    ride_line(img,tower.x-1,tower.y-1,tower.x-1,(a.y+b.y)*.5f,2,sun);
    ride_line(img,a.x,a.y,b.x,b.y,3.7f,steel);
    ride_line(img,a.x,a.y-1,b.x,b.y-1,1.3f,sun);
    for(int pass=0;pass<2;pass++){
        int lane=(pass==s.mirror)?-1:1;
        RidePoint prev=ski_rope(s,33,lane);
        for(int j=1;j<=24;j++){
            RidePoint p=ski_rope(s,33+8*j,lane);
            ride_line(img,prev.x,prev.y,p.x,p.y,1.35f,steel);
            prev=p;
        }
        for(int j=0;j<5;j++){
            float distance=fmodf(time*22+j*76.8f,384);
            if((distance<192)!=(lane<0))continue;
            float u=33+(lane<0?distance:384-distance);
            RidePoint p=ski_rope(s,u,lane),g=ski_base(s,u,lane);
            ride_oval(img,g.x+4,g.y,9,3,(RGBA){23,41,71,52});
            ski_cabin(img,p,time,j);
        }
    }
}
static void ski_hut(ParkFrame img,SkiView s,float u,float time){
    RidePoint p=ski_base(s,u,0);
    float x=p.x,y=p.y,roof=y-(s.rear?19:31);
    if(x< -40||x>296||y<0||roof>276)return;
    RGBA trim=ride_color(0xffe6bc),umber=ride_color(0x653724),dark=ride_color(0x293345);
    RGBA snow=ride_color(0xf2fbff),red=ride_color(0xce3b21),warm=ride_lamp();
    ride_oval(img,x+3,y,29,8,(RGBA){29,49,82,73});
    // Wood siding, a stone plinth and the lift entrance below the eaves.
    for(int j=-23;j<=23;j++){
        float base=y+5-abs(j-5)*.37f;
        RGBA wood=ride_color(j<5?(j%4?0xbb7040:0x9b5931):(j%4?0x834422:0x6a371c));
        ride_line(img,x+j,roof,x+j,base,1.3f,wood);
        ride_line(img,x+j,base-3,x+j,base,1.3f,ride_color(0x8f8e87));
        if(j>=-18&&j<=0)ride_line(img,x+j,roof+4,x+j,base-4,1.35f,dark);
    }
    ride_line(img,x-18,roof+4,x,roof+8,2,trim);
    for(int j=0;j<3;j++){
        float wx=x+9+j*5,wy=roof+11-j*1.6f;
        ride_line(img,wx,wy-1,wx,wy+5,4,umber);
        ride_line(img,wx,wy,wx,wy+4,2.7f,warm);
    }
    for(int j=-27;j<=27;j++){
        float e=roof+5-abs(j-5)*.36f;
        float ridge=roof-(s.rear?6:11)-abs(j+4)*.31f+fmaxf(0,abs(j)-13)*.85f;
        ride_line(img,x+j,ridge,x+j,e,1.4f,j>5?ride_color(0x953226):j%5?red:ride_color(0xac2d19));
        ride_line(img,x+j,e,x+j,e+2,1.4f,umber);
        ride_line(img,x+j,ridge,x+j,ridge+2+(j%4==0),1.4f,snow);
        ride_pixel(img,x+j,(int)e,trim,1);
    }
    // The compressed view shows a short pennant by the platform.
    float pole=x+(s.rear?-s.side*17:-6),flag=roof-(s.rear?13:24);
    ride_line(img,pole,roof-4,pole,flag,1.6f,dark);
    for(int k=0;k<14;k++){
        float v=flag+1+1.6f*sinf(time*3.2f-k*.42f+u)*k/14.f;
        ride_line(img,pole+1+k,v,pole+1+k,v+6-k*.28f,1.4f,u<100?red:ride_color(0x0979bd));
    }
    ride_oval(img,x-8,roof+5,2,1.5f,warm);
    if(lamps)ride_oval(img,x-8,y+1,14,6,(RGBA){255,195,102,lamps/3});
}
static RidePoint ski_turn(SkiView s,float progress,int lane,float phase){
    // Gain speed leaving the summit, then scrub it off in the run-out.
    float u=26+204*progress*progress*(3-2*progress);
    float v=lane+16*sinf(phase+u*.064f)+3*sinf(phase*2+u*.031f);
    return ski_xy(s,s.rear?u*.85f:u,v);
}
static void ski_rider(ParkFrame img,SkiView s,float time,int i){
    static const unsigned jackets[]={0xe72522,0xff950a,0x005fc6,0x0ca37c,0xa52db1,0x16387d};
    int lane=i&1?181:126;
    float phase=i*1.71f,period=8.6f+(i&1)*1.4f;
    float t=fmodf(time/period+i/6.f,1);
    float opacity=ski_unit(fminf(t,1-t)*28);
    RidePoint p=ski_turn(s,t,lane,phase);
    if(p.x< -64||p.x>320||p.y< -36||p.y>340)return;
    RidePoint prev=p;
    for(int j=1;j<=16;j++){
        float f=t-j*.006f;
        if(f<=0)break;
        RidePoint trail=ski_turn(s,f,lane,phase);
        ride_line(img,prev.x,prev.y,trail.x,trail.y,1.5f,(RGBA){42,95,148,5*(16-j)});
        prev=trail;
    }
    if(opacity<.02f)return;
    float u=26+204*t*t*(3-2*t);
    float bend=sinf(phase+u*.064f);
    float lean=bend*s.side*(s.mirror?-1:1);
    RidePoint a=ski_turn(s,t-.002f,lane,phase),b=ski_turn(s,t+.002f,lane,phase);
    float len=hypotf(b.x-a.x,b.y-a.y);
    if(len<.0001f)return;
    float dx=(b.x-a.x)/len,dy=(b.y-a.y)/len;
    float x=p.x,y=p.y,hx=x+2.9f*lean+1.4f*dx,hy=y-10+fabsf(bend);
    float kx=x+2*dx,ky=y-2.5f;
    RGBA dark=ride_color(0x192543),paint=ride_color(jackets[i]),white=ride_color(0xffffff);
    RGBA goggles=ride_color(0x76daff);
    dark.a=paint.a=white.a=goggles.a=(uint8_t)(opacity*255);
    ride_oval(img,x+3,y,7,2.2f,(RGBA){23,54,106,65*opacity});
    for(int j=-1;j<=1;j+=2){
        float fx=x-dy*j*1.7f,fy=y+dx*j*1.2f;
        ride_line(img,fx-6*dx,fy-6*dy,fx+7*dx,fy+7*dy,1.35f,dark);
        ride_line(img,fx+5*dx,fy+5*dy,fx+7*dx,fy+7*dy-.8f,1.4f,paint);
        ride_line(img,fx,fy,kx+j,ky,1.65f,dark);
        ride_line(img,kx+j,ky,x+lean,y-5,2,dark);
        float ax=hx+(3.8f*j+dx),ay=hy+3;
        ride_line(img,ax,ay,ax-6*dx,ay+(6-5*dy),.85f,dark);
        ride_line(img,hx,hy,ax,ay,2.2f,paint);
    }
    ride_line(img,x+lean,y-5,hx,hy,5,paint);
    ride_oval(img,hx,hy-2.4f,2.65f,2.65f,dark);
    ride_oval(img,hx-.25f,hy-3.5f,2.35f,1.6f,i%2?paint:white);
    ride_oval(img,hx+dx,hy-2.2f,1.5f,.86f,goggles);
    // The outside ski throws powder as the skier changes direction.
    for(int j=0;j<9;j++){
        float f=fmodf(time*3.8f+j*.347f,1),h=f*(1-f);
        float drift=lean*f*(3+j*.6f);
        RGBA c=white;c.a=230*(1-f)*fabsf(bend)*opacity;
        ride_oval(img,x-dx*f*12+drift,y-dy*f*12-h*(12+j),1.4f,.94f,c);
    }
}
static ParkFrame ski_paint(int n,uint32_t now){
    static RGBA frame[8][256][256];
    ParkFrame img=frame[n-MR_SKI_FIRST];
    SkiView s=ski_view(n,mr_map_turn);
    if(!level)memcpy(img,sprites.art[0][n],sizeof frame[0]);
    else for(int y=0;y<256;y++)for(int x=0;x<256;x++)img[y][x]=ride_art(n,x,y);
    float t=now*.001f+(n>=MR_SKI_FIRST+4?3.7f:0);
    if(!s.mirror)ski_lift(img,s,t);
    for(int j=0;j<6;j++)ski_rider(img,s,t,j);
    if(s.mirror)ski_lift(img,s,t);
    ski_hut(img,s,33,t);
    ski_hut(img,s,225,t);
    return img;
}
