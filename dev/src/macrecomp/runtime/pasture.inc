// Herd positions live in lot coordinates. Each animal has its own real-time
// clock so changing the simulation speed never speeds up a gait or a bite.
typedef struct {int x,y;unsigned cell,tile;} Habitat;
static Habitat habitats[1024];
static int cows,pond_ducks;
static float ease(float t){
    t=fminf(1,fmaxf(0,t));return t*t*(3-2*t);
}
static void cow_limb(const Swim *d,float f,float s,float z,float end,float height,float width,unsigned rgb){
    SDL_FPoint p=duck_point(d,f,s,z),q=duck_point(d,end,s,height);
    float r=width*d->sx;
    SDL_Color c=water_colour(rgb,255);
    SDL_Vertex corners[]={{{p.x-r,p.y},c,{0}},{{p.x+r,p.y},c,{0}},
                          {{q.x-r*.66f,q.y},c,{0}},{{q.x+r*.66f,q.y},c,{0}}};
    if(water_batch+6>6144)flush_water(d->ren);
    for(int i=0;i<6;i++)wave[water_batch++]=corners[(int[]){0,1,2,2,1,3}[i]];
}
// Walk a short oval in two bouts, stopping long enough to graze between
// them. The derivative gives the heading, including through the turns.
static void pasture(SDL_Renderer *ren,const SDL_Rect *view,Habitat h,float dx,float dy,double seconds){
    for(int i=0;i<2;i++){
        unsigned key=scatter(h.cell*7u+i+309u);
        double t=seconds/(19.+(key%11))+(key%167)/167.;
        double cycle=t-floor(t);
        float walk=ease(cycle/.34),stride=sinf(3.141593f*fminf(1,cycle/.34));
        double a=3.14159265*(floor(t)+walk)+(1.16+.78*((key>>8)%101)/100.+3.14159265*i);
        float u=cos(a),v=sin(a),side=i?1:-1;
        float dir=h.tile==185?1:-1;
        float x=h.x+16+side*5.2f+1.86f*u,y=h.y+7.7f-side*dir*1.35f+.66f*v;
        float ux=-1.86f*v,uy=1.32f*u,len=hypotf(ux,uy);
        int px=floorf(x),py=floorf(y);
        if(px<0||py<0||px>=view->w||py>=view->h)continue;
        int pos=(py+view->y)*STRIDE+px+view->x;
        if(((placed[pos]&MR_ART_MASK)-1)/1024!=h.tile||visible_cell[pos]!=h.cell)continue;
        Swim d={ren,x,y,dx,dy,ux/len,uy/len};
        float eat=ease((cycle-.36)*13)*ease((.97-cycle)*10);
        float bite=eat*(.94f+.06f*sinf(seconds*4+key%71));
        float near=d.ux<0?-1:1;
        float phase=walk*18.84956f;
        float z=1.36f+.045f*stride*sinf(phase*2);
        // Contact shadow, legs on the far side, then the near side.
        duck_oval(&d,-.04,.05,0,2.13,.91,0,0x243413,96);
        for(int k=-1;k<=1;k+=2)for(int j=-1;j<=1;j+=2){
            float f=j*1.03f,s=k*near*.45f;
            float b=phase+(k<0?3.14159f:0)+(j<0?1.79f:0);
            float toe=f+.41f*stride*sinf(b),lift=.26f*stride*fmaxf(0,cosf(b));
            float knee=(f+toe)*.5f+j*(.09f+.45f*lift);
            cow_limb(&d,f,s,z,knee,.54f+lift,.19f,k<0?0x827b6e:0xd9d3bd);
            cow_limb(&d,knee,s,.54f+lift,toe,lift,.115f,k<0?0x6a665e:0xd2c7af);
            duck_oval(&d,toe+.04f,s,lift+.05f,.155,.13,.105,0x332d2c,255);
        }
        // Tail pivots at the rump. The head and muzzle pivot at the neck.
        float swish=.36f*sinf(seconds*2.7+key%19);
        cow_limb(&d,-1.47,swish,1.66,-1.69,.55,.073,0xc0ad93);
        duck_oval(&d,-1.69,swish,.51,.135,.11,.21,0x241e24,255);
        duck_oval(&d,0,0,z,1.61,.71,.72,0xb6aea1,255);
        duck_oval(&d,-.04,0,z+.19,1.58,.69,.65,0xf6f1dc,255);
        duck_oval(&d,-.88,0,z+.27,.64,.65,.57,0x272737,255);
        duck_oval(&d,-.66,near*.45,z+.02,.38,.28,.43,0x252431,255);
        duck_oval(&d,.65,0,z+.38,.54,.66,.47,0x22232c,255);
        duck_oval(&d,.32,near*.55,z+.20,.33,.15,.25,0x22232c,255);
        float head=1.90f-bite*1.23f;
        if(d.uy<-.77f&&bite>.7f)head+=.18f;
        duck_oval(&d,1.34,0,(z+head)*.50f,.53,.49,.48,0xe6ddc9,255);
        duck_oval(&d,1.72,0,head,.53,.46,.48,0x2d2c34,255);
        for(int j=-1;j<=1;j+=2){
            duck_oval(&d,1.57,.49*j,head+.23,.19,.28,.105,0x201e29,255);
            duck_oval(&d,1.88,.386*j,head+.06,.072,.062,.066,0xffefd6,255);
        }
        duck_oval(&d,2.04,0,head-.24,.34,.36,.25,0x302a31,255);
        duck_oval(&d,2.23,0,head-.35,.20,.305,.14,0xc38d7a,255);
        cows++;
    }
}
