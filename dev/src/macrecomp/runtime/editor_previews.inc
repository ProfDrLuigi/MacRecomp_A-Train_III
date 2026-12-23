/* Construction Set previews. The map stores cutouts shaped for its 32x16
 * blitter. Compose a whole scene on one continuous surface instead of
 * enlarging a row of individual masks. Cache only the resulting textures. */
static SDL_Texture *brush_textures[44];
enum { BRUSH_W=768 };
static int preview_water(RGBA p){
    return p.a==255&&p.g==p.r+86&&p.b==p.g+48;
}
static float unit(float x){return fmaxf(0,fminf(1,x));}
static RGBA mix_art(RGBA a,RGBA b,float t){
    t=unit(t);
    return (RGBA){a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,255};
}
static float ridge(float x,float centre,float width){
    float u=unit(1-fabsf(x-centre)/width);
    return u*u*(3-2*u);
}
static void brush_surface(RGBA *canvas,int height,unsigned id){
    int mountain=id==720||id==721||id==742;
    int clear=id>=740,ports=id==730||id==731;
    float mid=mountain?.73f:ports?.63f:id==740?.71f:id>=702&&id<=705?.66f:.47f;
    float depth=.915f-mid;
    float shoulder=clear?.68f:ports?.31f:id>=710&&id<=712?.49f:0;
    for(int i=0;i<BRUSH_W;i++){
        float x=(i+.5f)*2/BRUSH_W-1;
        float half=depth*unit((1-fabsf(x))/(1-shoulder));
        float peak=0;
        if(mountain){
            peak=id==720?.34f*ridge(x,-.06f,.89f):
                fmaxf(.48f*ridge(x,-.21f,.66f),fmaxf(.32f*ridge(x,.39f,.55f),.2f*ridge(x,-.62f,.34f)));
        }
        float top=mid-half-peak,front=mid+half;
        for(int j=0;j<height;j++){
            float y=(j+.5f)/height;
            float edge=fminf(y-top,front+.066f-y);
            if(edge<-.01f)continue;
            RGBA grass=sprites.art[0][0][41+j%37][58+i%140];
            RGBA water=sprites.art[0][48][41+j%37][58+i%140];
            RGBA p=grass;
            if(mountain){
                float v=unit((y-top)/(front-top+.001f));
                float crest=id==720?-.06f:x<-.51f?-.62f:x<.12f?-.21f:.39f;
                float light=.54f+.28f*cosf((x-crest)*7+1.15f-v)
                    +.13f*sinf(16*x+4*v)+.012f*(grass.r-173);
                p=mix_art((RGBA){22,73,53,255},(RGBA){149,192,78,255},light);
                p=mix_art(p,grass,.68f*v*v+.23f*(1-v));
            }else if(id==701||id==731)p=water;
            else if(id>=710&&id<=712){
                float v=(y-mid)/depth;
                float coast=id==710?fabsf(v-.33f*sinf(x*5+.4f))-.18f:
                    hypotf(x*2,v*1.72f)-1-.052f*sinf(15*x+v*3)-.045f*sinf(7*v-5*x);
                if(id==711)coast=-coast;
                p=mix_art(water,(RGBA){96,193,201,255},1+coast*5);
                p=mix_art(p,(RGBA){244,219,146,255},1+coast*38);
                p=mix_art(p,grass,coast*25-.9f);
            }else if(id==730&&fabsf(x)<.79f&&y>.36f&&y<.56f){
                p=(RGBA){82,91,99,255};
                if(y<.377f||y>.543f||(fabsf(y-.46f)<.012f&&i%44<25)||
                   (fabsf(x)>.685f&&fabsf(x)<.748f&&j%10<6))p=(RGBA){248,243,216,255};
            }else if((id==740||id==741)&&fabsf(x)<.77f){
                int sy=60+(int)((y-mid)*BRUSH_W*.41f);
                if(sy>=0&&sy<128){
                    RGBA rail=sprites.art[0][62][sy][i%256];
                    if(rail.a&&!lawn_texel(rail))p=mix_art(p,rail,rail.a/255.f);
                }
            }
            if(y>front)p=mix_art(p,(RGBA){15,40,44,255},x>shoulder?.58f:.38f);
            p.a=255*unit(.5f+edge*height*.6f);
            canvas[j*BRUSH_W+i]=p;
        }
    }
}
// Coordinates specify the bottom centre and width of a day sprite.
// Remove only the map's grass/water underlay, retaining the object alpha.
static void brush_object(RGBA *canvas,int height,unsigned slot,float x,float y,float width){
    RGBA (*tile)[256]=sprites.art[0][slot];
    int bottom=256;
    while(bottom){
        int i=0;while(i<256&&!tile[bottom-1][i].a)i++;
        if(i<256)break;
        bottom--;
    }
    float scale=width*BRUSH_W/256;
    int left=lroundf((x-width*.5f)*BRUSH_W),base=lroundf(y*height);
    for(int j=0;j<base&&j<height;j++){
        int sy=bottom-1-(int)((base-j-.5f)/scale);
        if(sy<0)continue;
        for(int i=left;i<BRUSH_W;i++){
            int sx=(int)((i-left+.5f)/scale);
            if(sx>=256)break;
            if(i<0)continue;
            RGBA p=tile[sy][sx];
            if(!p.a||lawn_texel(p)||preview_water(p))continue;
            RGBA *dst=canvas+j*BRUSH_W+i;
            *dst=dst->a?mix_art(*dst,p,p.a/255.f):p;
        }
    }
}
static void brush_content(RGBA *canvas,int h,unsigned id){
    brush_surface(canvas,h,id);
    switch(id){
    case 702:
        brush_object(canvas,h,164,.36,.78,.39);
        brush_object(canvas,h,168,.62,.87,.43);break;
    case 703:
        brush_object(canvas,h,148,.49,.69,.32);
        brush_object(canvas,h,124,.30,.83,.30);
        brush_object(canvas,h,160,.65,.88,.39);break;
    case 704:brush_object(canvas,h,188,.5,.88,.7);break;
    case 705:
        brush_object(canvas,h,192,.48,.61,.49);
        brush_object(canvas,h,192,.32,.82,.46);
        brush_object(canvas,h,192,.65,.87,.5);break;
    case 706:brush_object(canvas,h,180,.5,.83,.73);break;
    case 707:brush_object(canvas,h,172,.5,.91,.9);break;
    case 730:
        brush_object(canvas,h,388,.36,.86,.54);
        brush_object(canvas,h,386,.66,.92,.44);break;
    case 731:
        brush_object(canvas,h,266,.32,.79,.51);
        brush_object(canvas,h,275,.64,.9,.57);break;
    case 740:
        brush_object(canvas,h,302,.34,.72,.32);
        brush_object(canvas,h,302,.66,.72,.32);break;
    }
}
void mr_preview_scene(SDL_Renderer *renderer,unsigned id,const SDL_Rect *target){
    if(!mr_houses_enabled||id<700||id>743||target->w<1||target->h<1)return;
    SDL_Texture **entry=brush_textures+id-700;
    int h=id>=740?156:id>=730?388:id>=720?470:id>=710?220:396;
    if(!*entry){
        RGBA *canvas=calloc(BRUSH_W*h,sizeof *canvas);
        if(!canvas)return;
        brush_content(canvas,h,id);
        SDL_Texture *t=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,BRUSH_W,h);
        if(t&&SDL_UpdateTexture(t,NULL,canvas,BRUSH_W*sizeof(RGBA))){
            SDL_DestroyTexture(t);t=NULL;
        }
        free(canvas);
        if(!t)return;
        SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t,SDL_ScaleModeLinear);
        *entry=t;
    }
    float scale=.93f*fminf((float)target->w/BRUSH_W,(float)target->h/h);
    SDL_FRect dst={target->x+(target->w-BRUSH_W*scale)/2,target->y+(target->h-h*scale)/2,BRUSH_W*scale,h*scale};
    SDL_RenderCopyF(renderer,*entry,NULL,&dst);
}
