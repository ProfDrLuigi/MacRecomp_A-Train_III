// Transparent SDL cursor. Its top-left tip is the hotspot. SDL restores
// the system cursor when the mouse leaves the game window.
static SDL_Cursor *game_cursor;
static int cursor_height,cursor_rail;

static void reset_cursor(void){
    if(!game_cursor)return;
    SDL_SetCursor(SDL_GetDefaultCursor());
    SDL_FreeCursor(game_cursor);
    game_cursor=NULL;
    cursor_height=0;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[cursor] system\n");
}

// Distances in a 26 by 38 design grid. Keep the outline continuous
// and the sleepers perpendicular to the shaft at fractional UI scales.
static uint32_t cursor_pixel(double x,double y){
    const uint32_t ink=0xff00232b,cream=0xfffff5cc,gold=0xffffca0a;
    double along=(x-12)*.48+(y-21)*.877,across=fabs((x-12)*.877-(y-21)*.48);
    double slope=(y-.91*x+1.6)*.74,base=fmax(22-y,29-y-.65*x);
    double head=fmin(fmin(x,slope),fmin(base,25-x));
    double shaft=fmin(6.1-across,fmin(along+5,15-along));
    double edge=fmax(head,shaft);
    if(edge<0)return 0;
    if(edge<.85)return cream;
    if(fmin(x,slope)<3)return ink;
    if(across<4.2&&along>.5&&along<13.5){
        if(fabs(remainder(along-3.5,4))<.83)return gold;
        if(fabs(across-2.65)<.78)return cream;
        return ink;
    }
    if(head<3&&!(along<=.5&&across<3.45))return ink;
    if((x<4.6&&y<14)||slope<4.6)return cream;
    if(base<4.6&&x<10)return 0xffe68200;
    return gold;
}
static SDL_Surface *railway_surface(int h){
    int w=(int)ceil(h*26./38.);
    SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_ARGB8888);
    if(!surface)return NULL;
    for(int y=0;y<h;y++){
        uint32_t *line=(uint32_t *)((uint8_t *)surface->pixels+y*surface->pitch);
        for(int x=0;x<w;x++){
            line[x]=cursor_pixel((x+.5)*38./h,(y+.5)*38./h);
        }
    }
    return surface;
}
static void update_cursor(void){
    if(!win||(rail_cursor&&!game_presentation)){reset_cursor();return;}
    // Window points, just like the panels. The map zoom is independent.
    int h=SDL_clamp((int)lround(16*ui_scale*panel_percent/100.),28,96);
    int hot_x=0,hot_y=0;
    SDL_Surface *surface=NULL;
    if(!rail_cursor){
        int pixels=0;
        if(ren)SDL_GetRendererOutputSize(ren,&pixels,NULL);
        // Exclusive full-screen modes can expose a 1:1 Retina framebuffer.
        if(pixels<=window_width&&window_height<=1200){reset_cursor();return;}
    }
    if(cursor_height==h&&cursor_rail==rail_cursor)return;
    if(rail_cursor)surface=railway_surface(h);
#ifdef __APPLE__
    else{
        extern SDL_Surface *plat_arrow_surface(int,int *,int *);
        surface=plat_arrow_surface(h,&hot_x,&hot_y);
    }
#endif
    if(!surface){reset_cursor();return;}
    int w=surface->w,canvas=surface->h;
    SDL_Cursor *next=SDL_CreateColorCursor(surface,hot_x,hot_y);
    SDL_FreeSurface(surface);
    if(!next){reset_cursor();return;}
    SDL_Cursor *old=game_cursor;
    game_cursor=next;cursor_height=h;cursor_rail=rail_cursor;
    SDL_SetCursor(next);
    if(old)SDL_FreeCursor(old);
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[cursor] %s %dx%d hotspot=%d,%d size=%d\n",
        rail_cursor?"railway":"system-scaled",w,canvas,hot_x,hot_y,h);
}
