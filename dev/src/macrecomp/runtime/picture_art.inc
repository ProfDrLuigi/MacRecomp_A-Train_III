/* Presentation only. Keep the original PICT data, clips and input in guest space. */
#include <zlib.h>
// Index compressed images once. In original mode only the active zoom strip
// needs decoding. Keep GPU textures after the first use, not CPU copies.
typedef struct {int w,h; long offset; unsigned size; SDL_Texture *texture;} PictureArt;
static PictureArt art[2026];
static int art_loaded;
static FILE *art_file;
static SDL_Rect icon_art(int i);
static SDL_Texture *dock_glyphs;
// Separate the silhouettes from the cream paper once, after uploading
// the intact vertical toolbar. Keep light colours inside dark outlines.
static void cache_dock_glyphs(unsigned char *pixels,int w,int h){
    if(w<540||h<1195)return;
    for(int i=0;i<16;i++){
        SDL_Rect cell=icon_art(i);
        for(int y=8;y<cell.h-8;y++){
            unsigned char *row=pixels+4*((cell.y+y)*w+cell.x);
            for(int side=0;side<2;side++)for(int x=24;x<cell.w-24;x++){
                unsigned char *p=row+4*(side?cell.w-1-x:x);
                if(p[0]<170||p[1]<140||p[2]>p[0]+12||p[2]>p[1]+18)break;
                p[3]=0;
            }
        }
    }
    dock_glyphs=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,w,1195);
    if(!dock_glyphs)return;
    if(SDL_UpdateTexture(dock_glyphs,NULL,pixels,w*4)<0){
        SDL_DestroyTexture(dock_glyphs);dock_glyphs=NULL;return;
    }
    SDL_SetTextureBlendMode(dock_glyphs,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(dock_glyphs,SDL_ScaleModeLinear);
}
static void art_release(void){
    if(dock_glyphs)SDL_DestroyTexture(dock_glyphs);
    dock_glyphs=NULL;
    for(size_t i=0;i<sizeof art/sizeof *art;i++)if(art[i].texture)SDL_DestroyTexture(art[i].texture);
    if(art_file)fclose(art_file);
    art_file=NULL;
    memset(art,0,sizeof art);
    art_loaded=0;
}
static int art_load(void){
    if(art_loaded)return art_loaded>0;
    art_file=fopen("work/bilder/Pictures.bin","rb");
    uint32_t header[2],rec[4];
    if(!art_file||fread(header,1,8,art_file)!=8||header[0]!=0x41545032||header[1]>256)goto error;
    long pos=8+16*header[1];
    for(uint32_t i=0;i<header[1];i++){
        if(fread(rec,1,16,art_file)!=16||rec[0]>=sizeof art/sizeof *art||
           !rec[1]||!rec[2]||rec[1]>4096||rec[2]>4096||!rec[3]||rec[3]>16000000||art[rec[0]].w)goto error;
        art[rec[0]]=(PictureArt){rec[1],rec[2],pos,rec[3],NULL};pos+=rec[3];
    }
    if(fseek(art_file,0,SEEK_END)||ftell(art_file)!=pos)goto error;
    if(getenv("MR_ART_TRACE"))fprintf(stderr,"[art] indexed %u images (%ld bytes)\n",header[1],pos);
    return art_loaded=1;
error:
    art_release();art_loaded=-1;
    fprintf(stderr,"[art] Pictures.bin unavailable, retaining original art\n");
    return 0;
}
static SDL_Texture *art_texture(unsigned id){
    if(id>=sizeof art/sizeof *art||!art_load())return NULL;
    PictureArt *a=art+id;
    if(!a->texture&&a->size){
        uLongf length=(uLongf)a->w*a->h*4;
        unsigned char *pixels=malloc(length),*packed=malloc(a->size);
        if(pixels&&packed&&!fseek(art_file,a->offset,SEEK_SET)&&fread(packed,1,a->size,art_file)==a->size&&
           uncompress(pixels,&length,packed,a->size)==Z_OK&&length==(uLongf)a->w*a->h*4){
            SDL_Texture *t=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,a->w,a->h);
            if(t&&SDL_UpdateTexture(t,NULL,pixels,a->w*4)==0){
                SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(t,SDL_ScaleModeLinear);
                a->texture=t;
                if(id==2000)cache_dock_glyphs(pixels,a->w,a->h);
                if(getenv("MR_ART_TRACE"))fprintf(stderr,"[art] texture %u %dx%d\n",id,a->w,a->h);
            }else if(t)SDL_DestroyTexture(t);
        }
        free(packed);free(pixels);a->size=0;
    }
    return a->texture;
}
// Preload the toolbar, pressed icons, construction previews and rolling
// stock before a moving train can be interrupted by a first-time decode.
// The large advisor portraits and title sequence have separate lifetimes.
static void preload_game_pictures(void) {
    if (!art_load()) return;
    unsigned count = 0;
    for (unsigned id = 0; id < sizeof art / sizeof *art; id++) {
        if (!art[id].size || (id > 238 && id < 2000)) continue;
        if (art_texture(id)) count++;
    }
    if (getenv("MR_PERF_TRACE"))
        fprintf(stderr, "[preload] %u game pictures uploaded\n", count);
}
static SDL_Rect project_art(SDL_Rect src,SDL_Rect dst,Rect b){
    int l=dst.x+(b.left-src.x)*dst.w/src.w,t=dst.y+(b.top-src.y)*dst.h/src.h;
    return (SDL_Rect){l,t,dst.x+(b.right-src.x)*dst.w/src.w-l,dst.y+(b.bottom-src.y)*dst.h/src.h-t};
}
// Use the map sprite for the building, including the rear views. The
// first cell of PICT 209 has a clean strip of rail below the platform.
// Mirror just that strip onto the same side as the live build guide.
static void copy_picture(int id,SDL_Texture *texture,SDL_Rect from,SDL_Rect box){
    if(id!=209||art[id].w!=8*144||art[id].h!=148||from.w!=144||from.h!=148){
        SDL_RenderCopy(ren,texture,&from,&box);
        return;
    }
    unsigned slot=mr_oriented_slot(mr_station_slot(from.x/144));
    MRTrackEnd side=mr_station_side(slot);
    int back=side.y<0,tall=slot>=268;
    SDL_Vertex v[4];
    for(int i=0;i<4;i++){
        float x=i&1,y=i&2?1.f:(60.f+x*72.f)/148.f;
        v[i]=(SDL_Vertex){{box.x+(side.x>0?1-x:x)*box.w,box.y+(back?1-y:y)*box.h},
                          {255,255,255,255},{x/8.f,y}};
    }
    static const int ix[]={0,1,2,2,1,3};
    SDL_RenderGeometry(ren,texture,v,4,ix,6);
    SDL_Rect target={box.x+box.w/12,box.y+box.h*(back?(tall?27:51):(tall?1:13))/148,
                     box.w*5/6,box.h*(tall?116:84)/148};
    mr_preview_sprite(ren,slot,&target);
}
static int original_orange(Rect b){
    // Roofs, cars and the placement arrow also contain orange. Only
    // consider the background around the perimeter of the sprite.
    int red=0,neutral=0;
    for(int y=b.top;y<b.bottom;y++)for(int x=b.left;x<b.right;x++){
        if(x>=b.left+3&&x<b.right-3&&y>=b.top+3&&y<b.bottom-3)continue;
        if(x<0||x>=QD_W||y<0||y>=QD_H)continue;
        unsigned pixel=composed[(size_t)y*QD_W+x];
        if(pixel==0xffdd5511u)red++;
        if(pixel==0xffccccaau||pixel==0xffffffffu)neutral++;
    }
    return red>=8&&red*2>neutral;
}
static void fill_art(SDL_Rect box,unsigned color){
    SDL_SetRenderDrawColor(ren,color>>16,(color>>8)&255,color&255,255);SDL_RenderFillRect(ren,&box);
}
static void draw_pictures(uint32_t owner,SDL_Rect src,SDL_Rect dst){
    if(!plat_get_modern_houses()||!src.w||!src.h)return;
    int count;const MRPicture *list=mr_pictures(&count);
    Rect view={src.y,src.x,src.y+src.h,src.x+src.w};
    for(int i=0;i<count;i++){
        const MRPicture *p=list+i;Rect b,r=p->dest;
        if(p->owner!=owner||!rect_sect(&view,&p->visible,&b))continue;
        int id=p->id;
        SDL_Texture *t=art_texture(id);if(!t)continue;
        PictureArt *a=&art[id];
        SDL_Rect target=project_art(src,dst,b),from=project_art((SDL_Rect){r.left,r.top,r.right-r.left,r.bottom-r.top},
            (SDL_Rect){0,0,a->w,a->h},b);
        if(id==149){
            // Preserve the live selection in the roster. Last column has five rows.
            for(int col=0;col<3;col++)for(int row=0;row<(col==2?5:7);row++){
                Rect q={r.top+row*19,r.left+col*138,r.top+row*19+18,r.left+col*138+137};
                Rect v;if(!rect_sect(&q,&b,&v))continue;
                fill_art(project_art(src,dst,v),original_orange(v)?0xdd5511:0xffffff);
            }
        }else if(id>=220&&id<=238){
            fill_art(target,0xffffff);
            Rect divider={r.top,r.left+39,r.bottom,r.left+40},v;
            if(rect_sect(&divider,&b,&v))fill_art(project_art(src,dst,v),0xcccba8);
        }else if(id==512){
            unsigned color=0xffdd44;
            if(b.left>=1&&b.top>=0&&b.top<QD_H&&b.left<QD_W)color=composed[b.top*QD_W+b.left-1]&0xffffff;
            fill_art(target,color);
        }else if((id>=150&&id<=165)||(id>=200&&id<=209)){
            fill_art(target,original_orange(b)?0xdd5511:0xccccaa);
        }else if(id==513||id==516||id==600)fill_art(target,0xffffee);
        copy_picture(id,t,from,target);
    }
}
static int draw_intro_art(SDL_Rect src,SDL_Rect dst){
    Rect b;
    if(!plat_get_modern_houses()||!mr_intro_art()||!mr_intro_content_bounds(&b))return 0;
    SDL_Texture *t=art_texture(mr_intro_art());if(!t)return 0;
    SDL_Rect target=project_art(src,dst,b);
    return SDL_RenderCopy(ren,t,NULL,&target)==0;
}
